#include "vox/dsp/tone_match.hpp"

#include <algorithm>
#include <cmath>
#include <utility>

namespace vox::dsp {
namespace {

constexpr ToneMatch::Bands kCentresHz{200.0, 400.0, 750.0, 1300.0, 2100.0, 3300.0, 5200.0, 8500.0};
constexpr double kAnalysisQ = 1.6;
constexpr double kFilterQ = 1.1;
constexpr double kFrameSeconds = 0.02;
constexpr double kEmptyBand = 1e-6;    // share of a frame that counts as nothing
constexpr double kLearnSeconds = 20.0; // window of the running average
constexpr double kLevelSeconds = 3.0;  // the same for the loudness
constexpr double kTrustSeconds = 2.0;  // speech before the full correction applies
// The top band of a dull microphone is mostly hiss: lift it less.
constexpr ToneMatch::Bands kMaxBoostDb{15.0, 15.0, 12.0, 12.0, 12.0, 12.0, 10.0, 8.0};
constexpr double kMaxCutDb = 12.0;
constexpr double kSlewDbPerSecond = 12.0;

// Long-term tone of natural speech measured by this class itself, relative to
// the mean of the bands.
constexpr ToneMatch::Bands kFeminine{10.6, 7.2, 3.1, -1.1, -2.1, -3.8, -5.8, -8.1};
constexpr ToneMatch::Bands kMasculine{9.2, 8.1, 2.3, 0.5, -0.2, -2.7, -7.0, -10.2};

} // namespace

void ToneMatch::prepare(double sampleRate) {
    sampleRate_ = sampleRate;
    frameLength_ = static_cast<std::size_t>(kFrameSeconds * sampleRate);
    for (std::size_t b = 0; b < kBands; ++b) {
        // Two in a row: a weak band must not be measured through the skirts
        // of a strong neighbour.
        for (Biquad& f : analysis_[b]) {
            f.setCoefficients(
                designBiquad(BiquadType::Bandpass, sampleRate, kCentresHz[b], kAnalysisQ));
        }
    }
    weightIn_.prepare(sampleRate);
    weightOut_.prepare(sampleRate);
    // Neighbouring filters overlap. Invert their effect on each other
    // (Gauss-Jordan), so that the sum gives each band the gain it asked for.
    std::array<Bands, kBands> a{};
    for (std::size_t row = 0; row < kBands; ++row) {
        for (std::size_t col = 0; col < kBands; ++col) {
            const auto peak =
                designBiquad(BiquadType::Peak, sampleRate, kCentresHz[col], kFilterQ, 6.0);
            a[row][col] = biquadMagnitudeDb(peak, sampleRate, kCentresHz[row]) / 6.0;
            solve_[row][col] = row == col ? 1.0 : 0.0;
        }
    }
    for (std::size_t pivot = 0; pivot < kBands; ++pivot) {
        const double scale = 1.0 / a[pivot][pivot]; // the matrix is diagonally dominant
        for (std::size_t col = 0; col < kBands; ++col) {
            a[pivot][col] *= scale;
            solve_[pivot][col] *= scale;
        }
        for (std::size_t row = 0; row < kBands; ++row) {
            const double factor = a[row][pivot];
            if (row == pivot) {
                continue;
            }
            for (std::size_t col = 0; col < kBands; ++col) {
                a[row][col] -= factor * a[pivot][col];
                solve_[row][col] -= factor * solve_[pivot][col];
            }
        }
    }
    reset();
}

void ToneMatch::reset() noexcept {
    for (std::size_t b = 0; b < kBands; ++b) {
        for (Biquad& f : analysis_[b]) {
            f.reset();
        }
        filters_[b].reset();
    }
    weightIn_.reset();
    weightOut_.reset();
    frame_.fill(0.0);
    tone_.fill(0.0);
    gains_.fill(0.0);
    frameTotal_ = 0.0;
    frameIn_ = 0.0;
    frameOut_ = 0.0;
    powerIn_ = 0.0;
    powerOut_ = 0.0;
    frameCount_ = 0;
    activity_.reset();
    seconds_ = 0.0;
    level_ = 1.0;
    levelStep_ = 0.0;
    updateFilters();
}

ToneMatch::Bands ToneMatch::learnedDb() const noexcept {
    Bands db = tone_;
    double mean = 0.0;
    for (const double v : db) {
        mean += v / static_cast<double>(kBands);
    }
    for (double& v : db) {
        v -= mean;
    }
    return db;
}

void ToneMatch::process(std::span<float> block) noexcept {
    for (float& s : block) {
        for (std::size_t b = 0; b < kBands; ++b) {
            const auto v = static_cast<double>(
                analysis_[b][1].processSample(analysis_[b][0].processSample(s)));
            frame_[b] += v * v;
        }
        frameTotal_ += static_cast<double>(s) * static_cast<double>(s);
        const auto in = static_cast<double>(weightIn_.processSample(s));
        frameIn_ += in * in;
        float x = s;
        for (Biquad& f : filters_) {
            x = f.processSample(x);
        }
        const auto out = static_cast<double>(weightOut_.processSample(x));
        frameOut_ += out * out;
        level_ += levelStep_;
        s = static_cast<float>(level_ * static_cast<double>(x));
        if (++frameCount_ == frameLength_) {
            endFrame();
        }
    }
}

void ToneMatch::endFrame() noexcept {
    const double power = frameTotal_ / static_cast<double>(frameLength_);
    const double db = 10.0 * std::log10(power + 1e-12);
    if (activity_.update(static_cast<float>(db), static_cast<float>(kFrameSeconds))) {
        // Average the bands in dB. A microphone then shifts the average by
        // exactly its own response, whatever is said, and one shout does not
        // outweigh half a minute of talking.
        const double weight = 1.0 / (power * static_cast<double>(frameLength_));
        seconds_ += kFrameSeconds;
        const double rate = kFrameSeconds / std::min(seconds_, kLearnSeconds);
        for (std::size_t b = 0; b < kBands; ++b) {
            const double share = frame_[b] * weight;
            tone_[b] += rate * (10.0 * std::log10(share + kEmptyBand) - tone_[b]);
        }
        const double levelRate = kFrameSeconds / std::min(seconds_, kLevelSeconds);
        powerIn_ += levelRate * (frameIn_ - powerIn_);
        powerOut_ += levelRate * (frameOut_ - powerOut_);
    }
    frame_.fill(0.0);
    frameTotal_ = 0.0;
    frameIn_ = 0.0;
    frameOut_ = 0.0;
    frameCount_ = 0;
    if (seconds_ <= 0.0) {
        return;
    }
    const Bands learned = learnedDb();
    const Bands& target = target_ == Target::Feminine ? kFeminine : kMasculine;
    const double trust = amount_ * std::min(1.0, seconds_ / kTrustSeconds);
    const double step = kSlewDbPerSecond * kFrameSeconds;
    for (std::size_t b = 0; b < kBands; ++b) {
        const double wanted =
            trust * std::clamp(target[b] - learned[b], -kMaxCutDb, kMaxBoostDb[b]);
        gains_[b] += std::clamp(wanted - gains_[b], -step, step);
    }
    // The correction changes the tone, not how loud the voice is.
    const double level = std::sqrt((powerIn_ + 1e-9) / (powerOut_ + 1e-9));
    levelStep_ = (level - level_) / static_cast<double>(frameLength_);
    updateFilters();
}

void ToneMatch::updateFilters() noexcept {
    for (std::size_t b = 0; b < kBands; ++b) {
        double gain = 0.0;
        for (std::size_t k = 0; k < kBands; ++k) {
            gain += solve_[b][k] * gains_[k];
        }
        filters_[b].setCoefficients(designBiquad(BiquadType::Peak, sampleRate_, kCentresHz[b],
                                                 kFilterQ, std::clamp(gain, -24.0, 24.0)));
    }
}

} // namespace vox::dsp

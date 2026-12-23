#include "vox/dsp/psola.hpp"

#include "vox/dsp/math.hpp"

#include <algorithm>
#include <cmath>

namespace vox::dsp {
namespace {

std::size_t nextPowerOfTwo(std::size_t n) {
    std::size_t p = 1;
    while (p < n) {
        p <<= 1U;
    }
    return p;
}

constexpr double kMinCorrelation = 0.3;
constexpr double kSearchRadius = 0.15;    // of a period, either side of the prediction
constexpr double kCorrelationHalf = 0.25; // half-length of the compared segments
// A voiced stretch is followed past the tracker's own decision, both ways,
// for as long as neighbouring periods are at least this alike.
constexpr double kFollowCorrelation = 0.75;
constexpr int kFollowPeriods = 6;
constexpr double kUnvoicedSeconds = 0.005;
// Grains may reach this many longest periods past their centre.
constexpr double kLookaheadPeriods = 1.2;
// Noise grains: 10 ms long, about 1.7 ms apart, read from up to 2 ms beside
// their own time. Dense enough that the summed power is steady, short enough
// that a "t" stays a click.
constexpr double kNoiseHalfSeconds = 0.005;
constexpr double kNoiseStepSeconds = 0.0017;
constexpr double kNoiseScatterSeconds = 0.002;
// 80 % of the mean summed squared window, 0.75 x half / step.
constexpr float kNoisePowerFloor =
    static_cast<float>(0.8 * 0.75 * kNoiseHalfSeconds / kNoiseStepSeconds);
// Formants this close to the original leave unvoiced sounds untouched.
constexpr double kPlainFormant = 0.01;
// Weights that average one, two, or three periods, newest first, and the gain
// that gives the breath left over its full power back: the mean holds
// sum(w^2) of it, the remainder (1 - w0)^2 + w1^2 + w2^2.
struct PeriodMean {
    std::array<double, 3> weight;
    double breathGain;
};
constexpr std::array<PeriodMean, 3> kPeriodMean{{
    {{1.0, 0.0, 0.0}, 1.0},
    {{0.5, 0.5, 0.0}, 1.0},
    {{0.5, 0.3, 0.2}, 1.277},
}};
// Register mode starts from a typical adult male pitch and learns the
// speaker's own as a plain average of all voice heard so far, which settles
// within a few sentences. It forgets over 25 s, slowly enough that the shift
// does not follow the melody of a sentence: a shift that moves while someone
// speaks is heard as pitch correction.
constexpr double kRegisterPriorHz = 120.0;
constexpr double kRegisterFastSeconds = 0.4;
constexpr double kRegisterSlowSeconds = 25.0;
// Melody above this many octaves over the target is halved, so an excited
// low voice does not end up in a cartoon range.
constexpr double kRegisterSoftOctaves = 0.45;
// Higher voices are less breathy per period; breath falls with this power of
// the pitch ratio when a voice is raised.
constexpr double kBreathPower = 0.4;

} // namespace

// ---------------------------------------------------------------------------
// PsolaAnalyzer

void PsolaAnalyzer::prepare(const Config& config) {
    config_ = config;
    tracker_.prepare({config.sampleRate, config.minHz, config.maxHz});
    maxPeriod_ = config.sampleRate / static_cast<double>(config.minHz);
    minPeriod_ = config.sampleRate / static_cast<double>(config.maxHz);
    unvoicedPeriod_ = std::round(kUnvoicedSeconds * config.sampleRate);
    const auto needed = static_cast<std::size_t>(12.0 * maxPeriod_) + 2 * config.maxBlockSize + 64;
    history_.assign(nextPowerOfTwo(needed), 0.0F);
    lowHistory_.assign(history_.size(), 0.0F);
    highHistory_.assign(history_.size(), 0.0F);
    // Linear-phase lowpass (Hann-windowed sinc), so low + high = input.
    double sum = 0.0;
    for (std::size_t i = 0; i < splitTaps_.size(); ++i) {
        const int k = static_cast<int>(i) - kSplitHalf;
        const double x = kTwoPiD * kSplitHz / config.sampleRate * k;
        const double w = 0.5 + 0.5 * std::cos(kPiD * k / (kSplitHalf + 1));
        const double tap = (k == 0 ? 1.0 : std::sin(x) / x) * w;
        splitTaps_[i] = static_cast<float>(tap);
        sum += tap;
    }
    for (float& tap : splitTaps_) {
        tap = static_cast<float>(static_cast<double>(tap) / sum);
    }
    historyMask_ = history_.size() - 1;
    reset();
}

void PsolaAnalyzer::reset() noexcept {
    tracker_.reset();
    std::fill(history_.begin(), history_.end(), 0.0F);
    std::fill(lowHistory_.begin(), lowHistory_.end(), 0.0F);
    std::fill(highHistory_.begin(), highHistory_.end(), 0.0F);
    written_ = 0;
    markHead_ = 0;
    markCount_ = 0;
    lastMark_ = 0.0;
    lastVoiced_ = false;
    followed_ = 0;
}

void PsolaAnalyzer::write(std::span<const float> input) noexcept {
    for (const float x : input) {
        history_[static_cast<std::size_t>(written_) & historyMask_] = x;
        const std::int64_t centre = written_ - kSplitHalf;
        float low = splitTaps_[kSplitHalf] * at(centre);
        for (int k = 1; k <= kSplitHalf; ++k) {
            low += splitTaps_[static_cast<std::size_t>(kSplitHalf) + static_cast<std::size_t>(k)] *
                   (at(centre - k) + at(centre + k));
        }
        lowHistory_[static_cast<std::size_t>(centre) & historyMask_] = low;
        highHistory_[static_cast<std::size_t>(centre) & historyMask_] = at(centre) - low;
        ++written_;
    }
    tracker_.push(input);
    placeMarks();
}

float PsolaAnalyzer::sampleAt(double position) const noexcept {
    const double floorPos = std::floor(position);
    const auto i = static_cast<std::int64_t>(floorPos);
    const auto t = static_cast<float>(position - floorPos);
    return hermite(at(i - 1), at(i), at(i + 1), at(i + 2), t);
}

float PsolaAnalyzer::read(const std::vector<float>& band, double position) const noexcept {
    const double floorPos = std::floor(position);
    const auto i = static_cast<std::int64_t>(floorPos);
    const auto t = static_cast<float>(position - floorPos);
    const auto value = [&band, this](std::int64_t index) {
        return band[static_cast<std::size_t>(index) & historyMask_];
    };
    return hermite(value(i - 1), value(i), value(i + 1), value(i + 2), t);
}

void PsolaAnalyzer::addMark(double position, double period, bool voiced) noexcept {
    marks_[markHead_] = Mark{position, period, voiced};
    markHead_ = (markHead_ + 1) % kMarkCapacity;
    markCount_ = std::min(markCount_ + 1, kMarkCapacity);
    lastMark_ = position;
    lastVoiced_ = voiced;
}

void PsolaAnalyzer::addOnset(double position, double period) noexcept {
    // The tracker needs a few periods before it calls a sound voiced. Those
    // periods are still in the history, so find them backwards; otherwise the
    // start of each word would come out at the speaker's own pitch.
    std::array<double, kFollowPeriods> earlier{};
    std::size_t count = 0;
    const int radius = static_cast<int>(std::lround(kSearchRadius * period));
    const int half = static_cast<int>(std::lround(kCorrelationHalf * period));
    double from = position;
    while (count < earlier.size() && from - period - radius - half > 0.0) {
        double score = 0.0;
        const double found = correlate(from, from - period, radius, half, &score);
        if (score < kFollowCorrelation || found >= from - 0.5 * period) {
            break;
        }
        earlier[count++] = found;
        from = found;
    }
    // Voiced marks of an earlier stretch stay; the unvoiced ones make way.
    while (markCount_ > 0) {
        const std::size_t newest = (markHead_ + kMarkCapacity - 1) % kMarkCapacity;
        if (marks_[newest].voiced || marks_[newest].position <= from - 0.5 * period) {
            break;
        }
        markHead_ = newest;
        --markCount_;
    }
    const double floor =
        markCount_ > 0 ? marks_[(markHead_ + kMarkCapacity - 1) % kMarkCapacity].position : -1.0;
    while (count > 0) {
        const double found = earlier[--count];
        if (found > floor + 0.5 * period || (floor < 0.0 && found >= 0.0)) {
            addMark(found, period, true);
        }
    }
    addMark(position, period, true);
}

void PsolaAnalyzer::placeMarks() noexcept {
    const auto last = static_cast<double>(written_ - 1);
    for (;;) {
        const bool tracked = tracker_.voiced();
        if (tracked) {
            voicedPeriod_ = std::clamp(tracker_.period(), minPeriod_, maxPeriod_);
        }
        if (lastVoiced_ && (tracked || followed_ < kFollowPeriods)) {
            const double period = voicedPeriod_;
            const double predicted = lastMark_ + period;
            const int radius = static_cast<int>(std::lround(kSearchRadius * period));
            const int half = static_cast<int>(std::lround(kCorrelationHalf * period));
            if (predicted + radius + half + 3.0 > last) {
                break;
            }
            double score = 0.0;
            const double position =
                std::max(correlate(lastMark_, predicted, radius, half, &score), lastMark_ + 1.0);
            if (tracked || score >= kFollowCorrelation) {
                followed_ = tracked ? 0 : followed_ + 1;
                addMark(position, period, true);
                continue;
            }
        }
        followed_ = tracked ? 0 : kFollowPeriods;
        if (tracked) {
            const double from = lastMark_ + 1.0;
            if (from + voicedPeriod_ + 3.0 > last) {
                break;
            }
            addOnset(onsetPeak(from, voicedPeriod_), voicedPeriod_);
        } else {
            const double position = lastMark_ + unvoicedPeriod_;
            if (position + 3.0 > last) {
                break;
            }
            addMark(position, unvoicedPeriod_, false);
        }
    }
}

double PsolaAnalyzer::correlate(double from, double predicted, int radius, int half,
                                double* score) const noexcept {
    const auto a = static_cast<std::int64_t>(std::lround(from));
    const auto p = static_cast<std::int64_t>(std::lround(predicted));
    double energyA = 0.0;
    for (int k = -half; k <= half; ++k) {
        const auto v = static_cast<double>(at(a + k));
        energyA += v * v;
    }
    double best = -2.0;
    int bestOffset = 0;
    std::array<double, 3> around{0.0, 0.0, 0.0};
    double previous = -2.0;
    for (int d = -radius; d <= radius; ++d) {
        double cross = 0.0;
        double energyB = 0.0;
        for (int k = -half; k <= half; ++k) {
            const auto va = static_cast<double>(at(a + k));
            const auto vb = static_cast<double>(at(p + d + k));
            cross += va * vb;
            energyB += vb * vb;
        }
        const double denom = std::sqrt(energyA * energyB);
        const double c = denom > 1e-12 ? cross / denom : 0.0;
        if (c > best) {
            best = c;
            bestOffset = d;
            around[0] = previous;
            around[1] = c;
            around[2] = -2.0; // filled on the next iteration if any
        } else if (d == bestOffset + 1) {
            around[2] = c;
        }
        previous = c;
    }
    if (score != nullptr) {
        *score = best;
    }
    if (best < kMinCorrelation) {
        return predicted;
    }
    double shift = 0.0;
    if (around[0] > -2.0 && around[2] > -2.0) {
        const double denom = around[0] - 2.0 * around[1] + around[2];
        if (std::abs(denom) > 1e-12) {
            shift = std::clamp(0.5 * (around[0] - around[2]) / denom, -0.5, 0.5);
        }
    }
    return static_cast<double>(p + bestOffset) + shift;
}

double PsolaAnalyzer::onsetPeak(double from, double period) const noexcept {
    const auto start = static_cast<std::int64_t>(std::ceil(from));
    const auto end = static_cast<std::int64_t>(std::floor(from + period));
    std::int64_t best = start;
    float bestValue = -1.0F;
    for (std::int64_t i = start; i <= end; ++i) {
        const float v = std::abs(at(i));
        if (v > bestValue) {
            bestValue = v;
            best = i;
        }
    }
    return static_cast<double>(best);
}

bool PsolaAnalyzer::markByAge(std::size_t age, Mark& out) const noexcept {
    if (age >= markCount_) {
        return false;
    }
    out = marks_[(markHead_ + kMarkCapacity - 1 - age) % kMarkCapacity];
    return out.position + out.period <= static_cast<double>(written_ - kSplitHalf) - 3.0;
}

bool PsolaAnalyzer::nearestAvailableMark(double position, Mark& out,
                                         std::size_t* age) const noexcept {
    const auto limit = static_cast<double>(written_ - kSplitHalf) - 3.0;
    bool found = false;
    double bestDistance = 0.0;
    for (std::size_t n = 0; n < markCount_; ++n) {
        const Mark& m = marks_[(markHead_ + kMarkCapacity - 1 - n) % kMarkCapacity];
        if (m.position + m.period > limit) {
            continue; // grain not fully written yet
        }
        const double distance = std::abs(m.position - position);
        if (!found || distance < bestDistance) {
            found = true;
            bestDistance = distance;
            out = m;
            if (age != nullptr) {
                *age = n;
            }
        } else if (m.position < position) {
            break; // marks are sorted; older ones are only farther away
        }
    }
    return found;
}

// ---------------------------------------------------------------------------
// PsolaVoice

void PsolaVoice::prepare(const PsolaAnalyzer& analyzer) {
    sampleRate_ = analyzer.sampleRate();
    latency_ = static_cast<std::int64_t>(std::ceil(2.25 * analyzer.maxPeriod())) + 8;
    lookahead_ = kLookaheadPeriods * analyzer.maxPeriod();
    const auto size = nextPowerOfTwo(static_cast<std::size_t>(latency_) +
                                     static_cast<std::size_t>(8.0 * analyzer.maxPeriod()) + 8192);
    accumulator_.assign(size, 0.0F);
    noise_.assign(size, 0.0F);
    noisePower_.assign(size, 0.0F);
    mask_ = size - 1;
    reset();
}

void PsolaVoice::reset() noexcept {
    std::fill(accumulator_.begin(), accumulator_.end(), 0.0F);
    std::fill(noise_.begin(), noise_.end(), 0.0F);
    std::fill(noisePower_.begin(), noisePower_.end(), 0.0F);
    random_.seed(noiseSeed_);
    lastPeriod_ = -1.0;
    synthesisPosition_ = 0.0;
    emitted_ = -latency_; // the first emitted block starts one latency before input 0
    lateSamples_ = 0;
    currentNote_ = -1.0;
    registerLog2_ = -1.0;
    registerSeconds_ = 0.0;
    lastRatio_ = 1.0;
    weakPulse_ = false;
}

double PsolaVoice::learnedRegisterHz() const noexcept {
    return registerLog2_ < 0.0 ? kRegisterPriorHz : std::exp2(registerLog2_);
}

void PsolaVoice::setPitchRatio(float ratio) noexcept {
    pitchRatio_ = std::clamp(ratio, 0.25F, 4.0F);
}

void PsolaVoice::setFormantRatio(float ratio) noexcept {
    formantRatio_ = std::clamp(ratio, 0.5F, 2.0F);
}

void PsolaVoice::setScale(int key, std::uint16_t mask, float retuneMs) noexcept {
    key_ = ((key % 12) + 12) % 12;
    scaleMask_ =
        (mask & 0x0FFFU) == 0 ? std::uint16_t{0x0FFF} : static_cast<std::uint16_t>(mask & 0x0FFFU);
    retuneMs_ = std::max(retuneMs, 0.0F);
}

double PsolaVoice::targetRatio(double inputPeriod, double spacingHint) noexcept {
    const double inputHz = sampleRate_ / inputPeriod;
    double targetHz = inputHz * static_cast<double>(pitchRatio_);
    switch (mode_) {
    case PitchMode::Ratio:
        break;
    case PitchMode::Fixed:
        targetHz = static_cast<double>(fixedHz_) * static_cast<double>(pitchRatio_);
        break;
    case PitchMode::Quantize: {
        const double note = 69.0 + 12.0 * std::log2(inputHz / 440.0);
        const double rounded = std::round(note);
        double snapped = rounded;
        double bestDistance = 1e9;
        for (int offset = -6; offset <= 6; ++offset) {
            const double candidate = rounded + offset;
            const int pitchClass = ((static_cast<int>(candidate) - key_) % 12 + 12) % 12;
            if ((scaleMask_ >> static_cast<unsigned>(pitchClass) & 1U) == 0U) {
                continue;
            }
            const double distance = std::abs(candidate - note);
            if (distance < bestDistance) {
                bestDistance = distance;
                snapped = candidate;
            }
        }
        if (currentNote_ < 0.0 || retuneMs_ <= 0.0F) {
            currentNote_ = snapped;
        } else {
            const double tau = static_cast<double>(retuneMs_) * 0.001 * sampleRate_;
            const double a = std::exp(-spacingHint / tau);
            currentNote_ = snapped + a * (currentNote_ - snapped);
        }
        targetHz =
            440.0 * std::exp2((currentNote_ - 69.0) / 12.0) * static_cast<double>(pitchRatio_);
        break;
    }
    case PitchMode::Register: {
        // A log-domain average of the voiced input, advanced by the output
        // time each grain covers (several grains can share an input mark).
        if (registerLog2_ < 0.0) {
            registerLog2_ = std::log2(kRegisterPriorHz);
        }
        const double step = spacingHint / (lastRatio_ * sampleRate_);
        const double tau = std::clamp(registerSeconds_, kRegisterFastSeconds, kRegisterSlowSeconds);
        registerLog2_ += (1.0 - std::exp(-step / tau)) * (std::log2(inputHz) - registerLog2_);
        registerSeconds_ += step;
        double melody = static_cast<double>(melody_) * (std::log2(inputHz) - registerLog2_);
        if (melody > kRegisterSoftOctaves) {
            melody = kRegisterSoftOctaves + 0.5 * (melody - kRegisterSoftOctaves);
        }
        targetHz =
            static_cast<double>(registerHz_) * std::exp2(melody) * static_cast<double>(pitchRatio_);
        break;
    }
    }
    lastRatio_ = std::clamp(targetHz / inputHz, 0.25, 4.0);
    return lastRatio_;
}

std::int64_t PsolaVoice::clampStart(double start) noexcept {
    const auto first = static_cast<std::int64_t>(std::ceil(start));
    if (first < emitted_) {
        lateSamples_ += emitted_ - first;
        return emitted_;
    }
    return first;
}

PsolaVoice::Grain PsolaVoice::chooseGrain(const PsolaAnalyzer& analyzer,
                                          const PsolaAnalyzer::Mark& mark, std::size_t age,
                                          double centre) noexcept {
    Grain grain;
    grain.low[0] = mark.position;
    grain.period = mark.period;
    grain.high[0] = mark.position;

    // Marks of the same voiced stretch on either side of the nearest one.
    std::array<PsolaAnalyzer::Mark, 2> beside{};
    std::array<bool, 2> usable{};
    usable[0] = analyzer.markByAge(age + 1, beside[0]);
    usable[1] = age > 0 && analyzer.markByAge(age - 1, beside[1]);
    for (std::size_t i = 0; i < 2; ++i) {
        const double distance = std::abs(beside[i].position - mark.position);
        usable[i] = usable[i] && beside[i].voiced && distance > 0.6 * mark.period &&
                    distance < 1.6 * mark.period;
    }

    const std::size_t side = centre < mark.position ? 0 : 1;
    if (usable[side]) {
        const double distance = std::abs(beside[side].position - mark.position);
        grain.low[1] = beside[side].position;
        grain.blend = std::clamp(std::abs(centre - mark.position) / distance, 0.0, 1.0);
        grain.period += grain.blend * (beside[side].period - mark.period);
    }

    grain.spacing = grain.period / targetRatio(grain.period, grain.period);

    // What neighbouring periods have in common is the voice; the rest is
    // breath. The mean of the last periods estimates the first part.
    std::size_t count = 1;
    if (usable[0]) {
        grain.high[count++] = beside[0].position;
        PsolaAnalyzer::Mark third;
        if (analyzer.markByAge(age + 2, third) && third.voiced) {
            const double distance = beside[0].position - third.position;
            if (distance > 0.6 * mark.period && distance < 1.6 * mark.period) {
                grain.high[count++] = third.position;
            }
        }
    }
    const auto& mean = kPeriodMean[count - 1];
    const double overlap =
        std::max(1.0, grain.period / static_cast<double>(formantRatio_) / grain.spacing);
    // Near the original pitch the grains line up again and need no change.
    const double moved = std::clamp(
        std::abs(static_cast<double>(formantRatio_) * grain.period / grain.spacing - 1.0) / 0.06,
        0.0, 1.0);
    // Breath adds in power, not in amplitude, and the mean kept some of it.
    const double raised = std::pow(std::max(1.0, lastRatio_), -kBreathPower);
    double breath = 1.0 + moved * (mean.breathGain * raised * std::sqrt(overlap / 0.75) - 1.0);
    if (mark.position == lastPeriod_ && moved > 0.0 && random_.nextUnipolar() < 0.5F) {
        breath = -breath; // used just now: a random sign keeps it from repeating
    }
    lastPeriod_ = mark.position;
    for (std::size_t i = 0; i < count; ++i) {
        const double own = i == 0 ? 1.0 : 0.0;
        grain.highWeight[i] = static_cast<float>(mean.weight[i] + breath * (own - mean.weight[i]));
    }
    grain.highCount = count;
    return grain;
}

void PsolaVoice::addVoicedGrain(const PsolaAnalyzer& analyzer, const Grain& grain, double centre,
                                double outputSpacing, double level) noexcept {
    const auto f = static_cast<double>(formantRatio_);
    // The grain spans one input period either side, stretched or squeezed by
    // the formant ratio.
    const double half = std::min(grain.period / f, 0.96 * lookahead_);
    const double overlap = half / outputSpacing; // mean window sum
    const double gain = level * (overlap >= 1.0 ? 1.0 / overlap : 1.0 / std::sqrt(overlap));
    const auto end = static_cast<std::int64_t>(std::floor(centre + half));
    const double invHalf = 1.0 / half;
    const bool blended = grain.blend > 0.02;
    const auto b = static_cast<float>(grain.blend);
    for (std::int64_t p = clampStart(centre - half); p <= end; ++p) {
        const double k = static_cast<double>(p) - centre;
        const double w = 0.5 + 0.5 * std::cos(kPiD * k * invHalf);
        float low = analyzer.lowBandAt(grain.low[0] + k * f);
        if (blended) {
            low += b * (analyzer.lowBandAt(grain.low[1] + k * f) - low);
        }
        float x = low;
        for (std::size_t i = 0; i < grain.highCount; ++i) {
            x += grain.highWeight[i] * analyzer.highBandAt(grain.high[i] + k * f);
        }
        accumulator_[static_cast<std::size_t>(p) & mask_] += static_cast<float>(gain * w) * x;
    }
}

double PsolaVoice::addPlainGrain(const PsolaAnalyzer& analyzer, double centre) noexcept {
    const double half = analyzer.unvoicedPeriod();
    const auto end = static_cast<std::int64_t>(std::floor(centre + half));
    for (std::int64_t p = clampStart(centre - half); p <= end; ++p) {
        const double k = static_cast<double>(p) - centre;
        const auto w = static_cast<float>(0.5 + 0.5 * std::cos(kPiD * k / half));
        accumulator_[static_cast<std::size_t>(p) & mask_] +=
            w * analyzer.sampleAt(static_cast<double>(p));
    }
    return half;
}

double PsolaVoice::addNoiseGrain(const PsolaAnalyzer& analyzer, double centre) noexcept {
    const auto f = static_cast<double>(formantRatio_);
    const double half = kNoiseHalfSeconds * sampleRate_;
    const double scatter = kNoiseScatterSeconds * sampleRate_;
    const double newest =
        static_cast<double>(analyzer.written() - PsolaAnalyzer::splitDelay()) - 3.0 - half * f;
    const double source =
        std::min(centre + scatter * static_cast<double>(random_.nextBipolar()), newest);
    const auto end = static_cast<std::int64_t>(std::floor(centre + half));
    for (std::int64_t p = clampStart(centre - half); p <= end; ++p) {
        const double k = static_cast<double>(p) - centre;
        const auto w = static_cast<float>(0.5 + 0.5 * std::cos(kPiD * k / half));
        const std::size_t slot = static_cast<std::size_t>(p) & mask_;
        noise_[slot] += w * analyzer.sampleAt(source + k * f);
        noisePower_[slot] += w * w;
    }
    // Uneven steps, so the grain rate itself is not heard as a tone.
    return kNoiseStepSeconds * sampleRate_ *
           (1.0 + 0.5 * static_cast<double>(random_.nextBipolar()));
}

void PsolaVoice::render(const PsolaAnalyzer& analyzer, double horizon) noexcept {
    if (synthesisPosition_ < static_cast<double>(emitted_) - analyzer.maxPeriod()) {
        synthesisPosition_ = static_cast<double>(emitted_); // resynchronize after a stall
    }
    const bool plain = std::abs(static_cast<double>(formantRatio_) - 1.0) < kPlainFormant;
    PsolaAnalyzer::Mark mark;
    std::size_t age = 0;
    while (synthesisPosition_ <= horizon &&
           analyzer.nearestAvailableMark(synthesisPosition_, mark, &age)) {
        // Between two marks further apart than their periods (a voice that
        // starts or stops) there is no period to repeat: pass the input on.
        const bool covered = std::abs(synthesisPosition_ - mark.position) <= 1.05 * mark.period;
        if (mark.voiced && covered) {
            const Grain grain = chooseGrain(analyzer, mark, age, synthesisPosition_);
            const double spacing = grain.spacing;
            // Growl: weaken and delay every other pulse, by an amount that
            // wanders so it does not turn into a clean octave.
            const double growl = static_cast<double>(growl_) *
                                 (0.8 + 0.2 * static_cast<double>(random_.nextBipolar()));
            const auto rough = static_cast<double>(roughness_);
            const double weak = 1.0 - 0.75 * growl;
            double level = std::sqrt(2.0 / (1.0 + weak * weak)) *
                           (1.0 + 0.4 * rough * static_cast<double>(random_.nextBipolar()));
            double delay = 0.0;
            weakPulse_ = !weakPulse_;
            if (weakPulse_) {
                level *= weak;
                delay = 0.14 * growl * spacing;
            }
            addVoicedGrain(analyzer, grain, synthesisPosition_ + delay, spacing, level);
            synthesisPosition_ +=
                spacing * (1.0 + 0.09 * rough * static_cast<double>(random_.nextBipolar()));
        } else if (plain) {
            synthesisPosition_ += addPlainGrain(analyzer, synthesisPosition_);
        } else {
            synthesisPosition_ += addNoiseGrain(analyzer, synthesisPosition_);
        }
    }
}

void PsolaVoice::emit(std::span<float> out, std::int64_t start, float gain,
                      bool accumulate) noexcept {
    for (std::size_t i = 0; i < out.size(); ++i) {
        const std::int64_t p = start + static_cast<std::int64_t>(i);
        float v = 0.0F;
        if (p >= 0) {
            float& slot = accumulator_[static_cast<std::size_t>(p) & mask_];
            v = slot;
            slot = 0.0F;
            // Random grains add in power. Below the usual overlap (the edges
            // of a noise stretch) the floor lets them fade instead.
            float& power = noisePower_[static_cast<std::size_t>(p) & mask_];
            if (power > 0.0F) {
                float& noise = noise_[static_cast<std::size_t>(p) & mask_];
                v += noise / std::sqrt(std::max(power, kNoisePowerFloor));
                noise = 0.0F;
                power = 0.0F;
            }
        }
        out[i] = accumulate ? out[i] + gain * v : gain * v;
    }
    emitted_ = std::max(emitted_, start + static_cast<std::int64_t>(out.size()));
}

// ---------------------------------------------------------------------------
// PsolaShifter

void PsolaShifter::prepare(const Config& config) {
    analyzer_.prepare({config.sampleRate, config.minHz, config.maxHz, config.maxBlockSize});
    voice_.prepare(analyzer_);
    maxBlock_ = config.maxBlockSize;
}

void PsolaShifter::reset() noexcept {
    analyzer_.reset();
    voice_.reset();
}

void PsolaShifter::setPitchSemitones(float semitones) noexcept {
    voice_.setPitchRatio(semitonesToRatio(semitones));
}

void PsolaShifter::setFormantSemitones(float semitones) noexcept {
    voice_.setFormantRatio(semitonesToRatio(semitones));
}

void PsolaShifter::process(std::span<float> block) noexcept {
    for (std::size_t pos = 0; pos < block.size(); pos += maxBlock_) {
        const auto chunk = block.subspan(pos, std::min(maxBlock_, block.size() - pos));
        analyzer_.write(chunk);
        const std::int64_t start =
            analyzer_.written() - static_cast<std::int64_t>(chunk.size()) - voice_.latency();
        const auto end = static_cast<double>(start + static_cast<std::int64_t>(chunk.size()));
        voice_.render(analyzer_, end + voice_.lookahead());
        voice_.emit(chunk, start, 1.0F, false);
    }
}

} // namespace vox::dsp

#include "vox/dsp/dynamics.hpp"

#include "vox/dsp/math.hpp"

#include <algorithm>
#include <cmath>

namespace vox::dsp {

// ---------------------------------------------------------------- Compressor

void Compressor::prepare(double sampleRate) {
    sampleRate_ = sampleRate;
    detector_.prepare(sampleRate);
    detector_.setMode(EnvelopeFollower::Mode::Rms);
    // Equal times give the true mean square; dynamics come from the gain smoothing.
    detector_.setTimes(10.0F, 10.0F);
    setTimes(5.0F, 80.0F);
    reset();
}

void Compressor::reset() noexcept {
    detector_.reset();
    reductionDb_ = 0.0F;
}

void Compressor::setTimes(float attackMs, float releaseMs) noexcept {
    attack_ = onePoleCoefficient(attackMs, sampleRate_);
    release_ = onePoleCoefficient(releaseMs, sampleRate_);
}

float Compressor::gainReductionDb(float inputDb) const noexcept {
    const float over = inputDb - thresholdDb_;
    const float slope = 1.0F / ratio_ - 1.0F;
    if (kneeDb_ > 0.0F && std::abs(over) <= kneeDb_ * 0.5F) {
        const float x = over + kneeDb_ * 0.5F;
        return slope * x * x / (2.0F * kneeDb_);
    }
    return over > 0.0F ? slope * over : 0.0F;
}

void Compressor::process(std::span<float> block) noexcept {
    const float makeup = dbToGain(makeupDb_);
    for (float& sample : block) {
        const float level = detector_.processSample(sample);
        const float target = gainReductionDb(gainToDb(level) + 3.01F); // RMS to peak-ish
        const float coeff = target < reductionDb_ ? attack_ : release_;
        reductionDb_ = target + coeff * (reductionDb_ - target);
        sample *= dbToGain(reductionDb_) * makeup;
    }
}

// ---------------------------------------------------------------- Limiter

void Limiter::prepare(double sampleRate, float lookaheadMs) {
    sampleRate_ = sampleRate;
    lookahead_ =
        std::max<std::size_t>(2, static_cast<std::size_t>(std::lround(
                                     static_cast<double>(lookaheadMs) * 0.001 * sampleRate)));
    delay_.assign(lookahead_, 0.0F);
    required_.assign(lookahead_, 1.0F);
    minQueue_.assign(lookahead_ + 1, 0);
    average_.assign(lookahead_, 1.0F);
    release_ = onePoleCoefficient(80.0F, sampleRate);
    reset();
}

void Limiter::reset() noexcept {
    std::fill(delay_.begin(), delay_.end(), 0.0F);
    std::fill(required_.begin(), required_.end(), 1.0F);
    std::fill(average_.begin(), average_.end(), 1.0F);
    averageSum_ = static_cast<double>(lookahead_);
    queueHead_ = 0;
    queueTail_ = 0;
    index_ = 0;
    recompute_ = 0;
    held_ = 1.0F;
    lastGain_ = 1.0F;
}

void Limiter::setCeilingDb(float db) noexcept {
    ceiling_ = dbToGain(std::min(db, 0.0F));
}

void Limiter::setReleaseMs(float ms) noexcept {
    release_ = onePoleCoefficient(std::max(ms, 1.0F), sampleRate_);
}

float Limiter::currentGainDb() const noexcept {
    return gainToDb(lastGain_);
}

void Limiter::process(std::span<float> block) noexcept {
    const std::size_t n = lookahead_;
    const std::size_t qCap = minQueue_.size();
    for (float& sample : block) {
        const float peak = std::abs(sample);
        const float need = peak > ceiling_ ? ceiling_ / peak : 1.0F;

        // Running minimum of `need` over the last n samples (monotonic deque).
        const std::size_t slot = index_ % n;
        required_[slot] = need;
        while (queueHead_ != queueTail_) {
            const std::size_t back = minQueue_[(queueTail_ + qCap - 1) % qCap];
            if (required_[back % n] < need) {
                break;
            }
            queueTail_ = (queueTail_ + qCap - 1) % qCap;
        }
        minQueue_[queueTail_] = index_;
        queueTail_ = (queueTail_ + 1) % qCap;
        while (minQueue_[queueHead_] + n <= index_) {
            queueHead_ = (queueHead_ + 1) % qCap;
        }
        const float windowMin = required_[minQueue_[queueHead_] % n];

        // Release: rise slowly, fall immediately. Never above windowMin.
        held_ = windowMin < held_ ? windowMin : windowMin + release_ * (held_ - windowMin);

        // Moving average over n samples of the held envelope.
        averageSum_ += static_cast<double>(held_) - static_cast<double>(average_[slot]);
        average_[slot] = held_;
        if (++recompute_ >= 4096) { // bound floating-point drift
            recompute_ = 0;
            averageSum_ = 0.0;
            for (const float v : average_) {
                averageSum_ += static_cast<double>(v);
            }
        }
        const auto gain = static_cast<float>(averageSum_ / static_cast<double>(n));

        // Output the sample from n - 1 samples ago.
        const std::size_t outSlot = (index_ + 1) % n;
        const float delayed = delay_[outSlot];
        delay_[slot] = sample;
        lastGain_ = gain;
        sample = std::clamp(delayed * gain, -ceiling_, ceiling_);
        ++index_;
    }
}

// ---------------------------------------------------------------- NoiseGate

void NoiseGate::prepare(double sampleRate) {
    sampleRate_ = sampleRate;
    detector_.prepare(sampleRate);
    detector_.setMode(EnvelopeFollower::Mode::Peak);
    detector_.setTimes(0.5F, 40.0F);
    setTimes(1.0F, 80.0F, 120.0F);
    reset();
}

void NoiseGate::reset() noexcept {
    detector_.reset();
    open_ = false;
    gain_ = dbToGain(rangeDb_);
    holdCounter_ = 0;
}

void NoiseGate::setTimes(float attackMs, float holdMs, float releaseMs) noexcept {
    attack_ = onePoleCoefficient(attackMs, sampleRate_);
    release_ = onePoleCoefficient(releaseMs, sampleRate_);
    holdSamples_ = static_cast<int>(static_cast<double>(holdMs) * 0.001 * sampleRate_);
}

void NoiseGate::process(std::span<float> block) noexcept {
    const float openLevel = dbToGain(thresholdDb_);
    const float closeLevel = dbToGain(thresholdDb_ - hysteresisDb_);
    const float floor = dbToGain(rangeDb_);
    for (float& sample : block) {
        const float level = detector_.processSample(sample);
        if (level >= openLevel) {
            open_ = true;
            holdCounter_ = holdSamples_;
        } else if (open_ && level < closeLevel) {
            if (holdCounter_ > 0) {
                --holdCounter_;
            } else {
                open_ = false;
            }
        }
        const float target = open_ ? 1.0F : floor;
        const float coeff = target > gain_ ? attack_ : release_;
        gain_ = target + coeff * (gain_ - target);
        sample *= gain_;
    }
}

// ---------------------------------------------------------------- DeEsser

namespace {
constexpr float kDamping = 1.414F; // 1/Q of the de-esser's crossover
} // namespace

void DeEsser::prepare(double sampleRate) {
    sampleRate_ = sampleRate;
    for (EnvelopeFollower* follower : {&high_, &voice_}) {
        follower->prepare(sampleRate);
        follower->setMode(EnvelopeFollower::Mode::Rms);
    }
    high_.setTimes(4.0F, 4.0F);
    // The voice's level is remembered across an "s", which has none itself.
    voice_.setTimes(20.0F, 400.0F);
    attack_ = onePoleCoefficient(2.0F, sampleRate);
    release_ = onePoleCoefficient(30.0F, sampleRate);
    setFrequency(5000.0F);
    reset();
}

void DeEsser::reset() noexcept {
    split_.reset();
    high_.reset();
    voice_.reset();
    reductionDb_ = 0.0F;
}

void DeEsser::setFrequency(float hz) noexcept {
    split_.setParameters(std::clamp(hz, 2000.0F, 12000.0F), 1.0F / kDamping);
}

void DeEsser::process(std::span<float> block) noexcept {
    constexpr float kAllowedDb = -13.0F; // high band relative to the voice below it
    for (float& sample : block) {
        const auto bands = split_.processSample(sample);
        const float excess = gainToDb(high_.processSample(bands.high)) -
                             gainToDb(voice_.processSample(bands.low)) - kAllowedDb;
        const float target = -std::clamp(excess, 0.0F, amountDb_);
        const float coeff = target < reductionDb_ ? attack_ : release_;
        reductionDb_ = target + coeff * (reductionDb_ - target);
        // low + k band + high is the input, so this is a high shelf that
        // leaves everything below the crossover untouched.
        const float root = dbToGain(0.5F * reductionDb_);
        sample = bands.low + kDamping * root * bands.band + root * root * bands.high;
    }
}

// ---------------------------------------------------------------- SpeechLevel

bool SpeechActivity::update(float db, float seconds) noexcept {
    constexpr float kSilenceDb = -66.0F;
    constexpr float kActiveRangeDb = 24.0F; // quieter than this below the peak: a pause
    constexpr float kOverNoiseDb = 10.0F;
    constexpr float kFloorRiseDb = 2.0F; // per second
    constexpr float kForgetDb = 3.0F;    // per second of sound above the room noise
    // Digital silence says nothing about the room.
    floorDb_ = std::max(kSilenceDb, std::min(db, floorDb_ + kFloorRiseDb * seconds));
    const bool sound = db > kSilenceDb && db > floorDb_ + kOverNoiseDb;
    if (sound) {
        loudestDb_ -= kForgetDb * seconds;
    }
    loudestDb_ = std::max(loudestDb_, db);
    return db > kSilenceDb && db > loudestDb_ - kActiveRangeDb &&
           (sound || floorDb_ > loudestDb_ - kOverNoiseDb);
}

void SpeechLevel::prepare(double sampleRate) {
    sampleRate_ = sampleRate;
    frame_ = static_cast<std::size_t>(0.02 * sampleRate);
    reset();
}

void SpeechLevel::reset() noexcept {
    sum_ = 0.0;
    count_ = 0;
    speechSeconds_ = 0.0;
    activity_.reset();
    levelDb_ = kReferenceDb;
    gainDb_ = 0.0F;
}

float SpeechLevel::update(std::span<const float> block) noexcept {
    for (const float x : block) {
        sum_ += static_cast<double>(x) * static_cast<double>(x);
        if (++count_ < frame_) {
            continue;
        }
        const float db =
            gainToDb(static_cast<float>(std::sqrt(sum_ / static_cast<double>(frame_))));
        sum_ = 0.0;
        count_ = 0;
        const float frameMs =
            1000.0F * static_cast<float>(static_cast<double>(frame_) / sampleRate_);
        if (!activity_.update(db, 0.001F * frameMs)) {
            continue;
        }
        // Quick for the first words, then over about 5 s of speech.
        const float seconds = speechSeconds_ < 0.6 ? 0.15F : 5.0F;
        speechSeconds_ += static_cast<double>(frameMs) * 0.001;
        levelDb_ += (1.0F - std::exp(-0.001F * frameMs / seconds)) * (db - levelDb_);
        gainDb_ = std::clamp(kReferenceDb - levelDb_, -kMaxGainDb, kMaxGainDb);
    }
    return gainDb_;
}

} // namespace vox::dsp

#pragma once

#include "vox/dsp/noise.hpp"
#include "vox/dsp/pitch_tracker.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <span>
#include <vector>

namespace vox::dsp {

/// How a PSOLA voice chooses its output pitch.
enum class PitchMode {
    Ratio,    ///< Output f0 = input f0 x ratio.
    Fixed,    ///< Output f0 is constant (monotone robot).
    Quantize, ///< Output f0 snaps to the nearest note of a scale (hard tune).
    Register, ///< The speaker's typical f0 moves to a target; the melody around it stays.
};

/// Shared analysis half of the pitch-synchronous overlap-add shifter: input
/// history, pitch tracking, and pitch-mark placement. Several synthesis
/// voices can read the same analysis (harmonizer, choir).
class PsolaAnalyzer {
public:
    struct Config {
        double sampleRate = 48000.0;
        float minHz = 75.0F;
        float maxHz = 800.0F;
        std::size_t maxBlockSize = 2048;
    };

    struct Mark {
        double position = 0.0; ///< Absolute input sample index (fractional).
        double period = 0.0;   ///< Local period in samples.
        bool voiced = false;
    };

    void prepare(const Config& config);
    void reset() noexcept;

    /// Appends input and places every pitch mark the new input allows.
    void write(std::span<const float> input) noexcept;

    /// Number of input samples written so far.
    [[nodiscard]] std::int64_t written() const noexcept { return written_; }
    /// Interpolated input sample at an absolute fractional position.
    [[nodiscard]] float sampleAt(double position) const noexcept;

    /// The same, from the input below / above kSplitHz. The two add up to
    /// sampleAt(). They are known up to splitDelay() samples before written().
    [[nodiscard]] float lowBandAt(double position) const noexcept {
        return read(lowHistory_, position);
    }
    [[nodiscard]] float highBandAt(double position) const noexcept {
        return read(highHistory_, position);
    }
    [[nodiscard]] static constexpr int splitDelay() noexcept { return kSplitHalf; }

    /// Latest mark whose grain (position + period) lies within the written
    /// input, nearest to `position`. Returns false if none is available.
    /// `age` receives how many marks were placed after it (0 = newest).
    [[nodiscard]] bool nearestAvailableMark(double position, Mark& out,
                                            std::size_t* age = nullptr) const noexcept;
    /// The mark `age` marks before the newest, if it is stored and its grain
    /// is fully written.
    [[nodiscard]] bool markByAge(std::size_t age, Mark& out) const noexcept;

    [[nodiscard]] double maxPeriod() const noexcept { return maxPeriod_; }
    [[nodiscard]] double unvoicedPeriod() const noexcept { return unvoicedPeriod_; }
    [[nodiscard]] double sampleRate() const noexcept { return config_.sampleRate; }
    [[nodiscard]] const PitchTracker& tracker() const noexcept { return tracker_; }

private:
    void placeMarks() noexcept;
    void addMark(double position, double period, bool voiced) noexcept;
    /// First mark of a voiced stretch, with the periods before it that the
    /// tracker was too late for.
    void addOnset(double position, double period) noexcept;
    [[nodiscard]] float read(const std::vector<float>& band, double position) const noexcept;
    [[nodiscard]] double correlate(double from, double predicted, int radius, int half,
                                   double* score) const noexcept;
    [[nodiscard]] double onsetPeak(double from, double period) const noexcept;
    [[nodiscard]] float at(std::int64_t index) const noexcept {
        return history_[static_cast<std::size_t>(index) & historyMask_];
    }

    Config config_{};
    PitchTracker tracker_;
    // Below about 1.5 kHz speech is nearly all harmonics; above it breath mixes
    // in and must not be repeated. The synthesis treats the two differently.
    static constexpr double kSplitHz = 1500.0;
    static constexpr int kSplitHalf = 48;
    std::array<float, 2 * kSplitHalf + 1> splitTaps_{};

    std::vector<float> history_;
    std::vector<float> lowHistory_;
    std::vector<float> highHistory_;
    std::size_t historyMask_ = 0;
    std::int64_t written_ = 0;
    double maxPeriod_ = 640.0;
    double minPeriod_ = 60.0;
    double unvoicedPeriod_ = 240.0;

    static constexpr std::size_t kMarkCapacity = 1024;
    std::array<Mark, kMarkCapacity> marks_{};
    std::size_t markHead_ = 0;  // index of the next mark to write
    std::size_t markCount_ = 0; // marks currently stored
    double lastMark_ = 0.0;
    bool lastVoiced_ = false;
    double voicedPeriod_ = 240.0;
    int followed_ = 0; ///< Periods placed since the tracker lost the voice.
};

/// Synthesis half: overlap-adds two-period grains at the target period.
/// Formants move independently by resampling each grain before it is added.
///
/// Repeating a grain unchanged makes its breath noise periodic, which is
/// heard as buzz. Two measures keep the noise noisy:
/// * A voiced grain blends the harmonics of the two input periods around it.
///   Above 1.5 kHz it splits a period into the mean of the last three (voice)
///   and the remainder (breath), and a repeated remainder gets a random sign.
/// * Unvoiced sounds (s, sh, f) with moved formants are rebuilt from many
///   short grains at random offsets, normalized by their summed power.
class PsolaVoice {
public:
    void prepare(const PsolaAnalyzer& analyzer);
    void reset() noexcept;

    void setPitchMode(PitchMode mode) noexcept { mode_ = mode; }
    /// Pitch ratio (Ratio mode) or transposition applied after the mode's
    /// mapping (Fixed and Quantize modes).
    void setPitchRatio(float ratio) noexcept;
    void setFormantRatio(float ratio) noexcept;
    void setFixedFrequency(float hz) noexcept { fixedHz_ = hz; }
    /// Register mode: where the speaker's typical pitch lands, in Hz.
    void setRegisterTarget(float hz) noexcept { registerHz_ = hz; }
    /// Register mode: the speaker's typical pitch as learned so far, in Hz.
    [[nodiscard]] double learnedRegisterHz() const noexcept;
    /// Register mode: how much of the speaker's melody to keep (1 = all of it,
    /// 0 = monotone, above 1 = livelier).
    void setMelody(float amount) noexcept { melody_ = amount; }
    /// Vocal-cord growl, 0 to 1: every other pulse comes weaker and late, as
    /// when the false vocal folds join in. Adds a rough octave below.
    void setGrowl(float amount) noexcept { growl_ = amount; }
    /// Irregular pulses, 0 to 1: a hoarse, gravelly voice.
    void setRoughness(float amount) noexcept { roughness_ = amount; }
    /// Scale as a 12-bit mask of allowed pitch classes relative to `key`
    /// (bit 0 = key). `retuneMs` 0 snaps instantly.
    void setScale(int key, std::uint16_t mask, float retuneMs) noexcept;

    /// Renders grains centred up to `horizon` (absolute position). Rendering
    /// lazily, just ahead of emission, lets each grain use the pitch mark
    /// nearest to its own time, so the delay stays equal to latency().
    void render(const PsolaAnalyzer& analyzer, double horizon) noexcept;

    /// Adds (or writes) output samples for absolute positions
    /// [start, start + out.size()) and clears them from the accumulator.
    void emit(std::span<float> out, std::int64_t start, float gain, bool accumulate) noexcept;

    /// How far ahead of the last emitted sample render() has to work.
    [[nodiscard]] double lookahead() const noexcept { return lookahead_; }
    /// Different voices over one analysis need different noise.
    void setNoiseSeed(std::uint32_t seed) noexcept { noiseSeed_ = seed; }

    /// Fixed delay between input and output.
    [[nodiscard]] std::int64_t latency() const noexcept { return latency_; }
    /// Output samples lost because a grain arrived after they were emitted
    /// (should stay 0; exposed for tests).
    [[nodiscard]] std::int64_t lateSamples() const noexcept { return lateSamples_; }

private:
    [[nodiscard]] double targetRatio(double inputPeriod, double spacingHint) noexcept;
    struct Grain {
        double low[2] = {0.0, 0.0};   ///< Input centres of the two blended periods.
        double blend = 0.0;           ///< 0 = only low[0], 1 = only low[1].
        std::array<double, 3> high{}; ///< Input centres of the band above the split.
        std::array<float, 3> highWeight{1.0F, 0.0F, 0.0F};
        std::size_t highCount = 1;
        double period = 0.0;
        double spacing = 0.0; ///< Distance to the next grain in the output.
    };
    [[nodiscard]] Grain chooseGrain(const PsolaAnalyzer& analyzer, const PsolaAnalyzer::Mark& mark,
                                    std::size_t age, double centre) noexcept;
    void addVoicedGrain(const PsolaAnalyzer& analyzer, const Grain& grain, double centre,
                        double outputSpacing, double level) noexcept;
    /// Copies the input at the grain's own time; returns the distance to the
    /// next one.
    double addPlainGrain(const PsolaAnalyzer& analyzer, double centre) noexcept;
    /// Adds one short grain of noise; returns the distance to the next one.
    double addNoiseGrain(const PsolaAnalyzer& analyzer, double centre) noexcept;
    /// First output sample a grain may still write to.
    [[nodiscard]] std::int64_t clampStart(double start) noexcept;

    std::vector<float> accumulator_;
    std::vector<float> noise_;      ///< Sum of the random noise grains.
    std::vector<float> noisePower_; ///< Sum of their squared windows.
    FastRandom random_;
    double lastPeriod_ = -1.0; ///< Input period the last voiced grain was made of.
    std::size_t mask_ = 0;
    std::int64_t latency_ = 0;
    double lookahead_ = 0.0;
    std::uint32_t noiseSeed_ = 0x9E3779B9U;
    double sampleRate_ = 48000.0;
    double synthesisPosition_ = 0.0;
    std::int64_t emitted_ = 0;
    std::int64_t lateSamples_ = 0;

    PitchMode mode_ = PitchMode::Ratio;
    float pitchRatio_ = 1.0F;
    float formantRatio_ = 1.0F;
    float fixedHz_ = 110.0F;
    int key_ = 0;
    std::uint16_t scaleMask_ = 0x0FFF;
    float retuneMs_ = 0.0F;
    double currentNote_ = -1.0;
    float registerHz_ = 210.0F;
    float melody_ = 1.0F;
    float growl_ = 0.0F;
    float roughness_ = 0.0F;
    bool weakPulse_ = false;
    double registerLog2_ = -1.0; ///< log2 of the learned typical pitch; < 0 until voiced input
    double registerSeconds_ = 0.0;
    double lastRatio_ = 1.0;
};

/// Formant-preserving pitch shifter with independent formant control and a
/// fixed latency of about two of the longest expected pitch periods.
class PsolaShifter {
public:
    struct Config {
        double sampleRate = 48000.0;
        float minHz = 75.0F;
        float maxHz = 800.0F;
        std::size_t maxBlockSize = 2048;
    };

    void prepare(const Config& config);
    void reset() noexcept;

    void setPitchSemitones(float semitones) noexcept;
    void setFormantSemitones(float semitones) noexcept;
    void setPitchMode(PitchMode mode) noexcept { voice_.setPitchMode(mode); }
    void setFixedFrequency(float hz) noexcept { voice_.setFixedFrequency(hz); }
    void setRegisterTarget(float hz) noexcept { voice_.setRegisterTarget(hz); }
    void setMelody(float amount) noexcept { voice_.setMelody(amount); }
    void setGrowl(float amount) noexcept { voice_.setGrowl(amount); }
    void setRoughness(float amount) noexcept { voice_.setRoughness(amount); }
    void setScale(int key, std::uint16_t mask, float retuneMs) noexcept {
        voice_.setScale(key, mask, retuneMs);
    }

    void process(std::span<float> block) noexcept;
    [[nodiscard]] std::size_t latencySamples() const noexcept {
        return static_cast<std::size_t>(voice_.latency());
    }
    [[nodiscard]] const PsolaAnalyzer& analyzer() const noexcept { return analyzer_; }
    [[nodiscard]] const PsolaVoice& voice() const noexcept { return voice_; }

private:
    PsolaAnalyzer analyzer_;
    PsolaVoice voice_;
    std::size_t maxBlock_ = 2048;
};

} // namespace vox::dsp

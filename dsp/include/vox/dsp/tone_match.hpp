#pragma once

#include "vox/dsp/biquad.hpp"
#include "vox/dsp/dynamics.hpp"
#include "vox/dsp/meters.hpp"

#include <array>
#include <cstddef>
#include <span>

namespace vox::dsp {

/// Evens out what a microphone does to a voice. Learns the long-term tone of
/// the speech that passes through and equalizes it toward the tone of natural
/// speech: a thin headset gains warmth, a boomy one loses it. Follows only
/// speech, slowly, so single words keep their character. No latency.
class ToneMatch {
public:
    static constexpr std::size_t kBands = 8;
    enum class Target { Feminine, Masculine };
    using Bands = std::array<double, kBands>;

    void prepare(double sampleRate);
    void reset() noexcept;
    void setTarget(Target target) noexcept { target_ = target; }
    /// Share of the difference to correct, 0 to 1.
    void setAmount(float amount) noexcept { amount_ = static_cast<double>(amount); }
    void process(std::span<float> block) noexcept;

    /// Learned tone in dB per band, relative to the mean of all bands.
    [[nodiscard]] Bands learnedDb() const noexcept;
    /// Correction applied now, in dB per band.
    [[nodiscard]] const Bands& gainsDb() const noexcept { return gains_; }

private:
    void endFrame() noexcept;
    void updateFilters() noexcept;

    double sampleRate_ = 48000.0;
    Target target_ = Target::Feminine;
    double amount_ = 1.0;
    std::array<std::array<Biquad, 2>, kBands> analysis_{};
    std::array<Biquad, kBands> filters_{};
    KWeighting weightIn_;               ///< Ear weighting for the loudness before
    KWeighting weightOut_;              ///< and after the filters.
    std::array<Bands, kBands> solve_{}; ///< Wanted dB per band to filter gains.
    Bands frame_{};                     ///< Band energy of the current frame.
    Bands tone_{};                      ///< Learned level per band, in dB.
    Bands gains_{};
    double frameTotal_ = 0.0; ///< Energy of the current frame.
    double frameIn_ = 0.0;    ///< Weighted energy before and
    double frameOut_ = 0.0;   ///< after the filters.
    double powerIn_ = 0.0;    ///< The same, averaged over recent speech.
    double powerOut_ = 0.0;
    std::size_t frameCount_ = 0;
    std::size_t frameLength_ = 960;
    SpeechActivity activity_;
    double seconds_ = 0.0; ///< Speech heard so far.
    double level_ = 1.0;
    double levelStep_ = 0.0;
};

} // namespace vox::dsp

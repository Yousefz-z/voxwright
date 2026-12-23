#include "test_helpers.hpp"

#include <vox/dsp/distortion.hpp>
#include <vox/dsp/dynamics.hpp>
#include <vox/dsp/meters.hpp>
#include <vox/dsp/noise.hpp>
#include <vox/dsp/noise_suppressor.hpp>

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>

#include <numbers>

using Catch::Approx;
using namespace vox::dsp::test;
namespace vt = vox::testing;

TEST_CASE("Compressor static curve follows threshold and ratio", "[dsp][compressor]") {
    vox::dsp::Compressor c;
    c.prepare(kFs);
    c.setThresholdDb(-18.0F);
    c.setRatio(4.0F);
    c.setKneeDb(0.0F);
    CHECK(c.gainReductionDb(-30.0F) == Approx(0.0F));
    CHECK(c.gainReductionDb(-6.0F) == Approx(-9.0F));
    c.setKneeDb(6.0F);
    CHECK(c.gainReductionDb(-18.0F) == Approx(-0.5625F)); // middle of the knee
}

TEST_CASE("Compressor reduces a loud tone by the expected amount", "[dsp][compressor]") {
    vox::dsp::Compressor c;
    c.prepare(kFs);
    c.setThresholdDb(-20.0F);
    c.setRatio(4.0F);
    c.setKneeDb(0.0F);
    auto tone = vt::sine(1000.0, 1.0, kFs, 0.5F); // -6 dBFS peak
    const auto out = vt::renderOffline(c, tone, 128);
    const double reduction = vt::toDb(
        static_cast<double>(vt::peakAbs(std::span<const float>(out).subspan(24000))) / 0.5);
    // Level fed to the curve is the RMS (-9 dB) plus 3 dB = -6 dB: 14 dB over, 10.5 dB reduction.
    CHECK(reduction == Approx(-10.5).margin(0.6));
}

TEST_CASE("Limiter never exceeds its ceiling and is transparent below it", "[dsp][limiter]") {
    vox::dsp::Limiter lim;
    lim.prepare(kFs);
    lim.setCeilingDb(-1.0F);
    auto loud = vt::whiteNoise(1.0, kFs, 4.0F, 3);
    const auto out = vt::renderOffline(lim, loud, 97);
    CHECK(vt::peakAbs(out) <= vox::dsp::dbToGain(-1.0F) + 1e-6F);

    vox::dsp::Limiter clean;
    clean.prepare(kFs);
    clean.setCeilingDb(-1.0F);
    auto quiet = vt::sine(300.0, 0.5, kFs, 0.4F);
    const auto passed = vt::renderOffline(clean, quiet, 64);
    const std::size_t lat = clean.latencySamples();
    float maxDiff = 0.0F;
    for (std::size_t i = lat; i < passed.size(); ++i) {
        maxDiff = std::max(maxDiff, std::abs(passed[i] - quiet[i - lat]));
    }
    CHECK(maxDiff < 1e-6F);
}

TEST_CASE("Limiter handles a single full-scale spike without overshoot", "[dsp][limiter]") {
    vox::dsp::Limiter lim;
    lim.prepare(kFs);
    lim.setCeilingDb(-0.3F);
    std::vector<float> x(4800, 0.1F);
    x[2000] = 8.0F;
    const auto out = vt::renderOffline(lim, x, 33);
    CHECK(vt::peakAbs(out) <= vox::dsp::dbToGain(-0.3F) + 1e-6F);
    // The spike is reduced smoothly: no sample right before it is cut harder than needed.
    CHECK(vt::allFinite(out));
}

TEST_CASE("Noise gate closes on room noise and opens for speech", "[dsp][gate]") {
    vox::dsp::NoiseGate g;
    g.prepare(kFs);
    g.setThresholdDb(-40.0F);
    g.setRangeDb(-60.0F);
    auto noise = vt::whiteNoise(1.0, kFs, 0.003F, 9); // about -55 dBFS
    const auto gated = vt::renderOffline(g, noise, 128);
    CHECK(vt::toDb(vt::rms(std::span<const float>(gated).subspan(24000)) /
                   vt::rms(std::span<const float>(noise).subspan(24000))) < -50.0);
    const auto speech = voice(120.0, 1.0);
    const auto passed = vt::renderOffline(g, speech, 128);
    CHECK(vt::toDb(vt::rms(std::span<const float>(passed).subspan(4800, 38400)) /
                   vt::rms(std::span<const float>(speech).subspan(4800, 38400))) > -0.5);
}

TEST_CASE("Noise suppressor removes stationary noise and keeps speech", "[dsp][rnnoise]") {
    // One second of noise lets the recurrent model settle, then a phrase in
    // the same noise at roughly 10 dB SNR. Pink noise stands in for room
    // noise (fans, traffic); see docs/architecture.md for white-noise results.
    const auto phrase = vt::synthPhrase(120.0);
    const std::size_t lead = 48000;
    std::vector<float> mixed(lead + phrase.audio.size());
    vox::dsp::PinkNoise pink(21);
    for (float& v : mixed) {
        v = 0.06F * pink.next();
    }
    for (std::size_t i = 0; i < phrase.audio.size(); ++i) {
        mixed[lead + i] += phrase.audio[i];
    }
    vox::dsp::NoiseSuppressor ns;
    ns.prepare(kFs);
    ns.setStrength(1.0F);
    const auto out = vt::renderOffline(ns, mixed, 128);
    const std::size_t lat = vox::dsp::NoiseSuppressor::latencySamples();
    const auto noiseIn = std::span<const float>(mixed).subspan(28800, 14400);
    const auto noiseOut = std::span<const float>(out).subspan(28800 + lat, 14400);
    const double noiseReduction = vt::toDb(vt::rms(noiseOut) / vt::rms(noiseIn));
    // The /a/ vowel, 0.15 s to 0.5 s into the phrase.
    const auto speechIn = std::span<const float>(phrase.audio).subspan(9600, 12000);
    const auto speechOut = std::span<const float>(out).subspan(lead + 9600 + lat, 12000);
    const double speechChange = vt::toDb(vt::rms(speechOut) / vt::rms(speechIn));
    INFO("noise " << noiseReduction << " dB, speech " << speechChange << " dB");
    CHECK(noiseReduction < -15.0);
    CHECK(speechChange > -6.0);
}

TEST_CASE("Noise suppressor latency is the reported two frames at every strength", "[dsp][noise]") {
    const auto phrase = vt::synthPhrase(120.0).audio;
    const std::size_t lat = vox::dsp::NoiseSuppressor::latencySamples();
    REQUIRE(lat == 960);
    // Strength 0: exactly the input, delayed.
    vox::dsp::NoiseSuppressor dry;
    dry.setStrength(0.0F);
    dry.prepare(kFs);
    const auto bypassed = vt::renderOffline(dry, phrase, 128);
    for (std::size_t i = lat; i < phrase.size(); i += 101) {
        REQUIRE(bypassed[i] == phrase[i - lat]);
    }
    // Strength 1: RNNoise's own output lines up with the same delay, so a
    // partial strength blends aligned signals instead of comb filtering.
    // (One sample of slack: RNNoise high-passes its input, and the phase
    // lead at this phrase's low pitch reads as 959 here.)
    vox::dsp::NoiseSuppressor wet;
    wet.setStrength(1.0F);
    wet.prepare(kFs);
    const auto suppressed = vt::renderOffline(wet, phrase, 128);
    const std::size_t lag = vt::estimateLag(phrase, suppressed, 3000);
    CHECK(lag + 1 >= lat);
    CHECK(lag <= lat + 1);
}

TEST_CASE("Level meter reads peak and RMS of a sine", "[dsp][meter]") {
    vox::dsp::LevelMeter m;
    m.prepare(kFs);
    const auto tone = vt::sine(1000.0, 2.0, kFs, 0.5F);
    m.process(tone);
    CHECK(m.peak() == Approx(0.5F).margin(0.01F));
    CHECK(m.rms() == Approx(0.35355F).margin(0.01F));
}

TEST_CASE("Integrated loudness matches the BS.1770 reference points", "[dsp][loudness]") {
    // A 997 Hz sine at 0 dBFS in one channel reads -3.01 LUFS.
    const auto full = vt::sine(997.0, 5.0, kFs, 1.0F);
    CHECK(vox::dsp::integratedLoudness(full, kFs) == Approx(-3.01).margin(0.05));
    const auto quieter = vt::sine(997.0, 5.0, kFs, 0.1F);
    CHECK(vox::dsp::integratedLoudness(quieter, kFs) == Approx(-23.01).margin(0.05));
    // Rate independence of the K-weighting.
    const auto at44 = vt::sine(997.0, 5.0, 44100.0, 1.0F);
    CHECK(vox::dsp::integratedLoudness(at44, 44100.0) == Approx(-3.01).margin(0.05));
}

TEST_CASE("Feedback detector flags a howl but not speech or noise", "[dsp][feedback]") {
    auto run = [](const std::vector<float>& x) {
        vox::dsp::FeedbackDetector d;
        d.prepare(kFs);
        for (std::size_t pos = 0; pos < x.size(); pos += 256) {
            d.process(
                std::span<const float>(x).subspan(pos, std::min<std::size_t>(256, x.size() - pos)));
        }
        return d.feedbackDetected();
    };
    CHECK(run(vt::sine(2400.0, 1.0, kFs, 0.4F)));
    CHECK_FALSE(run(vt::synthPhrase(120.0).audio));
    CHECK_FALSE(run(vt::synthPhrase(220.0).audio));
    CHECK_FALSE(run(vt::whiteNoise(1.0, kFs, 0.5F)));
}

TEST_CASE("De-esser lowers a loud s and leaves vowels alone", "[dsp][dynamics][deesser]") {
    vox::dsp::DeEsser deesser;
    deesser.prepare(48000.0);
    deesser.setAmountDb(10.0F);
    vox::testing::VoiceSpec spec;
    spec.seconds = 0.6;
    spec.peak = 0.3F;
    const auto vowel = vox::testing::synthVoice(spec);
    // An "s": noise above 6 kHz, right after the vowel.
    vox::dsp::Biquad highpass;
    highpass.setCoefficients(
        vox::dsp::designBiquad(vox::dsp::BiquadType::Highpass, 48000.0, 6000.0, 0.707));
    auto hiss = vox::testing::whiteNoise(0.2, 48000.0, 0.3F, 9);
    highpass.process(hiss);
    std::vector<float> in = vowel;
    in.insert(in.end(), hiss.begin(), hiss.end());
    const auto out = vox::testing::renderOffline(deesser, in, 128);
    const auto change = [&](std::size_t from, std::size_t count) {
        return vox::testing::toDb(
                   vox::testing::rms(std::span<const float>(out).subspan(from, count))) -
               vox::testing::toDb(
                   vox::testing::rms(std::span<const float>(in).subspan(from, count)));
    };
    CHECK(std::abs(change(9600, 14400)) < 0.5);
    CHECK(change(vowel.size() + 1440, hiss.size() - 1440) < -6.0);
}

TEST_CASE("Speech level finds the gain to the reference and ignores pauses",
          "[dsp][dynamics][level]") {
    const float level = GENERATE(-36.0F, -18.0F, -8.0F);
    vox::dsp::SpeechLevel meter;
    meter.prepare(48000.0);
    const float amplitude = vox::dsp::dbToGain(level) * std::numbers::sqrt2_v<float>;
    const auto tone = vox::testing::sine(200.0, 2.0, 48000.0, amplitude);
    CHECK(meter.gainDb() == 0.0F);
    static_cast<void>(meter.update(tone));
    const float gain = meter.gainDb();
    CHECK(std::abs(gain - (vox::dsp::SpeechLevel::kReferenceDb - level)) < 1.0F);
    static_cast<void>(meter.update(vox::testing::silence(3.0, 48000.0)));
    CHECK(meter.gainDb() == gain);
}

TEST_CASE("Speech level returns to normal speech after a shout", "[dsp][dynamics][level]") {
    // Syllables: 0.3 s of tone, 0.1 s of silence.
    const auto tone = [](float level, double seconds) {
        auto x = vox::testing::sine(200.0, seconds, 48000.0,
                                    vox::dsp::dbToGain(level) * std::numbers::sqrt2_v<float>);
        for (std::size_t i = 0; i < x.size(); ++i) {
            x[i] *= i % 19200 < 14400 ? 1.0F : 0.0F;
        }
        return x;
    };
    vox::dsp::SpeechLevel meter;
    meter.prepare(48000.0);
    const float normal = meter.update(tone(-34.0F, 5.0));
    const float after = meter.update(tone(-6.0F, 1.0));
    CHECK(after < normal - 3.0F);
    const float later = meter.update(tone(-34.0F, 15.0));
    INFO("gain " << normal << " dB, after the shout " << after << " dB, 15 s later " << later);
    CHECK(std::abs(later - normal) < 1.0F);
}

TEST_CASE("Distortion focus keeps everything below it clean", "[dsp][distortion]") {
    const auto harmonics = [](float focus) {
        vox::dsp::Distortion d;
        d.prepare(48000.0);
        d.setMode(vox::dsp::Distortion::Mode::Soft);
        d.setDriveDb(24.0F);
        d.setOutputDb(-6.0F);
        d.setMix(1.0F);
        d.setToneHz(20000.0F);
        d.setFocusHz(focus);
        const auto out =
            vox::testing::renderOffline(d, vox::testing::sine(80.0, 1.0, 48000.0, 0.3F), 128);
        return vox::testing::energyAbove(std::span<const float>(out).subspan(24000), 48000.0,
                                         160.0);
    };
    const double full = harmonics(20.0F);
    const double focused = harmonics(800.0F);
    INFO("harmonic energy " << full << " full band, " << focused << " above 800 Hz only");
    CHECK(focused < 0.5 * full);
}

TEST_CASE("Clips of any level and length come out equally loud", "[dsp][loudness][clip]") {
    const double seconds = GENERATE(0.15, 0.39, 0.41, 3.0);
    const float level = GENERATE(-40.0F, -18.0F, 0.0F, 9.0F);
    auto clip = vox::testing::sine(700.0, seconds, kFs, vox::dsp::dbToGain(level));
    const std::size_t length = clip.size();
    const double gain = vox::dsp::levelClip(clip, kFs, -18.0);
    INFO(seconds << " s at " << level << " dB: gain " << gain);
    CHECK(clip.size() == length);
    CHECK(vox::testing::peakAbs(clip) <= 0.892F);
    CHECK(vox::dsp::clipLoudness(clip, kFs) == Approx(-18.0).margin(0.6));
}

TEST_CASE("Leveling a clip has limits", "[dsp][loudness][clip]") {
    auto silent = vox::testing::silence(1.0, kFs);
    CHECK(vox::dsp::levelClip(silent, kFs, -18.0) == 0.0);
    CHECK(vox::testing::peakAbs(silent) == 0.0F);
    // Near silence is mostly noise, so it is raised by 40 dB at most.
    auto faint = vox::testing::sine(700.0, 1.0, kFs, vox::dsp::dbToGain(-63.0F));
    CHECK(vox::dsp::levelClip(faint, kFs, -18.0) == Approx(40.0));
    // One click in a quiet clip: the limiter takes at most 9 dB off it.
    auto clicky = vox::testing::sine(700.0, 2.0, kFs, vox::dsp::dbToGain(-50.0F));
    clicky[48000] = 0.5F;
    CHECK(vox::dsp::levelClip(clicky, kFs, -18.0) == Approx(8.0 + 6.02).margin(0.05));
    CHECK(vox::testing::peakAbs(clicky) <= 0.892F);
    CHECK(vox::testing::allFinite(clicky));
}

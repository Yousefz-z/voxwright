#include <vox/dsp/biquad.hpp>
#include <vox/dsp/psola.hpp>
#include <vox/dsp/spectral_shifter.hpp>
#include <vox/testing/alloc_trap.hpp>
#include <vox/testing/analysis.hpp>
#include <vox/testing/render.hpp>
#include <vox/testing/signals.hpp>

#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>

#include <algorithm>
#include <cmath>
#include <span>
#include <vector>

namespace {

constexpr double kFs = 48000.0;

std::vector<float> voiceAt(double f0, double seconds = 1.6,
                           const vox::testing::Vowel& vowel = vox::testing::vowelA()) {
    vox::testing::VoiceSpec spec;
    spec.f0Hz = f0;
    spec.seconds = seconds;
    spec.vowel = vowel;
    spec.peak = 0.5F;
    return vox::testing::synthVoice(spec);
}

/// Steady-state part of an output: skips latency plus settling time.
std::span<const float> steady(const std::vector<float>& out, std::size_t latency) {
    const std::size_t start = latency + static_cast<std::size_t>(0.3 * kFs);
    const std::size_t end = out.size() - static_cast<std::size_t>(0.1 * kFs);
    return std::span<const float>(out).subspan(start, end - start);
}

template <class Shifter>
std::vector<float> run(Shifter& shifter, const std::vector<float>& in, std::size_t block = 128) {
    return vox::testing::renderOffline(shifter, in, block);
}

vox::dsp::PsolaShifter makePsola() {
    vox::dsp::PsolaShifter s;
    s.prepare({kFs, 75.0F, 800.0F, 2048});
    return s;
}

vox::dsp::SpectralShifter
makeSpectral(vox::dsp::SpectralShifter::Quality q = vox::dsp::SpectralShifter::Quality::Balanced) {
    vox::dsp::SpectralShifter s;
    s.prepare({kFs, 2048, q});
    return s;
}

/// First two formant peaks of the LPC envelope (F1, F2).
std::vector<double> firstFormants(std::span<const float> x) {
    const auto env = vox::testing::lpcEnvelopeDb(x, kFs, 44, 2048);
    auto peaks = vox::testing::envelopePeaksHz(env, kFs, 6);
    std::erase_if(peaks, [](double hz) { return hz < 200.0; });
    peaks.resize(std::min<std::size_t>(peaks.size(), 2));
    return peaks;
}

} // namespace

TEST_CASE("PSOLA shifts pitch to within 5 cents", "[dsp][psola][pitch]") {
    const double f0 = GENERATE(100.0, 180.0, 260.0);
    const double semitones = GENERATE(-12.0, -7.0, -3.0, 4.0, 7.0, 12.0);
    auto shifter = makePsola();
    shifter.setPitchSemitones(static_cast<float>(semitones));
    const auto out = run(shifter, voiceAt(f0));
    const double expected = f0 * std::exp2(semitones / 12.0);
    const auto est =
        vox::testing::estimateF0(steady(out, shifter.latencySamples()), kFs, 40.0, 1100.0);
    const double error = vox::testing::centsBetween(est.hz, expected);
    INFO("f0 " << f0 << " shift " << semitones << " -> " << est.hz << " Hz (" << error
               << " cents)");
    CHECK(std::abs(error) < 5.0);
    CHECK(shifter.voice().lateSamples() == 0);
    CHECK(vox::testing::allFinite(out));
}

TEST_CASE("PSOLA keeps formants in place when shifting pitch", "[dsp][psola][formant]") {
    const double semitones = GENERATE(-5.0, 5.0);
    auto shifter = makePsola();
    shifter.setPitchSemitones(static_cast<float>(semitones));
    const auto in = voiceAt(120.0);
    const auto out = run(shifter, in);
    const auto before = firstFormants(steady(in, 0));
    const auto after = firstFormants(steady(out, shifter.latencySamples()));
    REQUIRE(before.size() == 2);
    REQUIRE(after.size() == 2);
    INFO("F1 " << before[0] << " -> " << after[0] << ", F2 " << before[1] << " -> " << after[1]);
    CHECK(std::abs(after[0] / before[0] - 1.0) < 0.10);
    CHECK(std::abs(after[1] / before[1] - 1.0) < 0.08);
}

TEST_CASE("PSOLA formant control moves formants without changing pitch", "[dsp][psola][formant]") {
    auto shifter = makePsola();
    shifter.setFormantSemitones(3.0F);
    const auto in = voiceAt(110.0);
    const auto out = run(shifter, in);
    const auto o = steady(out, shifter.latencySamples());
    const auto est = vox::testing::estimateF0(o, kFs, 40.0, 1100.0);
    CHECK(std::abs(vox::testing::centsBetween(est.hz, 110.0)) < 5.0);
    const auto before = firstFormants(steady(in, 0));
    const auto after = firstFormants(o);
    REQUIRE(before.size() == 2);
    REQUIRE(after.size() == 2);
    const double expected = std::exp2(3.0 / 12.0);
    INFO("F1 " << before[0] << " -> " << after[0] << ", F2 " << before[1] << " -> " << after[1]);
    CHECK(std::abs(after[1] / before[1] / expected - 1.0) < 0.08);
}

TEST_CASE("PSOLA latency matches the reported value", "[dsp][psola][latency]") {
    auto shifter = makePsola();
    // Aperiodic input so the cross-correlation has a single peak.
    const auto in = vox::testing::whiteNoise(1.0, kFs, 0.3F, 11);
    const auto out = run(shifter, in);
    const auto lag =
        vox::testing::estimateLag(std::span<const float>(in).subspan(0, 30000),
                                  std::span<const float>(out).subspan(0, 30000 + 4000), 3000);
    INFO("measured " << lag << ", reported " << shifter.latencySamples());
    CHECK(std::abs(static_cast<long>(lag) - static_cast<long>(shifter.latencySamples())) <= 2);
}

TEST_CASE("PSOLA keeps the output level close to the input level", "[dsp][psola][level]") {
    const double semitones = GENERATE(-12.0, -5.0, 0.0, 5.0, 12.0);
    auto shifter = makePsola();
    shifter.setPitchSemitones(static_cast<float>(semitones));
    const auto in = voiceAt(130.0);
    const auto out = run(shifter, in);
    const double inDb = vox::testing::toDb(vox::testing::rms(steady(in, 0)));
    const double outDb =
        vox::testing::toDb(vox::testing::rms(steady(out, shifter.latencySamples())));
    INFO("shift " << semitones << ": " << inDb << " dB -> " << outDb << " dB");
    CHECK(std::abs(outDb - inDb) < 3.0);
}

TEST_CASE("PSOLA works with irregular callback sizes", "[dsp][psola]") {
    auto shifter = makePsola();
    shifter.setPitchSemitones(-4.0F);
    const auto in = voiceAt(150.0);
    const auto out = vox::testing::renderOfflineIrregular(shifter, in, 700);
    const auto est =
        vox::testing::estimateF0(steady(out, shifter.latencySamples()), kFs, 40.0, 1100.0);
    CHECK(std::abs(vox::testing::centsBetween(est.hz, 150.0 * std::exp2(-4.0 / 12.0))) < 5.0);
    CHECK(shifter.voice().lateSamples() == 0);
}

TEST_CASE("PSOLA fixed mode turns a glide into a monotone", "[dsp][psola][robot]") {
    auto shifter = makePsola();
    shifter.setPitchMode(vox::dsp::PitchMode::Fixed);
    shifter.setFixedFrequency(110.0F);
    vox::testing::VoiceSpec spec;
    spec.f0Hz = 100.0;
    spec.f0EndHz = 160.0;
    spec.seconds = 1.6;
    const auto out = run(shifter, vox::testing::synthVoice(spec));
    const auto track =
        vox::testing::f0Track(steady(out, shifter.latencySamples()), kFs, 50.0, 400.0);
    std::size_t within = 0;
    std::size_t voiced = 0;
    for (const double f : track) {
        if (f > 0.0) {
            ++voiced;
            within += std::abs(vox::testing::centsBetween(f, 110.0)) < 10.0 ? 1U : 0U;
        }
    }
    REQUIRE(voiced > 50);
    CHECK(static_cast<double>(within) / static_cast<double>(voiced) > 0.95);
}

TEST_CASE("PSOLA quantize mode snaps to the scale", "[dsp][psola][tune]") {
    auto shifter = makePsola();
    shifter.setPitchMode(vox::dsp::PitchMode::Quantize);
    constexpr std::uint16_t kMajor = 0b101010110101; // C D E F G A B
    shifter.setScale(0, kMajor, 0.0F);
    vox::testing::VoiceSpec spec;
    spec.f0Hz = 196.0;    // G3
    spec.f0EndHz = 246.9; // B3, glides through G#, A, A#
    spec.seconds = 2.0;
    const auto out = run(shifter, vox::testing::synthVoice(spec));
    const auto track =
        vox::testing::f0Track(steady(out, shifter.latencySamples()), kFs, 80.0, 500.0);
    std::size_t onScale = 0;
    std::size_t voiced = 0;
    for (const double f : track) {
        if (f <= 0.0) {
            continue;
        }
        ++voiced;
        const double note = 69.0 + 12.0 * std::log2(f / 440.0);
        const double nearest = std::round(note);
        const int pc = (static_cast<int>(nearest) % 12 + 12) % 12;
        const bool inScale = ((kMajor >> pc) & 1) != 0;
        onScale += (inScale && std::abs(note - nearest) < 0.15) ? 1U : 0U;
    }
    REQUIRE(voiced > 50);
    CHECK(static_cast<double>(onScale) / static_cast<double>(voiced) > 0.9);
}

TEST_CASE("PSOLA register mode moves any speaker to the target and keeps the melody",
          "[dsp][psola][register]") {
    // The same phrase from a deep, a medium, and a light speaking voice,
    // twice in a row; measured over the second time, once the register is
    // learned.
    const auto spreadSemitones = [](const std::vector<double>& track) {
        std::vector<double> st;
        for (const double f : track) {
            if (f > 0.0) {
                st.push_back(12.0 * std::log2(f));
            }
        }
        std::sort(st.begin(), st.end());
        return st.empty() ? 0.0 : st[st.size() * 9 / 10] - st[st.size() / 10];
    };
    for (const double base : {95.0, 120.0, 150.0}) {
        auto shifter = makePsola();
        shifter.setPitchMode(vox::dsp::PitchMode::Register);
        shifter.setRegisterTarget(210.0F);
        const auto phrase = vox::testing::synthPhrase(base, kFs);
        std::vector<float> in = phrase.audio;
        in.insert(in.end(), phrase.audio.begin(), phrase.audio.end());
        const auto out = run(shifter, in);
        const std::size_t length = phrase.audio.size();
        const auto second =
            std::span<const float>(out).subspan(shifter.latencySamples() + length, length - 4800);
        const auto outTrack = vox::testing::f0Track(second, kFs, 60.0, 600.0);
        const auto inTrack = vox::testing::f0Track(phrase.audio, kFs, 60.0, 600.0);
        const double median = vox::testing::medianVoiced(outTrack);
        const double spreadIn = spreadSemitones(inTrack);
        const double spreadOut = spreadSemitones(outTrack);
        INFO(base << " Hz speaker: median " << median << " Hz (input "
                  << vox::testing::medianVoiced(inTrack) << " Hz), melody spread " << spreadOut
                  << " st (input " << spreadIn << " st), learned "
                  << shifter.voice().learnedRegisterHz() << " Hz");
        CHECK(std::abs(vox::testing::centsBetween(median, 210.0)) < 150.0);
        CHECK(spreadOut > 0.7 * spreadIn);
    }
}

TEST_CASE("PSOLA leaves no hum in unvoiced sounds with moved formants", "[dsp][psola][unvoiced]") {
    // Grains at an even spacing turn an "s" into a 200 Hz buzz. Looks for a
    // line near 200 Hz in the output's envelope spectrum.
    const double formant = GENERATE(-6.0, -2.0, 3.0, 7.0);
    auto shifter = makePsola();
    shifter.setPitchSemitones(4.0F);
    shifter.setFormantSemitones(static_cast<float>(formant));
    const auto out = run(shifter, vox::testing::whiteNoise(3.0, kFs, 0.3F, 5));
    const auto x = steady(out, shifter.latencySamples());
    std::vector<float> envelope(x.begin(), x.end());
    double mean = 0.0;
    for (float& v : envelope) {
        v = std::abs(v);
        mean += static_cast<double>(v);
    }
    mean /= static_cast<double>(envelope.size());
    for (float& v : envelope) {
        v -= static_cast<float>(mean);
    }
    const auto spectrum = vox::testing::powerSpectrumDb(envelope, 8192);
    const auto bin = [](double hz) {
        return static_cast<std::size_t>(hz * 8192.0 / kFs);
    };
    const double peak = *std::max_element(spectrum.begin() + static_cast<long>(bin(185.0)),
                                          spectrum.begin() + static_cast<long>(bin(215.0)) + 1);
    std::vector<double> around(spectrum.begin() + static_cast<long>(bin(120.0)),
                               spectrum.begin() + static_cast<long>(bin(500.0)));
    std::sort(around.begin(), around.end());
    INFO("formant " << formant << ": " << peak << " dB at 200 Hz, median "
                    << around[around.size() / 2] << " dB");
    CHECK(peak - around[around.size() / 2] < 4.0);
}

TEST_CASE("PSOLA has no holes where a voice starts after a high-pitched onset",
          "[dsp][psola][onset]") {
    // A creaky start can first be tracked as a very high note. The periods
    // then jump from short to long; every output moment must still be filled.
    for (int offset = 0; offset < 8; ++offset) {
        auto in = vox::testing::whiteNoise(0.3, kFs, 0.05F, 7);
        const auto high = vox::testing::sine(800.0, 0.02 + 0.001 * offset, kFs, 0.2F);
        in.insert(in.end(), high.begin(), high.end());
        const std::size_t voiceStart = in.size();
        const auto voice = voiceAt(90.0, 0.5);
        in.insert(in.end(), voice.begin(), voice.end());
        in.resize(in.size() + 4800, 0.0F);
        auto shifter = makePsola();
        shifter.setPitchSemitones(9.0F);
        shifter.setFormantSemitones(2.5F);
        const auto out = run(shifter, in);
        CHECK(shifter.voice().lateSamples() == 0);
        // 12 ms windows are longer than one period of the 90 Hz voice.
        const std::size_t window = 576;
        double quietest = 1e9;
        for (std::size_t i = voiceStart; i + window < voiceStart + voice.size(); i += window / 2) {
            quietest = std::min(quietest, vox::testing::rms(std::span<const float>(out).subspan(
                                              i + shifter.latencySamples(), window)));
        }
        INFO("offset " << offset << " ms: quietest 12 ms " << quietest);
        CHECK(quietest > 0.15 * vox::testing::rms(voice));
    }
}

TEST_CASE("PSOLA growl adds an octave below, roughness makes the voice irregular",
          "[dsp][psola][growl]") {
    const auto aperiodicityAt = [](float growl, float roughness, double minHz) {
        auto shifter = makePsola();
        shifter.setGrowl(growl);
        shifter.setRoughness(roughness);
        const auto out = run(shifter, voiceAt(140.0));
        CHECK(shifter.voice().lateSamples() == 0);
        return vox::testing::estimateF0(steady(out, shifter.latencySamples()), kFs, minHz, 1100.0);
    };
    const auto plain = aperiodicityAt(0.0F, 0.0F, 40.0);
    const auto growl = aperiodicityAt(1.0F, 0.0F, 40.0);
    const auto rough = aperiodicityAt(0.0F, 1.0F, 40.0);
    CHECK(std::abs(vox::testing::centsBetween(plain.hz, 140.0)) < 5.0);
    CHECK(std::abs(vox::testing::centsBetween(growl.hz, 70.0)) < 50.0);
    INFO("aperiodicity plain " << plain.aperiodicity << ", rough " << rough.aperiodicity);
    CHECK(rough.aperiodicity > plain.aperiodicity + 0.05);
}

TEST_CASE("PSOLA melody widens or flattens intonation around the register",
          "[dsp][psola][register]") {
    const auto phrase = vox::testing::synthPhrase(120.0, kFs);
    std::vector<float> in = phrase.audio;
    in.insert(in.end(), phrase.audio.begin(), phrase.audio.end());
    const auto spread = [&](float melody) {
        auto shifter = makePsola();
        shifter.setPitchMode(vox::dsp::PitchMode::Register);
        shifter.setRegisterTarget(200.0F);
        shifter.setMelody(melody);
        const auto out = run(shifter, in);
        const auto second = std::span<const float>(out).subspan(
            shifter.latencySamples() + phrase.audio.size(), phrase.audio.size() - 4800);
        std::vector<double> st;
        for (const double f : vox::testing::f0Track(second, kFs, 60.0, 600.0)) {
            if (f > 0.0) {
                st.push_back(12.0 * std::log2(f));
            }
        }
        std::sort(st.begin(), st.end());
        REQUIRE(st.size() > 20);
        return st[st.size() * 9 / 10] - st[st.size() / 10];
    };
    const double flat = spread(0.3F);
    const double normal = spread(1.0F);
    const double lively = spread(1.5F);
    INFO("spread " << flat << " / " << normal << " / " << lively << " semitones");
    CHECK(flat < 0.6 * normal);
    CHECK(lively > 1.2 * normal);
}

TEST_CASE("PSOLA does not repeat breath when it raises a voice", "[dsp][psola][breath]") {
    // Raising a voice uses each input period more than once. Breath that comes
    // back unchanged one output period later is heard as an electric buzz.
    const double semitones = GENERATE(5.0, 9.0);
    // Harmonics only below 1 kHz, so that 2 to 3.5 kHz holds breath alone.
    auto in = vox::testing::whiteNoise(3.0, kFs, 0.05F, 11);
    for (int harmonic = 1; harmonic <= 8; ++harmonic) {
        const auto tone =
            vox::testing::sine(120.0 * harmonic, 3.0, kFs, 0.3F / static_cast<float>(harmonic));
        for (std::size_t i = 0; i < in.size(); ++i) {
            in[i] += tone[i];
        }
    }
    auto shifter = makePsola();
    shifter.setPitchSemitones(static_cast<float>(semitones));
    const auto out = run(shifter, in);
    const auto x = steady(out, shifter.latencySamples());
    std::vector<float> high(x.begin(), x.end());
    for (int pass = 0; pass < 3; ++pass) {
        vox::dsp::Biquad highpass;
        vox::dsp::Biquad lowpass;
        highpass.setCoefficients(
            vox::dsp::designBiquad(vox::dsp::BiquadType::Highpass, kFs, 2000.0, 0.7071));
        lowpass.setCoefficients(
            vox::dsp::designBiquad(vox::dsp::BiquadType::Lowpass, kFs, 3500.0, 0.7071));
        for (float& v : high) {
            v = lowpass.processSample(highpass.processSample(v));
        }
    }
    const auto period =
        static_cast<std::size_t>(std::lround(kFs / (120.0 * std::exp2(semitones / 12.0))));
    double worst = 0.0;
    for (std::size_t lag = period - 3; lag <= period + 3; ++lag) {
        double cross = 0.0;
        double energy = 0.0;
        for (std::size_t i = 0; i + lag < high.size(); ++i) {
            cross += static_cast<double>(high[i]) * static_cast<double>(high[i + lag]);
            energy += static_cast<double>(high[i]) * static_cast<double>(high[i]);
        }
        worst = std::max(worst, cross / energy);
    }
    INFO("+" << semitones << " semitones: breath repeats with correlation " << worst);
    CHECK(worst < 0.25);
}

TEST_CASE("PSOLA shifts a word from its first periods to its last", "[dsp][psola][onset]") {
    // The tracker decides late that a voice has started. The speaker's own
    // pitch must not be heard until then, nor after the word has faded.
    const double f0 = GENERATE(110.0, 140.0, 180.0);
    std::vector<float> in(9600, 0.0F);
    const std::size_t start = in.size();
    auto word = voiceAt(f0, 0.4);
    const std::size_t fade = word.size() / 4;
    for (std::size_t i = 0; i < fade; ++i) {
        word[word.size() - 1 - i] *= static_cast<float>(i) / static_cast<float>(fade);
    }
    in.insert(in.end(), word.begin(), word.end());
    in.resize(in.size() + 9600, 0.0F);
    auto shifter = makePsola();
    shifter.setPitchSemitones(-5.0F);
    const auto out = run(shifter, in);
    CHECK(shifter.voice().lateSamples() == 0);
    // How much one period of the speaker's own pitch still repeats, against
    // the shifted pitch, over 40 ms.
    const auto repeats = [&](std::size_t from, double hz) {
        const std::size_t length = 1920;
        const auto lag = static_cast<std::size_t>(std::lround(kFs / hz));
        double cross = 0.0;
        double a = 0.0;
        double b = 0.0;
        for (std::size_t i = from; i < from + length - lag; ++i) {
            const auto u = static_cast<double>(out[i]);
            const auto v = static_cast<double>(out[i + lag]);
            cross += u * v;
            a += u * u;
            b += v * v;
        }
        return cross / std::sqrt(a * b + 1e-12);
    };
    const std::size_t begin = start + shifter.latencySamples() + 480;
    const std::size_t end = start + shifter.latencySamples() + word.size() - 1920 - 960;
    const double low = f0 * std::exp2(-5.0 / 12.0);
    INFO(f0 << " Hz, start: own pitch " << repeats(begin, f0) << ", shifted " << repeats(begin, low)
            << "; end: own " << repeats(end, f0) << ", shifted " << repeats(end, low));
    CHECK(repeats(begin, low) > repeats(begin, f0) + 0.2);
    CHECK(repeats(end, low) > repeats(end, f0) + 0.2);
}

TEST_CASE("PSOLA register mode does not follow the melody", "[dsp][psola][register]") {
    // Once the speaker is learned, three seconds of higher speech must come
    // out higher by the same interval from beginning to end.
    std::vector<float> in = voiceAt(120.0, 14.0);
    const std::size_t change = in.size();
    const auto higher = voiceAt(150.0, 3.0);
    in.insert(in.end(), higher.begin(), higher.end());
    auto shifter = makePsola();
    shifter.setPitchMode(vox::dsp::PitchMode::Register);
    shifter.setRegisterTarget(200.0F);
    const auto out = run(shifter, in);
    const auto pitchAt = [&](double seconds) {
        const std::size_t from =
            change + shifter.latencySamples() + static_cast<std::size_t>(seconds * kFs);
        return vox::testing::estimateF0(std::span<const float>(out).subspan(from, 9600), kFs, 80.0,
                                        500.0)
            .hz;
    };
    const double first = pitchAt(0.2);
    const double last = pitchAt(2.6);
    INFO("150 Hz comes out at " << first << " Hz, 2.4 s later at " << last << " Hz");
    CHECK(std::abs(vox::testing::centsBetween(last, first)) < 90.0);
}

TEST_CASE("PSOLA stays finite and silent-in silent-out on edge cases", "[dsp][psola]") {
    auto shifter = makePsola();
    shifter.setPitchSemitones(7.0F);
    shifter.setFormantSemitones(-4.0F);
    const auto quiet = run(shifter, vox::testing::silence(0.5));
    CHECK(vox::testing::peakAbs(quiet) == 0.0F);
    const auto noise = run(shifter, vox::testing::whiteNoise(1.0, kFs, 0.9F));
    CHECK(vox::testing::allFinite(noise));
    CHECK(vox::testing::peakAbs(noise) < 4.0F);
    std::vector<float> square(48000);
    for (std::size_t i = 0; i < square.size(); ++i) {
        square[i] = (i / 200) % 2 == 0 ? 1.0F : -1.0F;
    }
    const auto loud = run(shifter, square);
    CHECK(vox::testing::allFinite(loud));
}

TEST_CASE("PSOLA processing does not allocate", "[dsp][psola][realtime]") {
    if (!vox::testing::AllocationTrap::available()) {
        SKIP("Allocation tracking is unavailable in this sanitizer build.");
    }
    auto shifter = makePsola();
    shifter.setPitchSemitones(5.0F);
    auto in = voiceAt(120.0, 0.5);
    const vox::testing::AllocationTrap trap;
    for (std::size_t pos = 0; pos + 256 <= in.size(); pos += 256) {
        shifter.process(std::span<float>(in).subspan(pos, 256));
    }
    CHECK(trap.allocations() == 0);
    CHECK(trap.deallocations() == 0);
}

// The spectral engine needs analysis blocks several pitch periods long; at
// its library-default 120 ms block it must transpose accurately (see
// docs/architecture.md for the shorter-block and formant measurements).
TEST_CASE("Spectral shifter transposes to within 5 cents", "[dsp][spectral][pitch]") {
    const double f0 = GENERATE(100.0, 180.0, 260.0);
    const double semitones = GENERATE(-12.0, -5.0, 7.0, 12.0);
    auto shifter = makeSpectral(vox::dsp::SpectralShifter::Quality::Studio);
    shifter.setPitchSemitones(static_cast<float>(semitones));
    const auto out = run(shifter, voiceAt(f0));
    const double expected = f0 * std::exp2(semitones / 12.0);
    const auto est =
        vox::testing::estimateF0(steady(out, shifter.latencySamples()), kFs, 40.0, 1100.0);
    const double error = vox::testing::centsBetween(est.hz, expected);
    INFO("f0 " << f0 << " shift " << semitones << " -> " << est.hz << " Hz (" << error
               << " cents)");
    CHECK(std::abs(error) < 5.0);
}

TEST_CASE("Spectral shifter latency matches the reported value", "[dsp][spectral][latency]") {
    auto shifter = makeSpectral(vox::dsp::SpectralShifter::Quality::LowLatency);
    const auto in = vox::testing::whiteNoise(1.0, kFs, 0.3F, 11);
    const auto out = run(shifter, in);
    const auto lag =
        vox::testing::estimateLag(std::span<const float>(in).subspan(0, 30000),
                                  std::span<const float>(out).subspan(0, 30000 + 4000), 3000);
    INFO("measured " << lag << ", reported " << shifter.latencySamples());
    CHECK(std::abs(static_cast<long>(lag) - static_cast<long>(shifter.latencySamples())) <= 8);
}

TEST_CASE("Spectral shifter processing does not allocate", "[dsp][spectral][realtime]") {
    if (!vox::testing::AllocationTrap::available()) {
        SKIP("Allocation tracking is unavailable in this sanitizer build.");
    }
    auto shifter = makeSpectral();
    shifter.setPitchSemitones(-3.0F);
    auto in = voiceAt(120.0, 0.5);
    const vox::testing::AllocationTrap trap;
    for (std::size_t pos = 0; pos + 256 <= in.size(); pos += 256) {
        shifter.process(std::span<float>(in).subspan(pos, 256));
    }
    CHECK(trap.allocations() == 0);
    CHECK(trap.deallocations() == 0);
}

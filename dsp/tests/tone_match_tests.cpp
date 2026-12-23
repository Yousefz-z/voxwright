#include <vox/dsp/biquad.hpp>
#include <vox/dsp/math.hpp>
#include <vox/dsp/tone_match.hpp>
#include <vox/testing/analysis.hpp>
#include <vox/testing/render.hpp>
#include <vox/testing/signals.hpp>

#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <initializer_list>
#include <span>
#include <vector>

namespace {

constexpr double kFs = 48000.0;
using vox::dsp::ToneMatch;

std::vector<float> speech(int phrases) {
    const auto phrase = vox::testing::synthPhrase(120.0, kFs);
    std::vector<float> out;
    for (int i = 0; i < phrases; ++i) {
        out.insert(out.end(), phrase.audio.begin(), phrase.audio.end());
    }
    return out;
}

/// A cheap headset: no warmth, a nasal peak, dull on top.
std::vector<float> throughThinMic(std::vector<float> x) {
    for (const auto& c :
         {vox::dsp::designBiquad(vox::dsp::BiquadType::LowShelf, kFs, 450.0, 0.7071, -10.0),
          vox::dsp::designBiquad(vox::dsp::BiquadType::Peak, kFs, 1100.0, 0.9, 6.0),
          vox::dsp::designBiquad(vox::dsp::BiquadType::HighShelf, kFs, 6000.0, 0.7071, -5.0)}) {
        vox::dsp::Biquad filter;
        filter.setCoefficients(c);
        filter.process(x);
    }
    return x;
}

ToneMatch make(float amount) {
    ToneMatch t;
    t.prepare(kFs);
    t.setAmount(amount);
    return t;
}

ToneMatch::Bands toneOf(std::span<const float> x) {
    auto meter = make(0.0F);
    std::vector<float> copy(x.begin(), x.end());
    meter.process(copy);
    return meter.learnedDb();
}

double distance(const ToneMatch::Bands& a, const ToneMatch::Bands& b) {
    double sum = 0.0;
    for (std::size_t i = 0; i < a.size(); ++i) {
        sum += std::abs(a[i] - b[i]) / static_cast<double>(a.size());
    }
    return sum;
}

} // namespace

TEST_CASE("Mic Match makes a thin and a flat microphone sound alike", "[dsp][tonematch]") {
    const auto flat = speech(4);
    const auto thin = throughThinMic(flat);
    auto a = make(1.0F);
    auto b = make(1.0F);
    const auto flatOut = vox::testing::renderOffline(a, flat, 128);
    const auto thinOut = vox::testing::renderOffline(b, thin, 128);
    const std::size_t half = flat.size() / 2;
    const double before =
        distance(toneOf(std::span(flat).last(half)), toneOf(std::span(thin).last(half)));
    const double after = distance(toneOf(std::span<const float>(flatOut).subspan(half, half)),
                                  toneOf(std::span<const float>(thinOut).subspan(half, half)));
    INFO("tone difference " << before << " dB before, " << after << " dB after");
    CHECK(before > 2.0);
    CHECK(after < 0.4 * before);
    // The tone changes, the loudness hardly does.
    const double level =
        vox::testing::toDb(vox::testing::rms(std::span<const float>(thinOut).subspan(half, half)) /
                           vox::testing::rms(std::span(thin).last(half)));
    INFO("level change " << level << " dB");
    CHECK(std::abs(level) < 3.0);
}

TEST_CASE("Mic Match is not thrown off by a shout or by room noise", "[dsp][tonematch]") {
    auto matcher = make(1.0F);
    auto talk = speech(4);
    for (float& s : talk) {
        s *= 0.1F;
    }
    matcher.process(talk);
    const auto learned = matcher.learnedDb();

    // One second, 30 dB louder and with another tone.
    auto shout = vox::testing::sine(1300.0, 1.0, kFs, 0.9F);
    matcher.process(shout);
    const double afterShout = distance(matcher.learnedDb(), learned);
    INFO("moved " << afterShout << " dB by the shout");
    CHECK(afterShout < 4.0);

    // Normal speech right after it counts again within half a minute.
    auto again = speech(12);
    for (float& s : again) {
        s *= 0.1F;
    }
    matcher.process(again);
    const double recovered = distance(matcher.learnedDb(), learned);
    INFO("then " << recovered << " dB after more speech");
    CHECK(recovered < 0.7 * afterShout);

    // Twenty seconds of quiet noise are a pause, not a voice.
    const auto settled = matcher.learnedDb();
    auto noise = vox::testing::whiteNoise(20.0, kFs, 0.0015F, 3);
    matcher.process(noise);
    INFO("noise moved it " << distance(matcher.learnedDb(), settled) << " dB");
    CHECK(distance(matcher.learnedDb(), settled) < 0.5);
}

TEST_CASE("Mic Match at zero leaves the sound alone", "[dsp][tonematch]") {
    const auto in = speech(1);
    auto matcher = make(0.0F);
    const auto out = vox::testing::renderOffline(matcher, in, 128);
    double worst = 0.0;
    for (std::size_t i = 0; i < in.size(); ++i) {
        worst = std::max(worst, std::abs(static_cast<double>(out[i]) - static_cast<double>(in[i])));
    }
    CHECK(worst < 1e-5);
}

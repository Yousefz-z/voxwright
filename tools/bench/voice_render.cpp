// Renders a recording through voices, offline, so they can be compared by ear
// and measured on real speech instead of the synthetic test phrase.
//   vox_render_voice IN.wav OUT_DIR VOICE...
// VOICE is a built-in voice id, a path to a voice file (.json), or "all".
// IN.wav must be 48 kHz mono. Each output is aligned with the input (the
// voice's latency is removed) and keeps 1 s of tail.

#include <vox/plugins/registry.hpp>
#include <vox/plugins/voice_chain.hpp>
#include <vox/plugins/voice_library.hpp>
#include <vox/testing/render.hpp>
#include <vox/testing/wav.hpp>

#include <algorithm>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>
#include <vector>

namespace {

int fail(const std::string& message) {
    static_cast<void>(std::fprintf(stderr, "%s\n", message.c_str()));
    return 1;
}

} // namespace

int main(int argc, char** argv) {
    const std::vector<std::string> args(argv + 1, argv + argc);
    if (args.size() < 3) {
        return fail("usage: vox_render_voice IN.wav OUT_DIR VOICE...");
    }
    const auto wav = vox::testing::readWav(args[0]);
    if (!wav) {
        return fail(wav.error().message);
    }
    if (wav.value().sampleRate != 48000 || wav.value().channels != 1) {
        return fail(args[0] + " is not 48 kHz mono");
    }
    const auto& registry = vox::plugins::EffectRegistry::builtin();
    auto library = vox::plugins::loadBuiltinVoices(registry);
    if (!library) {
        return fail(library.error().message);
    }
    std::vector<vox::plugins::VoicePreset> selected;
    for (std::size_t i = 2; i < args.size(); ++i) {
        const auto& all = library.value();
        if (args[i] == "all") {
            selected.insert(selected.end(), all.begin(), all.end());
            continue;
        }
        if (args[i].ends_with(".json")) {
            std::ifstream file(args[i], std::ios::binary);
            const std::string json((std::istreambuf_iterator<char>(file)),
                                   std::istreambuf_iterator<char>());
            auto preset = vox::plugins::parseVoicePreset(json, registry);
            if (!preset) {
                return fail(args[i] + ": " + preset.error().message);
            }
            selected.push_back(std::move(preset).value());
            continue;
        }
        const auto it =
            std::find_if(all.begin(), all.end(), [&](const auto& v) { return v.id == args[i]; });
        if (it == all.end()) {
            return fail("no voice named " + args[i]);
        }
        selected.push_back(*it);
    }
    const std::filesystem::path outDir = args[1];
    std::filesystem::create_directories(outDir);
    for (const auto& voice : selected) {
        vox::plugins::PrepareContext context;
        context.sampleRate = 48000.0;
        context.maxBlockSize = 512;
        auto chain = vox::plugins::VoiceChain::build(voice, vox::plugins::VoiceSettings{}, registry,
                                                     context);
        if (!chain) {
            return fail(voice.id + ": " + chain.error().message);
        }
        const std::size_t latency = chain.value()->latencySamples();
        std::vector<float> in = wav.value().samples;
        in.resize(in.size() + latency + 48000, 0.0F);
        const auto out = vox::testing::renderOffline(*chain.value(), in, 256);
        const auto written = vox::testing::writeWav(
            outDir / (voice.id + ".wav"), std::span<const float>(out).subspan(latency), 48000);
        if (!written) {
            return fail(written.error().message);
        }
    }
    return 0;
}

#include "plugin/grind_audio.hpp"

#include <windows.h>
#include <mmsystem.h>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <filesystem>
#include <vector>

#include "plugin/plugin_state.hpp"

namespace mt::plugin {
namespace {

constexpr std::uint32_t kSampleRate = 44100;
constexpr float kTwoPi = 6.28318530718f;

std::vector<std::uint8_t> g_wav_heavy;
std::vector<std::uint8_t> g_wav_light;
std::wstring g_custom_wav_path;
std::uint64_t g_last_played_ms = 0;

void append_u16(std::vector<std::uint8_t>& out, std::uint16_t v) {
    out.push_back(static_cast<std::uint8_t>(v & 0xFFu));
    out.push_back(static_cast<std::uint8_t>((v >> 8) & 0xFFu));
}

void append_u32(std::vector<std::uint8_t>& out, std::uint32_t v) {
    out.push_back(static_cast<std::uint8_t>(v & 0xFFu));
    out.push_back(static_cast<std::uint8_t>((v >> 8) & 0xFFu));
    out.push_back(static_cast<std::uint8_t>((v >> 16) & 0xFFu));
    out.push_back(static_cast<std::uint8_t>((v >> 24) & 0xFFu));
}

// Synthesizes a realistic metallic gearbox tooth-grind + clunk into a PCM16 mono WAV buffer.
std::vector<std::uint8_t> build_grind_wav(bool heavy) {
    const float duration_s = heavy ? 0.32f : 0.15f;
    const std::size_t n_samples = static_cast<std::size_t>(duration_s * static_cast<float>(kSampleRate));
    const std::uint32_t data_bytes = static_cast<std::uint32_t>(n_samples * sizeof(std::int16_t));

    std::vector<std::uint8_t> wav;
    wav.reserve(44 + data_bytes);
    // Standard 44-byte RIFF/WAVE header (PCM, 16-bit, mono, 44.1 kHz).
    const char riff[4] = {'R', 'I', 'F', 'F'};
    const char wave[4] = {'W', 'A', 'V', 'E'};
    const char fmt_[4] = {'f', 'm', 't', ' '};
    const char data[4] = {'d', 'a', 't', 'a'};
    wav.insert(wav.end(), riff, riff + 4);
    append_u32(wav, 36u + data_bytes);
    wav.insert(wav.end(), wave, wave + 4);
    wav.insert(wav.end(), fmt_, fmt_ + 4);
    append_u32(wav, 16u);
    append_u16(wav, 1u);  // PCM
    append_u16(wav, 1u);  // Mono
    append_u32(wav, kSampleRate);
    append_u32(wav, kSampleRate * 2u);
    append_u16(wav, 2u);
    append_u16(wav, 16u);
    wav.insert(wav.end(), data, data + 4);
    append_u32(wav, data_bytes);

    // Deterministic xorshift32 noise generator for metallic scrape texture.
    std::uint32_t rng = heavy ? 0x9E3779B9u : 0xA5A55A5Au;
    auto next_noise = [&]() -> float {
        rng ^= rng << 13;
        rng ^= rng >> 17;
        rng ^= rng << 5;
        return (static_cast<float>(rng & 0xFFFFu) / 32767.5f) - 1.0f;
    };

    float tooth_phase = 0.0f;
    float thud_phase = 0.0f;
    float lp_prev = 0.0f;
    float hp_prev = 0.0f;
    float prev_in = 0.0f;

    // Inharmonic steel-gear resonant frequencies (Hz).
    const float modes[4] = {940.0f, 1690.0f, 2510.0f, 3680.0f};
    const float mode_amp[4] = {0.34f, 0.28f, 0.22f, 0.14f};

    for (std::size_t i = 0; i < n_samples; ++i) {
        const float t = static_cast<float>(i) / static_cast<float>(kSampleRate);
        const float u = t / duration_s;  // 0..1

        // Envelope: snappy mechanical attack, gritty sustain, quick decay.
        const float attack = std::min(1.0f, t / 0.008f);
        const float release = std::clamp((1.0f - u) / 0.35f, 0.0f, 1.0f);
        const float env = attack * (release * release);

        // Gear-tooth collision rate drops slightly as teeth catch (heavy: 78 -> 48 Hz; light: 92 -> 72 Hz).
        const float tooth_hz = heavy ? (78.0f - 30.0f * u) : (92.0f - 20.0f * u);
        tooth_phase += tooth_hz / static_cast<float>(kSampleRate);
        if (tooth_phase >= 1.0f) tooth_phase -= 1.0f;
        // Sharp percussive tooth-impact pulse (high amplitude at impact, fast exponential falloff).
        const float tooth_pulse = std::exp(-tooth_phase * 7.5f);

        // Filtered metallic scrape noise (bandpass ~700-4500 Hz).
        const float raw_n = next_noise();
        const float hp = 0.88f * (hp_prev + raw_n - prev_in);
        prev_in = raw_n;
        hp_prev = hp;
        lp_prev = lp_prev + 0.45f * (hp - lp_prev);
        const float metal_noise = lp_prev;

        // Ringing steel harmonics modulated by tooth collisions.
        float ring = 0.0f;
        for (int m = 0; m < 4; ++m) {
            ring += mode_amp[m] * std::sin(kTwoPi * modes[m] * t);
        }
        const float grind = (0.58f * metal_noise + 0.42f * ring) * (0.28f + 0.72f * tooth_pulse);

        // Low-frequency gearbox clunk/thud on initial slam (stronger for 1st -> Reverse).
        float thud = 0.0f;
        if (heavy && t < 0.09f) {
            const float thud_hz = 115.0f - 60.0f * (t / 0.09f);
            thud_phase += thud_hz / static_cast<float>(kSampleRate);
            thud = 0.55f * std::sin(kTwoPi * thud_phase) * std::exp(-t * 36.0f);
        }

        // Soft-clip saturation for punchy mechanical crunch at comfortable volume.
        const float gain = heavy ? 0.52f : 0.30f;
        const float mixed = std::tanh((grind + thud) * 1.6f) * env * gain;
        const auto pcm = static_cast<std::int16_t>(std::clamp(mixed * 32767.0f, -32767.0f, 32767.0f));
        append_u16(wav, static_cast<std::uint16_t>(pcm));
    }
    return wav;
}

}  // namespace

void audio_init(const std::wstring& ini_path) {
    g_wav_heavy = build_grind_wav(true);
    g_wav_light = build_grind_wav(false);
    g_last_played_ms = 0;
    if (!ini_path.empty()) {
        g_custom_wav_path = (std::filesystem::path(ini_path).parent_path() / L"gear_grind.wav").wstring();
    } else {
        g_custom_wav_path.clear();
    }
}

void audio_play_grind(bool heavy) {
    const std::uint64_t now = now_ms();
    if (now >= g_last_played_ms && (now - g_last_played_ms) < 180) return;
    g_last_played_ms = now;

    if (!g_custom_wav_path.empty()) {
        std::error_code ec;
        if (std::filesystem::is_regular_file(g_custom_wav_path, ec)) {
            PlaySoundW(g_custom_wav_path.c_str(), nullptr, SND_FILENAME | SND_ASYNC | SND_NODEFAULT);
            return;
        }
    }
    const auto& buf = heavy ? g_wav_heavy : g_wav_light;
    if (!buf.empty()) {
        PlaySoundW(reinterpret_cast<LPCWSTR>(buf.data()), nullptr, SND_MEMORY | SND_ASYNC | SND_NODEFAULT);
    }
}

void audio_shutdown() {
    PlaySoundW(nullptr, nullptr, 0);
    g_wav_heavy.clear();
    g_wav_light.clear();
    g_custom_wav_path.clear();
}

}  // namespace mt::plugin

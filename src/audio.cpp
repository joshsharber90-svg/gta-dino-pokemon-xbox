#include "audio.h"
#include "asset_resolver.h"
#include <cstring>
#include <fstream>
#include <algorithm>
#include <cmath>

static constexpr uint32_t SAMPLE_RATE = 22050;
static constexpr float TWO_PI = 6.28318530718f;

bool AudioEngine::Init()
{
    if (FAILED(XAudio2Create(&m_xaudio, 0, XAUDIO2_DEFAULT_PROCESSOR)))
    {
        m_ready = false;
        return false;
    }
    if (FAILED(m_xaudio->CreateMasteringVoice(&m_master)))
    {
        m_xaudio.Reset();
        m_ready = false;
        return false;
    }

    WAVEFORMATEX wf = {};
    wf.wFormatTag = WAVE_FORMAT_PCM;
    wf.nChannels = 1;
    wf.nSamplesPerSec = SAMPLE_RATE;
    wf.wBitsPerSample = 16;
    wf.nBlockAlign = 2;
    wf.nAvgBytesPerSec = SAMPLE_RATE * 2;

    for (int i = 0; i < VOICE_POOL_SIZE; ++i)
    {
        if (FAILED(m_xaudio->CreateSourceVoice(&m_voices[i], &wf)))
            m_voices[i] = nullptr;
    }

    SynthesizeAll();
    m_ready = true;
    return true;
}

void AudioEngine::Shutdown()
{
    for (int i = 0; i < VOICE_POOL_SIZE; ++i)
    {
        if (m_voices[i]) { m_voices[i]->DestroyVoice(); m_voices[i] = nullptr; }
    }
    if (m_master) { m_master->DestroyVoice(); m_master = nullptr; }
    m_xaudio.Reset();
    m_ready = false;
}

void AudioEngine::SynthesizeAll()
{
    auto makeBuf = [&](SfxId id, float durSec, auto genFn) {
        size_t n = static_cast<size_t>(durSec * SAMPLE_RATE);
        auto& out = m_buffers[static_cast<int>(id)].samples;
        out.resize(n);
        uint32_t rng = 0x12345678u + static_cast<uint32_t>(id) * 9973u;
        auto noise = [&]() {
            rng = rng * 1664525u + 1013904223u;
            return (static_cast<float>((rng >> 8) & 0xFFFF) / 32768.0f) - 1.0f;
        };
        for (size_t i = 0; i < n; ++i)
        {
            float t = static_cast<float>(i) / static_cast<float>(SAMPLE_RATE);
            float u = static_cast<float>(i) / static_cast<float>(std::max<size_t>(n, 1));
            float s = std::clamp(genFn(t, u, noise), -1.0f, 1.0f);
            out[i] = static_cast<int16_t>(s * 24000.0f);
        }
    };

    // Footstep: soft low thud
    makeBuf(SfxId::Footstep, 0.08f, [](float t, float u, auto& noise) {
        float env = std::exp(-u * 9.0f);
        return (std::sin(TWO_PI * (95.0f - 45.0f * u) * t) * 0.7f + noise() * 0.3f) * env * 0.55f;
    });

    // DinoRoar: layered low growl + formant sweep + breathy noise
    makeBuf(SfxId::DinoRoar, 0.75f, [](float t, float u, auto& noise) {
        float env = std::sin(3.14159f * std::pow(u, 0.65f));
        float f = 145.0f - 65.0f * u + 14.0f * std::sin(TWO_PI * 19.0f * t);
        float growl = std::sin(TWO_PI * f * t) * 0.55f + std::sin(TWO_PI * f * 1.98f * t) * 0.25f;
        float rasp = noise() * 0.30f;
        return std::tanh((growl + rasp) * 1.7f) * env * 0.85f;
    });

    // EggHatch: uplifting 3-note chime
    makeBuf(SfxId::EggHatch, 0.55f, [](float t, float u, auto&) {
        float freq = (u < 0.33f) ? 523.25f : (u < 0.66f ? 659.25f : 783.99f);
        float localU = std::fmod(u * 3.0f, 1.0f);
        float env = std::exp(-localU * 4.5f) * (1.0f - u * 0.2f);
        return (std::sin(TWO_PI * freq * t) + 0.3f * std::sin(TWO_PI * freq * 2.0f * t)) * env * 0.65f;
    });

    // TreeChop: crisp woody thunk
    makeBuf(SfxId::TreeChop, 0.14f, [](float t, float u, auto& noise) {
        float env = std::exp(-u * 10.0f);
        return (std::sin(TWO_PI * (185.0f - 80.0f * u) * t) * 0.65f + noise() * 0.45f) * env * 0.8f;
    });

    // MineralStrike: bright metallic clink
    makeBuf(SfxId::MineralStrike, 0.24f, [](float t, float u, auto& noise) {
        float env = std::exp(-u * 8.0f);
        float ring = std::sin(TWO_PI * 1420.0f * t) * 0.5f + std::sin(TWO_PI * 2180.0f * t) * 0.35f;
        return (ring + noise() * 0.25f * std::exp(-u * 20.0f)) * env * 0.7f;
    });

    // LassoThrow: rising whoosh
    makeBuf(SfxId::LassoThrow, 0.26f, [](float t, float u, auto& noise) {
        float env = std::sin(3.14159f * u);
        float swish = noise() * 0.5f + std::sin(TWO_PI * (260.0f + 420.0f * u) * t) * 0.35f;
        return swish * env * 0.65f;
    });

    // BattleHit: punchy impact
    makeBuf(SfxId::BattleHit, 0.18f, [](float t, float u, auto& noise) {
        float env = std::exp(-u * 9.5f);
        return std::tanh((std::sin(TWO_PI * (110.0f - 70.0f * u) * t) * 0.9f + noise() * 0.6f) * 1.6f) * env * 0.9f;
    });

    // CoinReward: crisp 2-tone coin ding
    makeBuf(SfxId::CoinReward, 0.32f, [](float t, float u, auto&) {
        float f = (u < 0.35f) ? 987.77f : 1318.51f;
        float env = std::exp(-u * 5.5f);
        return std::sin(TWO_PI * f * t) * env * 0.6f;
    });

    // UiClick: subtle short tick
    makeBuf(SfxId::UiClick, 0.045f, [](float t, float u, auto&) {
        float env = std::exp(-u * 14.0f);
        return std::sin(TWO_PI * 760.0f * t) * env * 0.45f;
    });
}

void AudioEngine::Play(SfxId id, float volume, float pitch)
{
    if (!m_ready) return;
    const auto& buf = m_buffers[static_cast<int>(id)].samples;
    if (buf.empty()) return;

    IXAudio2SourceVoice* v = m_voices[m_nextVoice];
    m_nextVoice = (m_nextVoice + 1) % VOICE_POOL_SIZE;
    if (!v) return;

    v->Stop(0);
    v->FlushSourceBuffers();
    v->SetVolume(std::clamp(volume, 0.0f, 1.5f));
    v->SetFrequencyRatio(std::clamp(pitch, 0.5f, 2.0f));

    XAUDIO2_BUFFER xb = {};
    xb.AudioBytes = static_cast<UINT32>(buf.size() * sizeof(int16_t));
    xb.pAudioData = reinterpret_cast<const BYTE*>(buf.data());
    xb.Flags = XAUDIO2_END_OF_STREAM;
    if (SUCCEEDED(v->SubmitSourceBuffer(&xb)))
        v->Start(0);
}

void AudioEngine::SetMasterVolume(float vol)
{
    m_masterVolume = std::clamp(vol, 0.0f, 1.5f);
    if (m_master) m_master->SetVolume(m_masterVolume);
}

static bool LoadWavPcm16Mono(const std::string& path, std::vector<int16_t>& outSamples)
{
    std::ifstream f(path, std::ios::binary);
    if (!f) return false;
    char hdr[12];
    if (!f.read(hdr, 12)) return false;
    if (std::memcmp(hdr, "RIFF", 4) != 0 || std::memcmp(hdr + 8, "WAVE", 4) != 0) return false;

    uint16_t channels = 1, bits = 16, fmtTag = 1;
    while (f)
    {
        char cid[4]; uint32_t csz = 0;
        if (!f.read(cid, 4) || !f.read(reinterpret_cast<char*>(&csz), 4)) break;
        if (std::memcmp(cid, "fmt ", 4) == 0 && csz >= 16)
        {
            uint32_t sr = 0, br = 0; uint16_t ba = 0;
            f.read(reinterpret_cast<char*>(&fmtTag), 2);
            f.read(reinterpret_cast<char*>(&channels), 2);
            f.read(reinterpret_cast<char*>(&sr), 4);
            f.read(reinterpret_cast<char*>(&br), 4);
            f.read(reinterpret_cast<char*>(&ba), 2);
            f.read(reinterpret_cast<char*>(&bits), 2);
            if (csz > 16) f.seekg(csz - 16, std::ios::cur);
        }
        else if (std::memcmp(cid, "data", 4) == 0 && fmtTag == 1 && bits == 16 && (channels == 1 || channels == 2) && csz > 0 && csz <= 4 * 1024 * 1024)
        {
            size_t total = csz / 2;
            std::vector<int16_t> raw(total);
            if (!f.read(reinterpret_cast<char*>(raw.data()), csz)) return false;
            if (channels == 1)
            {
                outSamples = std::move(raw);
            }
            else
            {
                outSamples.resize(total / 2);
                for (size_t i = 0; i < outSamples.size(); ++i)
                    outSamples[i] = static_cast<int16_t>((static_cast<int>(raw[i * 2]) + static_cast<int>(raw[i * 2 + 1])) / 2);
            }
            return !outSamples.empty();
        }
        else
        {
            f.seekg(csz + (csz & 1), std::ios::cur);
        }
    }
    return false;
}

void AudioEngine::LoadOverrides(const AssetResolver& resolver)
{
    static const char* kNames[static_cast<int>(SfxId::Count)] = {
        "sfx/footstep.wav", "sfx/dino_roar.wav", "sfx/egg_hatch.wav",
        "sfx/tree_chop.wav", "sfx/mineral_strike.wav", "sfx/lasso_throw.wav",
        "sfx/battle_hit.wav", "sfx/coin_reward.wav", "sfx/ui_click.wav"
    };
    for (int i = 0; i < static_cast<int>(SfxId::Count); ++i)
    {
        if (resolver.HasOverride(kNames[i]))
        {
            std::vector<int16_t> loaded;
            if (LoadWavPcm16Mono(resolver.Resolve(kNames[i]), loaded))
                m_buffers[i].samples = std::move(loaded);
        }
    }
}

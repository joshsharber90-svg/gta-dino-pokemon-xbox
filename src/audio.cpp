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
    // Use AudioCategory_GameEffects on Xbox/UWP so game SFX route reliably to TV/headset speakers.
    HRESULT hr = m_xaudio->CreateMasteringVoice(
        &m_master,
        XAUDIO2_DEFAULT_CHANNELS,
        XAUDIO2_DEFAULT_SAMPLERATE,
        0,
        nullptr,
        nullptr,
        AudioCategory_GameEffects);
    if (FAILED(hr))
    {
        hr = m_xaudio->CreateMasteringVoice(&m_master);
    }
    if (FAILED(hr))
    {
        m_xaudio.Reset();
        m_ready = false;
        return false;
    }

    m_master->SetVolume(m_masterVolume);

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
            out[i] = static_cast<int16_t>(s * 28000.0f);
        }
    };

    // Footstep: crisp low thud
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
    makeBuf(SfxId::EggHatch, 0.55f, [](float t, float u, auto& /*noise*/) {
        float f = (u < 0.33f) ? 523.25f : ((u < 0.66f) ? 659.25f : 783.99f);
        float env = std::exp(-std::fmod(u, 0.33f) * 8.0f) * (1.0f - u * 0.4f);
        return (std::sin(TWO_PI * f * t) * 0.7f + std::sin(TWO_PI * f * 2.0f * t) * 0.25f) * env * 0.75f;
    });

    // TreeChop: woody crack
    makeBuf(SfxId::TreeChop, 0.14f, [](float t, float u, auto& noise) {
        float env = std::exp(-u * 14.0f);
        return (std::sin(TWO_PI * (240.0f - 120.0f * u) * t) * 0.5f + noise() * 0.5f) * env * 0.8f;
    });

    // MineralStrike: metallic clink + stone crumble
    makeBuf(SfxId::MineralStrike, 0.22f, [](float t, float u, auto& noise) {
        float env = std::exp(-u * 9.0f);
        float ring = std::sin(TWO_PI * 1280.0f * t) * 0.4f + std::sin(TWO_PI * 1940.0f * t) * 0.3f;
        return (ring + noise() * 0.35f) * env * 0.8f;
    });

    // LassoThrow: airy whip whoosh
    makeBuf(SfxId::LassoThrow, 0.24f, [](float t, float u, auto& noise) {
        float env = std::sin(3.14159f * u);
        float f = 320.0f + 540.0f * u;
        return (std::sin(TWO_PI * f * t) * 0.35f + noise() * 0.55f) * env * 0.7f;
    });

    // BattleHit: heavy impact punch
    makeBuf(SfxId::BattleHit, 0.18f, [](float t, float u, auto& noise) {
        float env = std::exp(-u * 12.0f);
        float punch = std::sin(TWO_PI * (140.0f - 95.0f * u) * t) * 0.75f;
        return std::tanh((punch + noise() * 0.55f) * 1.6f) * env * 0.92f;
    });

    // CoinReward: bright 2-tone arcade ding
    makeBuf(SfxId::CoinReward, 0.28f, [](float t, float u, auto& /*noise*/) {
        float f = (u < 0.4f) ? 880.0f : 1318.5f;
        float env = std::exp(-u * 6.5f);
        return (std::sin(TWO_PI * f * t) * 0.75f + std::sin(TWO_PI * f * 2.0f * t) * 0.2f) * env * 0.7f;
    });

    // UiClick: crisp short blip
    makeBuf(SfxId::UiClick, 0.05f, [](float t, float u, auto& /*noise*/) {
        float env = std::exp(-u * 18.0f);
        return std::sin(TWO_PI * (640.0f + 220.0f * u) * t) * env * 0.45f;
    });

    // GunPistol: sharp supersonic crack + tight mid punch
    makeBuf(SfxId::GunPistol, 0.20f, [](float t, float u, auto& noise) {
        float crack = std::exp(-u * 26.0f);
        float body  = std::exp(-u * 11.0f);
        float thump = std::sin(TWO_PI * (240.0f - 175.0f * u) * t) * 0.70f;
        float snap  = noise() * (0.95f * crack + 0.35f * body);
        return std::tanh((thump * body + snap) * 2.2f) * 0.95f;
    });

    // GunShotgun: massive low-end boom + wide roar + reverb tail
    makeBuf(SfxId::GunShotgun, 0.42f, [](float t, float u, auto& noise) {
        float blast = std::exp(-u * 9.5f);
        float tail  = std::exp(-u * 4.5f);
        float sub   = std::sin(TWO_PI * (125.0f - 85.0f * u) * t) * 0.95f;
        float mid   = std::sin(TWO_PI * (290.0f - 210.0f * u) * t) * 0.45f;
        float roar  = noise() * (0.95f * blast + 0.32f * tail);
        return std::tanh((sub * blast + mid * blast + roar) * 2.5f) * 0.98f;
    });

    // GunRifle: crisp tactical rapid-fire crack
    makeBuf(SfxId::GunRifle, 0.16f, [](float t, float u, auto& noise) {
        float crack = std::exp(-u * 22.0f);
        float body  = std::exp(-u * 12.0f);
        float punch = std::sin(TWO_PI * (210.0f - 140.0f * u) * t) * 0.65f;
        float snap  = noise() * (1.0f * crack + 0.35f * body);
        return std::tanh((punch * body + snap) * 2.4f) * 0.95f;
    });

    // GunSniper: thunderous high-caliber snap + echo tail
    makeBuf(SfxId::GunSniper, 0.48f, [](float t, float u, auto& noise) {
        float snap = std::exp(-u * 18.0f);
        float boom = std::exp(-u * 6.0f);
        float sub  = std::sin(TWO_PI * (160.0f - 115.0f * u) * t) * 0.85f;
        float crack = noise() * (1.1f * snap + 0.40f * boom);
        return std::tanh((sub * boom + crack) * 2.6f) * 0.98f;
    });

    // RocketLaunch: ignition thump + roaring exhaust whoosh
    makeBuf(SfxId::RocketLaunch, 0.50f, [](float t, float u, auto& noise) {
        float ign   = std::exp(-u * 14.0f);
        float whoosh = std::sin(3.14159f * std::pow(u, 0.55f));
        float thump = std::sin(TWO_PI * (110.0f - 60.0f * u) * t) * 0.85f * ign;
        float jet   = noise() * (0.65f * whoosh + 0.35f * ign);
        return std::tanh((thump + jet) * 2.0f) * 0.95f;
    });

    // Explosion: huge sub-bass shockwave + crumbling debris roar
    makeBuf(SfxId::Explosion, 0.85f, [](float t, float u, auto& noise) {
        float shock = std::exp(-u * 5.2f);
        float rumble = std::exp(-u * 2.8f);
        float sub = std::sin(TWO_PI * (78.0f - 48.0f * u) * t) * 1.1f * shock;
        float crackle = noise() * (0.95f * shock + 0.45f * rumble);
        return std::tanh((sub + crackle) * 2.4f) * 0.98f;
    });

    // PoliceSiren: short two-tone yelp
    makeBuf(SfxId::PoliceSiren, 0.45f, [](float t, float u, auto& /*noise*/) {
        float env = std::sin(3.14159f * u);
        float f = 680.0f + 420.0f * std::sin(TWO_PI * 2.4f * t);
        return std::tanh(std::sin(TWO_PI * f * t) * 1.5f) * env * 0.45f;
    });

    // DinoStomp: deep seismic footstep for Brachiosaurus / T-Rex
    makeBuf(SfxId::DinoStomp, 0.26f, [](float t, float u, auto& noise) {
        float env = std::exp(-u * 8.5f);
        float sub = std::sin(TWO_PI * (68.0f - 36.0f * u) * t) * 0.95f;
        return std::tanh((sub + noise() * 0.28f) * 1.9f) * env * 0.92f;
    });

    // MeleeSwing: crisp sword/bat whoosh
    makeBuf(SfxId::MeleeSwing, 0.14f, [](float t, float u, auto& noise) {
        float env = std::sin(3.14159f * u);
        float f = 220.0f + 340.0f * u;
        return (std::sin(TWO_PI * f * t) * 0.30f + noise() * 0.65f) * env * 0.72f;
    });

    // ReloadClick: crisp mechanical mag-click + slide rack
    makeBuf(SfxId::ReloadClick, 0.28f, [](float t, float u, auto& noise) {
        float c1 = (u < 0.28f) ? std::exp(-u * 28.0f) : 0.0f;
        float c2 = (u >= 0.55f) ? std::exp(-(u - 0.55f) * 24.0f) : 0.0f;
        float metal1 = std::sin(TWO_PI * 1650.0f * t) * 0.5f + noise() * 0.5f;
        float metal2 = std::sin(TWO_PI * 1120.0f * t) * 0.55f + noise() * 0.45f;
        return std::tanh((metal1 * c1 + metal2 * c2) * 1.8f) * 0.75f;
    });
}

void AudioEngine::Play(SfxId id, float volume, float pitch)
{
    if (!m_ready) return;
    int idx = static_cast<int>(id);
    if (idx < 0 || idx >= static_cast<int>(SfxId::Count)) return;
    const auto& buf = m_buffers[idx].samples;
    if (buf.empty()) return;

    // Prefer an idle voice so rapid gunfire doesn't cut off active explosions/roars.
    IXAudio2SourceVoice* v = nullptr;
    for (int k = 0; k < VOICE_POOL_SIZE; ++k)
    {
        int vi = (m_nextVoice + k) % VOICE_POOL_SIZE;
        if (!m_voices[vi]) continue;
        XAUDIO2_VOICE_STATE st = {};
        m_voices[vi]->GetState(&st);
        if (st.BuffersQueued == 0)
        {
            v = m_voices[vi];
            m_nextVoice = (vi + 1) % VOICE_POOL_SIZE;
            break;
        }
    }
    if (!v)
    {
        v = m_voices[m_nextVoice];
        m_nextVoice = (m_nextVoice + 1) % VOICE_POOL_SIZE;
    }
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
        "sfx/battle_hit.wav", "sfx/coin_reward.wav", "sfx/ui_click.wav",
        "sfx/gun_pistol.wav", "sfx/gun_shotgun.wav", "sfx/gun_rifle.wav",
        "sfx/gun_sniper.wav", "sfx/rocket_launch.wav", "sfx/explosion.wav",
        "sfx/police_siren.wav", "sfx/dino_stomp.wav", "sfx/melee_swing.wav", "sfx/reload_click.wav"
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

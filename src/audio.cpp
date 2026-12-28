#include "audio.h"
#include "asset_resolver.h"
#include <cstring>
#include <fstream>
#include <algorithm>
#include <cmath>

static constexpr uint32_t SAMPLE_RATE = 44100;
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

    if (FAILED(m_xaudio->CreateSourceVoice(&m_engineVoice, &wf))) m_engineVoice = nullptr;
    if (FAILED(m_xaudio->CreateSourceVoice(&m_screechVoice, &wf))) m_screechVoice = nullptr;
    if (FAILED(m_xaudio->CreateSourceVoice(&m_ambienceVoice, &wf))) m_ambienceVoice = nullptr;
    if (FAILED(m_xaudio->CreateSourceVoice(&m_sirenVoice, &wf))) m_sirenVoice = nullptr;

    SynthesizeAll();
    m_ready = true;
    SubmitLoopVoices();
    return true;
}

void AudioEngine::Shutdown()
{
    for (int i = 0; i < VOICE_POOL_SIZE; ++i)
    {
        if (m_voices[i]) { m_voices[i]->DestroyVoice(); m_voices[i] = nullptr; }
    }
    if (m_engineVoice) { m_engineVoice->Stop(0); m_engineVoice->DestroyVoice(); m_engineVoice = nullptr; }
    if (m_screechVoice) { m_screechVoice->Stop(0); m_screechVoice->DestroyVoice(); m_screechVoice = nullptr; }
    if (m_ambienceVoice) { m_ambienceVoice->Stop(0); m_ambienceVoice->DestroyVoice(); m_ambienceVoice = nullptr; }
    if (m_sirenVoice) { m_sirenVoice->Stop(0); m_sirenVoice->DestroyVoice(); m_sirenVoice = nullptr; }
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
        const size_t fadeInN  = std::min<size_t>(n / 10, static_cast<size_t>(SAMPLE_RATE * 0.004f));
        const size_t fadeOutN = std::min<size_t>(n / 6,  static_cast<size_t>(SAMPLE_RATE * 0.010f));
        const bool isLoopBuf = (id == SfxId::CarEngineLoop || id == SfxId::TireScreechLoop || id == SfxId::RainAmbienceLoop || id == SfxId::PoliceSiren || id == SfxId::PoliceSirenYelp);
        for (size_t i = 0; i < n; ++i)
        {
            float t = static_cast<float>(i) / static_cast<float>(SAMPLE_RATE);
            float u = static_cast<float>(i) / static_cast<float>(std::max<size_t>(n, 1));
            float s = std::clamp(genFn(t, u, noise), -1.0f, 1.0f);
            if (!isLoopBuf)
            {
                if (fadeInN > 0 && i < fadeInN) s *= static_cast<float>(i) / static_cast<float>(fadeInN);
                if (fadeOutN > 0 && i + fadeOutN > n) s *= static_cast<float>(n - 1 - i) / static_cast<float>(fadeOutN);
            }
            out[i] = static_cast<int16_t>(s * 28000.0f);
        }
    };

    // v4.3.0: Footstep — realistic dry shoe-on-concrete tap (crisp filtered heel scuff, ZERO tonal "doo doo doo" sine sweep!)
    makeBuf(SfxId::Footstep, 0.055f, [lp = 0.0f](float t, float u, auto& noise) mutable {
        float n = noise();
        lp = lp * 0.72f + n * 0.28f;
        float scuff = (n - lp) * std::exp(-u * 26.0f) * 0.42f;
        float heel  = lp * std::exp(-u * 18.0f) * 0.58f;
        float env   = std::min(1.0f, u * 18.0f) * std::exp(-u * 14.0f);
        return (scuff + heel) * env * 0.62f;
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

    // v4.4.0: UiClick — soft warm tactile menu tick (no harsh 760-1000 Hz pure-tone spike)
    makeBuf(SfxId::UiClick, 0.045f, [lp = 0.0f](float t, float u, auto& noise) mutable {
        float env = std::min(1.0f, u * 24.0f) * std::exp(-u * 22.0f);
        float n = noise();
        lp = lp * 0.78f + n * 0.22f;
        float body = std::sin(TWO_PI * (340.0f - 110.0f * u) * t) * 0.35f + lp * 0.55f;
        return body * env * 0.42f;
    });

    // v4.5.0: Call of Duty-style broadband ballistic gunfire (ZERO tonal sine-wave pitch drops!)
    makeBuf(SfxId::GunPistol, 0.24f, [lp1 = 0.0f, lp2 = 0.0f](float t, float u, auto& noise) mutable {
        float crack = std::exp(-t / 0.0032f);
        float thump = std::exp(-t / 0.016f);
        float tail  = std::exp(-t / 0.042f);
        float n = noise();
        lp1 = lp1 * 0.88f + n * 0.12f; // 90-260 Hz filtered-noise muzzle blast
        lp2 = lp2 * 0.55f + n * 0.45f; // mid-band crack body
        float bolt = (t >= 0.016f) ? (n * 0.42f * std::exp(-(t - 0.016f) / 0.004f)) : 0.0f;
        return std::tanh((n * 1.45f * crack + lp1 * 2.1f * thump + lp2 * 0.72f * tail + bolt) * 1.95f) * 0.94f;
    });

    makeBuf(SfxId::GunShotgun, 0.44f, [lp1 = 0.0f, lp2 = 0.0f](float t, float u, auto& noise) mutable {
        float crack = std::exp(-t / 0.0045f);
        float blast = std::exp(-t / 0.042f);
        float tail  = std::exp(-t / 0.135f);
        float n = noise();
        lp1 = lp1 * 0.93f + n * 0.07f; // deep 45-180 Hz pressure wave
        lp2 = lp2 * 0.70f + n * 0.30f; // wide street roar
        return std::tanh((n * 1.40f * crack + lp1 * 2.8f * blast + lp2 * (1.25f * blast + 0.45f * tail)) * 2.1f) * 0.96f;
    });

    makeBuf(SfxId::GunRifle, 0.26f, [lp1 = 0.0f, lp2 = 0.0f](float t, float u, auto& noise) mutable {
        float crack = std::exp(-t / 0.0024f);
        float thump = std::exp(-t / 0.014f);
        float tail  = std::exp(-t / 0.038f);
        float n = noise();
        lp1 = lp1 * 0.85f + n * 0.15f; // tight 5.56mm gas blast
        lp2 = lp2 * 0.48f + n * 0.52f; // sharp supersonic crack
        float bolt = (t >= 0.012f) ? (n * 0.52f * std::exp(-(t - 0.012f) / 0.0035f)) : 0.0f;
        return std::tanh((n * 1.65f * crack + lp1 * 2.0f * thump + lp2 * 0.85f * tail + bolt) * 2.05f) * 0.95f;
    });

    makeBuf(SfxId::GunSniper, 0.54f, [lp1 = 0.0f, lp2 = 0.0f](float t, float u, auto& noise) mutable {
        float crack = std::exp(-t / 0.0028f);
        float blast = std::exp(-t / 0.055f);
        float tail  = std::exp(-t / 0.170f);
        float n = noise();
        lp1 = lp1 * 0.92f + n * 0.08f;
        lp2 = lp2 * 0.62f + n * 0.38f;
        return std::tanh((n * 1.75f * crack + lp1 * 2.7f * blast + lp2 * (1.15f * blast + 0.48f * tail)) * 2.15f) * 0.96f;
    });

    // RocketLaunch: ignition pressure burst + roaring filtered exhaust whoosh (zero tonal beep)
    makeBuf(SfxId::RocketLaunch, 0.52f, [lp1 = 0.0f](float t, float u, auto& noise) mutable {
        float ign    = std::exp(-t / 0.025f);
        float whoosh = std::sin(3.14159f * std::pow(u, 0.55f));
        float n = noise();
        lp1 = lp1 * 0.88f + n * 0.12f;
        return std::tanh((lp1 * 2.2f * ign + n * (0.72f * whoosh + 0.45f * ign)) * 1.95f) * 0.94f;
    });

    // Explosion: seismic broadband shockwave + fireball rumble + debris crackle (zero sine beep)
    makeBuf(SfxId::Explosion, 0.95f, [lp1 = 0.0f, lp2 = 0.0f](float t, float u, auto& noise) mutable {
        float shock  = std::exp(-t / 0.015f);
        float rumble = std::exp(-t / 0.210f);
        float debris = std::exp(-t / 0.260f);
        float n = noise();
        lp1 = lp1 * 0.95f + n * 0.05f;
        lp2 = lp2 * 0.72f + n * 0.28f;
        return std::tanh((n * 1.55f * shock + lp1 * 3.1f * rumble + lp2 * 1.35f * debris) * 2.0f) * 0.96f;
    });

    // PoliceSiren: warm low-pitched wail strictly below 600 Hz (340-540 Hz)
    makeBuf(SfxId::PoliceSiren, 2.00f, [](float t, float u, auto& /*noise*/) {
        float env = std::sin(3.14159f * u);
        // Phase integral of f(t) = 440 - 100*cos(pi*t): phi(t) = 2*pi*(440*t - (100/pi)*sin(pi*t))
        float phi = TWO_PI * (440.0f * t - (100.0f / 3.14159265f) * std::sin(3.14159265f * t));
        return std::sin(phi) * env * 0.34f;
    });

    // PoliceSirenYelp: rhythmic warm pursuit yelp strictly below 600 Hz (360-540 Hz)
    makeBuf(SfxId::PoliceSirenYelp, 1.00f, [](float t, float u, auto& /*noise*/) {
        float env = std::sin(3.14159f * u);
        // Phase integral of f(t) = 450 - 90*cos(6*pi*t)
        float phi = TWO_PI * (450.0f * t - (90.0f / (6.0f * 3.14159265f)) * std::sin(6.0f * 3.14159265f * t));
        return std::sin(phi) * env * 0.36f;
    });

    // WastedSting: deep cinematic bass-drop + echoing low drone for iconic GTA 'wasted' sequence
    makeBuf(SfxId::WastedSting, 1.85f, [](float t, float u, auto& noise) {
        float punch = std::exp(-u * 6.0f);
        float drone = std::exp(-u * 1.35f) * std::min(1.0f, u * 18.0f);
        float fSub  = 64.0f - 34.0f * std::min(1.0f, u * 1.6f);
        float sub   = std::sin(TWO_PI * fSub * t) * 1.15f * (0.45f * punch + 0.55f * drone);
        float fifth = std::sin(TWO_PI * (fSub * 1.498f) * t) * 0.36f * drone;
        float echo  = std::sin(TWO_PI * 110.0f * t) * 0.18f * std::exp(-u * 2.2f) * (0.65f + 0.35f * std::sin(TWO_PI * 3.5f * t));
        float thud  = noise() * 0.48f * std::exp(-u * 16.0f);
        return std::tanh((sub + fifth + echo + thud) * 1.85f) * 0.94f;
    });

    // BushCrunch: crisp leafy foliage rustle & snap when smashing median shrubs
    makeBuf(SfxId::BushCrunch, 0.24f, [](float t, float u, auto& noise) {
        float env = std::sin(3.14159f * u) * std::exp(-u * 2.4f);
        float twig = std::sin(TWO_PI * (240.0f - 90.0f * u) * t) * 0.28f * std::exp(-u * 12.0f);
        return std::tanh((noise() * 0.72f + twig) * 1.6f) * env * 0.65f;
    });

    // v3.5.0: Rain & OKC urban ambience fallback synth (overridden by 44.1 kHz studio WAV)
    makeBuf(SfxId::RainAmbienceLoop, 2.0f, [](float t, float /*u*/, auto& noise) {
        float cityHum = std::sin(TWO_PI * 62.0f * t) * 0.14f + std::sin(TWO_PI * 118.0f * t) * 0.08f;
        return std::tanh((noise() * 0.48f + cityHum) * 1.15f) * 0.55f;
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

    // CarEngineLoop: warm multi-harmonic V8 idle/rev loop (exact integer cycles in 1.0s)
    makeBuf(SfxId::CarEngineLoop, 1.0f, [](float t, float /*u*/, auto& noise) {
        float w = TWO_PI * 56.0f * t;
        float s = 0.48f * std::sin(w) + 0.34f * std::sin(2.0f * w + 0.3f)
                + 0.22f * std::sin(3.0f * w + 0.7f) + 0.14f * std::sin(4.0f * w)
                + 0.16f * std::sin(0.5f * w);
        float lope = 0.88f + 0.12f * std::sin(TWO_PI * 4.0f * t);
        return std::tanh((s * lope + noise() * 0.10f) * 1.4f) * 0.76f;
    });

    // TireScreechLoop: resonant rubber squeal loop
    makeBuf(SfxId::TireScreechLoop, 0.8f, [](float t, float /*u*/, auto& noise) {
        float sq = 0.42f * std::sin(TWO_PI * 1180.0f * t) + 0.26f * std::sin(TWO_PI * 2310.0f * t);
        float mod = 0.82f + 0.18f * std::sin(TWO_PI * 5.0f * t);
        return std::tanh((sq + noise() * 0.35f) * mod * 1.4f) * 0.65f;
    });

    // CarHorn: dual-tone 400Hz + 502Hz automotive horn
    makeBuf(SfxId::CarHorn, 0.40f, [](float t, float u, auto& /*noise*/) {
        float env = std::min(1.0f, u / 0.05f) * std::min(1.0f, (1.0f - u) / 0.09f);
        float s = 0.55f * std::sin(TWO_PI * 400.0f * t) + 0.28f * std::sin(TWO_PI * 800.0f * t)
                + 0.55f * std::sin(TWO_PI * 502.0f * t) + 0.28f * std::sin(TWO_PI * 1004.0f * t);
        return std::tanh(s * 0.95f) * env * 0.80f;
    });

    // CarDoorOpen: metallic latch click + seal release
    makeBuf(SfxId::CarDoorOpen, 0.26f, [](float t, float u, auto& noise) {
        float c1 = std::exp(-u * 34.0f) * (std::sin(TWO_PI * 1600.0f * t) * 0.5f + noise() * 0.6f);
        float whoosh = std::sin(3.14159f * u) * noise() * 0.22f;
        return std::tanh((c1 + whoosh) * 1.5f) * 0.78f;
    });

    // CarDoorClose: solid damped automotive door thud
    makeBuf(SfxId::CarDoorClose, 0.22f, [](float t, float u, auto& noise) {
        float env = std::exp(-u * 14.0f);
        float thud = std::sin(TWO_PI * (95.0f - 45.0f * u) * t) * 0.92f + noise() * 0.35f;
        return std::tanh(thud * 1.7f) * env * 0.88f;
    });

    // CarCrash: metallic crumple impact + bass boom
    makeBuf(SfxId::CarCrash, 0.52f, [](float t, float u, auto& noise) {
        float boom = std::exp(-u * 7.5f) * std::sin(TWO_PI * (110.0f - 60.0f * u) * t) * 0.95f;
        float crunch = std::exp(-u * 5.2f) * noise() * 0.85f;
        return std::tanh((boom + crunch) * 1.9f) * 0.92f;
    });

    // DinoRoarLarge: deep Jurassic T-Rex / Spino / Allo roar
    makeBuf(SfxId::DinoRoarLarge, 1.25f, [](float t, float u, auto& noise) {
        float env = std::min(1.0f, u / 0.10f) * std::exp(-std::max(0.0f, u - 0.28f) * 2.8f);
        float f = 132.0f - 58.0f * u + 16.0f * std::sin(TWO_PI * 17.0f * t);
        float growl = 0.55f * std::sin(TWO_PI * f * t) + 0.32f * std::sin(TWO_PI * f * 2.0f * t) + 0.20f * std::sin(TWO_PI * f * 0.5f * t);
        return std::tanh((growl + noise() * 0.38f) * 1.9f) * env * 0.62f;
    });

    // DinoChirpRaptor: sharp barking predatory chirp
    makeBuf(SfxId::DinoChirpRaptor, 0.44f, [](float t, float u, auto& noise) {
        float e1 = (u < 0.42f) ? std::sin(3.14159f * (u / 0.42f)) : 0.0f;
        float e2 = (u >= 0.48f && u <= 0.98f) ? std::sin(3.14159f * ((u - 0.48f) / 0.50f)) : 0.0f;
        float env = std::max(e1, e2 * 0.9f);
        float f = 540.0f + 340.0f * std::sin(3.14159f * u);
        return std::tanh((0.60f * std::sin(TWO_PI * f * t) + 0.28f * std::sin(TWO_PI * f * 2.0f * t) + noise() * 0.30f) * 1.6f) * env * 0.84f;
    });

    // DinoBellowHerbivore: deep resonant sauropod/herbivore bellow
    makeBuf(SfxId::DinoBellowHerbivore, 1.35f, [](float t, float u, auto& noise) {
        float env = std::min(1.0f, u / 0.16f) * std::exp(-std::max(0.0f, u - 0.35f) * 2.4f);
        float f = 104.0f + 34.0f * std::sin(3.14159f * u) - 24.0f * u;
        return std::tanh((0.62f * std::sin(TWO_PI * f * t) + 0.32f * std::sin(TWO_PI * f * 2.0f * t) + noise() * 0.14f) * 1.35f) * env * 0.86f;
    });

    // DinoScreechFlyer: piercing Pteranodon / Quetzalcoatlus screech
    makeBuf(SfxId::DinoScreechFlyer, 0.80f, [](float t, float u, auto& noise) {
        float env = std::min(1.0f, u / 0.06f) * std::exp(-std::max(0.0f, u - 0.25f) * 3.1f);
        float f = 1460.0f - 500.0f * u + 85.0f * std::sin(TWO_PI * 29.0f * t);
        return std::tanh((0.52f * std::sin(TWO_PI * f * t) + 0.24f * std::sin(TWO_PI * f * 2.0f * t) + noise() * 0.34f) * 1.5f) * env * 0.48f;
    });

    // DinoWingFlap: leathery air whoosh
    makeBuf(SfxId::DinoWingFlap, 0.32f, [](float t, float u, auto& noise) {
        float env = std::sin(3.14159f * u);
        float thump = std::sin(TWO_PI * (70.0f - 30.0f * u) * t) * 0.45f * std::exp(-u * 6.0f);
        return std::tanh((thump + noise() * 0.55f) * 1.45f) * env * 0.80f;
    });
}

void AudioEngine::SubmitLoopVoices()
{
    if (!m_ready) return;
    auto submitLoop = [&](IXAudio2SourceVoice* v, SfxId id) {
        if (!v) return;
        const auto& buf = m_buffers[static_cast<int>(id)].samples;
        if (buf.empty()) return;
        v->Stop(0);
        v->FlushSourceBuffers();
        v->SetVolume(0.0f);
        v->SetFrequencyRatio(1.0f);
        XAUDIO2_BUFFER xb = {};
        xb.AudioBytes = static_cast<UINT32>(buf.size() * sizeof(int16_t));
        xb.pAudioData = reinterpret_cast<const BYTE*>(buf.data());
        xb.LoopCount = XAUDIO2_LOOP_INFINITE;
        if (SUCCEEDED(v->SubmitSourceBuffer(&xb)))
            v->Start(0);
    };
    submitLoop(m_engineVoice, SfxId::CarEngineLoop);
    submitLoop(m_screechVoice, SfxId::TireScreechLoop);
    submitLoop(m_ambienceVoice, SfxId::RainAmbienceLoop);
    m_sirenYelpLoaded = false;
    submitLoop(m_sirenVoice, SfxId::PoliceSiren);
}

void AudioEngine::UpdateVehicleAudio(bool active, float rpmNorm, float throttle, float slipIntensity, float speedMps)
{
    if (!m_ready) return;
    float targetEngVol = 0.0f;
    float targetEngPitch = 0.72f;
    float targetScrVol = 0.0f;
    float targetScrPitch = 1.0f;

    if (active)
    {
        float r = std::clamp(rpmNorm, 0.0f, 1.0f);
        float th = std::clamp(throttle, 0.0f, 1.0f);
        // v4.4.0: Warm, smooth engine gain & pitch curve (zero harsh synthetic drone!)
        targetEngVol = std::clamp(0.20f + th * 0.26f + r * 0.16f, 0.18f, 0.62f);
        targetEngPitch = std::clamp(0.74f + r * 0.76f + th * 0.06f, 0.68f, 1.58f);

        if (slipIntensity > 0.26f && speedMps > 3.5f)
        {
            float s = std::clamp((slipIntensity - 0.26f) / 0.74f, 0.0f, 1.0f);
            targetScrVol = s * 0.52f;
            targetScrPitch = std::clamp(0.88f + s * 0.26f + std::min(speedMps * 0.004f, 0.18f), 0.75f, 1.45f);
        }
    }

    m_engineVolSmooth += (targetEngVol - m_engineVolSmooth) * (active ? 0.22f : 0.45f);
    m_screechVolSmooth += (targetScrVol - m_screechVolSmooth) * (active ? 0.28f : 0.50f);
    if (!active && m_engineVolSmooth < 0.003f) m_engineVolSmooth = 0.0f;
    if (targetScrVol <= 0.0f && m_screechVolSmooth < 0.003f) m_screechVolSmooth = 0.0f;

    if (m_engineVoice)
    {
        m_engineVoice->SetVolume(m_engineVolSmooth);
        m_engineVoice->SetFrequencyRatio(targetEngPitch);
    }
    if (m_screechVoice)
    {
        m_screechVoice->SetVolume(m_screechVolSmooth);
        m_screechVoice->SetFrequencyRatio(targetScrPitch);
    }
}

void AudioEngine::UpdateAmbience(float rainIntensity, float cityActivity)
{
    if (!m_ready || !m_ambienceVoice) return;
    float r = std::clamp(rainIntensity, 0.0f, 1.0f);
    float c = std::clamp(cityActivity, 0.0f, 1.0f);
    // v4.3.0: Eliminate constant muffled background drone! Only play rain loop when actually raining & unpaused.
    float targetVol = (r > 0.05f && c > 0.01f) ? std::clamp(0.32f * r * c, 0.0f, 0.36f) : 0.0f;
    m_ambienceVolSmooth += (targetVol - m_ambienceVolSmooth) * 0.16f;
    if (targetVol <= 0.0f && m_ambienceVolSmooth < 0.002f) m_ambienceVolSmooth = 0.0f;
    m_ambienceVoice->SetVolume(m_ambienceVolSmooth);
    m_ambienceVoice->SetFrequencyRatio(0.96f + 0.10f * r);
}

void AudioEngine::UpdatePoliceSiren(bool activePursuit, float nearestDistMeters, bool urgentYelp, float dt, bool hardMute)
{
    float sdt = std::clamp(dt, 0.0f, 0.1f);
    m_audioClockSec += sdt;
    if (!m_ready || !m_sirenVoice) return;
    if (hardMute)
    {
        m_sirenVolSmooth = 0.0f;
        m_sirenVoice->SetVolume(0.0f);
        return;
    }

    // v4.4.0: Smooth 3D distance-attenuated police siren (fades smoothly to 0 beyond 95 m, soft gain, zero click on mode switch!)
    constexpr float kMaxAudibleDist = 95.0f;
    constexpr float kMaxSirenGain   = 0.20f;
    float targetVol = 0.0f;
    if (activePursuit && nearestDistMeters < kMaxAudibleDist)
    {
        float dNorm = std::clamp(nearestDistMeters / kMaxAudibleDist, 0.0f, 1.0f);
        float atten = (1.0f - dNorm) * (1.0f - dNorm); // Smooth quadratic 3D distance rolloff to 0 at 95m
        targetVol = kMaxSirenGain * atten;
    }

    // Crossfade-safe Wail <-> Yelp transition: fade voice down before swapping buffer so XAudio2 NEVER clicks!
    bool wantYelp = activePursuit && urgentYelp && (nearestDistMeters < 34.0f);
    if (wantYelp != m_sirenYelpLoaded)
    {
        targetVol = 0.0f;
        if (m_sirenVolSmooth < 0.008f)
        {
            m_sirenYelpLoaded = wantYelp;
            const auto& buf = m_buffers[static_cast<int>(wantYelp ? SfxId::PoliceSirenYelp : SfxId::PoliceSiren)].samples;
            if (!buf.empty())
            {
                m_sirenVoice->SetVolume(0.0f);
                m_sirenVoice->Stop(0);
                m_sirenVoice->FlushSourceBuffers();
                XAUDIO2_BUFFER xb = {};
                xb.AudioBytes = static_cast<UINT32>(buf.size() * sizeof(int16_t));
                xb.pAudioData = reinterpret_cast<const BYTE*>(buf.data());
                xb.LoopCount = XAUDIO2_LOOP_INFINITE;
                if (SUCCEEDED(m_sirenVoice->SubmitSourceBuffer(&xb)))
                    m_sirenVoice->Start(0);
            }
        }
    }

    float fadeRate = (targetVol > m_sirenVolSmooth) ? 2.6f : 4.2f; // ~0.65s smooth fade-in, ~0.45s fade-out
    m_sirenVolSmooth += (targetVol - m_sirenVolSmooth) * std::min(1.0f, fadeRate * sdt);
    if (m_sirenVolSmooth < 0.0015f && targetVol <= 0.0f) m_sirenVolSmooth = 0.0f;

    m_sirenVoice->SetVolume(m_sirenVolSmooth);
    // Subtle distance pitch shift (slightly darker/lower when far away)
    float distPitch = 1.01f - std::clamp(nearestDistMeters / kMaxAudibleDist, 0.0f, 1.0f) * 0.06f;
    m_sirenVoice->SetFrequencyRatio(std::clamp(distPitch, 0.92f, 1.04f));
}

void AudioEngine::Play(SfxId id, float volume, float pitch)
{
    if (!m_ready) return;
    // v4.1.0: Police sirens are strictly driven by the single global m_sirenVoice bus (never stack one-shots!)
    if (id == SfxId::PoliceSiren || id == SfxId::PoliceSirenYelp) return;
    int idx = static_cast<int>(id);
    if (idx < 0 || idx >= static_cast<int>(SfxId::Count)) return;
    const auto& buf = m_buffers[idx].samples;
    if (buf.empty()) return;

    // v4.1.0: Per-SFX cooldowns to prevent 4P split-screen gunfire/roar/screech/crash audio overload
    float minGap = 0.035f;
    switch (id)
    {
        case SfxId::GunPistol:
        case SfxId::GunRifle:      minGap = 0.055f; break;
        case SfxId::GunShotgun:
        case SfxId::GunSniper:     minGap = 0.10f;  break;
        case SfxId::CarCrash:      minGap = 0.18f;  break;
        case SfxId::BattleHit:     minGap = 0.08f;  break;
        case SfxId::DinoRoar:
        case SfxId::DinoRoarLarge:
        case SfxId::DinoBellowHerbivore: minGap = 0.45f; break;
        case SfxId::DinoScreechFlyer:
        case SfxId::DinoChirpRaptor:     minGap = 0.35f; break;
        case SfxId::DinoWingFlap:  minGap = 0.18f;  break;
        case SfxId::Footstep:      minGap = 0.08f;  break;
        case SfxId::DinoStomp:     minGap = 0.14f;  break;
        default: break;
    }
    if ((m_audioClockSec - m_lastPlaySec[idx]) < minGap && m_lastPlaySec[idx] > 0.0f) return;
    m_lastPlaySec[idx] = m_audioClockSec;

    // Count active voices for soft-limiting headroom so 4P chaos never clips/distorts
    int activeVoices = 0;
    for (int k = 0; k < VOICE_POOL_SIZE; ++k)
    {
        if (!m_voices[k]) continue;
        XAUDIO2_VOICE_STATE vst = {};
        m_voices[k]->GetState(&vst);
        if (vst.BuffersQueued > 0) ++activeVoices;
    }
    float polyScale = (activeVoices > 4) ? (1.0f / (1.0f + 0.14f * static_cast<float>(activeVoices - 4))) : 1.0f;
    volume = std::clamp(volume * polyScale, 0.0f, 0.92f);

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
    xb.LoopCount = 0; // v4.5.0: strictly one-shot, NEVER loop gunfire!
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
    uint32_t fileSampleRate = SAMPLE_RATE;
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
            if (sr >= 8000 && sr <= 96000) fileSampleRate = sr;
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
            // v3.5.0: Linearly resample legacy 22.05 kHz Wi-Fi override WAVs to 44.1 kHz cleanly
            if (!outSamples.empty() && fileSampleRate != SAMPLE_RATE)
            {
                double ratio = static_cast<double>(fileSampleRate) / static_cast<double>(SAMPLE_RATE);
                size_t newLen = std::max<size_t>(1, static_cast<size_t>(outSamples.size() / ratio));
                std::vector<int16_t> resampled(newLen);
                for (size_t i = 0; i < newLen; ++i)
                {
                    double srcPos = i * ratio;
                    size_t i0 = std::min(static_cast<size_t>(srcPos), outSamples.size() - 1);
                    size_t i1 = std::min(i0 + 1, outSamples.size() - 1);
                    double frac = srcPos - static_cast<double>(i0);
                    double v = outSamples[i0] * (1.0 - frac) + outSamples[i1] * frac;
                    resampled[i] = static_cast<int16_t>(std::clamp(v, -32767.0, 32767.0));
                }
                outSamples = std::move(resampled);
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
    static const char* kBundled[static_cast<int>(SfxId::Count)] = {
        "audio/footstep.wav", "audio/dino_roar_large.wav", "audio/egg_hatch.wav",
        "audio/tree_chop.wav", "audio/mineral_strike.wav", "audio/lasso_throw.wav",
        "audio/battle_hit.wav", "audio/coin_reward.wav", "audio/ui_click.wav",
        "audio/gun_pistol.wav", "audio/gun_shotgun.wav", "audio/gun_rifle.wav",
        "audio/gun_sniper.wav", "audio/rocket_launch.wav", "audio/explosion.wav",
        "audio/police_siren.wav", "audio/dino_stomp.wav", "audio/melee_swing.wav", "audio/reload_click.wav",
        "audio/car_engine_loop.wav", "audio/tire_screech_loop.wav", "audio/car_horn.wav",
        "audio/car_door_open.wav", "audio/car_door_close.wav", "audio/car_crash.wav",
        "audio/dino_roar_large.wav", "audio/dino_chirp_raptor.wav", "audio/dino_bellow_herbivore.wav",
        "audio/dino_screech_flyer.wav", "audio/dino_wing_flap.wav",
        "audio/police_siren_yelp.wav", "audio/wasted_sting.wav", "audio/bush_crunch.wav",
        "audio/rain_ambience_loop.wav"
    };
    static const char* kOverrides[static_cast<int>(SfxId::Count)] = {
        "sfx/footstep.wav", "sfx/dino_roar.wav", "sfx/egg_hatch.wav",
        "sfx/tree_chop.wav", "sfx/mineral_strike.wav", "sfx/lasso_throw.wav",
        "sfx/battle_hit.wav", "sfx/coin_reward.wav", "sfx/ui_click.wav",
        "sfx/gun_pistol.wav", "sfx/gun_shotgun.wav", "sfx/gun_rifle.wav",
        "sfx/gun_sniper.wav", "sfx/rocket_launch.wav", "sfx/explosion.wav",
        "sfx/police_siren.wav", "sfx/dino_stomp.wav", "sfx/melee_swing.wav", "sfx/reload_click.wav",
        "sfx/car_engine_loop.wav", "sfx/tire_screech_loop.wav", "sfx/car_horn.wav",
        "sfx/car_door_open.wav", "sfx/car_door_close.wav", "sfx/car_crash.wav",
        "sfx/dino_roar_large.wav", "sfx/dino_chirp_raptor.wav", "sfx/dino_bellow_herbivore.wav",
        "sfx/dino_screech_flyer.wav", "sfx/dino_wing_flap.wav",
        "sfx/police_siren_yelp.wav", "sfx/wasted_sting.wav", "sfx/bush_crunch.wav",
        "sfx/rain_ambience_loop.wav"
    };
    for (int i = 0; i < static_cast<int>(SfxId::Count); ++i)
    {
        std::vector<int16_t> loaded;
        if (resolver.HasOverride(kOverrides[i]) && LoadWavPcm16Mono(resolver.Resolve(kOverrides[i]), loaded))
            m_buffers[i].samples = std::move(loaded);
        else if (LoadWavPcm16Mono(resolver.Resolve(kBundled[i]), loaded))
            m_buffers[i].samples = std::move(loaded);
    }
    SubmitLoopVoices();
}

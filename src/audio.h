#pragma once
#include <xaudio2.h>
#include <wrl/client.h>
#include <cstdint>
#include <string>
#include <vector>

class AssetResolver;

enum class SfxId
{
    Footstep = 0,
    DinoRoar,
    EggHatch,
    TreeChop,
    MineralStrike,
    LassoThrow,
    BattleHit,
    CoinReward,
    UiClick,
    GunPistol,
    GunShotgun,
    GunRifle,
    GunSniper,
    RocketLaunch,
    Explosion,
    PoliceSiren,
    DinoStomp,
    MeleeSwing,
    ReloadClick,
    // v3.1.0: Car & Species-Appropriate Dinosaur Audio
    CarEngineLoop,
    TireScreechLoop,
    CarHorn,
    CarDoorOpen,
    CarDoorClose,
    CarCrash,
    DinoRoarLarge,
    DinoChirpRaptor,
    DinoBellowHerbivore,
    DinoScreechFlyer,
    DinoWingFlap,
    // v3.4.0: Urgent police yelp, iconic GTA 'wasted' bass-drop drone, and breakable bush foliage crunch
    PoliceSirenYelp,
    WastedSting,
    BushCrunch,
    // v3.5.0: 44.1 kHz studio rain & OKC urban ambience loop
    RainAmbienceLoop,
    Count
};

class AudioEngine
{
public:
    bool Init();
    void Shutdown();
    void LoadOverrides(const AssetResolver& resolver);
    void SetMasterVolume(float vol);
    float GetMasterVolume() const { return m_masterVolume; }
    void Play(SfxId id, float volume = 0.7f, float pitch = 1.0f);
    void UpdateVehicleAudio(bool active, float rpmNorm, float throttle, float slipIntensity, float speedMps);
    void UpdateAmbience(float rainIntensity, float cityActivity);
    // v4.1.0: Single global police siren bus (hard cap = 1 voice across all 4 players, 3D distance fade, max gain 0.25)
    void UpdatePoliceSiren(bool activePursuit, float nearestDistMeters, bool urgentYelp, float dt, bool hardMute = false);

private:
    struct SoundBuffer
    {
        std::vector<int16_t> samples;
    };

    void SynthesizeAll();
    void SubmitLoopVoices();

    Microsoft::WRL::ComPtr<IXAudio2> m_xaudio;
    IXAudio2MasteringVoice* m_master = nullptr;
    static constexpr int VOICE_POOL_SIZE = 24;
    IXAudio2SourceVoice* m_voices[VOICE_POOL_SIZE] = {};
    IXAudio2SourceVoice* m_engineVoice = nullptr;
    IXAudio2SourceVoice* m_screechVoice = nullptr;
    IXAudio2SourceVoice* m_ambienceVoice = nullptr;
    IXAudio2SourceVoice* m_sirenVoice = nullptr;
    bool m_sirenYelpLoaded = false;
    int m_nextVoice = 0;
    bool m_ready = false;
    float m_masterVolume = 1.0f;
    float m_engineVolSmooth = 0.0f;
    float m_screechVolSmooth = 0.0f;
    float m_ambienceVolSmooth = 0.0f;
    float m_sirenVolSmooth = 0.0f;
    float m_audioClockSec = 0.0f;
    float m_lastPlaySec[static_cast<int>(SfxId::Count)] = {};

    SoundBuffer m_buffers[static_cast<int>(SfxId::Count)];
};

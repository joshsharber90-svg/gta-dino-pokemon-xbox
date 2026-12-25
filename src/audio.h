#pragma once
#include <xaudio2.h>
#include <wrl/client.h>
#include <cstdint>
#include <vector>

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
    Count
};

class AudioEngine
{
public:
    bool Init();
    void Shutdown();
    void Play(SfxId id, float volume = 0.7f, float pitch = 1.0f);

private:
    struct SoundBuffer
    {
        std::vector<int16_t> samples;
    };

    void SynthesizeAll();

    Microsoft::WRL::ComPtr<IXAudio2> m_xaudio;
    IXAudio2MasteringVoice* m_master = nullptr;
    static constexpr int VOICE_POOL_SIZE = 12;
    IXAudio2SourceVoice* m_voices[VOICE_POOL_SIZE] = {};
    int m_nextVoice = 0;
    bool m_ready = false;

    SoundBuffer m_buffers[static_cast<int>(SfxId::Count)];
};

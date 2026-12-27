#pragma once
#include <cstdint>

static constexpr int MAX_LOCAL_PLAYERS = 4;

struct PlayerInputState
{
    bool  connected = false;
    float moveX = 0.0f;
    float moveZ = 0.0f;
    float lookX = 0.0f;
    float lookY = 0.0f;
    bool  sprinting = false; // toggled by LS click ONLY (RT never sprints)

    float triggerLT = 0.0f;
    float triggerRT = 0.0f;
    bool  holdLT = false;
    bool  holdRT = false;
    bool  holdA = false;
    bool  holdB = false;
    bool  holdLB = false;
    bool  holdRB = false;

    // Edge-triggered presses
    bool btnA = false;
    bool btnB = false;
    bool btnX = false;
    bool btnY = false;
    bool btnLB = false;
    bool btnRB = false;
    bool btnMenu = false;
    bool btnView = false;
    bool btnRS = false;
    bool btnRTClick = false;
    bool dpadUp = false;
    bool dpadDown = false;
    bool dpadLeft = false;
    bool dpadRight = false;
    bool stickMenuUp = false;
    bool stickMenuDown = false;
    bool stickMenuLeft = false;
    bool stickMenuRight = false;
};

class InputManager
{
public:
    void Poll(void* coreWindowPtr, float dt);
    int GetActivePlayerCount() const { return m_activePlayers; }
    const PlayerInputState& GetPlayer(int idx) const { return m_players[idx]; }

private:
    PlayerInputState m_players[MAX_LOCAL_PLAYERS] = {};
    uint32_t m_prevButtons[MAX_LOCAL_PLAYERS] = {};
    bool m_prevRT[MAX_LOCAL_PLAYERS] = {};
    int  m_prevStickY[MAX_LOCAL_PLAYERS] = {};
    int  m_prevStickX[MAX_LOCAL_PLAYERS] = {};
    bool m_prevKb[16] = {};
    int m_activePlayers = 1;
};

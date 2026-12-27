#include "input.h"
#include <windows.h>
#include <winrt/Windows.Foundation.Collections.h>
#include <winrt/Windows.Gaming.Input.h>
#include <winrt/Windows.System.h>
#include <winrt/Windows.UI.Core.h>
#include <algorithm>
#include <cmath>

using namespace winrt::Windows::Gaming::Input;
using namespace winrt::Windows::System;
using namespace winrt::Windows::UI::Core;

// Radial deadzone with std::isfinite NaN guard
static void ApplyRadialDeadzone(float rawX, float rawY, float dz, float& outX, float& outY)
{
    if (!std::isfinite(rawX) || !std::isfinite(rawY))
    {
        outX = 0.0f;
        outY = 0.0f;
        return;
    }
    float mag = std::sqrt(rawX * rawX + rawY * rawY);
    if (!std::isfinite(mag) || mag < dz)
    {
        outX = 0.0f;
        outY = 0.0f;
        return;
    }
    float scaled = std::min((mag - dz) / (1.0f - dz), 1.0f);
    outX = (rawX / mag) * scaled;
    outY = (rawY / mag) * scaled;
}

void InputManager::Poll(void* coreWindowPtr, float /*dt*/)
{
    auto pads = Gamepad::Gamepads();
    int padCount = static_cast<int>(pads.Size());
    m_activePlayers = std::clamp(padCount, 1, MAX_LOCAL_PLAYERS);

    for (int i = 0; i < MAX_LOCAL_PLAYERS; ++i)
    {
        bool prevSprint = m_players[i].sprinting;
        m_players[i] = PlayerInputState{};
        m_players[i].sprinting = prevSprint;

        if (i < padCount)
        {
            auto pad = pads.GetAt(static_cast<uint32_t>(i));
            auto r = pad.GetCurrentReading();
            m_players[i].connected = true;

            ApplyRadialDeadzone(
                static_cast<float>(r.LeftThumbstickX),
                static_cast<float>(r.LeftThumbstickY),
                0.15f,
                m_players[i].moveX,
                m_players[i].moveZ
            );
            ApplyRadialDeadzone(
                static_cast<float>(r.RightThumbstickX),
                static_cast<float>(r.RightThumbstickY),
                0.15f,
                m_players[i].lookX,
                m_players[i].lookY
            );

            uint32_t cur = static_cast<uint32_t>(r.Buttons);
            uint32_t prev = m_prevButtons[i];
            auto pressed = [&](GamepadButtons b) {
                uint32_t mask = static_cast<uint32_t>(b);
                return ((cur & mask) != 0) && ((prev & mask) == 0);
            };

            // LS click toggles sprint (RT NEVER sprints)
            if (pressed(GamepadButtons::LeftThumbstick))
                m_players[i].sprinting = !m_players[i].sprinting;
            if (std::fabs(m_players[i].moveX) < 0.05f && std::fabs(m_players[i].moveZ) < 0.05f)
                m_players[i].sprinting = false;

            m_players[i].btnA = pressed(GamepadButtons::A);
            m_players[i].btnB = pressed(GamepadButtons::B);
            m_players[i].holdA = (cur & static_cast<uint32_t>(GamepadButtons::A)) != 0;
            m_players[i].holdB = (cur & static_cast<uint32_t>(GamepadButtons::B)) != 0;
            m_players[i].btnX = pressed(GamepadButtons::X);
            m_players[i].btnY = pressed(GamepadButtons::Y);
            m_players[i].btnLB = pressed(GamepadButtons::LeftShoulder);
            m_players[i].btnRB = pressed(GamepadButtons::RightShoulder);
            m_players[i].holdLB = (cur & static_cast<uint32_t>(GamepadButtons::LeftShoulder)) != 0;
            m_players[i].holdRB = (cur & static_cast<uint32_t>(GamepadButtons::RightShoulder)) != 0;
            m_players[i].btnMenu = pressed(GamepadButtons::Menu);
            m_players[i].btnView = pressed(GamepadButtons::View);
            m_players[i].btnRS = pressed(GamepadButtons::RightThumbstick);
            m_players[i].dpadUp = pressed(GamepadButtons::DPadUp);
            m_players[i].dpadDown = pressed(GamepadButtons::DPadDown);
            m_players[i].dpadLeft = pressed(GamepadButtons::DPadLeft);
            m_players[i].dpadRight = pressed(GamepadButtons::DPadRight);

            // Left Stick edge-triggered Up/Down for kid-friendly menu navigation alongside D-Pad!
            int syDir = (m_players[i].moveZ > 0.55f) ? 1 : ((m_players[i].moveZ < -0.55f) ? -1 : 0);
            m_players[i].stickMenuUp   = (syDir == 1 && m_prevStickY[i] != 1);
            m_players[i].stickMenuDown = (syDir == -1 && m_prevStickY[i] != -1);
            m_prevStickY[i] = syDir;
            int sxDir = (m_players[i].moveX > 0.55f) ? 1 : ((m_players[i].moveX < -0.55f) ? -1 : 0);
            m_players[i].stickMenuRight = (sxDir == 1 && m_prevStickX[i] != 1);
            m_players[i].stickMenuLeft  = (sxDir == -1 && m_prevStickX[i] != -1);
            m_prevStickX[i] = sxDir;

            float lt = std::isfinite(r.LeftTrigger) ? static_cast<float>(r.LeftTrigger) : 0.0f;
            float rt = std::isfinite(r.RightTrigger) ? static_cast<float>(r.RightTrigger) : 0.0f;
            m_players[i].triggerLT = std::clamp(lt, 0.0f, 1.0f);
            m_players[i].triggerRT = std::clamp(rt, 0.0f, 1.0f);
            m_players[i].holdLT = m_players[i].triggerLT > 0.35f;
            m_players[i].holdRT = m_players[i].triggerRT > 0.45f;
            m_players[i].btnRTClick = m_players[i].holdRT && !m_prevRT[i];

            m_prevRT[i] = m_players[i].holdRT;
            m_prevButtons[i] = cur;
        }
    }

    // Keyboard fallback for P1 (works alongside or without controller)
    if (coreWindowPtr)
    {
        auto* win = static_cast<CoreWindow*>(coreWindowPtr);
        auto keyDown = [&](VirtualKey k) {
            return (win->GetKeyState(k) & CoreVirtualKeyStates::Down) == CoreVirtualKeyStates::Down;
        };
        auto kbEdge = [&](int slot, VirtualKey k) {
            bool down = keyDown(k);
            bool edge = down && !m_prevKb[slot];
            m_prevKb[slot] = down;
            return edge;
        };

        auto& p0 = m_players[0];
        p0.connected = true;
        if (keyDown(VirtualKey::W)) p0.moveZ += 1.0f;
        if (keyDown(VirtualKey::S)) p0.moveZ -= 1.0f;
        if (keyDown(VirtualKey::D)) p0.moveX += 1.0f;
        if (keyDown(VirtualKey::A)) p0.moveX -= 1.0f;
        if (keyDown(VirtualKey::Left))  p0.lookX -= 0.85f;
        if (keyDown(VirtualKey::Right)) p0.lookX += 0.85f;
        if (keyDown(VirtualKey::Up))    p0.lookY += 0.65f;
        if (keyDown(VirtualKey::Down))  p0.lookY -= 0.65f;
        if (keyDown(VirtualKey::Shift)) p0.sprinting = true;

        if (kbEdge(0, VirtualKey::Space) || kbEdge(1, VirtualKey::Enter)) p0.btnA = true;
        if (kbEdge(2, VirtualKey::Q)) p0.btnB = true;
        if (keyDown(VirtualKey::Space)) p0.holdA = true;
        if (keyDown(VirtualKey::Q)) p0.holdB = true;
        if (kbEdge(3, VirtualKey::E)) p0.btnX = true;
        if (kbEdge(4, VirtualKey::F)) p0.btnY = true;
        if (kbEdge(5, VirtualKey::Number1)) p0.btnLB = true;
        if (kbEdge(6, VirtualKey::Number2)) p0.btnRB = true;
        if (keyDown(VirtualKey::Number1)) p0.holdLB = true;
        if (keyDown(VirtualKey::Number2)) p0.holdRB = true;
        if (kbEdge(7, VirtualKey::Escape)) p0.btnMenu = true;
        if (kbEdge(11, VirtualKey::M)) p0.btnView = true;
        if (kbEdge(8, VirtualKey::R)) { p0.btnRTClick = true; p0.holdRT = true; }
        if (kbEdge(9, VirtualKey::I)) p0.dpadUp = true;
        if (kbEdge(10, VirtualKey::C)) p0.dpadDown = true;
        if (kbEdge(12, VirtualKey::V)) p0.btnRS = true;
        if (kbEdge(13, VirtualKey::T)) p0.dpadRight = true;
        if (keyDown(VirtualKey::Control)) p0.holdLT = true;

        p0.moveX = std::clamp(p0.moveX, -1.0f, 1.0f);
        p0.moveZ = std::clamp(p0.moveZ, -1.0f, 1.0f);
    }
}

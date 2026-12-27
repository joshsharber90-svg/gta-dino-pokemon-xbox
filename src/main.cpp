#include <windows.h>
#include <winrt/Windows.ApplicationModel.h>
#include <winrt/Windows.ApplicationModel.Core.h>
#include <winrt/Windows.Foundation.h>
#include <winrt/Windows.Graphics.Display.h>
#include <winrt/Windows.Storage.h>
#include <winrt/Windows.UI.Core.h>

#include "asset_resolver.h"
#include "audio.h"
#include "city_world.h"
#include "content_updater.h"
#include "gameplay.h"
#include "hud.h"
#include "input.h"
#include "renderer.h"
#include "save_system.h"

#include <algorithm>
#include <mutex>
#include <chrono>
#include <cmath>
#include <string>

using namespace winrt;
using namespace winrt::Windows::ApplicationModel;
using namespace winrt::Windows::ApplicationModel::Core;
using namespace winrt::Windows::Storage;
using namespace winrt::Windows::UI::Core;

static std::string WideToUtf8(const std::wstring& w)
{
    if (w.empty()) return {};
    int sz = WideCharToMultiByte(CP_UTF8, 0, w.data(), static_cast<int>(w.size()), nullptr, 0, nullptr, nullptr);
    std::string out(sz, 0);
    WideCharToMultiByte(CP_UTF8, 0, w.data(), static_cast<int>(w.size()), out.data(), sz, nullptr, nullptr);
    return out;
}

class XboxGameApp : public implements<XboxGameApp, IFrameworkViewSource, IFrameworkView>
{
public:
    IFrameworkView CreateView() { return *this; }
    void Initialize(CoreApplicationView const&)
    {
        // v2.1: UWP suspend/resume lifecycle.
        CoreApplication::Suspending([this](auto&&, SuspendingEventArgs const& args) {
            auto deferral = args.SuspendingOperation().GetDeferral();
            // Serialize against the frame loop so Save/ClearState/Trim never race a live draw.
            {
                std::lock_guard<std::mutex> lock(m_renderMutex);
                if (m_rendererReady && !m_savePath.empty())
                    SaveSystem::Save(m_savePath, m_gameplay, m_timeOfDay);
                if (m_rendererReady)
                    m_renderer.Trim();
            }
            deferral.Complete();
        });
        CoreApplication::Resuming([this](auto&&, auto&&) {
            m_resumed = true;
        });
    }

    void SetWindow(CoreWindow const& window)
    {
        m_window = window;
        auto bounds = m_window.Bounds();
        UpdatePixelSize(bounds.Width, bounds.Height);

        // v2.2: Never let Xbox controller B (System Back) exit the game.
        // Leaving the game is ONLY allowed from Pause Menu -> Exit Game.
        SystemNavigationManager::GetForCurrentView().BackRequested(
            [](auto&&, BackRequestedEventArgs const& args) {
                args.Handled(true);
            });

        m_window.Closed([this](auto&&, auto&&) { m_running = false; });
        m_window.SizeChanged([this](auto&&, WindowSizeChangedEventArgs const& args) {
            UpdatePixelSize(args.Size().Width, args.Size().Height);
            std::lock_guard<std::mutex> lock(m_renderMutex);
            if (m_rendererReady && !m_deviceLost) m_renderer.Resize(m_width, m_height);
        });
    }

    void Load(hstring const&) {}

    void Run()
    {
        m_window.Activate();

        std::string pkgRoot = WideToUtf8(Package::Current().InstalledLocation().Path().c_str());
        std::string localRoot = WideToUtf8(ApplicationData::Current().LocalFolder().Path().c_str());
        std::string localContentDir = localRoot + "/content";
        std::string savePath = localRoot + "/savegame.json";
        m_savePath = savePath;

        m_resolver.Init(pkgRoot + "/assets", localContentDir);

        // Start non-blocking Wi-Fi content update check in background
        m_updater.Init(localRoot, localContentDir);
        m_updater.CheckForUpdatesAsync();

        if (!m_renderer.Init(winrt::get_unknown(m_window), m_width, m_height, m_resolver))
            return;
        m_rendererReady = true;

        m_hudReady = m_hud.Init(m_renderer.GetDevice(), m_renderer.GetContext(), m_resolver);
        if (!m_hudReady)
            OutputDebugStringA("GtaDinoPokemonXbox: HUD initialization failed; continuing without HUD.\n");
        m_audio.Init();
        m_audio.LoadOverrides(m_resolver);

        m_gameplay.LoadData(m_resolver);
        m_gameplay.InitNewGame(1);

        m_timeOfDay = 10.5f / 24.0f; // 10:30 AM crisp Oklahoma daylight (1 day = 1 real hour!)
        SaveSystem::Load(savePath, m_gameplay, m_timeOfDay);
        float& timeOfDay = m_timeOfDay;

        m_world.Init(m_renderer.GetDevice(), m_renderer.GetContext(), m_resolver, m_gameplay);
        m_gameplay.buildingDoors = m_world.GetBuildingDoors();
        m_gameplay.EnsureEggsOutsideColliders(m_world.GetColliders());

        auto prevTime = std::chrono::steady_clock::now();
        float totalTime = 0.0f;
        float autoSaveTimer = 60.0f;
        float daySpeed = 1.0f;

        while (m_running)
        {
            // Process window events outside the render lock (SizeChanged takes the lock itself).
            m_window.Dispatcher().ProcessEvents(CoreProcessEventsOption::ProcessAllIfPresent);

            std::lock_guard<std::mutex> frameLock(m_renderMutex);

            auto now = std::chrono::steady_clock::now();
            float dt = std::chrono::duration<float>(now - prevTime).count();
            prevTime = now;
            dt = std::clamp(dt, 0.001f, 0.066f);
            totalTime += dt;

            // Advance Day/Night cycle smoothly (driven by game_config.json!)
            timeOfDay = std::fmod(timeOfDay + (dt / std::max(m_gameplay.cfg.dayLengthSeconds, 60.0f)) * daySpeed, 1.0f);

            // Poll up to 4 Xbox controllers + keyboard fallback
            m_input.Poll(&m_window, dt);
            int activePlayers = m_input.GetActivePlayerCount();
            m_gameplay.EnsurePlayerCount(activePlayers);

            bool requestSave = false;
            bool requestUpdateCheck = false;
            bool requestExit = false;
            bool requestNewGame = false;
            if (!m_deviceLost && m_rendererReady)
            {
            for (int pi = 0; pi < activePlayers; ++pi)
            {
                m_gameplay.UpdatePlayer(
                    pi,
                    m_input.GetPlayer(pi),
                    dt,
                    totalTime,
                    m_world.GetColliders(),
                    m_audio,
                    requestSave,
                    requestUpdateCheck,
                    requestExit,
                    requestNewGame,
                    daySpeed
                );
            }
            if (requestNewGame)
            {
                // Settings -> NEW GAME (RESET SAVE): wipe progress for ALL players and start fresh.
                m_gameplay.InitNewGame(1);
                m_gameplay.EnsureEggsOutsideColliders(m_world.GetColliders());
                m_gameplay.questProgress.assign(m_gameplay.quests.size(), QuestProgress{});
                m_gameplay.newGameConfirmArmed = false;
                timeOfDay = 0.24f;
                for (int i = 0; i < MAX_LOCAL_PLAYERS; ++i)
                {
                    m_gameplay.players[i].menu = MenuMode::None;
                    m_gameplay.players[i].menuCursor = 0;
                    m_gameplay.players[i].toastText = "NEW GAME! All players reset to the beginning.";
                    m_gameplay.players[i].toastTimer = 5.0f;
                }
                SaveSystem::Save(savePath, m_gameplay, timeOfDay);
                autoSaveTimer = 60.0f;
                requestSave = false;
            }
            if (requestExit)
            {
                SaveSystem::Save(savePath, m_gameplay, timeOfDay);
                m_running = false;
                break;
            }

            // Polish: pause menus stop UpdatePlayer before it can silence the looping engine /
            // tire-screech voices, so mute them here whenever a menu is open and no unpaused
            // player is actively driving.
            {
                bool anyMenuOpen = false;
                bool anyActiveDriver = false;
                for (int pi = 0; pi < activePlayers && pi < MAX_LOCAL_PLAYERS; ++pi)
                {
                    const auto& mp = m_gameplay.players[pi];
                    if (mp.menu != MenuMode::None) anyMenuOpen = true;
                    else if (mp.drivingVehicleIdx >= 0) anyActiveDriver = true;
                }
                if (anyMenuOpen && !anyActiveDriver)
                    m_audio.UpdateVehicleAudio(false, 0.0f, 0.0f, 0.0f, 0.0f);
                m_audio.UpdateAmbience(m_gameplay.weather.rainIntensity, anyMenuOpen ? 0.0f : 1.0f);
            }

            m_gameplay.lastTimeOfDay = timeOfDay;
            m_gameplay.UpdateWorldGameplay(dt, totalTime, activePlayers, m_world.GetColliders(), m_audio);
            if (m_gameplay.buildingMeshDirty)
            {
                m_world.RebuildStaticCityGeometry(m_renderer.GetDevice(), m_resolver, m_gameplay);
                m_gameplay.buildingDoors = m_world.GetBuildingDoors();
            }
            m_world.UpdateAI(dt, totalTime, m_gameplay, activePlayers);
            }

            // Auto-save every 60s or on Pause -> Save Now
            autoSaveTimer -= dt;
            if (requestSave || autoSaveTimer <= 0.0f)
            {
                SaveSystem::Save(savePath, m_gameplay, timeOfDay);
                autoSaveTimer = 60.0f;
            }
            if (requestUpdateCheck)
            {
                m_updater.CheckForUpdatesAsync();
            }
            if (m_updater.ConsumeContentUpdatedFlag())
            {
                // Hot-reload game_config.json, data JSONs, and WAV SFX after Wi-Fi content update!
                m_gameplay.LoadData(m_resolver);
                m_audio.LoadOverrides(m_resolver);
                m_gameplay.players[0].toastText = "Wi-Fi Content Updated! New Data Loaded";
                m_gameplay.players[0].toastTimer = 4.5f;
            }

            if (m_resumed)
            {
                // Avoid a huge dt spike after resume.
                m_resumed = false;
                prevTime = std::chrono::steady_clock::now();
            }

            // v2.1: device removed / reset recovery. If an attempt fails, stay in the
            // lost state and retry about every 0.5 s instead of giving up for the session.
            if (m_deviceLost)
            {
                auto attemptNow = std::chrono::steady_clock::now();
                float sinceAttempt = std::chrono::duration<float>(attemptNow - m_lastRecoveryAttempt).count();
                if (m_recoveryAttempted && sinceAttempt < 0.5f) continue;
                m_recoveryAttempted = true;
                m_lastRecoveryAttempt = attemptNow;

                if (TryRecoverDevice())
                {
                    m_deviceLost = false;
                    m_rendererReady = true;
                    OutputDebugStringA("GtaDinoPokemonXbox: D3D device recovered.\n");
                }
                else
                {
                    m_rendererReady = false;
                    OutputDebugStringA("GtaDinoPokemonXbox: D3D device recovery failed; will retry.\n");
                }
                prevTime = std::chrono::steady_clock::now();
                continue;
            }

            if (!m_rendererReady) continue;

            HRESULT presentHr = m_renderer.RenderFrame(
                m_world,
                m_gameplay,
                m_input,
                m_hud,
                totalTime,
                timeOfDay,
                daySpeed,
                m_updater.GetStatus()
            );

            if (presentHr == DXGI_ERROR_DEVICE_REMOVED || presentHr == DXGI_ERROR_DEVICE_RESET)
            {
                OutputDebugStringA("GtaDinoPokemonXbox: D3D device removed/reset; recreating device.\n");
                m_deviceLost = true;
                m_rendererReady = false;
                m_recoveryAttempted = false; // attempt on the next frame
                prevTime = std::chrono::steady_clock::now();
            }
        }

        // Save cleanly on exit
        SaveSystem::Save(savePath, m_gameplay, timeOfDay);
        m_audio.Shutdown();
        CoreApplication::Exit();
    }

    void Uninitialize() {}

private:
    // Release every GPU object that references the old device, then rebuild.
    bool TryRecoverDevice()
    {
        m_hudReady = false;
        m_hud.Reset();
        m_world.ResetGpuResources();
        m_renderer.Reset(); // releases the old swap chain before a new one is created

        if (!m_renderer.Init(winrt::get_unknown(m_window), m_width, m_height, m_resolver))
            return false;

        m_hudReady = m_hud.Init(m_renderer.GetDevice(), m_renderer.GetContext(), m_resolver);
        if (!m_hudReady)
            OutputDebugStringA("GtaDinoPokemonXbox: HUD re-initialization failed after device recovery.\n");
        if (!m_world.Init(m_renderer.GetDevice(), m_renderer.GetContext(), m_resolver, m_gameplay))
            return false;
        return true;
    }

    void UpdatePixelSize(float dipW, float dipH)
    {
        float scale = 1.0f;
        try
        {
            scale = static_cast<float>(winrt::Windows::Graphics::Display::DisplayInformation::GetForCurrentView().RawPixelsPerViewPixel());
        }
        catch (...) { scale = 1.0f; }
        if (!std::isfinite(scale) || scale <= 0.0f) scale = 1.0f;

        float pw = std::isfinite(dipW) ? dipW * scale : 1920.0f;
        float ph = std::isfinite(dipH) ? dipH * scale : 1080.0f;
        pw = std::clamp(pw < 1.0f ? 1920.0f : pw, 1.0f, 3840.0f);
        ph = std::clamp(ph < 1.0f ? 1080.0f : ph, 1.0f, 2160.0f);
        m_width = static_cast<uint32_t>(std::lround(pw));
        m_height = static_cast<uint32_t>(std::lround(ph));
    }

    CoreWindow m_window{ nullptr };
    std::string m_savePath;
    float m_timeOfDay = 10.5f / 24.0f;
    bool m_resumed = false;
    bool m_hudReady = false;
    bool m_running = true;
    bool m_rendererReady = false;
    bool m_deviceLost = false;
    bool m_recoveryAttempted = false;
    std::chrono::steady_clock::time_point m_lastRecoveryAttempt{};
    std::mutex m_renderMutex;
    uint32_t m_width = 1920;
    uint32_t m_height = 1080;

    AssetResolver  m_resolver;
    ContentUpdater m_updater;
    Renderer       m_renderer;
    HudRenderer    m_hud;
    AudioEngine    m_audio;
    InputManager   m_input;
    GameplayState  m_gameplay;
    CityWorld      m_world;
};

int __stdcall wWinMain(HINSTANCE, HINSTANCE, PWSTR, int)
{
    winrt::init_apartment();
    CoreApplication::Run(make<XboxGameApp>());
    return 0;
}

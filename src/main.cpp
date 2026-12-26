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

        m_timeOfDay = 0.24f; // bright morning sun
        SaveSystem::Load(savePath, m_gameplay, m_timeOfDay);
        float& timeOfDay = m_timeOfDay;

        m_world.Init(m_renderer.GetDevice(), m_renderer.GetContext(), m_resolver, m_gameplay);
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
            dt = std::clamp(dt, 0.001f, 0.05f);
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

            m_gameplay.UpdateWorldGameplay(dt, totalTime, activePlayers, m_world.GetColliders(), m_audio);
            m_world.UpdateAI(dt, totalTime, m_gameplay, activePlayers);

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
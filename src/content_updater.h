#pragma once
#include <atomic>
#include <mutex>
#include <string>
#include <thread>

class ContentUpdater
{
public:
    ~ContentUpdater();

    void Init(const std::string& localFolderDir, const std::string& localContentDir);
    void CheckForUpdatesAsync();

    std::string GetStatus() const;
    bool IsBusy() const { return m_busy.load(); }
    bool ConsumeContentUpdatedFlag();

private:
    void WorkerThread();

    std::string m_localFolderDir;
    std::string m_localContentDir;
    std::string m_defaultManifestUrl = "https://raw.githubusercontent.com/joshsharber90-svg/gta-dino-pokemon-xbox/main/content-manifest.json";

    mutable std::mutex m_mutex;
    std::string m_status = "Idle (v2.1.0)";
    std::atomic<bool> m_busy{ false };
    std::atomic<bool> m_updatedFlag{ false };
    std::thread m_worker;
};

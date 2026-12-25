#include "content_updater.h"
#include "asset_resolver.h"
#include "mini_json.h"

#include <windows.h>
#include <winrt/Windows.Foundation.h>
#include <winrt/Windows.Security.Cryptography.h>
#include <winrt/Windows.Security.Cryptography.Core.h>
#include <winrt/Windows.Storage.Streams.h>
#include <winrt/Windows.Web.Http.h>
#include <algorithm>
#include <cctype>
#include <cstring>
#include <filesystem>
#include <fstream>

namespace fs = std::filesystem;

static constexpr uint64_t kMaxManifestBytes = 2ull * 1024ull * 1024ull;   // 2 MB
static constexpr uint64_t kMaxFileBytes     = 64ull * 1024ull * 1024ull;  // 64 MB

// v2.1 hardening: reject unsafe manifest paths.
static bool IsSafeRelativePath(const std::string& rel)
{
    if (rel.empty()) return false;
    if (rel.find("..") != std::string::npos) return false;
    if (rel[0] == '/' || rel[0] == '\\') return false;
    if (rel.find(':') != std::string::npos) return false; // drive letters / NTFS streams / URLs
    for (unsigned char c : rel)
    {
        if (c < 0x20 || c == 0x7F) return false; // control characters
    }
    return true;
}

static std::string ToLowerAscii(std::string s)
{
    std::transform(s.begin(), s.end(), s.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return s;
}

// SHA-256 lowercase hex digest via WinRT Cryptography.
static bool Sha256Hex(const std::string& bytes, std::string& outHex)
{
    try
    {
        using namespace winrt::Windows::Security::Cryptography;
        using namespace winrt::Windows::Security::Cryptography::Core;
        auto alg = HashAlgorithmProvider::OpenAlgorithm(HashAlgorithmNames::Sha256());
        winrt::Windows::Storage::Streams::DataWriter writer;
        if (!bytes.empty())
        {
            writer.WriteBytes(winrt::array_view<const uint8_t>(
                reinterpret_cast<const uint8_t*>(bytes.data()),
                reinterpret_cast<const uint8_t*>(bytes.data()) + bytes.size()));
        }
        auto hash = alg.HashData(writer.DetachBuffer());
        outHex = ToLowerAscii(winrt::to_string(CryptographicBuffer::EncodeToHexString(hash)));
        return true;
    }
    catch (...)
    {
        return false;
    }
}

static std::wstring Utf8ToWide(const std::string& s)
{
    if (s.empty()) return {};
    int sz = MultiByteToWideChar(CP_UTF8, 0, s.data(), static_cast<int>(s.size()), nullptr, 0);
    std::wstring out(sz, 0);
    MultiByteToWideChar(CP_UTF8, 0, s.data(), static_cast<int>(s.size()), out.data(), sz);
    return out;
}

static bool DownloadToString(const std::string& url, std::string& outBytes, uint64_t maxBytes)
{
    try
    {
        winrt::Windows::Web::Http::HttpClient client;
        winrt::Windows::Foundation::Uri uri(Utf8ToWide(url));
        auto resp = client.GetAsync(uri).get();
        if (!resp.IsSuccessStatusCode()) return false;
        auto buf = resp.Content().ReadAsBufferAsync().get();
        auto reader = winrt::Windows::Storage::Streams::DataReader::FromBuffer(buf);
        uint32_t len = buf.Length();
        // v2.1 hardening: reject oversized downloads before copying them anywhere.
        if (static_cast<uint64_t>(len) > maxBytes) return false;
        outBytes.resize(len);
        if (len > 0)
        {
            std::vector<uint8_t> tmp(len);
            reader.ReadBytes(tmp);
            std::memcpy(outBytes.data(), tmp.data(), len);
        }
        return true;
    }
    catch (...)
    {
        return false;
    }
}

ContentUpdater::~ContentUpdater()
{
    if (m_worker.joinable())
        m_worker.join();
}

void ContentUpdater::Init(const std::string& localFolderDir, const std::string& localContentDir)
{
    m_localFolderDir = localFolderDir;
    m_localContentDir = localContentDir;
}

void ContentUpdater::CheckForUpdatesAsync()
{
    if (m_busy.exchange(true)) return;
    if (m_worker.joinable()) m_worker.join();
    m_worker = std::thread([this]() { WorkerThread(); });
}

std::string ContentUpdater::GetStatus() const
{
    std::lock_guard<std::mutex> lock(m_mutex);
    return m_status;
}

bool ContentUpdater::ConsumeContentUpdatedFlag()
{
    return m_updatedFlag.exchange(false);
}

void ContentUpdater::WorkerThread()
{
    winrt::init_apartment(winrt::apartment_type::multi_threaded);
    auto setStatus = [&](const std::string& s) {
        std::lock_guard<std::mutex> lock(m_mutex);
        m_status = s;
    };

    try
    {
        setStatus("Checking Wi-Fi content updates...");

        // Support optional override URL in LocalFolder/updater_url.txt
        std::string manifestUrl = m_defaultManifestUrl;
        std::string overrideTxt;
        if (AssetResolver::ReadTextFile(m_localFolderDir + "/updater_url.txt", overrideTxt))
        {
            while (!overrideTxt.empty() && (overrideTxt.back() == '\r' || overrideTxt.back() == '\n' || overrideTxt.back() == ' '))
                overrideTxt.pop_back();
            if (overrideTxt.rfind("http", 0) == 0)
                manifestUrl = overrideTxt;
        }

        std::string remoteManifestStr;
        if (!DownloadToString(manifestUrl, remoteManifestStr, kMaxManifestBytes))
        {
            setStatus("Offline (using installed content)");
            m_busy.store(false);
            return;
        }

        mjson::Value remoteJson;
        if (!mjson::Parse(remoteManifestStr, remoteJson) || !remoteJson.IsObject())
        {
            setStatus("Manifest parse error");
            m_busy.store(false);
            return;
        }

        std::string installedPath = m_localContentDir + "/installed_manifest.json";
        mjson::Value installedJson = mjson::Value::Obj();
        std::string installedStr;
        if (AssetResolver::ReadTextFile(installedPath, installedStr))
            mjson::Parse(installedStr, installedJson);
        if (!installedJson.Has("files") || !installedJson.Get("files").IsObject())
            installedJson["files"] = mjson::Value::Obj();

        std::string baseUrl = remoteJson.Get("baseUrl").AsString();
        std::string contentVer = remoteJson.Get("contentVersion").AsString("2.0.0");
        const auto& filesArr = remoteJson.Get("files");

        int totalToUpdate = 0;
        struct PendingFile { std::string rel; std::string key; std::string sha; };
        std::vector<PendingFile> pending;
        if (filesArr.IsArray())
        {
            for (const auto& entry : filesArr.aVal)
            {
                std::string rel = entry.Get("path").AsString();
                std::string ver = entry.Get("version").AsString();
                std::string sha = entry.Get("sha256").AsString();
                if (!IsSafeRelativePath(rel)) continue;
                std::string key = ver + ":" + sha;
                std::string curKey = installedJson.Get("files").Get(rel).AsString();
                std::string localFile = m_localContentDir + "/" + rel;
                if (curKey != key || !AssetResolver::FileExists(localFile))
                {
                    pending.push_back({ rel, key, sha });
                }
            }
        }
        totalToUpdate = static_cast<int>(pending.size());

        if (totalToUpdate == 0)
        {
            setStatus("Up to date (v" + contentVer + ")");
            m_busy.store(false);
            return;
        }

        int downloaded = 0;
        for (int i = 0; i < totalToUpdate; ++i)
        {
            const auto& rel = pending[i].rel;
            setStatus("Downloading " + std::to_string(i + 1) + "/" + std::to_string(totalToUpdate) + ": " + rel);
            std::string fileBytes;
            if (DownloadToString(baseUrl + rel, fileBytes, kMaxFileBytes))
            {
                // v2.1: verify sha256 when the manifest supplies one.
                std::string expect = ToLowerAscii(pending[i].sha);
                if (!expect.empty())
                {
                    std::string actual;
                    if (!Sha256Hex(fileBytes, actual) || actual != expect)
                    {
                        // Mismatch: discard download, keep the existing asset.
                        std::error_code rmEc;
                        fs::remove(m_localContentDir + "/" + rel + ".tmp", rmEc);
                        setStatus("Checksum mismatch, skipped: " + rel);
                        continue;
                    }
                }
                if (fileBytes.size() > kMaxFileBytes) continue;
                std::string dstPath = m_localContentDir + "/" + rel;
                if (AssetResolver::WriteTextFileAtomic(dstPath, fileBytes))
                {
                    installedJson["files"][rel] = mjson::Value::Str(pending[i].key);
                    ++downloaded;
                }
            }
        }

        installedJson["contentVersion"] = mjson::Value::Str(contentVer);
        AssetResolver::WriteTextFileAtomic(installedPath, mjson::Serialize(installedJson));

        if (downloaded > 0)
        {
            m_updatedFlag.store(true);
            setStatus("Updated " + std::to_string(downloaded) + " files (v" + contentVer + ")");
        }
        else
        {
            setStatus("Up to date (v" + contentVer + ")");
        }
    }
    catch (...)
    {
        setStatus("Offline (using installed content)");
    }

    m_busy.store(false);
}

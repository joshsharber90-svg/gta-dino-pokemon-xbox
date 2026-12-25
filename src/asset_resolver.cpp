#include "asset_resolver.h"
#include <filesystem>
#include <fstream>
#include <sstream>

namespace fs = std::filesystem;

void AssetResolver::Init(const std::string& packageAssetsDir, const std::string& localContentDir)
{
    m_packageAssetsDir = packageAssetsDir;
    m_localContentDir = localContentDir;
    std::error_code ec;
    if (!m_localContentDir.empty())
    {
        fs::create_directories(m_localContentDir, ec);
    }
}

std::string AssetResolver::Resolve(const std::string& relPath) const
{
    if (!m_localContentDir.empty())
    {
        std::string overridePath = m_localContentDir + "/" + relPath;
        if (FileExists(overridePath))
            return overridePath;
    }
    return m_packageAssetsDir + "/" + relPath;
}

bool AssetResolver::HasOverride(const std::string& relPath) const
{
    if (m_localContentDir.empty()) return false;
    return FileExists(m_localContentDir + "/" + relPath);
}

bool AssetResolver::FileExists(const std::string& path)
{
    std::error_code ec;
    return fs::is_regular_file(fs::path(path), ec);
}

bool AssetResolver::ReadTextFile(const std::string& path, std::string& out)
{
    std::ifstream f(fs::path(path), std::ios::binary);
    if (!f) return false;
    std::ostringstream ss;
    ss << f.rdbuf();
    out = ss.str();
    return true;
}

bool AssetResolver::WriteTextFileAtomic(const std::string& path, const std::string& content)
{
    std::error_code ec;
    fs::path target = fs::path(path);
    if (target.has_parent_path())
    {
        fs::create_directories(target.parent_path(), ec);
    }
    fs::path tmp = target;
    tmp += ".tmp";
    {
        std::ofstream f(tmp, std::ios::binary | std::ios::trunc);
        if (!f) return false;
        f.write(content.data(), static_cast<std::streamsize>(content.size()));
        if (!f.good()) return false;
    }
    fs::rename(tmp, target, ec);
    if (ec)
    {
        fs::remove(target, ec);
        ec.clear();
        fs::rename(tmp, target, ec);
    }
    return !ec;
}

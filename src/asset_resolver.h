#pragma once
#include <string>

class AssetResolver
{
public:
    void Init(const std::string& packageAssetsDir, const std::string& localContentDir);

    // Checks LocalFolder/content/<relPath> first, then falls back to InstalledLocation/assets/<relPath>
    std::string Resolve(const std::string& relPath) const;
    bool HasOverride(const std::string& relPath) const;

    const std::string& PackageAssetsDir() const { return m_packageAssetsDir; }
    const std::string& LocalContentDir() const { return m_localContentDir; }

    static bool FileExists(const std::string& path);
    static bool ReadTextFile(const std::string& path, std::string& out);
    static bool WriteTextFileAtomic(const std::string& path, const std::string& content);

private:
    std::string m_packageAssetsDir;
    std::string m_localContentDir;
};

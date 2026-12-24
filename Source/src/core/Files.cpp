#include "Files.hpp"
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <memory>
#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#endif

namespace elasto::files {
namespace {

namespace fs = std::filesystem;

fs::path toPath(const std::string& utf8) {
    return fs::u8path(utf8);
}

struct FileCloser {
    void operator()(std::FILE* f) const { std::fclose(f); }
};

using File = std::unique_ptr<std::FILE, FileCloser>;

File open(const fs::path& path, const char* mode) {
#ifdef _WIN32
    const std::wstring wideMode(mode, mode + std::char_traits<char>::length(mode));
    return File(_wfopen(path.c_str(), wideMode.c_str()));
#else
    return File(std::fopen(path.c_str(), mode));
#endif
}

/// UTF-8 value of an environment variable, empty if unset.
std::string environment(const char* name) {
#ifdef _WIN32
    const std::wstring wideName(name, name + std::char_traits<char>::length(name));
    const wchar_t* const value = _wgetenv(wideName.c_str());
    return value ? fs::path(value).u8string() : std::string();
#else
    const char* const value = std::getenv(name);
    return value ? value : "";
#endif
}

} // namespace

std::optional<std::string> read(const std::string& path, size_t maxBytes) {
    const File file = open(toPath(path), "rb");
    if (!file)
        return std::nullopt;
    std::string content;
    char block[8192];
    while (const size_t n = std::fread(block, 1, sizeof block, file.get())) {
        if (content.size() + n > maxBytes)
            return std::nullopt;
        content.append(block, n);
    }
    if (std::ferror(file.get()))
        return std::nullopt;
    return content;
}

bool write(const std::string& path, const std::string& content) {
    const fs::path target = toPath(path);
    fs::path temporary = target;
    temporary += ".tmp";
    {
        File file = open(temporary, "wb");
        if (!file)
            return false;
        const bool written = std::fwrite(content.data(), 1, content.size(), file.get()) == content.size();
        if (std::fclose(file.release()) != 0 || !written) {
            std::error_code ignored;
            fs::remove(temporary, ignored);
            return false;
        }
    }
    std::error_code error;
    fs::rename(temporary, target, error);
    if (error)
        fs::remove(temporary, error);
    else
        return true;
    return false;
}

std::string settingsFolder() {
#if defined(_WIN32)
    const std::string root = environment("APPDATA");
    const char* const name = "Elastomer";
#elif defined(__APPLE__)
    const std::string home = environment("HOME");
    const std::string root = home.empty() ? home : home + "/Library/Application Support";
    const char* const name = "Elastomer";
#else
    const std::string home = environment("HOME");
    const std::string config = environment("XDG_CONFIG_HOME");
    const std::string root = !config.empty() ? config : home.empty() ? home : home + "/.config";
    const char* const name = "elastomer";
#endif
    if (root.empty())
        return {};
    const fs::path folder = toPath(root) / name;
    std::error_code error;
    fs::create_directories(folder, error);
    return error ? std::string() : folder.u8string();
}

std::string baseName(const std::string& path, const std::string& extension) {
    std::string name = toPath(path).filename().u8string();
    if (name.size() > extension.size() &&
        name.compare(name.size() - extension.size(), extension.size(), extension) == 0)
        return name.substr(0, name.size() - extension.size());
    return name;
}

} // namespace elasto::files

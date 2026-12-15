// Milkcratez trip library. Construct once, before the picture thread starts.
#pragma once
#include "mc_presets.h"
#include <algorithm>
#include <filesystem>
#include <fstream>
#include <vector>

namespace mc {

class Library
{
public:
    static constexpr int limit = 100;
    struct Entry { std::string name, relative; int folder; };
    struct Folder { std::string name; int first, count; };
    std::vector<Entry> entries;
    std::vector<Folder> folders;

    explicit Library(const std::string& directory) : root_(std::filesystem::u8path(directory))
    {
        for (const auto& preset : kBuiltIns) entries.push_back({preset.name, "", 0});
        folders.push_back({"Factory", 0, (int)entries.size()});
        scan(root_, {}, 0);
    }

    std::string text(int index) const
    {
        const Entry& e = entries[(size_t)index];
        if (e.relative.empty()) return kBuiltIns[index].text;
        std::ifstream file(root_ / std::filesystem::u8path(e.relative), std::ios::binary | std::ios::ate);
        const auto size = file.tellg();
        if (size <= 0 || size > 4 * 1024 * 1024) return {};
        std::string content((size_t)size, '\0');
        file.seekg(0);
        return file.read(&content[0], size) ? content : std::string{};
    }

private:
    std::filesystem::path root_;

    void scan(const std::filesystem::path& dir, const std::string& prefix, int depth)
    {
        namespace fs = std::filesystem;
        std::error_code ec;
        std::vector<std::string> files, directories;
        for (fs::directory_iterator it(dir, ec), end; !ec && it != end; it.increment(ec))
        {
            std::error_code entryError;
            const auto status = it->symlink_status(entryError);
            const auto name = it->path().filename().u8string();
            if (entryError || name.empty() || name.front() == '.') continue;
            if (fs::is_directory(status)) { directories.push_back(name); continue; }
            auto ext = it->path().extension().u8string();
            for (char& c : ext) if (c >= 'A' && c <= 'Z') c += 'a' - 'A';
            if (fs::is_regular_file(status) && ext == ".milk" && name.size() > 5)
                files.push_back(name);
        }
        std::sort(files.begin(), files.end());
        const int first = (int)entries.size(), folder = (int)folders.size();
        for (const auto& name : files)
        {
            if (entries.size() >= limit) break;
            entries.push_back({name.substr(0, name.size() - 5), prefix + name, folder});
        }
        if ((int)entries.size() > first)
            folders.push_back({prefix.empty() ? "Loose files" : prefix.substr(0, prefix.size() - 1),
                               first, (int)entries.size() - first});
        if (depth == 8) return;
        std::sort(directories.begin(), directories.end());
        for (const auto& child : directories)
        {
            if (entries.size() >= limit) break;
            scan(dir / fs::u8path(child), prefix + child + "/", depth + 1);
        }
    }
};
} // namespace mc

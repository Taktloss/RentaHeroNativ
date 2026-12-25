// SPDX-License-Identifier: GPL-3.0-or-later
#include "vfs/dirfs.hpp"

#include "core/strings.hpp"

namespace rah {

DirFileSystem::DirFileSystem(std::filesystem::path root) : root_(std::move(root)) {}

std::filesystem::path DirFileSystem::resolve(std::string_view path) const {
    std::lock_guard lock(mutex_);
    std::filesystem::path cur = root_;
    for (const auto& part : splitPath(path)) {
        auto [it, inserted] = cache_.try_emplace(cur);
        if (inserted) {
            std::error_code ec;
            // increment(ec): der Bereichs-for würde bei einem Lesefehler trotz ec werfen
            for (std::filesystem::directory_iterator e(cur, ec), end; !ec && e != end; e.increment(ec)) {
                const std::string name = e->path().filename().string();
                it->second.emplace(fileNameKey(name), name);
            }
        }
        const auto found = it->second.find(fileNameKey(part));
        if (found == it->second.end()) return {};
        cur /= found->second;
    }
    return cur;
}

bool DirFileSystem::exists(std::string_view path) const {
    return !resolve(path).empty();
}

std::optional<Bytes> DirFileSystem::read(std::string_view path) const {
    const auto p = resolve(path);
    std::error_code ec;
    if (p.empty() || std::filesystem::is_directory(p, ec)) return std::nullopt;
    return readFile(p);
}

std::vector<std::string> DirFileSystem::list(std::string_view dir) const {
    std::vector<std::string> names;
    const auto p = resolve(dir);
    std::error_code ec;
    if (p.empty()) return names;
    for (std::filesystem::directory_iterator e(p, ec), end; !ec && e != end; e.increment(ec)) {
        names.push_back(e->path().filename().string());
    }
    return names;
}

}  // namespace rah

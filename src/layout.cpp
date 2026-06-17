#include "organ/layout.hpp"
#include <filesystem>
#include <iostream>
#include <algorithm>
#include <unordered_map>
#include <functional>

namespace fs = std::filesystem;

namespace organ {
namespace layout {

bool is_git_repo(const std::string& path) {
    fs::path git_dir = fs::path(path) / ".git";
    return fs::exists(git_dir) && fs::is_directory(git_dir);
}

std::string extract_repo_name(const std::string& git_dir_path) {
    fs::path p(git_dir_path);
    // If path ends with .git, parent is repo name
    if (p.filename() == ".git") {
        return p.parent_path().filename().string();
    }
    return p.filename().string();
}

std::vector<LayoutEntry> scan(const std::vector<std::string>& roots, int max_depth) {
    std::vector<LayoutEntry> entries;

    // Helper lambda for recursive directory traversal
    std::function<void(const fs::path&, int)> walk = [&](const fs::path& dir, int depth) {
        if (depth > max_depth) {
            return;
        }

        try {
            // Check if current directory is a git repo
            if (is_git_repo(dir.string())) {
                LayoutEntry entry;
                entry.repo_name = dir.filename().string();
                entry.abs_path = fs::absolute(dir).string();
                entry.exists = true;
                entries.push_back(entry);
                // Don't recurse into git repos (avoid nested repos for now)
                return;
            }

            // Recurse into subdirectories
            for (const auto& entry : fs::directory_iterator(dir, fs::directory_options::skip_permission_denied)) {
                if (entry.is_directory()) {
                    try {
                        walk(entry.path(), depth + 1);
                    } catch (const fs::filesystem_error& e) {
                        // Skip directories we can't access
                        std::cerr << "[layout] Cannot access: " << entry.path() << " (" << e.what() << ")\n";
                    }
                }
            }
        } catch (const fs::filesystem_error& e) {
            std::cerr << "[layout] Error scanning " << dir << ": " << e.what() << "\n";
        }
    };

    for (const auto& root : roots) {
        try {
            fs::path root_path(root);
            if (!fs::exists(root_path)) {
                std::cerr << "[layout] Root does not exist: " << root << "\n";
                continue;
            }
            if (!fs::is_directory(root_path)) {
                std::cerr << "[layout] Root is not a directory: " << root << "\n";
                continue;
            }
            walk(root_path, 0);
        } catch (const fs::filesystem_error& e) {
            std::cerr << "[layout] Error with root " << root << ": " << e.what() << "\n";
        }
    }

    return entries;
}

Diff diff(const std::vector<LayoutEntry>& local, const std::vector<LayoutEntry>& peer) {
    Diff result;

    // Build maps for O(n) lookup by repo_name
    std::unordered_map<std::string, LayoutEntry> local_map;
    std::unordered_map<std::string, LayoutEntry> peer_map;

    for (const auto& entry : local) {
        local_map[entry.repo_name] = entry;
    }

    for (const auto& entry : peer) {
        peer_map[entry.repo_name] = entry;
    }

    // Find added: present on peer, missing locally
    for (const auto& entry : peer) {
        if (local_map.find(entry.repo_name) == local_map.end()) {
            result.added.push_back(entry);
        }
    }

    // Find removed: present locally, missing on peer
    for (const auto& entry : local) {
        if (peer_map.find(entry.repo_name) == peer_map.end()) {
            result.removed.push_back(entry);
        }
    }

    // Find moved: present on both, different paths
    for (const auto& entry : local) {
        auto it = peer_map.find(entry.repo_name);
        if (it != peer_map.end()) {
            // Both have this repo, check if paths differ
            if (entry.abs_path != it->second.abs_path) {
                // Add the peer version to moved list (showing where it is on peer)
                result.moved.push_back(it->second);
            }
        }
    }

    return result;
}

} // namespace layout
} // namespace organ

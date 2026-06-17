#pragma once

#include "types.hpp"
#include <string>
#include <vector>

namespace organ {
namespace layout {

// Layout diff result (comparison between two devices)
struct Diff {
    std::vector<LayoutEntry> added;     // Present on peer, missing locally
    std::vector<LayoutEntry> removed;   // Present locally, missing on peer
    std::vector<LayoutEntry> moved;     // Present on both, different paths
};

// Scan local filesystem for git repositories
// roots: list of directory paths to search (e.g., ["/home/user/code", "/opt/repos"])
// max_depth: maximum directory depth to recurse (0 = root only, 1 = one level down, etc.)
// Returns list of discovered repositories (name extracted from .git parent dir)
std::vector<LayoutEntry> scan(const std::vector<std::string>& roots, int max_depth = 3);

// Compare two layouts (typically local vs. peer device)
// local: layout from this device
// peer: layout from another device
// Returns diff showing added/removed/moved repositories
Diff diff(const std::vector<LayoutEntry>& local, const std::vector<LayoutEntry>& peer);

// Extract repository name from a layout entry path
// e.g., "/home/user/code/myrepo/.git" -> "myrepo"
std::string extract_repo_name(const std::string& git_dir_path);

// Check if a directory is a git repository (contains .git subdirectory)
bool is_git_repo(const std::string& path);

} // namespace layout
} // namespace organ

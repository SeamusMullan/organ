#pragma once

#include "types.hpp"
#include <string>
#include <vector>
#include <optional>

namespace organ {
namespace registry {

// Registry fetch result
struct FetchResult {
    std::vector<Repo> repos;
    std::string error;

    bool ok() const { return error.empty(); }
    operator bool() const { return ok(); }
};

// Fetch all accessible repositories from GitHub
// Uses bearer token from settings or GH_TOKEN environment variable
// Handles pagination via Link header
// Returns repos on success, error message on failure (network/auth errors are non-fatal)
FetchResult fetch_github(const std::string& token);

// Fetch all accessible repositories from GitLab
// Uses private token from settings or GITLAB_TOKEN environment variable
// host: GitLab instance URL (e.g., "https://gitlab.com")
// Handles pagination via page parameter
FetchResult fetch_gitlab(const std::string& token, const std::string& host);

// Fetch from all configured providers and merge results
// Reads tokens from settings or environment
// Tolerates partial failures (e.g., one provider down)
FetchResult fetch_all(const std::string& github_token = "",
                      const std::string& gitlab_token = "",
                      const std::string& gitlab_host = "https://gitlab.com");

} // namespace registry
} // namespace organ

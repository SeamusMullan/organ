#include "organ/registry.hpp"
#include <nlohmann/json.hpp>
#include <curl/curl.h>
#include <cstdlib>
#include <iostream>
#include <sstream>
#include <algorithm>

using json = nlohmann::json;

namespace organ {
namespace registry {

// RAII CURL wrapper
class CurlHandle {
public:
    CurlHandle() : handle(curl_easy_init()) {}
    ~CurlHandle() { if (handle) curl_easy_cleanup(handle); }
    operator CURL*() { return handle; }
    bool valid() const { return handle != nullptr; }
    CurlHandle(const CurlHandle&) = delete;
    CurlHandle& operator=(const CurlHandle&) = delete;
private:
    CURL* handle;
};

// RAII curl_slist wrapper
class CurlHeaders {
public:
    CurlHeaders() : headers(nullptr) {}
    ~CurlHeaders() { if (headers) curl_slist_free_all(headers); }
    void append(const std::string& header) {
        headers = curl_slist_append(headers, header.c_str());
    }
    operator curl_slist*() { return headers; }
    CurlHeaders(const CurlHeaders&) = delete;
    CurlHeaders& operator=(const CurlHeaders&) = delete;
private:
    curl_slist* headers;
};

// Response with headers
struct HttpResponse {
    std::string body;
    std::string headers;
    long status_code = 0;
};

// Callback for libcurl to write response data
static size_t write_callback(void* contents, size_t size, size_t nmemb, void* userp) {
    size_t total = size * nmemb;
    std::string* response = static_cast<std::string*>(userp);
    response->append(static_cast<char*>(contents), total);
    return total;
}

// Callback for libcurl to capture response headers
static size_t header_callback(void* contents, size_t size, size_t nmemb, void* userp) {
    size_t total = size * nmemb;
    std::string* headers = static_cast<std::string*>(userp);
    headers->append(static_cast<char*>(contents), total);
    return total;
}

// Parse GitHub Link header to extract next page URL
static std::string parse_github_link_header(const std::string& headers) {
    std::istringstream header_stream(headers);
    std::string line;
    while (std::getline(header_stream, line)) {
        if (line.find("Link:") == 0 || line.find("link:") == 0) {
            // Format: Link: <url>; rel="next", <url>; rel="last"
            size_t pos = 0;
            while ((pos = line.find("<", pos)) != std::string::npos) {
                size_t end = line.find(">", pos);
                if (end == std::string::npos) break;

                std::string url = line.substr(pos + 1, end - pos - 1);
                size_t rel_pos = line.find("rel=", end);
                if (rel_pos != std::string::npos) {
                    size_t rel_start = line.find("\"", rel_pos);
                    size_t rel_end = line.find("\"", rel_start + 1);
                    if (rel_start != std::string::npos && rel_end != std::string::npos) {
                        std::string rel = line.substr(rel_start + 1, rel_end - rel_start - 1);
                        if (rel == "next") {
                            return url;
                        }
                    }
                }
                pos = end + 1;
            }
        }
    }
    return "";
}

// Perform HTTP GET request
static HttpResponse http_get(const std::string& url, const std::vector<std::string>& header_list) {
    HttpResponse response;

    CurlHandle curl;
    if (!curl.valid()) {
        return response;
    }

    CurlHeaders headers;
    for (const auto& h : header_list) {
        headers.append(h);
    }

    curl_easy_setopt(curl, CURLOPT_URL, url.c_str());
    curl_easy_setopt(curl, CURLOPT_HTTPHEADER, static_cast<curl_slist*>(headers));
    curl_easy_setopt(curl, CURLOPT_WRITEFUNCTION, write_callback);
    curl_easy_setopt(curl, CURLOPT_WRITEDATA, &response.body);
    curl_easy_setopt(curl, CURLOPT_HEADERFUNCTION, header_callback);
    curl_easy_setopt(curl, CURLOPT_HEADERDATA, &response.headers);
    curl_easy_setopt(curl, CURLOPT_FOLLOWLOCATION, 1L);
    curl_easy_setopt(curl, CURLOPT_TIMEOUT, 30L);

    CURLcode res = curl_easy_perform(curl);
    if (res == CURLE_OK) {
        curl_easy_getinfo(curl, CURLINFO_RESPONSE_CODE, &response.status_code);
    }

    return response;
}

FetchResult fetch_github(const std::string& token) {
    FetchResult result;

    std::string auth_token = token;
    if (auth_token.empty()) {
        const char* env_token = std::getenv("GH_TOKEN");
        if (env_token) auth_token = env_token;
    }

    if (auth_token.empty()) {
        result.error = "GitHub token not provided";
        return result;
    }

    // Prepare headers
    std::vector<std::string> headers = {
        "Authorization: Bearer " + auth_token,
        "User-Agent: organ/1.0",
        "Accept: application/vnd.github+json"
    };

    // Fetch user repositories with pagination
    std::string next_url = "https://api.github.com/user/repos?per_page=100";
    int page_count = 0;
    const int max_pages = 10; // Safety limit

    while (!next_url.empty() && page_count < max_pages) {
        HttpResponse response = http_get(next_url, headers);

        if (response.status_code != 200) {
            result.error = "GitHub API error: HTTP " + std::to_string(response.status_code);
            return result;
        }

        try {
            json repos_json = json::parse(response.body);

            if (!repos_json.is_array()) {
                result.error = "GitHub API returned non-array response";
                return result;
            }

            for (const auto& repo_obj : repos_json) {
                Repo repo;
                repo.provider = Provider::GitHub;

                if (repo_obj.contains("name") && repo_obj["name"].is_string()) {
                    repo.name = repo_obj["name"];
                }
                if (repo_obj.contains("full_name") && repo_obj["full_name"].is_string()) {
                    repo.full_name = repo_obj["full_name"];
                }
                if (repo_obj.contains("owner") && repo_obj["owner"].is_object()) {
                    const auto& owner = repo_obj["owner"];
                    if (owner.contains("login") && owner["login"].is_string()) {
                        repo.owner = owner["login"];
                    }
                }
                if (repo_obj.contains("clone_url") && repo_obj["clone_url"].is_string()) {
                    repo.clone_url = repo_obj["clone_url"];
                }
                if (repo_obj.contains("ssh_url") && repo_obj["ssh_url"].is_string()) {
                    repo.ssh_url = repo_obj["ssh_url"];
                }
                if (repo_obj.contains("size") && repo_obj["size"].is_number()) {
                    repo.size_kb = repo_obj["size"];
                }
                // GitHub doesn't expose LFS flag directly, default to false
                repo.has_lfs = false;

                result.repos.push_back(repo);
            }
        } catch (const json::exception& e) {
            result.error = "GitHub API JSON parse error: " + std::string(e.what());
            return result;
        }

        // Check for pagination
        next_url = parse_github_link_header(response.headers);
        page_count++;
    }

    // Fetch organization repositories
    // First, get user's organizations
    HttpResponse orgs_response = http_get("https://api.github.com/user/orgs?per_page=100", headers);
    if (orgs_response.status_code == 200) {
        try {
            json orgs_json = json::parse(orgs_response.body);
            if (orgs_json.is_array()) {
                for (const auto& org_obj : orgs_json) {
                    if (org_obj.contains("login") && org_obj["login"].is_string()) {
                        std::string org_login = org_obj["login"];
                        std::string org_repos_url = "https://api.github.com/orgs/" + org_login + "/repos?per_page=100";

                        int org_page_count = 0;
                        while (!org_repos_url.empty() && org_page_count < max_pages) {
                            HttpResponse org_repos_response = http_get(org_repos_url, headers);
                            if (org_repos_response.status_code != 200) break;

                            json org_repos_json = json::parse(org_repos_response.body);
                            if (!org_repos_json.is_array()) break;

                            for (const auto& repo_obj : org_repos_json) {
                                Repo repo;
                                repo.provider = Provider::GitHub;

                                if (repo_obj.contains("name") && repo_obj["name"].is_string()) {
                                    repo.name = repo_obj["name"];
                                }
                                if (repo_obj.contains("full_name") && repo_obj["full_name"].is_string()) {
                                    repo.full_name = repo_obj["full_name"];
                                }
                                if (repo_obj.contains("owner") && repo_obj["owner"].is_object()) {
                                    const auto& owner = repo_obj["owner"];
                                    if (owner.contains("login") && owner["login"].is_string()) {
                                        repo.owner = owner["login"];
                                    }
                                }
                                if (repo_obj.contains("clone_url") && repo_obj["clone_url"].is_string()) {
                                    repo.clone_url = repo_obj["clone_url"];
                                }
                                if (repo_obj.contains("ssh_url") && repo_obj["ssh_url"].is_string()) {
                                    repo.ssh_url = repo_obj["ssh_url"];
                                }
                                if (repo_obj.contains("size") && repo_obj["size"].is_number()) {
                                    repo.size_kb = repo_obj["size"];
                                }
                                repo.has_lfs = false;

                                result.repos.push_back(repo);
                            }

                            org_repos_url = parse_github_link_header(org_repos_response.headers);
                            org_page_count++;
                        }
                    }
                }
            }
        } catch (const json::exception&) {
            // Tolerate org fetch errors
        }
    }

    return result;
}

FetchResult fetch_gitlab(const std::string& token, const std::string& host) {
    FetchResult result;

    std::string auth_token = token;
    if (auth_token.empty()) {
        const char* env_token = std::getenv("GITLAB_TOKEN");
        if (env_token) auth_token = env_token;
    }

    if (auth_token.empty()) {
        result.error = "GitLab token not provided";
        return result;
    }

    std::string gitlab_host = host;
    if (gitlab_host.empty()) {
        gitlab_host = "https://gitlab.com";
    }

    // Remove trailing slash
    if (!gitlab_host.empty() && gitlab_host.back() == '/') {
        gitlab_host.pop_back();
    }

    // Prepare headers
    std::vector<std::string> headers = {
        "PRIVATE-TOKEN: " + auth_token,
        "User-Agent: organ/1.0"
    };

    // Fetch projects with pagination (page-based)
    int page = 1;
    const int max_pages = 10; // Safety limit
    bool has_more = true;

    while (has_more && page <= max_pages) {
        std::string url = gitlab_host + "/api/v4/projects?membership=true&per_page=100&page=" + std::to_string(page);
        HttpResponse response = http_get(url, headers);

        if (response.status_code != 200) {
            result.error = "GitLab API error: HTTP " + std::to_string(response.status_code);
            return result;
        }

        try {
            json projects_json = json::parse(response.body);

            if (!projects_json.is_array()) {
                result.error = "GitLab API returned non-array response";
                return result;
            }

            // If we got fewer than per_page items, this is the last page
            if (projects_json.size() < 100) {
                has_more = false;
            }

            for (const auto& proj_obj : projects_json) {
                Repo repo;
                repo.provider = Provider::GitLab;

                if (proj_obj.contains("name") && proj_obj["name"].is_string()) {
                    repo.name = proj_obj["name"];
                }
                if (proj_obj.contains("path_with_namespace") && proj_obj["path_with_namespace"].is_string()) {
                    repo.full_name = proj_obj["path_with_namespace"];
                }
                if (proj_obj.contains("namespace") && proj_obj["namespace"].is_object()) {
                    const auto& ns = proj_obj["namespace"];
                    if (ns.contains("path") && ns["path"].is_string()) {
                        repo.owner = ns["path"];
                    }
                }
                if (proj_obj.contains("http_url_to_repo") && proj_obj["http_url_to_repo"].is_string()) {
                    repo.clone_url = proj_obj["http_url_to_repo"];
                }
                if (proj_obj.contains("ssh_url_to_repo") && proj_obj["ssh_url_to_repo"].is_string()) {
                    repo.ssh_url = proj_obj["ssh_url_to_repo"];
                }
                if (proj_obj.contains("statistics") && proj_obj["statistics"].is_object()) {
                    const auto& stats = proj_obj["statistics"];
                    if (stats.contains("repository_size") && stats["repository_size"].is_number()) {
                        // GitLab returns size in bytes, convert to KB
                        repo.size_kb = stats["repository_size"].get<uint64_t>() / 1024;
                    }
                }
                if (proj_obj.contains("lfs_enabled") && proj_obj["lfs_enabled"].is_boolean()) {
                    repo.has_lfs = proj_obj["lfs_enabled"];
                }

                result.repos.push_back(repo);
            }
        } catch (const json::exception& e) {
            result.error = "GitLab API JSON parse error: " + std::string(e.what());
            return result;
        }

        page++;
    }

    return result;
}

FetchResult fetch_all(const std::string& github_token,
                      const std::string& gitlab_token,
                      const std::string& gitlab_host) {
    FetchResult result;

    // Fetch from GitHub (will check GH_TOKEN env if token is empty)
    std::string gh_token = github_token;
    if (gh_token.empty()) {
        const char* env_token = std::getenv("GH_TOKEN");
        if (env_token) gh_token = env_token;
    }

    if (!gh_token.empty()) {
        auto gh_result = fetch_github(gh_token);
        if (gh_result.ok()) {
            result.repos.insert(result.repos.end(), gh_result.repos.begin(), gh_result.repos.end());
        } else {
            std::cerr << "[registry] GitHub fetch error: " << gh_result.error << "\n";
            // Tolerate partial failures - continue to GitLab
        }
    }

    // Fetch from GitLab (will check GITLAB_TOKEN env if token is empty)
    std::string gl_token = gitlab_token;
    if (gl_token.empty()) {
        const char* env_token = std::getenv("GITLAB_TOKEN");
        if (env_token) gl_token = env_token;
    }

    if (!gl_token.empty()) {
        auto gl_result = fetch_gitlab(gl_token, gitlab_host);
        if (gl_result.ok()) {
            result.repos.insert(result.repos.end(), gl_result.repos.begin(), gl_result.repos.end());
        } else {
            std::cerr << "[registry] GitLab fetch error: " << gl_result.error << "\n";
            // Tolerate partial failures
        }
    }

    // If we fetched at least some repos, consider it a success
    if (!result.repos.empty()) {
        result.error.clear();
    } else if (gh_token.empty() && gl_token.empty()) {
        result.error = "No tokens provided for GitHub or GitLab";
    }

    return result;
}

} // namespace registry
} // namespace organ

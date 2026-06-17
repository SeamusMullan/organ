#include "organ/types.hpp"
#include "organ/config.hpp"
#include "organ/registry.hpp"
#include "organ/layout.hpp"
#include "organ/sync.hpp"
#include "organ/tui.hpp"
#include <iostream>
#include <cstring>

using namespace organ;

void print_usage(const char* argv0) {
    std::cerr << "Usage:\n";
    std::cerr << "  " << argv0 << "                     # Launch TUI\n";
    std::cerr << "  " << argv0 << " sync-registry       # Fetch repos from remotes and cache\n";
    std::cerr << "  " << argv0 << " scan <root>...      # Scan directories for git repos\n";
    std::cerr << "  " << argv0 << " serve [port]        # Start sync server\n";
    std::cerr << "  " << argv0 << " pull <peer> <repo>  # Pull repo from peer\n";
}

int main(int argc, char** argv) {
    // Ensure config directory exists
    std::string config_err = config::ensure_config_dir();
    if (!config_err.empty()) {
        std::cerr << "Error: " << config_err << "\n";
        return 1;
    }

    // No arguments: launch TUI
    if (argc == 1) {
        AppState state;

        // Load config
        auto settings_res = config::load_settings();
        if (settings_res.ok()) {
            state.github_token = settings_res.value->github_token;
            state.gitlab_token = settings_res.value->gitlab_token;
            state.gitlab_host = settings_res.value->gitlab_host;
            state.this_device_name = settings_res.value->this_device_name;
        }

        auto devices_res = config::load_devices();
        if (devices_res.ok()) {
            state.devices = *devices_res.value;
        }

        auto repos_res = config::load_repos();
        if (repos_res.ok()) {
            state.repos = *repos_res.value;
        }

        tui::run_tui(state);
        return 0;
    }

    std::string command = argv[1];

    // sync-registry: fetch and cache repos
    if (command == "sync-registry") {
        auto settings_res = config::load_settings();
        if (!settings_res.ok()) {
            std::cerr << "Error loading settings: " << settings_res.error << "\n";
            return 1;
        }

        std::cout << "Fetching repositories...\n";
        auto fetch_res = registry::fetch_all(
            settings_res.value->github_token,
            settings_res.value->gitlab_token,
            settings_res.value->gitlab_host
        );

        if (!fetch_res.ok()) {
            std::cerr << "Error: " << fetch_res.error << "\n";
            return 1;
        }

        std::cout << "Fetched " << fetch_res.repos.size() << " repositories\n";

        auto save_res = config::save_repos(fetch_res.repos);
        if (!save_res.ok()) {
            std::cerr << "Error saving repos: " << save_res.error << "\n";
            return 1;
        }

        std::cout << "Cached to repos.toml\n";
        return 0;
    }

    // scan: scan directories for git repos
    if (command == "scan") {
        if (argc < 3) {
            std::cerr << "Usage: " << argv[0] << " scan <root>...\n";
            return 1;
        }

        std::vector<std::string> roots;
        for (int i = 2; i < argc; i++) {
            roots.push_back(argv[i]);
        }

        std::cout << "Scanning " << roots.size() << " root(s)...\n";
        auto entries = layout::scan(roots);

        std::cout << "Found " << entries.size() << " repositories:\n";
        for (const auto& entry : entries) {
            std::cout << "  " << entry.repo_name << " @ " << entry.abs_path << "\n";
        }

        return 0;
    }

    // serve: start sync server
    if (command == "serve") {
        uint16_t port = 9876;
        if (argc >= 3) {
            port = static_cast<uint16_t>(std::atoi(argv[2]));
        }

        // TODO: Allow specifying repo root
        std::string repo_root = ".";

        sync::server::Config config;
        config.port = port;
        config.repo_root = repo_root;

        std::cout << "Starting sync server on port " << port << "...\n";
        std::string error = sync::server::serve(config);
        if (!error.empty()) {
            std::cerr << "Server error: " << error << "\n";
            return 1;
        }

        return 0;
    }

    // pull: pull repo from peer
    if (command == "pull") {
        if (argc < 4) {
            std::cerr << "Usage: " << argv[0] << " pull <peer> <repo>\n";
            return 1;
        }

        std::string peer_name = argv[2];
        std::string repo_name = argv[3];

        // Load devices to find peer
        auto devices_res = config::load_devices();
        if (!devices_res.ok()) {
            std::cerr << "Error loading devices: " << devices_res.error << "\n";
            return 1;
        }

        Device* peer = nullptr;
        for (auto& dev : *devices_res.value) {
            if (dev.name == peer_name) {
                peer = &dev;
                break;
            }
        }

        if (!peer) {
            std::cerr << "Error: peer '" << peer_name << "' not found\n";
            return 1;
        }

        std::cout << "Pulling " << repo_name << " from " << peer->name
                  << " (" << peer->host << ":" << peer->port << ")...\n";

        std::string dest_root = "./" + repo_name;
        std::string error = sync::client::pull(peer->host, peer->port, repo_name, dest_root);

        if (!error.empty()) {
            std::cerr << "Pull error: " << error << "\n";
            return 1;
        }

        std::cout << "Pull complete\n";
        return 0;
    }

    std::cerr << "Unknown command: " << command << "\n";
    print_usage(argv[0]);
    return 1;
}

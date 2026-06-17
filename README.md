# organ

Cross-device repository orchestration + custom-TCP large-binary sync tool. Built in C++17 with FTXUI TUI interface.

## What It Does

**organ** synchronizes Git repositories across multiple devices using:
- **TUI interface** for managing repos and devices
- **Custom binary sync protocol** over TCP for efficient large-file transfers
- **Remote registry** integration (GitHub/GitLab) for repository discovery
- **SHA-256 verification** and resumable transfers

## Architecture

### Module Map

- **config** (`src/config.cpp`, `include/organ/config.hpp`) — Load/save TOML configuration (settings, devices, repos cache)
- **registry** (`src/registry.cpp`) — Fetch repository metadata from GitHub/GitLab APIs
- **layout** (`src/layout.cpp`) — Scan filesystem for local Git repositories
- **sync** (`src/sync/{protocol,server,client}.cpp`) — Custom TCP protocol, server listener, client puller
  - `protocol.cpp` — Message serialization (framing, SHA-256 hashing via OpenSSL EVP)
  - `server.cpp` — Serve files from repo root over custom protocol
  - `client.cpp` — Pull files from remote peer, with resumable transfers
- **tui** (`src/tui/{app,views}.cpp`) — FTXUI-based interactive interface
- **types** (`include/organ/types.hpp`) — Shared data structures (Repo, Device, LayoutEntry, FileMeta, AppState, SyncStatus)

## Build Instructions

```bash
cmake -S . -B build
cmake --build build -j
```

The executable is located at `build/organ`.

## CLI Commands

### `organ`
Launch the interactive TUI to browse repos, devices, and manage syncs.

### `organ sync-registry`
Fetch repository metadata from GitHub and GitLab remotes, cache to `~/.config/organ/repos.toml`.
Requires `GH_TOKEN` and `GITLAB_TOKEN` environment variables (or config file tokens).

### `organ scan <root> [<root>...]`
Scan one or more directory roots for Git repositories. Prints discovered repos with paths.
Example: `organ scan ~/projects ~/work`

### `organ serve [port]`
Start a sync server on the specified port (default: 9876). Serves files from current directory.
Listens for remote clients pulling repositories.

### `organ pull <peer> <repo>`
Pull a repository from a named peer device. Peer must be configured in `devices.toml`.
Example: `organ pull laptop myrepo`

## Configuration

Configuration files are located at:
- **Linux/macOS**: `~/.config/organ/` (or `$XDG_CONFIG_HOME/organ`)
- **Fallback**: `./organ_config/`

### settings.toml
```toml
github_token = ""
gitlab_token = ""
gitlab_host = "https://gitlab.com"
this_device_name = "default"
```

- **github_token** — GitHub personal access token (required for `sync-registry`)
- **gitlab_token** — GitLab personal access token (optional, for GitLab instances)
- **gitlab_host** — GitLab instance URL (default: GitLab.com)
- **this_device_name** — Identifier for this device in the peer network

### devices.toml
```toml
[[device]]
name = "laptop"
host = "192.168.1.10"
port = 9876

[[device]]
name = "workstation"
host = "192.168.1.20"
port = 9876
```

Define peer devices for cross-device syncs.

### repos.toml
Auto-generated cache of fetched repositories (via `sync-registry`). Do not edit manually.

## Environment Variables

- **GH_TOKEN** — GitHub personal access token (for `sync-registry`, falls back to config)
- **GITLAB_TOKEN** — GitLab personal access token (for `sync-registry`, falls back to config)

## Dependencies

- **FTXUI** — Terminal UI framework
- **nlohmann/json** — JSON parsing
- **toml++** — TOML parsing
- **OpenSSL** — Cryptography (SHA-256)
- **libcurl** — HTTP for registry fetching
- **pthreads** — Threading

## License

See LICENSE file.

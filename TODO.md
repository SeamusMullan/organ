# organ — TODO

MVP baseline (v0.0.1) is built and verified: clean build, custom-TCP binary sync
with sha256 skip + partial resume confirmed end-to-end. Known gaps below.

## Gaps / next steps

- [ ] **Multi-repo server routing** — sync server ignores `repo_name` and serves
  `repo_root` flat. Map `repo_name` to a path so one server can host many repos.
- [ ] **Verify GitHub/GitLab API** — `registry` code is written but untested (no
  token was available). Wire a real `GH_TOKEN` / `GITLAB_TOKEN` and confirm
  `sync-registry` fetches + caches, including pagination.
- [ ] **Drive the TUI interactively** — compiles and renders, but was not exercised
  in a live terminal. Walk all 4 views (Devices, Repos, Layout, Sync), nav keys,
  quit, and trigger a pull from the Sync view.
- [ ] **Concurrent / multi-file transfer** — chunk transfer is single-file
  sequential. Fine for overnight, but parallelizing files would speed large repos.

## Security (must-have before internet exposure)

> **Current state:** the sync protocol is **plaintext and unauthenticated**. Safe
> only on a LAN or wrapped in a tunnel (Tailscale/WireGuard/SSH `-L`). Do NOT expose
> `serve` directly to the open internet (e.g. a public-IP port-forward) until the
> items below land — any stranger who reaches the port can pull every file in
> `repo_root`, and all transfers are readable in transit.

- [ ] **Encryption on the wire** — wrap the TCP protocol in TLS (or require a
  WireGuard/Tailscale tunnel). Right now file contents transfer in cleartext.
- [ ] **Authentication** — shared secret / token / key handshake on connect so only
  authorized peers can pull. Currently anyone who connects gets the manifest.
- [ ] **IP allowlist** — optional bind address + peer allowlist so `serve` does not
  answer arbitrary clients even if the port is reachable.
- [ ] Note: chunk requests are already bounded to the manifest index (no arbitrary
  path traversal outside `repo_root`), but everything *inside* it is pullable.

## Later (nice-to-have)

- [ ] Progress bar in TUI Sync view (ProgressCallback is already plumbed).
- [ ] Layout diff polish: detect moved repos (same name, different relpath).
- [ ] Compression on the wire for the custom TCP protocol.
- [ ] Windows support (POSIX sockets → winsock shim).

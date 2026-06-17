#include "organ/sync.hpp"
#include <sys/socket.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#include <unistd.h>
#include <thread>
#include <iostream>
#include <filesystem>
#include <fstream>
#include <sys/stat.h>
#include <cstring>

namespace organ {
namespace sync {
namespace server {

static std::vector<FileMeta> scan_directory(const std::string& root_path) {
    std::vector<FileMeta> files;
    namespace fs = std::filesystem;

    try {
        if (!fs::exists(root_path) || !fs::is_directory(root_path)) {
            return files;
        }

        for (const auto& entry : fs::recursive_directory_iterator(root_path)) {
            if (!entry.is_regular_file()) continue;

            FileMeta meta;
            meta.relpath = fs::relative(entry.path(), root_path).string();
            meta.size = entry.file_size();

            // Compute SHA-256
            meta.sha256_hex = protocol::sha256_file(entry.path().string());
            if (meta.sha256_hex.empty()) continue; // Skip files that can't be hashed

            // Get mtime
            auto ftime = fs::last_write_time(entry);
            auto sctp = std::chrono::time_point_cast<std::chrono::system_clock::duration>(
                ftime - fs::file_time_type::clock::now() + std::chrono::system_clock::now()
            );
            meta.mtime = std::chrono::system_clock::to_time_t(sctp);

            files.push_back(meta);
        }
    } catch (const std::exception& e) {
        std::cerr << "[server] Error scanning directory: " << e.what() << "\n";
    }

    return files;
}

static void handle_client(int client_fd, const Config& config) {
    // Read HELLO message
    auto msg = protocol::read_message(client_fd);
    if (!msg || msg->type != MessageType::HELLO) {
        close(client_fd);
        return;
    }

    HelloMessage hello;
    if (!protocol::deserialize_hello(msg->payload.data(), msg->payload.size(), hello)) {
        close(client_fd);
        return;
    }

    std::cout << "[server] Connection from device: " << hello.device_name
              << " (protocol v" << hello.protocol_version << ")\n";

    // Cache manifest for this connection
    std::vector<FileMeta> manifest;

    // Message loop
    while (true) {
        auto req = protocol::read_message(client_fd);
        if (!req) break; // Connection closed or error

        if (req->type == MessageType::MANIFEST_REQ) {
            ManifestRequest mreq;
            if (!protocol::deserialize_manifest_req(req->payload.data(), req->payload.size(), mreq)) {
                ErrorMessage err{"Failed to parse manifest request"};
                auto err_data = protocol::serialize_error(err);
                protocol::write_message(client_fd, err_data);
                break;
            }

            std::cout << "[server] Manifest request for: " << mreq.repo_name << "\n";

            // Scan directory and cache manifest
            manifest = scan_directory(config.repo_root);

            ManifestResponse mresp;
            mresp.files = manifest;
            auto resp_data = protocol::serialize_manifest_resp(mresp);
            if (!protocol::write_message(client_fd, resp_data)) {
                break;
            }

            std::cout << "[server] Sent manifest with " << manifest.size() << " files\n";

        } else if (req->type == MessageType::CHUNK_REQ) {
            ChunkRequest creq;
            if (!protocol::deserialize_chunk_req(req->payload.data(), req->payload.size(), creq)) {
                ErrorMessage err{"Failed to parse chunk request"};
                auto err_data = protocol::serialize_error(err);
                protocol::write_message(client_fd, err_data);
                break;
            }

            // Validate file index
            if (creq.file_index >= manifest.size()) {
                ErrorMessage err{"Invalid file index"};
                auto err_data = protocol::serialize_error(err);
                protocol::write_message(client_fd, err_data);
                break;
            }

            const auto& file = manifest[creq.file_index];
            std::string full_path = config.repo_root + "/" + file.relpath;

            // Read chunk from file
            std::ifstream ifs(full_path, std::ios::binary);
            if (!ifs) {
                ErrorMessage err{"Failed to open file: " + file.relpath};
                auto err_data = protocol::serialize_error(err);
                protocol::write_message(client_fd, err_data);
                break;
            }

            ifs.seekg(creq.offset);
            if (!ifs) {
                ErrorMessage err{"Failed to seek in file: " + file.relpath};
                auto err_data = protocol::serialize_error(err);
                protocol::write_message(client_fd, err_data);
                break;
            }

            ChunkResponse cresp;
            cresp.data.resize(creq.length);
            ifs.read(reinterpret_cast<char*>(cresp.data.data()), creq.length);
            cresp.data.resize(ifs.gcount()); // Actual bytes read

            auto chunk_data = protocol::serialize_chunk_resp(cresp);
            if (!protocol::write_message(client_fd, chunk_data)) {
                break;
            }

        } else {
            // Unknown message type
            ErrorMessage err{"Unknown message type"};
            auto err_data = protocol::serialize_error(err);
            protocol::write_message(client_fd, err_data);
            break;
        }
    }

    close(client_fd);
}

std::string serve(const Config& config) {
    // Create socket
    int server_fd = socket(AF_INET, SOCK_STREAM, 0);
    if (server_fd < 0) {
        return "Failed to create socket: " + std::string(strerror(errno));
    }

    // Set SO_REUSEADDR
    int opt = 1;
    if (setsockopt(server_fd, SOL_SOCKET, SO_REUSEADDR, &opt, sizeof(opt)) < 0) {
        close(server_fd);
        return "Failed to set SO_REUSEADDR: " + std::string(strerror(errno));
    }

    // Bind to port
    sockaddr_in addr{};
    addr.sin_family = AF_INET;
    addr.sin_addr.s_addr = INADDR_ANY;
    addr.sin_port = htons(config.port);

    if (bind(server_fd, reinterpret_cast<sockaddr*>(&addr), sizeof(addr)) < 0) {
        close(server_fd);
        return "Failed to bind to port " + std::to_string(config.port) + ": " + std::string(strerror(errno));
    }

    // Listen
    if (listen(server_fd, config.max_connections) < 0) {
        close(server_fd);
        return "Failed to listen: " + std::string(strerror(errno));
    }

    std::cout << "[server] Listening on port " << config.port << "\n";
    std::cout << "[server] Serving: " << config.repo_root << "\n";

    // Accept loop
    while (true) {
        sockaddr_in client_addr{};
        socklen_t client_len = sizeof(client_addr);
        int client_fd = accept(server_fd, reinterpret_cast<sockaddr*>(&client_addr), &client_len);

        if (client_fd < 0) {
            std::cerr << "[server] Accept failed: " << strerror(errno) << "\n";
            continue;
        }

        std::cout << "[server] Accepted connection from "
                  << inet_ntoa(client_addr.sin_addr) << ":"
                  << ntohs(client_addr.sin_port) << "\n";

        // Handle client in a new thread
        std::thread client_thread([client_fd, config]() {
            handle_client(client_fd, config);
        });
        client_thread.detach();
    }

    close(server_fd);
    return "";  // Success
}

void serve_async(const Config& config, std::function<void(std::string)> on_error) {
    std::thread t([config, on_error]() {
        std::string error = serve(config);
        if (!error.empty() && on_error) {
            on_error(error);
        }
    });
    t.detach();
}

} // namespace server
} // namespace sync
} // namespace organ

#include "organ/sync.hpp"
#include <sys/socket.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#include <netdb.h>
#include <unistd.h>
#include <iostream>
#include <filesystem>
#include <fstream>
#include <sys/stat.h>
#include <cstring>

namespace organ {
namespace sync {
namespace client {

std::string pull(const std::string& host,
                 uint16_t port,
                 const std::string& repo_name,
                 const std::string& dest_root,
                 ProgressCallback progress) {
    namespace fs = std::filesystem;

    // Create destination directory
    try {
        fs::create_directories(dest_root);
    } catch (const std::exception& e) {
        return "Failed to create destination directory: " + std::string(e.what());
    }

    // 1. Connect to host:port
    int sock_fd = socket(AF_INET, SOCK_STREAM, 0);
    if (sock_fd < 0) {
        return "Failed to create socket: " + std::string(strerror(errno));
    }

    // Resolve hostname
    struct hostent* server = gethostbyname(host.c_str());
    if (!server) {
        close(sock_fd);
        return "Failed to resolve host: " + host;
    }

    sockaddr_in serv_addr{};
    serv_addr.sin_family = AF_INET;
    std::memcpy(&serv_addr.sin_addr.s_addr, server->h_addr, server->h_length);
    serv_addr.sin_port = htons(port);

    if (connect(sock_fd, reinterpret_cast<sockaddr*>(&serv_addr), sizeof(serv_addr)) < 0) {
        close(sock_fd);
        return "Failed to connect to " + host + ":" + std::to_string(port) + ": " + std::string(strerror(errno));
    }

    std::cout << "[client] Connected to " << host << ":" << port << "\n";

    // 2. Send HELLO message
    HelloMessage hello;
    hello.protocol_version = 1;
    hello.device_name = "organ-client";
    auto hello_data = protocol::serialize_hello(hello);
    if (!protocol::write_message(sock_fd, hello_data)) {
        close(sock_fd);
        return "Failed to send HELLO message";
    }

    // 3. Send MANIFEST_REQ
    ManifestRequest mreq;
    mreq.repo_name = repo_name;
    auto mreq_data = protocol::serialize_manifest_req(mreq);
    if (!protocol::write_message(sock_fd, mreq_data)) {
        close(sock_fd);
        return "Failed to send MANIFEST_REQ";
    }

    // 4. Receive MANIFEST_RESP
    auto msg = protocol::read_message(sock_fd);
    if (!msg) {
        close(sock_fd);
        return "Failed to receive manifest response";
    }

    if (msg->type == MessageType::ERROR) {
        ErrorMessage err;
        protocol::deserialize_error(msg->payload.data(), msg->payload.size(), err);
        close(sock_fd);
        return "Server error: " + err.message;
    }

    if (msg->type != MessageType::MANIFEST_RESP) {
        close(sock_fd);
        return "Unexpected message type in response";
    }

    ManifestResponse manifest;
    if (!protocol::deserialize_manifest_resp(msg->payload.data(), msg->payload.size(), manifest)) {
        close(sock_fd);
        return "Failed to parse manifest response";
    }

    std::cout << "[client] Received manifest with " << manifest.files.size() << " files\n";

    // 5. Compare manifest to local files
    uint64_t total_bytes = 0;
    uint64_t transferred_bytes = 0;

    for (const auto& file : manifest.files) {
        total_bytes += file.size;
    }

    // 6. For each file in manifest
    for (size_t i = 0; i < manifest.files.size(); i++) {
        const auto& remote_file = manifest.files[i];
        std::string local_path = dest_root + "/" + remote_file.relpath;

        // Check if file exists locally with matching hash
        bool need_download = true;
        uint64_t start_offset = 0;

        if (fs::exists(local_path)) {
            uint64_t local_size = fs::file_size(local_path);

            if (local_size == remote_file.size) {
                // Full file exists, check hash
                std::string local_hash = protocol::sha256_file(local_path);
                if (local_hash == remote_file.sha256_hex) {
                    need_download = false;
                    transferred_bytes += remote_file.size;
                    if (progress) {
                        progress(remote_file.relpath, transferred_bytes, total_bytes);
                    }
                }
            } else if (local_size < remote_file.size) {
                // Partial file, resume from current size
                start_offset = local_size;
            }
        }

        if (!need_download) {
            std::cout << "[client] Skipping (already complete): " << remote_file.relpath << "\n";
            continue;
        }

        std::cout << "[client] Downloading: " << remote_file.relpath;
        if (start_offset > 0) {
            std::cout << " (resuming from " << start_offset << " bytes)";
        }
        std::cout << "\n";

        // Create parent directories
        fs::path local_file_path(local_path);
        try {
            fs::create_directories(local_file_path.parent_path());
        } catch (const std::exception& e) {
            close(sock_fd);
            return "Failed to create directory for " + remote_file.relpath + ": " + std::string(e.what());
        }

        // Open file for writing (append mode if resuming)
        std::ofstream ofs(local_path, std::ios::binary | (start_offset > 0 ? std::ios::app : std::ios::trunc));
        if (!ofs) {
            close(sock_fd);
            return "Failed to open file for writing: " + local_path;
        }

        // Download file in chunks
        const uint32_t chunk_size = 64 * 1024; // 64KB chunks
        uint64_t current_offset = start_offset;

        while (current_offset < remote_file.size) {
            uint32_t request_len = static_cast<uint32_t>(
                std::min(static_cast<uint64_t>(chunk_size), remote_file.size - current_offset)
            );

            // Send CHUNK_REQ
            ChunkRequest creq;
            creq.file_index = static_cast<uint32_t>(i);
            creq.offset = current_offset;
            creq.length = request_len;

            auto creq_data = protocol::serialize_chunk_req(creq);
            if (!protocol::write_message(sock_fd, creq_data)) {
                close(sock_fd);
                return "Failed to send CHUNK_REQ for " + remote_file.relpath;
            }

            // Receive CHUNK_RESP
            auto chunk_msg = protocol::read_message(sock_fd);
            if (!chunk_msg) {
                close(sock_fd);
                return "Failed to receive chunk response for " + remote_file.relpath;
            }

            if (chunk_msg->type == MessageType::ERROR) {
                ErrorMessage err;
                protocol::deserialize_error(chunk_msg->payload.data(), chunk_msg->payload.size(), err);
                close(sock_fd);
                return "Server error: " + err.message;
            }

            if (chunk_msg->type != MessageType::CHUNK_RESP) {
                close(sock_fd);
                return "Unexpected message type in chunk response";
            }

            ChunkResponse cresp;
            if (!protocol::deserialize_chunk_resp(chunk_msg->payload.data(), chunk_msg->payload.size(), cresp)) {
                close(sock_fd);
                return "Failed to parse chunk response";
            }

            // Write chunk to file
            ofs.write(reinterpret_cast<const char*>(cresp.data.data()), cresp.data.size());
            if (!ofs) {
                close(sock_fd);
                return "Failed to write chunk to file: " + local_path;
            }

            current_offset += cresp.data.size();
            transferred_bytes += cresp.data.size();

            // Call progress callback
            if (progress) {
                progress(remote_file.relpath, transferred_bytes, total_bytes);
            }
        }

        ofs.close();

        // Verify downloaded file
        std::string local_hash = protocol::sha256_file(local_path);
        if (local_hash != remote_file.sha256_hex) {
            close(sock_fd);
            return "Hash mismatch for " + remote_file.relpath + " (expected: " +
                   remote_file.sha256_hex + ", got: " + local_hash + ")";
        }

        std::cout << "[client] Completed: " << remote_file.relpath << "\n";
    }

    close(sock_fd);
    std::cout << "[client] Sync complete\n";
    return "";  // Success
}

std::string resume_pull(const std::string& host,
                        uint16_t port,
                        const std::string& repo_name,
                        const std::string& dest_root,
                        ProgressCallback progress) {
    // For MVP, resume_pull can just call pull (it already supports resumption)
    return pull(host, port, repo_name, dest_root, progress);
}

} // namespace client
} // namespace sync
} // namespace organ

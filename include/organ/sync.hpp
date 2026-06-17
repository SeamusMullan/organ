#pragma once

#include "types.hpp"
#include <string>
#include <vector>
#include <cstdint>
#include <functional>
#include <optional>

namespace organ {
namespace sync {

// Protocol message types
enum class MessageType : uint8_t {
    HELLO = 1,
    MANIFEST_REQ = 2,
    MANIFEST_RESP = 3,
    CHUNK_REQ = 4,
    CHUNK_RESP = 5,
    ERROR = 255
};

// Protocol messages
struct HelloMessage {
    uint32_t protocol_version = 1;
    std::string device_name;
};

struct ManifestRequest {
    std::string repo_name;
};

struct ManifestResponse {
    std::vector<FileMeta> files;
};

struct ChunkRequest {
    uint32_t file_index;      // Index into manifest
    uint64_t offset;          // Byte offset
    uint32_t length;          // Bytes to read
};

struct ChunkResponse {
    std::vector<uint8_t> data;
};

struct ErrorMessage {
    std::string message;
};

// Protocol layer: framing and serialization
namespace protocol {

// Serialize message to wire format (length-prefix + type + payload)
std::vector<uint8_t> serialize_hello(const HelloMessage& msg);
std::vector<uint8_t> serialize_manifest_req(const ManifestRequest& msg);
std::vector<uint8_t> serialize_manifest_resp(const ManifestResponse& msg);
std::vector<uint8_t> serialize_chunk_req(const ChunkRequest& msg);
std::vector<uint8_t> serialize_chunk_resp(const ChunkResponse& msg);
std::vector<uint8_t> serialize_error(const ErrorMessage& msg);

// Deserialize message from wire format
// Returns true on success, false on parse error
bool deserialize_hello(const uint8_t* data, size_t len, HelloMessage& out);
bool deserialize_manifest_req(const uint8_t* data, size_t len, ManifestRequest& out);
bool deserialize_manifest_resp(const uint8_t* data, size_t len, ManifestResponse& out);
bool deserialize_chunk_req(const uint8_t* data, size_t len, ChunkRequest& out);
bool deserialize_chunk_resp(const uint8_t* data, size_t len, ChunkResponse& out);
bool deserialize_error(const uint8_t* data, size_t len, ErrorMessage& out);

// Read framed message from socket (length prefix + type + payload)
// Returns message type on success, std::nullopt on error/EOF
// Populates payload with message bytes (excluding length and type)
struct Message {
    MessageType type;
    std::vector<uint8_t> payload;
};
std::optional<Message> read_message(int socket_fd);

// Write framed message to socket
// Returns true on success, false on error
bool write_message(int socket_fd, const std::vector<uint8_t>& serialized);

// Compute SHA-256 hash of file contents (OpenSSL EVP API)
// Returns 64-character hex string on success, empty on error
std::string sha256_file(const std::string& path);

// Compute SHA-256 hash of bytes
std::string sha256_bytes(const uint8_t* data, size_t len);

} // namespace protocol

// Server: serve repository files
namespace server {

// Server configuration
struct Config {
    uint16_t port = 9876;
    std::string repo_root;      // Root directory to serve
    int max_connections = 10;
};

// Start sync server (blocking)
// Listens on specified port, serves files from repo_root
// Handles MANIFEST_REQ and CHUNK_REQ messages
// Returns error message on failure, empty string if stopped gracefully
std::string serve(const Config& config);

// Start server in background thread
// Returns thread handle; caller must join
void serve_async(const Config& config, std::function<void(std::string)> on_error);

} // namespace server

// Client: pull files from remote
namespace client {

// Pull progress callback
// Called periodically during sync with current file, bytes transferred, total bytes
using ProgressCallback = std::function<void(const std::string& file, uint64_t current, uint64_t total)>;

// Pull repository from remote peer
// host: peer hostname or IP
// port: peer sync server port
// repo_name: repository to sync
// dest_root: local destination directory
// progress: optional progress callback
// Returns error message on failure, empty string on success
std::string pull(const std::string& host,
                 uint16_t port,
                 const std::string& repo_name,
                 const std::string& dest_root,
                 ProgressCallback progress = nullptr);

// Resume interrupted transfer
// Checks existing files via SHA-256, requests only missing/changed chunks
// Same signature as pull
std::string resume_pull(const std::string& host,
                        uint16_t port,
                        const std::string& repo_name,
                        const std::string& dest_root,
                        ProgressCallback progress = nullptr);

} // namespace client

} // namespace sync
} // namespace organ

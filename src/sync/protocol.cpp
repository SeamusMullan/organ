#include "organ/sync.hpp"
#include <openssl/evp.h>
#include <openssl/sha.h>
#include <arpa/inet.h>
#include <unistd.h>
#include <fstream>
#include <iostream>
#include <cstring>
#include <endian.h>

// Ensure 64-bit byte-order functions are available
#ifndef htobe64
#if __BYTE_ORDER == __LITTLE_ENDIAN
#define htobe64(x) __builtin_bswap64(x)
#define be64toh(x) __builtin_bswap64(x)
#else
#define htobe64(x) (x)
#define be64toh(x) (x)
#endif
#endif

namespace organ {
namespace sync {
namespace protocol {

std::vector<uint8_t> serialize_hello(const HelloMessage& msg) {
    std::vector<uint8_t> payload;

    // Serialize protocol_version (uint32_t)
    uint32_t version = htonl(msg.protocol_version);
    payload.insert(payload.end(), reinterpret_cast<uint8_t*>(&version),
                   reinterpret_cast<uint8_t*>(&version) + 4);

    // Serialize device_name (uint32_t length + string)
    uint32_t name_len = htonl(static_cast<uint32_t>(msg.device_name.size()));
    payload.insert(payload.end(), reinterpret_cast<uint8_t*>(&name_len),
                   reinterpret_cast<uint8_t*>(&name_len) + 4);
    payload.insert(payload.end(), msg.device_name.begin(), msg.device_name.end());

    // Build framed message: length (uint32_t) + type (uint8_t) + payload
    std::vector<uint8_t> result;
    uint32_t total_len = htonl(static_cast<uint32_t>(1 + payload.size())); // type + payload
    result.insert(result.end(), reinterpret_cast<uint8_t*>(&total_len),
                  reinterpret_cast<uint8_t*>(&total_len) + 4);
    result.push_back(static_cast<uint8_t>(MessageType::HELLO));
    result.insert(result.end(), payload.begin(), payload.end());

    return result;
}

std::vector<uint8_t> serialize_manifest_req(const ManifestRequest& msg) {
    std::vector<uint8_t> payload;

    // Serialize repo_name (uint32_t length + string)
    uint32_t name_len = htonl(static_cast<uint32_t>(msg.repo_name.size()));
    payload.insert(payload.end(), reinterpret_cast<uint8_t*>(&name_len),
                   reinterpret_cast<uint8_t*>(&name_len) + 4);
    payload.insert(payload.end(), msg.repo_name.begin(), msg.repo_name.end());

    // Build framed message
    std::vector<uint8_t> result;
    uint32_t total_len = htonl(static_cast<uint32_t>(1 + payload.size()));
    result.insert(result.end(), reinterpret_cast<uint8_t*>(&total_len),
                  reinterpret_cast<uint8_t*>(&total_len) + 4);
    result.push_back(static_cast<uint8_t>(MessageType::MANIFEST_REQ));
    result.insert(result.end(), payload.begin(), payload.end());

    return result;
}

std::vector<uint8_t> serialize_manifest_resp(const ManifestResponse& msg) {
    std::vector<uint8_t> payload;

    // Serialize file count (uint32_t)
    uint32_t file_count = htonl(static_cast<uint32_t>(msg.files.size()));
    payload.insert(payload.end(), reinterpret_cast<uint8_t*>(&file_count),
                   reinterpret_cast<uint8_t*>(&file_count) + 4);

    // Serialize each file
    for (const auto& file : msg.files) {
        // relpath (uint32_t length + string)
        uint32_t path_len = htonl(static_cast<uint32_t>(file.relpath.size()));
        payload.insert(payload.end(), reinterpret_cast<uint8_t*>(&path_len),
                       reinterpret_cast<uint8_t*>(&path_len) + 4);
        payload.insert(payload.end(), file.relpath.begin(), file.relpath.end());

        // size (uint64_t)
        uint64_t size_net = htobe64(file.size);
        payload.insert(payload.end(), reinterpret_cast<uint8_t*>(&size_net),
                       reinterpret_cast<uint8_t*>(&size_net) + 8);

        // sha256_hex (64 bytes, fixed length)
        if (file.sha256_hex.size() != 64) {
            return {}; // Invalid hash length
        }
        payload.insert(payload.end(), file.sha256_hex.begin(), file.sha256_hex.end());

        // mtime (int64_t)
        int64_t mtime_net = static_cast<int64_t>(file.mtime);
        mtime_net = htobe64(mtime_net);
        payload.insert(payload.end(), reinterpret_cast<uint8_t*>(&mtime_net),
                       reinterpret_cast<uint8_t*>(&mtime_net) + 8);
    }

    // Build framed message
    std::vector<uint8_t> result;
    uint32_t total_len = htonl(static_cast<uint32_t>(1 + payload.size()));
    result.insert(result.end(), reinterpret_cast<uint8_t*>(&total_len),
                  reinterpret_cast<uint8_t*>(&total_len) + 4);
    result.push_back(static_cast<uint8_t>(MessageType::MANIFEST_RESP));
    result.insert(result.end(), payload.begin(), payload.end());

    return result;
}

std::vector<uint8_t> serialize_chunk_req(const ChunkRequest& msg) {
    std::vector<uint8_t> payload;

    // file_index (uint32_t)
    uint32_t idx = htonl(msg.file_index);
    payload.insert(payload.end(), reinterpret_cast<uint8_t*>(&idx),
                   reinterpret_cast<uint8_t*>(&idx) + 4);

    // offset (uint64_t)
    uint64_t off = htobe64(msg.offset);
    payload.insert(payload.end(), reinterpret_cast<uint8_t*>(&off),
                   reinterpret_cast<uint8_t*>(&off) + 8);

    // length (uint32_t)
    uint32_t len = htonl(msg.length);
    payload.insert(payload.end(), reinterpret_cast<uint8_t*>(&len),
                   reinterpret_cast<uint8_t*>(&len) + 4);

    // Build framed message
    std::vector<uint8_t> result;
    uint32_t total_len = htonl(static_cast<uint32_t>(1 + payload.size()));
    result.insert(result.end(), reinterpret_cast<uint8_t*>(&total_len),
                  reinterpret_cast<uint8_t*>(&total_len) + 4);
    result.push_back(static_cast<uint8_t>(MessageType::CHUNK_REQ));
    result.insert(result.end(), payload.begin(), payload.end());

    return result;
}

std::vector<uint8_t> serialize_chunk_resp(const ChunkResponse& msg) {
    std::vector<uint8_t> payload;

    // data length (uint32_t)
    uint32_t data_len = htonl(static_cast<uint32_t>(msg.data.size()));
    payload.insert(payload.end(), reinterpret_cast<uint8_t*>(&data_len),
                   reinterpret_cast<uint8_t*>(&data_len) + 4);

    // data bytes
    payload.insert(payload.end(), msg.data.begin(), msg.data.end());

    // Build framed message
    std::vector<uint8_t> result;
    uint32_t total_len = htonl(static_cast<uint32_t>(1 + payload.size()));
    result.insert(result.end(), reinterpret_cast<uint8_t*>(&total_len),
                  reinterpret_cast<uint8_t*>(&total_len) + 4);
    result.push_back(static_cast<uint8_t>(MessageType::CHUNK_RESP));
    result.insert(result.end(), payload.begin(), payload.end());

    return result;
}

std::vector<uint8_t> serialize_error(const ErrorMessage& msg) {
    std::vector<uint8_t> payload;

    // message (uint32_t length + string)
    uint32_t msg_len = htonl(static_cast<uint32_t>(msg.message.size()));
    payload.insert(payload.end(), reinterpret_cast<uint8_t*>(&msg_len),
                   reinterpret_cast<uint8_t*>(&msg_len) + 4);
    payload.insert(payload.end(), msg.message.begin(), msg.message.end());

    // Build framed message
    std::vector<uint8_t> result;
    uint32_t total_len = htonl(static_cast<uint32_t>(1 + payload.size()));
    result.insert(result.end(), reinterpret_cast<uint8_t*>(&total_len),
                  reinterpret_cast<uint8_t*>(&total_len) + 4);
    result.push_back(static_cast<uint8_t>(MessageType::ERROR));
    result.insert(result.end(), payload.begin(), payload.end());

    return result;
}

bool deserialize_hello(const uint8_t* data, size_t len, HelloMessage& out) {
    if (len < 4) return false;

    size_t offset = 0;

    // Read protocol_version (uint32_t)
    uint32_t version;
    std::memcpy(&version, data + offset, 4);
    out.protocol_version = ntohl(version);
    offset += 4;

    // Read device_name (uint32_t length + string)
    if (offset + 4 > len) return false;
    uint32_t name_len;
    std::memcpy(&name_len, data + offset, 4);
    name_len = ntohl(name_len);
    offset += 4;

    if (offset + name_len > len) return false;
    out.device_name.assign(reinterpret_cast<const char*>(data + offset), name_len);
    offset += name_len;

    return true;
}

bool deserialize_manifest_req(const uint8_t* data, size_t len, ManifestRequest& out) {
    if (len < 4) return false;

    size_t offset = 0;

    // Read repo_name (uint32_t length + string)
    uint32_t name_len;
    std::memcpy(&name_len, data + offset, 4);
    name_len = ntohl(name_len);
    offset += 4;

    if (offset + name_len > len) return false;
    out.repo_name.assign(reinterpret_cast<const char*>(data + offset), name_len);
    offset += name_len;

    return true;
}

bool deserialize_manifest_resp(const uint8_t* data, size_t len, ManifestResponse& out) {
    if (len < 4) return false;

    size_t offset = 0;

    // Read file count (uint32_t)
    uint32_t file_count;
    std::memcpy(&file_count, data + offset, 4);
    file_count = ntohl(file_count);
    offset += 4;

    out.files.clear();
    out.files.reserve(file_count);

    // Read each file
    for (uint32_t i = 0; i < file_count; i++) {
        FileMeta file;

        // relpath (uint32_t length + string)
        if (offset + 4 > len) return false;
        uint32_t path_len;
        std::memcpy(&path_len, data + offset, 4);
        path_len = ntohl(path_len);
        offset += 4;

        if (offset + path_len > len) return false;
        file.relpath.assign(reinterpret_cast<const char*>(data + offset), path_len);
        offset += path_len;

        // size (uint64_t)
        if (offset + 8 > len) return false;
        uint64_t size_net;
        std::memcpy(&size_net, data + offset, 8);
        file.size = be64toh(size_net);
        offset += 8;

        // sha256_hex (64 bytes)
        if (offset + 64 > len) return false;
        file.sha256_hex.assign(reinterpret_cast<const char*>(data + offset), 64);
        offset += 64;

        // mtime (int64_t)
        if (offset + 8 > len) return false;
        int64_t mtime_net;
        std::memcpy(&mtime_net, data + offset, 8);
        file.mtime = static_cast<std::time_t>(be64toh(mtime_net));
        offset += 8;

        out.files.push_back(file);
    }

    return true;
}

bool deserialize_chunk_req(const uint8_t* data, size_t len, ChunkRequest& out) {
    if (len < 16) return false; // 4 + 8 + 4

    size_t offset = 0;

    // file_index (uint32_t)
    uint32_t idx;
    std::memcpy(&idx, data + offset, 4);
    out.file_index = ntohl(idx);
    offset += 4;

    // offset (uint64_t)
    uint64_t off;
    std::memcpy(&off, data + offset, 8);
    out.offset = be64toh(off);
    offset += 8;

    // length (uint32_t)
    uint32_t length;
    std::memcpy(&length, data + offset, 4);
    out.length = ntohl(length);
    offset += 4;

    return true;
}

bool deserialize_chunk_resp(const uint8_t* data, size_t len, ChunkResponse& out) {
    if (len < 4) return false;

    size_t offset = 0;

    // data length (uint32_t)
    uint32_t data_len;
    std::memcpy(&data_len, data + offset, 4);
    data_len = ntohl(data_len);
    offset += 4;

    if (offset + data_len > len) return false;

    // data bytes
    out.data.clear();
    out.data.insert(out.data.end(), data + offset, data + offset + data_len);
    offset += data_len;

    return true;
}

bool deserialize_error(const uint8_t* data, size_t len, ErrorMessage& out) {
    if (len < 4) return false;

    size_t offset = 0;

    // message (uint32_t length + string)
    uint32_t msg_len;
    std::memcpy(&msg_len, data + offset, 4);
    msg_len = ntohl(msg_len);
    offset += 4;

    if (offset + msg_len > len) return false;
    out.message.assign(reinterpret_cast<const char*>(data + offset), msg_len);
    offset += msg_len;

    return true;
}

std::optional<Message> read_message(int socket_fd) {
    // Read length prefix (uint32_t, network order)
    uint32_t length_net;
    ssize_t n = recv(socket_fd, &length_net, 4, MSG_WAITALL);
    if (n <= 0) return std::nullopt; // EOF or error
    if (n != 4) return std::nullopt;

    uint32_t length = ntohl(length_net);
    if (length == 0 || length > 100 * 1024 * 1024) { // Sanity check: max 100MB
        return std::nullopt;
    }

    // Read type (uint8_t) + payload
    std::vector<uint8_t> buffer(length);
    n = recv(socket_fd, buffer.data(), length, MSG_WAITALL);
    if (n <= 0) return std::nullopt;
    if (static_cast<size_t>(n) != length) return std::nullopt;

    Message msg;
    msg.type = static_cast<MessageType>(buffer[0]);
    msg.payload.insert(msg.payload.end(), buffer.begin() + 1, buffer.end());

    return msg;
}

bool write_message(int socket_fd, const std::vector<uint8_t>& serialized) {
    if (serialized.empty()) return false;

    size_t total_sent = 0;
    while (total_sent < serialized.size()) {
        ssize_t sent = send(socket_fd, serialized.data() + total_sent,
                           serialized.size() - total_sent, 0);
        if (sent <= 0) return false;
        total_sent += sent;
    }

    return true;
}

std::string sha256_bytes(const uint8_t* data, size_t len) {
    unsigned char hash[SHA256_DIGEST_LENGTH];

    EVP_MD_CTX* ctx = EVP_MD_CTX_new();
    if (!ctx) return "";

    if (EVP_DigestInit_ex(ctx, EVP_sha256(), nullptr) != 1) {
        EVP_MD_CTX_free(ctx);
        return "";
    }

    if (EVP_DigestUpdate(ctx, data, len) != 1) {
        EVP_MD_CTX_free(ctx);
        return "";
    }

    unsigned int hash_len = 0;
    if (EVP_DigestFinal_ex(ctx, hash, &hash_len) != 1) {
        EVP_MD_CTX_free(ctx);
        return "";
    }

    EVP_MD_CTX_free(ctx);

    // Convert to hex string
    char hex[65];
    for (unsigned int i = 0; i < hash_len; i++) {
        snprintf(hex + (i * 2), 3, "%02x", hash[i]);
    }
    hex[64] = '\0';

    return std::string(hex);
}

std::string sha256_file(const std::string& path) {
    std::ifstream file(path, std::ios::binary);
    if (!file) return "";

    EVP_MD_CTX* ctx = EVP_MD_CTX_new();
    if (!ctx) return "";

    if (EVP_DigestInit_ex(ctx, EVP_sha256(), nullptr) != 1) {
        EVP_MD_CTX_free(ctx);
        return "";
    }

    char buffer[8192];
    while (file.read(buffer, sizeof(buffer)) || file.gcount() > 0) {
        if (EVP_DigestUpdate(ctx, buffer, file.gcount()) != 1) {
            EVP_MD_CTX_free(ctx);
            return "";
        }
    }

    unsigned char hash[SHA256_DIGEST_LENGTH];
    unsigned int hash_len = 0;
    if (EVP_DigestFinal_ex(ctx, hash, &hash_len) != 1) {
        EVP_MD_CTX_free(ctx);
        return "";
    }

    EVP_MD_CTX_free(ctx);

    // Convert to hex string
    char hex[65];
    for (unsigned int i = 0; i < hash_len; i++) {
        snprintf(hex + (i * 2), 3, "%02x", hash[i]);
    }
    hex[64] = '\0';

    return std::string(hex);
}

} // namespace protocol
} // namespace sync
} // namespace organ

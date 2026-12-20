#pragma once

#include <winsock2.h>
#include <ws2tcpip.h>
#define SECURITY_WIN32
#include <security.h>
#include <wincrypt.h>
#include <schannel.h>

#include <chrono>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "../protocol/wire.h"

namespace extdisplay {
using TlsDeadline = std::chrono::steady_clock::time_point;

class SchannelCredentials {
public:
    explicit SchannelCredentials(PCCERT_CONTEXT certificate);
    ~SchannelCredentials();
    SchannelCredentials(const SchannelCredentials&) = delete;
    SchannelCredentials& operator=(const SchannelCredentials&) = delete;

private:
    friend class SchannelConnection;
    CredHandle handle_{};
};

// The socket and credentials remain owned by the caller. Operations are serialized by the session.
class SchannelConnection {
public:
    SchannelConnection(SOCKET socket, SchannelCredentials& credentials);
    ~SchannelConnection();
    SchannelConnection(const SchannelConnection&) = delete;
    SchannelConnection& operator=(const SchannelConnection&) = delete;

    void handshake(TlsDeadline deadline);
    std::size_t read(std::uint8_t* destination, std::size_t length, TlsDeadline deadline);
    // Returns 0 immediately when no complete plaintext record is buffered.
    std::size_t tryRead(std::uint8_t* destination, std::size_t length);
    // Reads any pending socket ciphertext without waiting, so incoming records are buffered.
    void pollSocket();
    void write(const std::uint8_t* source, std::size_t length, TlsDeadline deadline);
    bool hasBufferedPlaintext() const;

private:
    void receive(TlsDeadline deadline);
    void send(const void* data, std::size_t length, TlsDeadline deadline);
    void consumeCiphertext(std::size_t remaining);
    bool decrypt(TlsDeadline deadline);
    bool decryptBuffered();

    SOCKET socket_;
    SchannelCredentials& credentials_;
    CtxtHandle context_{};
    bool hasContext_ = false;
    bool established_ = false;
    bool peerClosed_ = false;
    SecPkgContext_StreamSizes sizes_{};
    std::vector<std::uint8_t> encrypted_;
    std::vector<std::uint8_t> plaintext_;
    std::size_t readOffset_ = 0;
};

// Reads exactly one validated protocol message from a TLS stream.
class TlsMessageReader {
public:
    explicit TlsMessageReader(SchannelConnection& transport) : transport_(transport) {}
    Message read(TlsDeadline deadline);
    // Returns nullopt when no complete message is buffered, without waiting for the network.
    std::optional<Message> tryRead();

private:
    SchannelConnection& transport_;
    // A message that arrived across several records stays buffered until it is complete.
    std::optional<Message> partial_;
    std::size_t partialFilled_ = 0;
};

void writeMessage(SchannelConnection& transport, const Message& message, TlsDeadline deadline);

// Loads or creates the server certificate for the requested store location.
struct ServerCertificate {
    HCERTSTORE store = nullptr;
    PCCERT_CONTEXT leaf = nullptr;
    std::vector<std::uint8_t> fingerprint;
    explicit ServerCertificate(std::wstring_view pfxPath, std::wstring_view password);
    ~ServerCertificate();
    ServerCertificate(const ServerCertificate&) = delete;
    ServerCertificate& operator=(const ServerCertificate&) = delete;
};
} // namespace extdisplay

#define NOMINMAX
#include "schannel_server.h"

#include <algorithm>
#include <array>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <stdexcept>

namespace extdisplay {
namespace {
constexpr std::size_t maxCiphertext = 256 * 1024;
constexpr unsigned char tlsHandshake = 22;

[[noreturn]] void fail(const char* operation, long code) {
    std::ostringstream message;
    message << operation << ": 0x" << std::hex << static_cast<unsigned long>(code);
    throw std::runtime_error(message.str());
}

void check(SECURITY_STATUS status, const char* operation) {
    if (status != SEC_E_OK) fail(operation, status);
}

void waitFor(SOCKET socket, bool writable, TlsDeadline deadline) {
    const auto budget = std::chrono::duration_cast<std::chrono::microseconds>(deadline - std::chrono::steady_clock::now());
    if (budget.count() <= 0) throw std::runtime_error("TLS socket deadline expired");
    timeval timeout{static_cast<long>(budget.count() / 1'000'000), static_cast<long>(budget.count() % 1'000'000)};
    fd_set ready{};
    FD_SET(socket, &ready);
    const int result = select(0, writable ? nullptr : &ready, writable ? &ready : nullptr, nullptr, &timeout);
    if (result == SOCKET_ERROR) fail("Wait for TLS socket", WSAGetLastError());
    if (result == 0) throw std::runtime_error("TLS socket deadline expired");
}

struct SecurityBuffer {
    SecBuffer data{0, SECBUFFER_TOKEN, nullptr};
    ~SecurityBuffer() { if (data.pvBuffer) FreeContextBuffer(data.pvBuffer); }
};
} // namespace

SchannelCredentials::SchannelCredentials(PCCERT_CONTEXT certificate) {
    if (!certificate) throw std::invalid_argument("TLS server certificate is required");
    SCHANNEL_CRED settings{};
    settings.dwVersion = SCHANNEL_CRED_VERSION;
    settings.cCreds = 1;
    settings.paCred = &certificate;
    settings.grbitEnabledProtocols = SP_PROT_TLS1_2_SERVER;
    settings.dwFlags = SCH_USE_STRONG_CRYPTO | SCH_CRED_NO_DEFAULT_CREDS;
    check(AcquireCredentialsHandleW(nullptr, const_cast<wchar_t*>(UNISP_NAME_W), SECPKG_CRED_INBOUND,
        nullptr, &settings, nullptr, nullptr, &handle_, nullptr), "Acquire TLS server credentials");
}

SchannelCredentials::~SchannelCredentials() { FreeCredentialsHandle(&handle_); }

SchannelConnection::SchannelConnection(SOCKET socket, SchannelCredentials& credentials)
    : socket_(socket), credentials_(credentials) {
    u_long enabled = 1;
    if (ioctlsocket(socket_, FIONBIO, &enabled) == SOCKET_ERROR) fail("Require nonblocking socket", WSAGetLastError());
}

SchannelConnection::~SchannelConnection() {
    if (hasContext_) DeleteSecurityContext(&context_);
}

void SchannelConnection::send(const void* data, std::size_t length, TlsDeadline deadline) {
    auto* next = static_cast<const char*>(data);
    while (length) {
        waitFor(socket_, true, deadline);
        const int count = ::send(socket_, next, static_cast<int>(length), 0);
        if (count == SOCKET_ERROR && WSAGetLastError() == WSAEWOULDBLOCK) continue;
        if (count <= 0) fail("Send TLS ciphertext", WSAGetLastError());
        next += count;
        length -= static_cast<std::size_t>(count);
    }
}

void SchannelConnection::receive(TlsDeadline deadline) {
    std::array<char, 16 * 1024> buffer{};
    for (;;) {
        waitFor(socket_, false, deadline);
        const int count = recv(socket_, buffer.data(), static_cast<int>(buffer.size()), 0);
        if (count == SOCKET_ERROR && WSAGetLastError() == WSAEWOULDBLOCK) continue;
        if (count == SOCKET_ERROR) fail("Receive TLS ciphertext", WSAGetLastError());
        if (count == 0) throw std::runtime_error("TLS peer closed the TCP stream");
        if (encrypted_.size() + static_cast<std::size_t>(count) > maxCiphertext) {
            throw std::runtime_error("Too much pending TLS ciphertext");
        }
        encrypted_.insert(encrypted_.end(), buffer.data(), buffer.data() + count);
        return;
    }
}

void SchannelConnection::consumeCiphertext(std::size_t remaining) {
    if (remaining > encrypted_.size()) throw std::runtime_error("Invalid Schannel extra-buffer length");
    encrypted_.erase(encrypted_.begin(), encrypted_.end() - static_cast<std::ptrdiff_t>(remaining));
}

void SchannelConnection::handshake(TlsDeadline deadline) {
    if (hasContext_ || established_) throw std::logic_error("TLS handshake already started");
    constexpr ULONG flags = ASC_REQ_STREAM | ASC_REQ_CONFIDENTIALITY | ASC_REQ_REPLAY_DETECT
        | ASC_REQ_SEQUENCE_DETECT | ASC_REQ_ALLOCATE_MEMORY | ASC_REQ_EXTENDED_ERROR;
    receive(deadline);
    if (encrypted_.front() != tlsHandshake) throw std::runtime_error("Expected a TLS ClientHello");
    for (;;) {
        SecBuffer inputs[] = {{static_cast<unsigned long>(encrypted_.size()), SECBUFFER_TOKEN, encrypted_.data()},
                              {0, SECBUFFER_EMPTY, nullptr}};
        SecBufferDesc input{SECBUFFER_VERSION, 2, inputs};
        SecurityBuffer response;
        SecBufferDesc output{SECBUFFER_VERSION, 1, &response.data};
        ULONG attributes = 0;
        CtxtHandle nextContext{};
        CtxtHandle* context = hasContext_ ? &context_ : &nextContext;
        const auto result = AcceptSecurityContext(&credentials_.handle_, hasContext_ ? &context_ : nullptr,
            &input, flags, SECURITY_NATIVE_DREP, context, &output, &attributes, nullptr);
        if (result == SEC_E_INCOMPLETE_MESSAGE) {
            receive(deadline);
            continue;
        }
        if (!hasContext_ && (result == SEC_E_OK || result == SEC_I_CONTINUE_NEEDED)) {
            context_ = nextContext;
            hasContext_ = true;
        }
        if (response.data.cbBuffer != 0) send(response.data.pvBuffer, response.data.cbBuffer, deadline);
        if (result != SEC_E_OK && result != SEC_I_CONTINUE_NEEDED) fail("TLS server handshake", result);
        consumeCiphertext(inputs[1].BufferType == SECBUFFER_EXTRA ? inputs[1].cbBuffer : 0);
        if (result == SEC_E_OK) {
            check(QueryContextAttributesW(&context_, SECPKG_ATTR_STREAM_SIZES, &sizes_), "Get TLS record sizes");
            if (!(attributes & ASC_RET_CONFIDENTIALITY) || sizes_.cbMaximumMessage == 0
                    || sizes_.cbMaximumMessage > maxCiphertext || sizes_.cbHeader > maxCiphertext || sizes_.cbTrailer > maxCiphertext) {
                throw std::runtime_error("Schannel did not establish a bounded confidential stream");
            }
            established_ = true;
            return;
        }
        if (encrypted_.empty()) receive(deadline);
    }
}

bool SchannelConnection::decrypt(TlsDeadline deadline) {
    for (;;) {
        if (encrypted_.empty()) receive(deadline);
        SecBuffer records[] = {{static_cast<unsigned long>(encrypted_.size()), SECBUFFER_DATA, encrypted_.data()},
            {0, SECBUFFER_EMPTY, nullptr}, {0, SECBUFFER_EMPTY, nullptr}, {0, SECBUFFER_EMPTY, nullptr}};
        SecBufferDesc input{SECBUFFER_VERSION, 4, records};
        const auto result = DecryptMessage(&context_, &input, 0, nullptr);
        if (result == SEC_E_INCOMPLETE_MESSAGE) {
            receive(deadline);
            continue;
        }
        if (result == SEC_I_CONTEXT_EXPIRED) {
            peerClosed_ = true;
            return false;
        }
        check(result, "Decrypt TLS record");
        std::size_t extra = 0;
        plaintext_.clear();
        for (const auto& record : records) {
            if (record.BufferType == SECBUFFER_DATA && record.cbBuffer) {
                const auto* first = static_cast<const std::uint8_t*>(record.pvBuffer);
                plaintext_.assign(first, first + record.cbBuffer);
            } else if (record.BufferType == SECBUFFER_EXTRA) {
                extra = record.cbBuffer;
            }
        }
        consumeCiphertext(extra);
        readOffset_ = 0;
        if (!plaintext_.empty()) return true;
    }
}

std::size_t SchannelConnection::read(std::uint8_t* destination, std::size_t length, TlsDeadline deadline) {
    if (!established_) throw std::logic_error("TLS handshake required before reading");
    if (length == 0 || peerClosed_) return 0;
    if (readOffset_ == plaintext_.size() && !decrypt(deadline)) return 0;
    const auto count = std::min(length, plaintext_.size() - readOffset_);
    std::memcpy(destination, plaintext_.data() + readOffset_, count);
    readOffset_ += count;
    return count;
}

bool SchannelConnection::hasBufferedPlaintext() const {
    return readOffset_ < plaintext_.size();
}

void SchannelConnection::pollSocket() {
    if (!established_ || peerClosed_) return;
    std::array<char, 16 * 1024> buffer{};
    for (;;) {
        fd_set readable{};
        FD_SET(socket_, &readable);
        timeval immediate{0, 0};
        if (select(0, &readable, nullptr, nullptr, &immediate) != 1) return;
        const int count = recv(socket_, buffer.data(), static_cast<int>(buffer.size()), 0);
        if (count == SOCKET_ERROR && WSAGetLastError() == WSAEWOULDBLOCK) continue;
        if (count == SOCKET_ERROR) fail("Poll TLS socket", WSAGetLastError());
        if (count == 0) {
            throw std::runtime_error("TLS peer closed the TCP stream");
        }
        if (encrypted_.size() + static_cast<std::size_t>(count) > maxCiphertext) {
            throw std::runtime_error("Too much pending TLS ciphertext");
        }
        encrypted_.insert(encrypted_.end(), buffer.data(), buffer.data() + count);
    }
}

std::size_t SchannelConnection::tryRead(std::uint8_t* destination, std::size_t length) {
    if (!established_ || peerClosed_ || length == 0) return 0;
    if (readOffset_ == plaintext_.size()) {
        if (!decryptBuffered()) return 0;
        if (plaintext_.empty()) return 0;
    }
    const auto count = std::min(length, plaintext_.size() - readOffset_);
    std::memcpy(destination, plaintext_.data() + readOffset_, count);
    readOffset_ += count;
    return count;
}

bool SchannelConnection::decryptBuffered() {
    while (!encrypted_.empty()) {
        SecBuffer records[] = {{static_cast<unsigned long>(encrypted_.size()), SECBUFFER_DATA, encrypted_.data()},
            {0, SECBUFFER_EMPTY, nullptr}, {0, SECBUFFER_EMPTY, nullptr}, {0, SECBUFFER_EMPTY, nullptr}};
        SecBufferDesc input{SECBUFFER_VERSION, 4, records};
        const auto result = DecryptMessage(&context_, &input, 0, nullptr);
        if (result == SEC_E_INCOMPLETE_MESSAGE) return false;
        if (result == SEC_I_CONTEXT_EXPIRED) {
            peerClosed_ = true;
            return false;
        }
        check(result, "Decrypt buffered TLS record");
        std::size_t extra = 0;
        plaintext_.clear();
        for (const auto& record : records) {
            if (record.BufferType == SECBUFFER_DATA && record.cbBuffer) {
                const auto* first = static_cast<const std::uint8_t*>(record.pvBuffer);
                plaintext_.assign(first, first + record.cbBuffer);
            } else if (record.BufferType == SECBUFFER_EXTRA) {
                extra = record.cbBuffer;
            }
        }
        consumeCiphertext(extra);
        readOffset_ = 0;
        if (!plaintext_.empty()) return true;
    }
    return false;
}

Message TlsMessageReader::read(TlsDeadline deadline) {
    WireHeader wireHeader{};
    std::size_t filled = 0;
    while (filled < wireHeader.size()) {
        const auto count = transport_.read(wireHeader.data() + filled, wireHeader.size() - filled, deadline);
        if (!count) throw std::runtime_error("TLS peer closed before the message header completed");
        filled += count;
    }
    const auto header = decodeHeader(wireHeader);
    Message message{header, std::vector<std::uint8_t>(header.length)};
    filled = 0;
    while (filled < message.payload.size()) {
        const auto count = transport_.read(message.payload.data() + filled, message.payload.size() - filled, deadline);
        if (!count) throw std::runtime_error("TLS peer closed before the message payload completed");
        filled += count;
    }
    validatePayload(message);
    return message;
}

std::optional<Message> TlsMessageReader::tryRead() {
    // A message can span several TLS records, so partial progress is kept between calls.
    if (!partial_) {
        WireHeader wireHeader{};
        std::size_t filled = 0;
        while (filled < wireHeader.size()) {
            const auto count = transport_.tryRead(wireHeader.data() + filled, wireHeader.size() - filled);
            if (!count) return std::nullopt;
            filled += count;
        }
        const auto header = decodeHeader(wireHeader);
        partial_ = Message{header, std::vector<std::uint8_t>(header.length)};
        partialFilled_ = 0;
    }
    while (partialFilled_ < partial_->payload.size()) {
        const auto count = transport_.tryRead(partial_->payload.data() + partialFilled_,
            partial_->payload.size() - partialFilled_);
        if (!count) return std::nullopt;
        partialFilled_ += count;
    }
    const auto message = std::move(*partial_);
    partial_.reset();
    partialFilled_ = 0;
    validatePayload(message);
    return message;
}

void writeMessage(SchannelConnection& transport, const Message& message, TlsDeadline deadline) {
    validatePayload(message);
    const auto header = encodeHeader(message.header);
    transport.write(header.data(), header.size(), deadline);
    if (!message.payload.empty()) transport.write(message.payload.data(), message.payload.size(), deadline);
}

void SchannelConnection::write(const std::uint8_t* source, std::size_t length, TlsDeadline deadline) {
    if (!established_ || peerClosed_) throw std::logic_error("Open TLS stream required before writing");
    while (length) {
        const auto count = static_cast<unsigned long>(std::min<std::size_t>(length, sizes_.cbMaximumMessage));
        std::vector<std::uint8_t> packet(static_cast<std::size_t>(sizes_.cbHeader) + count + sizes_.cbTrailer);
        std::memcpy(packet.data() + sizes_.cbHeader, source, count);
        SecBuffer records[] = {{sizes_.cbHeader, SECBUFFER_STREAM_HEADER, packet.data()},
            {count, SECBUFFER_DATA, packet.data() + sizes_.cbHeader},
            {sizes_.cbTrailer, SECBUFFER_STREAM_TRAILER, packet.data() + sizes_.cbHeader + count},
            {0, SECBUFFER_EMPTY, nullptr}};
        SecBufferDesc output{SECBUFFER_VERSION, 4, records};
        check(EncryptMessage(&context_, 0, &output, 0), "Encrypt TLS record");
        for (size_t index = 0; index < 3; ++index) send(records[index].pvBuffer, records[index].cbBuffer, deadline);
        source += count;
        length -= count;
    }
}
namespace {
std::vector<std::uint8_t> certificateFingerprint(PCCERT_CONTEXT certificate) {
    std::vector<std::uint8_t> digest(32);
    DWORD length = static_cast<DWORD>(digest.size());
    // Crypt32 hashing works where the CNG primitive provider is unavailable to the session.
    if (!CryptHashCertificate(static_cast<HCRYPTPROV_LEGACY>(0), CALG_SHA_256, 0, certificate->pbCertEncoded,
            certificate->cbCertEncoded, digest.data(), &length) || length != digest.size()) {
        fail("Compute certificate fingerprint", GetLastError());
    }
    return digest;
}
} // namespace

ServerCertificate::ServerCertificate(std::wstring_view pfxPath, std::wstring_view password) {
    if (pfxPath.empty() || password.empty()) throw std::invalid_argument("A certificate file and password are required");
    std::ifstream file{std::filesystem::path(pfxPath), std::ios::binary | std::ios::ate};
    if (!file || file.tellg() <= 0 || file.tellg() > 64 * 1024) throw std::invalid_argument("Invalid server certificate file");
    std::vector<BYTE> bytes(static_cast<std::size_t>(file.tellg()));
    file.seekg(0);
    if (!file.read(reinterpret_cast<char*>(bytes.data()), bytes.size())) throw std::runtime_error("Could not read the certificate file");
    const std::wstring passwordCopy(password);
    CRYPT_DATA_BLOB blob{static_cast<DWORD>(bytes.size()), bytes.data()};
    store = PFXImportCertStore(&blob, passwordCopy.c_str(), CRYPT_USER_KEYSET | PKCS12_ALWAYS_CNG_KSP);
    SecureZeroMemory(bytes.data(), bytes.size());
    if (!store) fail("Import server certificate", GetLastError());
    leaf = CertEnumCertificatesInStore(store, nullptr);
    if (!leaf) throw std::runtime_error("The certificate file contains no certificate");
    fingerprint = certificateFingerprint(leaf);
}

ServerCertificate::~ServerCertificate() {
    if (leaf) CertFreeCertificateContext(leaf);
    if (store) CertCloseStore(store, 0);
}
} // namespace extdisplay

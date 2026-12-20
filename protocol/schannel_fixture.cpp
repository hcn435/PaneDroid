#include "../server/src/transport/schannel_server.h"
#include "../server/src/protocol/session.h"

#include <ncrypt.h>
#pragma comment(lib, "ncrypt.lib")
#include <array>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <sstream>
#include <unordered_map>

using namespace std::chrono_literals;
using namespace extdisplay;

namespace {
struct Winsock {
    Winsock() {
        WSADATA data{};
        if (WSAStartup(MAKEWORD(2, 2), &data)) throw std::runtime_error("WSAStartup failed");
    }
    ~Winsock() { WSACleanup(); }
};
struct Socket {
    SOCKET value;
    ~Socket() { if (value != INVALID_SOCKET) closesocket(value); }
};
struct Certificate {
    HCERTSTORE store = nullptr;
    PCCERT_CONTEXT leaf = nullptr;
    explicit Certificate(const wchar_t* path) {
        std::ifstream file(std::filesystem::path(path), std::ios::binary | std::ios::ate);
        if (!file || file.tellg() <= 0 || file.tellg() > 64 * 1024) throw std::runtime_error("Invalid fixture PFX file");
        std::vector<BYTE> bytes(static_cast<std::size_t>(file.tellg()));
        file.seekg(0);
        if (!file.read(reinterpret_cast<char*>(bytes.data()), bytes.size())) throw std::runtime_error("PFX read failed");
        CRYPT_DATA_BLOB blob{static_cast<DWORD>(bytes.size()), bytes.data()};
        store = PFXImportCertStore(&blob, L"extdisplay-fixture", CRYPT_USER_KEYSET | PKCS12_ALWAYS_CNG_KSP);
        SecureZeroMemory(bytes.data(), bytes.size());
        if (!store) throw std::runtime_error("PFX import failed: " + std::to_string(GetLastError()));
        leaf = CertEnumCertificatesInStore(store, nullptr);
        if (!leaf) {
            CertCloseStore(store, 0);
            throw std::runtime_error("No leaf certificate in PFX");
        }
    }
    ~Certificate() {
        HCRYPTPROV_OR_NCRYPT_KEY_HANDLE key = 0;
        DWORD spec = 0;
        BOOL owned = FALSE;
        if (CryptAcquireCertificatePrivateKey(leaf, CRYPT_ACQUIRE_ONLY_NCRYPT_KEY_FLAG | CRYPT_ACQUIRE_SILENT_FLAG,
                nullptr, &key, &spec, &owned)) {
            if (owned && spec == CERT_NCRYPT_KEY_SPEC && NCryptDeleteKey(key, 0) != ERROR_SUCCESS) {
                NCryptFreeObject(key);
                std::cerr << "Fixture signing-key cleanup failed\n";
            }
        }
        CertFreeCertificateContext(leaf);
        CertCloseStore(store, 0);
    }
};

std::unordered_map<std::string, Message> loadFixtures(const wchar_t* path) {
    std::ifstream file{std::filesystem::path(path)};
    if (!file) throw std::runtime_error("Could not open fixtures");
    std::unordered_map<std::string, Message> frames;
    std::string line;
    while (std::getline(file, line)) {
        if (line.empty() || line.front() == '#') continue;
        std::istringstream parts(line);
        std::string name, type, hex, bytes;
        std::getline(parts, name, '\t');
        std::getline(parts, type, '\t');
        if (type != "valid") continue;
        while (parts >> hex) bytes.push_back(static_cast<char>(std::stoul(hex, nullptr, 16)));
        std::istringstream message(bytes);
        frames.emplace(name, readMessage(message).value());
    }
    return frames;
}

void readExact(SchannelConnection& transport, std::uint8_t* data, std::size_t size, TlsDeadline deadline) {
    while (size) {
        const auto count = transport.read(data, size, deadline);
        if (!count) throw WireError("TLS peer closed before the message completed");
        data += count;
        size -= count;
    }
}

Message receive(SchannelConnection& transport, TlsDeadline deadline) {
    WireHeader wireHeader{};
    readExact(transport, wireHeader.data(), wireHeader.size(), deadline);
    const auto header = decodeHeader(wireHeader);
    Message message{header, std::vector<std::uint8_t>(header.length)};
    readExact(transport, message.payload.data(), message.payload.size(), deadline);
    validatePayload(message);
    return message;
}

void send(SchannelConnection& transport, const Message& message, TlsDeadline deadline) {
    const auto header = encodeHeader(message.header);
    transport.write(header.data(), header.size(), deadline);
    transport.write(message.payload.data(), message.payload.size(), deadline);
}

Socket acceptPeer(SOCKET listener) {
    fd_set readable{};
    FD_SET(listener, &readable);
    timeval timeout{10, 0};
    if (select(0, &readable, nullptr, nullptr, &timeout) != 1) throw std::runtime_error("TLS accept timed out");
    Socket peer{accept(listener, nullptr, nullptr)};
    if (peer.value == INVALID_SOCKET) throw std::runtime_error("Accept failed");
    const auto value = peer.value;
    peer.value = INVALID_SOCKET;
    return Socket{value};
}
} // namespace

int wmain(int argc, wchar_t** argv) {
    if (argc != 3) return 2;
    try {
        Winsock winsock;
        Certificate certificate(argv[1]);
        SchannelCredentials credentials(certificate.leaf);
        const auto fixtures = loadFixtures(argv[2]);
        Socket listener{socket(AF_INET, SOCK_STREAM, IPPROTO_TCP)};
        if (listener.value == INVALID_SOCKET) throw std::runtime_error("Listen socket creation failed");
        sockaddr_in endpoint{};
        endpoint.sin_family = AF_INET;
        endpoint.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
        int size = sizeof(endpoint);
        if (bind(listener.value, reinterpret_cast<sockaddr*>(&endpoint), size) || listen(listener.value, 2)
                || getsockname(listener.value, reinterpret_cast<sockaddr*>(&endpoint), &size)) {
            throw std::runtime_error("Loopback listener initialization failed");
        }
        std::cout << "PORT " << ntohs(endpoint.sin_port) << std::endl;
        {
            auto peer = acceptPeer(listener.value);
            SchannelConnection tls(peer.value, credentials);
            try { tls.handshake(std::chrono::steady_clock::now() + 5s); }
            catch (const std::exception& failure) { std::cout << "Certificate-rejection connection closed: " << failure.what() << '\n'; }
        }
        auto peer = acceptPeer(listener.value);
        SchannelConnection tls(peer.value, credentials);
        const auto deadline = std::chrono::steady_clock::now() + 8s;
        tls.handshake(deadline);
        Session session;
        const auto hello = receive(tls, deadline);
        session.accept(Peer::phone, hello);
        if (hello.payload != fixtures.at("hello").payload) throw WireError("Unexpected fixture HELLO");
        const auto& ack = fixtures.at("hello_ack");
        session.accept(Peer::pc, ack);
        send(tls, ack, deadline);
        session.accept(Peer::phone, receive(tls, deadline));
        const auto& idr = fixtures.at("video_idr");
        session.accept(Peer::pc, idr);
        send(tls, idr, deadline);
        std::cout << "PASS native Windows Schannel fixture" << std::endl;
        return 0;
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}

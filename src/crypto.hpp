#pragma once
#include <array>
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace crypto {

static constexpr size_t keySize = 32;
static constexpr size_t nonceSize = 12;
static constexpr size_t tagSize = 16;
static constexpr size_t pubKeySize = 64;
static constexpr size_t maxFramePayload = 65535;

bool randomBytes(uint8_t* out, size_t len);
std::string randomHexId();
std::string generateRoomKey();
bool validRoomKey(const std::string& key);
std::string maskRoomKey(const std::string& key);

bool constantTimeEqual(const uint8_t* a, const uint8_t* b, size_t len);
void secureZero(void* ptr, size_t len);

template <size_t N> struct SecretBytes {
    std::array<uint8_t, N> bytes{};
    SecretBytes() = default;
    ~SecretBytes() { secureZero(bytes.data(), bytes.size()); }
    SecretBytes(const SecretBytes& other) = default;
    SecretBytes& operator=(const SecretBytes& other) {
        if (this != &other)
            bytes = other.bytes;
        return *this;
    }
    SecretBytes(SecretBytes&& other) noexcept : bytes(other.bytes) {
        secureZero(other.bytes.data(), other.bytes.size());
    }
    SecretBytes& operator=(SecretBytes&& other) noexcept {
        if (this != &other) {
            bytes = other.bytes;
            secureZero(other.bytes.data(), other.bytes.size());
        }
        return *this;
    }
    void clear() { secureZero(bytes.data(), bytes.size()); }
    uint8_t* data() { return bytes.data(); }
    const uint8_t* data() const { return bytes.data(); }
    constexpr size_t size() const { return N; }
};

bool deriveRoomPsk(const std::string& passphrase, uint8_t outPsk[keySize]);
bool sha256(const uint8_t* data, size_t len, uint8_t out[keySize]);
bool hmacSha256(const uint8_t* key, size_t keyLen, const uint8_t* data, size_t dataLen,
                uint8_t out[keySize]);
bool hkdfSha256(const uint8_t* salt, size_t saltLen, const uint8_t* ikm, size_t ikmLen, const uint8_t* info,
                size_t infoLen, uint8_t* out, size_t outLen);

class EcdhP256 {
    void* alg = nullptr;
    void* key = nullptr;

  public:
    std::array<uint8_t, pubKeySize> publicKey{};
    EcdhP256() = default;
    ~EcdhP256();
    EcdhP256(const EcdhP256&) = delete;
    EcdhP256& operator=(const EcdhP256&) = delete;
    bool generate();
    bool agree(const uint8_t peerPublic[pubKeySize], uint8_t outSecret[keySize]) const;
};

class Aes256Gcm {
    void* alg = nullptr;
    void* key = nullptr;

  public:
    Aes256Gcm() = default;
    ~Aes256Gcm();
    Aes256Gcm(const Aes256Gcm&) = delete;
    Aes256Gcm& operator=(const Aes256Gcm&) = delete;
    bool init(const uint8_t keyBytes[keySize]);
    bool encrypt(const uint8_t nonce[nonceSize], const uint8_t* aad, size_t aadLen, const uint8_t* plain,
                 size_t plainLen, uint8_t* cipherOut, uint8_t tagOut[tagSize]) const;
    bool decrypt(const uint8_t nonce[nonceSize], const uint8_t* aad, size_t aadLen, const uint8_t* cipher,
                 size_t cipherLen, const uint8_t tag[tagSize], uint8_t* plainOut) const;
};

enum class RecvStatus { Ok, Timeout, Closed };

// Authenticated and encrypted framing channel (SCL2: Ephemeral ECDH P-256 + PSK + AES-256-GCM).
class SecureChannel {
    uintptr_t sock = ~uintptr_t(0);
    Aes256Gcm txCipher, rxCipher;
    SecretBytes<4> txIvSalt, rxIvSalt;
    uint64_t txSeq = 0, rxSeq = 0;
    bool ready = false;

  public:
    SecureChannel() = default;
    ~SecureChannel() { reset(); }
    SecureChannel(const SecureChannel&) = delete;
    SecureChannel& operator=(const SecureChannel&) = delete;

    void reset();
    bool handshakeAsClient(uintptr_t connectedSock, const uint8_t roomPsk[keySize], int timeoutMs = 1500);
    bool handshakeAsServer(uintptr_t acceptedSock, const uint8_t roomPsk[keySize], int timeoutMs = 1500);
    bool sendFrame(uint8_t msgType, const uint8_t* payload, size_t len, int timeoutMs = 500);
    RecvStatus recvFrame(uint8_t& msgType, std::vector<uint8_t>& payload, int timeoutMs = 50);
};

} // namespace crypto

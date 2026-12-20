#include "sockets.hpp"
#ifdef _WIN32
#include <bcrypt.h>
#else
#include <openssl/evp.h>
#include <openssl/rand.h>
#include <openssl/hmac.h>
#include <openssl/core_names.h>
#include <memory>
#endif

#include "crypto.hpp"
#include <algorithm>
#include <chrono>
#include <cstring>

#if defined(_WIN32) && !defined(BCRYPT_SUCCESS)
#define BCRYPT_SUCCESS(Status) (((NTSTATUS)(Status)) >= 0)
#endif

namespace crypto {
namespace {

constexpr uint8_t protoMagic[4] = {'S', 'C', 'L', '2'};
constexpr uint8_t protoVersion = 0x02;
constexpr size_t helloSize = 4 + 1 + 32 + pubKeySize + keySize; // 133 bytes
constexpr uint64_t pbkdf2Iterations = 100000;
constexpr char pbkdf2Salt[] = "SignalCultLink-v2-RoomPSK-2026";
constexpr char keyAlphabet[] = "ABCDEFGHJKLMNPQRSTUVWXYZ23456789"; // 32 unambiguous symbols

void writeBe32(uint8_t* out, uint32_t v) {
    out[0] = uint8_t((v >> 24) & 0xff);
    out[1] = uint8_t((v >> 16) & 0xff);
    out[2] = uint8_t((v >> 8) & 0xff);
    out[3] = uint8_t(v & 0xff);
}

uint32_t readBe32(const uint8_t* in) {
    return (uint32_t(in[0]) << 24) | (uint32_t(in[1]) << 16) | (uint32_t(in[2]) << 8) | uint32_t(in[3]);
}

void writeBe64(uint8_t* out, uint64_t v) {
    for (int i = 7; i >= 0; --i) {
        out[i] = uint8_t(v & 0xff);
        v >>= 8;
    }
}

bool sendAllWithTimeout(SOCKET s, const uint8_t* data, size_t len, int timeoutMs) {
    auto deadline = std::chrono::steady_clock::now() + std::chrono::milliseconds(timeoutMs);
    size_t sent = 0;
    while (sent < len) {
        auto now = std::chrono::steady_clock::now();
        if (now >= deadline)
            return false;
        auto remUs = std::chrono::duration_cast<std::chrono::microseconds>(deadline - now).count();
        timeval tv{};
        tv.tv_sec = long(remUs / 1000000);
        tv.tv_usec = long(remUs % 1000000);
        fd_set wfds;
        FD_ZERO(&wfds);
        FD_SET(s, &wfds);
        int r = select(int(s) + 1, nullptr, &wfds, nullptr, &tv);
        if (r <= 0)
            return false;
        int chunk = int(std::min<size_t>(len - sent, 65536));
        int n = send(s, reinterpret_cast<const char*>(data + sent), chunk, sendFlags);
        if (n <= 0) {
            int err = WSAGetLastError();
            if (err == WSAEWOULDBLOCK)
                continue;
            return false;
        }
        sent += size_t(n);
    }
    return true;
}

// Waits up to initialTimeoutMs for the first byte; once any byte arrives, finishes within bodyTimeoutMs.
RecvStatus recvExactWithTimeout(SOCKET s, uint8_t* out, size_t len, int initialTimeoutMs, int bodyTimeoutMs) {
    size_t got = 0;
    auto deadline = std::chrono::steady_clock::now() + std::chrono::milliseconds(initialTimeoutMs);
    while (got < len) {
        auto now = std::chrono::steady_clock::now();
        if (now >= deadline)
            return got == 0 ? RecvStatus::Timeout : RecvStatus::Closed;
        auto remUs = std::chrono::duration_cast<std::chrono::microseconds>(deadline - now).count();
        timeval tv{};
        tv.tv_sec = long(remUs / 1000000);
        tv.tv_usec = long(remUs % 1000000);
        fd_set rfds;
        FD_ZERO(&rfds);
        FD_SET(s, &rfds);
        int r = select(int(s) + 1, &rfds, nullptr, nullptr, &tv);
        if (r == 0)
            return got == 0 ? RecvStatus::Timeout : RecvStatus::Closed;
        if (r < 0)
            return RecvStatus::Closed;
        int chunk = int(std::min<size_t>(len - got, 65536));
        int n = recv(s, reinterpret_cast<char*>(out + got), chunk, 0);
        if (n == 0)
            return RecvStatus::Closed;
        if (n < 0) {
            int err = WSAGetLastError();
            if (err == WSAEWOULDBLOCK)
                continue;
            return RecvStatus::Closed;
        }
        if (got == 0)
            deadline = std::chrono::steady_clock::now() + std::chrono::milliseconds(bodyTimeoutMs);
        got += size_t(n);
    }
    return RecvStatus::Ok;
}

bool computeTranscript(const uint8_t clientNonce[32], const uint8_t clientPub[pubKeySize],
                       const uint8_t serverNonce[32], const uint8_t serverPub[pubKeySize],
                       uint8_t outTh[keySize]) {
    uint8_t buf[7 + 32 + pubKeySize + 32 + pubKeySize];
    memcpy(buf, "SCL2-TH", 7);
    memcpy(buf + 7, clientNonce, 32);
    memcpy(buf + 39, clientPub, pubKeySize);
    memcpy(buf + 103, serverNonce, 32);
    memcpy(buf + 135, serverPub, pubKeySize);
    bool ok = sha256(buf, sizeof(buf), outTh);
    secureZero(buf, sizeof(buf));
    return ok;
}

bool computeLabelMac(const uint8_t key[keySize], const char* label, size_t labelLen, const uint8_t* a,
                     size_t aLen, const uint8_t* b, size_t bLen, uint8_t out[keySize]) {
    std::vector<uint8_t> msg(labelLen + aLen + bLen);
    memcpy(msg.data(), label, labelLen);
    if (aLen)
        memcpy(msg.data() + labelLen, a, aLen);
    if (bLen)
        memcpy(msg.data() + labelLen + aLen, b, bLen);
    bool ok = hmacSha256(key, keySize, msg.data(), msg.size(), out);
    secureZero(msg.data(), msg.size());
    return ok;
}

struct SessionMaterial {
    SecretBytes<keySize> c2sKey, s2cKey;
    SecretBytes<4> c2sSalt, s2cSalt;
    SecretBytes<keySize> serverAuthMac, clientAuthMac;
};

bool deriveSessionMaterial(const uint8_t roomPsk[keySize], const uint8_t ecdhSecret[keySize],
                           const uint8_t th[keySize], SessionMaterial& out) {
    uint8_t infoMk[7 + keySize];
    memcpy(infoMk, "SCL2-MK", 7);
    memcpy(infoMk + 7, th, keySize);
    SecretBytes<keySize> mk;
    if (!hkdfSha256(roomPsk, keySize, ecdhSecret, keySize, infoMk, sizeof(infoMk), mk.data(), mk.size()))
        return false;

    uint8_t infoKeys[9 + keySize];
    memcpy(infoKeys, "SCL2-KEYS", 9);
    memcpy(infoKeys + 9, th, keySize);
    SecretBytes<keySize + keySize + 4 + 4> block;
    if (!hkdfSha256(nullptr, 0, mk.data(), mk.size(), infoKeys, sizeof(infoKeys), block.data(), block.size()))
        return false;

    memcpy(out.c2sKey.data(), block.data(), keySize);
    memcpy(out.s2cKey.data(), block.data() + keySize, keySize);
    memcpy(out.c2sSalt.data(), block.data() + 2 * keySize, 4);
    memcpy(out.s2cSalt.data(), block.data() + 2 * keySize + 4, 4);

    if (!computeLabelMac(mk.data(), "SCL2-S2", 7, th, keySize, nullptr, 0, out.serverAuthMac.data()))
        return false;
    if (!computeLabelMac(mk.data(), "SCL2-C3", 7, th, keySize, nullptr, 0, out.clientAuthMac.data()))
        return false;
    return true;
}

void buildNonce(const uint8_t salt[4], uint64_t seq, uint8_t out[nonceSize]) {
    memcpy(out, salt, 4);
    writeBe64(out + 4, seq);
}

void buildAad(uint64_t seq, uint32_t plainLen, uint8_t out[12]) {
    writeBe64(out, seq);
    writeBe32(out + 8, plainLen);
}

} // namespace

bool randomBytes(uint8_t* out, size_t len) {
    if (len == 0)
        return true;
#ifdef _WIN32
    return BCRYPT_SUCCESS(BCryptGenRandom(nullptr, out, ULONG(len), BCRYPT_USE_SYSTEM_PREFERRED_RNG));
#else
    return len <= INT_MAX && RAND_bytes(out, int(len)) == 1;
#endif
}

std::string randomHexId() {
    uint8_t raw[16]{};
    if (!randomBytes(raw, sizeof(raw)))
        return {};
    std::string id;
    id.reserve(32);
    static constexpr char hex[] = "0123456789abcdef";
    for (uint8_t b : raw) {
        id += hex[b >> 4];
        id += hex[b & 0xf];
    }
    return id;
}

std::string generateRoomKey() {
    uint8_t raw[20]{};
    if (!randomBytes(raw, sizeof(raw)))
        return {};
    std::string key;
    key.reserve(23);
    for (int i = 0; i < 20; ++i) {
        if (i && (i % 5) == 0)
            key += '-';
        key += keyAlphabet[raw[i] & 31];
    }
    secureZero(raw, sizeof(raw));
    return key;
}

bool validRoomKey(const std::string& key) {
    if (key.size() < 8 || key.size() > 128)
        return false;
    for (unsigned char c : key)
        if (c < 0x20 || c == 0x7f)
            return false;
    return true;
}

std::string maskRoomKey(const std::string& key) {
    if (key.empty())
        return "(none)";
    return "••••••••";
}

bool constantTimeEqual(const uint8_t* a, const uint8_t* b, size_t len) {
    volatile uint8_t diff = 0;
    for (size_t i = 0; i < len; ++i)
        diff = uint8_t(diff | (a[i] ^ b[i]));
    return diff == 0;
}

void secureZero(void* ptr, size_t len) {
    if (ptr && len)
#ifdef _WIN32
        SecureZeroMemory(ptr, len);
#else
        OPENSSL_cleanse(ptr, len);
#endif
}

bool deriveRoomPsk(const std::string& passphrase, uint8_t outPsk[keySize]) {
    if (!validRoomKey(passphrase))
        return false;
#ifdef _WIN32
    BCRYPT_ALG_HANDLE alg = nullptr;
    if (!BCRYPT_SUCCESS(BCryptOpenAlgorithmProvider(&alg, BCRYPT_SHA256_ALGORITHM, nullptr,
                                                    BCRYPT_ALG_HANDLE_HMAC_FLAG)))
        return false;
    NTSTATUS st = BCryptDeriveKeyPBKDF2(
        alg, const_cast<PUCHAR>(reinterpret_cast<const uint8_t*>(passphrase.data())),
        ULONG(passphrase.size()),
        const_cast<PUCHAR>(reinterpret_cast<const uint8_t*>(pbkdf2Salt)), ULONG(sizeof(pbkdf2Salt) - 1),
        pbkdf2Iterations, outPsk, keySize, 0);
    BCryptCloseAlgorithmProvider(alg, 0);
    return BCRYPT_SUCCESS(st);
#else
    return PKCS5_PBKDF2_HMAC(passphrase.data(), int(passphrase.size()),
                             reinterpret_cast<const unsigned char*>(pbkdf2Salt), sizeof(pbkdf2Salt) - 1,
                             pbkdf2Iterations, EVP_sha256(), keySize, outPsk) == 1;
#endif
}

bool sha256(const uint8_t* data, size_t len, uint8_t out[keySize]) {
#ifdef _WIN32
    BCRYPT_ALG_HANDLE alg = nullptr;
    if (!BCRYPT_SUCCESS(BCryptOpenAlgorithmProvider(&alg, BCRYPT_SHA256_ALGORITHM, nullptr, 0)))
        return false;
    BCRYPT_HASH_HANDLE hash = nullptr;
    bool ok = BCRYPT_SUCCESS(BCryptCreateHash(alg, &hash, nullptr, 0, nullptr, 0, 0)) &&
              (len == 0 || BCRYPT_SUCCESS(BCryptHashData(hash, const_cast<PUCHAR>(data), ULONG(len), 0))) &&
              BCRYPT_SUCCESS(BCryptFinishHash(hash, out, keySize, 0));
    if (hash)
        BCryptDestroyHash(hash);
    BCryptCloseAlgorithmProvider(alg, 0);
    return ok;
#else
    return EVP_Digest(data, len, out, nullptr, EVP_sha256(), nullptr) == 1;
#endif
}

bool hmacSha256(const uint8_t* key, size_t keyLen, const uint8_t* data, size_t dataLen,
                uint8_t out[keySize]) {
#ifdef _WIN32
    BCRYPT_ALG_HANDLE alg = nullptr;
    if (!BCRYPT_SUCCESS(BCryptOpenAlgorithmProvider(&alg, BCRYPT_SHA256_ALGORITHM, nullptr,
                                                    BCRYPT_ALG_HANDLE_HMAC_FLAG)))
        return false;
    BCRYPT_HASH_HANDLE hash = nullptr;
    bool ok =
        BCRYPT_SUCCESS(BCryptCreateHash(alg, &hash, nullptr, 0, const_cast<PUCHAR>(key), ULONG(keyLen), 0)) &&
        (dataLen == 0 || BCRYPT_SUCCESS(BCryptHashData(hash, const_cast<PUCHAR>(data), ULONG(dataLen), 0))) &&
        BCRYPT_SUCCESS(BCryptFinishHash(hash, out, keySize, 0));
    if (hash)
        BCryptDestroyHash(hash);
    BCryptCloseAlgorithmProvider(alg, 0);
    return ok;
#else
    return keyLen <= INT_MAX && HMAC(EVP_sha256(), key, int(keyLen), data, dataLen, out, nullptr);
#endif
}

bool hkdfSha256(const uint8_t* salt, size_t saltLen, const uint8_t* ikm, size_t ikmLen, const uint8_t* info,
                size_t infoLen, uint8_t* out, size_t outLen) {
    if (outLen == 0 || outLen > 255 * keySize)
        return false;
    uint8_t zeroSalt[keySize]{};
    const uint8_t* s = (salt && saltLen) ? salt : zeroSalt;
    size_t sLen = (salt && saltLen) ? saltLen : keySize;

    SecretBytes<keySize> prk;
    if (!hmacSha256(s, sLen, ikm, ikmLen, prk.data()))
        return false;

    SecretBytes<keySize> prev;
    size_t prevLen = 0;
    size_t pos = 0;
    uint8_t counter = 1;
    std::vector<uint8_t> buf;
    buf.reserve(keySize + infoLen + 1);
    while (pos < outLen) {
        buf.clear();
        if (prevLen)
            buf.insert(buf.end(), prev.data(), prev.data() + prevLen);
        if (info && infoLen)
            buf.insert(buf.end(), info, info + infoLen);
        buf.push_back(counter++);
        if (!hmacSha256(prk.data(), prk.size(), buf.data(), buf.size(), prev.data())) {
            secureZero(buf.data(), buf.size());
            return false;
        }
        prevLen = keySize;
        size_t take = std::min<size_t>(keySize, outLen - pos);
        memcpy(out + pos, prev.data(), take);
        pos += take;
    }
    secureZero(buf.data(), buf.size());
    return true;
}

#ifdef _WIN32
EcdhP256::~EcdhP256() {
    if (key)
        BCryptDestroyKey(static_cast<BCRYPT_KEY_HANDLE>(key));
    if (alg)
        BCryptCloseAlgorithmProvider(static_cast<BCRYPT_ALG_HANDLE>(alg), 0);
    secureZero(publicKey.data(), publicKey.size());
}

bool EcdhP256::generate() {
    if (key) {
        BCryptDestroyKey(static_cast<BCRYPT_KEY_HANDLE>(key));
        key = nullptr;
    }
    if (!alg) {
        BCRYPT_ALG_HANDLE hAlg = nullptr;
        if (!BCRYPT_SUCCESS(BCryptOpenAlgorithmProvider(&hAlg, BCRYPT_ECDH_P256_ALGORITHM, nullptr, 0)))
            return false;
        alg = hAlg;
    }
    BCRYPT_KEY_HANDLE hKey = nullptr;
    if (!BCRYPT_SUCCESS(BCryptGenerateKeyPair(static_cast<BCRYPT_ALG_HANDLE>(alg), &hKey, 256, 0)) ||
        !BCRYPT_SUCCESS(BCryptFinalizeKeyPair(hKey, 0))) {
        if (hKey)
            BCryptDestroyKey(hKey);
        return false;
    }
    uint8_t blob[sizeof(BCRYPT_ECCKEY_BLOB) + pubKeySize]{};
    ULONG exported = 0;
    if (!BCRYPT_SUCCESS(
            BCryptExportKey(hKey, nullptr, BCRYPT_ECCPUBLIC_BLOB, blob, sizeof(blob), &exported, 0)) ||
        exported != sizeof(blob)) {
        BCryptDestroyKey(hKey);
        return false;
    }
    auto* hdr = reinterpret_cast<const BCRYPT_ECCKEY_BLOB*>(blob);
    if (hdr->dwMagic != BCRYPT_ECDH_PUBLIC_P256_MAGIC || hdr->cbKey != 32) {
        BCryptDestroyKey(hKey);
        return false;
    }
    memcpy(publicKey.data(), blob + sizeof(BCRYPT_ECCKEY_BLOB), pubKeySize);
    key = hKey;
    return true;
}

bool EcdhP256::agree(const uint8_t peerPublic[pubKeySize], uint8_t outSecret[keySize]) const {
    if (!alg || !key)
        return false;
    uint8_t blob[sizeof(BCRYPT_ECCKEY_BLOB) + pubKeySize]{};
    auto* hdr = reinterpret_cast<BCRYPT_ECCKEY_BLOB*>(blob);
    hdr->dwMagic = BCRYPT_ECDH_PUBLIC_P256_MAGIC;
    hdr->cbKey = 32;
    memcpy(blob + sizeof(BCRYPT_ECCKEY_BLOB), peerPublic, pubKeySize);

    BCRYPT_KEY_HANDLE peerKey = nullptr;
    if (!BCRYPT_SUCCESS(BCryptImportKeyPair(static_cast<BCRYPT_ALG_HANDLE>(alg), nullptr,
                                            BCRYPT_ECCPUBLIC_BLOB, &peerKey, blob, sizeof(blob), 0)))
        return false;

    BCRYPT_SECRET_HANDLE secret = nullptr;
    bool ok = false;
    if (BCRYPT_SUCCESS(BCryptSecretAgreement(static_cast<BCRYPT_KEY_HANDLE>(key), peerKey, &secret, 0))) {
        wchar_t sha256Name[] = L"SHA256";
        BCryptBuffer kdfBuf{};
        kdfBuf.BufferType = KDF_HASH_ALGORITHM;
        kdfBuf.cbBuffer = ULONG(sizeof(sha256Name));
        kdfBuf.pvBuffer = sha256Name;
        BCryptBufferDesc params{};
        params.ulVersion = BCRYPTBUFFER_VERSION;
        params.cBuffers = 1;
        params.pBuffers = &kdfBuf;
        ULONG derived = 0;
        ok = BCRYPT_SUCCESS(BCryptDeriveKey(secret, BCRYPT_KDF_HASH, &params, outSecret, keySize, &derived,
                                            0)) &&
             derived == keySize;
        BCryptDestroySecret(secret);
    }
    BCryptDestroyKey(peerKey);
    return ok;
}

Aes256Gcm::~Aes256Gcm() {
    if (key)
        BCryptDestroyKey(static_cast<BCRYPT_KEY_HANDLE>(key));
    if (alg)
        BCryptCloseAlgorithmProvider(static_cast<BCRYPT_ALG_HANDLE>(alg), 0);
}

bool Aes256Gcm::init(const uint8_t keyBytes[keySize]) {
    if (key) {
        BCryptDestroyKey(static_cast<BCRYPT_KEY_HANDLE>(key));
        key = nullptr;
    }
    if (!alg) {
        BCRYPT_ALG_HANDLE hAlg = nullptr;
        if (!BCRYPT_SUCCESS(BCryptOpenAlgorithmProvider(&hAlg, BCRYPT_AES_ALGORITHM, nullptr, 0)))
            return false;
        if (!BCRYPT_SUCCESS(BCryptSetProperty(
                hAlg, BCRYPT_CHAINING_MODE,
                const_cast<PUCHAR>(reinterpret_cast<const uint8_t*>(BCRYPT_CHAIN_MODE_GCM)),
                ULONG(sizeof(BCRYPT_CHAIN_MODE_GCM)), 0))) {
            BCryptCloseAlgorithmProvider(hAlg, 0);
            return false;
        }
        alg = hAlg;
    }
    BCRYPT_KEY_HANDLE hKey = nullptr;
    if (!BCRYPT_SUCCESS(BCryptGenerateSymmetricKey(static_cast<BCRYPT_ALG_HANDLE>(alg), &hKey, nullptr, 0,
                                                   const_cast<PUCHAR>(keyBytes), keySize, 0)))
        return false;
    key = hKey;
    return true;
}

bool Aes256Gcm::encrypt(const uint8_t nonce[nonceSize], const uint8_t* aad, size_t aadLen,
                        const uint8_t* plain, size_t plainLen, uint8_t* cipherOut,
                        uint8_t tagOut[tagSize]) const {
    if (!key || plainLen == 0)
        return false;
    BCRYPT_AUTHENTICATED_CIPHER_MODE_INFO info;
    BCRYPT_INIT_AUTH_MODE_INFO(info);
    info.pbNonce = const_cast<PUCHAR>(nonce);
    info.cbNonce = nonceSize;
    info.pbAuthData = const_cast<PUCHAR>(aad);
    info.cbAuthData = ULONG(aadLen);
    info.pbTag = tagOut;
    info.cbTag = tagSize;
    ULONG outLen = 0;
    NTSTATUS st = BCryptEncrypt(static_cast<BCRYPT_KEY_HANDLE>(key), const_cast<PUCHAR>(plain),
                                ULONG(plainLen), &info, nullptr, 0, cipherOut, ULONG(plainLen), &outLen, 0);
    return BCRYPT_SUCCESS(st) && outLen == plainLen;
}

bool Aes256Gcm::decrypt(const uint8_t nonce[nonceSize], const uint8_t* aad, size_t aadLen,
                        const uint8_t* cipher, size_t cipherLen, const uint8_t tag[tagSize],
                        uint8_t* plainOut) const {
    if (!key || cipherLen == 0)
        return false;
    BCRYPT_AUTHENTICATED_CIPHER_MODE_INFO info;
    BCRYPT_INIT_AUTH_MODE_INFO(info);
    info.pbNonce = const_cast<PUCHAR>(nonce);
    info.cbNonce = nonceSize;
    info.pbAuthData = const_cast<PUCHAR>(aad);
    info.cbAuthData = ULONG(aadLen);
    info.pbTag = const_cast<PUCHAR>(tag);
    info.cbTag = tagSize;
    ULONG outLen = 0;
    NTSTATUS st = BCryptDecrypt(static_cast<BCRYPT_KEY_HANDLE>(key), const_cast<PUCHAR>(cipher),
                                ULONG(cipherLen), &info, nullptr, 0, plainOut, ULONG(cipherLen), &outLen, 0);
    if (!BCRYPT_SUCCESS(st) || outLen != cipherLen) {
        secureZero(plainOut, cipherLen);
        return false;
    }
    return true;
}
#else
// OpenSSL 3 uses SEC1 uncompressed points. SCL2 transmits only X and Y.
using Pkey = std::unique_ptr<EVP_PKEY, decltype(&EVP_PKEY_free)>;
using Pctx = std::unique_ptr<EVP_PKEY_CTX, decltype(&EVP_PKEY_CTX_free)>;

EcdhP256::~EcdhP256() {
    EVP_PKEY_free(static_cast<EVP_PKEY*>(key));
}

bool EcdhP256::generate() {
    EVP_PKEY_free(static_cast<EVP_PKEY*>(key));
    key = nullptr;
    Pkey pair(EVP_PKEY_Q_keygen(nullptr, nullptr, "EC", "prime256v1"), EVP_PKEY_free);
    unsigned char point[1 + pubKeySize];
    size_t size = 0;
    if (!pair || !EVP_PKEY_get_octet_string_param(pair.get(), OSSL_PKEY_PARAM_ENCODED_PUBLIC_KEY, point,
                                                   sizeof(point), &size) || size != sizeof(point) || point[0] != 4)
        return false;
    memcpy(publicKey.data(), point + 1, pubKeySize);
    key = pair.release();
    return true;
}

bool EcdhP256::agree(const uint8_t peerPublic[pubKeySize], uint8_t outSecret[keySize]) const {
    if (!key) return false;
    unsigned char point[1 + pubKeySize]{4};
    memcpy(point + 1, peerPublic, pubKeySize);
    char group[] = "prime256v1";
    OSSL_PARAM params[] = {
        OSSL_PARAM_construct_utf8_string(OSSL_PKEY_PARAM_GROUP_NAME, group, 0),
        OSSL_PARAM_construct_octet_string(OSSL_PKEY_PARAM_PUB_KEY, point, sizeof(point)),
        OSSL_PARAM_construct_end()
    };
    Pctx importer(EVP_PKEY_CTX_new_from_name(nullptr, "EC", nullptr), EVP_PKEY_CTX_free);
    EVP_PKEY* raw = nullptr;
    if (!importer || EVP_PKEY_fromdata_init(importer.get()) <= 0 ||
        EVP_PKEY_fromdata(importer.get(), &raw, EVP_PKEY_PUBLIC_KEY, params) <= 0) return false;
    Pkey peer(raw, EVP_PKEY_free);
    Pctx ctx(EVP_PKEY_CTX_new(static_cast<EVP_PKEY*>(key), nullptr), EVP_PKEY_CTX_free);
    SecretBytes<keySize> shared;
    size_t size = shared.size();
    // Match CNG BCRYPT_KDF_HASH with SHA-256.
    return ctx && EVP_PKEY_derive_init(ctx.get()) > 0 && EVP_PKEY_derive_set_peer(ctx.get(), peer.get()) > 0 &&
           EVP_PKEY_derive(ctx.get(), shared.data(), &size) > 0 && size == shared.size() &&
           sha256(shared.data(), size, outSecret);
}

Aes256Gcm::~Aes256Gcm() {
    delete static_cast<SecretBytes<keySize>*>(key);
}

bool Aes256Gcm::init(const uint8_t keyBytes[keySize]) {
    if (!key) key = new SecretBytes<keySize>();
    memcpy(static_cast<SecretBytes<keySize>*>(key)->data(), keyBytes, keySize);
    return true;
}

static bool gcm(void* key, bool encrypt, const uint8_t* nonce, const uint8_t* aad, size_t aadLen,
                const uint8_t* input, size_t len, uint8_t* output, uint8_t* tag) {
    if (!key || !len || len > INT_MAX || aadLen > INT_MAX) return false;
    std::unique_ptr<EVP_CIPHER_CTX, decltype(&EVP_CIPHER_CTX_free)> ctx(EVP_CIPHER_CTX_new(), EVP_CIPHER_CTX_free);
    auto* c = ctx.get();
    auto* bytes = static_cast<SecretBytes<keySize>*>(key)->data();
    int n = 0;
    uint8_t tail[EVP_MAX_BLOCK_LENGTH];
    return c && EVP_CipherInit_ex(c, EVP_aes_256_gcm(), nullptr, bytes, nonce, encrypt) == 1 &&
           EVP_CipherUpdate(c, nullptr, &n, aad, int(aadLen)) == 1 &&
           EVP_CipherUpdate(c, output, &n, input, int(len)) == 1 && n == int(len) &&
           (encrypt || EVP_CIPHER_CTX_ctrl(c, EVP_CTRL_GCM_SET_TAG, tagSize, tag) == 1) &&
           EVP_CipherFinal_ex(c, tail, &n) == 1 && n == 0 &&
           (!encrypt || EVP_CIPHER_CTX_ctrl(c, EVP_CTRL_GCM_GET_TAG, tagSize, tag) == 1);
}

bool Aes256Gcm::encrypt(const uint8_t* nonce, const uint8_t* aad, size_t aadLen, const uint8_t* plain,
                        size_t len, uint8_t* cipher, uint8_t* tag) const {
    return gcm(key, true, nonce, aad, aadLen, plain, len, cipher, tag);
}

bool Aes256Gcm::decrypt(const uint8_t* nonce, const uint8_t* aad, size_t aadLen, const uint8_t* cipher,
                        size_t len, const uint8_t* tag, uint8_t* plain) const {
    if (gcm(key, false, nonce, aad, aadLen, cipher, len, plain, const_cast<uint8_t*>(tag))) return true;
    secureZero(plain, len);
    return false;
}

#endif

void SecureChannel::reset() {
    ready = false;
    sock = ~uintptr_t(0);
    txSeq = 0;
    rxSeq = 0;
    txIvSalt.clear();
    rxIvSalt.clear();
}

bool SecureChannel::handshakeAsClient(uintptr_t connectedSock, const uint8_t roomPsk[keySize],
                                      int timeoutMs) {
    reset();
    SOCKET s = static_cast<SOCKET>(connectedSock);

    EcdhP256 ecdh;
    uint8_t clientNonce[32]{};
    if (!ecdh.generate() || !randomBytes(clientNonce, sizeof(clientNonce)))
        return false;

    uint8_t c1[helloSize]{};
    memcpy(c1, protoMagic, 4);
    c1[4] = protoVersion;
    memcpy(c1 + 5, clientNonce, 32);
    memcpy(c1 + 37, ecdh.publicKey.data(), pubKeySize);
    if (!computeLabelMac(roomPsk, "SCL2-C1", 7, clientNonce, 32, ecdh.publicKey.data(), pubKeySize, c1 + 101))
        return false;

    if (!sendAllWithTimeout(s, c1, sizeof(c1), timeoutMs))
        return false;

    uint8_t s2[helloSize]{};
    if (recvExactWithTimeout(s, s2, sizeof(s2), timeoutMs, timeoutMs) != RecvStatus::Ok)
        return false;
    if (memcmp(s2, protoMagic, 4) != 0 || s2[4] != protoVersion)
        return false;

    const uint8_t* serverNonce = s2 + 5;
    const uint8_t* serverPub = s2 + 37;
    const uint8_t* serverMac = s2 + 101;

    SecretBytes<keySize> shared;
    uint8_t th[keySize]{};
    SessionMaterial mat;
    if (!ecdh.agree(serverPub, shared.data()) ||
        !computeTranscript(clientNonce, ecdh.publicKey.data(), serverNonce, serverPub, th) ||
        !deriveSessionMaterial(roomPsk, shared.data(), th, mat))
        return false;

    if (!constantTimeEqual(serverMac, mat.serverAuthMac.data(), keySize))
        return false;

    if (!sendAllWithTimeout(s, mat.clientAuthMac.data(), keySize, timeoutMs))
        return false;

    if (!txCipher.init(mat.c2sKey.data()) || !rxCipher.init(mat.s2cKey.data()))
        return false;
    memcpy(txIvSalt.data(), mat.c2sSalt.data(), 4);
    memcpy(rxIvSalt.data(), mat.s2cSalt.data(), 4);
    sock = connectedSock;
    txSeq = 0;
    rxSeq = 0;
    ready = true;
    return true;
}

bool SecureChannel::handshakeAsServer(uintptr_t acceptedSock, const uint8_t roomPsk[keySize], int timeoutMs) {
    reset();
    SOCKET s = static_cast<SOCKET>(acceptedSock);

    uint8_t c1[helloSize]{};
    if (recvExactWithTimeout(s, c1, sizeof(c1), timeoutMs, timeoutMs) != RecvStatus::Ok)
        return false;
    if (memcmp(c1, protoMagic, 4) != 0 || c1[4] != protoVersion)
        return false;

    const uint8_t* clientNonce = c1 + 5;
    const uint8_t* clientPub = c1 + 37;
    const uint8_t* clientMac = c1 + 101;

    // Verify client knows roomPsk BEFORE allocating ECDH or sending a single byte back.
    uint8_t expectedC1[keySize]{};
    if (!computeLabelMac(roomPsk, "SCL2-C1", 7, clientNonce, 32, clientPub, pubKeySize, expectedC1) ||
        !constantTimeEqual(clientMac, expectedC1, keySize))
        return false;

    EcdhP256 ecdh;
    uint8_t serverNonce[32]{};
    if (!ecdh.generate() || !randomBytes(serverNonce, sizeof(serverNonce)))
        return false;

    SecretBytes<keySize> shared;
    uint8_t th[keySize]{};
    SessionMaterial mat;
    if (!ecdh.agree(clientPub, shared.data()) ||
        !computeTranscript(clientNonce, clientPub, serverNonce, ecdh.publicKey.data(), th) ||
        !deriveSessionMaterial(roomPsk, shared.data(), th, mat))
        return false;

    uint8_t s2[helloSize]{};
    memcpy(s2, protoMagic, 4);
    s2[4] = protoVersion;
    memcpy(s2 + 5, serverNonce, 32);
    memcpy(s2 + 37, ecdh.publicKey.data(), pubKeySize);
    memcpy(s2 + 101, mat.serverAuthMac.data(), keySize);
    if (!sendAllWithTimeout(s, s2, sizeof(s2), timeoutMs))
        return false;

    uint8_t c3[keySize]{};
    if (recvExactWithTimeout(s, c3, sizeof(c3), timeoutMs, timeoutMs) != RecvStatus::Ok)
        return false;
    if (!constantTimeEqual(c3, mat.clientAuthMac.data(), keySize))
        return false;

    if (!txCipher.init(mat.s2cKey.data()) || !rxCipher.init(mat.c2sKey.data()))
        return false;
    memcpy(txIvSalt.data(), mat.s2cSalt.data(), 4);
    memcpy(rxIvSalt.data(), mat.c2sSalt.data(), 4);
    sock = acceptedSock;
    txSeq = 0;
    rxSeq = 0;
    ready = true;
    return true;
}

bool SecureChannel::sendFrame(uint8_t msgType, const uint8_t* payload, size_t len, int timeoutMs) {
    if (!ready || len > maxFramePayload || txSeq >= UINT64_MAX - 1)
        return false;
    const uint32_t plainLen = uint32_t(1 + len);
    std::vector<uint8_t> plain(plainLen);
    plain[0] = msgType;
    if (len)
        memcpy(plain.data() + 1, payload, len);

    std::vector<uint8_t> wire(4 + plainLen + tagSize);
    writeBe32(wire.data(), plainLen);

    uint8_t nonce[nonceSize], aad[12];
    buildNonce(txIvSalt.data(), txSeq, nonce);
    buildAad(txSeq, plainLen, aad);

    bool ok = txCipher.encrypt(nonce, aad, sizeof(aad), plain.data(), plainLen, wire.data() + 4,
                               wire.data() + 4 + plainLen);
    secureZero(plain.data(), plain.size());
    if (!ok)
        return false;
    ++txSeq;
    return sendAllWithTimeout(static_cast<SOCKET>(sock), wire.data(), wire.size(), timeoutMs);
}

RecvStatus SecureChannel::recvFrame(uint8_t& msgType, std::vector<uint8_t>& payload, int timeoutMs) {
    if (!ready || rxSeq >= UINT64_MAX - 1)
        return RecvStatus::Closed;
    uint8_t hdr[4]{};
    auto st = recvExactWithTimeout(static_cast<SOCKET>(sock), hdr, sizeof(hdr), timeoutMs, 500);
    if (st != RecvStatus::Ok)
        return st;

    uint32_t plainLen = readBe32(hdr);
    if (plainLen < 1 || plainLen > 1 + maxFramePayload)
        return RecvStatus::Closed;

    std::vector<uint8_t> body(plainLen + tagSize);
    if (recvExactWithTimeout(static_cast<SOCKET>(sock), body.data(), body.size(), 500, 500) != RecvStatus::Ok)
        return RecvStatus::Closed;

    std::vector<uint8_t> plain(plainLen);
    uint8_t nonce[nonceSize], aad[12];
    buildNonce(rxIvSalt.data(), rxSeq, nonce);
    buildAad(rxSeq, plainLen, aad);

    if (!rxCipher.decrypt(nonce, aad, sizeof(aad), body.data(), plainLen, body.data() + plainLen,
                          plain.data()))
        return RecvStatus::Closed;

    ++rxSeq;
    msgType = plain[0];
    payload.assign(plain.begin() + 1, plain.end());
    secureZero(plain.data(), plain.size());
    return RecvStatus::Ok;
}

} // namespace crypto

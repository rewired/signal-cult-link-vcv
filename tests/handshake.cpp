#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <winsock2.h>
#include <ws2tcpip.h>

#include "../src/engine.hpp"
#include <cassert>
#include <chrono>
#include <cmath>
#include <cstring>
#include <iostream>
#include <limits>
#include <thread>

using namespace std::chrono_literals;

template <class F> bool waitUntil(F check, std::chrono::milliseconds timeout = 4000ms) {
    auto end = std::chrono::steady_clock::now() + timeout;
    while (std::chrono::steady_clock::now() < end) {
        if (check())
            return true;
        std::this_thread::sleep_for(10ms);
    }
    return check();
}

static void testCryptoPrimitives() {
    auto id1 = newId();
    auto id2 = newId();
    assert(validId(id1) && validId(id2) && id1 != id2);

    auto k1 = crypto::generateRoomKey();
    auto k2 = crypto::generateRoomKey();
    assert(crypto::validRoomKey(k1) && crypto::validRoomKey(k2) && k1 != k2);
    assert(k1.size() == 23);
    assert(!crypto::validRoomKey("short"));
    assert(!crypto::validRoomKey("bad\nnewlinekey"));
    auto masked = crypto::maskRoomKey(k1);
    assert(masked == "••••••••" && masked == crypto::maskRoomKey("custom-passphrase"));

    uint8_t pskA[32]{}, pskA2[32]{}, pskB[32]{};
    assert(crypto::deriveRoomPsk(k1, pskA));
    assert(crypto::deriveRoomPsk(k1, pskA2));
    assert(crypto::deriveRoomPsk(k2, pskB));
    assert(crypto::constantTimeEqual(pskA, pskA2, 32));
    assert(!crypto::constantTimeEqual(pskA, pskB, 32));

    // Ephemeral ECDH P-256 agreement + invalid point rejection.
    crypto::EcdhP256 alice, bob;
    assert(alice.generate() && bob.generate());
    uint8_t secA[32]{}, secB[32]{};
    assert(alice.agree(bob.publicKey.data(), secA));
    assert(bob.agree(alice.publicKey.data(), secB));
    assert(crypto::constantTimeEqual(secA, secB, 32));

    uint8_t zeroPub[64]{};
    uint8_t badSec[32]{};
    assert(!alice.agree(zeroPub, badSec));

    // AES-256-GCM encryption + tamper detection on ciphertext, tag, AAD, and nonce.
    crypto::Aes256Gcm gcm;
    assert(gcm.init(secA));
    uint8_t nonce[12]{1, 2, 3, 4, 0, 0, 0, 0, 0, 0, 0, 7};
    const uint8_t aad[12]{0, 0, 0, 0, 0, 0, 0, 7, 0, 0, 0, 16};
    const uint8_t plain[16] = "SignalCultLink!";
    uint8_t cipher[16]{}, tag[16]{}, decrypted[16]{};
    assert(gcm.encrypt(nonce, aad, sizeof(aad), plain, sizeof(plain), cipher, tag));
    assert(memcmp(cipher, plain, sizeof(plain)) != 0);
    assert(gcm.decrypt(nonce, aad, sizeof(aad), cipher, sizeof(cipher), tag, decrypted));
    assert(memcmp(decrypted, plain, sizeof(plain)) == 0);

    // Flip ciphertext bit.
    cipher[3] ^= 0x01;
    assert(!gcm.decrypt(nonce, aad, sizeof(aad), cipher, sizeof(cipher), tag, decrypted));
    cipher[3] ^= 0x01;

    // Flip tag bit.
    tag[0] ^= 0x80;
    assert(!gcm.decrypt(nonce, aad, sizeof(aad), cipher, sizeof(cipher), tag, decrypted));
    tag[0] ^= 0x80;

    // Flip AAD bit.
    uint8_t badAad[12];
    memcpy(badAad, aad, sizeof(aad));
    badAad[11] ^= 0x01;
    assert(!gcm.decrypt(nonce, badAad, sizeof(badAad), cipher, sizeof(cipher), tag, decrypted));

    // Flip nonce bit.
    uint8_t badNonce[12];
    memcpy(badNonce, nonce, sizeof(nonce));
    badNonce[11] ^= 0x01;
    assert(!gcm.decrypt(badNonce, aad, sizeof(aad), cipher, sizeof(cipher), tag, decrypted));

    std::cout << "Crypto primitives & AEAD tamper detection OK\n";
}

static void testBoundsAndSanitization() {
    assert(clampVoltage(5.25f) == 5.25f);
    assert(clampVoltage(1e30f) == maxVoltage);
    assert(clampVoltage(-1e30f) == -maxVoltage);
    assert(clampVoltage(std::numeric_limits<float>::quiet_NaN()) == 0.f);
    assert(clampVoltage(std::numeric_limits<float>::infinity()) == 0.f);

    std::string dirty = std::string("Lead\r\n\t") + "\xE2\x80\xAE" + "Evil\x7fName";
    std::string clean = sanitizeName(dirty);
    assert(clean == "LeadEvilName");

    Engine e;
    assert(!e.start()); // Must fail closed without session key.
    assert(!e.active);
    assert(!e.abletonLinkEnabled);
    assert(e.currentBindAddress() == "127.0.0.1");

    assert(!e.setBindAddress("0.0.0.0"));
    assert(!e.setBindAddress("8.8.8.8"));
    assert(!e.setBindAddress("1.1.1.1"));
    assert(!e.setBindAddress("256.1.1.1"));
    assert(!e.setBindAddress("not-an-ip"));
    assert(e.setBindAddress("192.168.1.25"));
    assert(e.setBindAddress("10.0.0.2"));
    assert(e.setBindAddress("172.16.4.5"));
    assert(e.setBindAddress("127.0.0.1"));

    std::cout << "Bounds, sanitization & fail-closed policy OK\n";
}

static void testNetworkSecurityAndLocking() {
    WSADATA wsa{};
    assert(WSAStartup(MAKEWORD(2, 2), &wsa) == 0);

    const std::string keyA = crypto::generateRoomKey();
    const std::string keyWrong = crypto::generateRoomKey();

    Engine a;
    a.identify("", "StudioA");
    auto sendA = a.addSend();
    sendA->rename("Synth");
    sendA->signal[0].volts[0] = 99999.f; // Unclamped input must arrive clamped to +12 V.
    assert(a.setSessionKey(keyA));
    assert(a.start());
    assert(waitUntil([&] { return a.listeningPort.load() > 0; }));
    const int portA = a.listeningPort.load();

    // Attack 1: Browser CSWSH / HTTP GET must get ZERO bytes back and immediate disconnect.
    {
        SOCKET s = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
        assert(s != INVALID_SOCKET);
        sockaddr_in dst{};
        dst.sin_family = AF_INET;
        dst.sin_port = htons(uint16_t(portA));
        inet_pton(AF_INET, "127.0.0.1", &dst.sin_addr);
        assert(connect(s, reinterpret_cast<sockaddr*>(&dst), sizeof(dst)) == 0);
        const char* httpProbe =
            "GET / HTTP/1.1\r\nHost: 127.0.0.1\r\nOrigin: https://evil.example\r\n"
            "Upgrade: websocket\r\nConnection: Upgrade\r\nSec-WebSocket-Key: dGhlIHNhbXBsZSBub25jZQ==\r\n\r\n";
        send(s, httpProbe, int(strlen(httpProbe)), 0);
        DWORD tv = 1500;
        setsockopt(s, SOL_SOCKET, SO_RCVTIMEO, reinterpret_cast<const char*>(&tv), sizeof(tv));
        char reply[64]{};
        int n = recv(s, reply, sizeof(reply), 0);
        assert(n <= 0); // Server sent 0 bytes and closed socket.
        closesocket(s);
    }

    // Attack 2: Wrong-key handshake fails silently (0 bytes returned).
    {
        uint8_t wrongPsk[32]{};
        assert(crypto::deriveRoomPsk(keyWrong, wrongPsk));
        SOCKET s = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
        assert(s != INVALID_SOCKET);
        sockaddr_in dst{};
        dst.sin_family = AF_INET;
        dst.sin_port = htons(uint16_t(portA));
        inet_pton(AF_INET, "127.0.0.1", &dst.sin_addr);
        assert(connect(s, reinterpret_cast<sockaddr*>(&dst), sizeof(dst)) == 0);
        crypto::SecureChannel ch;
        assert(!ch.handshakeAsClient(uintptr_t(s), wrongPsk, 1000));
        closesocket(s);
    }

    // Attack 3: Peer with different session key never connects or discovers.
    {
        Engine rogue;
        rogue.identify("", "Rogue");
        rogue.addSend();
        assert(rogue.setSessionKey(keyWrong));
        assert(rogue.start());
        std::this_thread::sleep_for(600ms);
        assert(a.connected == 0 && rogue.connected == 0 && a.subscribers == 0);
        rogue.stop();
    }

    // Attack 4: Unauthenticated forged discovery beacon pointing at a trap port is ignored.
    {
        SOCKET trap = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
        sockaddr_in trapSin{};
        trapSin.sin_family = AF_INET;
        trapSin.sin_addr.s_addr = htonl(0x7f000001u);
        trapSin.sin_port = 0;
        assert(bind(trap, reinterpret_cast<sockaddr*>(&trapSin), sizeof(trapSin)) == 0);
        assert(listen(trap, 4) == 0);
        int trapLen = sizeof(trapSin);
        getsockname(trap, reinterpret_cast<sockaddr*>(&trapSin), &trapLen);
        uint16_t trapPort = ntohs(trapSin.sin_port);
        u_long nb = 1;
        ioctlsocket(trap, FIONBIO, &nb);

        SOCKET udp = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
        sockaddr_in grp{};
        grp.sin_family = AF_INET;
        grp.sin_port = htons(53549);
        inet_pton(AF_INET, "239.255.77.77", &grp.sin_addr);
        in_addr lo{};
        lo.s_addr = htonl(0x7f000001u);
        setsockopt(udp, IPPROTO_IP, IP_MULTICAST_IF, reinterpret_cast<const char*>(&lo), sizeof(lo));
        uint8_t forged[64]{};
        memcpy(forged, "SCLD", 4);
        forged[4] = 0x03;
        forged[6] = uint8_t(trapPort >> 8);
        forged[7] = uint8_t(trapPort & 0xff);
        forged[8] = 0x42; // fake instanceId, invalid MAC
        sendto(udp, reinterpret_cast<const char*>(forged), sizeof(forged), 0,
               reinterpret_cast<sockaddr*>(&grp), sizeof(grp));
        closesocket(udp);

        std::this_thread::sleep_for(300ms);
        assert(accept(trap, nullptr, nullptr) == INVALID_SOCKET);
        closesocket(trap);
    }

    // Legitimate encrypted peer B connects and receives clamped voltage (+12 V).
    Engine b;
    b.identify("", "StudioB");
    auto sendB = b.addSend();
    sendB->signal[0].volts[0] = -42.5f;
    assert(b.setSessionKey(keyA));
    assert(b.start());

    auto* rxAonB = b.source(a.artistId, sendA->id);
    auto* rxBonA = a.source(b.artistId, sendB->id);
    assert(rxAonB && rxBonA);
    assert(waitUntil([&] {
        return a.connected == 1 && b.connected == 1 && rxAonB->online && rxBonA->online &&
               rxAonB->signal[0].volts[0] == 12.f && rxBonA->signal[0].volts[0] == -12.f;
    }));
    // Ableton Link must remain OFF by default.
    assert(a.peers == 0 && b.peers == 0);

    // Lock Session on A: B stays connected and can reconnect, while new peer C (with same key!) is rejected.
    a.setSessionLocked(true);
    std::this_thread::sleep_for(150ms);
    assert(a.connected == 1 && b.connected == 1);

    // B disconnects and reconnects while A is locked -> still allowed!
    b.stop();
    assert(waitUntil([&] { return a.connected == 0 && !rxBonA->online && rxBonA->signal[0].volts[0] == 0.f; }));
    assert(b.start());
    assert(waitUntil([&] { return a.connected == 1 && b.connected == 1 && rxBonA->online; }));

    // New peer C has the exact same session key, but A is locked -> A must reject C!
    Engine c;
    c.identify("", "StudioC");
    auto sendC = c.addSend();
    sendC->signal[0].volts[0] = 3.5f;
    assert(c.setSessionKey(keyA));
    auto* rxConA = a.source(c.artistId, sendC->id);
    assert(rxConA);
    assert(c.start());
    std::this_thread::sleep_for(700ms);
    assert(!rxConA->online && rxConA->signal[0].volts[0] == 0.f);
    assert(a.connected == 1); // Only B, never C.

    // Unlock A -> C is now accepted!
    a.setSessionLocked(false);
    assert(waitUntil([&] { return a.connected == 2 && rxConA->online && rxConA->signal[0].volts[0] == 3.5f; }));

    // Revoke C -> C is immediately disconnected from A and outputs zeroed!
    a.revokeArtist(c.artistId);
    assert(waitUntil([&] { return !rxConA->online && rxConA->signal[0].volts[0] == 0.f && a.connected == 1; }));

    c.stop();
    b.stop();
    a.stop();
    WSACleanup();
    std::cout << "Encrypted handshake, CSWSH/rogue/beacon rejection, clamping, lock & revoke OK\n";
}

int main() {
    testCryptoPrimitives();
    testBoundsAndSanitization();
    {
        Engine retry;
        assert(retry.setSessionKey(crypto::generateRoomKey()));
        assert(retry.setBindAddress("192.168.254.253"));
        assert(retry.start());
        assert(waitUntil([&] { return !retry.active || retry.listeningPort > 0; }));
        if (retry.active)
            retry.stop(); // The test machine actually owns this address.
        assert(retry.setBindAddress("127.0.0.1"));
        assert(retry.start());
        assert(waitUntil([&] { return retry.listeningPort > 0; }));
    }
    testNetworkSecurityAndLocking();
    std::cout << "All Signal Cult Link security tests passed!\n";
    return 0;
}

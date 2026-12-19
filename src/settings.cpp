#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <wincrypt.h>
#include <jansson.h>
#include <filesystem>
#include "settings.hpp"
#include "engine.hpp"

namespace {
struct LocalBlob : DATA_BLOB {
    LocalBlob() : DATA_BLOB{} {}
    ~LocalBlob() {
        if (pbData) {
            SecureZeroMemory(pbData, cbData);
            LocalFree(pbData);
        }
    }
};

std::string protect(std::string& key) {
    DATA_BLOB plain{DWORD(key.size()), reinterpret_cast<BYTE*>(key.data())};
    LocalBlob cipher;
    if (!CryptProtectData(&plain, L"Signal Cult Link", nullptr, nullptr, nullptr,
                          CRYPTPROTECT_UI_FORBIDDEN, &cipher))
        return {};
    DWORD flags = CRYPT_STRING_BASE64 | CRYPT_STRING_NOCRLF, size = 0;
    if (!CryptBinaryToStringA(cipher.pbData, cipher.cbData, flags, nullptr, &size))
        return {};
    std::string encoded(size, 0);
    if (!CryptBinaryToStringA(cipher.pbData, cipher.cbData, flags, encoded.data(), &size))
        return {};
    encoded.resize(size);
    return encoded;
}

bool restore(Engine& engine, const char* text) {
    BYTE buffer[4096];
    DWORD size = sizeof(buffer);
    if (!text || !*text || !CryptStringToBinaryA(text, 0, CRYPT_STRING_BASE64, buffer, &size, nullptr, nullptr))
        return false;
    DATA_BLOB cipher{size, buffer};
    LocalBlob plain;
    if (!CryptUnprotectData(&cipher, nullptr, nullptr, nullptr, nullptr, CRYPTPROTECT_UI_FORBIDDEN, &plain)
        || plain.cbData < 8 || plain.cbData > 128)
        return false;
    std::string key(reinterpret_cast<char*>(plain.pbData), plain.cbData);
    bool ok = engine.setSessionKey(key);
    crypto::secureZero(key.data(), key.size());
    return ok;
}
}

static bool writeSettings(Engine& engine, const std::string& path, bool replace) {
    auto key = engine.sessionKeyCopy();
    if (key.empty())
        return false;
    auto encoded = protect(key);
    crypto::secureZero(key.data(), key.size());
    if (encoded.empty())
        return false;
    auto tmp = path + "." + newId() + ".tmp";
    auto* doc = json_pack("{s:i,s:s,s:s,s:b}", "version", 3, "protectedKey", encoded.c_str(),
                          "bindAddress", engine.currentBindAddress().c_str(),
                          "abletonLink", int(engine.abletonLinkEnabled.load()));
    if (!doc)
        return false;
    bool wrote = json_dump_file(doc, tmp.c_str(), JSON_INDENT(2)) == 0;
    json_decref(doc);
    if (wrote && MoveFileExW(std::filesystem::u8path(tmp).c_str(), std::filesystem::u8path(path).c_str(),
                             (replace ? MOVEFILE_REPLACE_EXISTING : 0) | MOVEFILE_WRITE_THROUGH))
        return true;
    std::error_code ec;
    std::filesystem::remove(std::filesystem::u8path(tmp), ec);
    return false;
}

bool saveSecuritySettings(Engine& engine, const std::string& path) {
    return writeSettings(engine, path, true);
}

// Only called during initialization. Preserve unreadable files for recovery.
bool loadSecuritySettings(Engine& engine, const std::string& path) {
    auto* doc = json_load_file(path.c_str(), JSON_REJECT_DUPLICATES, nullptr);
    if (!doc) {
        std::error_code ec;
        if (std::filesystem::exists(std::filesystem::u8path(path), ec) || ec)
            return false;
        auto key = crypto::generateRoomKey();
        bool ok = engine.setSessionKey(key);
        crypto::secureZero(key.data(), key.size());
        if (ok && writeSettings(engine, path, false))
            return true;
        engine.clearSessionKey();
        // Another Rack process may have initialized this profile concurrently.
        doc = json_load_file(path.c_str(), JSON_REJECT_DUPLICATES, nullptr);
        if (!doc)
            return false;
    }
    int version = 0, link = 0;
    const char* addr = nullptr;
    bool ok = json_unpack(doc, "{s:i,s:s,s:b}", "version", &version, "bindAddress", &addr,
                          "abletonLink", &link) == 0;
    if (ok && version == 2) {
        auto* legacy = json_string_value(json_object_get(doc, "sessionKey"));
        ok = legacy && !json_object_get(doc, "protectedKey") && engine.setSessionKey(legacy);
    } else {
        ok = ok && version == 3 && !json_object_get(doc, "sessionKey") &&
             restore(engine, json_string_value(json_object_get(doc, "protectedKey")));
    }
    if (ok)
        ok = engine.setBindAddress(addr);
    json_decref(doc);
    if (ok) {
        engine.abletonLinkEnabled = link != 0;
        if (version == 3 || saveSecuritySettings(engine, path))
            return true;
    }
    engine.clearSessionKey();
    engine.setBindAddress("127.0.0.1");
    engine.abletonLinkEnabled = false;
    return false;
}

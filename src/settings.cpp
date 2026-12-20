#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <wincrypt.h>
#else
#include <unistd.h>
#include <cstring>
#ifdef __APPLE__
#include <Security/Security.h>
#else
#include <dlfcn.h>
#include <optional>
#include <mutex>
#endif
#endif
#include <jansson.h>
#include <filesystem>
#include "settings.hpp"
#include "engine.hpp"

namespace {
#ifdef _WIN32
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
#else
// Store only an opaque, randomly generated keychain reference in the Rack profile.
#ifdef __APPLE__
constexpr char service[] = "Signal Cult Link";
#else
// The VCV Linux cross sysroot has no GNOME headers. Resolve the public
// libsecret-1 ABI lazily. Missing services must never enable plaintext storage.
struct SecretService {
    struct Schema;
    struct Cancellable;
    struct Error;
    using New = Schema* (*)(const char*, unsigned, ...);
    using Unref = void (*)(Schema*);
    using Store = int (*)(const Schema*, const char*, const char*, const char*, Cancellable*, Error**, ...);
    using Lookup = char* (*)(const Schema*, Cancellable*, Error**, ...);
    using Clear = int (*)(const Schema*, Cancellable*, Error**, ...);
    using Free = void (*)(char*);

    void* library = dlopen("libsecret-1.so.0", RTLD_NOW | RTLD_LOCAL);
    template<class T> T symbol(const char* name) const {
        return library ? reinterpret_cast<T>(dlsym(library, name)) : nullptr;
    }
    New create = symbol<New>("secret_schema_new");
    Unref unref = symbol<Unref>("secret_schema_unref");
    Store store = symbol<Store>("secret_password_store_sync");
    Lookup lookup = symbol<Lookup>("secret_password_lookup_sync");
    Clear clear = symbol<Clear>("secret_password_clear_sync");
    Free freePassword = symbol<Free>("secret_password_free");
    Schema* schema = nullptr;

    SecretService() {
        // SECRET_SCHEMA_NONE and SECRET_SCHEMA_ATTRIBUTE_STRING are both zero.
        if (create && unref && store && lookup && clear && freePassword)
            schema = create("org.signalcult.Link", 0, "id", 0, nullptr);
    }
    ~SecretService() {
        if (schema) unref(schema);
        if (library) dlclose(library);
    }
    SecretService(const SecretService&) = delete;
    SecretService& operator=(const SecretService&) = delete;
};

std::optional<SecretService> service;

SecretService& keyring() {
    static std::mutex mutex;
    std::lock_guard lock(mutex);
    if (!service) service.emplace();
    return *service;
}
#endif

std::string protect(std::string& key) {
    auto id = newId();
    if (!validId(id)) return {};
#ifdef __APPLE__
    if (SecKeychainAddGenericPassword(nullptr, sizeof(service)-1, service, id.size(), id.data(),
                                      key.size(), key.data(), nullptr) != errSecSuccess) return {};
#else
    auto& api = keyring();
    if (!api.schema || !api.store(api.schema, "default", "Signal Cult Link", key.c_str(),
                                  nullptr, nullptr, "id", id.c_str(), nullptr)) return {};
#endif
    return id;
}

bool restore(Engine& engine, const char* text) {
    if (!text || !validId(text)) return false;
#ifdef __APPLE__
    UInt32 size = 0;
    void* bytes = nullptr;
    if (SecKeychainFindGenericPassword(nullptr, sizeof(service)-1, service, strlen(text), text,
                                        &size, &bytes, nullptr) != errSecSuccess) return false;
    std::string key(static_cast<char*>(bytes), size);
    SecKeychainItemFreeContent(nullptr, bytes);
#else
    auto& api = keyring();
    if (!api.schema) return false;
    char* value = api.lookup(api.schema, nullptr, nullptr, "id", text, nullptr);
    if (!value) return false;
    std::string key(value);
    api.freePassword(value);
#endif
    bool ok = engine.setSessionKey(key);
    crypto::secureZero(key.data(), key.size());
    return ok;
}

void discard(const std::string& id) {
    if (!validId(id)) return;
#ifdef __APPLE__
    SecKeychainItemRef item = nullptr;
    if (SecKeychainFindGenericPassword(nullptr, sizeof(service)-1, service, id.size(), id.data(),
                                        nullptr, nullptr, &item) == errSecSuccess) {
        SecKeychainItemDelete(item);
        CFRelease(item);
    }
#else
    auto& api = keyring();
    if (api.schema) api.clear(api.schema, nullptr, nullptr, "id", id.c_str(), nullptr);
#endif
}
#endif
}

static bool writeSettings(Engine& engine, const std::string& path, bool replace) {
    auto key = engine.sessionKeyCopy();
    if (key.empty())
        return false;
#ifndef _WIN32
    std::string previous;
    if (replace) {
        auto* current = json_load_file(path.c_str(), JSON_REJECT_DUPLICATES, nullptr);
        auto* id = json_string_value(json_object_get(current, "protectedKey"));
        if (id && validId(id)) previous = id;
        json_decref(current);
    }
#endif
    auto encoded = protect(key);
    crypto::secureZero(key.data(), key.size());
    if (encoded.empty())
        return false;
    auto tmp = path + "." + newId() + ".tmp";
    auto* doc = json_pack("{s:i,s:s,s:s,s:b}", "version", 3, "protectedKey", encoded.c_str(),
                          "bindAddress", engine.currentBindAddress().c_str(),
                          "abletonLink", int(engine.abletonLinkEnabled.load()));
    bool wrote = doc && json_dump_file(doc, tmp.c_str(), JSON_INDENT(2)) == 0;
    json_decref(doc);
#ifdef _WIN32
    if (wrote && MoveFileExW(std::filesystem::u8path(tmp).c_str(), std::filesystem::u8path(path).c_str(),
                             (replace ? MOVEFILE_REPLACE_EXISTING : 0) | MOVEFILE_WRITE_THROUGH))
        return true;
#else
    // link() publishes the initial settings without replacing another Rack process's file.
    bool saved = wrote && (replace ? ::rename(tmp.c_str(), path.c_str()) : ::link(tmp.c_str(), path.c_str())) == 0;
    discard(saved ? previous : encoded);
    if (saved && replace) return true;
#endif
    std::error_code ec;
    std::filesystem::remove(std::filesystem::u8path(tmp), ec);
#ifdef _WIN32
    return false;
#else
    return saved;
#endif
}

#ifdef __linux__
// Rack has removed the modules and still holds the plugin open. If libsecret
// is closed from a static destructor instead, glibc can unload this plugin
// inside dlclose() after the last video thread-local destructor has run.
void shutdownLinkKeyring() {
    service.reset();
}
#endif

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

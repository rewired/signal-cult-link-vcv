#include "../src/engine.hpp"
#include "../src/settings.hpp"
#include <cassert>
#include <fstream>
#include <iostream>

static std::string readFile(const std::string& path) {
    std::ifstream in(path);
    return std::string(std::istreambuf_iterator<char>(in), {});
}

int main() {
    const std::string path = "build/settings-" + newId() + ".json";
    Engine first, next, legacy, migrated, broken;
    assert(loadSecuritySettings(first, path));
    assert(!first.active && !first.abletonLinkEnabled && first.isLoopback());
    auto key = first.sessionKeyCopy();
    assert(key.size() == 23 && readFile(path).find(key) == std::string::npos);
    assert(loadSecuritySettings(next, path) && next.sessionKeyCopy() == key);
    std::ofstream(path) << R"({"version":2,"sessionKey":"test-legacy-only","bindAddress":"192.168.1.2","abletonLink":true})";
    assert(loadSecuritySettings(legacy, path));
    assert(readFile(path).find("test-legacy-only") == std::string::npos);
    assert(loadSecuritySettings(migrated, path));
    assert(migrated.sessionKeyCopy() == "test-legacy-only" && migrated.abletonLinkEnabled);
    assert(migrated.currentBindAddress() == "192.168.1.2" && !migrated.active);
    std::ofstream(path) << R"({"version":3,"protectedKey":"AAAA","bindAddress":"192.168.1.2","abletonLink":true})";
    auto before = readFile(path);
    assert(!loadSecuritySettings(broken, path) && !broken.hasSessionKey());
    assert(!broken.abletonLinkEnabled && broken.isLoopback() && readFile(path) == before);
    std::remove(path.c_str());
    std::cout << "Protected settings first run, reload, migration and damaged settings passed\n";
}

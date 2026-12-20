#pragma once
#include <string>

struct Engine;
bool saveSecuritySettings(Engine& engine, const std::string& path);
bool loadSecuritySettings(Engine& engine, const std::string& path);

#ifdef __linux__
void shutdownLinkKeyring();
#endif

#pragma once
#include <string>

struct Engine;
bool saveSecuritySettings(Engine& engine, const std::string& path);
bool loadSecuritySettings(Engine& engine, const std::string& path);

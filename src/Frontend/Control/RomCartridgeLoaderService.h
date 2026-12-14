#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace Control {

struct AppState;
class SessionController;

bool LoadBinaryRom(SessionController& session, const std::string& path, const std::vector<uint8_t>& data = {});
bool LoadCartridge(SessionController& session, const std::string& path, const std::vector<uint8_t>& data = {});

}  // namespace Control

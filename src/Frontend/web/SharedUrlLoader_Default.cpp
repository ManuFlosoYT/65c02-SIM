#include "Frontend/web/SharedUrlLoader.h"

namespace Frontend {

void SharedUrlLoader::Init(Control::AppState* /*state*/,
                           Control::RomCartridgeController* /*romController*/,
                           Control::StorageScriptController* /*storageController*/) {}
void SharedUrlLoader::Reset() {}
void SharedUrlLoader::CheckUrlParameters() {}
bool SharedUrlLoader::LoadPayload(const uint8_t* /*data*/, size_t /*size*/) { return false; }

}  // namespace Frontend

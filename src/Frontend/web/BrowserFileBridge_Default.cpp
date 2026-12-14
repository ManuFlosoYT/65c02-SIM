#include "Frontend/web/BrowserFileBridge.h"

namespace Frontend {

void BrowserFileBridge::OpenFilePicker(const char* /*accept*/) {}
void BrowserFileBridge::DownloadFile(const char* /*filename*/, const uint8_t* /*data*/, size_t /*size*/) {}
void BrowserFileBridge::FetchFile(const char* /*url*/, const char* /*filename*/) {}
void BrowserFileBridge::ShowToast(const char* /*message*/) {}
void BrowserFileBridge::CheckUrlHash() {}

}  // namespace Frontend

#include "Frontend/Platform/PlatformFileTransfer.h"

#include <deque>
#include <span>
#include <utility>

#include "Frontend/web/BrowserFileBridge.h"
#include "Frontend/web/WasmBridgeInternal.h"

namespace Frontend::Platform {

namespace {

std::deque<OpenFileCallback>& PendingWasmCallbacks() {
    static std::deque<OpenFileCallback> queue;
    return queue;
}

}  // namespace

void DispatchWasmFilePicked(const char* filename, const uint8_t* data, int size) {
    auto& queue = PendingWasmCallbacks();
    if (queue.empty()) {
        return;
    }
    OpenFileCallback cb = std::move(queue.front());
    queue.pop_front();
    if (!cb) {
        return;
    }
    PickedFile picked;
    picked.pathOrName = filename != nullptr ? filename : "";
    picked.isInMemory = true;
    if (data != nullptr && size > 0) {
        picked.bytes.assign(data, data + size);
    }
    cb(picked);
}

void OpenFile(const FileDialogRequest& req, OpenFileCallback onPicked) {
    PendingWasmCallbacks().push_back(std::move(onPicked));
    const std::string accept = req.webAccept.empty() ? req.nativeFilters : req.webAccept;
    Frontend::BrowserFileBridge::OpenFilePicker(accept.c_str());
}

void SaveFile(const FileDialogRequest& /*req*/, SavePathCallback /*onPathSelected*/) {}

void OpenDirectory(const FileDialogRequest& /*req*/, DirectoryCallback /*onDirSelected*/) {}

void DownloadBytes(std::string_view filename, std::span<const uint8_t> data) {
    std::string name(filename);
    Frontend::BrowserFileBridge::DownloadFile(name.c_str(), data.data(), data.size());
}

void FetchUrlFile(std::string_view url, std::string_view filename, OpenFileCallback onFetched) {
    PendingWasmCallbacks().push_back(std::move(onFetched));
    std::string urlStr(url);
    std::string fileStr(filename);
    Frontend::BrowserFileBridge::FetchFile(urlStr.c_str(), fileStr.c_str());
}

void ShowNotification(std::string_view message) {
    std::string msg(message);
    Frontend::BrowserFileBridge::ShowToast(msg.c_str());
}

void PollPendingDialogs() {}

void ClearPendingCallbacks() {
    PendingWasmCallbacks().clear();
}

bool IsAnyDialogOpen() noexcept {
    return false;
}

}  // namespace Frontend::Platform

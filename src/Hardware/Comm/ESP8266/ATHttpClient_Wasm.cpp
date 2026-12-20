#include "Hardware/Comm/ESP8266/ATHttpClient.h"
#include "Hardware/Comm/ESP8266/IESPModemSink.h"

namespace Hardware {

ATHttpClient::ATHttpClient(IESPModemSink& espRef) : esp(espRef) {}

ATHttpClient::~ATHttpClient() = default;

void ATHttpClient::Reset() {}

bool ATHttpClient::SupportsTLS() noexcept {
    return false;
}

bool ATHttpClient::ParseUrlComponents(const std::string& /*url*/, std::string& /*scheme*/, std::string& /*host*/,
                                      int& /*port*/, std::string& /*path*/) {
    return false;
}

void ATHttpClient::StartHttpsRequest(int /*linkId*/, std::string_view /*host*/, int /*port*/,
                                     std::string_view /*requestData*/) {
    esp.EnqueueResponse("\r\nSSL/HTTPS not supported in WASM\r\nERROR\r\n");
}

void ATHttpClient::StartHttpClientRequest(int /*opt*/, int /*contentType*/, std::string_view /*url*/,
                                          std::string_view /*host*/, std::string_view /*path*/,
                                          std::string_view /*postData*/) {
    esp.EnqueueResponse("\r\nHTTPCLIENT not supported in WASM\r\nERROR\r\n");
}

}  // namespace Hardware

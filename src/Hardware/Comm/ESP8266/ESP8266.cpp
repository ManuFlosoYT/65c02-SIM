#include "Hardware/Comm/ESP8266/ESP8266.h"

#include <array>
#include <charconv>
#include <cstring>

namespace Hardware {

ESP8266::ESP8266()
    : networkLoop(*this),
      atHandler(this) {
    atHandler.SetNetworkLoop(&networkLoop);
    atHandler.SetResetCallback([this]() { Reset(); });
    Reset();
}

ESP8266::~ESP8266() = default;

void ESP8266::Reset() {
    networkLoop.Reset();
    rxRing.Reset();
    ctrlReg = 0;
    atHandler.Reset();
}

Byte ESP8266::Read(Word address) {
    switch (address & 0x03) {
        case 0: {
            Byte data = 0;
            TryPopRxByte(data);
            return data;
        }
        case 1:
            return rxRing.GetStatusReg();
        case 2:
            return ctrlReg;
        default:
            return 0;
    }
}

Byte ESP8266::ReadDirect(Word address) {
    switch (address & 0x03) {
        case 0:
            return 0;
        case 1:
            return rxRing.GetStatusReg();
        case 2:
            return ctrlReg;
        default:
            return 0;
    }
}

void ESP8266::Write(Word address, Byte data) {
    switch (address & 0x03) {
        case 0:
            atHandler.HandleWrite(data);
            break;
        case 2:
            ctrlReg = data;
            if ((data & 0x01) != 0) {
                Reset();
            }
            break;
        default:
            break;
    }
}

std::string ESP8266::GetName() const { return "ESP8266"; }

bool ESP8266::SaveState(std::ostream& out) const {
    Byte sReg = rxRing.GetStatusReg();
    ISerializable::Serialize(out, sReg);
    ISerializable::Serialize(out, ctrlReg);
    atHandler.SaveState(out);
    return out.good();
}

bool ESP8266::LoadState(std::istream& inStream) {
    networkLoop.Reset();
    rxRing.ClearIndices();

    Byte sReg = 0;
    ISerializable::Deserialize(inStream, sReg);
    rxRing.SetStatusReg(sReg);
    ISerializable::Deserialize(inStream, ctrlReg);
    atHandler.LoadState(inStream);

    return inStream.good();
}

void ESP8266::SetRxByteCallback(std::function<void(Byte)> callback) {
    rxRing.SetRxByteCallback(std::move(callback));
}

void ESP8266::EnqueueResponse(std::string_view response) {
    RecordTraffic(TrafficDirection::RX, TrafficChannel::ATResponse, -1, "RESPONSE", response);
    if (response.empty()) {
        return;
    }

    rxRing.Push(response);
}

void ESP8266::EnqueueIPD(int linkId, const char* data, size_t bytesRead) {
    if (!IsSnifferPaused()) {
        std::array<char, 40> tagBuf{};
        char* tp = tagBuf.data();
        constexpr std::string_view kTagPrefix = "+IPD (";
        constexpr std::string_view kTagSuffix = " B)";
        std::memcpy(tp, kTagPrefix.data(), kTagPrefix.size());
        tp += kTagPrefix.size();
        auto [te, tec] = std::to_chars(tp, tagBuf.data() + tagBuf.size() - kTagSuffix.size(), bytesRead);
        if (tec == std::errc{}) {
            std::memcpy(te, kTagSuffix.data(), kTagSuffix.size());
            te += kTagSuffix.size();
            RecordTraffic(TrafficDirection::RX, TrafficChannel::DataPayload, linkId,
                          std::string_view(tagBuf.data(), static_cast<size_t>(te - tagBuf.data())),
                          std::string_view(data, bytesRead));
        }
    }

    std::array<char, 64> headerBuf{};
    char* ptr = headerBuf.data();
    char* const end = headerBuf.data() + headerBuf.size();
    constexpr std::string_view kPrefix = "+IPD,";
    std::memcpy(ptr, kPrefix.data(), kPrefix.size());
    ptr += kPrefix.size();
    if (IsMuxEnabled()) {
        auto [p, ec] = std::to_chars(ptr, end - 1, linkId);
        if (ec != std::errc{}) {
            return;
        }
        ptr = p;
        *ptr++ = ',';
    }
    auto [p, ec] = std::to_chars(ptr, end - 1, bytesRead);
    if (ec != std::errc{}) {
        return;
    }
    ptr = p;
    *ptr++ = ':';
    const size_t headerLen = static_cast<size_t>(ptr - headerBuf.data());

    rxRing.Push(std::string_view(headerBuf.data(), headerLen), std::string_view(data, bytesRead));
}

void ESP8266::EnqueueLinkClosedResponse(int linkId) {
    if (IsMuxEnabled()) {
        EnqueueResponse(std::to_string(linkId) + ",CLOSED\r\n");
    } else {
        EnqueueResponse("CLOSED\r\n");
    }
}

bool ESP8266::TryPopRxByte(Byte& outByte) {
    return rxRing.TryPop(outByte);
}

}  // namespace Hardware

#include "Hardware/Comm/ESP8266/ESP8266.h"

#include <array>
#include <charconv>
#include <cstring>

namespace Hardware {

ESP8266::ESP8266()
    : statusReg(0),
      ctrlReg(0),
      rxBuffer(std::make_unique<Byte[]>(kRxBufferSize)),
      networkLoop(*this),
      atHandler(this) {
    atHandler.SetNetworkLoop(&networkLoop);
    Reset();
}

ESP8266::~ESP8266() = default;

void ESP8266::Reset() {
    networkLoop.Reset();
    statusReg.store(0, std::memory_order_relaxed);
    ctrlReg = 0;
    {
        std::lock_guard<std::mutex> lock(rxProducerMutex);
        rxHead.store(0, std::memory_order_relaxed);
        rxTail.store(0, std::memory_order_relaxed);
    }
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
            return statusReg.load(std::memory_order_relaxed);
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
            return statusReg.load(std::memory_order_relaxed);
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
    Byte sReg = statusReg.load();
    ISerializable::Serialize(out, sReg);
    ISerializable::Serialize(out, ctrlReg);
    atHandler.SaveState(out);
    return out.good();
}

bool ESP8266::LoadState(std::istream& inStream) {
    networkLoop.Reset();
    {
        std::lock_guard<std::mutex> lock(rxProducerMutex);
        rxHead.store(0, std::memory_order_relaxed);
        rxTail.store(0, std::memory_order_relaxed);
    }

    Byte sReg = 0;
    ISerializable::Deserialize(inStream, sReg);
    statusReg.store(sReg);
    ISerializable::Deserialize(inStream, ctrlReg);
    atHandler.LoadState(inStream);

    return inStream.good();
}

void ESP8266::SetRxByteCallback(std::function<void(Byte)> callback) {
    std::lock_guard<std::mutex> lock(rxCallbackMutex);
    rxByteCallback = std::move(callback);
}

void ESP8266::EnqueueResponse(std::string_view response) {
    RecordTraffic(TrafficDirection::RX, TrafficChannel::ATResponse, -1, "RESPONSE", response);
    if (response.empty()) {
        return;
    }

    bool enqueued = false;
    {
        std::lock_guard<std::mutex> lock(rxProducerMutex);
        const uint32_t head = rxHead.load(std::memory_order_relaxed);
        const uint32_t tail = rxTail.load(std::memory_order_acquire);
        if (static_cast<size_t>(head - tail) + response.size() <= kRxBufferSize) {
            for (size_t i = 0; i < response.size(); ++i) {
                rxBuffer[(head + i) & kRxBufferMask] = static_cast<Byte>(response[i]);
            }
            rxHead.store(head + static_cast<uint32_t>(response.size()), std::memory_order_seq_cst);
            statusReg.fetch_or(0x80, std::memory_order_seq_cst);
            enqueued = true;
        }
    }

    if (enqueued) {
        std::function<void(Byte)> callbackCopy;
        {
            std::lock_guard<std::mutex> cbLock(rxCallbackMutex);
            callbackCopy = rxByteCallback;
        }
        if (callbackCopy) {
            for (char chr : response) {
                callbackCopy(static_cast<Byte>(chr));
            }
        }
    }
}

void ESP8266::EnqueueIPD(int linkId, const char* data, size_t bytesRead) {
    if (!IsSnifferPaused()) {
        std::string tag = "+IPD (" + std::to_string(bytesRead) + " B)";
        RecordTraffic(TrafficDirection::RX, TrafficChannel::DataPayload, linkId, tag,
                      std::string_view(data, bytesRead));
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

    bool enqueued = false;
    {
        std::lock_guard<std::mutex> lock(rxProducerMutex);
        const uint32_t head = rxHead.load(std::memory_order_relaxed);
        const uint32_t tail = rxTail.load(std::memory_order_acquire);
        if (static_cast<size_t>(head - tail) + headerLen + bytesRead <= kRxBufferSize) {
            for (size_t i = 0; i < headerLen; ++i) {
                rxBuffer[(head + i) & kRxBufferMask] = static_cast<Byte>(headerBuf[i]);
            }
            for (size_t i = 0; i < bytesRead; ++i) {
                rxBuffer[(head + headerLen + i) & kRxBufferMask] = static_cast<Byte>(data[i]);
            }
            rxHead.store(head + static_cast<uint32_t>(headerLen + bytesRead), std::memory_order_seq_cst);
            statusReg.fetch_or(0x80, std::memory_order_seq_cst);
            enqueued = true;
        }
    }

    if (enqueued) {
        std::function<void(Byte)> callbackCopy;
        {
            std::lock_guard<std::mutex> cbLock(rxCallbackMutex);
            callbackCopy = rxByteCallback;
        }
        if (callbackCopy) {
            for (size_t i = 0; i < headerLen; ++i) {
                callbackCopy(static_cast<Byte>(headerBuf[i]));
            }
            for (size_t i = 0; i < bytesRead; ++i) {
                callbackCopy(static_cast<Byte>(data[i]));
            }
        }
    }
}

void ESP8266::EnqueueLinkClosedResponse(int linkId) {
    if (IsMuxEnabled()) {
        EnqueueResponse(std::to_string(linkId) + ",CLOSED\r\n");
    } else {
        EnqueueResponse("CLOSED\r\n");
    }
}

bool ESP8266::TryPopRxByte(Byte& outByte) {
    const uint32_t tail = rxTail.load(std::memory_order_relaxed);
    const uint32_t head = rxHead.load(std::memory_order_acquire);
    if (tail == head) {
        if ((statusReg.load(std::memory_order_relaxed) & 0x80) != 0) {
            statusReg.fetch_and(0x7F, std::memory_order_seq_cst);
            if (rxHead.load(std::memory_order_seq_cst) != tail) {
                statusReg.fetch_or(0x80, std::memory_order_release);
            }
        }
        return false;
    }

    outByte = rxBuffer[tail & kRxBufferMask];
    const uint32_t nextTail = tail + 1;
    rxTail.store(nextTail, std::memory_order_release);
    if (nextTail == head) {
        // Re-check rxHead after clearing bit 7 to avoid losing a concurrent producer push.
        statusReg.fetch_and(0x7F, std::memory_order_seq_cst);
        if (rxHead.load(std::memory_order_seq_cst) != nextTail) {
            statusReg.fetch_or(0x80, std::memory_order_release);
        }
    }
    return true;
}

}  // namespace Hardware

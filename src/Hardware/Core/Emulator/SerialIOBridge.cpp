#include "Hardware/Core/Emulator/SerialIOBridge.h"

#include <algorithm>

#include "Hardware/Comm/ACIA.h"
#include "Hardware/Comm/ESP8266/ESP8266.h"
#include "Hardware/Core/HardwareConstants.h"
#include "Hardware/Core/ISerializable.h"
#include "Hardware/Core/MemoryMap.h"

namespace Core {

void SerialIOBridge::Clear() {
    std::lock_guard<std::mutex> lock(bufferMutex);
    head = 0;
    tail = 0;
    count = 0;
    pendingFlags.fetch_and(static_cast<uint8_t>(~static_cast<unsigned>(kFlagHasInput)), std::memory_order_relaxed);
    baudDelay = 0;
}

void SerialIOBridge::InjectKey(char key) {
    if (key == '\n') {
        key = '\r';
    }

    std::lock_guard<std::mutex> lock(bufferMutex);
    if (count < inputBuffer.size()) {
        inputBuffer[tail] = key;
        tail = (tail + 1U) & (BUFFER_SIZE - 1U);
        ++count;
        pendingFlags.fetch_or(kFlagHasInput, std::memory_order_relaxed);
    }
}

void SerialIOBridge::InjectText(std::string_view text) {
    if (text.empty()) {
        return;
    }

    std::lock_guard<std::mutex> lock(bufferMutex);
    for (size_t i = 0; i < text.size() && count < inputBuffer.size(); ++i) {
        char c = text[i];
        if (c == '\0') {
            continue;
        }
        if (c == '\r') {
            if (i + 1 < text.size() && text[i + 1] == '\n') {
                ++i;
            }
            c = '\r';
        } else if (c == '\n') {
            c = '\r';
        }
        inputBuffer[tail] = c;
        tail = (tail + 1U) & (BUFFER_SIZE - 1U);
        ++count;
    }

    if (count > 0) {
        pendingFlags.fetch_or(kFlagHasInput, std::memory_order_relaxed);
    }
}

void SerialIOBridge::ProcessSerialInput(Hardware::ACIA& acia, int targetIps, std::atomic<bool>& pendingInterruptAny, Hardware::ESP8266* esp8266) {
    const uint8_t flags = pendingFlags.load(std::memory_order_relaxed);
    const bool hasKeyInput = (flags & kFlagHasInput) != 0U;
    const bool hasEspInput = ((flags & kFlagEspBridge) != 0U) && (esp8266 != nullptr) && esp8266->HasRxData();
    if (!hasKeyInput && !hasEspInput) {
        return;
    }

    if (baudDelay > 0 || !acia.CanReceive()) {
        return;
    }

    Hardware::Byte chr = 0;
    bool gotByte = false;
    if (hasKeyInput) {
        std::lock_guard<std::mutex> lock(bufferMutex);
        if (count > 0) {
            chr = static_cast<Hardware::Byte>(inputBuffer[head]);
            head = (head + 1U) & (BUFFER_SIZE - 1U);
            --count;
            gotByte = true;
        }
        if (count == 0) {
            pendingFlags.fetch_and(static_cast<uint8_t>(~static_cast<unsigned>(kFlagHasInput)), std::memory_order_relaxed);
        }
    } else if (hasEspInput) {
        if (esp8266->TryPopRxByte(chr)) {
            gotByte = true;
            const char ch = static_cast<char>(chr);
            esp8266->RecordTraffic(Hardware::TrafficDirection::RX, Hardware::TrafficChannel::ATResponse, -1,
                                   "ESP8266 -> ACIA", std::string_view(&ch, 1));
        }
    }

    if (gotByte) {
        acia.ReceiveData(chr);
        if (acia.HasIRQ()) {
            pendingInterruptAny.store(true, std::memory_order_relaxed);
        }

        int baudRate = acia.GetBaudRate();
        if (baudRate <= 0) {
            baudRate = 19200;
        }
        int ips = targetIps;
        if (ips <= 0) {
            ips = Hardware::kDefaultCpuClockHz;
        }
        int frameBits = acia.GetFrameBits();
        if (frameBits <= 0) {
            frameBits = 10;
        }
        if (ips != cachedTargetIps || baudRate != cachedBaudRate || frameBits != cachedFrameBits) {
            cachedTargetIps = ips;
            cachedBaudRate = baudRate;
            cachedFrameBits = frameBits;
            cachedBaudDelay = static_cast<int>((static_cast<int64_t>(ips) * frameBits) / baudRate);
            if (cachedBaudDelay <= 0) {
                cachedBaudDelay = 1;
            }
        }
        baudDelay = cachedBaudDelay;
    }
}

void SerialIOBridge::ForwardOutputIfBridged(char c, Hardware::ESP8266& esp8266) {
    if (!IsACIAESPBridge()) {
        return;
    }
    esp8266.RecordTraffic(Hardware::TrafficDirection::TX, Hardware::TrafficChannel::ATCommand, -1,
                          "ACIA -> ESP8266", std::string_view(&c, 1));
    esp8266.Write(Hardware::DefaultMap::ESP_START, static_cast<uint8_t>(c));
}

void SerialIOBridge::SerializeBuffer(std::ostream& out) const {
    std::lock_guard<std::mutex> lock(bufferMutex);
    auto qSize = static_cast<uint32_t>(count);
    Hardware::ISerializable::Serialize(out, qSize);
    if (count > 0) {
        const size_t firstChunk = std::min(count, BUFFER_SIZE - head);
        out.write(&inputBuffer[head], static_cast<std::streamsize>(firstChunk));
        if (count > firstChunk) {
            out.write(inputBuffer.data(), static_cast<std::streamsize>(count - firstChunk));
        }
    }
}

bool SerialIOBridge::DeserializeBuffer(std::istream& inStream) {
    uint32_t qSize = 0;
    Hardware::ISerializable::Deserialize(inStream, qSize);
    if (!inStream || qSize > 10ULL * 1024 * 1024) {
        return false;
    }
    std::lock_guard<std::mutex> lock(bufferMutex);
    head = 0;
    tail = 0;
    count = 0;
    const size_t toRead = std::min<size_t>(qSize, BUFFER_SIZE);
    if (toRead > 0) {
        inStream.read(inputBuffer.data(), static_cast<std::streamsize>(toRead));
        count = toRead;
        tail = toRead & (BUFFER_SIZE - 1U);
    }
    if (qSize > toRead) {
        inStream.ignore(static_cast<std::streamsize>(qSize - toRead));
    }
    if (count > 0) {
        pendingFlags.fetch_or(kFlagHasInput, std::memory_order_relaxed);
    } else {
        pendingFlags.fetch_and(static_cast<uint8_t>(~static_cast<unsigned>(kFlagHasInput)), std::memory_order_relaxed);
    }
    return static_cast<bool>(inStream);
}

} // namespace Core


#include "Hardware/Comm/ESP8266/ESP8266.h"

#include <gtest/gtest.h>

#include "Hardware/Core/Bus.h"
#include "Hardware/Core/Emulator/Emulator.h"
#include "Hardware/Memory/RAM.h"

using namespace Hardware;

class ESP8266_Test : public ::testing::Test {
   public:
    Bus bus;
    RAM ram{0x10000};
    ESP8266 esp;

    void SetUp() override {
        bus.RegisterDevice(0x0000, 0xFFFF, &ram, true, false);
        bus.RegisterDevice(0x5004, 0x5007, &esp, true, true);
        esp.Reset();
    }

    void SendString(const std::string& str) {
        for (char c : str) {
            bus.Write(0x5004, static_cast<Byte>(c));
        }
    }

    std::string ReadResponse() {
        std::string res;
        while ((bus.Read(0x5005) & 0x80) != 0) {
            res += static_cast<char>(bus.Read(0x5004));
        }
        return res;
    }
};

TEST_F(ESP8266_Test, ATCommandAndSnifferLog) {
    SendString("AT\r\n");
    std::string resp = ReadResponse();
    EXPECT_NE(resp.find("OK"), std::string::npos);

    auto log = esp.GetTrafficLog();
    EXPECT_GE(log.size(), 2U);

    bool foundTx = false;
    bool foundRx = false;
    for (const auto& pkt : log) {
        if (pkt.direction == TrafficDirection::TX && pkt.tag == "AT") {
            foundTx = true;
            EXPECT_EQ(pkt.channel, TrafficChannel::ATCommand);
        }
        if (pkt.direction == TrafficDirection::RX && pkt.payload.find("OK") != std::string::npos) {
            foundRx = true;
            EXPECT_EQ(pkt.channel, TrafficChannel::ATResponse);
        }
    }
    EXPECT_TRUE(foundTx);
    EXPECT_TRUE(foundRx);
}

TEST_F(ESP8266_Test, CWJAPCommand) {
    SendString("AT+CWJAP=\"TestNet\",\"testpass\"\r\n");
    std::string resp = ReadResponse();
    EXPECT_NE(resp.find("OK"), std::string::npos);

    auto log = esp.GetTrafficLog();
    bool foundJap = false;
    for (const auto& pkt : log) {
        if (pkt.direction == TrafficDirection::TX && pkt.payload.find("CWJAP") != std::string::npos) {
            foundJap = true;
            break;
        }
    }
    EXPECT_TRUE(foundJap);
}

TEST_F(ESP8266_Test, SnifferPauseAndClear) {
    SendString("AT\r\n");
    ReadResponse();
    EXPECT_FALSE(esp.GetTrafficLog().empty());

    esp.ClearTrafficLog();
    EXPECT_TRUE(esp.GetTrafficLog().empty());

    esp.SetSnifferPaused(true);
    EXPECT_TRUE(esp.IsSnifferPaused());

    SendString("AT\r\n");
    ReadResponse();
    EXPECT_TRUE(esp.GetTrafficLog().empty());

    esp.SetSnifferPaused(false);
    SendString("AT\r\n");
    ReadResponse();
    EXPECT_FALSE(esp.GetTrafficLog().empty());
}

TEST_F(ESP8266_Test, ACIAESPBridge) {
    Core::Emulator emu;
    emu.SetESPEnabled(true);
    emu.SetACIAESPBridge(true);
    EXPECT_TRUE(emu.IsACIAESPBridge());

    bool callbackFired = false;
    emu.SetOutputCallback([&](char c) {
        if (c == 'T') {
            callbackFired = true;
        }
    });

    auto& espRef = emu.GetESP8266();
    espRef.ClearTrafficLog();

    emu.GetMem().Write(0x5002, 0x01);
    emu.GetMem().Write(0x5003, 0x00);

    for (char c : std::string("AT\r\n")) {
        emu.GetMem().Write(0x5000, static_cast<Byte>(c));
        for (int i = 0; i < 1000; ++i) {
            emu.GetACIA().Clock(1000000);
        }
    }

    EXPECT_TRUE(callbackFired);

    auto log = espRef.GetTrafficLog();
    bool foundAciaTx = false;
    for (const auto& pkt : log) {
        if (pkt.tag == "ACIA -> ESP8266") {
            foundAciaTx = true;
            break;
        }
    }
    EXPECT_TRUE(foundAciaTx);
}

TEST_F(ESP8266_Test, ACIAESPBridgeFlowControlNoOverrun) {
    Core::Emulator emu;
    emu.SetESPEnabled(true);
    emu.SetACIAESPBridge(true);
    emu.GetMem().Write(0x5002, ACIA_CMD_DTR);
    emu.GetMem().Write(0x5003, 0x1F);

    const std::string payload = "0123456789abcdef0123456789abcdef0123456789abcdef0123456789abcdef";
    const std::string expected = "+IPD,64:" + payload;
    emu.GetESP8266().EnqueueIPD(0, payload.data(), payload.size());

    for (int i = 0; i < 5000; ++i) {
        emu.Step<false>();
    }

    Byte initialStatus = emu.GetMem().Read(0x5001);
    EXPECT_NE(initialStatus & ACIA_STATUS_RDRF, 0);
    EXPECT_EQ(initialStatus & ACIA_STATUS_OVRN, 0);

    std::string received;
    received += static_cast<char>(emu.GetMem().Read(0x5000));
    EXPECT_EQ(received, "+");

    int safetySteps = 0;
    while (received.size() < expected.size() && safetySteps < 500000) {
        Byte status = emu.GetMem().Read(0x5001);
        EXPECT_EQ(status & ACIA_STATUS_OVRN, 0);
        if ((status & ACIA_STATUS_RDRF) != 0) {
            received += static_cast<char>(emu.GetMem().Read(0x5000));
            for (int delay = 0; delay < 2000; ++delay) {
                emu.Step<false>();
                ++safetySteps;
            }
        } else {
            emu.Step<false>();
            ++safetySteps;
        }
    }

    EXPECT_EQ(received, expected);
}

TEST_F(ESP8266_Test, HTTPClientCommandSyntax) {
    esp.ClearTrafficLog();
    SendString("AT+HTTPCLIENT=2,0,\"https://httpbin.org/get\"\r\n");

    auto log = esp.GetTrafficLog();
    bool foundCmd = false;
    for (const auto& pkt : log) {
        if (pkt.direction == TrafficDirection::TX && pkt.payload.find("AT+HTTPCLIENT") != std::string::npos) {
            foundCmd = true;
            break;
        }
    }
    EXPECT_TRUE(foundCmd);
}

TEST(ATHandlerTest, DeterministicStandalone) {
    ATHandler handler;
    handler.ProcessCommand("AT\r\n");
    EXPECT_NE(handler.GetLastResponse().find("OK"), std::string::npos);

    handler.ProcessCommand("AT+CWMODE=1\r\n");
    EXPECT_EQ(handler.GetCWMode(), CWMode::Station);

    handler.ProcessCommand("AT+CWJAP=\"MyWifi\",\"pass123\"\r\n");
    EXPECT_TRUE(handler.IsWifiConnected());
    EXPECT_EQ(handler.GetConnectedSSID(), "MyWifi");

    handler.ProcessCommand("AT+CWQAP\r\n");
    EXPECT_FALSE(handler.IsWifiConnected());
}

TEST(NetworkTrafficLoggerTest, LazyStartCoalescingWrapAndClear) {
    NetworkTrafficLogger logger;
    EXPECT_EQ(logger.GetVersion(), 0U);
    EXPECT_TRUE(logger.GetTrafficLog().empty());

    uint64_t seenVersion = 0U;
    std::vector<TrafficPacket> snapshot;
    EXPECT_FALSE(logger.GetTrafficLogIfChanged(seenVersion, snapshot));

    // Consecutive 1-byte entries on the same channel/tag within 5 ms coalesce
    logger.Record(TrafficDirection::TX, TrafficChannel::ATCommand, -1, "ACIA -> ESP8266", "A");
    logger.Record(TrafficDirection::TX, TrafficChannel::ATCommand, -1, "ACIA -> ESP8266", "T");
    logger.Record(TrafficDirection::TX, TrafficChannel::ATCommand, -1, "ACIA -> ESP8266", "\r");
    logger.Record(TrafficDirection::TX, TrafficChannel::ATCommand, -1, "ACIA -> ESP8266", "\n");
    EXPECT_TRUE(logger.GetTrafficLogIfChanged(seenVersion, snapshot));
    ASSERT_EQ(snapshot.size(), 1U);
    EXPECT_EQ(snapshot[0].payload, "AT\r\n");
    EXPECT_FALSE(logger.GetTrafficLogIfChanged(seenVersion, snapshot));

    // Multi-byte entry or different tag must start a new packet
    logger.Record(TrafficDirection::RX, TrafficChannel::ATResponse, -1, "ESP8266", "OK");
    EXPECT_EQ(logger.GetTrafficLog().size(), 2U);

    logger.ClearTrafficLog();
    EXPECT_TRUE(logger.GetTrafficLog().empty());
    EXPECT_GT(logger.GetVersion(), seenVersion);

    // Push an oversized payload then wrap the 512-entry ring to exercise slot replacement
    const std::string bigPayload(8192U, 'Z');
    logger.Record(TrafficDirection::NetRX, TrafficChannel::DataPayload, 0, "BIG", bigPayload);
    for (int i = 0; i < 512; ++i) {
        logger.Record(TrafficDirection::TX, TrafficChannel::ATCommand, -1, "OK", "ok");
    }
    const auto wrapped = logger.GetTrafficLog();
    EXPECT_EQ(wrapped.size(), 512U);
    EXPECT_EQ(wrapped.front().payload, "ok");
    EXPECT_EQ(wrapped.back().payload, "ok");
}

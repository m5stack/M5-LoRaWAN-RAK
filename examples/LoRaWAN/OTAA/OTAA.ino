/*
 * SPDX-FileCopyrightText: 2024 M5Stack Technology CO LTD
 *
 * SPDX-License-Identifier: MIT
 */

#include <M5Unified.h>
#include "rak3172_lorawan.hpp"

// U184-AS923. Check local channel, antenna, power and airtime limits before enabling TX.
// Disable any saved auto-join on the module. This switch only controls the sketch.
constexpr bool kEnableTx        = false;
constexpr uint8_t kDataRate     = 4;  // AS923 DR4: SF8, 125 kHz
constexpr uint8_t kTxPowerIndex = 7;  // AS923: nominal 2 dBm EIRP

// Replace the placeholders with hexadecimal OTAA credentials.
#define DEVEUI "****************"
#define APPEUI "****************"
#define APPKEY "********************************"
#define TX     21
#define RX     22

RAK3172LoRaWAN lorawan;
bool radioReady    = false;
bool joinRequested = false;

bool matchesSetting(String value, int expected)
{
    value.trim();
    return value == String(expected);
}

bool radioSettingsMatch()
{
    String band = lorawan.getBAND();
    band.trim();
    return (band == AS923_1_JP_LBT || band == AS923_1 || band == "8-1") &&
           matchesSetting(lorawan.getCommand("AT+LBT=?"), 1) && matchesSetting(lorawan.getADR(), 0) &&
           matchesSetting(lorawan.getCommand("AT+DR=?"), kDataRate) &&
           matchesSetting(lorawan.getOutPower(), kTxPowerIndex);
}

void joinCallback(bool status)
{
    if (status) {
        Serial.println("[LoRaWAN] Join network successful!");
        Serial.println("Device EUI: " + String(DEVEUI));
    } else {
        joinRequested = false;
        Serial.println("[LoRaWAN] Join network failed!");
    }
}

void errorCallback(char* error)
{
    Serial.print("[LoRaWAN] Error: ");
    Serial.println(error);
}

void setup()
{
    M5.begin();
    Serial.begin(115200);
    if (!kEnableTx) {
        Serial.println("TX disabled. Set the OTAA credentials and kEnableTx to start.");
        return;
    }
    if (!checkString(DEVEUI, 16) || !checkString(APPEUI, 16) || !checkString(APPKEY, 32)) {
        Serial.println("Invalid OTAA credentials. Check DEVEUI, APPEUI and APPKEY.");
        return;
    }

    // RUI3 uses AS923-1 with a separate listen-before-talk (LBT) setting.
    // Disable adaptive data rate to keep the selected uplink power and DR.
    if (!lorawan.init(&Serial2, RX, TX, RAK3172_BPS_115200) || !lorawan.setBAND(AS923_1) ||
        !lorawan.setOTAA(DEVEUI, APPEUI, APPKEY) || !lorawan.setMode(CLASS_A) || !lorawan.setLBT(true) ||
        !lorawan.setADR(false) || !lorawan.setDR(kDataRate) || !lorawan.setOutPower(kTxPowerIndex) ||
        !lorawan.setLinkCheck(ALLWAYS_LINKCHECK)) {
        Serial.println("OTAA setup failed. Sending disabled.");
        return;
    }

    lorawan.onJoin(joinCallback);
    lorawan.onError(errorCallback);
    radioReady = true;
    Serial.println("OTAA ready. Press A to join, then B to send.");
}

void loop()
{
    M5.update();
    if (!radioReady) {
        return;
    }
    if (Serial2.available()) {
        lorawan.update();
    }
    if (M5.BtnA.wasReleased()) {
        if (!matchesSetting(lorawan.getNetworkState(), 0)) {
            Serial.println("Already joined or unable to read network state.");
            return;
        }
        if (!radioSettingsMatch()) {
            Serial.println("Cannot verify radio settings. Join skipped.");
            return;
        }
        // Request one join without auto-join on power-up.
        joinRequested = lorawan.join(true, false, 8, 0);
        Serial.println(joinRequested ? "Join requested." : "Join request failed.");
    } else if (M5.BtnB.wasReleased()) {
        if (!joinRequested || !matchesSetting(lorawan.getNetworkState(), 1)) {
            Serial.println("Join the network before sending.");
            return;
        }
        if (!radioSettingsMatch()) {
            Serial.println("Cannot verify radio settings. Uplink skipped.");
            return;
        }
        String data = "UPlink LoRaWAN Frame: " + String(millis());
        if (lorawan.send(data)) {
            Serial.println("Uplink accepted by module.");
        } else {
            Serial.println("Uplink request failed.");
        }
    }
    if (lorawan.available()) {
        std::vector<lorawan_frame_t> frames = lorawan.read();
        for (int i = 0; i < frames.size(); i++) {
            Serial.print("RSSI: ");
            Serial.println(frames[i].rssi);
            Serial.print("SNR: ");
            Serial.println(frames[i].snr);
            Serial.print("LEN: ");
            Serial.println(frames[i].len);
            Serial.print("PORT: ");
            Serial.println(frames[i].port);
            Serial.print("UNITCAST: ");
            Serial.println(frames[i].unicast);
            Serial.print("Payload: ");
            for (uint8_t j = 0; j < frames[i].len; j++) {
                Serial.printf("%02X", frames[i].payload[j]);
            }
            Serial.println();
        }
        lorawan.flush();
    }
}

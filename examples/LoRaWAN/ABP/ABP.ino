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

// Replace the placeholders with hexadecimal ABP credentials.
#define DEVADDR "********"
#define APPSKEY "********************************"
#define NWKSKEY "********************************"
#define TX      5
#define RX      6

RAK3172LoRaWAN lorawan;
bool radioReady = false;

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
        Serial.println("TX disabled. Set the ABP credentials and kEnableTx to start.");
        return;
    }
    if (!checkString(DEVADDR, 8) || !checkString(NWKSKEY, 32) || !checkString(APPSKEY, 32)) {
        Serial.println("Invalid ABP credentials. Check DEVADDR, NWKSKEY and APPSKEY.");
        return;
    }

    // RUI3 uses AS923-1 with a separate listen-before-talk (LBT) setting.
    // Disable adaptive data rate to keep the selected uplink power and DR.
    if (!lorawan.init(&Serial2, RX, TX, RAK3172_BPS_115200) || !lorawan.setBAND(AS923_1) ||
        !lorawan.setABP(DEVADDR, NWKSKEY, APPSKEY) || !lorawan.setMode(CLASS_C) || !lorawan.setLBT(true) ||
        !lorawan.setADR(false) || !lorawan.setDR(kDataRate) || !lorawan.setOutPower(kTxPowerIndex) ||
        !lorawan.setLinkCheck(ALLWAYS_LINKCHECK)) {
        Serial.println("ABP setup failed. Sending disabled.");
        return;
    }

    lorawan.onError(errorCallback);
    radioReady = true;
    Serial.println("ABP ready. Press A to send.");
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
        if (!radioSettingsMatch()) {
            Serial.println("Cannot verify radio settings. Uplink skipped.");
            return;
        }
        String data = "UPlink LoRaWAN Frame: " + String(millis());
        Serial.print("[Info] Attempting to send data: ");
        Serial.println(data);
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
            Serial.print("UNICAST: ");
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

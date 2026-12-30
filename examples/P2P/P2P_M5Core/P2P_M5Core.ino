/*
 * SPDX-FileCopyrightText: 2025 M5Stack Technology CO LTD
 *
 * SPDX-License-Identifier: MIT
 *
 * @Hardwares: M5Core Basic v2.7+ Unit LoRaWAN CN470、EU868、US915 、AS923
 * @Dependent Library:
 * M5Unified@^0.2.5: https://github.com/m5stack/M5Unified
 * M5-LoRaWAN-RAK:https://github.com/m5stack/M5-LoRaWAN-RAK
 */

#include <M5Unified.h>
#include "rak3172_p2p.hpp"

// Defaults for U184-AS923. Match the frequency and SF on both units.
// Before enabling TX, check the approved channel, antenna, power and airtime.
// This P2P example does not implement listen-before-talk or track airtime.
constexpr bool kEnableTx      = false;
constexpr long kFrequencyHz   = 923200000L;
constexpr int kPowerDbm       = 5;
constexpr int kCodingRate     = 0;  // 4/5
constexpr int kPreambleLength = 8;

RAK3172P2P lora;
bool radioReady = false;
int msgCount    = 0;

bool matchesSetting(String value, long expected)
{
    value.trim();
    return value == String(expected);
}

bool applySettings(int sf)
{
    // Stop continuous reception before changing the radio settings.
    if (!lora.setMode(P2P_RX_MODE, 0)) {
        return false;
    }

    // RUI3 reports bandwidth in kHz or as an index (0 = 125 kHz).
    String bw = lora.getCommand("AT+PBW=?");
    bw.trim();
    const bool indexed = bw.length() == 1 && isDigit(bw[0]);
    if (!indexed && bw != "125" && bw != "250" && bw != "500") {
        return false;
    }
    const int bw125 = indexed ? 0 : 125;
    if (!lora.config(kFrequencyHz, sf, bw125, kCodingRate, kPreambleLength, kPowerDbm)) {
        return false;
    }

    if (!kEnableTx) {
        return lora.setMode(P2P_RX_MODE, 65534);  // Continuous RX only.
    }

    return matchesSetting(lora.getFreq(), kFrequencyHz) && matchesSetting(lora.getSpreadingFactor(), sf) &&
           matchesSetting(lora.getCommand("AT+PBW=?"), bw125) && matchesSetting(lora.getOutPower(), kPowerDbm) &&
           lora.setMode(P2P_TX_RX_MODE);
}

void LoRaLoopTask(void* arg)
{
    while (1) {
        lora.update();
        vTaskDelay(5);
    }
}

void beep()
{
    M5.Speaker.tone(2000, 100);
    while (M5.Speaker.isPlaying()) {
        M5.update();
    }
}

void configureRadio(int sf)
{
    radioReady = applySettings(sf);
    if (!radioReady) {
        Serial.println("P2P setup failed. Sending disabled.");
        return;
    }
    Serial.printf("SF%d, 125 kHz, %s\n", sf, kEnableTx ? "TX/RX" : "receive only");
    beep();
}

void setup()
{
    M5.begin();
    M5.Speaker.begin();
    while (!lora.init(&Serial2, 22, 21, RAK3172_BPS_115200)) {
        delay(1000);
    }

    configureRadio(8);
    xTaskCreate(LoRaLoopTask, "LoRaLoopTask", 1024 * 10, NULL, 2, NULL);
}

void loop()
{
    M5.update();
    if (M5.BtnB.wasReleased()) {
        configureRadio(7);
    } else if (M5.BtnC.wasReleased()) {
        configureRadio(8);
    } else if (kEnableTx && radioReady && M5.BtnA.wasReleased()) {
        String message = "Hello World: " + String(msgCount);
        if (lora.print(message.c_str())) {
            beep();
            Serial.println("Sending " + message);
            msgCount++;
        }
    }
    if (lora.available()) {
        std::vector<p2p_frame_t> frames = lora.read();
        for (int i = 0; i < frames.size(); i++) {
            beep();
            Serial.print("RSSI: ");
            Serial.print(frames[i].rssi);
            Serial.print(" SNR: ");
            Serial.print(frames[i].snr);
            Serial.print(" LEN: ");
            Serial.print(frames[i].len);
            Serial.print(" Payload: ");
            for (uint8_t j = 0; j < frames[i].len; j++) {
                Serial.printf("%02X", frames[i].payload[j]);
            }
            Serial.println();
        }
        lora.flush();
    }
}

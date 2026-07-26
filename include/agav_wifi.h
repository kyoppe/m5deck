#pragma once

#include <Arduino.h>
#include <M5GFX.h>

// Load saved creds from NVS, else fallback SSID/pass. Blocks up to timeoutMs.
bool agavWifiConnectBoot(const char *fallbackSsid, const char *fallbackPass,
                         uint32_t timeoutMs);

bool agavWifiIsConnected();

// Device-specific setup AP name, e.g. M5Deck-C294.
void agavWifiApName(char *out, size_t outLen);

// WIFI:T:WPA;S:...;P:...;; payload for QR join.
void agavWifiApQrPayload(char *out, size_t outLen, const char *apSsid,
                         const char *apPass);

// Blocking setup UI + captive portal. Returns true if STA connected.
bool agavWifiRunConfigPortal(M5Canvas &canvas, const char *apPass,
                             uint32_t portalTimeoutSec);

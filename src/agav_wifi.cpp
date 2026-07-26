#include "agav_wifi.h"

#include <M5Unified.h>
#include <Preferences.h>
#include <WiFi.h>
#include <WiFiManager.h>

#include "agav_brand.h"
#include "secrets.h"

#ifndef WIFI_SETUP_AP_PASS
#define WIFI_SETUP_AP_PASS "m5deck-setup"
#endif

static constexpr char kPrefsNs[] = "m5wifi";
static constexpr char kKeySaved[] = "saved";
static constexpr char kKeySsid[] = "ssid";
static constexpr char kKeyPass[] = "pass";

static WiFiManager s_wm;

static void appendWifiQrEscaped(const char *in, char *out, size_t outLen) {
  size_t n = 0;
  for (const char *p = in; *p && n + 2 < outLen; p++) {
    if (*p == '\\' || *p == ';' || *p == ',' || *p == '"') {
      out[n++] = '\\';
    }
    out[n++] = *p;
  }
  out[n] = '\0';
}

static bool loadSavedCredentials(char *ssid, size_t ssidLen, char *pass,
                                 size_t passLen) {
  Preferences prefs;
  if (!prefs.begin(kPrefsNs, true)) return false;
  const bool saved = prefs.getBool(kKeySaved, false);
  if (!saved) {
    prefs.end();
    return false;
  }
  const String s = prefs.getString(kKeySsid, "");
  const String p = prefs.getString(kKeyPass, "");
  prefs.end();
  if (s.length() == 0) return false;
  snprintf(ssid, ssidLen, "%s", s.c_str());
  snprintf(pass, passLen, "%s", p.c_str());
  return true;
}

static void saveCredentials(const char *ssid, const char *pass) {
  if (!ssid || !ssid[0]) return;
  Preferences prefs;
  if (!prefs.begin(kPrefsNs, false)) return;
  prefs.putString(kKeySsid, ssid);
  prefs.putString(kKeyPass, pass ? pass : "");
  prefs.putBool(kKeySaved, true);
  prefs.end();
  Serial.printf("wifi saved ssid=%s\n", ssid);
}

static void onWifiSaveConfig() {
  saveCredentials(WiFi.SSID().c_str(), WiFi.psk().c_str());
}

static void drawWifiSetupScreen(M5Canvas &c, const char *apSsid,
                                const char *apPass, const char *statusLine,
                                int apClients) {
  const int W = c.width();
  const int H = c.height();
  c.fillScreen(AGAV_BG);

  c.setFont(&fonts::FreeSansBold12pt7b);
  c.setTextSize(1.0f);
  c.setTextDatum(top_center);
  c.setTextColor(AGAV_SAND, AGAV_BG);
  c.drawString("Wi-Fi Setup", W / 2, 8);

  char qrPayload[128];
  agavWifiApQrPayload(qrPayload, sizeof(qrPayload), apSsid, apPass);
  constexpr int kQrSize = 104;
  c.qrcode(qrPayload, 10, 38, kQrSize, 2, true);

  c.setFont(&fonts::Font2);
  c.setTextSize(1.0f);
  c.setTextDatum(top_left);
  c.setTextColor(AGAV_INK, AGAV_BG);
  c.drawString(apSsid, 126, 42);
  c.setTextColor(AGAV_INK_MUTED, AGAV_BG);
  c.drawString(apPass, 126, 60);
  c.drawString("Scan QR or join AP", 126, 86);
  c.drawString("Configure home Wi-Fi", 126, 104);

  char clients[32];
  snprintf(clients, sizeof(clients), "phones: %d", apClients);
  c.drawString(clients, 126, 126);

  c.setTextDatum(bottom_center);
  c.setTextColor(AGAV_INK_MUTED, AGAV_BG);
  c.drawString(statusLine, W / 2, H - 26);
  c.drawString("A: cancel", W / 2, H - 6);
  c.pushSprite(0, 0);
}

void agavWifiApName(char *out, size_t outLen) {
  if (!out || outLen == 0) return;
  uint8_t mac[6] = {};
  WiFi.macAddress(mac);
  snprintf(out, outLen, "M5Deck-%02X%02X", mac[4], mac[5]);
}

void agavWifiApQrPayload(char *out, size_t outLen, const char *apSsid,
                         const char *apPass) {
  if (!out || outLen == 0) return;
  char escSsid[48];
  char escPass[64];
  appendWifiQrEscaped(apSsid ? apSsid : "", escSsid, sizeof(escSsid));
  appendWifiQrEscaped(apPass ? apPass : "", escPass, sizeof(escPass));
  snprintf(out, outLen, "WIFI:T:WPA;S:%s;P:%s;;", escSsid, escPass);
}

bool agavWifiConnectBoot(const char *fallbackSsid, const char *fallbackPass,
                         uint32_t timeoutMs) {
  char ssid[64] = {};
  char pass[64] = {};
  const char *useSsid = fallbackSsid;
  const char *usePass = fallbackPass;
  if (loadSavedCredentials(ssid, sizeof(ssid), pass, sizeof(pass))) {
    useSsid = ssid;
    usePass = pass;
    Serial.printf("WiFi connecting (saved) to %s\n", useSsid);
  } else {
    Serial.printf("WiFi connecting (secrets) to %s\n", useSsid);
  }

  WiFi.mode(WIFI_STA);
  WiFi.setAutoReconnect(true);
  WiFi.begin(useSsid, usePass);
  const uint32_t start = millis();
  while (WiFi.status() != WL_CONNECTED && millis() - start < timeoutMs) {
    delay(300);
    Serial.print(".");
  }
  Serial.println();
  return WiFi.status() == WL_CONNECTED;
}

bool agavWifiIsConnected() { return WiFi.status() == WL_CONNECTED; }

bool agavWifiRunConfigPortal(M5Canvas &canvas, const char *apPass,
                             uint32_t portalTimeoutSec) {
  if (!apPass) apPass = WIFI_SETUP_AP_PASS;

  char apSsid[32];
  agavWifiApName(apSsid, sizeof(apSsid));

  WiFi.disconnect(true, true);
  delay(100);

  s_wm.setConfigPortalBlocking(false);
  s_wm.setConfigPortalTimeout(portalTimeoutSec);
  s_wm.setConnectTimeout(20);
  s_wm.setConnectRetries(2);
  s_wm.setBreakAfterConfig(true);
  s_wm.setCaptivePortalEnable(true);
  s_wm.setRestorePersistent(false);
  s_wm.setSaveConfigCallback(onWifiSaveConfig);
  s_wm.setShowInfoUpdate(false);
  s_wm.setShowInfoErase(false);

  const char *status = "Waiting for phone...";
  drawWifiSetupScreen(canvas, apSsid, apPass, status, 0);

  s_wm.startConfigPortal(apSsid, apPass);

  uint32_t lastDraw = 0;
  while (s_wm.getConfigPortalActive()) {
    M5.update();
    if (M5.BtnA.wasPressed()) {
      s_wm.stopConfigPortal();
      break;
    }

    s_wm.process();

    const uint32_t now = millis();
    if (now - lastDraw >= 400) {
      lastDraw = now;
      const int clients = WiFi.softAPgetStationNum();
      status = (clients > 0) ? "Open browser to configure" : "Waiting for phone...";
      drawWifiSetupScreen(canvas, apSsid, apPass, status, clients);
    }
    delay(10);
  }

  s_wm.stopConfigPortal();

  if (WiFi.status() == WL_CONNECTED) {
    Serial.printf("WiFi setup OK: %s\n", WiFi.SSID().c_str());
    return true;
  }
  Serial.println("WiFi setup ended without connection");
  return false;
}

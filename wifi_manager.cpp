#include "wifi_manager.h"
#include "matrix_display.h"
#include "credentials.h"
#include "settings.h"
#include "utility/server_drv.h"   // ServerDrv::getSocket() - free-socket check

extern volatile uint32_t networkHeartbeat;   // watchdog "still alive" (see .ino)

namespace {

const int MAX_SCAN = 20;
ScannedNetwork scanResults[MAX_SCAN];
int scanCount = 0;

bool setupMode = false;
uint32_t lastReconnectAttempt = 0;
uint32_t disconnectedSince = 0;      // 0 = connected (or never tried)
uint32_t setupModeSince = 0;

const uint32_t RECONNECT_INTERVAL_MS   = 30UL * 1000UL;
const uint32_t GIVE_UP_TO_SETUP_MS     = 10UL * 60UL * 1000UL;  // drop to hotspot after 10 min offline
const uint32_t SETUP_RETRY_INTERVAL_MS = 5UL * 60UL * 1000UL;   // from hotspot, re-check every 5 min

struct Candidate {
    const char* ssid;
    const char* pass;
    int32_t rssi;
};

void scanNow() {
    Serial.println("Scanning networks...");
    networkHeartbeat = millis();
    int n = WiFi.scanNetworks();
    scanCount = 0;

    for (int i = 0; i < n && scanCount < MAX_SCAN; i++) {
        String ssid = WiFi.SSID(i);
        if (ssid.length() == 0) continue;

        // Keep only the strongest entry per network name
        int existing = -1;
        for (int j = 0; j < scanCount; j++) {
            if (scanResults[j].ssid == ssid) { existing = j; break; }
        }
        int32_t rssi = WiFi.RSSI(i);
        if (existing >= 0) {
            if (rssi > scanResults[existing].rssi) scanResults[existing].rssi = rssi;
            continue;
        }
        scanResults[scanCount].ssid = ssid;
        scanResults[scanCount].rssi = rssi;
        scanResults[scanCount].open = WiFi.encryptionType(i) == ENC_TYPE_NONE;
        scanCount++;
    }

    // Strongest first
    for (int i = 1; i < scanCount; i++) {
        ScannedNetwork key = scanResults[i];
        int j = i - 1;
        while (j >= 0 && scanResults[j].rssi < key.rssi) {
            scanResults[j + 1] = scanResults[j];
            j--;
        }
        scanResults[j + 1] = key;
    }

    for (int i = 0; i < scanCount; i++) {
        Serial.print("  ");
        Serial.print(scanResults[i].ssid);
        Serial.print(" (");
        Serial.print(scanResults[i].rssi);
        Serial.println(" dBm)");
    }
}

int32_t visibleRssi(const char* ssid) {
    for (int i = 0; i < scanCount; i++) {
        if (scanResults[i].ssid.equals(ssid)) return scanResults[i].rssi;
    }
    return -1000;  // not seen
}

bool tryNetwork(const char* ssid, const char* pass, int attempts) {
    Serial.print("Connecting to: ");
    Serial.println(ssid);

    for (int a = 1; a <= attempts; a++) {
        wifiStatus = WiFi.begin(ssid, pass);
        for (int i = 0; i < 20 && wifiStatus != WL_CONNECTED; i++) {
            networkHeartbeat = millis();   // long but healthy: keep the watchdog fed
            delay(500);
            wifiStatus = WiFi.status();
        }
        if (wifiStatus == WL_CONNECTED) {
            Serial.println("Connected!");
            return true;
        }
        Serial.println("  attempt " + String(a) + " failed: " + getWiFiStatusString(wifiStatus));
    }
    return false;
}

// Try every network we know about that's in range, strongest signal first.
bool connectToKnownNetworks() {
    Candidate candidates[MAX_SAVED_NETWORKS + 2];
    int count = 0;

    for (int i = MAX_SAVED_NETWORKS - 1; i >= 0; i--) {   // newest saved first
        if (settings.networks[i].ssid[0] == '\0') continue;
        candidates[count++] = {settings.networks[i].ssid, settings.networks[i].pass, 0};
    }
    // Networks compiled in from credentials.cpp, as a fallback
    if (ssid[0] != '\0')  candidates[count++] = {ssid, wifiPass, 0};
    if (ssid2[0] != '\0') candidates[count++] = {ssid2, wifiPass, 0};

    if (count == 0) {
        Serial.println("No known WiFi networks");
        return false;
    }

    // Prefer what's actually in range; if the scan found nothing, try them all.
    bool haveScan = scanCount > 0;
    for (int i = 0; i < count; i++) candidates[i].rssi = visibleRssi(candidates[i].ssid);

    // Sort by signal (stable insertion sort keeps saved order for ties)
    for (int i = 1; i < count; i++) {
        Candidate key = candidates[i];
        int j = i - 1;
        while (j >= 0 && candidates[j].rssi < key.rssi) {
            candidates[j + 1] = candidates[j];
            j--;
        }
        candidates[j + 1] = key;
    }

    for (int i = 0; i < count; i++) {
        bool inRange = candidates[i].rssi > -1000;
        if (haveScan && !inRange) continue;

        // Skip duplicates (same SSID saved and in credentials.cpp)
        bool dup = false;
        for (int j = 0; j < i; j++) {
            if (strcmp(candidates[j].ssid, candidates[i].ssid) == 0) { dup = true; break; }
        }
        if (dup) continue;

        if (tryNetwork(candidates[i].ssid, candidates[i].pass, 2)) return true;
    }
    return false;
}

void startSetupHotspot() {
    Serial.println("Starting setup hotspot \"" SETUP_AP_SSID "\"...");
    WiFi.disconnect();
    delay(500);

    wifiStatus = WiFi.beginAP(SETUP_AP_SSID, SETUP_AP_PASS);
    if (wifiStatus != WL_AP_LISTENING) {
        Serial.println("Setup hotspot failed to start: " + getWiFiStatusString(wifiStatus));
    } else {
        Serial.println("Setup hotspot up - join " SETUP_AP_SSID " and open http://" SETUP_AP_IP);
    }
    delay(1000);
    server.begin();
    setupMode = true;
    setupModeSince = millis();
}

}  // namespace

void initializeWiFi() {
    Serial.println("Initializing WiFi...");

    if (WiFi.status() == WL_NO_MODULE) {
        Serial.println("WiFi module not found!");
        return;
    }

    Serial.print("Firmware: ");
    Serial.println(WiFi.firmwareVersion());

    scanNow();

    if (connectToKnownNetworks()) {
        printWiFiStatus();
        showMatrixIPAddress();
        disconnectedSince = 0;
    } else {
        startSetupHotspot();
    }
}

void maintainWiFi() {
    uint32_t now = millis();

    if (setupMode) {
        // Nobody on the hotspot? Every few minutes, look for a known network
        // again (e.g. the router was just rebooting).
        if (WiFi.status() == WL_AP_LISTENING && now - setupModeSince > SETUP_RETRY_INTERVAL_MS) {
            Serial.println("Setup mode: checking for known networks again...");
            WiFi.disconnect();
            delay(500);
            scanNow();
            if (connectToKnownNetworks()) {
                setupMode = false;
                disconnectedSince = 0;
                server.begin();
                printWiFiStatus();
            } else {
                startSetupHotspot();
            }
        }
        return;
    }

    int status = WiFi.status();
    if (status != wifiStatus) {
        Serial.println("WiFi status: " + getWiFiStatusString(wifiStatus) + " -> " + getWiFiStatusString(status));
        wifiStatus = status;
    }
    if (wifiStatus == WL_CONNECTED) {
        disconnectedSince = 0;

        // The WiFi chip has 10 sockets. Connections a browser abandons while
        // the board is busy can stay stuck on the chip; once all 10 are used
        // the web page stops answering even though everything else runs.
        // If no socket is free, reset the WiFi chip and rejoin.
        uint8_t freeSock = ServerDrv::getSocket();
        if (freeSock == NO_SOCKET_AVAIL) {
            Serial.println("WiFi chip is out of sockets - resetting it and rejoining");
            WiFi.end();
            delay(1000);
            scanNow();
            if (connectToKnownNetworks()) {
                server.begin();
                printWiFiStatus();
            }
        }
        return;
    }

    if (disconnectedSince == 0) disconnectedSince = now;
    if (now - lastReconnectAttempt < RECONNECT_INTERVAL_MS) return;
    lastReconnectAttempt = now;

    Serial.println("WiFi disconnected, reconnecting...");
    WiFi.disconnect();
    delay(500);
    scanNow();
    if (connectToKnownNetworks()) {
        disconnectedSince = 0;
        server.begin();
        printWiFiStatus();
    } else if (now - disconnectedSince > GIVE_UP_TO_SETUP_MS) {
        startSetupHotspot();
    }
}

bool isWiFiConnected()    { return !setupMode && wifiStatus == WL_CONNECTED; }
bool isSetupMode()        { return setupMode; }
bool webServerAvailable() { return setupMode || wifiStatus == WL_CONNECTED; }

int getScannedNetworks(ScannedNetwork* out, int maxCount, bool rescan) {
    if (rescan && !setupMode) scanNow();
    int n = min(scanCount, maxCount);
    for (int i = 0; i < n; i++) out[i] = scanResults[i];
    return n;
}

String currentSsid() {
    return isWiFiConnected() ? String(WiFi.SSID()) : String("");
}

void printWiFiStatus() {
    Serial.print("SSID: ");
    Serial.println(WiFi.SSID());
    Serial.print("IP: ");
    Serial.println(WiFi.localIP());
    Serial.print("Signal: ");
    Serial.print(WiFi.RSSI());
    Serial.println(" dBm");
}

String getWiFiStatusString(int status) {
  switch(status) {
    case WL_IDLE_STATUS: return "WL_IDLE_STATUS";
    case WL_NO_SSID_AVAIL: return "WL_NO_SSID_AVAIL (Network not found)";
    case WL_SCAN_COMPLETED: return "WL_SCAN_COMPLETED";
    case WL_CONNECTED: return "WL_CONNECTED";
    case WL_CONNECT_FAILED: return "WL_CONNECT_FAILED (Wrong password?)";
    case WL_CONNECTION_LOST: return "WL_CONNECTION_LOST";
    case WL_DISCONNECTED: return "WL_DISCONNECTED";
    case WL_AP_LISTENING: return "WL_AP_LISTENING";
    case WL_AP_CONNECTED: return "WL_AP_CONNECTED";
    case WL_AP_FAILED: return "WL_AP_FAILED";
    case WL_NO_MODULE: return "WL_NO_MODULE (Hardware issue)";
    default: return "UNKNOWN_STATUS (" + String(status) + ")";
  }
}

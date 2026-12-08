#ifndef WIFI_MANAGER_H
#define WIFI_MANAGER_H

#include <WiFiNINA.h>

// WiFi status and server
extern int wifiStatus;
extern WiFiServer server;

// Setup hotspot shown when no known network is in range
#define SETUP_AP_SSID "LEDMATRIX"
#define SETUP_AP_PASS "matrix123"     // 8+ chars, WPA2; shown on the matrix
#define SETUP_AP_IP   "192.168.4.1"

struct ScannedNetwork {
    String ssid;
    int32_t rssi;
    bool open;
};

// Boot: try saved networks (strongest first), then credentials.cpp, then
// fall back to the setup hotspot.
void initializeWiFi();

// Called every few seconds from the network task: reconnects after drops,
// and from setup mode periodically re-checks for a known network.
void maintainWiFi();

bool isWiFiConnected();
bool isSetupMode();              // running the setup hotspot
bool webServerAvailable();       // connected, or hotspot up

// Networks seen in the last scan (strongest first). rescan=true scans again
// (only possible while not in setup mode).
int getScannedNetworks(ScannedNetwork* out, int maxCount, bool rescan);

String currentSsid();
void printWiFiStatus();
String getWiFiStatusString(int status);

#endif

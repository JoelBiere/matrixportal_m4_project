#ifndef SETTINGS_H
#define SETTINGS_H

#include <Arduino.h>

// Settings that survive a reboot, kept in the last 4 KB sector of the
// MatrixPortal's 2 MB QSPI flash chip (the sketch itself lives in the
// microcontroller's own flash, so this never touches the program).

#define MAX_SAVED_NETWORKS 6
#define SSID_MAX_LEN 32
#define WIFI_PASS_MAX_LEN 63
#define SCREEN_TEXT_MAX_LEN 64

enum ScreenMode : uint8_t {
    MODE_PINNED = 0,   // keep showing one screen
    MODE_CYCLE  = 1    // rotate through the playlist
};

struct SavedNetwork {
    char ssid[SSID_MAX_LEN + 1];
    char pass[WIFI_PASS_MAX_LEN + 1];
};

struct Settings {
    // WiFi networks the board will try, in addition to credentials.cpp
    SavedNetwork networks[MAX_SAVED_NETWORKS];

    // Screen / playlist
    uint8_t  mode;               // ScreenMode
    uint8_t  pinnedWidget;       // WidgetType shown in MODE_PINNED
    uint16_t playlistMask;       // bit n set = WidgetType n is in the rotation
    uint16_t dwellSeconds;       // how long each screen stays up when cycling
    uint8_t  colorIndex;         // solid color screen
    char     text[SCREEN_TEXT_MAX_LEN + 1];  // scrolling text screen
};

extern Settings settings;

// Read from flash (falls back to defaults if nothing valid is stored).
void loadSettings();

// Write to flash. Only called on user actions, so flash wear is a non-issue.
bool saveSettings();

// Saved-network helpers
int  savedNetworkCount();
bool addSavedNetwork(const String& ssid, const String& pass);  // updates if ssid exists
bool forgetSavedNetwork(const String& ssid);

#endif

#include "settings.h"
#include "widgets.h"
#include <Adafruit_SPIFlashBase.h>

Settings settings;

namespace {

const uint32_t SETTINGS_MAGIC   = 0x4D545258;  // "MTRX"
const uint16_t SETTINGS_VERSION = 1;
const uint32_t SECTOR_SIZE      = 4096;

struct StoredBlock {
    uint32_t magic;
    uint16_t version;
    uint16_t length;
    Settings data;
    uint32_t crc;
};

Adafruit_FlashTransport_QSPI flashTransport;
Adafruit_SPIFlashBase flash(&flashTransport);
bool flashReady = false;

uint32_t crc32(const uint8_t* data, size_t len) {
    uint32_t crc = 0xFFFFFFFF;
    for (size_t i = 0; i < len; i++) {
        crc ^= data[i];
        for (int b = 0; b < 8; b++) crc = (crc >> 1) ^ (0xEDB88320 & -(crc & 1));
    }
    return ~crc;
}

void setDefaults() {
    memset(&settings, 0, sizeof(settings));
    settings.mode = MODE_PINNED;
    settings.pinnedWidget = WIDGET_HOLIDAY;
    settings.playlistMask = (1 << WIDGET_CLOCK) | (1 << WIDGET_WEATHER) | (1 << WIDGET_HOLIDAY);
    settings.dwellSeconds = 20;
    settings.colorIndex = 1;
    strncpy(settings.text, "Hello Matrix!", SCREEN_TEXT_MAX_LEN);
}

uint32_t settingsAddress() {
    return flash.size() - SECTOR_SIZE;  // last sector of the chip
}

bool startFlash() {
    if (flashReady) return true;
    flashReady = flash.begin();
    if (!flashReady) Serial.println("Settings: QSPI flash not found - settings won't be saved");
    return flashReady;
}

}  // namespace

void loadSettings() {
    setDefaults();
    if (!startFlash()) return;

    StoredBlock block;
    flash.readBuffer(settingsAddress(), (uint8_t*)&block, sizeof(block));

    bool valid = block.magic == SETTINGS_MAGIC &&
                 block.version == SETTINGS_VERSION &&
                 block.length == sizeof(Settings) &&
                 block.crc == crc32((const uint8_t*)&block.data, sizeof(Settings));

    if (!valid) {
        Serial.println("Settings: none saved yet, using defaults");
        return;
    }

    settings = block.data;

    // Make sure every string is terminated, whatever was in flash
    for (int i = 0; i < MAX_SAVED_NETWORKS; i++) {
        settings.networks[i].ssid[SSID_MAX_LEN] = '\0';
        settings.networks[i].pass[WIFI_PASS_MAX_LEN] = '\0';
    }
    settings.text[SCREEN_TEXT_MAX_LEN] = '\0';
    if (settings.pinnedWidget >= WIDGET_COUNT) settings.pinnedWidget = WIDGET_HOLIDAY;
    if (settings.dwellSeconds < 3) settings.dwellSeconds = 3;

    Serial.print("Settings: loaded, ");
    Serial.print(savedNetworkCount());
    Serial.println(" saved network(s)");
}

bool saveSettings() {
    if (!startFlash()) return false;

    StoredBlock block;
    block.magic = SETTINGS_MAGIC;
    block.version = SETTINGS_VERSION;
    block.length = sizeof(Settings);
    block.data = settings;
    block.crc = crc32((const uint8_t*)&block.data, sizeof(Settings));

    uint32_t addr = settingsAddress();
    if (!flash.eraseSector(addr / SECTOR_SIZE)) {
        Serial.println("Settings: flash erase failed");
        return false;
    }
    flash.writeBuffer(addr, (const uint8_t*)&block, sizeof(block));
    flash.waitUntilReady();

    // Read back to confirm
    StoredBlock check;
    flash.readBuffer(addr, (uint8_t*)&check, sizeof(check));
    bool ok = memcmp(&check, &block, sizeof(block)) == 0;
    Serial.println(ok ? "Settings: saved" : "Settings: verify after save FAILED");
    return ok;
}

int savedNetworkCount() {
    int n = 0;
    for (int i = 0; i < MAX_SAVED_NETWORKS; i++) {
        if (settings.networks[i].ssid[0] != '\0') n++;
    }
    return n;
}

bool addSavedNetwork(const String& ssid, const String& pass) {
    if (ssid.length() == 0 || ssid.length() > SSID_MAX_LEN || pass.length() > WIFI_PASS_MAX_LEN) {
        return false;
    }

    // Update in place if we already know this network
    int slot = -1;
    for (int i = 0; i < MAX_SAVED_NETWORKS; i++) {
        if (ssid.equals(settings.networks[i].ssid)) { slot = i; break; }
    }
    // Otherwise take the first empty slot; if full, drop the oldest (slot 0)
    if (slot < 0) {
        for (int i = 0; i < MAX_SAVED_NETWORKS; i++) {
            if (settings.networks[i].ssid[0] == '\0') { slot = i; break; }
        }
    }
    if (slot < 0) {
        memmove(&settings.networks[0], &settings.networks[1],
                sizeof(SavedNetwork) * (MAX_SAVED_NETWORKS - 1));
        slot = MAX_SAVED_NETWORKS - 1;
    }

    memset(&settings.networks[slot], 0, sizeof(SavedNetwork));
    strncpy(settings.networks[slot].ssid, ssid.c_str(), SSID_MAX_LEN);
    strncpy(settings.networks[slot].pass, pass.c_str(), WIFI_PASS_MAX_LEN);
    return true;
}

bool forgetSavedNetwork(const String& ssid) {
    for (int i = 0; i < MAX_SAVED_NETWORKS; i++) {
        if (ssid.equals(settings.networks[i].ssid)) {
            memset(&settings.networks[i], 0, sizeof(SavedNetwork));
            return true;
        }
    }
    return false;
}

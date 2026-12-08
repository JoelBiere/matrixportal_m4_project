#include "config.h"
#include "wifi_manager.h"
#include "web_server.h"
#include "matrix_display.h"
#include "widgets.h"
#include "settings.h"
#include "Arduino.h"
#include <FreeRTOS_SAMD51.h>
#include <Adafruit_SleepyDog.h>

WiFiServer server(80);
int wifiStatus = WL_IDLE_STATUS;

// Updated by the network task every loop (and during long WiFi operations).
// If it goes quiet for this long, the watchdog reboots the board.
volatile uint32_t networkHeartbeat = 0;
const uint32_t NETWORK_STALL_LIMIT_MS = 90000;

// Display state used by the text / color / rainbow widgets
String displayText = "Hello Matrix!";
uint16_t currentColor = 0;
int scrollPosition = WIDTH;
int patternFrame = 0;

// Forward declarations for FreeRTOS tasks
void displayTask(void *pvParameters);
void networkTask(void *pvParameters);

void setup() {
    Serial.begin(115200);
    while (!Serial && millis() < 3000);

    Serial.println("=== MatrixPortal M4 FreeRTOS Project ===");

    // Initialize hardware first
    initializeMatrix();
    loadSettings();          // saved WiFi networks + screen/playlist choice
    initializeWidgets();
    applyScreenSettings();
    initializeWiFi();        // saved networks -> credentials.cpp -> setup hotspot
    initializeWebServer();

    Serial.println("Hardware initialization complete!");

    // Create high-priority display task (never blocks)
    BaseType_t displayResult = xTaskCreate(
            displayTask,           // Function
            "Display",            // Name
            2048,                 // Stack size (words)
            NULL,                 // Parameters
            3,                    // Priority (higher = more important)
            NULL                  // Handle (we don't need it)
    );

    if (displayResult != pdPASS) {
        Serial.println("Failed to create display task!");
        while(1) delay(1000);
    }

    // Create lower-priority network task (can block for API calls)
    BaseType_t networkResult = xTaskCreate(
            networkTask,          // Function
            "Network",           // Name
            4096,                // Larger stack for network operations
            NULL,                // Parameters
            1,                   // Lower priority than display
            NULL                 // Handle (we don't need it)
    );

    if (networkResult != pdPASS) {
        Serial.println("Failed to create network task!");
        while(1) delay(1000);
    }

    Serial.println("FreeRTOS tasks created successfully!");
    Serial.print("Free heap before scheduler: ");
    Serial.println(xPortGetFreeHeapSize());

    // Start the FreeRTOS scheduler
    Serial.println("Starting FreeRTOS scheduler...");
    vTaskStartScheduler();

    // Should never reach here if scheduler starts successfully
    Serial.println("ERROR: FreeRTOS scheduler failed to start!");
    while(1) {
        Serial.println("Scheduler failure - system halted");
        delay(5000);
    }
}

void loop() {
    // Empty - FreeRTOS handles everything now
    // This should never execute once the scheduler starts
}

// ============================================================================
// HIGH-PRIORITY DISPLAY TASK - Maintains smooth 60 FPS animations
// ============================================================================
void displayTask(void *pvParameters) {
    Serial.println("Display task started!");

    TickType_t xLastWakeTime = xTaskGetTickCount();
    const TickType_t xFrequency = pdMS_TO_TICKS(16); // ~60 FPS (16ms)

    uint32_t frameCount = 0;
    uint32_t lastStatsReport = 0;

    // Hardware watchdog: the board reboots unless it's fed at least every
    // ~16 s. We only feed it while the network task is still making progress,
    // so a wedged WiFi chip (web page "not responding" forever) recovers on its own.
    networkHeartbeat = millis();
    Watchdog.enable(16000);

    while(1) {
        frameCount++;

        // Update display - this is always fast and never blocks
        updateMatrixDisplay();

        uint32_t now = millis();
        uint32_t networkSilentFor = now - networkHeartbeat;
        if (networkSilentFor < NETWORK_STALL_LIMIT_MS) {
            Watchdog.reset();
        }

        // Report performance stats every 5 seconds
        if (now - lastStatsReport > 5000) {
            float fps = frameCount / ((now - lastStatsReport) / 1000.0);
            Serial.printf("Display: %.1f FPS, Free heap: %d bytes\n",
                          fps, xPortGetFreeHeapSize());
            if (networkSilentFor > 10000) {
                Serial.printf("WARNING: network task silent for %lu s\n", networkSilentFor / 1000);
            }
            frameCount = 0;
            lastStatsReport = now;
        }

        // Wait for next frame (maintains consistent 60 FPS)
        vTaskDelayUntil(&xLastWakeTime, xFrequency);
    }
}

// ============================================================================
// LOWER-PRIORITY NETWORK TASK - Handles all blocking network operations
// ============================================================================
void networkTask(void *pvParameters) {
    Serial.println("Network task started!");

    TickType_t lastWiFiCheck = 0;
    const TickType_t wifiCheckInterval = pdMS_TO_TICKS(10000); // 10 seconds

    while(1) {
        TickType_t now = xTaskGetTickCount();
        networkHeartbeat = millis();   // "still alive" for the watchdog

        // WiFi maintenance every 10 seconds: reconnect after drops, or from
        // the setup hotspot periodically look for a known network again
        if ((now - lastWiFiCheck) > wifiCheckInterval) {
            maintainWiFi();
            lastWiFiCheck = now;
        }

        // Widget data (weather, Spotify, Teams...) needs the internet.
        // updateWidgets() keeps its own per-widget timers.
        if (isWiFiConnected()) {
            updateWidgets();
        }

        // The web page works on your network and on the setup hotspot
        if (webServerAvailable()) {
            handleWebClients();
        }

        // Short sleep so the web page stays snappy
        vTaskDelay(pdMS_TO_TICKS(50));
    }
}

// ============================================================================
// FREERTOS ERROR HANDLING
// ============================================================================

//// This function is called if a FreeRTOS API call fails
//extern "C" void vApplicationStackOverflowHook(TaskHandle_t xTask, char *pcTaskName) {
//    Serial.print("STACK OVERFLOW in task: ");
//    Serial.println(pcTaskName);
//    while(1) {
//        digitalWrite(LED_BUILTIN, HIGH);
//        delay(100);
//        digitalWrite(LED_BUILTIN, LOW);
//        delay(100);
//    }
//}
//
//// This function is called if malloc fails
//extern "C" void vApplicationMallocFailedHook(void) {
//    Serial.println("MALLOC FAILED - Out of heap memory!");
//    Serial.print("Free heap: ");
//    Serial.println(xPortGetFreeHeapSize());
//    while(1) {
//        digitalWrite(LED_BUILTIN, HIGH);
//        delay(500);
//        digitalWrite(LED_BUILTIN, LOW);
//        delay(500);
//    }
//}
//
//// Idle task hook - called when no other tasks are running
//extern "C" void vApplicationIdleHook(void) {
//    // Optional: Put CPU in low power mode here
//    // For now, just yield to let other tasks run
//    __WFI(); // Wait for interrupt (low power)
//}
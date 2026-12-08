#include "matrix_display.h"
#include "widgets.h"
#include "config.h"
#include "settings.h"
#include "wifi_manager.h"
#include <Fonts/TomThumb.h>

// Color definitions
uint16_t colors[] = {
  0x0000,  // Black
  0xF800,  // Red
  0x07E0,  // Green
  0x001F,  // Blue
  0xFFE0,  // Yellow
  0xF81F,  // Magenta
  0x07FF,  // Cyan
  0xFFFF   // White
};

const char* colorNames[] = {
  "Black", "Red", "Green", "Blue", "Yellow", "Magenta", "Cyan", "White"
};

// Every widget owns the whole 64x32 panel. Clear, draw the current widget,
// show it once per frame.
void updateMatrixDisplay() {
  static uint32_t lastFrameUpdate = 0;

  // Cap at ~60 FPS
  if (millis() - lastFrameUpdate < 16) {
    return;
  }
  lastFrameUpdate = millis();

  matrix.fillScreen(0);
  if (isSetupMode()) {
    drawSetupScreen();
  } else {
    tickPlaylist();
    drawWidget(currentWidget);
  }
  matrix.show();
}

// Shown while the setup hotspot is running: how to join it and where to go.
//   WiFi setup
//   LEDMATRIX        <- hotspot name
//   matrix123        <- hotspot password
//   192.168.4.1      <- page to open (small font)
void drawSetupScreen() {
  matrix.setTextWrap(false);
  matrix.setTextSize(1);
  matrix.setFont();

  matrix.setTextColor(matrix.color565(255, 190, 0));
  matrix.setCursor(2, 0);
  matrix.print("WiFi setup");

  matrix.setTextColor(matrix.color565(255, 255, 255));
  matrix.setCursor(2, 9);
  matrix.print(SETUP_AP_SSID);

  matrix.setTextColor(matrix.color565(0, 200, 255));
  matrix.setCursor(2, 17);
  matrix.print(SETUP_AP_PASS);

  // TomThumb is a 3x5 font (4 px per char); its cursor y is the baseline
  matrix.setFont(&TomThumb);
  matrix.setTextColor((millis() / 600) % 2 ? matrix.color565(0, 255, 80) : matrix.color565(0, 120, 40));
  matrix.setCursor(2, 31);
  matrix.print(SETUP_AP_IP);
  matrix.setFont();
}

// ---- Full-screen animations --------------------------------------------------

void drawSolidColor() {
  matrix.fillScreen(currentColor);
}

void animatePattern() {
  static uint32_t lastPatternUpdate = 0;

  if (millis() - lastPatternUpdate > 150) {
    patternFrame++;
    lastPatternUpdate = millis();
  }

  for (int x = 0; x < WIDTH; x++) {
    for (int y = 0; y < HEIGHT; y++) {
      int colorIndex = ((x + y + patternFrame) / 8) % 6 + 1;  // Skip black
      uint16_t c = colors[colorIndex];
      int r = ((c >> 11) & 0x1F) >> 1;  // Half brightness
      int g = ((c >> 5) & 0x3F) >> 1;
      int b = (c & 0x1F) >> 1;
      matrix.drawPixel(x, y, matrix.color565(r << 3, g << 2, b << 3));
    }
  }
}

void scrollText() {
  static uint32_t lastTextUpdate = 0;
  const int charWidth = 12;  // text size 2

  if (millis() - lastTextUpdate > 40) {
    scrollPosition--;
    if (scrollPosition < -(int)(displayText.length() * charWidth)) {
      scrollPosition = WIDTH;
    }
    lastTextUpdate = millis();
  }

  matrix.setTextWrap(false);
  matrix.setTextSize(2);
  matrix.setCursor(scrollPosition, (HEIGHT - 16) / 2);
  matrix.setTextColor(matrix.color565(255, 255, 255));
  matrix.print(displayText);
  matrix.setTextSize(1);
}

// ---- Web interface setters ---------------------------------------------------

// Choose the color for the solid-color screen (saved with the settings)
void setSolidColorIndex(int colorIndex) {
  if (colorIndex < 0 || colorIndex >= 8) return;
  settings.colorIndex = colorIndex;
  currentColor = colors[colorIndex];
}

// Choose the text for the scrolling-text screen (saved with the settings)
void setScreenText(const String& text) {
  String t = text.substring(0, SCREEN_TEXT_MAX_LEN);
  strncpy(settings.text, t.c_str(), SCREEN_TEXT_MAX_LEN);
  settings.text[SCREEN_TEXT_MAX_LEN] = '\0';
  displayText = t;
  scrollPosition = WIDTH;
}

void showSolidColor(int colorIndex) {
  if (colorIndex < 0 || colorIndex >= 8) return;
  setSolidColorIndex(colorIndex);
  setWidget(WIDGET_SOLID_COLOR);
  Serial.printf("Solid color: %s (0x%04X)\n", colorNames[colorIndex], currentColor);
}

void showScrollingText(String text) {
  setScreenText(text);
  setWidget(WIDGET_TEXT);
  Serial.println("Scrolling text: " + displayText);
}

void initializeMatrix() {
  Serial.println("Initializing LED matrix...");

  ProtomatterStatus status = matrix.begin();
  Serial.printf("Matrix status: %d ", status);

  switch (status) {
    case PROTOMATTER_OK:
      Serial.println("(SUCCESS)");
      break;
    case PROTOMATTER_ERR_PINS:
      Serial.println("(PIN ERROR - Check connections)");
      break;
    case PROTOMATTER_ERR_ARG:
      Serial.println("(ARGUMENT ERROR - Check configuration)");
      break;
    case PROTOMATTER_ERR_MALLOC:
      Serial.println("(MEMORY ERROR - Insufficient RAM)");
      break;
    default:
      Serial.println("(UNKNOWN ERROR)");
      break;
  }

  if (status != PROTOMATTER_OK) {
    Serial.println("Matrix failed to initialize!");
    while (1) delay(1000);
  }

  // Test matrix
  testMatrix();
}

void testMatrix() {
  Serial.println("Testing matrix...");

  // Test with dim colors for power savings
  matrix.fillScreen(matrix.color565(64, 64, 64));  // Dim white
  matrix.show();
  delay(500);

  matrix.fillScreen(matrix.color565(128, 0, 0));  // Dim red
  matrix.show();
  delay(300);

  matrix.fillScreen(matrix.color565(0, 128, 0));  // Dim green
  matrix.show();
  delay(300);

  matrix.fillScreen(matrix.color565(0, 0, 128));  // Dim blue
  matrix.show();
  delay(300);

  matrix.fillScreen(0);
  matrix.setTextSize(1);
  matrix.setTextColor(matrix.color565(255, 255, 255));
  matrix.setCursor(0, HEIGHT / 2 - 4);
  matrix.print("READY");
  matrix.show();
  delay(1000);

  matrix.fillScreen(0);
  matrix.show();
  Serial.println("Matrix test complete");
}

void showMatrixIPAddress() {
  matrix.fillScreen(0);
  matrix.setCursor(0, 0);
  matrix.setTextColor(matrix.color565(0, 255, 0));
  matrix.setTextSize(1);
  matrix.print("IP:");

  IPAddress ip = WiFi.localIP();
  String ipStr = String(ip[0]) + "." + String(ip[1]) + "." + String(ip[2]) + "." + String(ip[3]);

  matrix.setCursor(0, 8);
  matrix.print(ipStr.substring(0, 11));
  if (ipStr.length() > 11) {
    matrix.setCursor(0, 16);
    matrix.print(ipStr.substring(11));
  }

  matrix.show();
  Serial.println("Matrix ready at: http://" + ipStr);
  delay(5000);

  matrix.fillScreen(0);
  matrix.setCursor(0, HEIGHT / 2 - 4);
  matrix.setTextColor(matrix.color565(255, 255, 255));
  matrix.print("READY");
  matrix.show();
}
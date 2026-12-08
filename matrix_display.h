#ifndef MATRIX_DISPLAY_H
#define MATRIX_DISPLAY_H

#include "hardware_config.h"
#include <WiFiNINA.h>

// Global variables
extern Adafruit_Protomatter matrix;
extern String displayText;
extern uint16_t currentColor;
extern int scrollPosition;
extern int patternFrame;

// Matrix management
void initializeMatrix();
void testMatrix();
void updateMatrixDisplay();

// Full-screen animations (each one draws the whole 64x32 panel)
void animatePattern();
void scrollText();
void animateHoliday();
void resetHolidayAnimation();
void drawSolidColor();

// Web interface setters (pick a color / text, then show that widget)
void setSolidColorIndex(int colorIndex);   // color for the solid-color screen
void setScreenText(const String& text);    // text for the scrolling-text screen
void showSolidColor(int colorIndex);
void showScrollingText(String text);

// Utility functions
void showMatrixIPAddress();
void drawSetupScreen();        // shown while the setup hotspot is running

#endif

#include "config.h"
#include "widgets.h"
#include "matrix_display.h"
#include "clock.h"

// Widget state variables
WidgetType currentWidget = WIDGET_HOLIDAY;

// Widget data
WeatherData currentWeather = {"Memphis", "TN", "US", 70, true, "Sunny", "Sun", 100, 20, "NW", 0, false};
TeamsData currentTeams = {"Available", "", 0x07E0, 0}; // Green
StockData currentStock = {"AAPL", 150.25, 2.50, true, 0};
SpotifyTrackData currentSpotifyTrack = {"No Track", "No Artist", "", 0, 0, false, "", false, 0};

// Spotify widget state variables
uint32_t lastSpotifyUpdate = 0;
uint32_t lastSpotifyScroll = 0;
int spotifyTitleScroll = 0;
int spotifyArtistScroll = 0;
bool spotifyScrollDirection = true;
uint32_t lastSpotifyProgress = 0;

void initializeWidgets()
{
    Serial.println("Initializing widgets...");

    currentWeather.lastUpdate = 0;
    currentTeams.lastUpdate = 0;
    currentStock.lastUpdate = 0;
    lastSpotifyUpdate = 0;

    Serial.println("Widgets initialized");
}

// Draw the selected widget across the whole panel.
void drawWidget(WidgetType widget)
{
    const int x = 0, y = 0, width = WIDTH, height = HEIGHT;

    switch (widget)
    {
        case WIDGET_CLOCK:
            drawClockWidget(x, y, width, height);
            break;
        case WIDGET_WEATHER:
            drawWeatherWidget(x, y, width, height);
            break;
        case WIDGET_TEAMS:
            drawTeamsWidget(x, y, width, height);
            break;
        case WIDGET_STOCKS:
            drawStocksWidget(x, y, width, height);
            break;
        case WIDGET_SPOTIFY:
            drawSpotifyWidget(x, y, width, height);
            break;
        case WIDGET_HOLIDAY:
            animateHoliday();
            break;
        case WIDGET_RAINBOW:
            animatePattern();
            break;
        case WIDGET_TEXT:
            scrollText();
            break;
        case WIDGET_SOLID_COLOR:
            drawSolidColor();
            break;
        case WIDGET_NONE:
        default:
            // Screen was already cleared - stays black
            break;
    }
}

void updateWidgets()
{
    uint32_t now = millis();

    // Keep the clock on NTP time (only talks to the WiFi chip when due)
    syncClock();

    // Weather: every 10 minutes while the weather widget is showing.
    // The clock also needs it for the local time zone, so fetch it (at most
    // once a minute) until the offset is known, and every few hours after that.
    bool weatherDue = now - currentWeather.lastUpdate > 600000 || currentWeather.lastUpdate == 0;
    bool clockNeedsZone = needsTimezone() &&
                          (now - currentWeather.lastUpdate > 60000 || currentWeather.lastUpdate == 0);
    if ((currentWidget == WIDGET_WEATHER && weatherDue) || clockNeedsZone)
    {
        updateWeatherData();
    }

    // Only update teams data if teams widget is selected
    if (currentWidget == WIDGET_TEAMS)
    {
        if (now - currentTeams.lastUpdate > 30000)
        {
            updateTeamsData();
        }
    }

    // Only update stock data if stock widget is selected
    if (currentWidget == WIDGET_STOCKS)
    {
        if (now - currentStock.lastUpdate > 60000)
        {
            updateStockData();
        }
    }

    // Only update Spotify data if Spotify widget is selected
    if (currentWidget == WIDGET_SPOTIFY)
    {
        if (now - lastSpotifyUpdate > 10000 || lastSpotifyUpdate == 0)
        {
            updateSpotifyData();
        }
    }
}

void drawClockWidget(int x, int y, int width, int height)
{
    static const char* DAYS[]   = {"SUN", "MON", "TUE", "WED", "THU", "FRI", "SAT"};
    static const char* MONTHS[] = {"JAN", "FEB", "MAR", "APR", "MAY", "JUN",
                                   "JUL", "AUG", "SEP", "OCT", "NOV", "DEC"};

    LocalTime t;
    bool haveTime = getLocalTime(t);

    matrix.setTextWrap(false);

    if (!haveTime) {
        matrix.setTextSize(2);
        matrix.setTextColor(matrix.color565(40, 40, 80));
        matrix.setCursor(x + (width - 60) / 2, y + 4);
        matrix.print("--:--");
        matrix.setTextSize(1);
        matrix.setTextColor(matrix.color565(90, 90, 90));
        matrix.setCursor(x + (width - 54) / 2, y + 23);
        matrix.print("SYNCING..");
        return;
    }

    int hour12 = t.hour % 12;
    if (hour12 == 0) hour12 = 12;

    // Big time, centered (text size 2 = 12 px per char, 16 px tall).
    // The colon blinks every other second.
    String hh = String(hour12);
    String mm = (t.minute < 10 ? "0" : "") + String(t.minute);
    int textWidth = (hh.length() + 3) * 12;
    int tx = x + (width - textWidth) / 2;
    uint16_t timeColor = matrix.color565(0, 120, 255);

    matrix.setTextSize(2);
    matrix.setTextColor(timeColor);
    matrix.setCursor(tx, y + 3);
    matrix.print(hh);
    if (t.second % 2 == 0) {
        matrix.print(":");
    } else {
        matrix.setCursor(tx + (hh.length() + 1) * 12, y + 3);
    }
    matrix.print(mm);

    // Date underneath, e.g. "TUE DEC 8" (max 10 chars = 60 px fits the width)
    String line = String(DAYS[t.weekday]) + " " + MONTHS[t.month - 1] + " " + String(t.day);
    matrix.setTextSize(1);
    matrix.setTextColor(matrix.color565(120, 120, 120));
    matrix.setCursor(x + (width - (int)line.length() * 6) / 2, y + 23);
    matrix.print(line);

    // Faint marker until the time zone is known (time shown is UTC)
    if (!clockHasTimezone()) {
        matrix.drawPixel(x + width - 1, y + height - 1, matrix.color565(255, 0, 0));
    }
}

// Teams widget is now defined in teams_widget.cpp

void drawStocksWidget(int x, int y, int width, int height)
{
    uint16_t trendColor = currentStock.isUp ? 0x07E0 : 0xF800; // Green up, red down

    // Symbol, big, top-left
    matrix.setTextWrap(false);
    matrix.setTextSize(2);
    matrix.setTextColor(matrix.color565(255, 255, 255));
    matrix.setCursor(x + 1, y + 1);
    matrix.print(currentStock.symbol);

    // Up / down arrow, top-right
    int ax = x + width - 7, ay = y + 4;
    for (int i = 0; i < 4; i++) {
        int row = currentStock.isUp ? ay + i : ay + 3 - i;
        matrix.drawFastHLine(ax + 3 - i, row, 2 * i + 1, trendColor);
    }

    // Price and change on the bottom half
    matrix.setTextSize(1);
    matrix.setTextColor(trendColor);
    matrix.setCursor(x + 1, y + 17);
    matrix.print("$" + String(currentStock.price, 2));
    matrix.setCursor(x + 1, y + 25);
    matrix.print((currentStock.isUp ? "+" : "") + String(currentStock.change, 2));
}


// Status color function is now in teams_widget.cpp

void updateStockData()
{
    // Simulate stock data update
    currentStock.change = random(-500, 500) / 100.0; // -5.00 to +5.00
    currentStock.isUp = currentStock.change >= 0;
    currentStock.price += currentStock.change;
    if (currentStock.price < 50) currentStock.price = 50; // Minimum price
    currentStock.lastUpdate = millis();
    Serial.println("Stock data updated");
}

void setWidget(WidgetType widget)
{
    if (widget < WIDGET_NONE || widget >= WIDGET_COUNT) return;

    // Restart animations from the beginning when they're selected
    if (widget == WIDGET_HOLIDAY) resetHolidayAnimation();
    if (widget == WIDGET_TEXT) scrollPosition = WIDTH;

    currentWidget = widget;
    Serial.println("Widget set to: " + String(widget));
}
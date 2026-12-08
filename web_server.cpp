#include "web_server.h"
#include "matrix_display.h"
#include "wifi_manager.h"
#include "settings.h"
#include "web_pages.h"

// ============================================================================
// Request handling
// ============================================================================

void initializeWebServer()
{
    server.begin();
    Serial.println("Web server ready");
}

void handleWebClients()
{
    WiFiClient client = server.available();
    if (client)
    {
        handleWebClient(client);
    }
}

// Read one HTTP request: request line, headers (for Content-Length), and a
// small form body for POSTs. Gives up after a couple of seconds.
void handleWebClient(WiFiClient client)
{
    String requestLine = "";
    String line = "";
    int contentLength = 0;
    bool firstLine = true;
    uint32_t start = millis();

    bool gotAnything = false;
    while (client.connected() && millis() - start < 2000)
    {
        if (!client.available())
        {
            // Browsers open spare "preconnect" sockets that never send anything.
            // Don't let one of those hold up the real requests behind it.
            if (!gotAnything && millis() - start > 600) break;
            delay(1);
            continue;
        }
        gotAnything = true;
        char c = client.read();
        if (c == '\r') continue;
        if (c != '\n') { if (line.length() < 2048) line += c; continue; }

        if (line.length() == 0) break;   // blank line = end of headers
        if (firstLine) { requestLine = line; firstLine = false; }
        else if (line.substring(0, 15).equalsIgnoreCase("Content-Length:")) {
            contentLength = line.substring(15).toInt();
        }
        line = "";
    }

    String body = "";
    contentLength = min(contentLength, 1024);
    while (client.connected() && (int)body.length() < contentLength && millis() - start < 3000)
    {
        if (client.available()) body += (char)client.read();
        else delay(1);
    }

    if (requestLine.length() > 0)
    {
        processRequest(client, requestLine, body);
    }

    delay(1);
    client.stop();
}

// ============================================================================
// Small helpers
// ============================================================================

String ipAddressToString(IPAddress ip) {
    return String(ip[0]) + "." + String(ip[1]) + "." + String(ip[2]) + "." + String(ip[3]);
}

String urlDecode(const String& in)
{
    String out;
    out.reserve(in.length());
    for (unsigned int i = 0; i < in.length(); i++)
    {
        char c = in.charAt(i);
        if (c == '+') out += ' ';
        else if (c == '%' && i + 2 < in.length())
        {
            char hex[3] = {in.charAt(i + 1), in.charAt(i + 2), 0};
            out += (char)strtol(hex, nullptr, 16);
            i += 2;
        }
        else out += c;
    }
    return out;
}

// Value of key in "a=1&b=2" (query string or form body), URL-decoded.
String getParam(const String& params, const String& key)
{
    int pos = 0;
    while (pos < (int)params.length())
    {
        int amp = params.indexOf('&', pos);
        if (amp < 0) amp = params.length();
        String pair = params.substring(pos, amp);
        int eq = pair.indexOf('=');
        String k = eq >= 0 ? pair.substring(0, eq) : pair;
        if (k == key) return urlDecode(eq >= 0 ? pair.substring(eq + 1) : "");
        pos = amp + 1;
    }
    return "";
}

// Old-style helpers, still used by the Spotify / Teams sign-in pages.
// They take the whole request line ("GET /x?a=1&b=2 HTTP/1.1").
String extractString(String request, String param)
{
    int q = request.indexOf('?');
    int sp = request.indexOf(' ', q < 0 ? 0 : q);
    if (q < 0) return "";
    String query = request.substring(q + 1, sp < 0 ? request.length() : sp);
    String key = param.endsWith("=") ? param.substring(0, param.length() - 1) : param;
    return getParam(query, key);
}

int extractParameter(String request, String param)
{
    return extractString(request, param).toInt();
}

String jsonEscape(const String& s)
{
    String out;
    out.reserve(s.length() + 8);
    for (unsigned int i = 0; i < s.length(); i++)
    {
        char c = s.charAt(i);
        if (c == '"' || c == '\\') { out += '\\'; out += c; }
        else if ((uint8_t)c < 0x20) { out += ' '; }
        else out += c;
    }
    return out;
}

void sendHeaders(WiFiClient& client, const char* contentType, const char* status = "200 OK")
{
    client.print("HTTP/1.1 ");
    client.println(status);
    client.print("Content-Type: ");
    client.println(contentType);
    client.println("Cache-Control: no-store");
    client.println("Connection: close");
    client.println();
}

// Large pages are sent in pieces; the WiFi chip prefers small writes.
void sendLarge(WiFiClient& client, const char* text)
{
    size_t len = strlen(text);
    const size_t CHUNK = 1024;
    for (size_t off = 0; off < len; off += CHUNK)
    {
        client.write((const uint8_t*)text + off, min(CHUNK, len - off));
    }
}

// ============================================================================
// JSON endpoints used by the page
// ============================================================================

void sendState(WiFiClient& client)
{
    String j = "{";
    j += "\"widget\":" + String((int)currentWidget);
    j += ",\"name\":\"" + String(widgetName(currentWidget)) + "\"";
    j += ",\"mode\":\"" + String(settings.mode == MODE_CYCLE ? "cycle" : "pinned") + "\"";
    j += ",\"playlist\":" + String(settings.playlistMask);
    j += ",\"dwell\":" + String(settings.dwellSeconds);
    j += ",\"color\":" + String(settings.colorIndex);
    j += ",\"text\":\"" + jsonEscape(String(settings.text)) + "\"";
    j += ",\"ssid\":\"" + jsonEscape(currentSsid()) + "\"";
    j += ",\"setup\":" + String(isSetupMode() ? "true" : "false");
    j += "}";
    sendHeaders(client, "application/json");
    client.print(j);
}

// Saved networks (names only - passwords never leave the board) + scan results
void sendWifiInfo(WiFiClient& client, bool rescan)
{
    String j = "{\"current\":\"" + jsonEscape(currentSsid()) + "\",\"saved\":[";
    bool first = true;
    for (int i = MAX_SAVED_NETWORKS - 1; i >= 0; i--)
    {
        if (settings.networks[i].ssid[0] == '\0') continue;
        if (!first) j += ",";
        j += "\"" + jsonEscape(String(settings.networks[i].ssid)) + "\"";
        first = false;
    }
    j += "],\"nearby\":[";
    ScannedNetwork nets[20];
    int n = getScannedNetworks(nets, 20, rescan);
    for (int i = 0; i < n; i++)
    {
        if (i) j += ",";
        j += "{\"ssid\":\"" + jsonEscape(nets[i].ssid) + "\",\"rssi\":" + String(nets[i].rssi) +
             ",\"open\":" + String(nets[i].open ? "true" : "false") + "}";
    }
    j += "]}";
    sendHeaders(client, "application/json");
    client.print(j);
}

// ============================================================================
// Routing
// ============================================================================

void processRequest(WiFiClient client, String request, String body)
{
    // "GET /path?query HTTP/1.1"
    int sp1 = request.indexOf(' ');
    int sp2 = request.indexOf(' ', sp1 + 1);
    String method = request.substring(0, sp1);
    String target = request.substring(sp1 + 1, sp2 < 0 ? request.length() : sp2);
    int q = target.indexOf('?');
    String path = q >= 0 ? target.substring(0, q) : target;
    String query = q >= 0 ? target.substring(q + 1) : "";

    // Log the path only: query strings and bodies can hold passwords / auth codes
    Serial.println("HTTP " + method + " " + path);

    // ---- Setup hotspot: only the WiFi pages are available ----------------------
    if (isSetupMode())
    {
        if (method == "POST" && path == "/wifi/save")
        {
            String ssid = getParam(body, "ssid");
            String pass = getParam(body, "pass");
            if (addSavedNetwork(ssid, pass) && saveSettings())
            {
                sendHeaders(client, "text/plain");
                client.print("Saved. The matrix is restarting to join " + ssid + "...");
                client.flush();
                delay(1500);
                client.stop();
                Serial.println("Saved new network, restarting...");
                delay(500);
                NVIC_SystemReset();
            }
            sendHeaders(client, "text/plain", "400 Bad Request");
            client.print("Could not save that network (name 1-32 chars, password up to 63).");
        }
        else if (path == "/wifi/info")
        {
            sendWifiInfo(client, false);
        }
        else
        {
            sendHeaders(client, "text/html; charset=UTF-8");
            sendLarge(client, SETUP_PAGE_HTML);
        }
        return;
    }

    // ---- Main page and screen control ------------------------------------------
    if (path == "/" || path == "/index.html")
    {
        sendHeaders(client, "text/html; charset=UTF-8");
        sendLarge(client, CONTROL_PAGE_HTML);
    }
    else if (path == "/state")
    {
        sendState(client);
    }
    else if (path == "/widget")
    {
        setWidget((WidgetType)getParam(query, "w").toInt());
        saveSettings();
        sendState(client);
    }
    else if (path == "/color")
    {
        showSolidColor(getParam(query, "c").toInt());
        saveSettings();
        sendState(client);
    }
    else if (path == "/text")
    {
        showScrollingText(getParam(query, "msg"));
        saveSettings();
        sendState(client);
    }
    else if (path == "/playlist" && method == "POST")
    {
        uint16_t mask = (uint16_t)getParam(body, "mask").toInt();
        mask &= ~(1 << WIDGET_NONE);                       // "Off" isn't a playlist item
        mask &= (1 << WIDGET_COUNT) - 1;
        int dwell = constrain(getParam(body, "dwell").toInt(), 3, 3600);
        settings.playlistMask = mask;
        settings.dwellSeconds = dwell;
        startPlaylist();
        saveSettings();
        sendState(client);
    }
    else if (path == "/playlist/start")
    {
        startPlaylist();
        saveSettings();
        sendState(client);
    }

    // ---- WiFi networks ---------------------------------------------------------------
    else if (path == "/wifi/info")
    {
        sendWifiInfo(client, getParam(query, "scan") == "1");
    }
    else if (path == "/wifi/save" && method == "POST")
    {
        String ssid = getParam(body, "ssid");
        bool ok = addSavedNetwork(ssid, getParam(body, "pass")) && saveSettings();
        sendHeaders(client, "text/plain", ok ? "200 OK" : "400 Bad Request");
        client.print(ok ? "Saved " + ssid + ". It will be used whenever it's in range."
                        : String("Could not save that network (name 1-32 chars, password up to 63)."));
    }
    else if (path == "/wifi/forget" && method == "POST")
    {
        String ssid = getParam(body, "ssid");
        bool ok = forgetSavedNetwork(ssid) && saveSettings();
        sendHeaders(client, "text/plain", ok ? "200 OK" : "404 Not Found");
        client.print(ok ? "Forgot " + ssid : String("Not a saved network"));
    }

    // ---- Weather debug ---------------------------------------------------------------
    else if (path == "/weather_debug_on")
    {
        setWeatherDebugMode(true);
        sendHeaders(client, "text/plain");
        client.print("Weather debug on - cycling through conditions");
    }
    else if (path == "/weather_debug_off")
    {
        setWeatherDebugMode(false);
        sendHeaders(client, "text/plain");
        client.print("Weather debug off");
    }
    else if (path == "/weather_debug_next")
    {
        advanceDebugWeather();
        sendHeaders(client, "text/plain");
        client.print(getDebugWeatherInfo());
    }
    else if (path == "/weather_debug_status")
    {
        sendHeaders(client, "text/plain");
        client.print(getDebugWeatherInfo());
    }

    // ---- Spotify sign-in ---------------------------------------------------------------
    else if (path == "/spotify_auth")
    {
        sendHeaders(client, "text/plain");
        client.println("Spotify Auth URL: " + getSpotifyAuthURL());
    }
    else if (path == "/spotify_token")
    {
        setSpotifyTokens(getParam(query, "access"), getParam(query, "refresh"));
        sendHeaders(client, "text/plain");
        client.println("Spotify tokens set successfully");
    }
    else if (path == "/spotify_url")
    {
        sendHeaders(client, "text/plain");
        handleSpotifyRedirect(client, request);
    }

    // ---- Microsoft Teams sign-in -------------------------------------------------------
    else if (path == "/msgraph_auth")
    {
        sendHeaders(client, "text/html; charset=UTF-8");
        handleMsGraphAuth(client, request);
    }
    else if (path == "/msgraph_code")
    {
        sendHeaders(client, "text/html; charset=UTF-8");
        handleMsGraphCode(client, request);
    }
    else
    {
        sendHeaders(client, "text/plain", "404 Not Found");
        client.print("Not found");
    }
}

// ============================================================================
// Spotify / Microsoft sign-in flows (unchanged pages)
// ============================================================================

// helper function to extract a parameter value from the request
String extractCodeFromURL(String url) {
    // Handle both full URLs and just the code parameter
    String code = "";

    // First, try to find ?code= in the URL
    int codeStart = url.indexOf("?code=");
    if (codeStart == -1) {
        // Maybe it's after other parameters, try &code=
        codeStart = url.indexOf("&code=");
    }

    if (codeStart >= 0) {
        // Found the code parameter, extract it
        codeStart += (url.charAt(codeStart) == '?') ? 6 : 6; // Skip "?code=" or "&code="
        int codeEnd = url.indexOf('&', codeStart);
        if (codeEnd == -1) {
            codeEnd = url.length();
        }
        code = url.substring(codeStart, codeEnd);

        Serial.println("Extracted code from URL: " + code);
        return code;
    }

    // If no ?code= found, maybe the user just pasted the code directly
    // Check if it looks like a Spotify auth code (alphanumeric, reasonable length)
    url.trim();
    if (url.length() > 20 && url.length() < 200 && url.indexOf(' ') == -1) {
        Serial.println("Treating input as direct code: " + url);
        return url;
    }

    Serial.println("Could not extract code from: " + url);
    return "";
}

void handleSpotifyRedirect(WiFiClient& client, const String& request)
{
        String fullURL = extractString(request, "url=");

        // URL decode the input
        fullURL.replace("%3A", ":");
        fullURL.replace("%2F", "/");
        fullURL.replace("%3F", "?");
        fullURL.replace("%3D", "=");
        fullURL.replace("%26", "&");

        String authCode = extractCodeFromURL(fullURL);

        if (authCode.length() > 0) {
            Serial.println("Processing extracted authorization code: " + authCode);

            if (exchangeCodeForTokens(authCode)) {
                client.println("Success! Spotify tokens obtained from URL.");
                client.println("Code extracted: " + authCode.substring(0, 10) + "...");
                client.println("You can now select the Spotify widget.");
            } else {
                client.println("Failed to exchange authorization code for tokens.");
                client.println("Extracted code: " + authCode.substring(0, 10) + "...");
            }
        } else {
            client.println("Error: Could not extract authorization code from URL.");
            client.println("Please make sure you're pasting the full redirect URL that contains '?code='");
            client.println("Example: https://spotify.com/?code=AQC1234567890...");
        }
}

void handleMsGraphAuth(WiFiClient& client, const String& request)
{
        String authURL = getMsGraphAuthURL();
        client.println("<!DOCTYPE html>");
        client.println("<html><head><title>Microsoft Graph Authorization</title>");
        client.println("<style>");
        client.println("body{font-family:Arial,sans-serif;margin:20px;background:#222;color:#fff;line-height:1.5;}");
        client.println("h1,h2{color:#0078d4;} a{color:#0078d4;} .btn{background:#0078d4;color:#fff;padding:10px 20px;border:none;border-radius:4px;text-decoration:none;display:inline-block;margin:10px 0;}");
        client.println(".container{max-width:800px;margin:0 auto;background:#333;padding:20px;border-radius:8px;box-shadow:0 0 10px rgba(0,0,0,0.5);}");
        client.println(".code-box{background:#444;border:1px solid #666;padding:15px;margin:10px 0;border-radius:4px;word-break:break-all;font-family:monospace;color:#4CAF50;}");
        client.println(".step{margin-bottom:20px;border-left:4px solid #0078d4;padding-left:15px;}");
        client.println("input[type=text]{background:#444;color:#fff;padding:8px;border:1px solid #666;width:80%;border-radius:4px;}");
        client.println("</style>");
        client.println("<script>");
        client.println("function extractAndSubmit() {");
        client.println("  const url = new URL(window.location.href);");
        client.println("  const code = url.searchParams.get('code');");
        client.println("  if (code) {");
        client.println("    document.getElementById('codeValue').innerText = code;");
        client.println("    document.getElementById('extractedCode').style.display = 'block';");
        client.println("    document.getElementById('codeInput').value = code;");
        client.println("    document.getElementById('autoSubmit').style.display = 'block';");
        client.println("  }");
        client.println("}");
        client.println("</script>");
        client.println("</head><body onload='extractAndSubmit()'>");
        client.println("<div class='container'>");
        client.println("<h1>Microsoft Teams Presence Authorization</h1>");

        client.println("<div class='step'>");
        client.println("<h2>Step 1: Sign in with Microsoft</h2>");
        client.println("<p>Click the button below to sign in with your Microsoft account and authorize access to your Teams presence:</p>");
        client.println("<a href='" + authURL + "' target='_blank' class='btn'>Sign in with Microsoft</a>");
        client.println("</div>");

        client.println("<div class='step'>");
        client.println("<h2>Step 2: After authorization</h2>");
        client.println("<p>After signing in, you'll be redirected to a <strong>blank page</strong> with a URL that contains your authorization code.</p>");
        client.println("<p>Look at your browser's address bar - it should look something like this:</p>");
        client.println("<div class='code-box'>https://login.microsoftonline.com/common/oauth2/nativeclient?<strong>code=M.R3_BAY...</strong>&state=12345</div>");
        client.println("</div>");

        client.println("<div id='extractedCode' style='display:none;' class='step'>");
        client.println("<h2>✓ Code detected!</h2>");
        client.println("<p>We've detected an authorization code in your current URL:</p>");
        client.println("<div class='code-box' id='codeValue'></div>");
        client.println("<p id='autoSubmit'>Click the button below to use this code:</p>");
        client.println("<form action='/msgraph_code' method='get'>");
        client.println("<input type='hidden' id='codeInput' name='code'>");
        client.println("<input type='submit' value='Use this code' class='btn'>");
        client.println("</form>");
        client.println("</div>");

        client.println("<div class='step'>");
        client.println("<h2>Step 3: Manual entry</h2>");
        client.println("<p>If automatic detection doesn't work, copy the <strong>entire URL</strong> from your browser's address bar after authorization:</p>");
        client.println("<form action='/msgraph_code' method='get'>");
        client.println("<input type='text' name='url' size='60' placeholder='https://login.microsoftonline.com/common/oauth2/nativeclient?code=...'>");
        client.println("<input type='submit' value='Submit' class='btn' style='margin-left:10px;'>");
        client.println("</form>");
        client.println("</div>");

        client.println("</div>");
        client.println("</body></html>");
}

void handleMsGraphCode(WiFiClient& client, const String& request)
{
        String authCode = "";

        // Check if code was provided directly
        if (request.indexOf("?code=") >= 0) {
            authCode = extractString(request, "code=");
            Serial.println("Direct code parameter found: " + authCode.substring(0, 10) + "...");
        }
        // Otherwise, try to extract from URL parameter 
        else if (request.indexOf("?url=") >= 0) {
            String fullURL = extractString(request, "url=");

            // URL decode the input
            fullURL.replace("%3A", ":");
            fullURL.replace("%2F", "/");
            fullURL.replace("%3F", "?");
            fullURL.replace("%3D", "=");
            fullURL.replace("%26", "&");

            authCode = extractCodeFromURL(fullURL);
            Serial.println("Extracted code from URL: " + authCode.substring(0, 10) + "...");
        }

        client.println("<!DOCTYPE html>");
        client.println("<html><head><title>Microsoft Graph Authorization</title>");
        client.println("<style>");
        client.println("body{font-family:Arial,sans-serif;margin:20px;background:#222;color:#fff;line-height:1.5;}");
        client.println("h1{color:#0078d4;} .container{max-width:600px;margin:0 auto;background:#333;padding:20px;border-radius:8px;}");
        client.println(".success{color:#4CAF50;font-weight:bold;} .error{color:#F44336;font-weight:bold;}");
        client.println(".btn{background:#0078d4;color:#fff;padding:10px 20px;text-decoration:none;display:inline-block;border-radius:4px;margin-top:15px;}");
        client.println(".btn-success{background:#4CAF50;} .btn-error{background:#F44336;}");
        client.println("</style>");
        client.println("</head><body>");
        client.println("<div class='container'>");
        client.println("<h1>Microsoft Graph Authorization</h1>");

        if (authCode.length() > 0) {
            Serial.println("Processing MS Graph authorization code: " + authCode.substring(0, 10) + "...");

            if (exchangeMsGraphCodeForTokens(authCode)) {
                client.println("<p class='success'>✓ Success! Microsoft Graph tokens obtained.</p>");
                client.println("<p>You can now use the Teams widget to display your presence status.</p>");
                client.println("<p>The next time your device checks for Teams presence, it will display your status.</p>");
                client.println("<a href='/' class='btn btn-success'>Return to Control Panel</a>");
            } else {
                client.println("<p class='error'>✗ Failed to exchange authorization code for tokens.</p>");
                client.println("<p>This might happen if:</p>");
                client.println("<ul>");
                client.println("<li>The authorization code has expired (they're only valid for a short time)</li>");
                client.println("<li>The code was already used once (codes are single-use only)</li>");
                client.println("<li>There was a network error when contacting Microsoft's servers</li>");
                client.println("</ul>");
                client.println("<a href='/msgraph_auth' class='btn btn-error'>Try Again</a>");
            }
        } else {
            client.println("<p class='error'>✗ No authorization code found.</p>");
            client.println("<p>We couldn't find a valid authorization code in your request.</p>");
            client.println("<p>Please make sure you're either:</p>");
            client.println("<ul>");
            client.println("<li>Using the automatic code detection on the authorization page</li>");
            client.println("<li>Pasting the complete URL from your browser after authorizing</li>");
            client.println("</ul>");
            client.println("<a href='/msgraph_auth' class='btn'>Return to Authorization Page</a>");
        }
        client.println("</div>");
        client.println("</body></html>");
}

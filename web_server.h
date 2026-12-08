#ifndef WEB_SERVER_H
#define WEB_SERVER_H

#include <WiFiNINA.h>
#include "widgets.h"

// Web server object
extern WiFiServer server;

// Web server functions
void initializeWebServer();
void handleWebClients();
void handleWebClient(WiFiClient client);
void processRequest(WiFiClient client, String request, String body);

// Request helpers
String urlDecode(const String& in);
String getParam(const String& params, const String& key);   // from "a=1&b=2"
int extractParameter(String request, String param);         // from a request line
String extractString(String request, String param);         // from a request line

// Sign-in flows for Spotify and Microsoft Teams
String extractCodeFromURL(String url);
void handleSpotifyRedirect(WiFiClient& client, const String& request);
void handleMsGraphAuth(WiFiClient& client, const String& request);
void handleMsGraphCode(WiFiClient& client, const String& request);

// IP address to string converter (replacement for toString)
String ipAddressToString(IPAddress ip);

#endif

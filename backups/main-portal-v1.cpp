
#include <Arduino.h>
#include <WiFi.h>
#include <WebServer.h>
#include <DNSServer.h>

const char* AP_SSID = "FerroCave-Setup";
const char* AP_PASSWORD = "FCsetup123";

IPAddress apIP(192, 168, 4, 1);

WebServer server(80);
DNSServer dnsServer;

const char PAGE[] PROGMEM = R"rawliteral(
<!DOCTYPE html>
<html>
<head>
<meta name="viewport"
      content="width=device-width, initial-scale=1">
<title>FerroCave Setup</title>
<style>
body {
    font-family: Arial, sans-serif;
    background: #eef2f5;
    padding: 20px;
}
.card {
    max-width: 400px;
    margin: auto;
    background: white;
    padding: 24px;
    border-radius: 16px;
}
h1 {
    color: #102638;
    text-align: center;
}
.subtitle {
    color: #64748b;
    text-align: center;
}
label {
    display: block;
    margin-top: 18px;
}
input, button {
    box-sizing: border-box;
    width: 100%;
    padding: 12px;
    margin-top: 8px;
    border-radius: 8px;
    border: 1px solid #ccc;
    font-size: 16px;
}
button {
    background: #0d9488;
    color: white;
    border: none;
    margin-top: 24px;
}
footer {
    text-align: center;
    color: #64748b;
    margin-top: 24px;
    font-size: 12px;
}
</style>
</head>
<body>
<div class="card">
<h1>FerroCave</h1>
<p class="subtitle">Smart Device Setup</p>

<form action="/save" method="POST">

<label>Wi-Fi Network</label>
<input name="ssid" required
       placeholder="Enter Wi-Fi name">

<label>Wi-Fi Password</label>
<input name="password" type="password"
       placeholder="Enter Wi-Fi password">

<label>Device Name</label>
<input name="device"
       value="FerroCave-DNS">

<button type="submit">Save &amp; Connect</button>

</form>

<footer>FerroCave Technologies</footer>
</div>
</body>
</html>
)rawliteral";

void setup() {
    Serial.begin(115200);
    delay(2000);

    WiFi.mode(WIFI_AP);

    WiFi.softAPConfig(
        apIP,
        apIP,
        IPAddress(255, 255, 255, 0)
    );

    if (!WiFi.softAP(AP_SSID, AP_PASSWORD)) {
        Serial.println("Access point failed!");
        return;
    }

    dnsServer.start(53, "*", apIP);

    server.on("/", HTTP_GET, []() {
        server.send_P(200, "text/html", PAGE);
    });

    server.on("/save", HTTP_POST, []() {
        String ssid = server.arg("ssid");
        String device = server.arg("device");

        Serial.println("Configuration received");
        Serial.println("SSID: " + ssid);
        Serial.println("Device: " + device);

        server.send(
            200,
            "text/html",
            "<h2>Configuration received!</h2>"
            "<p>FerroCave portal test successful.</p>"
        );
    });

    server.onNotFound([]() {
        server.sendHeader(
            "Location",
            "http://192.168.4.1/",
            true
        );
        server.send(302, "text/plain", "");
    });

    server.begin();

    Serial.println("FerroCave Setup started!");
    Serial.print("Setup IP: ");
    Serial.println(WiFi.softAPIP());
}

void loop() {
    dnsServer.processNextRequest();
    server.handleClient();
    delay(2);
}
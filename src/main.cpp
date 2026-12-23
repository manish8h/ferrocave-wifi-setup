
#include <Arduino.h>
#include <WiFi.h>
#include <WebServer.h>
#include <DNSServer.h>
#include <Preferences.h>
#include "ConfigStore.h"
#include "ConfigMigration.h"
#include "ConfigMigration.h"
#include <ESPmDNS.h>

String AP_SSID;
String deviceID;
String defaultHostname;
String AP_PASSWORD;
bool identityReady = false;

IPAddress apIP(192, 168, 4, 1);

WebServer server(80);
DNSServer dnsServer;
Preferences prefs;

// V3.7.4d.1 - Device management
WebServer managementServer(80);
bool managementActive = false;
String adminPassword;
String actionToken;

// V3.7.4d.1 - Advanced management
bool migrationPending = false;
bool migrationStarted = false;
unsigned long migrationAt = 0;
String migrationSSID;
String migrationPassword;



// V3.3 - Hostname and mDNS
String deviceHostname;
bool mdnsActive = false;
IPAddress mdnsIP;
unsigned long lastMdnsAttempt = 0;


// FerroCave V3.1 - Device management
const int BOOT_BUTTON_PIN = 0;
const unsigned long SETUP_HOLD_MS = 5000;
const unsigned long RESET_HOLD_MS = 15000;

bool buttonPressed = false;
bool setupAnnounced = false;
bool resetAnnounced = false;
unsigned long buttonPressedAt = 0;


bool portalActive = false;

// V3.7.4d.1 - Portal lifecycle management

enum class PortalMode {
    Initial,
    Manual,
    Recovery
};

PortalMode portalMode = PortalMode::Initial;

const unsigned long INITIAL_PORTAL_MS = 900000;
const unsigned long MANUAL_PORTAL_MS = 600000;
const unsigned long RECOVERY_PORTAL_MS = 600000;

unsigned long portalStartedAt = 0;
unsigned long portalTimeoutMs = INITIAL_PORTAL_MS;

bool recoveryPortalSuppressed = false;
bool portalRoutesRegistered = false;

// V3.7.4d.1 - Setup API security

String setupSessionToken;
String randomToken();

const uint8_t MAX_SETUP_CLIENTS = 8;
const uint16_t SETUP_REQUEST_LIMIT = 120;
const uint8_t SETUP_SAVE_LIMIT = 5;

const unsigned long SETUP_WINDOW_MS = 60000;
const unsigned long SCAN_COOLDOWN_MS = 5000;

unsigned long lastSetupScanAt = 0;
bool setupScanStarted = false;

struct SetupClient {
    bool used = false;
    IPAddress ip;
    uint16_t requests = 0;
    uint8_t saves = 0;
    unsigned long windowStarted = 0;
    unsigned long lastSeen = 0;
};

SetupClient setupClients[MAX_SETUP_CLIENTS];

// V3.2 - Automatic Wi-Fi recovery
const unsigned long WIFI_RETRY_MS = 10000;
const unsigned long WIFI_PORTAL_MS = 120000;

bool recoveryEnabled = false;
bool recoveryPortal = false;
bool wifiDisconnected = false;
unsigned long disconnectedAt = 0;
unsigned long lastReconnectAt = 0;

bool connecting = false;
bool restartPending = false;

unsigned long connectStarted = 0;
unsigned long restartAt = 0;

String pendingSSID;
String pendingPassword;
String pendingAdminPassword;
bool adminSetupRequired = false;
String pendingDevice;
String connectionStatus = "idle";

const char PAGE[] PROGMEM = R"rawliteral(
<!DOCTYPE html>
<html>
<head>
<meta name="viewport" content="width=device-width,initial-scale=1">
<title>FerroCave Setup</title>
<style>
*{box-sizing:border-box}
body{font-family:Arial,sans-serif;background:#eef2f5;padding:20px;color:#102638}
.card{max-width:420px;margin:auto;background:white;padding:24px;border-radius:16px}
h1{text-align:center;color:#0d9488;margin-bottom:5px}
.subtitle{text-align:center;color:#64748b}
label{display:block;margin-top:18px;font-weight:bold}
input,select,button{width:100%;padding:12px;margin-top:8px;border-radius:8px;border:1px solid #cbd5e1;font-size:16px}
button{background:#0d9488;color:white;border:0;cursor:pointer}
.secondary{background:#e2e8f0;color:#102638}
.check{display:flex;align-items:center;font-weight:normal}
.check input{width:auto;margin-right:8px}
#status{padding:12px;margin-top:15px;background:#f1f5f9;border-radius:8px;white-space:pre-wrap}
.session-box{
    background:#f1f5f9;
    border-radius:12px;
    padding:16px;
    margin:20px 0;
    text-align:center
}
.session-label{
    font-size:13px;
    color:#64748b
}
.session-time{
    font-size:32px;
    font-weight:bold;
    font-variant-numeric:tabular-nums;
    color:#0d9488;
    margin:8px 0
}
.session-track{
    height:7px;
    background:#dbe4ea;
    border-radius:8px;
    overflow:hidden
}
.session-bar{
    height:100%;
    width:100%;
    background:#0d9488;
    transition:width .3s linear
}
.session-message{
    font-size:12px;
    margin-top:10px;
    line-height:1.5
}
button:disabled{
    opacity:.5;
    cursor:not-allowed
}
footer{text-align:center;color:#64748b;font-size:12px;margin-top:24px}
</style>
</head>
<body>
<div class="card">
<h1>FerroCave</h1>
<p class="subtitle">Smart Device Configuration</p>

<div class="session-box">

    <div class="session-label">
        Setup session expires in
    </div>

    <div id="sessionTime" class="session-time">
        --:--
    </div>

    <div class="session-track">
        <div id="sessionBar" class="session-bar"></div>
    </div>

    <div id="sessionMessage" class="session-message">
        Complete your configuration before time expires.
    </div>

</div>

<form id="config">
<input type="hidden"
       name="setupToken"
       value="__SETUP_SESSION_TOKEN__">

<label>Available Wi-Fi Networks</label>
<select id="networks">
<option value="">Scanning...</option>
</select>

<button type="button" class="secondary" onclick="scan()">
Refresh Networks
</button>

<label>Wi-Fi Network Name</label>
<input id="ssid" name="ssid" required maxlength="32">

<label>Wi-Fi Password</label>
<input id="password" name="password" type="password" maxlength="64">

<label class="check">
<input type="checkbox" onchange="togglePassword(this)">
Show password
</label>

<label>Device Name</label>
<input name="device" value="FerroCave-DNS" required maxlength="32">

<!-- ADMIN_SETUP_FIELDS -->

<button id="save" type="submit">Save &amp; Connect</button>

</form>

<div id="status">Ready</div>

<footer>FerroCave Technologies | Wi-Fi Setup V3.7.4d.1</footer>
</div>

<script>
const networks = document.getElementById('networks');
const ssid = document.getElementById('ssid');
const statusBox = document.getElementById('status');
const saveButton = document.getElementById('save');

// V3.7.4d.1 - Setup countdown

const sessionTime =
    document.getElementById('sessionTime');

const sessionBar =
    document.getElementById('sessionBar');

const sessionMessage =
    document.getElementById('sessionMessage');

let totalSeconds = __PORTAL_DURATION__;

let deadline =
    performance.now() + __PORTAL_REMAINING__ * 1000;

let setupBusy = false;
let submitting = false;
let sessionExpired = false;
let syncRunning = false;
let sessionUnavailable = false;


function renderCountdown() {

    const remaining = Math.max(
        0,
        Math.ceil(
            (deadline - performance.now()) / 1000
        )
    );

    sessionExpired = remaining === 0;

    const minutes = Math.floor(remaining / 60);
    const seconds = remaining % 60;

    sessionTime.textContent =
        String(minutes).padStart(2, '0') + ':' +
        String(seconds).padStart(2, '0');

    const color = remaining < 30
        ? '#dc2626'
        : remaining <= 120
            ? '#d97706'
            : '#0d9488';

    sessionTime.style.color = color;
    sessionBar.style.background = color;

    sessionBar.style.width =
        Math.min(
            100,
            remaining / Math.max(1, totalSeconds) * 100
        ) + '%';

    if (setupBusy || submitting) {

        sessionTime.textContent =
            'Completing setup...';

        sessionTime.style.color = '#0d9488';

        sessionMessage.textContent =
            'Please wait while your configuration is processed.';

    } else if (sessionExpired) {

        sessionMessage.textContent =
            'Session expired. Hold BOOT for 5 seconds and release to reopen setup.';

    } else if (sessionUnavailable) {

        sessionMessage.textContent =
            'Unable to verify setup session. Reconnect to the setup network.';

    } else if (remaining < 30) {

        sessionMessage.textContent =
            'Setup session is about to expire.';

    } else if (remaining <= 120) {

        sessionMessage.textContent =
            'Please complete your configuration soon.';

    } else {

        sessionMessage.textContent =
            'Complete your configuration before time expires.';
    }

    saveButton.disabled =
        setupBusy ||
        submitting ||
        sessionExpired ||
        sessionUnavailable;
}


function applyPortalStatus(data) {

    if (typeof data.remainingSeconds === 'number') {

        deadline =
            performance.now() +
            data.remainingSeconds * 1000;
    }

    if (typeof data.timeoutSeconds === 'number') {

        totalSeconds = data.timeoutSeconds;
    }

    setupBusy = data.busy === true;
    sessionUnavailable = false;

    renderCountdown();
}


async function syncPortalTimer() {

    if (syncRunning || submitting) return;

    syncRunning = true;

    try {

        const response = await fetch('/status', {
            cache: 'no-store'
        });

        if (response.status === 429) return;

        if (!response.ok) {

            throw new Error('Setup unavailable');
        }

        const data = await response.json();

        if (!submitting) {
            applyPortalStatus(data);
        }

    } catch(e) {

        sessionUnavailable = true;
        renderCountdown();

    } finally {

        syncRunning = false;
    }
}


renderCountdown();

setInterval(renderCountdown, 1000);
setInterval(syncPortalTimer, 15000);

document.addEventListener('visibilitychange', () => {

    if (!document.hidden) {

        syncPortalTimer();
    }
});

networks.onchange = () => {
    ssid.value = networks.value;
};

function togglePassword(el) {
    document.getElementById('password').type =
        el.checked ? 'text' : 'password';

    ['adminPassword', 'adminConfirm'].forEach(id => {
        const field = document.getElementById(id);
        if (field) {
            field.type = el.checked ? 'text' : 'password';
        }
    });
}

async function scan() {
    networks.replaceChildren(new Option('Scanning...', ''));
    try {
        const response = await fetch('/scan', {
            cache: 'no-store'
        });

        if (response.status === 429) {

            const seconds = Math.max(
                1,
                Number(response.headers.get('Retry-After')) || 5
            );

            statusBox.textContent =
                'Scan temporarily limited. Retrying shortly...';

            setTimeout(scan, seconds * 1000);
            return;
        }

        if (!response.ok) {
            throw new Error(await response.text());
        }

        const data = await response.json();

        if (data.scanning) {
            setTimeout(scan, 1500);
            return;
        }

        networks.replaceChildren(
            new Option('Select a network', '')
        );

        data.networks.forEach(n => {
            networks.add(new Option(
                n.ssid + ' (' + n.rssi + ' dBm)' +
                (n.secure ? ' - Secured' : ' - Open'),
                n.ssid
            ));
        });
    } catch(e) {
        statusBox.textContent = 'Scan failed. Enter SSID manually.';
    }
}

document.getElementById('config').onsubmit = async e => {
    e.preventDefault();

    renderCountdown();

    if (sessionExpired ||
        sessionUnavailable ||
        submitting ||
        setupBusy) {

        return;
    }

    const admin = document.getElementById('adminPassword');
    const confirm = document.getElementById('adminConfirm');

    if (admin && confirm) {
        if (admin.value.length < 12 ||
            admin.value.length > 64) {
            statusBox.textContent =
                'Admin password must contain 12-64 characters.';
            return;
        }

        if (admin.value !== confirm.value) {
            statusBox.textContent =
                'Administrator passwords do not match.';
            return;
        }
    }
    submitting = true;

    renderCountdown();

    statusBox.textContent = 'Connecting to Wi-Fi...';

    try {
        const response = await fetch('/save', {
            method: 'POST',
            body: new URLSearchParams(new FormData(e.target))
        });

        if (!response.ok) {
            throw new Error(await response.text());
        }

        submitting = false;
        setupBusy = true;

        renderCountdown();

        checkStatus();

    } catch(e) {

        submitting = false;
        setupBusy = false;

        statusBox.textContent =
            'Error: ' + e.message;

        renderCountdown();
    }
};

async function checkStatus() {
    try {
        const response = await fetch('/status', {
            cache: 'no-store'
        });

        if (response.status === 429) {

            const seconds = Math.max(
                1,
                Number(response.headers.get('Retry-After')) || 5
            );

            setTimeout(checkStatus, seconds * 1000);
            return;
        }

        if (!response.ok) {
            throw new Error(await response.text());
        }

        const data = await response.json();

        applyPortalStatus(data);

        if (data.status === 'connected') {
            statusBox.textContent =
                'Connected successfully!\nIP: ' + data.ip +
                '\nDevice will restart shortly.';
        } else if (data.status === 'failed') {
            statusBox.textContent =
                'Connection failed. Check your Wi-Fi details.';

            submitting = false;
            setupBusy = false;

            renderCountdown();
        } else {
            setTimeout(checkStatus, 1500);
        }
    } catch(e) {
        statusBox.textContent =
            'Connection interrupted. Reconnect to the setup network.';

        submitting = false;
        setupBusy = false;
        sessionUnavailable = true;

        renderCountdown();
    }
}

scan();
</script>
</body>
</html>
)rawliteral";

String jsonEscape(const String& value) {
    String result;

    for (size_t i = 0; i < value.length(); i++) {
        unsigned char c = value[i];

        if (c == '"' || c == '\\') {
            result += '\\';
            result += (char)c;
        } else if (c < 32) {
            char buffer[7];
            snprintf(buffer, sizeof(buffer), "\\u%04x", c);
            result += buffer;
        } else {
            result += (char)c;
        }
    }

    return result;
}

String sanitizeHostname(String name) {
    name.toLowerCase();

    String result;

    for (size_t i = 0; i < name.length(); i++) {
        char c = name[i];

        if ((c >= 'a' && c <= 'z') ||
            (c >= '0' && c <= '9')) {
            result += c;
        } else if (!result.isEmpty() &&
                   !result.endsWith("-")) {
            result += '-';
        }

        if (result.length() >= 32) break;
    }

    while (result.endsWith("-")) {
        result.remove(result.length() - 1);
    }

    if (result.isEmpty()) {
        result = defaultHostname;
    }

    return result;
}

void loadDeviceHostname() {
    deviceHostname = defaultHostname;

    if (prefs.begin("fcwifi", true)) {
        deviceHostname = sanitizeHostname(
            prefs.getString("device", defaultHostname)
        );

        prefs.end();
    }

    Serial.println("Device hostname: " + deviceHostname);
}

void checkMDNS() {
    if (WiFi.status() != WL_CONNECTED) {
        if (mdnsActive) {
            MDNS.end();
            mdnsActive = false;
            Serial.println("mDNS stopped.");
        }

        return;
    }

    if (mdnsActive && mdnsIP != WiFi.localIP()) {
        MDNS.end();
        mdnsActive = false;
    }

    if (mdnsActive) return;

    if (millis() - lastMdnsAttempt < 5000) return;

    lastMdnsAttempt = millis();

    if (MDNS.begin(deviceHostname.c_str())) {
        mdnsActive = true;
        mdnsIP = WiFi.localIP();

        Serial.println("mDNS started successfully.");
        Serial.println(
            "Local hostname: " + deviceHostname + ".local"
        );
    } else {
        Serial.println("mDNS startup failed. Will retry.");
    }
}

bool connectSavedWiFi() {
    prefs.begin("fcwifi", true);

    String ssid = prefs.getString("ssid", "");
    String password = prefs.getString("password", "");

    prefs.end();

    if (ssid.isEmpty()) {
        Serial.println("No saved Wi-Fi configuration.");
        return false;
    }

    WiFi.mode(WIFI_STA);
    WiFi.begin(ssid.c_str(), password.c_str());

    Serial.println("Connecting to saved Wi-Fi: " + ssid);

    unsigned long started = millis();

    while (WiFi.status() != WL_CONNECTED &&
           millis() - started < 20000) {
        delay(500);
        Serial.print(".");
    }

    Serial.println();

    if (WiFi.status() == WL_CONNECTED) {
        Serial.println("Wi-Fi connected!");
        Serial.print("IP address: ");
        Serial.println(WiFi.localIP());
        return true;
    }

    WiFi.disconnect();
    Serial.println("Saved Wi-Fi connection failed.");
    return false;
}

void resetSetupSecurity() {

    setupSessionToken = "";
    setupScanStarted = false;
    lastSetupScanAt = 0;

    for (auto& client : setupClients) {
        client = SetupClient();
    }
}

SetupClient* getSetupClient(IPAddress ip) {

    unsigned long now = millis();

    SetupClient* available = nullptr;

    for (auto& client : setupClients) {

        if (client.used && client.ip == ip) {

            client.lastSeen = now;
            return &client;
        }

        if (!client.used ||
            now - client.lastSeen >= SETUP_WINDOW_MS) {

            if (!available) available = &client;
        }
    }

    if (!available) return nullptr;

    *available = SetupClient();

    available->used = true;
    available->ip = ip;
    available->windowStarted = now;
    available->lastSeen = now;

    return available;
}

void sendSetupRateLimited(
    unsigned long seconds,
    const char* message
) {

    server.sendHeader(
        "Retry-After", String(seconds)
    );

    server.sendHeader(
        "Cache-Control", "no-store"
    );

    server.send(
        429, "text/plain", message
    );
}

bool authorizeSetupRequest(
    bool configurationSave = false
) {

    if (!portalActive ||
        server.client().localIP() != apIP) {

        server.send(
            403, "text/plain",
            "Setup AP access only"
        );

        return false;
    }

    server.sendHeader(
        "Cache-Control", "no-store"
    );

    IPAddress ip = server.client().remoteIP();

    SetupClient* client = getSetupClient(ip);

    if (!client) {

        sendSetupRateLimited(
            60, "Setup client limit reached"
        );

        return false;
    }

    unsigned long now = millis();

    if (now - client->windowStarted >=
        SETUP_WINDOW_MS) {

        client->windowStarted = now;
        client->requests = 0;
        client->saves = 0;
    }

    unsigned long remaining =
        SETUP_WINDOW_MS -
        (now - client->windowStarted);

    if (client->requests >=
        SETUP_REQUEST_LIMIT) {

        sendSetupRateLimited(
            (remaining + 999) / 1000,
            "Setup request limit exceeded"
        );

        return false;
    }

    client->requests++;

    if (!configurationSave) return true;

    if (client->saves >= SETUP_SAVE_LIMIT) {

        sendSetupRateLimited(
            (remaining + 999) / 1000,
            "Too many configuration attempts"
        );

        return false;
    }

    client->saves++;

    if (setupSessionToken.isEmpty() ||
        server.arg("setupToken") != setupSessionToken) {

        Serial.println(
            "[PORTAL SECURITY] Invalid session token from " +
            ip.toString()
        );

        server.send(
            403, "text/plain",
            "Invalid setup session. Reload setup page."
        );

        return false;
    }

    return true;
}

void handleScan() {
    if (!authorizeSetupRequest()) return;

    if (connecting || restartPending) {
        server.send(409, "application/json",
                    "{\"error\":\"Connection in progress\"}");
        return;
    }

    int count = WiFi.scanComplete();

    if (count == WIFI_SCAN_FAILED) {

        unsigned long now = millis();

        if (setupScanStarted &&
            now - lastSetupScanAt < SCAN_COOLDOWN_MS) {

            unsigned long remaining =
                SCAN_COOLDOWN_MS -
                (now - lastSetupScanAt);

            sendSetupRateLimited(
                (remaining + 999) / 1000,
                "Please wait before scanning again"
            );

            return;
        }

        setupScanStarted = true;
        lastSetupScanAt = now;

        WiFi.scanNetworks(true);
        server.send(200, "application/json",
                    "{\"scanning\":true}");
        return;
    }

    if (count == WIFI_SCAN_RUNNING) {
        server.send(200, "application/json",
                    "{\"scanning\":true}");
        return;
    }

    String json = "{\"scanning\":false,\"networks\":[";

    for (int i = 0; i < count; i++) {
        if (i > 0) json += ",";

        json += "{\"ssid\":\"";
        json += jsonEscape(WiFi.SSID(i));
        json += "\",\"rssi\":";
        json += String(WiFi.RSSI(i));
        json += ",\"secure\":";
        json += WiFi.encryptionType(i) == WIFI_AUTH_OPEN
                ? "false" : "true";
        json += "}";
    }

    json += "]}";

    server.send(200, "application/json", json);
    WiFi.scanDelete();
}

void handleSave() {
    if (!authorizeSetupRequest(true)) return;

    if (millis() - portalStartedAt >= portalTimeoutMs) {

        server.send(
            410,
            "text/plain",
            "Setup session expired. Reopen setup using BOOT."
        );

        return;
    }

    if (connecting || restartPending) {
        server.send(409, "text/plain", "Connection in progress");
        return;
    }

    pendingSSID = server.arg("ssid");
    pendingPassword = server.arg("password");
    pendingDevice = server.arg("device");

    if (pendingSSID.isEmpty() ||
        pendingSSID.length() > 32 ||
        pendingPassword.length() > 64 ||
        pendingDevice.isEmpty() ||
        pendingDevice.length() > 32) {
        server.send(400, "text/plain", "Invalid configuration");
        return;
    }

    pendingAdminPassword = "";

    if (adminSetupRequired) {
        String candidate = server.arg("adminPassword");
        String confirmation = server.arg("adminConfirm");

        if (candidate.length() < 12 ||
            candidate.length() > 64 ||
            candidate != confirmation) {

            pendingPassword = "";

            server.send(
                400, "text/plain",
                "Invalid administrator password or confirmation"
            );
            return;
        }

        pendingAdminPassword = candidate;

    } else if (server.hasArg("adminPassword") ||
               server.hasArg("adminConfirm")) {

        pendingPassword = "";

        server.send(
            403, "text/plain",
            "Administrator password already configured"
        );
        return;
    }

    server.send(200, "text/plain", "Connecting");

    WiFi.scanDelete();
    WiFi.disconnect();

    WiFi.begin(
        pendingSSID.c_str(),
        pendingPassword.c_str()
    );

    connecting = true;
    connectStarted = millis();
    connectionStatus = "connecting";

    Serial.println("Testing Wi-Fi: " + pendingSSID);
}

unsigned long portalRemainingSeconds() {

    unsigned long elapsed =
        millis() - portalStartedAt;

    if (!portalActive ||
        elapsed >= portalTimeoutMs) {

        return 0;
    }

    return (portalTimeoutMs - elapsed + 999) / 1000;
}

void handleStatus() {
    if (!authorizeSetupRequest()) return;

    String json = "{\"status\":\"";
    json += connectionStatus;
    json += "\",\"ip\":\"";
    json += WiFi.localIP().toString();

    json += "\",\"remainingSeconds\":";
    json += String(portalRemainingSeconds());

    json += ",\"timeoutSeconds\":";
    json += String(portalTimeoutMs / 1000);

    json += ",\"busy\":";
    json += (connecting || restartPending)
        ? "true" : "false";

    json += "}";

    server.send(200, "application/json", json);
}

void stopManagement() {
    if (!managementActive) return;

    managementServer.stop();
    managementActive = false;
}

void startPortal(
    PortalMode mode = PortalMode::Initial
) {
    if (!identityReady) {
        Serial.println("Device identity unavailable.");
        return;
    }

    stopManagement();

    if (portalActive) return;

    if (!prefs.begin("fcwifi", false)) {
        Serial.println("Configuration storage unavailable.");
        return;
    }

    adminSetupRequired =
        prefs.getString("adminPass", "").isEmpty();

    prefs.end();

    WiFi.mode(WIFI_AP_STA);

    WiFi.softAPConfig(
        apIP,
        apIP,
        IPAddress(255, 255, 255, 0)
    );

    if (!WiFi.softAP(AP_SSID.c_str(), AP_PASSWORD.c_str())) {
        Serial.println("Access point failed.");
        return;
    }

    resetSetupSecurity();

    setupSessionToken = randomToken();

    if (setupSessionToken.length() != 24) {

        resetSetupSecurity();

        WiFi.softAPdisconnect(true);
        WiFi.mode(WIFI_STA);

        Serial.println(
            "[PORTAL SECURITY] Session initialization failed."
        );

        return;
    }

    Serial.println(
        "[PORTAL SECURITY] New setup session initialized."
    );

    dnsServer.start(53, "*", apIP);

    if (!portalRoutesRegistered) {

    server.on("/", HTTP_GET, []() {

        if (!authorizeSetupRequest()) return;

        String page = FPSTR(PAGE);

        page.replace(
            "__PORTAL_REMAINING__",
            String(portalRemainingSeconds())
        );

        page.replace(
            "__PORTAL_DURATION__",
            String(portalTimeoutMs / 1000)
        );

        page.replace(
            "__SETUP_SESSION_TOKEN__",
            setupSessionToken
        );

        server.sendHeader(
            "X-Frame-Options", "DENY"
        );

        server.sendHeader(
            "Referrer-Policy", "no-referrer"
        );

        if (adminSetupRequired) {
            page.replace(
                "<!-- ADMIN_SETUP_FIELDS -->",
                R"ADMIN(
<hr style="margin-top:24px;border:0;border-top:1px solid #ddd">

<h3>Administrator Account</h3>

<p>Create a password to manage your FerroCave device.</p>

<label>Username</label>
<input value="admin" readonly>

<label>Create Administrator Password</label>
<input id="adminPassword"
       name="adminPassword"
       type="password"
       minlength="12"
       maxlength="64"
       autocomplete="new-password"
       required>

<label>Confirm Administrator Password</label>
<input id="adminConfirm"
       name="adminConfirm"
       type="password"
       minlength="12"
       maxlength="64"
       autocomplete="new-password"
       required>

<p style="font-size:13px;color:#64748b">
Use at least 12 characters. Keep your password safe.
</p>
)ADMIN"
            );
        } else {
            page.replace(
                "<!-- ADMIN_SETUP_FIELDS -->",
                "<p>Existing administrator password will be preserved.</p>"
            );
        }

        server.sendHeader("Cache-Control", "no-store");
        server.send(200, "text/html", page);
    });

    server.on("/scan", HTTP_GET, handleScan);
    server.on("/save", HTTP_POST, handleSave);
    server.on("/status", HTTP_GET, handleStatus);

    server.onNotFound([]() {

        if (!authorizeSetupRequest()) return;

        server.sendHeader(
            "Location",
            "http://192.168.4.1/",
            true
        );
        server.send(302, "text/plain", "");
    });

    portalRoutesRegistered = true;
    }

    server.begin();

    portalMode = mode;
    portalStartedAt = millis();

    switch (portalMode) {
        case PortalMode::Manual:
            portalTimeoutMs = MANUAL_PORTAL_MS;
            break;

        case PortalMode::Recovery:
            portalTimeoutMs = RECOVERY_PORTAL_MS;
            break;

        default:
            portalTimeoutMs = INITIAL_PORTAL_MS;
            break;
    }

    portalActive = true;

    Serial.printf(
        "[PORTAL] Timeout configured: %lu seconds",
        portalTimeoutMs / 1000
    );
    Serial.println();

    Serial.println("FerroCave Setup V3.7.4d.1 started!");
    Serial.println("Setup IP: 192.168.4.1");
    Serial.println("Setup SSID: " + AP_SSID);
    #if defined(FERROCAVE_DEV_MODE)
    Serial.println("Setup password: " + AP_PASSWORD);
    #endif
}

void checkConnection() {
    if (!connecting) return;

    if (WiFi.status() == WL_CONNECTED &&
        WiFi.SSID() == pendingSSID &&
        WiFi.localIP() != IPAddress(0, 0, 0, 0)) {
        connecting = false;

        if (!prefs.begin("fcwifi", false)) {
            pendingPassword = "";
            pendingAdminPassword = "";
            connectionStatus = "failed";
            WiFi.disconnect();
            return;
        }

        bool adminSaved = true;

        if (adminSetupRequired) {
            adminSaved =
                prefs.getString("adminPass", "").isEmpty() &&
                !pendingAdminPassword.isEmpty() &&
                prefs.putString(
                    "adminPass", pendingAdminPassword
                ) > 0 &&
                prefs.getString("adminPass", "") ==
                    pendingAdminPassword;
        }

        if (!adminSaved) {
            prefs.end();
            pendingAdminPassword = "";
            pendingPassword = "";
        pendingAdminPassword = "";
            connectionStatus = "failed";
            WiFi.disconnect();
            return;
        }

        prefs.putString("ssid", pendingSSID);
        prefs.putString("password", pendingPassword);
        prefs.putString("device", pendingDevice);

        bool saved =
            prefs.getString("ssid", "") == pendingSSID &&
            prefs.getString("password", "") == pendingPassword &&
            prefs.getString("device", "") == pendingDevice;

        prefs.end();
        pendingPassword = "";
        pendingAdminPassword = "";

        if (!saved) {
            connectionStatus = "failed";
            WiFi.disconnect();
            return;
        }

        adminSetupRequired = false;
        connectionStatus = "connected";

        Serial.println("Wi-Fi connected successfully!");
        Serial.print("IP address: ");
        Serial.println(WiFi.localIP());
        Serial.println("Configuration saved to NVS.");

        restartPending = true;
        restartAt = millis() + 15000;

    } else if (millis() - connectStarted >= 25000) {
        connecting = false;
        connectionStatus = "failed";

        WiFi.disconnect();
        pendingPassword = "";
        pendingAdminPassword = "";

        Serial.println("Wi-Fi connection failed.");
        Serial.println("Setup portal remains available.");
    }
}

bool consumeSetupRequest() {
    if (!prefs.begin("fcwifi", false)) {
        return false;
    }

    bool requested = prefs.getBool("forceSetup", false);

    if (requested) {
        prefs.remove("forceSetup");
    }

    prefs.end();
    return requested;
}

void checkBootButton() {
    if (digitalRead(BOOT_BUTTON_PIN) == LOW) {
        if (!buttonPressed) {
            buttonPressed = true;
            buttonPressedAt = millis();
            setupAnnounced = false;
            resetAnnounced = false;

            Serial.println("BOOT button pressed.");
        }

        unsigned long held = millis() - buttonPressedAt;

        if (held >= SETUP_HOLD_MS && !setupAnnounced) {
            setupAnnounced = true;
            Serial.println("Release for Wi-Fi setup.");
        }

        if (held >= RESET_HOLD_MS && !resetAnnounced) {
            resetAnnounced = true;
            Serial.println("Release to reset Wi-Fi settings.");
        }

        return;
    }

    if (!buttonPressed) return;

    unsigned long held = millis() - buttonPressedAt;
    buttonPressed = false;

    if (held < SETUP_HOLD_MS) return;

    if (!prefs.begin("fcwifi", false)) {
        Serial.println("Unable to open configuration storage.");
        return;
    }

    bool success;

    if (held >= RESET_HOLD_MS) {
        success = prefs.clear();
        Serial.println("Resetting provisioning settings.");
    } else {
        success = prefs.putBool("forceSetup", true) > 0;
        Serial.println("Requesting Wi-Fi setup mode.");
    }

    prefs.end();

    if (!success) {
        Serial.println("Configuration update failed.");
        return;
    }

    delay(300);
    ESP.restart();
}

void closeSetupPortal() {

    if (!portalActive) return;

    resetSetupSecurity();

    Serial.println(
        "[PORTAL SECURITY] Setup session invalidated."
    );

    dnsServer.stop();
    server.stop();

    WiFi.scanDelete();
    WiFi.softAPdisconnect(true);
    WiFi.mode(WIFI_STA);

    portalActive = false;
    recoveryPortal = false;

    pendingPassword = "";
    pendingAdminPassword = "";

    Serial.println("[PORTAL] Setup portal closed.");
}

void checkPortalTimeout() {

    if (!portalActive ||
        connecting ||
        restartPending) {

        return;
    }

    if (millis() - portalStartedAt <
        portalTimeoutMs) {

        return;
    }

    PortalMode expiredMode = portalMode;

    Serial.println("[PORTAL] Setup timeout reached.");

    if (expiredMode == PortalMode::Recovery) {

        recoveryPortalSuppressed = true;
        closeSetupPortal();

        Serial.println(
            "[PORTAL] Background Wi-Fi recovery continues."
        );

        return;
    }

    closeSetupPortal();

    if (expiredMode == PortalMode::Manual) {

        Serial.println(
            "[PORTAL] Restoring saved configuration."
        );

        ESP.restart();
        return;
    }

    // No saved configuration: wait for physical setup.
    recoveryEnabled = false;

    Serial.println(
        "[PORTAL] Hold BOOT for 5 seconds to reopen setup."
    );
}

void checkWiFiRecovery() {
    if (!recoveryEnabled || connecting || restartPending || migrationPending) {
        return;
    }

    unsigned long now = millis();

    if (WiFi.status() == WL_CONNECTED) {

        recoveryPortalSuppressed = false;

        if (wifiDisconnected) {
            wifiDisconnected = false;

            Serial.println("Wi-Fi connection restored.");
            Serial.print("IP address: ");
            Serial.println(WiFi.localIP());
        }

        if (recoveryPortal) {
            closeSetupPortal();

            Serial.println("Recovery portal closed.");
        }

        return;
    }

    if (!wifiDisconnected) {
        wifiDisconnected = true;
        disconnectedAt = now;
        lastReconnectAt = now;

        Serial.println("Wi-Fi connection lost.");
    }

    if (now - lastReconnectAt >= WIFI_RETRY_MS) {
        lastReconnectAt = now;

        if (!portalActive ||
            WiFi.scanComplete() != WIFI_SCAN_RUNNING) {
            Serial.println("Attempting Wi-Fi reconnect...");
            WiFi.reconnect();
        }
    }

    if (!portalActive &&
        !recoveryPortalSuppressed &&
        now - disconnectedAt >= WIFI_PORTAL_MS) {

        Serial.println("Starting Wi-Fi recovery portal.");

        startPortal(PortalMode::Recovery);
        recoveryPortal = portalActive;
    }
}

String randomToken() {
    char token[25];

    snprintf(token, sizeof(token), "%08lx%08lx%08lx",
        (unsigned long)esp_random(),
        (unsigned long)esp_random(),
        (unsigned long)esp_random());

    return String(token);
}

bool loadAdminPassword() {
    if (!prefs.begin("fcwifi", true)) {
        return false;
    }

    adminPassword = prefs.getString("adminPass", "");

    prefs.end();

    if (adminPassword.isEmpty()) {
        return false;
    }

    actionToken = randomToken();

    return true;
}


// V3.7.4d.1 - Login and API security

const uint8_t MAX_SECURITY_CLIENTS = 16;
const uint8_t MAX_LOGIN_FAILURES = 5;
const uint16_t MAX_REQUESTS_PER_MINUTE = 60;

const unsigned long LOGIN_LOCKOUT_MS = 300000;
const unsigned long REQUEST_WINDOW_MS = 60000;
const unsigned long FAILURE_WINDOW_MS = 300000;

struct SecurityClient {
    bool used = false;
    IPAddress ip;
    uint8_t failures = 0;
    uint16_t requests = 0;
    unsigned long lastSeen = 0;
    unsigned long windowStarted = 0;
    unsigned long failureStarted = 0;
    unsigned long lockedAt = 0;
    bool locked = false;
};

SecurityClient securityClients[MAX_SECURITY_CLIENTS];

bool isClientLocked(SecurityClient& client,
                    unsigned long now) {

    if (client.locked &&
        now - client.lockedAt >= LOGIN_LOCKOUT_MS) {

        client.locked = false;
        client.failures = 0;

        Serial.println(
            "[SECURITY] Lockout expired: " +
            client.ip.toString()
        );
    }

    return client.locked;
}

SecurityClient* getSecurityClient(IPAddress ip) {

    unsigned long now = millis();

    SecurityClient* available = nullptr;
    SecurityClient* oldest = nullptr;

    for (auto& client : securityClients) {

        if (client.used && client.ip == ip) {
            client.lastSeen = now;
            return &client;
        }

        if (!client.used) {
            if (!available) available = &client;
            continue;
        }

        if (!isClientLocked(client, now) &&
            now - client.lastSeen >= FAILURE_WINDOW_MS) {

            if (!oldest ||
                now - client.lastSeen >
                now - oldest->lastSeen) {

                oldest = &client;
            }
        }
    }

    SecurityClient* selected =
        available ? available : oldest;

    if (!selected) return nullptr;

    *selected = SecurityClient();

    selected->used = true;
    selected->ip = ip;
    selected->lastSeen = now;
    selected->windowStarted = now;

    return selected;
}

void sendRateLimited(unsigned long seconds,
                     const char* message) {

    managementServer.sendHeader(
        "Retry-After", String(seconds)
    );

    managementServer.sendHeader(
        "Cache-Control", "no-store"
    );

    managementServer.send(
        429, "text/plain", message
    );
}

bool requireAdmin() {

    unsigned long now = millis();

    IPAddress ip =
        managementServer.client().remoteIP();

    SecurityClient* client =
        getSecurityClient(ip);

    if (!client) {
        sendRateLimited(
            300, "Security client table full"
        );
        return false;
    }

    if (isClientLocked(*client, now)) {

        unsigned long remaining =
            LOGIN_LOCKOUT_MS -
            (now - client->lockedAt);

        sendRateLimited(
            (remaining + 999) / 1000,
            "Too many failed logins. Try again later."
        );

        return false;
    }

    if (now - client->windowStarted >=
        REQUEST_WINDOW_MS) {

        client->windowStarted = now;
        client->requests = 0;
    }

    if (client->requests >=
        MAX_REQUESTS_PER_MINUTE) {

        unsigned long remaining =
            REQUEST_WINDOW_MS -
            (now - client->windowStarted);

        sendRateLimited(
            (remaining + 999) / 1000,
            "Request limit exceeded."
        );

        return false;
    }

    client->requests++;

    if (managementServer.authenticate(
            "admin", adminPassword.c_str())) {

        client->failures = 0;
        return true;
    }

    // An initial Digest challenge is not a failed login.
    String authorization =
        managementServer.header("Authorization");

    if (!authorization.isEmpty()) {

        if (client->failures == 0 ||
            now - client->failureStarted >=
                FAILURE_WINDOW_MS) {

            client->failures = 0;
            client->failureStarted = now;
        }

        client->failures++;

        Serial.printf(
            "[SECURITY] Failed login from %s (%u/%u)",
            ip.toString().c_str(),
            (unsigned int)client->failures,
            (unsigned int)MAX_LOGIN_FAILURES
        );
        Serial.println();

        if (client->failures >= MAX_LOGIN_FAILURES) {

            client->locked = true;
            client->lockedAt = now;

            Serial.println(
                "[SECURITY] Client locked: " +
                ip.toString()
            );

            sendRateLimited(
                LOGIN_LOCKOUT_MS / 1000,
                "Too many failed logins. Try again later."
            );

            return false;
        }
    }

    managementServer.requestAuthentication(DIGEST_AUTH);

    return false;
}

String htmlEscape(String value) {
    value.replace("&", "&amp;");
    value.replace("<", "&lt;");
    value.replace(">", "&gt;");
    value.replace(String(char(34)), "&quot;");
    value.replace("'", "&#39;");
    return value;
}

String dashboardPage() {
    String page = R"HTML(
<!DOCTYPE html>
<html>
<head>
<meta name="viewport" content="width=device-width,initial-scale=1">
<title>FerroCave Device Management</title>
<style>
*{box-sizing:border-box}
body{font-family:Arial,sans-serif;background:#eef2f5;color:#102638;padding:20px}
.card{max-width:520px;margin:auto;background:white;padding:24px;border-radius:16px}
h1{color:#0d9488;margin-bottom:4px}
.subtitle{color:#64748b}
.grid{display:grid;grid-template-columns:1fr 1fr;gap:12px}
.tile{background:#f1f5f9;padding:14px;border-radius:10px;overflow-wrap:anywhere}
.label{font-size:12px;color:#64748b;margin-bottom:8px}
button{width:100%;padding:14px;border:0;border-radius:8px;background:#0d9488;color:white;font-size:16px;margin-top:12px}
.secondary{background:#334155}
input{width:100%;padding:12px;margin-top:10px;border:1px solid #cbd5e1;border-radius:8px;font-size:16px}
hr{border:0;border-top:1px solid #e2e8f0;margin:24px 0}
h3{color:#334155}
footer{text-align:center;color:#64748b;font-size:12px;margin-top:24px}
</style>
</head>
<body>
<div class="card">
<h1>FerroCave</h1>
<p class="subtitle">Device Management V3.7.4d.1</p>
<div class="grid">
)HTML";

    auto tile = [&](String label, String value) {
        page += "<div class='tile'><div class='label'>";
        page += label;
        page += "</div><strong>";
        page += htmlEscape(value);
        page += "</strong></div>";
    };

    tile("Status", "Online");
    tile("Firmware", "V3.7.4d.1");
    tile("Device ID", deviceID);
    tile("Setup network", AP_SSID);
    tile("Wi-Fi network", WiFi.SSID());
    tile("IP address", WiFi.localIP().toString());
    tile("Signal strength", String(WiFi.RSSI()) + " dBm");
    tile("Free heap", String(ESP.getFreeHeap() / 1024) + " KB");
    tile("Hostname", deviceHostname + ".local");
    tile("MAC address", WiFi.macAddress());
    tile("Chip model", String(ESP.getChipModel()));
    tile("Uptime", String(millis() / 1000) + " seconds");

    page += "</div>";

    page += "<form method='POST' action='/restart'>";
    page += "<input type='hidden' name='token' value='";
    page += actionToken;
    page += "'><button class='secondary'>Restart Device</button></form>";

    page += "<form method='POST' action='/wifi-setup'>";
    page += "<input type='hidden' name='token' value='";
    page += actionToken;
    page += "'><button>Enter Wi-Fi Setup</button></form>";

    page += "<hr><h3>Change Wi-Fi Network</h3>";
    page += "<form method='POST' action='/change-wifi'>";
    page += "<input type='hidden' name='token' value='" + actionToken + "'>";
    page += "<input name='ssid' placeholder='New Wi-Fi SSID' maxlength='32' required>";
    page += "<input type='password' name='password' placeholder='Wi-Fi password' maxlength='63'>";
    page += "<button>Test and Change Wi-Fi</button></form>";

    page += "<hr><h3>Device Name</h3>";
    page += "<form method='POST' action='/change-name'>";
    page += "<input type='hidden' name='token' value='" + actionToken + "'>";
    page += "<input name='device' maxlength='32' required value='";
    page += htmlEscape(deviceHostname);
    page += "'><button>Save Device Name</button></form>";

    page += "<hr><h3>Administrator Password</h3>";
    page += "<form method='POST' action='/change-password'>";
    page += "<input type='hidden' name='token' value='" + actionToken + "'>";
    page += "<input type='password' name='current' placeholder='Current password' required>";
    page += "<input type='password' name='newpass' placeholder='New password' minlength='12' maxlength='64' required>";
    page += "<input type='password' name='confirm' placeholder='Confirm new password' required>";
    page += "<button>Change Password</button></form>";

    page += "<hr><h3>Factory Reset</h3>";
    page += "<form method='POST' action='/factory-reset'>";
    page += "<input type='hidden' name='token' value='" + actionToken + "'>";
    page += "<input type='password' name='current' placeholder='Admin password' required>";
    page += "<input name='confirm' placeholder='Type RESET to confirm' required>";
    page += "<button style='background:#b91c1c'>Factory Reset</button></form>";

    page += "<footer>FerroCave Technologies</footer>";
    page += "</div></body></html>";

    return page;
}

bool authorizeAction() {
    if (!requireAdmin()) return false;

    if (actionToken.isEmpty() ||
        managementServer.arg("token") != actionToken) {

        Serial.println(
            "[SECURITY] Invalid action token from " +
            managementServer.client().remoteIP().toString()
        );
        managementServer.send(403, "text/plain", "Invalid request");
        return false;
    }

    return true;
}

void scheduleRestart() {
    restartPending = true;
    restartAt = millis() + 1500;
}

void checkWiFiMigration() {
    if (!migrationPending) return;

    if (!migrationStarted) {
        if (millis() - migrationAt < 1500) return;

        migrationStarted = true;
        migrationAt = millis();

        Serial.println("Testing new Wi-Fi: " + migrationSSID);

        stopManagement();
        WiFi.setAutoReconnect(false);
        WiFi.disconnect();
        WiFi.begin(migrationSSID.c_str(),
                   migrationPassword.c_str());

        return;
    }

    if (WiFi.status() == WL_CONNECTED &&
        WiFi.SSID() == migrationSSID &&
        WiFi.localIP() != IPAddress(0, 0, 0, 0)) {

        bool saved = false;

        if (prefs.begin("fcwifi", false)) {
            String oldSSID = prefs.getString("ssid", "");
            String oldPass = prefs.getString("password", "");

            prefs.putString("ssid", migrationSSID);
            prefs.putString("password", migrationPassword);

            saved =
                prefs.getString("ssid", "") == migrationSSID &&
                prefs.getString("password", "") == migrationPassword;

            if (!saved) {
                prefs.putString("ssid", oldSSID);
                prefs.putString("password", oldPass);
            }

            prefs.end();
        }

        if (saved) {
            Serial.println("New Wi-Fi verified and saved.");
            Serial.print("New IP: ");
            Serial.println(WiFi.localIP());
        } else {
            Serial.println("Storage error. Restoring previous network.");
        }

        migrationPassword = "";
        ESP.restart();
    }

    if (millis() - migrationAt >= 25000) {
        Serial.println("New Wi-Fi failed.");
        Serial.println("Rolling back to previous Wi-Fi.");

        migrationPassword = "";
        ESP.restart();
    }
}

void registerManagementRoutes() {
    managementServer.on("/", HTTP_GET, []() {
        if (!requireAdmin()) return;

        managementServer.sendHeader("Cache-Control", "no-store");
        managementServer.send(200, "text/html", dashboardPage());
    });

    managementServer.on("/restart", HTTP_POST, []() {
        if (!authorizeAction()) return;

        managementServer.send(200, "text/plain",
            "Device restarting...");

        restartPending = true;
        restartAt = millis() + 1500;
    });

    managementServer.on("/wifi-setup", HTTP_POST, []() {
        if (!authorizeAction()) return;

        if (!prefs.begin("fcwifi", false)) {
            managementServer.send(500, "text/plain", "Storage error");
            return;
        }

        bool saved = prefs.putBool("forceSetup", true) > 0;
        prefs.end();

        if (!saved) {
            managementServer.send(500, "text/plain", "Storage error");
            return;
        }

        managementServer.send(200, "text/plain",
            "Restarting. Connect to " + AP_SSID);

        restartPending = true;
        restartAt = millis() + 1500;
    });

    managementServer.on("/change-wifi", HTTP_POST, []() {
        if (!authorizeAction()) return;

        if (migrationPending || restartPending) {
            managementServer.send(409, "text/plain", "Device busy");
            return;
        }

        String ssid = managementServer.arg("ssid");
        String password = managementServer.arg("password");

        if (ssid.isEmpty() || ssid.length() > 32 ||
            password.length() > 63 ||
            (!password.isEmpty() && password.length() < 8)) {
            managementServer.send(400, "text/plain", "Invalid Wi-Fi settings");
            return;
        }

        migrationSSID = ssid;
        migrationPassword = password;
        migrationPending = true;
        migrationStarted = false;
        migrationAt = millis();

        managementServer.send(200, "text/plain",
            "Testing new Wi-Fi. If connection fails, previous settings will be restored.");
    });

    managementServer.on("/change-name", HTTP_POST, []() {
        if (!authorizeAction()) return;

        if (migrationPending || restartPending) {
            managementServer.send(409, "text/plain", "Device busy");
            return;
        }

        String name = sanitizeHostname(managementServer.arg("device"));

        if (!prefs.begin("fcwifi", false)) {
            managementServer.send(500, "text/plain", "Storage error");
            return;
        }

        bool saved = prefs.putString("device", name) > 0;
        prefs.end();

        if (!saved) {
            managementServer.send(500, "text/plain", "Storage error");
            return;
        }

        managementServer.send(200, "text/plain",
            "Restarting. New address: http://" + name + ".local");

        scheduleRestart();
    });

    managementServer.on("/change-password", HTTP_POST, []() {
        if (!authorizeAction()) return;

        if (migrationPending || restartPending) {
            managementServer.send(409, "text/plain", "Device busy");
            return;
        }

        String current = managementServer.arg("current");
        String next = managementServer.arg("newpass");

        if (current != adminPassword) {
            managementServer.send(403, "text/plain", "Incorrect current password");
            return;
        }

        if (next.length() < 12 || next.length() > 64 ||
            next != managementServer.arg("confirm")) {
            managementServer.send(400, "text/plain", "Invalid password or confirmation");
            return;
        }

        if (!prefs.begin("fcwifi", false)) {
            managementServer.send(500, "text/plain", "Storage error");
            return;
        }

        bool saved = prefs.putString("adminPass", next) > 0;
        prefs.end();

        if (!saved) {
            managementServer.send(500, "text/plain", "Storage error");
            return;
        }

        adminPassword = next;
        actionToken = randomToken();

        managementServer.send(200, "text/plain",
            "Password changed. Restarting device.");

        scheduleRestart();
    });

    managementServer.on("/factory-reset", HTTP_POST, []() {
        if (!authorizeAction()) return;

        if (migrationPending || restartPending) {
            managementServer.send(409, "text/plain", "Device busy");
            return;
        }

        if (managementServer.arg("current") != adminPassword ||
            managementServer.arg("confirm") != "RESET") {
            managementServer.send(403, "text/plain", "Reset confirmation failed");
            return;
        }

        if (!prefs.begin("fcwifi", false)) {
            managementServer.send(500, "text/plain", "Storage error");
            return;
        }

        bool cleared = prefs.clear();
        prefs.end();

        if (!cleared) {
            managementServer.send(500, "text/plain", "Reset failed");
            return;
        }

        managementServer.send(200, "text/plain",
            "Factory reset complete. Connect to " + AP_SSID);

        scheduleRestart();
    });

    managementServer.onNotFound([]() {
        managementServer.send(404, "text/plain", "Not found");
    });
}

void checkManagement() {
    if (migrationPending && migrationStarted) {
        stopManagement();
        return;
    }

    if (portalActive || WiFi.status() != WL_CONNECTED) {
        stopManagement();
        return;
    }

    if (!managementActive) {
        if (adminPassword.isEmpty() && !loadAdminPassword()) {
            recoveryEnabled = false;
            recoveryPortal = false;
            startPortal();
            return;
        }

        const char* headers[] = {"Authorization"};
        managementServer.collectHeaders(headers, 1);

        managementServer.begin();
        managementActive = true;

        Serial.println("Device management dashboard started.");
        Serial.println("http://" + deviceHostname + ".local");
    }

    managementServer.handleClient();
}

// V3.7.4d.1 - Customer-friendly setup credentials

const char SETUP_ALPHABET[] =
    "ABCDEFGHJKMNPQRSTUVWXYZ23456789";

String generateSetupPassword() {
    String password;

    const uint32_t count = sizeof(SETUP_ALPHABET) - 1;
    const uint32_t threshold = (0u - count) % count;

    for (int i = 0; i < 12; i++) {
        if (i == 4 || i == 8) {
            password += '-';
        }

        uint32_t value;

        do {
            value = esp_random();
        } while (value < threshold);

        password += SETUP_ALPHABET[value % count];
    }

    return password;
}

bool validSetupPassword(const String& password) {
    if (password.length() != 14) return false;

    for (size_t i = 0; i < password.length(); i++) {
        if (i == 4 || i == 9) {
            if (password[i] != '-') return false;
        } else {
            if (strchr(SETUP_ALPHABET, password[i]) == nullptr) {
                return false;
            }
        }
    }

    return true;
}

bool initializeDeviceIdentity() {
    uint64_t mac = ESP.getEfuseMac();

    char fullID[13];
    char suffix[7];

    snprintf(fullID, sizeof(fullID), "%012llX",
             (unsigned long long)(mac & 0xFFFFFFFFFFFFULL));

    snprintf(suffix, sizeof(suffix), "%06lX",
             (unsigned long)(mac & 0xFFFFFFULL));

    deviceID = String(fullID);

    AP_SSID = "FerroCave-Setup-" + String(suffix);

    defaultHostname = "ferrocave-" + String(suffix);
    defaultHostname.toLowerCase();

    Preferences identity;

    if (!identity.begin("fcidentity", false)) {
        Serial.println("Identity storage unavailable.");
        return false;
    }

    AP_PASSWORD = identity.getString("setupPass", "");

    if (!validSetupPassword(AP_PASSWORD)) {
        AP_PASSWORD = generateSetupPassword();

        size_t written =
            identity.putString("setupPass", AP_PASSWORD);

        if (written == 0 ||
            identity.getString("setupPass", "") != AP_PASSWORD) {

            identity.end();
            AP_PASSWORD = "";

            Serial.println("Identity storage failed.");
            return false;
        }

        Serial.println("New device identity initialized.");
    }

    identity.end();

    Serial.println("Device ID: " + deviceID);
    Serial.println("Setup SSID: " + AP_SSID);

    return true;
}


#if defined(FERROCAVE_DEV_MODE)

void runConfigStoreSelfTest() {

    using namespace FerroCave;

    Serial.println();
    Serial.println("[CONFIG TEST] Starting storage tests.");

    unsigned int passed = 0;
    unsigned int failed = 0;

    auto check = [&](bool result, const char* name) {

        Serial.print("[CONFIG TEST] ");

        if (result) {
            passed++;
            Serial.print("PASS: ");
        } else {
            failed++;
            Serial.print("FAIL: ");
        }

        Serial.println(name);
    };

    DeviceConfig config{};

    ConfigStore::initialize(config);

    check(
        config.magic == CONFIG_MAGIC &&
        config.schema == CONFIG_SCHEMA &&
        config.recordSize == sizeof(DeviceConfig),
        "Record initialization"
    );

    bool fieldsOK =

        ConfigStore::setString(
            config.ssid,
            sizeof(config.ssid),
            "FerroCave-Test"
        ) &&

        ConfigStore::setString(
            config.wifiPassword,
            sizeof(config.wifiPassword),
            "DummyWifi123"
        ) &&

        ConfigStore::setString(
            config.hostname,
            sizeof(config.hostname),
            "ferrocave-test"
        ) &&

        ConfigStore::setString(
            config.adminPassword,
            sizeof(config.adminPassword),
            "DummyAdmin123"
        );

    check(fieldsOK, "Configuration fields");

    config.generation = 1;

    ConfigStore::seal(config);

    check(
        ConfigStore::validate(config),
        "CRC32 validation"
    );

    DeviceConfig corrupted = config;

    corrupted.ssid[0] ^= 1;

    check(
        !ConfigStore::validate(corrupted),
        "Corruption detection"
    );

    DeviceConfig badSchema = config;

    badSchema.schema = 99;

    ConfigStore::seal(badSchema);

    check(
        !ConfigStore::validate(badSchema),
        "Unsupported schema rejected"
    );

    char smallBuffer[4] = {};

    check(
        !ConfigStore::setString(
            smallBuffer,
            sizeof(smallBuffer),
            "TooLong"
        ),
        "Oversized string rejected"
    );

    ConfigStore store("fctest");

    check(
        store.writeRecord("testRecord", config),
        "NVS record write"
    );

    DeviceConfig restored{};

    bool loaded = store.readRecord(
        "testRecord",
        restored
    );

    check(
        loaded,
        "NVS record read"
    );

    check(
        loaded &&
        memcmp(
            &config,
            &restored,
            sizeof(config)
        ) == 0,
        "Exact record verification"
    );

    check(
        !store.writeRecord(
            "badRecord",
            corrupted
        ),
        "Corrupted record write rejected"
    );


    // V3.7.4d.1 - Dual-slot tests

    Preferences prepare;

    bool prepared = false;

    if (prepare.begin("fctest", false)) {

        prepared = prepare.clear();

        prepare.end();
    }

    check(prepared, "Dual-slot test preparation");

    DeviceConfig selected{};
    char active = '\0';

    check(
        !store.load(selected, &active),
        "Empty storage detected"
    );

    check(
        store.save(config),
        "First dual-slot save"
    );

    check(
        store.load(selected, &active) &&
        active == 'A' &&
        selected.generation == 1,
        "Slot A generation 1 selected"
    );

    DeviceConfig updated = config;

    ConfigStore::setString(
        updated.hostname,
        sizeof(updated.hostname),
        "ferrocave-test-v2"
    );

    check(
        store.save(updated),
        "Second dual-slot save"
    );

    check(
        store.load(selected, &active) &&
        active == 'B' &&
        selected.generation == 2 &&
        strcmp(
            selected.hostname,
            "ferrocave-test-v2"
        ) == 0,
        "Slot B generation 2 selected"
    );

    DeviceConfig previous{};

    check(
        store.readRecord("slotA", previous) &&
        previous.generation == 1,
        "Previous configuration preserved"
    );

    ConfigStore::setString(
        updated.hostname,
        sizeof(updated.hostname),
        "ferrocave-test-v3"
    );

    check(
        store.save(updated),
        "Third dual-slot save"
    );

    check(
        store.load(selected, &active) &&
        active == 'A' &&
        selected.generation == 3,
        "Slot A generation 3 selected"
    );

    // Intentionally corrupt the newest record.
    // Only the isolated fctest namespace is affected.

    DeviceConfig damaged = selected;

    damaged.crc32 ^= 1U;

    Preferences damageStorage;

    bool damageWritten = false;

    if (damageStorage.begin("fctest", false)) {

        damageWritten =
            damageStorage.putBytes(
                "slotA",
                &damaged,
                sizeof(damaged)
            ) == sizeof(damaged);

        damageStorage.end();
    }

    check(
        damageWritten,
        "Simulated configuration corruption"
    );

    check(
        store.load(selected, &active) &&
        active == 'B' &&
        selected.generation == 2 &&
        strcmp(
            selected.hostname,
            "ferrocave-test-v2"
        ) == 0,
        "Automatic fallback to previous slot"
    );

    check(
        store.save(updated),
        "Save after corruption recovery"
    );

    check(
        store.load(selected, &active) &&
        active == 'A' &&
        selected.generation == 3,
        "Corrupted slot repaired"
    );

    check(
        ConfigStore::isNewer(
            0U,
            0xFFFFFFFFUL
        ),
        "Generation counter wraparound"
    );

    bool bothDamaged = false;

    if (damageStorage.begin("fctest", false)) {

        size_t a = damageStorage.putBytes(
            "slotA",
            &damaged,
            sizeof(damaged)
        );

        size_t b = damageStorage.putBytes(
            "slotB",
            &damaged,
            sizeof(damaged)
        );

        bothDamaged =
            a == sizeof(damaged) &&
            b == sizeof(damaged);

        damageStorage.end();
    }

    check(
        bothDamaged &&
        !store.load(selected, &active),
        "Both corrupted slots rejected"
    );


    // V3.7.4d.1 - Storage safety tests

    DeviceConfig safetyRecord{};

    check(
        store.inspect(safetyRecord) ==
            ConfigStatus::Corrupted,
        "Both corrupted slots classified"
    );

    check(
        !store.save(config),
        "Unsafe overwrite blocked"
    );

    Preferences safetyStorage;

    bool safetyCleared = false;

    if (safetyStorage.begin("fctest", false)) {

        safetyCleared = safetyStorage.clear();

        safetyStorage.end();
    }

    check(
        safetyCleared &&
        store.inspect(safetyRecord) ==
            ConfigStatus::Empty,
        "Empty storage classified"
    );

    check(
        store.save(config) &&
        store.inspect(safetyRecord) ==
            ConfigStatus::Valid,
        "Valid storage classified"
    );

    DeviceConfig futureRecord = config;

    futureRecord.schema = 99;
    futureRecord.generation = 2;

    ConfigStore::seal(futureRecord);

    bool futureWritten = false;

    if (safetyStorage.begin("fctest", false)) {

        futureWritten = safetyStorage.putBytes(
            "slotB",
            &futureRecord,
            sizeof(futureRecord)
        ) == sizeof(futureRecord);

        safetyStorage.end();
    }

    check(
        futureWritten &&
        store.inspect(safetyRecord) ==
            ConfigStatus::Unsupported,
        "Unsupported schema classified"
    );

    check(
        !store.save(config),
        "Unsupported schema overwrite blocked"
    );

    DeviceConfig conflictRecord = config;

    conflictRecord.generation = 1;

    ConfigStore::setString(
        conflictRecord.hostname,
        sizeof(conflictRecord.hostname),
        "conflicting-hostname"
    );

    ConfigStore::seal(conflictRecord);

    check(
        store.writeRecord("slotB", conflictRecord) &&
        store.inspect(safetyRecord) ==
            ConfigStatus::Conflict,
        "Conflicting generations detected"
    );

    check(
        !store.save(config),
        "Conflicting generation overwrite blocked"
    );

    Preferences cleanup;

    bool cleaned = false;

    if (cleanup.begin("fctest", false)) {

        cleaned = cleanup.clear();

        cleanup.end();
    }

    check(cleaned, "Test storage cleanup");

    Serial.printf(
        "[CONFIG TEST] Results: %u passed, %u failed\n",
        passed,
        failed
    );

    Serial.println();
}

#endif

void setup() {
    Serial.begin(115200);

#if defined(FERROCAVE_DEV_MODE)
    delay(1000);
    runConfigStoreSelfTest();

    FerroCave::ConfigMigration::run();

#endif
    pinMode(BOOT_BUTTON_PIN, INPUT_PULLUP);
    delay(2000);

    Serial.println("\nFerroCave Wi-Fi Setup V3.7.4d.1");

    identityReady = initializeDeviceIdentity();

    if (!identityReady) {
        Serial.println("Setup AP disabled for safety.");
    }

    loadDeviceHostname();
    registerManagementRoutes();

    WiFi.setHostname(deviceHostname.c_str());

    WiFi.persistent(false);
    WiFi.setAutoReconnect(true);

    if (consumeSetupRequest()) {
        startPortal(PortalMode::Manual);
    } else if (connectSavedWiFi()) {
        recoveryEnabled = true;
    } else {
        startPortal();

        if (prefs.begin("fcwifi", true)) {
            String ssid = prefs.getString("ssid", "");
            String password = prefs.getString("password", "");
            prefs.end();

            if (!ssid.isEmpty() && portalActive) {
                recoveryEnabled = true;
                recoveryPortal = true;
                portalMode = PortalMode::Recovery;
                portalTimeoutMs = RECOVERY_PORTAL_MS;

                WiFi.begin(ssid.c_str(), password.c_str());
            }
        }
    }
}

void loop() {
    checkBootButton();
    checkWiFiRecovery();
    checkMDNS();
    checkWiFiMigration();
    checkManagement();

    if (portalActive) {
        dnsServer.processNextRequest();
        server.handleClient();
        checkConnection();
        checkPortalTimeout();
    }

    if (restartPending &&
        (int32_t)(millis() - restartAt) >= 0) {
        ESP.restart();
    }

    delay(2);
}

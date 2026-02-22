/**************************************************
 *   ESP32 – Live Temperature + User Auth (SPIFFS)
 *   One DS18B20 · No data logging · User file only
 **************************************************/

#include <WiFi.h>
#include <WebServer.h>
#include <SPIFFS.h>
#include <OneWire.h>
#include <DallasTemperature.h>
#include <ArduinoJson.h>

// ==================== Hardware ====================
#define ONE_WIRE_BUS   5            // DS18B20 data pin
#define AP_SSID        "Solar-System@"
#define AP_PASS        "123456789"

// ==================== Temperature Sensor ====================
OneWire oneWire(ONE_WIRE_BUS); //more than sensor in same pin 
DallasTemperature sensor(&oneWire); //fun - library

// ==================== Web Server & User File ====================
#define USERS_PATH "/users.json"     // only this file is used
WebServer server(80); //act as a server , consume api
// api : post get
// front consume api : 

// ==================== Function Prototypes ====================
float readTemperature();
void checkSPIFFS(); //check flash memory in esp
void startServer();
void loadUsers(); //check
void saveUsers(JsonDocument &doc);

// ==================== Temperature Reading ====================
float readTemperature() {
    sensor.requestTemperatures();
    float temp = sensor.getTempCByIndex(0);
    Serial.printf("Temp %f C\n", temp);

    if (temp == DEVICE_DISCONNECTED_C) return -127;
    return temp;
}

// ==================== SPIFFS Check (optional, for debugging) ====================
void checkSPIFFS() {
    Serial.println("=== SPIFFS DEBUG ===");
    Serial.printf("Total: %d bytes\n", SPIFFS.totalBytes());
    Serial.printf("Used:  %d bytes\n", SPIFFS.usedBytes());
    Serial.printf("Free:  %d bytes\n", SPIFFS.totalBytes() - SPIFFS.usedBytes());
    File root = SPIFFS.open("/");
    File file = root.openNextFile();
    Serial.println("Files:");
    while (file) {
        Serial.printf("  %s (%d bytes)\n", file.name(), file.size());
        file = root.openNextFile();
    }
    Serial.println("====================");
}

// ==================== User Management ====================
void loadUsers(JsonDocument &doc) {
    if (SPIFFS.exists(USERS_PATH)) {
        File file = SPIFFS.open(USERS_PATH, "r");
        if (file) {
            deserializeJson(doc, file);
            file.close();
        }
    }

    if (!doc.is<JsonArray>()) {
        doc.clear();
        doc.to<JsonArray>();
    }
}

void saveUsers(JsonDocument &doc) {
    File file = SPIFFS.open(USERS_PATH, "w");
    if (!file) {
        Serial.println("❌ Failed to open users.json for writing");
        return;
    }
    serializeJson(doc, file);
    file.close();
    Serial.println("✅ Users saved");
}
// ==================== Web Server Setup ====================
void startServer() {

    // ---------- WiFi AP Setup ----------
    WiFi.disconnect(true);
    delay(200);
    WiFi.mode(WIFI_AP);
    delay(200);

    IPAddress local_IP(192, 168, 4, 1);
    IPAddress gateway(192, 168, 4, 1);
    IPAddress subnet(255, 255, 255, 0);
    WiFi.softAPConfig(local_IP, gateway, subnet);

    if (!WiFi.softAP(AP_SSID, AP_PASS)) {
        Serial.println("❌ Failed to start AP");
        return;
    }

    Serial.println("=== ACCESS POINT READY ===");
    Serial.println("SSID: " + String(AP_SSID));
    Serial.println("IP:   " + WiFi.softAPIP().toString());
    Serial.println("===========================");

    // ---------- HOME ----------
    server.on("/", HTTP_GET, []() {
        server.send(200, "text/plain", "ESP32 Temperature + Auth Running");
    });

    // ---------- TEMPERATURE ----------
    server.on("/api/temperature", HTTP_GET, []() {

        server.sendHeader("Access-Control-Allow-Origin", "*");

        float temp = readTemperature();

        StaticJsonDocument<64> doc;
        doc["temperature"] = temp;

        String response;
        serializeJson(doc, response);

        server.send(200, "application/json", response);
    });

    // ---------- REGISTER ----------
    server.on("/api/register", HTTP_POST, []() {

        server.sendHeader("Access-Control-Allow-Origin", "*");
        server.sendHeader("Access-Control-Allow-Headers", "Content-Type");

        if (!server.hasArg("plain")) {
            server.send(400, "application/json", "{\"error\":\"No body\"}");
            return;
        }

        StaticJsonDocument<256> requestDoc;
        if (deserializeJson(requestDoc, server.arg("plain"))) {
            server.send(400, "application/json", "{\"error\":\"Invalid JSON\"}");
            return;
        }

        const char* username = requestDoc["username"];
        const char* password = requestDoc["password"];

        if (!username || !password) {
            server.send(400, "application/json", "{\"error\":\"Missing fields\"}");
            return;
        }

        // Load users correctly
        StaticJsonDocument<2048> usersDoc;
        loadUsers(usersDoc);
        JsonArray users = usersDoc.as<JsonArray>();

        // Check if exists
        for (JsonObject user : users) {
            if (strcmp(user["username"], username) == 0) {
                server.send(409, "application/json", "{\"error\":\"Username exists\"}");
                return;
            }
        }

        // Add new user
        JsonObject newUser = users.createNestedObject();
        newUser["username"] = username;
        newUser["password"] = password;

        saveUsers(usersDoc);

        server.send(200, "application/json", "{\"success\":true}");
    });

    server.on("/api/register", HTTP_OPTIONS, []() {
        server.sendHeader("Access-Control-Allow-Origin", "*");
        server.sendHeader("Access-Control-Allow-Methods", "POST, OPTIONS");
        server.sendHeader("Access-Control-Allow-Headers", "Content-Type");
        server.send(204);
    });

    // ---------- LOGIN ----------
    server.on("/api/login", HTTP_POST, []() {

        server.sendHeader("Access-Control-Allow-Origin", "*");
        server.sendHeader("Access-Control-Allow-Headers", "Content-Type");

        if (!server.hasArg("plain")) {
            server.send(400, "application/json", "{\"error\":\"No body\"}");
            return;
        }

        StaticJsonDocument<256> requestDoc;
        if (deserializeJson(requestDoc, server.arg("plain"))) {
            server.send(400, "application/json", "{\"error\":\"Invalid JSON\"}");
            return;
        }

        const char* username = requestDoc["username"];
        const char* password = requestDoc["password"];

        if (!username || !password) {
            server.send(400, "application/json", "{\"error\":\"Missing fields\"}");
            return;
        }

        // Load users correctly
        StaticJsonDocument<2048> usersDoc;
        loadUsers(usersDoc);
        JsonArray users = usersDoc.as<JsonArray>();

        bool valid = false;

        for (JsonObject user : users) {
            if (strcmp(user["username"], username) == 0 &&
                strcmp(user["password"], password) == 0) {
                valid = true;
                break;
            }
        }

        if (valid) {
            server.send(200, "application/json", "{\"success\":true}");
        } else {
            server.send(401, "application/json", "{\"error\":\"Invalid credentials\"}");
        }
    });

    server.on("/api/login", HTTP_OPTIONS, []() {
        server.sendHeader("Access-Control-Allow-Origin", "*");
        server.sendHeader("Access-Control-Allow-Methods", "POST, OPTIONS");
        server.sendHeader("Access-Control-Allow-Headers", "Content-Type");
        server.send(204);
    });

    server.begin();
    Serial.println("🌐 Web Server Started");
}
// ==================== Setup ====================
void setup() {
    // ardiuaon : librarrys and 
    Serial.begin(115200); //uart : protocol , baudrate , bit in 1s
    delay(1000); //while empty : 
    Serial.println("\n\n🚀 ESP32 Starting...");

    //flash memory : شغغال
    if (!SPIFFS.begin(true)) {
        Serial.println("❌ SPIFFS mount failed");
        return;
    }

    sensor.begin();
    Serial.print("🌡️ DS18B20 sensors found: ");
    Serial.println(sensor.getDeviceCount());

    startServer();

    Serial.println("✅ System ready");
}

// ==================== Main Loop ====================
void loop() {
    server.handleClient();   // handle web requests
    yield();
}
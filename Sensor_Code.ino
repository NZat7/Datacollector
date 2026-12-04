/*
- Integrated Web Server & JSON API for TTGO HiGrow Sensor
- With g/L Salt Concentration and Cleaned Table
 */

#include <DHT.h>
#include <Wire.h>
#include <BH1750.h>
#include <WiFi.h>
#include <algorithm>

// --- WiFi Credentials ---
const char* ssid = "Name";
const char* password = "Password";

WiFiServer server(80);

#define I2C_SDA 25
#define I2C_SCL 26
#define DHT_PIN 16
#define BAT_ADC 33
#define SALT_PIN 34
#define SOIL_PIN 32
#define BOOT_PIN 0
#define POWER_CTRL 4
#define USER_BUTTON 35

#define SOIL_MAX 1800  // Wet calibration
#define SOIL_MIN 3400  // Dry calibration

#define DHT_TYPE DHT11

BH1750 lightMeter(0x23);
DHT dht(DHT_PIN, DHT_TYPE);

float luxRead = 0.0;
uint16_t soilValue = 0;
uint32_t saltValue = 0;
float salt_g_per_L = 0.0;
float tempC = 0.0;
float humidity = 0.0;
float batteryLevel = 0.0;

unsigned long previousMillis = 0;
const long interval = 2000;

// Function prototypes
uint16_t readSoil();
float readBattery();
uint32_t readSalt();
float readSalt_g_per_L();

// ==========================================
// 1. STORE THE WEBSITE HTML IN PROGMEM
// ==========================================
const char index_html[] PROGMEM = R"rawliteral(
<!doctype html>
<html lang="en">
<head>
    <meta charset="utf-8">
    <meta name="viewport" content="width=device-width, initial-scale=1">
    <title>ESP32 Soil & Salt Sensor</title>
    <style>
        body {
            max-width: 640px;
            margin: 2rem auto;
            padding: 0 1rem;
            font-family: Arial, sans-serif;
            background: #fafafa;
            color: #222;
        }
        header {
            display: flex;
            align-items: center;
            justify-content: space-between;
            border-bottom: 1px solid #ccc;
            padding-bottom: 0.5rem;
        }
        .readings {
            display: grid;
            grid-template-columns: repeat(2, minmax(0, 1fr));
            gap: 1rem;
            border-bottom: 1px solid #ccc;
            padding: 1rem 0;
        }
        .reading { padding: 0.5rem 0; }
        .label, .status, .updated, .note { color: #666; font-size: 0.9rem; }
        .value { margin: .3rem 0 0; font-size: 1.8rem; font-weight: bold; }
        .unit { font-size: 1rem; font-weight: normal; margin-left: 0.2rem; }
        .table-wrap { overflow-x: auto; margin-top: 1rem; }
        table { width: 100%; border-collapse: collapse; font-size: 0.9rem; }
        th, td { border: 1px solid #ddd; padding: 0.5rem; text-align: left; }
        th { background-color: #eee; }
        .connection { display: flex; gap: .5rem; margin-top: 1.5rem; }
        input { flex: 1; min-width: 0; padding: .5rem; }
        button { padding: .5rem .75rem; cursor: pointer; }
        .note { font-size: .8rem; margin-top: 0.5rem; }
        .status.online { color: #2e7d32; font-weight: bold; }
        .status.error { color: #c62828; font-weight: bold; }
    </style>
</head>
<body>
    <main>
        <header>
            <h1>soil / esp32</h1>
            <p class="status" id="status" aria-live="polite">not connected</p>
        </header>

        <section class="readings" aria-label="Current sensor readings">
            <div class="reading">
                <p class="label">Soil Moisture</p>
                <p class="value"><span id="moisture">--</span><span class="unit">%</span></p>
            </div>
            <div class="reading">
                <p class="label">Temperature</p>
                <p class="value"><span id="temperature">--</span><span class="unit">°C</span></p>
            </div>
            <div class="reading">
                <p class="label">Salt / Fertilizer</p>
                <p class="value"><span id="salt">--</span><span class="unit">g/L</span></p>
            </div>
            <div class="reading">
                <p class="label">Air Humidity</p>
                <p class="value"><span id="humidity">--</span><span class="unit">%</span></p>
            </div>
        </section>
        <p class="updated" id="sampling-status" aria-live="polite">Waiting for sensor data...</p>

        <section class="history-section" aria-labelledby="history-title">
            <h2 id="history-title" style="margin-top: 1.5rem;">Recent readings</h2>
            <div class="table-wrap">
                <table>
                    <thead>
                        <tr>
                            <th scope="col">Time</th>
                            <th scope="col">Moisture</th>
                            <th scope="col">Temp</th>
                            <th scope="col">Humidity</th>
                            <th scope="col">Salt (g/L)</th>
                        </tr>
                    </thead>
                    <tbody id="history-rows"><tr><td colspan="5">No readings yet</td></tr></tbody>
                </table>
            </div>
        </section>

        <form class="connection" id="connection-form">
            <input id="endpoint" type="text" placeholder="/data" aria-label="ESP32 JSON endpoint" autocomplete="url">
            <button id="start-button" type="submit">Start</button>
            <button id="stop-button" type="button" disabled>Stop</button>
        </form>
        <p class="note">Records initial reading, then updates on changes of 5% moisture or 0.1 g/L salt.</p>
        <p class="updated" id="updated">No readings yet</p>
    </main>

    <script>
        const endpointInput = document.querySelector("#endpoint");
        const statusLabel = document.querySelector("#status");
        const history = [];
        let pollTimer;
        let isPolling = false;
        let lastLoggedMoisture = null;
        let lastLoggedSalt = null;

        endpointInput.value = localStorage.getItem("sensor-endpoint") || "/data";

        function findNumber(data, keys) {
            for (const key of keys) {
                const value = Number(data[key]);
                if (data[key] !== undefined && data[key] !== null && Number.isFinite(value)) return value;
            }
            return null;
        }

        function formatValue(value, decimals = 1) {
            return value === null ? "--" : value.toFixed(decimals);
        }

        function renderHistory() {
            const rows = history.slice().reverse().map((r) => {
                const row = document.createElement("tr");
                const cells = [
                    r.timestamp.toLocaleTimeString(),
                    `${formatValue(r.moisture)}%`,
                    `${formatValue(r.temperature)} °C`,
                    `${formatValue(r.humidity)}%`,
                    r.salt_g_per_l !== null ? `${r.salt_g_per_l.toFixed(2)} g/L` : "--"
                ];
                for (const val of cells) {
                    const td = document.createElement("td");
                    td.textContent = val;
                    row.append(td);
                }
                return row;
            });
            document.querySelector("#history-rows").replaceChildren(...rows);
        }

        function displayReading(data) {
            const moisture = findNumber(data, ["moisture", "soil_moisture"]);
            const temperature = findNumber(data, ["temperature", "temp"]);
            const humidity = findNumber(data, ["humidity", "air_humidity"]);
            const salt_g_per_l = findNumber(data, ["salt_g_per_l", "salt_g_l"]);
            const samplingStatus = document.querySelector("#sampling-status");

            if (moisture !== null) document.querySelector("#moisture").textContent = moisture.toFixed(1);
            if (temperature !== null) document.querySelector("#temperature").textContent = temperature.toFixed(1);
            if (humidity !== null) document.querySelector("#humidity").textContent = humidity.toFixed(1);
            if (salt_g_per_l !== null) document.querySelector("#salt").textContent = salt_g_per_l.toFixed(2);

            const moistureDelta = lastLoggedMoisture === null ? 999 : Math.abs(moisture - lastLoggedMoisture);
            const saltDelta = lastLoggedSalt === null ? 999 : Math.abs(salt_g_per_l - lastLoggedSalt);

            if (lastLoggedMoisture === null || moistureDelta >= 5 || saltDelta >= 0.1) {
                history.push({ moisture, temperature, humidity, salt_g_per_l, timestamp: new Date() });
                if (history.length > 30) history.shift();
                lastLoggedMoisture = moisture;
                lastLoggedSalt = salt_g_per_l;
                renderHistory();
                samplingStatus.textContent = "Live data; reading recorded.";
            } else {
                samplingStatus.textContent = `Live data; moisture shift ${moistureDelta.toFixed(1)}%, salt shift ${saltDelta.toFixed(2)} g/L.`;
            }

            document.querySelector("#updated").textContent = `Last response: ${new Date().toLocaleTimeString()}`;
        }

        async function poll() {
            try {
                const response = await fetch(endpointInput.value, { cache: "no-store" });
                if (!response.ok) throw new Error(`HTTP ${response.status}`);
                const data = await response.json();
                if (!isPolling) return;
                displayReading(data);
                statusLabel.textContent = "connected";
                statusLabel.className = "status online";
            } catch (error) {
                if (!isPolling) return;
                statusLabel.textContent = "connection failed";
                statusLabel.className = "status error";
                document.querySelector("#updated").textContent = error.message;
            }
        }

        document.querySelector("#connection-form").addEventListener("submit", (e) => {
            e.preventDefault();
            if (!endpointInput.value.trim()) return;
            clearInterval(pollTimer);
            isPolling = true;
            lastLoggedMoisture = null;
            lastLoggedSalt = null;
            localStorage.setItem("sensor-endpoint", endpointInput.value.trim());
            document.querySelector("#start-button").disabled = true;
            document.querySelector("#stop-button").disabled = false;
            statusLabel.textContent = "connecting...";
            statusLabel.className = "status";
            poll();
            pollTimer = setInterval(poll, 3000);
        });

        document.querySelector("#stop-button").addEventListener("click", () => {
            clearInterval(pollTimer);
            isPolling = false;
            document.querySelector("#start-button").disabled = false;
            document.querySelector("#stop-button").disabled = true;
            statusLabel.textContent = "stopped";
            statusLabel.className = "status";
        });
    </script>
</body>
</html>
)rawliteral";

// ==========================================
// 2. SETUP
// ==========================================
void setup() {
  Serial.begin(115200);

  // Turn on sensor peripheral power rail
  pinMode(POWER_CTRL, OUTPUT);
  digitalWrite(POWER_CTRL, HIGH);
  delay(500);

  // Configure ADC resolution and attenuation
  analogReadResolution(12);
  analogSetAttenuation(ADC_11db);

  pinMode(SOIL_PIN, INPUT);
  pinMode(SALT_PIN, INPUT);
  pinMode(BAT_ADC, INPUT);

  dht.begin();

  Wire.begin(I2C_SDA, I2C_SCL);
  lightMeter.begin(BH1750::CONTINUOUS_HIGH_RES_MODE);

  Serial.println("");
  Serial.print("Connecting to WiFi: ");
  Serial.println(ssid);

  WiFi.mode(WIFI_STA);
  WiFi.begin(ssid, password);
  while (WiFi.status() != WL_CONNECTED) {
    delay(500);
    Serial.print(".");
  }

  Serial.println("\nWiFi connected!");
  Serial.print("ESP32 Web Server IP: ");
  Serial.println(WiFi.localIP());

  server.begin();
}

// ==========================================
// 3. MAIN LOOP & ROUTING
// ==========================================
void loop() {
  WiFiClient client = server.available();
  if (client) {
    String request = "";
    unsigned long timeout = millis() + 1000;
    while (client.connected() && millis() < timeout) {
      if (client.available()) {
        char c = client.read();
        request += c;
        if (request.endsWith("\r\n\r\n")) {
          break;
        }
      }
    }

    if (request.indexOf("GET /data") >= 0) {
      client.println("HTTP/1.1 200 OK");
      client.println("Content-Type: application/json");
      client.println("Access-Control-Allow-Origin: *");
      client.println("Connection: close");
      client.println();

      client.print("{");
      client.print("\"moisture\": "); client.print(soilValue); client.print(", ");
      client.print("\"temperature\": "); client.print(isnan(tempC) ? 0.0 : tempC, 1); client.print(", ");
      client.print("\"humidity\": "); client.print(isnan(humidity) ? 0.0 : humidity, 1); client.print(", ");
      client.print("\"lux\": "); client.print(luxRead, 1); client.print(", ");
      client.print("\"salt_content\": "); client.print(saltValue); client.print(", ");
      client.print("\"salt_g_per_l\": "); client.print(salt_g_per_L, 2); client.print(", ");
      client.print("\"soil_present\": true, ");
      client.print("\"battery\": "); client.print(batteryLevel, 1);
      client.println("}");
    } else {
      client.println("HTTP/1.1 200 OK");
      client.println("Content-Type: text/html");
      client.println("Connection: close");
      client.println();
      client.print(index_html);
    }
    
    client.stop();
  }

  // Periodic sensor sampling (every 2000 ms)
  unsigned long currentMillis = millis();
  if (currentMillis - previousMillis >= interval) {
    previousMillis = currentMillis;

    luxRead = lightMeter.readLightLevel();
    soilValue = readSoil();
    saltValue = readSalt();
    salt_g_per_L = readSalt_g_per_L();
    tempC = dht.readTemperature();
    humidity = dht.readHumidity();
    batteryLevel = readBattery();
  }
}

// ==========================================
// 4. SENSOR FUNCTIONS
// ==========================================
uint16_t readSoil() {
  uint16_t soil = analogRead(SOIL_PIN);
  int moisture = map(soil, SOIL_MIN, SOIL_MAX, 0, 100);
  return (uint16_t)constrain(moisture, 0, 100);
}

float readBattery() {
  uint16_t rawAdc = analogRead(BAT_ADC);
  float batteryVoltage = ((float)rawAdc / 4095.0f) * 3.3f * 2.0f;
  int batteryPercent = map((int)(batteryVoltage * 100), 300, 420, 0, 100);
  return (float)constrain(batteryPercent, 0, 100);
}

uint32_t readSalt() {
  const uint8_t samples = 30;
  uint16_t array[samples];

  for (uint8_t i = 0; i < samples; i++) {
    array[i] = analogRead(SALT_PIN);
    delayMicroseconds(500);
  }
  std::sort(array, array + samples);
  
  uint32_t saltSum = 0;
  for (uint8_t i = 2; i < samples - 2; i++) {
    saltSum += array[i];
  }
  return saltSum / (samples - 4);
}

float readSalt_g_per_L() {
  uint32_t rawSalt = readSalt();
  if (rawSalt < 50) return 0.0;

  float voltage = (rawSalt / 4095.0) * 3.3;
  float estimated_EC = voltage * 2.5;
  float concentration_g_per_L = estimated_EC * 0.64;

  return concentration_g_per_L;
}

/*
 * SenseCloud S16 (Fitness Gym): ESP32-S3 + DHT22 -> Azure IoT Hub
 * MQTT over TLS (port 8883), SAS token generated on the board
 */

#include <WiFi.h>
#include <WiFiClientSecure.h>
#include <PubSubClient.h>
#include <DHT.h>
#include <time.h>
#include "mbedtls/md.h"
#include "mbedtls/base64.h"
#include "secrets.h"   // defines DEVICE_KEY 

// ---------- 1. Wi-Fi ----------
const char* WIFI_SSID     = "Wokwi-GUEST";
const char* WIFI_PASSWORD = "";

// ---------- 2. Azure IoT Hub (values from my scenario card S16) ----------
const char* IOT_HUB_HOST = "overobot-ioot.azure-devices.net";
const char* DEVICE_ID    = "s16-2026512819";
const char* SCENARIO     = "S16";

// ---------- 3. Sensor and timing ----------
#define DHTPIN  21
#define DHTTYPE DHT22
const unsigned long SEND_INTERVAL_MS = 20000;    // card: 20 seconds
const unsigned long SAS_TTL_SECONDS  = 2592000;  // token valid 30 days

// Root certificate used by Azure IoT Hub (DigiCert Global Root G2, valid until 2038)
static const char ROOT_CA[] = R"EOF(
-----BEGIN CERTIFICATE-----
MIIDjjCCAnagAwIBAgIQAzrx5qcRqaC7KGSxHQn65TANBgkqhkiG9w0BAQsFADBh
MQswCQYDVQQGEwJVUzEVMBMGA1UEChMMRGlnaUNlcnQgSW5jMRkwFwYDVQQLExB3
d3cuZGlnaWNlcnQuY29tMSAwHgYDVQQDExdEaWdpQ2VydCBHbG9iYWwgUm9vdCBH
MjAeFw0xMzA4MDExMjAwMDBaFw0zODAxMTUxMjAwMDBaMGExCzAJBgNVBAYTAlVT
MRUwEwYDVQQKEwxEaWdpQ2VydCBJbmMxGTAXBgNVBAsTEHd3dy5kaWdpY2VydC5j
b20xIDAeBgNVBAMTF0RpZ2lDZXJ0IEdsb2JhbCBSb290IEcyMIIBIjANBgkqhkiG
9w0BAQEFAAOCAQ8AMIIBCgKCAQEAuzfNNNx7a8myaJCtSnX/RrohCgiN9RlUyfuI
2/Ou8jqJkTx65qsGGmvPrC3oXgkkRLpimn7Wo6h+4FR1IAWsULecYxpsMNzaHxmx
1x7e/dfgy5SDN67sH0NO3Xss0r0upS/kqbitOtSZpLYl6ZtrAGCSYP9PIUkY92eQ
q2EGnI/yuum06ZIya7XzV+hdG82MHauVBJVJ8zUtluNJbd134/tJS7SsVQepj5Wz
tCO7TG1F8PapspUwtP1MVYwnSlcUfIKdzXOS0xZKBgyMUNGPHgm+F6HmIcr9g+UQ
vIOlCsRnKPZzFBQ9RnbDhxSJITRNrw9FDKZJobq7nMWxM4MphQIDAQABo0IwQDAP
BgNVHRMBAf8EBTADAQH/MA4GA1UdDwEB/wQEAwIBhjAdBgNVHQ4EFgQUTiJUIBiV
5uNu5g/6+rkS7QYXjzkwDQYJKoZIhvcNAQELBQADggEBAGBnKJRvDkhj6zHd6mcY
1Yl9PMWLSn/pvtsrF9+wX3N3KjITOYFnQoQj8kVnNeyIv/iPsGEMNKSuIEyExtv4
NeF22d+mQrvHRAiGfzZ0JFrabA0UWTW98kndth/Jsw1HKj2ZL7tcu7XUIOGZX1NG
Fdtom/DzMNU+MeKNhJ7jitralj41E6Vf8PlwUHBHQRFXGU7Aj64GxJUTFy8bJZ91
8rGOmaFvE7FBcf6IKshPECBV1/MUReXgRPTqh5Uykw7+U0b6LJ3/iyK5S9kJRaTe
pLiaWN0bfVKfjllDiIGknibVb63dDcY3fe0Dkhvld1927jyNxF1WW6LZZm6zNTfl
MrY=
-----END CERTIFICATE-----
)EOF";

DHT dht(DHTPIN, DHTTYPE);
WiFiClientSecure net;
PubSubClient mqtt(net);

char mqttUsername[200];
char telemetryTopic[160];
char sasToken[400];
unsigned long sasExpiry    = 0;
unsigned long lastSendMs   = 0;
unsigned long messageCount = 0;

// ---------- SAS token helpers ----------
void urlEncode(const char* in, char* out, size_t outSize) {
  static const char hex[] = "0123456789ABCDEF";
  size_t j = 0;
  for (size_t i = 0; in[i] != '\0' && j + 4 < outSize; i++) {
    unsigned char c = (unsigned char)in[i];
    if (isalnum(c) || c == '-' || c == '_' || c == '.' || c == '~') {
      out[j++] = c;
    } else {
      out[j++] = '%';
      out[j++] = hex[c >> 4];
      out[j++] = hex[c & 0x0F];
    }
  }
  out[j] = '\0';
}

bool generateSasToken(const char* host, const char* deviceId, const char* base64Key,
                      unsigned long expiry, char* out, size_t outSize) {
  char resourceUri[160];
  snprintf(resourceUri, sizeof(resourceUri), "%s/devices/%s", host, deviceId);
  char encodedUri[256];
  urlEncode(resourceUri, encodedUri, sizeof(encodedUri));

  char stringToSign[300];
  snprintf(stringToSign, sizeof(stringToSign), "%s\n%lu", encodedUri, expiry);

  unsigned char key[64];
  size_t keyLen = 0;
  if (mbedtls_base64_decode(key, sizeof(key), &keyLen,
                            (const unsigned char*)base64Key, strlen(base64Key)) != 0) {
    return false;
  }

  unsigned char hmac[32];
  const mbedtls_md_info_t* md = mbedtls_md_info_from_type(MBEDTLS_MD_SHA256);
  if (mbedtls_md_hmac(md, key, keyLen, (const unsigned char*)stringToSign,
                      strlen(stringToSign), hmac) != 0) {
    return false;
  }

  unsigned char sigBase64[64];
  size_t sigLen = 0;
  if (mbedtls_base64_encode(sigBase64, sizeof(sigBase64), &sigLen, hmac, sizeof(hmac)) != 0) {
    return false;
  }
  sigBase64[sigLen] = '\0';

  char encodedSig[150];
  urlEncode((const char*)sigBase64, encodedSig, sizeof(encodedSig));

  int n = snprintf(out, outSize, "SharedAccessSignature sr=%s&sig=%s&se=%lu",
                   encodedUri, encodedSig, expiry);
  return n > 0 && (size_t)n < outSize;
}

// ---------- Connection helpers ----------
void connectWiFi() {
  Serial.printf("Connecting to Wi-Fi \"%s\"", WIFI_SSID);
  WiFi.mode(WIFI_STA);
  WiFi.begin(WIFI_SSID, WIFI_PASSWORD);
  while (WiFi.status() != WL_CONNECTED) {
    delay(500);
    Serial.print(".");
  }
  Serial.printf("\nWi-Fi connected, IP: %s\n", WiFi.localIP().toString().c_str());
}

// The SAS token contains an expiry time, so the board MUST know the real time.
void syncTime() {
  configTime(0, 0, "pool.ntp.org", "time.google.com");
  Serial.print("Syncing time with NTP");
  time_t now = time(nullptr);
  while (now < 1700000000) {
    delay(500);
    Serial.print(".");
    now = time(nullptr);
  }
  Serial.printf("\nTime synced, epoch = %lu\n", (unsigned long)now);
}

bool connectIoTHub() {
  sasExpiry = (unsigned long)time(nullptr) + SAS_TTL_SECONDS;
  if (!generateSasToken(IOT_HUB_HOST, DEVICE_ID, DEVICE_KEY, sasExpiry,
                        sasToken, sizeof(sasToken))) {
    Serial.println("Could not create SAS token: check DEVICE_KEY");
    return false;
  }

  Serial.printf("Connecting to %s as \"%s\" ... ", IOT_HUB_HOST, DEVICE_ID);
  if (mqtt.connect(DEVICE_ID, mqttUsername, sasToken)) {
    Serial.println("connected!");
    return true;
  }

  int state = mqtt.state();
  Serial.printf("failed, state = %d\n", state);
  if (state == 5 || state == 4) {
    Serial.println("  -> Not authorized: check DEVICE_ID, DEVICE_KEY and the clock");
  } else if (state == -2) {
    Serial.println("  -> Network/TLS failure: check IOT_HUB_HOST, Wi-Fi, port 8883");
  }
  return false;
}

// ---------- Telemetry ----------
void sendTelemetry() {
  float temperature = dht.readTemperature();
  float humidity    = dht.readHumidity();

  if (isnan(temperature) || isnan(humidity)) {
    Serial.println("DHT22 read failed, check wiring");
    return;
  }

  messageCount++;
  char payload[200];
  snprintf(payload, sizeof(payload),
           "{\"deviceId\":\"%s\",\"scenario\":\"%s\",\"temperature\":%.1f,\"humidity\":%.1f,"
           "\"msgCount\":%lu,\"timestamp\":%lu}",
           DEVICE_ID, SCENARIO, temperature, humidity,
           messageCount, (unsigned long)time(nullptr));

  bool ok = mqtt.publish(telemetryTopic, payload);
  Serial.printf("[%s] %s\n", ok ? "SENT" : "FAILED", payload);
}

// ---------- Arduino entry points ----------
void setup() {
  Serial.begin(115200);
  delay(1000);
  Serial.println("\nSenseCloud S16: ESP32-S3 -> Azure IoT Hub");

  dht.begin();
  connectWiFi();
  syncTime();

  snprintf(mqttUsername, sizeof(mqttUsername),
           "%s/%s/?api-version=2021-04-12", IOT_HUB_HOST, DEVICE_ID);
  // Content type + encoding (needed for Event Grid filter data.body.*)
  snprintf(telemetryTopic, sizeof(telemetryTopic),
           "devices/%s/messages/events/$.ct=application%%2Fjson&$.ce=utf-8", DEVICE_ID);

  net.setCACert(ROOT_CA);
  mqtt.setServer(IOT_HUB_HOST, 8883);
  mqtt.setBufferSize(1024);
  mqtt.setKeepAlive(60);
}

void loop() {
  if (WiFi.status() != WL_CONNECTED) {
    connectWiFi();
  }

  // Renew the SAS token 5 minutes before it expires
  if (mqtt.connected() && (unsigned long)time(nullptr) > sasExpiry - 300) {
    Serial.println("SAS token expiring soon, reconnecting with a new one");
    mqtt.disconnect();
  }

  if (!mqtt.connected()) {
    if (!connectIoTHub()) {
      delay(5000);
      return;
    }
  }

  mqtt.loop();

  if (lastSendMs == 0 || millis() - lastSendMs >= SEND_INTERVAL_MS) {
    lastSendMs = millis();
    sendTelemetry();
  }
}

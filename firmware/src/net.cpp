#include "net.h"
#include <WiFi.h>
#include <PubSubClient.h>
#include <ArduinoJson.h>
#include <time.h>
#include <math.h>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>
#include <freertos/queue.h>
#include "config.h"
#include "storage.h"

#define TOPIC_STATUS      "scale/" DEVICE_ID "/status"
#define TOPIC_RECORD      "scale/" DEVICE_ID "/record"
#define TOPIC_ACK         "scale/" DEVICE_ID "/ack"
#define TOPIC_PRICES      "scale/" DEVICE_ID "/prices"
#define TOPIC_PRICES_ACK  "scale/" DEVICE_ID "/prices_ack"
#define TOPIC_CMD         "scale/" DEVICE_ID "/cmd"
#define TOPIC_SETTINGS    "scale/" DEVICE_ID "/settings"
#define TOPIC_EVENT       "scale/" DEVICE_ID "/event"
#define TOPIC_WEIGHT      "scale/" DEVICE_ID "/weight"

struct NetEvent {
  char  type[16];
  float cal;
  char  msg[32];
};

static WiFiClient   s_wifi;
static PubSubClient s_mqtt(s_wifi);
static QueueHandle_t s_cmdQ = nullptr;
static QueueHandle_t s_evtQ = nullptr;

static volatile uint8_t s_state = 0;
static volatile bool    s_statusDirty = true;
static volatile bool    s_flushNow = false;
static String           s_lastSentId;
static uint32_t         s_lastSentAt = 0;

// ---------------------------------------------------------------------
bool netTimeValid() { return time(nullptr) > 1700000000L; }
uint8_t netState()  { return s_state; }
void netKick()          { s_flushNow = true; }
void netRequestStatus() { s_statusDirty = true; }

bool netPollCommand(NetCmd& out) {
  if (!s_cmdQ) return false;
  return xQueueReceive(s_cmdQ, &out, 0) == pdTRUE;
}

void netPostEvent(const char* type, float cal, const char* msg) {
  if (!s_evtQ) return;
  NetEvent e;
  memset(&e, 0, sizeof(e));
  strlcpy(e.type, type, sizeof(e.type));
  e.cal = cal;
  if (msg) strlcpy(e.msg, msg, sizeof(e.msg));
  xQueueSend(s_evtQ, &e, 0);
}

// ---------------------------------------------------------------------
// So can truc tiep: dong goi vao 1 so 32 bit de task chinh ghi, task mang doc ma khong can khoa
//   bit 0..15: gram + 32768 | bit 16: doc duoc HX711 | bit 17: on dinh | bit 18: qua tai
static volatile uint32_t s_live = 32768;

void netSetLive(long grams, bool valid, bool stable, bool overload) {
  if (grams < -32768) grams = -32768;
  if (grams > 32767) grams = 32767;
  s_live = ((uint32_t)(grams + 32768) & 0xFFFF) | (valid ? (1UL << 16) : 0) |
           (stable ? (1UL << 17) : 0) | (overload ? (1UL << 18) : 0);
}

// Doi so can thi gui toi da moi WEIGHT_PUBLISH_MS; khong doi thi gui moi WEIGHT_HEARTBEAT_MS
static void publishWeight(uint32_t now, uint32_t& lastAt, uint32_t& lastVal) {
  uint32_t v = s_live;
  uint32_t wait = (v != lastVal) ? WEIGHT_PUBLISH_MS : WEIGHT_HEARTBEAT_MS;
  if (now - lastAt < wait) return;
  char buf[64];
  int n = snprintf(buf, sizeof(buf), "{\"g\":%ld,\"ok\":%d,\"st\":%d,\"ov\":%d}",
                   (long)(v & 0xFFFF) - 32768, (int)((v >> 16) & 1), (int)((v >> 17) & 1), (int)((v >> 18) & 1));
  if (s_mqtt.publish(TOPIC_WEIGHT, (const uint8_t*)buf, n, false)) {
    lastAt = now;
    lastVal = v;
  }
}

static void publishStatus() {
  JsonDocument d;
  d["online"]   = true;
  d["fw"]       = FW_VERSION;
  d["ip"]       = WiFi.localIP().toString();
  d["rssi"]     = WiFi.RSSI();
  d["cal"]      = g_cfg.cal;
  d["priceVer"] = pricesVersion();
  d["pending"]  = queuePending();
  d["time"]     = netTimeValid();
  d["uptime"]   = (uint32_t)(millis() / 1000);
  char buf[320];
  size_t n = serializeJson(d, buf, sizeof(buf));
  s_mqtt.publish(TOPIC_STATUS, (const uint8_t*)buf, n, true);   // retained
  s_statusDirty = false;
}

static void publishPricesAck() {
  char buf[64];
  int n = snprintf(buf, sizeof(buf), "{\"version\":%lu,\"count\":%u}",
                   (unsigned long)pricesVersion(), (unsigned)pricesCount());
  s_mqtt.publish(TOPIC_PRICES_ACK, (const uint8_t*)buf, n, false);
}

// Gui ban ghi dau tien trong hang doi. Chi gui lai neu qua RECORD_RESEND_MS ma chua co ack.
static void pumpQueue() {
  String line, id;
  if (!queuePeek(line, id)) return;
  if (id == s_lastSentId && millis() - s_lastSentAt < RECORD_RESEND_MS) return;
  if (s_mqtt.publish(TOPIC_RECORD, (const uint8_t*)line.c_str(), line.length(), false)) {
    s_lastSentId = id;
    s_lastSentAt = millis();
    Serial.printf("[MQTT] gui ban ghi %s\n", id.c_str());
  }
}

static void drainEvents() {
  NetEvent e;
  while (xQueueReceive(s_evtQ, &e, 0) == pdTRUE) {
    if (!s_mqtt.connected()) continue;
    JsonDocument d;
    d["type"] = e.type;
    if (!isnan(e.cal)) d["cal"] = e.cal;
    if (e.msg[0]) d["msg"] = e.msg;
    char buf[160];
    size_t n = serializeJson(d, buf, sizeof(buf));
    s_mqtt.publish(TOPIC_EVENT, (const uint8_t*)buf, n, false);
  }
}

// ---------------------------------------------------------------------
static void onMessage(char* topic, byte* payload, unsigned int len) {
  if (strcmp(topic, TOPIC_PRICES) == 0) {
    Serial.printf("[MQTT] nhan bang gia (%u byte)\n", len);
    if (pricesApplyJson((const char*)payload, len, true)) {
      publishPricesAck();
      s_statusDirty = true;
    }
    return;
  }

  JsonDocument d;
  if (deserializeJson(d, (const char*)payload, len)) {
    Serial.printf("[MQTT] JSON loi o topic %s\n", topic);
    return;
  }

  if (strcmp(topic, TOPIC_ACK) == 0) {
    const char* id = d["id"] | "";
    if (queueAck(id)) {
      Serial.printf("[MQTT] server da nhan %s\n", id);
      s_lastSentId = "";
      s_flushNow = true;          // gui ban ghi tiep theo ngay
      s_statusDirty = true;
    }
  } else if (strcmp(topic, TOPIC_CMD) == 0) {
    const char* c = d["cmd"] | "";
    NetCmd cmd = {CMD_NONE, 0};
    if (!strcmp(c, "tare")) {
      cmd.type = CMD_TARE;
    } else if (!strcmp(c, "calibrate")) {
      cmd.type = CMD_CALIBRATE;
      cmd.value = d["grams"] | 0.0f;
    } else if (!strcmp(c, "set_cal")) {
      cmd.type = CMD_SET_CAL;
      cmd.value = d["cal"] | 0.0f;
    }
    if (cmd.type != CMD_NONE) {
      Serial.printf("[MQTT] lenh tu web: %s\n", c);
      xQueueSend(s_cmdQ, &cmd, 0);
    }
  } else if (strcmp(topic, TOPIC_SETTINGS) == 0) {
    if (d["cal"].is<float>()) {
      NetCmd cmd = {CMD_SET_CAL, d["cal"].as<float>()};
      xQueueSend(s_cmdQ, &cmd, 0);
    }
  }
}

// ---------------------------------------------------------------------
static void netTask(void*) {
  bool     began = false, wasConn = false, timeStarted = false;
  uint32_t lastWifiTry = 0, lastMqttTry = 0, lastStatus = 0, lastPump = 0;
  uint32_t lastWeightAt = 0, lastWeightVal = 0xFFFFFFFF;

  for (;;) {
    uint32_t now = millis();

    // ---------- WiFi ----------
    if (WiFi.status() != WL_CONNECTED) {
      if (wasConn) {
        Serial.println("[WIFI] mat ket noi");
        wasConn = false;
      }
      if (s_mqtt.connected()) s_mqtt.disconnect();
      s_state = 0;
      if (!began || now - lastWifiTry >= WIFI_RETRY_INTERVAL_MS) {
        began = true;
        lastWifiTry = now;
        WiFi.disconnect();
        WiFi.begin(g_cfg.ssid, g_cfg.pass);
        Serial.printf("[WIFI] dang ket noi toi '%s'...\n", g_cfg.ssid);
      }
      vTaskDelay(pdMS_TO_TICKS(100));
      continue;
    }

    if (!wasConn) {
      wasConn = true;
      Serial.printf("[WIFI] da ket noi, IP=%s, RSSI=%d\n", WiFi.localIP().toString().c_str(), WiFi.RSSI());
      if (!timeStarted) {
        configTime(GMT_OFFSET_SEC, 0, NTP_SERVER1, NTP_SERVER2);
        timeStarted = true;
      }
    }

    // ---------- MQTT ----------
    if (!s_mqtt.connected()) {
      s_state = 1;
      if (lastMqttTry == 0 || now - lastMqttTry >= MQTT_RETRY_INTERVAL_MS) {
        lastMqttTry = now;
        s_mqtt.setServer(g_cfg.mqttHost, g_cfg.mqttPort);
        uint64_t mac = ESP.getEfuseMac();
        char cid[40];
        snprintf(cid, sizeof(cid), "%s-%04X%08X", DEVICE_ID, (unsigned)(mac >> 32), (unsigned)mac);
        Serial.printf("[MQTT] ket noi toi %s:%u ...\n", g_cfg.mqttHost, g_cfg.mqttPort);
        // Last Will: neu mat ket noi dot ngot, broker tu bao "offline"
        if (s_mqtt.connect(cid, nullptr, nullptr, TOPIC_STATUS, 0, true, "{\"online\":false}")) {
          Serial.println("[MQTT] da ket noi");
          s_mqtt.subscribe(TOPIC_PRICES);
          s_mqtt.subscribe(TOPIC_ACK);
          s_mqtt.subscribe(TOPIC_CMD);
          s_mqtt.subscribe(TOPIC_SETTINGS);
          s_lastSentId = "";
          publishStatus();
          lastStatus = now;
          lastWeightVal = 0xFFFFFFFF;      // gui ngay so can sau khi ket noi
          s_flushNow = true;
        } else {
          Serial.printf("[MQTT] that bai, rc=%d\n", s_mqtt.state());
        }
      }
      vTaskDelay(pdMS_TO_TICKS(50));
      continue;
    }

    s_state = 2;
    s_mqtt.loop();
    drainEvents();
    publishWeight(now, lastWeightAt, lastWeightVal);

    if (s_flushNow || now - lastPump >= 300) {
      s_flushNow = false;
      lastPump = now;
      pumpQueue();
    }
    if (s_statusDirty || now - lastStatus >= STATUS_INTERVAL_MS) {
      lastStatus = now;
      publishStatus();
    }
    vTaskDelay(pdMS_TO_TICKS(10));
  }
}

void netBegin() {
  s_cmdQ = xQueueCreate(8, sizeof(NetCmd));
  s_evtQ = xQueueCreate(8, sizeof(NetEvent));

  if (!s_mqtt.setBufferSize(MQTT_BUFFER_SIZE)) {
    Serial.println("[MQTT] khong cap phat duoc bo dem lon - bang gia lon se khong nhan duoc");
  }
  s_mqtt.setCallback(onMessage);
  s_mqtt.setKeepAlive(15);
  s_mqtt.setSocketTimeout(4);

  WiFi.persistent(false);          // khong ghi flash moi lan ket noi
  WiFi.mode(WIFI_STA);
  WiFi.setAutoReconnect(true);
  WiFi.setSleep(false);

  // Chay o core 0 de man hinh/phim/can (core 1) khong bi dung khi mat mang
  xTaskCreatePinnedToCore(netTask, "net", 12288, nullptr, 1, nullptr, 0);
}
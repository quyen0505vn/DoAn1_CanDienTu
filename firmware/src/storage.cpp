#include "storage.h"
#include <Preferences.h>
#include <LittleFS.h>
#include <ArduinoJson.h>
#include <freertos/FreeRTOS.h>
#include <freertos/semphr.h>

Config g_cfg;

static Preferences       s_prefs;
static SemaphoreHandle_t s_mtx = nullptr;

static Product  s_products[MAX_PRODUCTS];
static uint16_t s_count   = 0;
static uint16_t s_pending = 0;

#define PRICES_FILE "/prices.json"
#define PRICES_TMP  "/prices.tmp"
#define QUEUE_FILE  "/queue.txt"

// Khoa tu giai phong; dung mutex de lenh "UI task" va "net task" khong dam vao nhau
struct MtxLock {
  MtxLock()  { if (s_mtx) xSemaphoreTakeRecursive(s_mtx, portMAX_DELAY); }
  ~MtxLock() { if (s_mtx) xSemaphoreGiveRecursive(s_mtx); }
};

// =====================================================================
//  BANG GIA
// =====================================================================

// Kiem tra JSON bang gia, neu hop le thi chep vao RAM (s_products). Khong ghi flash.
static bool applyJson(const char* json, size_t len, uint32_t& versionOut) {
  JsonDocument doc;
  DeserializationError err = deserializeJson(doc, json, len);
  if (err) {
    Serial.printf("[GIA] JSON loi: %s\n", err.c_str());
    return false;
  }
  if (!doc["version"].is<uint32_t>()) {
    Serial.println("[GIA] thieu truong 'version'");
    return false;
  }
  JsonArray items = doc["items"].as<JsonArray>();
  if (items.isNull()) {
    Serial.println("[GIA] thieu mang 'items'");
    return false;
  }
  if (items.size() > MAX_PRODUCTS) {
    Serial.printf("[GIA] qua nhieu san pham (%u > %d)\n", (unsigned)items.size(), MAX_PRODUCTS);
    return false;
  }

  // Luot 1: kiem tra tung muc
  for (JsonObject it : items) {
    const char* c = it["c"] | "";
    long p = it["p"] | -1L;
    bool okCode = (strlen(c) == PRODUCT_CODE_LEN);
    for (size_t i = 0; okCode && i < PRODUCT_CODE_LEN; i++) {
      if (c[i] < '0' || c[i] > '9') okCode = false;
    }
    if (!okCode || p < 0 || p > (long)PRICE_MAX) {
      Serial.printf("[GIA] muc khong hop le (ma='%s', gia=%ld)\n", c, p);
      return false;
    }
  }

  // Luot 2: hop le het -> chep vao RAM
  uint16_t k = 0;
  for (JsonObject it : items) {
    Product& pr = s_products[k++];
    const char* n = it["n"] | "";
    const char* s = it["s"] | "";
    strlcpy(pr.code, it["c"] | "", sizeof(pr.code));
    strlcpy(pr.name, n, sizeof(pr.name));
    strlcpy(pr.lcd, (*s) ? s : n, sizeof(pr.lcd));
    pr.price = (uint32_t)it["p"].as<long>();
  }
  s_count = k;
  versionOut = doc["version"].as<uint32_t>();
  return true;
}

// Chi doc truong "version" (tiet kiem RAM)
static bool peekVersion(const char* json, size_t len, uint32_t& v) {
  JsonDocument filter;
  filter["version"] = true;
  JsonDocument doc;
  if (deserializeJson(doc, json, len, DeserializationOption::Filter(filter))) return false;
  if (!doc["version"].is<uint32_t>()) return false;
  v = doc["version"].as<uint32_t>();
  return true;
}

// Ghi file qua file tam roi doi ten, mat dien giua chung van con file cu nguyen ven
static bool saveRaw(const char* json, size_t len) {
  File f = LittleFS.open(PRICES_TMP, "w");
  if (!f) return false;
  size_t w = f.write((const uint8_t*)json, len);
  f.close();
  if (w != len) {
    LittleFS.remove(PRICES_TMP);
    return false;
  }
  LittleFS.remove(PRICES_FILE);
  return LittleFS.rename(PRICES_TMP, PRICES_FILE);
}

static void loadPricesFromFile() {
  if (!LittleFS.exists(PRICES_FILE)) {
    Serial.println("[GIA] chua co file bang gia");
    return;
  }
  File f = LittleFS.open(PRICES_FILE, "r");
  if (!f) return;
  size_t n = f.size();
  char* buf = (char*)malloc(n + 1);
  if (!buf) {
    Serial.println("[GIA] khong du RAM de doc bang gia");
    f.close();
    return;
  }
  f.readBytes(buf, n);
  buf[n] = 0;
  f.close();
  uint32_t v = 0;
  if (applyJson(buf, n, v)) {
    g_cfg.priceVersion = v;
  } else {
    Serial.println("[GIA] file bang gia hong, bo qua");
  }
  free(buf);
}

bool pricesApplyJson(const char* json, size_t len, bool saveToFlash) {
  MtxLock l;
  uint32_t v = 0;
  // Cung phien ban va file da co san -> khong ghi lai flash (giam mon flash)
  if (saveToFlash && peekVersion(json, len, v) && v == g_cfg.priceVersion && LittleFS.exists(PRICES_FILE)) {
    Serial.printf("[GIA] da o phien ban %lu, bo qua\n", (unsigned long)v);
    return true;
  }
  if (!applyJson(json, len, v)) return false;
  g_cfg.priceVersion = v;
  if (saveToFlash) {
    if (!saveRaw(json, len)) Serial.println("[GIA] CANH BAO: khong ghi duoc bang gia vao flash");
    s_prefs.putUInt("pver", v);
  }
  Serial.printf("[GIA] da cap nhat bang gia: version=%lu, %u san pham\n", (unsigned long)v, (unsigned)s_count);
  return true;
}

bool pricesFind(const char* code, Product& out) {
  MtxLock l;
  for (uint16_t i = 0; i < s_count; i++) {
    if (strncmp(s_products[i].code, code, PRODUCT_CODE_LEN) == 0) {
      out = s_products[i];
      return true;
    }
  }
  return false;
}

uint32_t pricesVersion() { MtxLock l; return g_cfg.priceVersion; }
uint16_t pricesCount()   { MtxLock l; return s_count; }

// =====================================================================
//  HANG DOI BAN GHI (moi dong 1 JSON, chi them vao cuoi file)
//  g_cfg.qOffset = vi tri dong dau tien chua duoc server xac nhan.
// =====================================================================

static void advanceQueue(size_t bytes) {
  g_cfg.qOffset += bytes;
  if (s_pending > 0) s_pending--;
  if (s_pending == 0) {              // gui het -> xoa file cho nhe
    LittleFS.remove(QUEUE_FILE);
    g_cfg.qOffset = 0;
  }
  s_prefs.putUInt("qoff", g_cfg.qOffset);
}

static void initQueue() {
  s_pending = 0;
  if (!LittleFS.exists(QUEUE_FILE)) {
    g_cfg.qOffset = 0;
    s_prefs.putUInt("qoff", 0);
    return;
  }
  File f = LittleFS.open(QUEUE_FILE, "r");
  if (!f) return;
  f.setTimeout(20);
  if (g_cfg.qOffset > f.size()) g_cfg.qOffset = 0;   // lech -> gui lai tu dau (server bo qua ban trung)
  f.seek(g_cfg.qOffset);
  while (f.available()) {
    String l = f.readStringUntil('\n');
    if (l.length() > 2) s_pending++;
  }
  f.close();
  if (s_pending == 0) {
    LittleFS.remove(QUEUE_FILE);
    g_cfg.qOffset = 0;
  }
  s_prefs.putUInt("qoff", g_cfg.qOffset);
}

bool queueAppend(const char* jsonLine) {
  MtxLock l;
  if (s_pending >= MAX_QUEUED_RECORDS) return false;
  File f = LittleFS.open(QUEUE_FILE, FILE_APPEND);
  if (!f) return false;
  size_t n = f.print(jsonLine);
  f.print('\n');
  f.close();
  if (n != strlen(jsonLine)) return false;
  s_pending++;
  return true;
}

bool queuePeek(String& line, String& id) {
  MtxLock l;
  if (s_pending == 0) return false;
  File f = LittleFS.open(QUEUE_FILE, "r");
  if (!f) return false;
  f.setTimeout(20);
  if (!f.seek(g_cfg.qOffset)) {
    f.close();
    return false;
  }
  line = f.readStringUntil('\n');
  f.close();

  JsonDocument d;
  if (line.length() < 3 || deserializeJson(d, line)) {
    Serial.println("[HANG DOI] dong hong, bo qua");
    advanceQueue(line.length() + 1);
    return false;
  }
  id = d["id"].as<String>();
  return true;
}

bool queueAck(const char* id) {
  MtxLock l;
  String line, headId;
  if (!queuePeek(line, headId)) return false;
  if (headId != id) return false;
  advanceQueue(line.length() + 1);
  return true;
}

uint16_t queuePending() { MtxLock l; return s_pending; }
bool     queueFull()    { MtxLock l; return s_pending >= MAX_QUEUED_RECORDS; }

// =====================================================================
//  CAU HINH (NVS)
// =====================================================================

bool cfgHasWifi() {
  return g_cfg.ssid[0] != 0 && g_cfg.mqttHost[0] != 0;
}

void cfgSaveWifi(const char* ssid, const char* pass, const char* host, uint16_t port) {
  MtxLock l;
  strlcpy(g_cfg.ssid, ssid, sizeof(g_cfg.ssid));
  strlcpy(g_cfg.pass, pass, sizeof(g_cfg.pass));
  strlcpy(g_cfg.mqttHost, host, sizeof(g_cfg.mqttHost));
  g_cfg.mqttPort = port;
  s_prefs.putString("ssid", g_cfg.ssid);
  s_prefs.putString("pass", g_cfg.pass);
  s_prefs.putString("mhost", g_cfg.mqttHost);
  s_prefs.putUShort("mport", g_cfg.mqttPort);
}

void cfgSaveCal(float cal) {
  MtxLock l;
  g_cfg.cal = cal;
  s_prefs.putFloat("cal", cal);
}

void cfgSaveSeq() {
  MtxLock l;
  s_prefs.putUInt("seq", g_cfg.recSeq);
}

void cfgSetForceAp(bool v) {
  MtxLock l;
  g_cfg.forceAp = v;
  s_prefs.putBool("forceap", v);
}

bool storageBegin() {
  s_mtx = xSemaphoreCreateRecursiveMutex();
  bool ok = true;

  if (!s_prefs.begin("scale", false)) {
    Serial.println("[NVS] khong mo duoc namespace 'scale'");
    ok = false;
  }
  String s;
  s = s_prefs.getString("ssid", "");
  strlcpy(g_cfg.ssid, s.c_str(), sizeof(g_cfg.ssid));
  s = s_prefs.getString("pass", "");
  strlcpy(g_cfg.pass, s.c_str(), sizeof(g_cfg.pass));
  s = s_prefs.getString("mhost", "");
  strlcpy(g_cfg.mqttHost, s.c_str(), sizeof(g_cfg.mqttHost));
  g_cfg.mqttPort     = s_prefs.getUShort("mport", DEFAULT_MQTT_PORT);
  g_cfg.cal          = s_prefs.getFloat("cal", SCALE_DEFAULT_CAL);
  g_cfg.priceVersion = s_prefs.getUInt("pver", 0);
  g_cfg.recSeq       = s_prefs.getUInt("seq", 0);
  g_cfg.qOffset      = s_prefs.getUInt("qoff", 0);
  g_cfg.forceAp      = s_prefs.getBool("forceap", false);

  if (!LittleFS.begin(true)) {
    Serial.println("[FS] khong mount duoc LittleFS");
    ok = false;
  } else {
    loadPricesFromFile();
    initQueue();
  }
  return ok;
}

// =====================================================================
//  IN DU LIEU RA SERIAL (de debug)
// =====================================================================

void storageDump() {
  MtxLock l;
  Serial.println();
  Serial.println("=============== DU LIEU TRONG BO NHO ESP32 ===============");

  Serial.println("[NVS] cau hinh:");
  Serial.printf("  ssid         = '%s'\n", g_cfg.ssid);
#if DEBUG_PRINT_WIFI_PASSWORD
  Serial.printf("  pass         = '%s'\n", g_cfg.pass);
#else
  Serial.printf("  pass         = (an, %u ky tu)\n", (unsigned)strlen(g_cfg.pass));
#endif
  Serial.printf("  mqtt         = %s:%u\n", g_cfg.mqttHost, g_cfg.mqttPort);
  Serial.printf("  cal (cnt/g)  = %.3f\n", g_cfg.cal);
  Serial.printf("  priceVersion = %lu\n", (unsigned long)g_cfg.priceVersion);
  Serial.printf("  recSeq       = %lu\n", (unsigned long)g_cfg.recSeq);
  Serial.printf("  qOffset      = %lu\n", (unsigned long)g_cfg.qOffset);
  Serial.printf("  forceAp      = %d\n", g_cfg.forceAp ? 1 : 0);

  Serial.printf("[LittleFS] da dung %u / %u byte\n", (unsigned)LittleFS.usedBytes(), (unsigned)LittleFS.totalBytes());
  File root = LittleFS.open("/");
  if (root) {
    File f = root.openNextFile();
    while (f) {
      Serial.printf("  %s  (%u byte)\n", f.name(), (unsigned)f.size());
      f = root.openNextFile();
    }
  }

  Serial.printf("[BANG GIA] version=%lu, %u san pham\n", (unsigned long)g_cfg.priceVersion, (unsigned)s_count);
  for (uint16_t i = 0; i < s_count; i++) {
    Serial.printf("  %s | %-20s | LCD: %-12s | %lu d/kg\n", s_products[i].code, s_products[i].name,
                  s_products[i].lcd, (unsigned long)s_products[i].price);
  }

  Serial.printf("[HANG DOI] %u ban ghi chua gui\n", (unsigned)s_pending);
  if (s_pending > 0) {
    File f = LittleFS.open(QUEUE_FILE, "r");
    if (f) {
      f.setTimeout(20);
      f.seek(g_cfg.qOffset);
      uint16_t shown = 0;
      while (f.available() && shown < 20) {
        String line = f.readStringUntil('\n');
        if (line.length() > 2) {
          Serial.printf("  %s\n", line.c_str());
          shown++;
        }
      }
      if (s_pending > shown) Serial.printf("  ... va %u ban ghi nua\n", (unsigned)(s_pending - shown));
      f.close();
    }
  }
  Serial.println("==========================================================");
  Serial.println();
}
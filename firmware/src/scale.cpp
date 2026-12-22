#include "scale.h"
#include <HX711.h>
#include <math.h>
#include "config.h"
#include "storage.h"

static HX711    s_hx;
static bool     s_present = false;        // HX711 da tung phan hoi
static long     s_ring[SCALE_AVG_SAMPLES];
static uint8_t  s_n = 0, s_idx = 0;
static double   s_offset = 0;             // gia tri raw ung voi 0 kg (sau tare)
static double   s_avgRaw = 0;
static float    s_grams = 0;              // khoi luong chua lam tron
static long     s_gramsRounded = 0;
static bool     s_valid = false;
static bool     s_stable = false;
static float    s_ref = 0;
static uint32_t s_refSince = 0;
static uint32_t s_lastRead = 0;

static void fillFilterWithOffset() {
  long o = (long)s_offset;
  for (uint8_t i = 0; i < SCALE_AVG_SAMPLES; i++) s_ring[i] = o;
  s_n = SCALE_AVG_SAMPLES;
  s_idx = 0;
  s_avgRaw = s_offset;
  s_grams = 0;
  s_gramsRounded = 0;
  s_ref = 0;
  s_refSince = millis();
  s_stable = false;
  s_valid = true;
  s_lastRead = millis();
}

bool scaleTare() {
  double sum = 0;
  int got = 0;
  uint32_t t0 = millis();
  while (got < SCALE_TARE_SAMPLES && millis() - t0 < 3000) {
    if (s_hx.is_ready()) {
      sum += s_hx.read();
      got++;
    } else {
      delay(5);
    }
  }
  if (got < SCALE_TARE_SAMPLES / 2) {
    Serial.println("[CAN] tare that bai (HX711 khong tra du lieu)");
    return false;
  }
  s_offset = sum / got;
  fillFilterWithOffset();
  Serial.printf("[CAN] tare xong, offset=%.0f (%d mau)\n", s_offset, got);
  return true;
}

void scaleBegin() {
  s_hx.begin(PIN_HX711_DT, PIN_HX711_SCK);
  uint32_t t0 = millis();
  while (!s_hx.is_ready() && millis() - t0 < 2000) delay(10);
  if (!s_hx.is_ready()) {
    Serial.println("[CAN] HX711 khong phan hoi - kiem tra day DT/SCK va nguon 5V");
    s_present = false;
    return;
  }
  s_present = true;
  Serial.printf("[CAN] HX711 san sang, he so = %.3f count/gram\n", g_cfg.cal);
  scaleTare();
}

void scaleUpdate() {
  uint32_t now = millis();

  if (!s_present) {                    // thu lai moi 1 giay
    static uint32_t lastTry = 0;
    if (now - lastTry >= 1000) {
      lastTry = now;
      if (s_hx.is_ready()) {
        s_present = true;
        Serial.println("[CAN] HX711 da san sang");
        scaleTare();
      }
    }
    return;
  }

  if (s_hx.is_ready()) {
    long raw = s_hx.read();
    s_lastRead = now;

    s_ring[s_idx] = raw;
    s_idx = (s_idx + 1) % SCALE_AVG_SAMPLES;
    if (s_n < SCALE_AVG_SAMPLES) s_n++;

    double sum = 0;
    for (uint8_t i = 0; i < s_n; i++) sum += s_ring[i];
    s_avgRaw = sum / s_n;

    float cal = (g_cfg.cal == 0.0f) ? 1.0f : g_cfg.cal;   // tranh chia cho 0
    s_grams = (float)((s_avgRaw - s_offset) / cal);

    long r = lroundf(s_grams / SCALE_RESOLUTION_G) * (long)SCALE_RESOLUTION_G;
    if (labs(r) <= SCALE_ZERO_BAND_G) r = 0;
    s_gramsRounded = r;
    s_valid = true;

    // On dinh: khoi luong khong lech qua SCALE_STABLE_DELTA_G trong SCALE_STABLE_TIME_MS
    if (fabsf(s_grams - s_ref) > SCALE_STABLE_DELTA_G) {
      s_ref = s_grams;
      s_refSince = now;
    }
    s_stable = (now - s_refSince) >= SCALE_STABLE_TIME_MS;
  }

  if (now - s_lastRead > 1500) {       // HX711 im lang qua lau -> coi nhu mat tin hieu
    s_valid = false;
    s_stable = false;
  }
}

bool scaleValid()    { return s_valid; }
long scaleGrams()    { return s_gramsRounded; }
bool scaleStable()   { return s_valid && s_stable; }
bool scaleOverload() { return s_valid && s_grams > SCALE_OVERLOAD_KG * 1000.0f; }

bool scaleCalibrate(float knownGrams, float& newFactor) {
  if (!s_valid || !s_stable) return false;
  if (!(knownGrams > 0.5f) || knownGrams > SCALE_MAX_KG * 1000.0f) return false;
  double diff = s_avgRaw - s_offset;
  if (fabs(diff) < 1000.0) return false;     // chua dat vat chuan len hoac vat qua nhe
  newFactor = (float)(diff / knownGrams);
  return true;
}

bool scaleSetFactor(float f) {
  if (!isfinite(f) || fabsf(f) < 1.0f) return false;
  cfgSaveCal(f);
  Serial.printf("[CAN] he so hieu chuan = %.3f count/gram\n", f);
  return true;
}
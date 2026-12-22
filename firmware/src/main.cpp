#include <Arduino.h>
#include <Wire.h>
#include <ArduinoJson.h>
#include <time.h>
#include <esp_system.h>
#include "config.h"
#include "storage.h"
#include "scale.h"
#include "keypad_input.h"
#include "lcd_ui.h"
#include "net.h"
#include "ap_config.h"

// ---------------- Thong bao tren hang 2 LCD ----------------
static char     s_msg[17] = "";
static uint32_t s_msgUntil = 0;
static bool     s_msgIsConfirm = false;   // true: "Xac nhan . ." (khoa phim, het gio thi xoa ma)
static uint32_t s_bootTag = 0;            // so ngau nhien moi lan khoi dong, de id ban ghi khong bao gio trung

static void showMsg(const char* m, uint32_t ms, bool confirm) {
  strlcpy(s_msg, m, sizeof(s_msg));
  s_msgUntil = millis() + ms;
  s_msgIsConfirm = confirm;
}

// Thanh tien (dong) = don gia (dong/kg) * gram / 1000, lam tron den 1 dong
static uint32_t calcTotal(uint32_t pricePerKg, long grams) {
  if (grams <= 0) return 0;
  return (uint32_t)(((uint64_t)pricePerKg * (uint64_t)grams + 500ULL) / 1000ULL);
}

// ---------------- Quet I2C (de kiem tra day LCD) ----------------
static void i2cScan() {
  Serial.println("[I2C] quet bus...");
  int found = 0;
  for (uint8_t addr = 1; addr < 127; addr++) {
    Wire.beginTransmission(addr);
    if (Wire.endTransmission() == 0) {
      Serial.printf("  tim thay thiet bi o 0x%02X%s\n", addr, addr == LCD_I2C_ADDR ? "  (PCF8574 - LCD)" : "");
      found++;
    }
  }
  if (!found) Serial.println("  khong thay thiet bi I2C nao - kiem tra day SDA/SCL");
}

// ---------------- Tao ban ghi can va dua vao hang doi ----------------
static bool recordCommit(const Product& p, long grams) {
  g_cfg.recSeq++;
  cfgSaveSeq();

  char id[40];
  snprintf(id, sizeof(id), "%s-%08lX-%lu", DEVICE_ID, (unsigned long)s_bootTag, (unsigned long)g_cfg.recSeq);

  uint32_t total = calcTotal(p.price, grams);

  JsonDocument d;
  d["id"]    = id;
  d["code"]  = p.code;
  d["name"]  = p.name;
  d["price"] = p.price;
  d["g"]     = grams;
  d["total"] = (uint32_t)total;
  d["ts"]    = netTimeValid() ? (uint32_t)time(nullptr) : (uint32_t)0;   // 0 = chua co gio, server tu gan gio nhan

  String line;
  serializeJson(d, line);
  bool ok = queueAppend(line.c_str());
  Serial.printf("[GHI] %s -> %s\n", line.c_str(), ok ? "da luu vao hang doi" : "LOI");
  return ok;
}

// ---------------- Nhan Enter ----------------
static void doEnter() {
  Product p;
  if (!pricesFind(keypadCode(), p)) {
    keypadClear();
    showMsg("Khong co ma", INFO_MSG_MS, false);
    return;
  }
  if (scaleOverload())               { showMsg("Qua tai!", INFO_MSG_MS, false);       return; }
  if (!scaleValid())                 { showMsg("Loi HX711", INFO_MSG_MS, false);      return; }
  long g = scaleGrams();
  if (g < SCALE_MIN_RECORD_G)        { showMsg("Chua co hang", INFO_MSG_MS, false);   return; }
  if (!scaleStable())                { showMsg("Chua on dinh", INFO_MSG_MS, false);   return; }
  if (queueFull())                   { showMsg("Bo nho day", INFO_MSG_MS, false);     return; }
  if (!recordCommit(p, g))           { showMsg("Loi luu du lieu", INFO_MSG_MS, false); return; }

  netKick();
  showMsg("Xac nhan . .", CONFIRM_MSG_MS, true);   // hang 1 giu nguyen, het 1s se xoa ma de nhap hang moi
}

static void handleKeys() {
  if (s_msg[0] && s_msgIsConfirm) {     // dang hien "Xac nhan . ." -> bo qua phim
    keypadDiscard();
    return;
  }
  KeyEvent e = keypadPoll();
  if (e == KEY_NONE) return;

  if (e == KEY_DIGIT || e == KEY_DELETE) {
    if (s_msg[0] && !s_msgIsConfirm) s_msg[0] = 0;   // bat dau go thi tat thong bao loi
  }
  if (e == KEY_DIGIT && keypadLen() == PRODUCT_CODE_LEN) {
    Product p;
    if (!pricesFind(keypadCode(), p)) {
      keypadClear();                                  // ma khong ton tai: xoa ma vua nhap
      showMsg("Khong co ma", INFO_MSG_MS, false);
    }
  } else if (e == KEY_ENTER) {
    doEnter();
  }
}

// ---------------- Lenh tu dashboard ----------------
static void handleNetCommands() {
  NetCmd c;
  while (netPollCommand(c)) {
    switch (c.type) {
      case CMD_TARE:
        if (scaleTare()) netPostEvent("tared", NAN, nullptr);
        else             netPostEvent("error", NAN, "tare_failed");
        break;

      case CMD_CALIBRATE: {
        float nf;
        if (scaleCalibrate(c.value, nf) && scaleSetFactor(nf)) {
          netPostEvent("calibrated", nf, nullptr);
          netRequestStatus();
        } else {
          netPostEvent("error", NAN, "calibrate_failed");
        }
        break;
      }

      case CMD_SET_CAL:
        if (fabsf(c.value - g_cfg.cal) > 1e-6f && scaleSetFactor(c.value)) {
          netRequestStatus();
        }
        break;

      default: break;
    }
  }
}

// ---------------- Giu nut BOOT 3s -> che do AP ----------------
static void handleBootButton() {
  static uint32_t since = 0;
  if (digitalRead(PIN_BOOT_BTN) == LOW) {
    if (!since) {
      since = millis();
    } else if (millis() - since >= BOOT_HOLD_MS) {
      Serial.println("[BOOT] giu 3s -> khoi dong lai vao che do cau hinh AP");
      lcdShowText("Dang vao che do", "cau hinh...");
      cfgSetForceAp(true);
      delay(500);
      ESP.restart();
    }
  } else {
    since = 0;
  }
}

// ---------------- Ve LCD ----------------
static void refreshLcd() {
  static uint32_t last = 0;
  uint32_t now = millis();
  if (now - last < LCD_REFRESH_MS) return;
  last = now;

  if (s_msg[0] && (int32_t)(now - s_msgUntil) >= 0) {   // het han thong bao
    s_msg[0] = 0;
    if (s_msgIsConfirm) keypadClear();
  }

  LcdView v;
  memset(&v, 0, sizeof(v));
  v.valid    = scaleValid();
  v.grams    = scaleGrams();
  v.overload = scaleOverload();
  strlcpy(v.code, keypadCode(), sizeof(v.code));
  v.codeLen  = keypadLen();
  uint8_t ns = netState();
  v.wifiChar = (ns == 2) ? 'W' : (ns == 1) ? 'w' : 'x';

  Product p;
  if (v.codeLen == PRODUCT_CODE_LEN && pricesFind(v.code, p)) {
    v.hasProduct = true;
    strlcpy(v.name, p.lcd, sizeof(v.name));
    v.price = v.overload ? 0 : calcTotal(p.price, v.grams);   // hang 2 LCD: thanh tien theo so can
  }
  strlcpy(v.msg, s_msg, sizeof(v.msg));
  lcdDraw(v);
}

// =====================================================================
void setup() {
  Serial.begin(115200);
  delay(300);
  Serial.println();
  Serial.printf("=== CAN DIEN TU 5KG | firmware %s | thiet bi %s ===\n", FW_VERSION, DEVICE_ID);

  s_bootTag = (uint32_t)esp_random();
  pinMode(PIN_BOOT_BTN, INPUT_PULLUP);

  Wire.begin(PIN_I2C_SDA, PIN_I2C_SCL);
  i2cScan();
  lcdBegin();
  lcdShowText("CAN DIEN TU 5KG", "Dang khoi dong..");

  storageBegin();
  storageDump();                 // in toan bo du lieu trong bo nho de debug

  keypadBegin();
  scaleBegin();                  // tare luc khoi dong: luc nay mat can phai trong

  if (!cfgHasWifi() || g_cfg.forceAp) {
    apRun();                     // khong tra ve (luu xong tu khoi dong lai)
  }

  netBegin();
  Serial.println("[SETUP] xong, vao che do hoat dong binh thuong");
}

void loop() {
  scaleUpdate();
  netSetLive(scaleGrams(), scaleValid(), scaleStable(), scaleOverload());   // so can truc tiep cho dashboard
  handleBootButton();
  handleNetCommands();
  handleKeys();
  refreshLcd();
  delay(2);
}
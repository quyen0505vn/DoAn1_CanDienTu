#include "lcd_ui.h"
#include <Wire.h>
#include <hd44780.h>
#include <hd44780ioClass/hd44780_I2Cexp.h>

static hd44780_I2Cexp s_lcd;          // tu dong tim dia chi I2C va kieu noi chan PCF8574
static bool s_ok = false;
static bool s_blink = false;
static char s_last[LCD_ROWS][LCD_COLS + 1];   // noi dung da in, chi in lai khi thay doi (chong nhap nhay)

// Ghi 1 hang (text phai du dung LCD_COLS ky tu). Ky tu ngoai ASCII in thanh '?'
static void putRow(uint8_t row, const char* text) {
  char clean[LCD_COLS + 1];
  for (uint8_t i = 0; i < LCD_COLS; i++) {
    char c = text[i];
    clean[i] = (c >= 32 && c < 127) ? c : '?';
  }
  clean[LCD_COLS] = 0;
  if (strcmp(clean, s_last[row]) == 0) return;
  s_lcd.setCursor(0, row);
  s_lcd.print(clean);
  memcpy(s_last[row], clean, sizeof(clean));
}

static void copyAt(char* row, uint8_t col, const char* src, uint8_t maxLen) {
  for (uint8_t i = 0; i < maxLen && src[i]; i++) row[col + i] = src[i];
}

// 172800 -> "172.8k", 12900 -> "12.9k", 20000 -> "20k", 900 -> "900", 1500000 -> "1500k"
static void formatPrice(uint32_t p, char* out) {
  if (p < 1000) {
    snprintf(out, 12, "%lu", (unsigned long)p);
    return;
  }
  if (p >= 1000000) {
    snprintf(out, 12, "%luk", (unsigned long)((p + 500) / 1000));
    return;
  }
  uint32_t tenths = (p + 50) / 100;          // lam tron den 100 dong
  uint32_t whole = tenths / 10;
  uint32_t frac = tenths % 10;
  if (frac) snprintf(out, 12, "%lu.%luk", (unsigned long)whole, (unsigned long)frac);
  else      snprintf(out, 12, "%luk", (unsigned long)whole);
}

bool lcdBegin() {
  int status = s_lcd.begin(LCD_COLS, LCD_ROWS);
  if (status) {
    Serial.printf("[LCD] khoi tao that bai (ma %d) - kiem tra day SDA/SCL va dia chi PCF8574\n", status);
    s_ok = false;
    return false;
  }
  s_ok = true;
  memset(s_last, 0, sizeof(s_last));
  s_lcd.clear();
  Serial.println("[LCD] khoi tao OK");
  return true;
}

void lcdShowText(const char* line1, const char* line2) {
  if (!s_ok) return;
  if (s_blink) {
    s_lcd.noBlink();
    s_blink = false;
  }
  char r1[LCD_COLS + 1], r2[LCD_COLS + 1];
  memset(r1, ' ', LCD_COLS); r1[LCD_COLS] = 0;
  memset(r2, ' ', LCD_COLS); r2[LCD_COLS] = 0;
  copyAt(r1, 0, line1, LCD_COLS);
  copyAt(r2, 0, line2, LCD_COLS);
  putRow(0, r1);
  putRow(1, r2);
}

void lcdDraw(const LcdView& v) {
  if (!s_ok) return;

  char r1[LCD_COLS + 1], r2[LCD_COLS + 1];
  memset(r1, ' ', LCD_COLS); r1[LCD_COLS] = 0;
  memset(r2, ' ', LCD_COLS); r2[LCD_COLS] = 0;

  // ----- Hang 1: so can | ma san pham | trang thai WiFi -----
  char w[16];
  if (v.overload) {
    strcpy(w, "QUA TAI");
  } else if (!v.valid) {
    strcpy(w, "-.---kg");
  } else {
    float kg = v.grams / 1000.0f;
    if (v.grams < 0) snprintf(w, sizeof(w), "%.2fkg", kg);   // am: bot 1 chu so de vua 7 o
    else             snprintf(w, sizeof(w), "%.3fkg", kg);   // vd 2.523kg
  }
  copyAt(r1, LCD_COL_WEIGHT, w, LCD_WEIGHT_CELLS);

  for (uint8_t i = 0; i < PRODUCT_CODE_LEN; i++) {
    r1[LCD_COL_CODE + i] = (i < v.codeLen) ? v.code[i] : '_';
  }
  r1[LCD_COL_WIFI] = v.wifiChar;

  // ----- Hang 2: thong bao hoac ten + gia -----
  if (v.msg[0]) {
    copyAt(r2, 0, v.msg, LCD_COLS);
  } else if (v.hasProduct) {
    copyAt(r2, 0, v.name, LCD_NAME_CELLS);          // ten dai thi bi cat bot
    char p[16];
    formatPrice(v.price, p);
    uint8_t len = strlen(p);
    if (len > LCD_PRICE_CELLS) len = LCD_PRICE_CELLS;
    copyAt(r2, LCD_COL_PRICE + (LCD_PRICE_CELLS - len), p, len);   // can phai
  }

  putRow(0, r1);
  putRow(1, r2);

  // Con tro nhap nhay o vi tri nhap ma
  if (!s_blink) {
    s_lcd.blink();
    s_blink = true;
  }
  s_lcd.setCursor(LCD_COL_CODE + v.codeLen, 0);
}
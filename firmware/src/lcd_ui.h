#pragma once
#include <Arduino.h>
#include "config.h"

// Moi thu can de ve man hinh hoat dong binh thuong
struct LcdView {
  bool     valid;                         // dang doc duoc HX711
  long     grams;                         // khoi luong (gram)
  bool     overload;
  char     code[PRODUCT_CODE_LEN + 1];    // ma dang nhap
  uint8_t  codeLen;
  char     wifiChar;                      // 'W' du mang, 'w' co WiFi chua co MQTT, 'x' mat WiFi
  bool     hasProduct;                    // ma hop le va co trong bang gia
  char     name[PRODUCT_LCD_BYTES + 1];   // ten khong dau
  uint32_t price;
  char     msg[17];                       // neu khac rong: thay the toan bo hang 2
};

bool lcdBegin();                                        // khoi tao LCD (goi sau Wire.begin)
void lcdShowText(const char* line1, const char* line2); // man hinh chu tinh (khoi dong, che do AP...)
void lcdDraw(const LcdView& v);                         // man hinh hoat dong binh thuong
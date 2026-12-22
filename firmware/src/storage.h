#pragma once
#include <Arduino.h>
#include "config.h"

// ---------- Du lieu ----------
struct Product {
  char     code[PRODUCT_CODE_LEN + 1];   // "001"
  char     name[PRODUCT_NAME_BYTES + 1]; // ten day du (UTF-8, co dau) - gui len server kem ban ghi can
  char     lcd[PRODUCT_LCD_BYTES + 1];   // ten khong dau de hien tren LCD
  uint32_t price;                        // dong / kg
};

struct Config {
  char     ssid[33];
  char     pass[65];
  char     mqttHost[64];
  uint16_t mqttPort;
  float    cal;            // he so hieu chuan: so count tren moi gram
  uint32_t priceVersion;   // phien ban bang gia dang giu
  uint32_t recSeq;         // dem tong so ban ghi da tao
  uint32_t qOffset;        // vi tri (byte) dong dau tien chua gui trong /queue.txt
  bool     forceAp;        // lan khoi dong ke tiep vao che do AP
};

extern Config g_cfg;

// ---------- Khoi tao / debug ----------
bool storageBegin();   // mo NVS + LittleFS, nap bang gia va hang doi
void storageDump();    // in toan bo du lieu dang luu ra Serial

// ---------- Cau hinh (NVS) ----------
bool cfgHasWifi();
void cfgSaveWifi(const char* ssid, const char* pass, const char* host, uint16_t port);
void cfgSaveCal(float cal);
void cfgSaveSeq();
void cfgSetForceAp(bool v);

// ---------- Bang gia (LittleFS /prices.json) ----------
bool     pricesApplyJson(const char* json, size_t len, bool saveToFlash);
bool     pricesFind(const char* code, Product& out);
uint32_t pricesVersion();
uint16_t pricesCount();

// ---------- Hang doi ban ghi chua gui (LittleFS /queue.txt) ----------
bool     queueAppend(const char* jsonLine);
bool     queuePeek(String& line, String& id);   // lay dong dau chua gui
bool     queueAck(const char* id);              // server da nhan -> bo dong dau neu id khop
uint16_t queuePending();
bool     queueFull();
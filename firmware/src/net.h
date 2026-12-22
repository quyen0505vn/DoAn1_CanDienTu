#pragma once
#include <Arduino.h>

// Lenh tu web gui xuong ESP (do task mang nhan, task chinh xu ly)
enum NetCmdType : uint8_t {
  CMD_NONE = 0,
  CMD_TARE,
  CMD_CALIBRATE,   // value = khoi luong vat chuan (gram)
  CMD_SET_CAL      // value = he so hieu chuan (count/gram)
};

struct NetCmd {
  uint8_t type;
  float   value;
};

void    netBegin();                       // tao task mang (WiFi + MQTT + NTP) chay nen o core 0
uint8_t netState();                       // 0: mat WiFi, 1: co WiFi chua co MQTT, 2: day du
bool    netTimeValid();                   // da dong bo gio qua NTP
bool    netPollCommand(NetCmd& out);      // lay lenh tu web (khong chan)
void    netKick();                        // co ban ghi moi -> gui ngay
void    netSetLive(long grams, bool valid, bool stable, bool overload);  // cap nhat so can truc tiep (goi moi vong loop)
void    netRequestStatus();               // yeu cau gui lai trang thai len server
// Gui su kien len server (an toan khi goi tu task chinh). cal = NAN neu khong co; msg co the la nullptr
void    netPostEvent(const char* type, float cal, const char* msg);
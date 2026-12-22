#pragma once
#include <Arduino.h>

// ============================================================
//  config.h - toan bo chan GPIO va hang so cua can dien tu
//  Muon doi day noi hay thong so nao thi sua o day.
// ============================================================

#define FW_VERSION   "1.1.0"
#define DEVICE_ID    "can01"      // phai TRUNG voi DEVICE_ID trong server/.env

// ---------------- Chan GPIO ----------------
#define PIN_HX711_DT     22
#define PIN_HX711_SCK    23
#define PIN_I2C_SDA      32
#define PIN_I2C_SCL      33
#define PIN_BOOT_BTN      0       // nut BOOT tren board: giu 3s (khi can dang chay) de vao che do cau hinh AP

#define KEYPAD_ROW_PINS  {16, 17, 18, 19}   // hang 1..4
#define KEYPAD_COL_PINS  {25, 26, 27}       // cot 1..3

// ---------------- LCD 16x2 (PCF8574) ----------------
#define LCD_I2C_ADDR     0x20     // chi dung de ghi chu khi quet I2C; thu vien hd44780 tu do dia chi
#define LCD_COLS         16
#define LCD_ROWS          2

// Bo cuc hang 1: [0..6] so can | [7] cach | [8..10] ma SP | [11..14] trong | [15] trang thai WiFi
#define LCD_COL_WEIGHT    0
#define LCD_WEIGHT_CELLS  7
#define LCD_COL_CODE      8
#define LCD_COL_WIFI     15
// Bo cuc hang 2: [0..8] ten SP (9 o) | [9] cach | [10..15] gia (6 o)
#define LCD_NAME_CELLS    9
#define LCD_COL_PRICE    10
#define LCD_PRICE_CELLS   6

// ---------------- Can ----------------
#define SCALE_MAX_KG            5.0f
#define SCALE_OVERLOAD_KG       5.05f    // vuot nguong nay thi bao QUA TAI
#define SCALE_DEFAULT_CAL       420.0f   // he so mac dinh (count / gram), se chinh tren web
#define SCALE_AVG_SAMPLES       5        // so mau lay trung binh (HX711 ~10 mau/giay)
#define SCALE_RESOLUTION_G      1        // lam tron den bao nhieu gram
#define SCALE_ZERO_BAND_G       2        // |khoi luong| <= nguong nay thi hien 0.000
#define SCALE_STABLE_DELTA_G    3        // dao dong nho hon muc nay coi la on dinh
#define SCALE_STABLE_TIME_MS    600      // phai on dinh lien tuc bay nhieu ms
#define SCALE_MIN_RECORD_G      5        // nho hon nguong nay thi khong cho Enter
#define SCALE_TARE_SAMPLES      10

// ---------------- San pham / bang gia ----------------
#define PRODUCT_CODE_LEN        3
#define PRODUCT_NAME_BYTES      40       // do dai ten day du (UTF-8, tinh theo byte)
#define PRODUCT_LCD_BYTES       20       // ten khong dau dung cho LCD
#define MAX_PRODUCTS            150      // so san pham toi da (server cung gioi han nhu vay)
#define PRICE_MAX               10000000 // gia toi da (dong/kg)

// ---------------- Hien thi ----------------
#define LCD_REFRESH_MS          100
#define CONFIRM_MSG_MS          1000     // thoi gian hien "Xac nhan . ."
#define INFO_MSG_MS             1500     // thoi gian hien cac thong bao loi ngan

// ---------------- Mang ----------------
#define WIFI_RETRY_INTERVAL_MS  10000
#define MQTT_RETRY_INTERVAL_MS  5000
#define MQTT_BUFFER_SIZE        20480    // du cho bang gia 150 san pham
#define RECORD_RESEND_MS        8000     // chua nhan ack thi gui lai ban ghi sau bay nhieu ms
#define STATUS_INTERVAL_MS      30000
#define WEIGHT_PUBLISH_MS       250      // gui so can truc tiep len server toi da 4 lan/giay khi so can doi
#define WEIGHT_HEARTBEAT_MS     2000     // so can khong doi van gui moi 2 giay de dashboard biet can con song
#define NTP_SERVER1             "pool.ntp.org"
#define NTP_SERVER2             "time.google.com"
#define GMT_OFFSET_SEC          (7 * 3600)   // UTC+7
#define DEFAULT_MQTT_PORT       1883


// ---------------- Che do AP cau hinh ----------------
#define AP_SSID                 "CanDienTu-Setup"
#define AP_PASSWORD             "12345678"   // it nhat 8 ky tu
#define AP_TIMEOUT_MS           300000       // 5 phut khong luu gi thi tu khoi dong lai
#define BOOT_HOLD_MS            3000

// ---------------- Hang doi ban ghi offline ----------------
#define MAX_QUEUED_RECORDS      500

// ---------------- Debug ----------------
#define DEBUG_PRINT_WIFI_PASSWORD 1   // 1: in ca mat khau WiFi trong ban dump luc khoi dong; 0: an
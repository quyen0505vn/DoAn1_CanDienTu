#include "ap_config.h"
#include <WiFi.h>
#include <WebServer.h>
#include "config.h"
#include "storage.h"
#include "lcd_ui.h"

static WebServer s_server(80);
static String    s_options;          // danh sach WiFi quet duoc (dang <option>)
static uint32_t  s_restartAt = 0;

static const char PAGE_TOP[] PROGMEM = R"HTML(<!doctype html>
<html lang="vi"><head><meta charset="utf-8">
<meta name="viewport" content="width=device-width,initial-scale=1">
<title>Cấu hình cân điện tử</title>
<style>
body{font-family:system-ui,sans-serif;background:#f3f4f6;margin:0;padding:16px}
.card{max-width:420px;margin:0 auto;background:#fff;border-radius:12px;padding:20px;box-shadow:0 2px 8px rgba(0,0,0,.1)}
h1{font-size:20px;margin:0 0 4px}
p{color:#555;font-size:14px;margin:0 0 16px}
label{display:block;font-weight:600;font-size:14px;margin:12px 0 4px}
input{width:100%;box-sizing:border-box;padding:10px;font-size:16px;border:1px solid #bbb;border-radius:8px}
button{margin-top:20px;width:100%;padding:12px;font-size:16px;border:0;border-radius:8px;background:#2563eb;color:#fff}
small{color:#777}
</style></head><body><div class="card">
<h1>Cấu hình cân điện tử</h1>
<p>Nhập Wi-Fi và địa chỉ máy chủ MQTT (máy đang chạy Mosquitto).</p>
<form method="POST" action="/save">
)HTML";

static const char PAGE_BOTTOM[] PROGMEM = R"HTML(<button type="submit">Lưu và khởi động lại</button>
</form></div></body></html>
)HTML";

static String htmlEscape(const char* s) {
  String out;
  for (; *s; s++) {
    switch (*s) {
      case '&':  out += "&amp;";  break;
      case '<':  out += "&lt;";   break;
      case '>':  out += "&gt;";   break;
      case '"':  out += "&quot;"; break;
      case '\'': out += "&#39;";  break;
      default:   out += *s;
    }
  }
  return out;
}

static void handleRoot() {
  String html = PAGE_TOP;
  html += "<label>Tên Wi-Fi (SSID)</label><input name='ssid' list='ssids' maxlength='32' required value='";
  html += htmlEscape(g_cfg.ssid);
  html += "'><datalist id='ssids'>";
  html += s_options;
  html += "</datalist>";
  html += "<label>Mật khẩu Wi-Fi</label><input name='pass' type='password' maxlength='64'>";
  html += "<small>Để trống nếu giữ nguyên mật khẩu cũ (hoặc Wi-Fi không có mật khẩu).</small>";
  html += "<label>Địa chỉ máy chủ MQTT</label><input name='host' maxlength='63' required placeholder='VD: 192.168.1.10' value='";
  html += htmlEscape(g_cfg.mqttHost);
  html += "'>";
  html += "<label>Cổng MQTT</label><input name='port' type='number' min='1' max='65535' required value='";
  html += String(g_cfg.mqttPort);
  html += "'>";
  html += PAGE_BOTTOM;
  s_server.send(200, "text/html; charset=utf-8", html);
}

static void handleSave() {
  String ssid = s_server.arg("ssid");
  String pass = s_server.arg("pass");
  String host = s_server.arg("host");
  long port = s_server.arg("port").toInt();
  ssid.trim();
  host.trim();

  if (ssid.isEmpty() || host.isEmpty() || port < 1 || port > 65535 ||
      ssid.length() > 32 || pass.length() > 64 || host.length() > 63) {
    s_server.send(400, "text/html; charset=utf-8",
                  "<meta charset='utf-8'><body style='font-family:sans-serif;padding:24px'>"
                  "<h2>Dữ liệu không hợp lệ</h2><p><a href='/'>Quay lại</a></p></body>");
    return;
  }
  if (pass.isEmpty() && ssid == g_cfg.ssid) pass = g_cfg.pass;   // giu mat khau cu

  cfgSaveWifi(ssid.c_str(), pass.c_str(), host.c_str(), (uint16_t)port);
  Serial.printf("[AP] da luu: ssid='%s', mqtt=%s:%ld\n", ssid.c_str(), host.c_str(), port);

  s_server.send(200, "text/html; charset=utf-8",
                "<!doctype html><html><head><meta charset='utf-8'>"
                "<meta name='viewport' content='width=device-width,initial-scale=1'></head>"
                "<body style='font-family:sans-serif;padding:24px'>"
                "<h2>Đã lưu cấu hình</h2><p>Cân đang khởi động lại và sẽ kết nối vào Wi-Fi mới.</p></body></html>");
  s_restartAt = millis() + 1500;
}

static void scanNetworks() {
  s_options = "";
  WiFi.mode(WIFI_STA);
  WiFi.disconnect();
  delay(100);
  int n = WiFi.scanNetworks();
  Serial.printf("[AP] quet duoc %d mang WiFi\n", n);
  for (int i = 0; i < n && i < 20; i++) {
    s_options += "<option value='";
    s_options += htmlEscape(WiFi.SSID(i).c_str());
    s_options += "'>";
  }
  WiFi.scanDelete();
}

void apRun() {
  cfgSetForceAp(false);          // lan khoi dong sau tro lai che do binh thuong
  Serial.println();
  Serial.println("[AP] === CHE DO CAU HINH ===");

  lcdShowText("Che do cau hinh", "Dang quet WiFi..");
  scanNetworks();

  WiFi.mode(WIFI_AP);
  WiFi.softAP(AP_SSID, AP_PASSWORD);
  IPAddress ip = WiFi.softAPIP();
  Serial.printf("[AP] WiFi: %s | mat khau: %s | trang cau hinh: http://%s\n", AP_SSID, AP_PASSWORD, ip.toString().c_str());
  lcdShowText("Cau hinh WiFi", ip.toString().c_str());

  s_server.on("/", HTTP_GET, handleRoot);
  s_server.on("/save", HTTP_POST, handleSave);
  s_server.onNotFound([]() {
    s_server.sendHeader("Location", "/");
    s_server.send(302, "text/plain", "");
  });
  s_server.begin();

  uint32_t start = millis();
  for (;;) {
    s_server.handleClient();
    if (s_restartAt && (int32_t)(millis() - s_restartAt) >= 0) {
      delay(200);
      ESP.restart();
    }
    if (millis() - start > AP_TIMEOUT_MS) {
      if (cfgHasWifi()) ESP.restart();     // da co cau hinh cu -> thoat ve che do binh thuong
      start = millis();                    // chua co cau hinh -> o lai cho den khi nhap
    }
    delay(2);
  }
}
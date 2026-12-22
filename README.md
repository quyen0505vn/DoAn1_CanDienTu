# Cân điện tử 5 kg dùng ESP32 (IoT)

Cân điện tử tính tiền theo mã sản phẩm. ESP32 đọc cảm biến khối lượng (HX711), hiển thị trên LCD 16x2 và nhận mã sản phẩm từ bàn phím 4x3. Dữ liệu cân được gửi qua MQTT (Mosquitto) tới server Node.js, lưu vào MySQL và hiển thị trên Web Dashboard theo thời gian thực.

## 1. Kiến trúc

```
ESP32 (cân)  <--MQTT :1883-->  Mosquitto  <--MQTT :1883-->  Backend Node.js  <--SQL :3306-->  MySQL
                                                                  |
                                                         HTTP + SSE :3000
                                                                  |
                                                          Web Dashboard (trình duyệt)
```

| Kết nối | Địa chỉ đích | Cổng | Client ID |
|---|---|---|---|
| ESP32 → Mosquitto | IP của máy chạy Mosquitto (nhập ở trang cấu hình) | 1883 | `can01-<MAC>` |
| Backend → Mosquitto | `localhost` | 1883 | `server-can01-<số ngẫu nhiên>` |
| Trình duyệt → Backend | `http://localhost:3000` | 3000 | — |
| Backend → MySQL | `localhost` | 3306 | — |
| Điện thoại hoặc máy tính → ESP32 (chế độ cấu hình) | `http://192.168.4.1` | 80 | — |

## 2. Cấu trúc thư mục

```
can-dien-tu/
├── docs/
├── mosquitto/
│   └── candientu.conf        cấu hình broker
├── firmware/                 mã ESP32 (PlatformIO)
│   ├── platformio.ini
│   └── src/                  main, config, scale, keypad_input, lcd_ui, storage, net, ap_config
└── server/                   Backend Node.js và Dashboard
    ├── .env                  cấu hình (không đưa lên git)
    ├── start.bat             chạy server, tự khởi động lại khi dừng
    ├── sql/schema.sql        tạo cơ sở dữ liệu
    ├── src/                  server.js, database.js, mqtt.js, events.js, middleware/, routes/
    └── public/               login.html, index.html, app.js, style.css
```

## 3. Yêu cầu

**Phần cứng:** ESP32 DevKit, cảm biến tải + module HX711, LCD 16x2 có module I2C (PCF8574), bàn phím ma trận 4x3.

**Phần mềm (máy tính chạy server, Windows):**
- Node.js 18 trở lên
- MySQL 8 (kèm MySQL Workbench hoặc dòng lệnh `mysql`)
- Mosquitto
- VS Code với tiện ích PlatformIO (để nạp firmware)

Máy tính và ESP32 phải ở **cùng một mạng Wi-Fi**.

## 4. Cài đặt

### 4.1. Tạo cơ sở dữ liệu

Mở `server/sql/schema.sql` trong MySQL Workbench và chạy toàn bộ (biểu tượng tia sét), hoặc dùng dòng lệnh:

```
mysql -u root -p < server/sql/schema.sql
```

Kiểm tra: `USE candientu; SHOW TABLES;` phải thấy ba bảng `products`, `weigh_history`, `settings`.

### 4.2. Cấu hình Mosquitto

1. Tệp `mosquitto/candientu.conf` có nội dung:
   ```
   listener 1883
   allow_anonymous true
   ```
   Cấu hình này không yêu cầu tài khoản, chỉ phù hợp khi chạy trong mạng nội bộ.
2. Mở `mosquitto.conf` của Mosquitto (trong thư mục cài đặt) bằng Notepad **quyền Administrator**, thêm một dòng ở cuối. Lưu ý trỏ tới **thư mục**, không trỏ tới tệp:
   ```
   include_dir <đường dẫn tới thư mục mosquitto của dự án>
   ```
   Dùng dấu `/` trong đường dẫn, ví dụ `D:/can-dien-tu/mosquitto`.
3. Mở CMD **quyền Administrator**, chạy để Mosquitto tự khởi động cùng Windows:
   ```
   sc config mosquitto start= auto
   net stop mosquitto
   net start mosquitto
   ```
   Nếu `sc query mosquitto` báo chưa có dịch vụ thì cần đăng ký service Mosquitto trước.

### 4.3. Cấu hình và chạy server

1. Tạo tệp `server/.env` (nếu chưa có) theo mẫu dưới, điền giá trị của bạn vào chỗ `<...>`:
   ```
   PORT=3000
   # Phải trùng DEVICE_ID trong firmware/src/config.h
   DEVICE_ID=can01
   DASHBOARD_PASSWORD=<mật khẩu đăng nhập Dashboard>
   SESSION_SECRET=<chuỗi ngẫu nhiên dài>
   MQTT_URL=mqtt://localhost:1883
   DB_HOST=localhost
   DB_PORT=3306
   DB_USER=<tài khoản MySQL>
   DB_PASSWORD=<mật khẩu MySQL>
   DB_NAME=candientu
   ```
   Tạo `SESSION_SECRET` ngẫu nhiên bằng lệnh:
   ```
   node -e "console.log(require('crypto').randomBytes(32).toString('hex'))"
   ```
2. Cài thư viện và chạy (trong thư mục `server`):
   ```
   npm.cmd install
   npm.cmd start
   ```
   Hoặc nhấp đúp `start.bat` (tự khởi động lại sau 5 giây nếu server dừng).
3. Kết quả đúng là ba dòng:
   ```
   [DB] đã kết nối MySQL
   [MQTT] đã kết nối mqtt://localhost:1883
   [WEB] Dashboard: http://localhost:3000
   ```
4. Mở `http://localhost:3000` và đăng nhập bằng `DASHBOARD_PASSWORD`.

### 4.4. Nạp firmware cho ESP32

1. Mở thư mục `firmware` bằng VS Code (PlatformIO sẽ tự cài thư viện khai báo trong `platformio.ini`: HX711, hd44780, Keypad, PubSubClient, ArduinoJson).
2. Kiểm tra `firmware/src/config.h`: `DEVICE_ID` phải trùng với `.env`; chân GPIO phải khớp mạch của bạn.

   | Thiết bị | Chân ESP32 |
   |---|---|
   | HX711 DT / SCK | GPIO 22 / 23 |
   | LCD I2C SDA / SCL | GPIO 32 / 33 |
   | Bàn phím, hàng 1 đến 4 | GPIO 16, 17, 18, 19 |
   | Bàn phím, cột 1 đến 3 | GPIO 25, 26, 27 |
   | Nút vào chế độ cấu hình | GPIO 0 (nút BOOT) |

3. Cắm ESP32 qua USB, chọn **Upload** trong PlatformIO. Khi cần xem log, dùng **Monitor** (tốc độ 115200).
4. Đổi `AP_PASSWORD` trong `config.h` thành mật khẩu của riêng bạn trước khi nạp, và đặt `DEBUG_PRINT_WIFI_PASSWORD` về `0` nếu không muốn in mật khẩu Wi-Fi ra Serial.

### 4.5. Cấu hình Wi-Fi và địa chỉ MQTT cho cân

Lần đầu bật (chưa có cấu hình), cân tự vào chế độ cấu hình. Khi cân đang chạy, giữ nút BOOT khoảng 3 giây để vào lại.

1. Dùng điện thoại hoặc máy tính kết nối Wi-Fi **CanDienTu-Setup** (mật khẩu là `AP_PASSWORD` trong `config.h`).
2. Mở `http://192.168.4.1`.
3. Nhập tên Wi-Fi, mật khẩu Wi-Fi, **địa chỉ IP của máy tính chạy Mosquitto** và cổng (mặc định 1883), rồi lưu. Không nhập `localhost`, vì với ESP32 `localhost` là chính nó.
4. Xem IP máy tính bằng lệnh `ipconfig` (dòng *IPv4 Address* của card Wi-Fi).

Khi cân kết nối được, biểu tượng Wi-Fi trên LCD sáng và Dashboard hiện trạng thái trực tuyến.

## 5. Sử dụng

1. Trên Dashboard, vào tab sản phẩm để thêm sản phẩm với mã 3 chữ số, tên và đơn giá.
2. Đặt vật lên cân, nhập mã sản phẩm trên bàn phím, cân hiển thị khối lượng và thành tiền. Mỗi lần xác nhận, bản ghi được gửi lên server và hiện ở tab lịch sử.
3. Nếu cân lệch, vào tab **Cài đặt cân** để đặt về 0 (tare) hoặc hiệu chuẩn bằng vật có khối lượng đã biết.
4. Mất mạng thì cân lưu bản ghi vào hàng đợi và gửi lại khi có kết nối.

## 6. Xử lí sự cố

| Hiện tượng | Cách kiểm tra |
|---|---|
| Server báo thiếu biến môi trường | Kiểm tra `.env` có `DASHBOARD_PASSWORD` và `SESSION_SECRET` |
| `[DB]` báo lỗi kết nối | Sai `DB_USER` hoặc `DB_PASSWORD`; MySQL chưa chạy; chưa chạy `schema.sql` |
| `[MQTT]` không kết nối | Mosquitto chưa chạy (`sc query mosquitto`); chưa thêm `include_dir` |
| ESP32 không lên mạng | Sai IP máy tính; khác mạng Wi-Fi; firewall Windows chặn cổng 1883 |
| Không đăng nhập được Dashboard | Dùng đúng `DASHBOARD_PASSWORD`; sau khi sửa `.env` phải khởi động lại server |
| Kiểm tra cổng 1883 | `netstat -an \| findstr :1883` phải có `LISTENING` và các dòng `ESTABLISHED` từ ESP32 và `127.0.0.1` |
| PowerShell chặn lệnh `npm` | Dùng `npm.cmd` thay cho `npm` |

## 7. Bảo mật

- Không đưa `server/.env` lên git hay gửi cho người khác. Thêm `.env` vào `.gitignore`.
- Hãy đổi mật khẩu mặc định (Dashboard, MySQL, `AP_PASSWORD`) trước khi dùng thật.
- Mosquitto đang cho phép kết nối ẩn danh nên chỉ dùng trong mạng nội bộ. Nếu mở ra Internet cần bật xác thực.

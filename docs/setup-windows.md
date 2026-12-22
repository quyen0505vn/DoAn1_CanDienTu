# Cài đặt server trên Windows

Làm một lần trên máy chạy server (máy này phải bật thì cân mới đồng bộ được với dashboard).

## 1. Mosquitto cho phép cân kết nối

Mặc định Mosquitto 2.x chỉ nhận kết nối từ chính máy đó, nên ESP32 sẽ không vào được.

1. Mở file `mosquitto.conf` trong thư mục cài đặt (thường `C:\Program Files\mosquitto\` hoặc `D:\Mosquitto\`).
   Mở bằng Notepad chạy bằng quyền Administrator.
2. Thêm vào cuối file:
   ```
   listener 1883
   allow_anonymous true
   persistence true
   ```
3. Khởi động lại service: mở Command Prompt bằng quyền Administrator, chạy
   ```
   net stop mosquitto
   net start mosquitto
   ```

## 2. Tạo database

Dùng MySQL Workbench: mở `server\sql\schema.sql`, bấm biểu tượng tia sét để chạy.
Hoặc dùng dòng lệnh:
```
mysql -u root -p < server\sql\schema.sql
```
Kết quả: database `candientu` với 3 bảng `products`, `weigh_history`, `settings`.

## 3. Điền file `.env`

Mở `server\.env`, điền mật khẩu MySQL vào dòng `DB_PASSWORD=`. Nếu bạn dùng user khác `root` thì sửa `DB_USER`.
`DEVICE_ID` phải trùng với `DEVICE_ID` trong `firmware\src\config.h` (mặc định `can01`).
Mật khẩu đăng nhập dashboard là `DASHBOARD_PASSWORD`, nên đổi sau khi chạy thử.

## 4. Chạy server

Nhấp đúp `server\start.bat`, hoặc trong thư mục `server` chạy `npm start`.
Cửa sổ phải hiện:
```
[DB] đã kết nối MySQL
[MQTT] đã kết nối mqtt://localhost:1883
[WEB] Dashboard: http://localhost:3000
```
Mở trình duyệt vào `http://localhost:3000`, đăng nhập, thêm vài sản phẩm.
Từ máy khác trong cùng mạng, dùng `http://<IP máy chủ>:3000`.

Nếu thấy lỗi `Không kết nối được MySQL`, kiểm tra service MySQL đang chạy, `DB_PASSWORD` đúng và đã chạy `schema.sql`.

## 5. Cho cân biết địa chỉ máy chủ

Giữ nút BOOT 3 giây khi cân đang chạy, nối điện thoại vào Wi-Fi `CanDienTu-Setup` (mật khẩu `12345678`),
mở `192.168.4.1` và nhập Wi-Fi cùng IP máy chủ ở ô "Địa chỉ máy chủ MQTT".

Để IP không đổi, vào trang quản trị router và đặt "DHCP reservation" (cấp IP cố định) cho máy chủ.
Nếu IP máy chủ đổi, cân sẽ không kết nối được cho đến khi bạn nhập lại IP mới.

## 6. Mở cổng trên tường lửa

Lần đầu chạy, Windows hỏi quyền cho Node.js và Mosquitto: chọn **Allow** (mạng riêng).
Nếu lỡ bấm Cancel, mở Command Prompt bằng quyền Administrator và chạy:
```
netsh advfirewall firewall add rule name="Mosquitto 1883" dir=in action=allow protocol=TCP localport=1883
netsh advfirewall firewall add rule name="Can dien tu web 3000" dir=in action=allow protocol=TCP localport=3000
```

## 7. Tự khởi động cùng Windows

**MySQL và Mosquitto:** mở `services.msc`, tìm `MySQL80` (hoặc tên tương ứng) và `Mosquitto Broker`,
chuột phải → Properties → *Startup type* = **Automatic**.

**Server Node.js:** dùng Task Scheduler.

1. Bấm Start, gõ `Task Scheduler`, mở lên, chọn **Create Task...** (không chọn Create Basic Task).
2. Tab *General*: đặt tên `Can dien tu server`, chọn **Run whether user is logged on or not**.
3. Tab *Triggers* → New → *Begin the task*: **At startup**, tick *Delay task for* **30 seconds**.
4. Tab *Actions* → New → *Start a program*:
   - Program/script: đường dẫn đầy đủ tới `server\start.bat`
   - Start in: đường dẫn tới thư mục `server`
5. Tab *Settings*: bỏ tick *Stop the task if it runs longer than*.
6. Bấm OK, nhập mật khẩu Windows nếu được hỏi. Khởi động lại máy để thử.

`start.bat` tự chạy lại server sau 5 giây nếu nó dừng (ví dụ MySQL chưa kịp sẵn sàng lúc mới bật máy).
Để dừng hẳn: Task Scheduler → chuột phải task → End, hoặc tắt tiến trình `node.exe` trong Task Manager.

## Kiểm tra nhanh toàn hệ thống

| Việc cần xem | Cách làm |
|---|---|
| Cân có đang kết nối broker | `mosquitto_sub -h localhost -t "scale/can01/#" -v` thấy tin `status` |
| Bảng giá đã tới cân | Dải LCD trên dashboard ghi "cân đã nhận"; Serial Monitor có dòng `[GIA] da cap nhat` |
| Bản ghi cân đã lưu | Nhấn Enter trên cân, tab Lịch sử cân có dòng mới |
| Chạy khi cân mất mạng | Rút Wi-Fi của cân, cân vài lần, cắm lại, các lần cân xuất hiện trong lịch sử |

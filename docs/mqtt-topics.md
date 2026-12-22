# Giao thức MQTT giữa ESP32 và server

Tiền tố mọi topic: `scale/<DEVICE_ID>/...` (hiện tại `DEVICE_ID = can01`, đặt trong `firmware/src/config.h`
và `server/.env`, hai nơi phải trùng nhau). Tất cả payload là JSON UTF-8.

**Nguyên tắc:** server là nguồn dữ liệu chuẩn cho bảng giá và hệ số hiệu chuẩn. ESP giữ một bản sao trong flash
và vẫn cân được khi mất mạng.

## ESP → server

| Topic | Retain | Nội dung | Ghi chú |
|---|---|---|---|
| `status` | có | `{"online":true,"fw":"1.0.0","ip":"…","rssi":-60,"cal":420.0,"priceVer":12,"pending":0,"time":true,"uptime":123}` | Gửi khi kết nối, khi có thay đổi và mỗi 30 giây. Khi ESP mất kết nối đột ngột, broker tự đặt `{"online":false}` (Last Will). |
| `weight` | không | `{"g":1234,"ok":1,"st":1,"ov":0}` | Số cân trực tiếp cho gauge trên dashboard. `g` gram, `ok` đọc được HX711, `st` đã ổn định, `ov` quá tải. Gửi tối đa 4 lần/giây khi số cân đổi, không đổi thì mỗi 2 giây (firmware 1.1.0 trở lên). |
| `record` | không | `{"id":"can01-1A2B3C4D-17","code":"012","name":"Cà chua","price":25000,"g":1234,"total":30850,"ts":1731234567}` | Một lần cân. `g` là gram, `total` là đồng, `ts` là epoch giây UTC (**0 nếu ESP chưa có giờ** → server tự gắn giờ lúc nhận). |
| `prices_ack` | không | `{"version":12,"count":34}` | ESP đã áp dụng bảng giá phiên bản này. |
| `event` | không | `{"type":"tared"}` · `{"type":"calibrated","cal":420.5}` · `{"type":"error","msg":"tare_failed"}` | Kết quả lệnh. `msg` có thể là `tare_failed` hoặc `calibrate_failed`. |

## Server → ESP

| Topic | Retain | Nội dung | Ghi chú |
|---|---|---|---|
| `prices` | **có** | `{"version":12,"items":[{"c":"001","n":"Cà chua","s":"Ca chua","p":25000}]}` | Toàn bộ bảng giá. `c` mã 3 chữ số, `n` tên đầy đủ (≤ 40 byte UTF-8), `s` tên không dấu cho LCD (≤ 20 ký tự ASCII), `p` đơn giá đồng/kg (0 … 10.000.000). Tối đa **150** sản phẩm, toàn bộ JSON dưới **20 KB**. `version` là số nguyên ≥ 1, **tăng mỗi lần bảng giá thay đổi**. |
| `ack` | không | `{"id":"can01-1A2B3C4D-17"}` | Server đã lưu bản ghi vào MySQL. ESP chỉ xoá bản ghi khỏi hàng đợi khi nhận ack. |
| `cmd` | không | `{"cmd":"tare"}` · `{"cmd":"calibrate","grams":500}` · `{"cmd":"set_cal","cal":420.5}` | Lệnh tức thời. Nếu ESP đang offline thì lệnh mất. |
| `settings` | **có** | `{"cal":420.5}` | Hệ số hiệu chuẩn (số count trên mỗi gram). ESP áp dụng khi kết nối lại. |

## Đồng bộ bảng giá khi mất mạng

1. Mỗi lần sửa bảng giá trên dashboard, server tăng `version`, lưu MySQL rồi publish `prices` (retained).
2. ESP đang online nhận ngay. ESP offline thì broker giữ bản retained, khi ESP kết nối lại sẽ nhận bản mới nhất.
3. ESP so `version` với bản đang giữ; khác thì ghi đè (qua file tạm rồi đổi tên) và gửi `prices_ack`.
4. Server so `priceVer` trong `status` với `version` hiện tại để hiển thị "đã đồng bộ" hay "chờ ESP nhận".

## Đồng bộ lịch sử cân khi mất mạng

1. Mỗi lần nhấn Enter, ESP ghi bản ghi vào file hàng đợi trong flash **trước**, rồi mới gửi.
2. ESP gửi bản ghi đầu hàng đợi lên `record`; chưa có `ack` sau 8 giây thì gửi lại.
3. Server `INSERT` vào MySQL với `id` là khoá duy nhất (bỏ qua nếu trùng), sau đó **luôn** gửi `ack` (kể cả bản trùng).
4. Nhận `ack` khớp `id`, ESP bỏ bản ghi khỏi hàng đợi và gửi bản tiếp theo.

`id` có dạng `<DEVICE_ID>-<số ngẫu nhiên mỗi lần bật>-<số thứ tự>` nên không bao giờ trùng, kể cả khi xoá flash.

## Hiệu chuẩn

- Nhập trực tiếp hệ số: server publish `cmd` `set_cal` và lưu vào MySQL, đồng thời publish `settings` (retained).
- Hiệu chuẩn bằng vật chuẩn: đặt vật lên cân, nhập khối lượng (gram) → server publish `cmd` `calibrate`.
  ESP tính hệ số mới, lưu vào flash và gửi `event` `calibrated` kèm `cal`. Server nhận event thì lưu `cal`
  vào MySQL và publish lại `settings` (retained).

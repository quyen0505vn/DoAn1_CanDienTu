-- Chay file nay MOT LAN de tao database (MySQL Workbench: mo file -> bam tia set; hoac: mysql -u root -p < schema.sql)

CREATE DATABASE IF NOT EXISTS candientu
  CHARACTER SET utf8mb4
  COLLATE utf8mb4_unicode_ci;

USE candientu;

-- Bang gia (nguon du lieu chuan, ESP chi giu ban sao)
CREATE TABLE IF NOT EXISTS products (
  code        CHAR(3)      NOT NULL PRIMARY KEY,          -- ma 3 chu so, vd '001'
  name        VARCHAR(40)  NOT NULL,                      -- ten day du (co dau)
  price       INT UNSIGNED NOT NULL,                      -- dong / kg
  updated_at  TIMESTAMP    NOT NULL DEFAULT CURRENT_TIMESTAMP ON UPDATE CURRENT_TIMESTAMP
);

-- Lich su can. Luu cung ten va don gia tai thoi diem can,
-- nen sua hoac xoa san pham sau nay khong lam sai lich su.
CREATE TABLE IF NOT EXISTS weigh_history (
  id            VARCHAR(40)  NOT NULL PRIMARY KEY,        -- id do ESP tao, dung de chong ghi trung
  ts            BIGINT       NOT NULL,                    -- thoi diem can (epoch giay, UTC)
  time_approx   TINYINT(1)   NOT NULL DEFAULT 0,          -- 1: ESP chua co gio, ts la gio server nhan ban ghi
  code          CHAR(3)      NOT NULL,
  product_name  VARCHAR(40)  NOT NULL,
  price         INT UNSIGNED NOT NULL,                    -- don gia luc can (dong/kg)
  grams         INT UNSIGNED NOT NULL,
  total         INT UNSIGNED NOT NULL,                    -- thanh tien (dong)
  received_at   TIMESTAMP(3) NOT NULL DEFAULT CURRENT_TIMESTAMP(3),
  INDEX idx_ts (ts)
);

-- Cau hinh dang khoa-gia tri
CREATE TABLE IF NOT EXISTS settings (
  k  VARCHAR(40)  NOT NULL PRIMARY KEY,
  v  VARCHAR(255) NOT NULL
);

INSERT IGNORE INTO settings (k, v) VALUES
  ('price_version', '1'),   -- phien ban bang gia, tang moi lan sua
  ('cal', '420');           -- he so hieu chuan (count/gram)
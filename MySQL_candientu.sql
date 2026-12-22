CREATE DATABASE IF NOT EXISTS candientu
  CHARACTER SET utf8mb4
  COLLATE utf8mb4_unicode_ci;

USE candientu;

CREATE TABLE IF NOT EXISTS products (
  code        CHAR(3)      NOT NULL PRIMARY KEY,
  name        VARCHAR(40)  NOT NULL,
  price       INT UNSIGNED NOT NULL,
  updated_at  TIMESTAMP    NOT NULL DEFAULT CURRENT_TIMESTAMP ON UPDATE CURRENT_TIMESTAMP
);

CREATE TABLE IF NOT EXISTS weigh_history (
  id            VARCHAR(40)  NOT NULL PRIMARY KEY,
  ts            BIGINT       NOT NULL,
  time_approx   TINYINT      NOT NULL DEFAULT 0,
  code          CHAR(3)      NOT NULL,
  product_name  VARCHAR(40)  NOT NULL,
  price         INT UNSIGNED NOT NULL,
  grams         INT UNSIGNED NOT NULL,
  total         INT UNSIGNED NOT NULL,
  received_at   TIMESTAMP(3) NOT NULL DEFAULT CURRENT_TIMESTAMP(3),
  INDEX idx_ts (ts)
);

CREATE TABLE IF NOT EXISTS settings (
  k  VARCHAR(40)  NOT NULL PRIMARY KEY,
  v  VARCHAR(255) NOT NULL
);

INSERT IGNORE INTO settings (k, v) VALUES
  ('price_version', '1'),
  ('cal', '420');
  
  SHOW TABLES;
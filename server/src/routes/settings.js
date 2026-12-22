'use strict';
const express = require('express');
const db = require('../database');
const mqttBridge = require('../mqtt');

const router = express.Router();

// Trang thai cua can: online/offline, dong bo bang gia, ket qua lenh moi nhat
router.get('/device', async (req, res) => {
  res.json(await mqttBridge.getDeviceState());
});

router.post('/device/tare', (req, res) => {
  mqttBridge.sendCommand({ cmd: 'tare' });
  res.json({ ok: true });
});

router.post('/device/calibrate', (req, res) => {
  const grams = Number(req.body && req.body.grams);
  if (!Number.isFinite(grams) || grams < 1 || grams > 5000) {
    throw new db.HttpError(400, 'Khối lượng vật chuẩn phải từ 1 đến 5000 gram');
  }
  mqttBridge.sendCommand({ cmd: 'calibrate', grams });
  res.json({ ok: true });
});

router.get('/settings', async (req, res) => {
  res.json({ cal: Number(await db.getSetting('cal')) });
});

// Luu he so hieu chuan vao MySQL va dang len topic settings (retained):
// ESP online nhan ngay, ESP offline nhan khi ket noi lai.
router.post('/settings/cal', async (req, res) => {
  const cal = Number(req.body && req.body.cal);
  if (!Number.isFinite(cal) || Math.abs(cal) < 1 || Math.abs(cal) > 1e7) {
    throw new db.HttpError(400, 'Hệ số hiệu chuẩn không hợp lệ (cần một số có giá trị tuyệt đối từ 1 trở lên)');
  }
  await db.setSetting('cal', cal);
  await mqttBridge.publishSettings();
  res.json({ ok: true, cal });
});

module.exports = router;
'use strict';
const express = require('express');
const db = require('../database');
const mqttBridge = require('../mqtt');
const events = require('../events');

const router = express.Router();

// Sau moi thay doi: bang gia da luu vao MySQL, giu nguyen truong hop ESP offline
// (ban retained tren Mosquitto + dang lai moi khi ESP/server ket noi lai).
function pushToDevice(version) {
  events.broadcast('prices', { version });   // cac dashboard dang mo tu tai lai bang gia
  mqttBridge.publishPrices().catch((e) => console.error('[MQTT] lỗi gửi bảng giá:', e.message));
}

router.get('/', async (req, res) => {
  const [products, version] = await Promise.all([db.listProducts(), db.getPriceVersion()]);
  res.json({ products, version, max: db.MAX_PRODUCTS });
});

router.post('/', async (req, res) => {
  const version = await db.createProduct(req.body || {});
  pushToDevice(version);
  res.status(201).json({ ok: true, version });
});

router.put('/:code', async (req, res) => {
  const version = await db.updateProduct(req.params.code, req.body || {});
  pushToDevice(version);
  res.json({ ok: true, version });
});

router.delete('/:code', async (req, res) => {
  const version = await db.deleteProduct(req.params.code);
  pushToDevice(version);
  res.json({ ok: true, version });
});

module.exports = router;
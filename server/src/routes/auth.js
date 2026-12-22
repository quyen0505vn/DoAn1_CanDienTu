'use strict';
const crypto = require('crypto');
const express = require('express');

const router = express.Router();

// Gioi han thu mat khau: toi da 5 lan sai moi 5 phut cho moi dia chi IP
const MAX_FAILS = 5;
const WINDOW_MS = 5 * 60 * 1000;
const attempts = new Map();

const sha = (s) => crypto.createHash('sha256').update(String(s)).digest();

router.post('/login', (req, res) => {
  const ip = req.ip;
  const now = Date.now();
  let rec = attempts.get(ip);
  if (rec && now >= rec.until) {
    attempts.delete(ip);
    rec = undefined;
  }
  if (rec && rec.count >= MAX_FAILS) {
    return res.status(429).json({ error: 'Nhập sai quá nhiều lần, thử lại sau vài phút' });
  }

  const given = req.body && req.body.password !== undefined ? req.body.password : '';
  const ok = crypto.timingSafeEqual(sha(given), sha(process.env.DASHBOARD_PASSWORD));
  if (!ok) {
    attempts.set(ip, { count: (rec ? rec.count : 0) + 1, until: rec ? rec.until : now + WINDOW_MS });
    return res.status(401).json({ error: 'Sai mật khẩu' });
  }

  attempts.delete(ip);
  req.session.regenerate((err) => {
    if (err) return res.status(500).json({ error: 'Không tạo được phiên đăng nhập' });
    req.session.auth = true;
    res.json({ ok: true });
  });
});

router.post('/logout', (req, res) => {
  req.session.destroy(() => res.json({ ok: true }));
});

router.get('/me', (req, res) => {
  res.json({ auth: !!(req.session && req.session.auth) });
});

module.exports = router;
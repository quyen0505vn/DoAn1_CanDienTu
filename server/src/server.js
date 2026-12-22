'use strict';
require('dotenv').config();

const path = require('path');
const express = require('express');
const session = require('express-session');

const db = require('./database');
const mqttBridge = require('./mqtt');
const events = require('./events');
const { authGate } = require('./middleware/auth');

for (const key of ['DASHBOARD_PASSWORD', 'SESSION_SECRET']) {
  if (!process.env[key]) {
    console.error(`Thiếu ${key} trong file .env`);
    process.exit(1);
  }
}

const app = express();
app.disable('x-powered-by');
app.use(express.json({ limit: '100kb' }));
app.use(
  session({
    secret: process.env.SESSION_SECRET,
    resave: false,
    saveUninitialized: false,
    cookie: { httpOnly: true, sameSite: 'lax', maxAge: 12 * 60 * 60 * 1000 },   // dang nhap 12 gio
  })
);

// Chua dang nhap chi vao duoc trang dang nhap
app.use(authGate(['/login.html', '/style.css', '/api/auth/login', '/api/auth/me']));

app.use('/api/auth', require('./routes/auth'));
// Kenh day du lieu truc tiep (so can, ban ghi moi, trang thai can) xuong dashboard
app.get('/api/stream', (req, res) => events.addClient(req, res));
app.use('/api/products', require('./routes/products'));
app.use('/api/history', require('./routes/history'));
app.use('/api', require('./routes/settings'));
app.use('/api', (req, res) => res.status(404).json({ error: 'Không tìm thấy API' }));

app.use(express.static(path.join(__dirname, '..', 'public')));

// Xu ly loi chung (Express 5 tu chuyen loi cua ham async vao day)
app.use((err, req, res, next) => {
  const status = err.status || 500;
  if (status >= 500) console.error('[LỖI]', err);
  res.status(status).json({ error: status >= 500 ? 'Lỗi server, xem cửa sổ chạy server để biết chi tiết' : err.message });
});

(async () => {
  try {
    await db.ping();
    console.log('[DB] đã kết nối MySQL');
  } catch (e) {
    console.error('[DB] Không kết nối được MySQL:', e.message);
    console.error('     Kiểm tra DB_* trong file .env, MySQL đang chạy, và đã chạy sql/schema.sql chưa.');
    process.exit(1);
  }

  mqttBridge.start();

  const port = Number(process.env.PORT || 3000);
  app.listen(port, '0.0.0.0', () => {
    console.log(`[WEB] Dashboard: http://localhost:${port}`);
  });
})();
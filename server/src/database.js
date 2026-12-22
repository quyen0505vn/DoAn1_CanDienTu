'use strict';
const mysql = require('mysql2/promise');

// Gioi han phai khop voi firmware (config.h)
const MAX_PRODUCTS = 150;
const PRICE_MAX = 10000000;
const NAME_MAX_BYTES = 40;
const LCD_NAME_MAX = 20;

class HttpError extends Error {
  constructor(status, message) {
    super(message);
    this.status = status;
  }
}

const pool = mysql.createPool({
  host: process.env.DB_HOST || 'localhost',
  port: Number(process.env.DB_PORT || 3306),
  user: process.env.DB_USER || 'root',
  password: process.env.DB_PASSWORD || '',
  database: process.env.DB_NAME || 'candientu',
  waitForConnections: true,
  connectionLimit: 10,
  charset: 'utf8mb4',
});

async function ping() {
  await pool.query('SELECT 1');
}

// "Thịt heo" -> "Thit heo" (LCD khong hien duoc dau)
function asciiFold(s) {
  return String(s)
    .normalize('NFD')
    .replace(/[\u0300-\u036f]/g, '')
    .replace(/đ/g, 'd')
    .replace(/Đ/g, 'D')
    .replace(/[^\x20-\x7E]/g, '?');
}

async function withTx(fn) {
  const conn = await pool.getConnection();
  try {
    await conn.beginTransaction();
    const result = await fn(conn);
    await conn.commit();
    return result;
  } catch (e) {
    await conn.rollback();
    throw e;
  } finally {
    conn.release();
  }
}

// ---------------------------------------------------------------- cai dat
async function getSetting(key, conn = pool) {
  const [rows] = await conn.query('SELECT v FROM settings WHERE k = ?', [key]);
  return rows.length ? rows[0].v : null;
}

async function setSetting(key, value, conn = pool) {
  await conn.query(
    'INSERT INTO settings (k, v) VALUES (?, ?) ON DUPLICATE KEY UPDATE v = VALUES(v)',
    [key, String(value)]
  );
}

// ---------------------------------------------------------------- bang gia
// Phien ban bang gia = epoch giay (luon tang). Nho vay, du co xoa database lam lai
// thi phien ban moi van khac phien ban ESP dang giu, ESP se nhan bang gia moi.
async function bumpVersion(conn) {
  const prev = Number(await getSetting('price_version', conn)) || 1;
  const next = Math.max(prev + 1, Math.floor(Date.now() / 1000));
  await setSetting('price_version', next, conn);
  return next;
}

async function getPriceVersion() {
  return Number(await getSetting('price_version')) || 1;
}

function cleanProduct({ code, name, price }, { requireCode }) {
  const out = {};
  if (requireCode) {
    if (typeof code !== 'string' || !/^\d{3}$/.test(code)) {
      throw new HttpError(400, 'Mã sản phẩm phải gồm đúng 3 chữ số');
    }
    out.code = code;
  }
  const n = typeof name === 'string' ? name.trim() : '';
  if (!n) throw new HttpError(400, 'Tên sản phẩm không được để trống');
  if (Buffer.byteLength(n, 'utf8') > NAME_MAX_BYTES) {
    throw new HttpError(400, `Tên sản phẩm quá dài (tối đa ${NAME_MAX_BYTES} byte, khoảng 18 chữ có dấu)`);
  }
  out.name = n;

  if (price === '' || price === null || price === undefined) {
    throw new HttpError(400, 'Chưa nhập đơn giá');
  }
  const p = Number(price);
  if (!Number.isInteger(p) || p < 0 || p > PRICE_MAX) {
    throw new HttpError(400, `Đơn giá phải là số nguyên từ 0 đến ${PRICE_MAX.toLocaleString('vi-VN')} đồng/kg`);
  }
  out.price = p;
  return out;
}

async function listProducts() {
  const [rows] = await pool.query('SELECT code, name, price FROM products ORDER BY code');
  return rows;
}

async function createProduct(input) {
  const p = cleanProduct(input, { requireCode: true });
  return withTx(async (conn) => {
    const [[{ c }]] = await conn.query('SELECT COUNT(*) AS c FROM products');
    if (c >= MAX_PRODUCTS) {
      throw new HttpError(400, `Bảng giá đã đủ ${MAX_PRODUCTS} sản phẩm (giới hạn bộ nhớ của cân)`);
    }
    try {
      await conn.query('INSERT INTO products (code, name, price) VALUES (?, ?, ?)', [p.code, p.name, p.price]);
    } catch (e) {
      if (e.code === 'ER_DUP_ENTRY') throw new HttpError(409, `Mã ${p.code} đã tồn tại`);
      throw e;
    }
    return bumpVersion(conn);
  });
}

async function updateProduct(code, input) {
  const p = cleanProduct(input, { requireCode: false });
  return withTx(async (conn) => {
    const [rows] = await conn.query('SELECT name, price FROM products WHERE code = ? FOR UPDATE', [code]);
    if (!rows.length) throw new HttpError(404, `Không có sản phẩm mã ${code}`);
    if (rows[0].name === p.name && rows[0].price === p.price) {
      return Number(await getSetting('price_version', conn)) || 1;   // khong doi gi -> khong tang phien ban
    }
    await conn.query('UPDATE products SET name = ?, price = ? WHERE code = ?', [p.name, p.price, code]);
    return bumpVersion(conn);
  });
}

async function deleteProduct(code) {
  return withTx(async (conn) => {
    const [rows] = await conn.query('SELECT 1 FROM products WHERE code = ? FOR UPDATE', [code]);
    if (!rows.length) throw new HttpError(404, `Không có sản phẩm mã ${code}`);
    await conn.query('DELETE FROM products WHERE code = ?', [code]);
    return bumpVersion(conn);
  });
}

// Noi dung gui xuong ESP (topic scale/<id>/prices)
async function buildPricesPayload() {
  const rows = await listProducts();
  const version = await getPriceVersion();
  return {
    version,
    items: rows.map((r) => ({
      c: r.code,
      n: r.name,
      s: asciiFold(r.name).slice(0, LCD_NAME_MAX),
      p: r.price,
    })),
  };
}

// ---------------------------------------------------------------- lich su can
// Tra ve 1 neu la ban ghi moi, 0 neu id da co (ESP gui lai)
async function insertRecord(r) {
  const [res] = await pool.query(
    `INSERT IGNORE INTO weigh_history
       (id, ts, time_approx, code, product_name, price, grams, total)
     VALUES (?, ?, ?, ?, ?, ?, ?, ?)`,
    [r.id, r.ts, r.approx ? 1 : 0, r.code, r.name, r.price, r.grams, r.total]
  );
  return res.affectedRows;
}

async function queryHistory({ from, to, limit, offset }) {
  const where = [];
  const args = [];
  if (from !== null) { where.push('ts >= ?'); args.push(from); }
  if (to !== null)   { where.push('ts <= ?'); args.push(to); }
  const w = where.length ? 'WHERE ' + where.join(' AND ') : '';

  const [rows] = await pool.query(
    `SELECT id, ts, time_approx AS approx, code, product_name AS name, price, grams, total
       FROM weigh_history ${w}
      ORDER BY ts DESC, received_at DESC, id DESC
      LIMIT ? OFFSET ?`,
    [...args, limit, offset]
  );
  const [[sum]] = await pool.query(
    `SELECT COUNT(*) AS count, COALESCE(SUM(grams), 0) AS grams, COALESCE(SUM(total), 0) AS total
       FROM weigh_history ${w}`,
    args
  );
  return {
    rows,
    summary: { count: Number(sum.count), grams: Number(sum.grams), total: Number(sum.total) },
  };
}

// Xep hang san pham theo khoi luong hoac doanh thu trong khoang thoi gian.
// Gom ca san pham trong bang gia chua co lan can nao (de xem "ban cham nhat").
// rank luon la hang that (1 = cao nhat); dir='asc' chi dao thu tu hien thi.
async function rankProducts({ from, to, by, dir }) {
  const where = [];
  const args = [];
  if (from !== null) { where.push('ts >= ?'); args.push(from); }
  if (to !== null)   { where.push('ts <= ?'); args.push(to); }
  const w = where.length ? 'WHERE ' + where.join(' AND ') : '';

  const [agg] = await pool.query(
    `SELECT code, product_name AS name, COUNT(*) AS times, SUM(grams) AS grams,
            SUM(total) AS revenue, MAX(ts) AS last_ts
       FROM weigh_history ${w}
      GROUP BY code, product_name`,
    args
  );

  // Cung ma nhung da doi ten giua chung: gop lai, lay ten moi nhat
  const byCode = new Map();
  for (const r of agg) {
    const cur = byCode.get(r.code);
    const item = {
      times: Number(r.times),
      grams: Number(r.grams),
      revenue: Number(r.revenue),
      lastTs: Number(r.last_ts),
    };
    if (!cur) {
      byCode.set(r.code, { code: r.code, name: r.name, ...item });
    } else {
      cur.times += item.times;
      cur.grams += item.grams;
      cur.revenue += item.revenue;
      if (item.lastTs > cur.lastTs) { cur.lastTs = item.lastTs; cur.name = r.name; }
    }
  }
  for (const p of await listProducts()) {
    if (!byCode.has(p.code)) {
      byCode.set(p.code, { code: p.code, name: p.name, times: 0, grams: 0, revenue: 0, lastTs: 0 });
    }
  }

  const metric = by === 'revenue' ? 'revenue' : 'grams';
  const rows = [...byCode.values()].sort((a, b) => b[metric] - a[metric] || a.code.localeCompare(b.code));
  rows.forEach((r, i) => { r.rank = i + 1; });
  if (dir === 'asc') rows.reverse();

  const totals = rows.reduce(
    (t, r) => ({ times: t.times + r.times, grams: t.grams + r.grams, revenue: t.revenue + r.revenue }),
    { times: 0, grams: 0, revenue: 0 }
  );
  return { rows, totals };
}

module.exports = {
  MAX_PRODUCTS,
  HttpError,
  ping,
  getSetting,
  setSetting,
  getPriceVersion,
  listProducts,
  createProduct,
  updateProduct,
  deleteProduct,
  buildPricesPayload,
  insertRecord,
  queryHistory,
  rankProducts,
};
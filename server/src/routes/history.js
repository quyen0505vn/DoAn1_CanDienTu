'use strict';
const express = require('express');
const db = require('../database');

const router = express.Router();

// Doc khoang thoi gian tu query (epoch giay); thieu thi la khong gioi han
function parseRange(query) {
  const num = (v) => (v === undefined || v === '' ? null : Number(v));
  const from = num(query.from);
  const to = num(query.to);
  if ((from !== null && !Number.isFinite(from)) || (to !== null && !Number.isFinite(to))) {
    throw new db.HttpError(400, 'Khoảng thời gian không hợp lệ');
  }
  return { from, to };
}

// GET /api/history?from=<epoch giay>&to=<epoch giay>&limit=100&offset=0
router.get('/', async (req, res) => {
  const { from, to } = parseRange(req.query);
  const limit = Math.min(Math.max(parseInt(req.query.limit, 10) || 100, 1), 500);
  const offset = Math.max(parseInt(req.query.offset, 10) || 0, 0);
  res.json(await db.queryHistory({ from, to, limit, offset }));
});

// GET /api/history/ranking?from=&to=&by=weight|revenue&dir=desc|asc
router.get('/ranking', async (req, res) => {
  const { from, to } = parseRange(req.query);
  const by = req.query.by === 'revenue' ? 'revenue' : 'weight';
  const dir = req.query.dir === 'asc' ? 'asc' : 'desc';
  res.json(await db.rankProducts({ from, to, by, dir }));
});

module.exports = router;
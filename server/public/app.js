'use strict';

// =====================================================================
//  Tien ich
// =====================================================================
const $ = (sel) => document.querySelector(sel);
const sleep = (ms) => new Promise((r) => setTimeout(r, ms));
const pad = (n) => String(n).padStart(2, '0');
const esc = (s) =>
  String(s).replace(/[&<>"']/g, (c) => ({ '&': '&amp;', '<': '&lt;', '>': '&gt;', '"': '&quot;', "'": '&#39;' }[c]));

const fmtMoney = (n) => Number(n).toLocaleString('vi-VN');
const kgNumber = (g) => (g / 1000).toLocaleString('vi-VN', { minimumFractionDigits: 3, maximumFractionDigits: 3 });
const fmtKg = (g) => kgNumber(g) + ' kg';
const fmtPct = (p) => p.toLocaleString('vi-VN', { minimumFractionDigits: 1, maximumFractionDigits: 1 }) + '%';

function fmtTime(ms) {
  const d = new Date(ms);
  return `${pad(d.getHours())}:${pad(d.getMinutes())}:${pad(d.getSeconds())}`;
}

function fmtDateTime(sec, approx) {
  const d = new Date(sec * 1000);
  const s = `${pad(d.getHours())}:${pad(d.getMinutes())}:${pad(d.getSeconds())} ${pad(d.getDate())}/${pad(d.getMonth() + 1)}/${d.getFullYear()}`;
  return approx ? `≈ ${s}` : s;
}

function toLocalInput(d) {
  return `${d.getFullYear()}-${pad(d.getMonth() + 1)}-${pad(d.getDate())}T${pad(d.getHours())}:${pad(d.getMinutes())}`;
}

function fmtUptime(sec) {
  if (sec == null) return '-';
  const h = Math.floor(sec / 3600);
  const m = Math.floor((sec % 3600) / 60);
  return h > 0 ? `${h} giờ ${m} phút` : `${m} phút ${sec % 60} giây`;
}

let toastTimer = null;
function toast(msg) {
  const el = $('#toast');
  el.textContent = msg;
  el.classList.add('show');
  clearTimeout(toastTimer);
  toastTimer = setTimeout(() => el.classList.remove('show'), 3200);
}

async function api(method, url, body) {
  const res = await fetch(url, {
    method,
    headers: body !== undefined ? { 'Content-Type': 'application/json' } : undefined,
    body: body !== undefined ? JSON.stringify(body) : undefined,
  });
  if (res.status === 401) {
    location.href = '/login.html';
    throw new Error('Phiên đăng nhập đã hết hạn');
  }
  let data = null;
  try { data = await res.json(); } catch { /* khong co noi dung */ }
  if (!res.ok) throw new Error((data && data.error) || `Lỗi ${res.status}`);
  return data;
}

function setNote(el, text, kind) {
  el.textContent = text;
  el.className = 'note' + (kind ? ' ' + kind : '');
}

// =====================================================================
//  Trang thai chung (cap nhat qua kenh SSE)
// =====================================================================
const MAX_G = 5000;          // tai toi da cua can (gram)
const STALE_MS = 6000;       // qua ngan nay khong co so can moi thi coi la mat tin hieu

let serverOk = false;        // dang noi duoc kenh SSE voi server
let device = null;           // trang thai can tu /api/device
let weight = null;           // so can truc tiep moi nhat { g, ok, st, ov }
let lastWeightAt = 0;        // luc nhan so can gan nhat (dong ho trinh duyet)

// =====================================================================
//  Gauge nua hinh tron
// =====================================================================
function buildGauge() {
  const NS = 'http://www.w3.org/2000/svg';
  const group = $('#gTicks');
  const cx = 160, cy = 156;
  for (let i = 0; i <= 10; i++) {                       // moi vach = 0,5 kg
    const major = i % 2 === 0;
    const a = Math.PI * (1 - i / 10);
    const r1 = 140, r2 = major ? 151 : 146;
    const line = document.createElementNS(NS, 'line');
    line.setAttribute('x1', (cx + r1 * Math.cos(a)).toFixed(2));
    line.setAttribute('y1', (cy - r1 * Math.sin(a)).toFixed(2));
    line.setAttribute('x2', (cx + r2 * Math.cos(a)).toFixed(2));
    line.setAttribute('y2', (cy - r2 * Math.sin(a)).toFixed(2));
    line.setAttribute('class', 'g-tick' + (major ? '' : ' minor'));
    group.appendChild(line);
    if (major) {
      const t = document.createElementNS(NS, 'text');
      t.setAttribute('x', (cx + 166 * Math.cos(a)).toFixed(2));
      t.setAttribute('y', (cy - 166 * Math.sin(a) + 5).toFixed(2));
      t.setAttribute('class', 'g-label');
      t.textContent = String(i / 2);
      group.appendChild(t);
    }
  }
}

// Nhan so can lan dau tu /api/device (khi moi mo trang), sau do chi dung kenh SSE
function adoptDeviceWeight(d) {
  if (weight || !d || !d.weight) return;
  weight = d.weight;
  lastWeightAt = Date.now() - Math.max(0, (d.serverNow || Date.now()) - d.weight.at);
}

function renderGauge() {
  const now = Date.now();
  const stale = !weight || now - lastWeightAt > STALE_MS;
  let state;     // stable | moving | overload | off
  let chip;
  let note = '';

  if (!serverOk) {
    state = 'off'; chip = 'Mất kết nối server';
    note = 'Trình duyệt không nối được với server. Kiểm tra cửa sổ chạy server (start.bat).';
  } else if (!device) {
    state = 'off'; chip = 'Đang kết nối';
  } else if (!device.mqttConnected) {
    state = 'off'; chip = 'Mất kết nối Mosquitto';
    note = 'Server chưa kết nối được Mosquitto. Kiểm tra dịch vụ Mosquitto đang chạy.';
  } else if (!device.online) {
    state = 'off'; chip = 'Cân ngoại tuyến';
    note = weight
      ? `Cân đang ngoại tuyến. Số cân cuối nhận được là ${fmtKg(weight.g)} lúc ${fmtTime(Date.now() - (now - lastWeightAt))}.`
      : 'Cân đang ngoại tuyến. Chưa nhận được số cân nào từ lúc bật server.';
  } else if (!weight) {
    state = 'off'; chip = 'Chưa có số cân';
    note = 'Cân đã kết nối nhưng chưa gửi số cân trực tiếp. Cần nạp firmware bản 1.1.0 trở lên.';
  } else if (stale) {
    state = 'off'; chip = 'Mất tín hiệu số cân';
    note = 'Không nhận được số cân trong vài giây gần đây.';
  } else if (!weight.ok) {
    state = 'off'; chip = 'Lỗi cảm biến HX711';
    note = 'Cân không đọc được HX711. Kiểm tra dây DT, SCK và nguồn của HX711.';
  } else if (weight.ov) {
    state = 'overload'; chip = 'Quá tải';
    note = 'Vượt tải tối đa 5 kg. Bỏ bớt hàng khỏi mặt cân.';
  } else if (weight.st) {
    state = 'stable'; chip = 'Đã ổn định';
  } else {
    state = 'moving'; chip = 'Đang dao động';
  }

  const shown = weight ? weight.g : null;
  const clamped = Math.max(0, Math.min(shown || 0, MAX_G));
  const frac = clamped / MAX_G;

  const svg = $('#gauge');
  svg.dataset.state = state;
  $('#gFill').style.strokeDasharray = `${(frac * 100).toFixed(2)} 100`;
  $('#gNeedle').style.transform = `rotate(${(frac * 180 - 90).toFixed(2)}deg)`;
  $('#gNum').textContent = shown === null ? '–,–––' : kgNumber(shown);

  svg.setAttribute('aria-valuenow', String(Math.round(clamped)));
  svg.setAttribute('aria-valuetext', shown === null ? chip : `${fmtKg(shown)}, ${chip}`);

  const glyph = { stable: '✓', moving: '≈', overload: '!', off: '○' }[state];
  const chipEl = $('#gState');
  chipEl.dataset.state = state;
  chipEl.textContent = `${glyph} ${chip}`;
  $('#gNote').textContent = note;

  // Tab Cai dat can khong con gauge, nen hien so can hien tai ngay o muc hieu chuan
  $('#calLive').innerHTML = shown === null
    ? 'Số cân hiện tại: <strong>chưa có</strong>'
    : `Số cân hiện tại: <strong>${fmtKg(shown)}</strong> (${chip.toLowerCase()})`;
}

function setLastWeigh(r) {
  $('#lastWeigh').innerHTML =
    `<div class="lw-main">${esc(r.name)}: ${fmtKg(r.grams)}</div>` +
    `<div class="lw-sub">${fmtMoney(r.total)} đ (${fmtMoney(r.price)} đ/kg), lúc ${fmtDateTime(r.ts, r.approx)}</div>`;
}

// =====================================================================
//  Tab
// =====================================================================
const TABS = ['status', 'prices', 'history', 'settings'];
let historyOpened = false;
let historyDirty = false;

function showTab(name) {
  if (!TABS.includes(name)) name = 'status';
  TABS.forEach((t) => {
    $(`#tab-${t}`).hidden = t !== name;
    document.querySelector(`[data-tab="${t}"]`).setAttribute('aria-selected', String(t === name));
  });
  if (location.hash !== '#' + name) window.history.replaceState(null, '', '#' + name);
  if (name === 'history') {
    if (!historyOpened) {
      historyOpened = true;
      setRange('today');
    } else if (historyDirty) {
      historyDirty = false;
      loadHistoryView();
    }
  }
}

document.querySelectorAll('.tab').forEach((b) => b.addEventListener('click', () => showTab(b.dataset.tab)));

// =====================================================================
//  Bang gia
// =====================================================================
let products = [];
let maxProducts = 150;
let editingCode = null;

async function loadProducts() {
  const data = await api('GET', '/api/products');
  products = data.products;
  maxProducts = data.max;
  renderProducts();
}

function renderProducts() {
  const q = $('#filterProducts').value.trim().toLowerCase();
  const rows = products.filter((p) => !q || p.code.includes(q) || p.name.toLowerCase().includes(q));
  $('#productCount').textContent = `${products.length}/${maxProducts} sản phẩm`;
  const body = $('#productRows');

  if (!products.length) {
    body.innerHTML = '<tr><td class="empty" colspan="4">Chưa có sản phẩm. Bấm “Thêm sản phẩm” để tạo mã đầu tiên.</td></tr>';
    return;
  }
  if (!rows.length) {
    body.innerHTML = `<tr><td class="empty" colspan="4">Không có sản phẩm nào khớp “${esc(q)}”.</td></tr>`;
    return;
  }
  body.innerHTML = rows
    .map(
      (p) => `<tr>
        <td class="code">${esc(p.code)}</td>
        <td>${esc(p.name)}</td>
        <td class="num">${fmtMoney(p.price)}</td>
        <td class="actions">
          <button class="btn-link" type="button" data-edit="${esc(p.code)}">Sửa</button>
          <button class="btn-link danger" type="button" data-del="${esc(p.code)}">Xóa</button>
        </td>
      </tr>`
    )
    .join('');
}

function nextFreeCode() {
  const used = new Set(products.map((p) => p.code));
  for (let i = 1; i <= 999; i++) {
    const c = String(i).padStart(3, '0');
    if (!used.has(c)) return c;
  }
  return '';
}

function openProductDialog(p) {
  editingCode = p ? p.code : null;
  $('#dlgTitle').textContent = p ? `Sửa sản phẩm ${p.code}` : 'Thêm sản phẩm';
  const code = $('#fCode');
  code.value = p ? p.code : nextFreeCode();
  code.readOnly = !!p;
  $('#fName').value = p ? p.name : '';
  $('#fPrice').value = p ? p.price : '';
  $('#dlgError').textContent = '';
  $('#dlgProduct').showModal();
  (p ? $('#fName') : code).focus();
}

$('#btnAdd').addEventListener('click', () => {
  if (products.length >= maxProducts) {
    toast(`Bảng giá đã đủ ${maxProducts} sản phẩm`);
    return;
  }
  openProductDialog(null);
});
$('#btnCancel').addEventListener('click', () => $('#dlgProduct').close());
$('#filterProducts').addEventListener('input', renderProducts);

$('#productRows').addEventListener('click', async (e) => {
  const edit = e.target.closest('[data-edit]');
  const del = e.target.closest('[data-del]');
  if (edit) {
    const p = products.find((x) => x.code === edit.dataset.edit);
    if (p) openProductDialog(p);
  } else if (del) {
    const p = products.find((x) => x.code === del.dataset.del);
    if (!p) return;
    if (!confirm(`Xóa sản phẩm ${p.code} - ${p.name}?\nLịch sử cân cũ không bị ảnh hưởng.`)) return;
    try {
      await api('DELETE', `/api/products/${encodeURIComponent(p.code)}`);
      toast(`Đã xóa sản phẩm ${p.code}`);
      await loadProducts();
      refreshDevice();
    } catch (ex) {
      toast(ex.message);
    }
  }
});

$('#formProduct').addEventListener('submit', async (e) => {
  e.preventDefault();
  const err = $('#dlgError');
  err.textContent = '';

  const code = $('#fCode').value.trim();
  const name = $('#fName').value.trim();
  const priceRaw = $('#fPrice').value;
  const price = Number(priceRaw);

  if (!editingCode && !/^\d{3}$/.test(code)) { err.textContent = 'Mã sản phẩm phải gồm đúng 3 chữ số'; return; }
  if (!name) { err.textContent = 'Tên sản phẩm không được để trống'; return; }
  if (new TextEncoder().encode(name).length > 40) {
    err.textContent = 'Tên quá dài (tối đa khoảng 18 chữ có dấu)';
    return;
  }
  if (priceRaw === '' || !Number.isInteger(price) || price < 0 || price > 10000000) {
    err.textContent = 'Đơn giá phải là số nguyên từ 0 đến 10.000.000 đồng/kg';
    return;
  }

  $('#btnSave').disabled = true;
  try {
    if (editingCode) await api('PUT', `/api/products/${encodeURIComponent(editingCode)}`, { name, price });
    else await api('POST', '/api/products', { code, name, price });
    $('#dlgProduct').close();
    toast(editingCode ? `Đã lưu sản phẩm ${editingCode}` : `Đã thêm sản phẩm ${code}`);
    await loadProducts();
    refreshDevice();
  } catch (ex) {
    err.textContent = ex.message;
  } finally {
    $('#btnSave').disabled = false;
  }
});

// =====================================================================
//  Lich su can: danh sach va xep hang
// =====================================================================
const hist = { view: 'list', from: null, to: null, page: 0, pageSize: 100, by: 'weight', dir: 'desc' };
let reloadTimer = null;

function historyVisible() {
  return !$('#tab-history').hidden;
}

// Co ban ghi moi: tai lai sau 300 ms (gom nhieu ban ghi den sat nhau), neu tab dang an thi danh dau de tai khi mo
function reloadHistoryLater() {
  if (!historyOpened) return;
  if (!historyVisible()) { historyDirty = true; return; }
  clearTimeout(reloadTimer);
  reloadTimer = setTimeout(loadHistoryView, 300);
}

function setRange(kind) {
  const now = new Date();
  const startOfDay = new Date(now.getFullYear(), now.getMonth(), now.getDate());
  const endOfDay = new Date(now.getFullYear(), now.getMonth(), now.getDate(), 23, 59);
  if (kind === 'today') {
    $('#fFrom').value = toLocalInput(startOfDay);
    $('#fTo').value = toLocalInput(endOfDay);
  } else if (kind === '7d' || kind === '30d') {
    const days = kind === '7d' ? 6 : 29;     // gom ca hom nay
    $('#fFrom').value = toLocalInput(new Date(startOfDay.getTime() - days * 86400000));
    $('#fTo').value = toLocalInput(endOfDay);
  } else {
    $('#fFrom').value = '';
    $('#fTo').value = '';
  }
  applyFilter();
}

function readRange() {
  const f = $('#fFrom').value;
  const t = $('#fTo').value;
  hist.from = f ? Math.floor(new Date(f).getTime() / 1000) : null;
  hist.to = t ? Math.floor(new Date(t).getTime() / 1000) + 59 : null;   // gom het phut cuoi
}

function applyFilter() {
  readRange();
  if (hist.from !== null && hist.to !== null && hist.from > hist.to) {
    toast('Thời điểm bắt đầu phải trước thời điểm kết thúc');
    return;
  }
  hist.page = 0;
  loadHistoryView();
}

function rangeQuery(q) {
  if (hist.from !== null) q.set('from', hist.from);
  if (hist.to !== null) q.set('to', hist.to);
  return q;
}

function loadHistoryView() {
  return hist.view === 'rank' ? loadRanking() : loadList();
}

async function loadList() {
  const q = rangeQuery(new URLSearchParams({ limit: hist.pageSize, offset: hist.page * hist.pageSize }));
  let data;
  try {
    data = await api('GET', '/api/history?' + q);
  } catch (ex) {
    toast(ex.message);
    return;
  }

  const { rows, summary } = data;
  const pages = Math.max(1, Math.ceil(summary.count / hist.pageSize));

  $('#historySummary').innerHTML = summary.count
    ? `<strong>${fmtMoney(summary.count)}</strong> lần cân, tổng <strong>${fmtKg(summary.grams)}</strong>, doanh thu <strong>${fmtMoney(summary.total)} đ</strong>`
    : 'Không có lần cân nào trong khoảng thời gian này.';

  $('#historyRows').innerHTML = rows.length
    ? rows
        .map(
          (r) => `<tr>
            <td${r.approx ? ' title="Giờ gần đúng: cân chưa có giờ lúc cân, đây là giờ server nhận bản ghi"' : ''}>${fmtDateTime(r.ts, r.approx)}</td>
            <td class="code">${esc(r.code)}</td>
            <td>${esc(r.name)}</td>
            <td class="num">${fmtKg(r.grams)}</td>
            <td class="num">${fmtMoney(r.price)}</td>
            <td class="num">${fmtMoney(r.total)} đ</td>
          </tr>`
        )
        .join('')
    : '<tr><td class="empty" colspan="6">Chưa có dữ liệu để hiển thị.</td></tr>';

  $('#pageInfo').textContent = `Trang ${hist.page + 1}/${pages}`;
  $('#btnPrev').disabled = hist.page === 0;
  $('#btnNext').disabled = hist.page + 1 >= pages;
}

async function loadRanking() {
  const q = rangeQuery(new URLSearchParams({ by: hist.by, dir: hist.dir }));
  let data;
  try {
    data = await api('GET', '/api/history/ranking?' + q);
  } catch (ex) {
    toast(ex.message);
    return;
  }

  const { rows, totals } = data;
  const metric = hist.by === 'revenue' ? 'revenue' : 'grams';
  const total = totals[metric];
  const max = Math.max(1, ...rows.map((r) => r[metric]));

  $('#historySummary').innerHTML = totals.times
    ? `Xếp hạng <strong>${rows.length}</strong> sản phẩm theo <strong>${hist.by === 'revenue' ? 'doanh thu' : 'khối lượng'}</strong>, ${hist.dir === 'desc' ? 'từ cao đến thấp' : 'từ thấp đến cao'}. Tổng cộng <strong>${fmtMoney(totals.times)}</strong> lần cân, <strong>${fmtKg(totals.grams)}</strong>, <strong>${fmtMoney(totals.revenue)} đ</strong>.`
    : 'Không có lần cân nào trong khoảng thời gian này.';
  $('#thShare').textContent = hist.by === 'revenue' ? 'Tỷ trọng doanh thu' : 'Tỷ trọng khối lượng';

  $('#rankRows').innerHTML = rows.length
    ? rows
        .map((r) => {
          const share = total > 0 ? (r[metric] / total) * 100 : 0;
          const width = (r[metric] / max) * 100;
          return `<tr class="${r.times ? '' : 'zero'}">
            <td class="num rank">${r.rank}</td>
            <td class="code">${esc(r.code)}</td>
            <td>${esc(r.name)}</td>
            <td class="num">${fmtMoney(r.times)}</td>
            <td class="num${metric === 'grams' ? ' key' : ''}">${fmtKg(r.grams)}</td>
            <td class="num${metric === 'revenue' ? ' key' : ''}">${fmtMoney(r.revenue)} đ</td>
            <td class="bar-cell"><div class="bar-wrap"><div class="bar"><span style="width:${width.toFixed(1)}%"></span></div><span class="bar-pct">${fmtPct(share)}</span></div></td>
          </tr>`;
        })
        .join('')
    : '<tr><td class="empty" colspan="7">Chưa có sản phẩm nào.</td></tr>';
}

function setPressed(buttons, attr, value) {
  buttons.forEach((b) => b.setAttribute('aria-pressed', String(b.dataset[attr] === value)));
}

$('#btnHistory').addEventListener('click', applyFilter);
document.querySelectorAll('[data-range]').forEach((b) => b.addEventListener('click', () => setRange(b.dataset.range)));
$('#btnPrev').addEventListener('click', () => { if (hist.page > 0) { hist.page--; loadList(); } });
$('#btnNext').addEventListener('click', () => { hist.page++; loadList(); });

document.querySelectorAll('[data-view]').forEach((b) =>
  b.addEventListener('click', () => {
    hist.view = b.dataset.view;
    setPressed(document.querySelectorAll('[data-view]'), 'view', hist.view);
    $('#viewList').hidden = hist.view !== 'list';
    $('#viewRank').hidden = hist.view !== 'rank';
    $('#rankControls').hidden = hist.view !== 'rank';
    loadHistoryView();
  })
);
document.querySelectorAll('[data-by]').forEach((b) =>
  b.addEventListener('click', () => {
    hist.by = b.dataset.by;
    setPressed(document.querySelectorAll('[data-by]'), 'by', hist.by);
    loadRanking();
  })
);
document.querySelectorAll('[data-dir]').forEach((b) =>
  b.addEventListener('click', () => {
    hist.dir = b.dataset.dir;
    setPressed(document.querySelectorAll('[data-dir]'), 'dir', hist.dir);
    loadRanking();
  })
);

// =====================================================================
//  Trang thai can: nhan tren dau trang, ghi chu bang gia, tab cai dat
// =====================================================================
function renderDevice() {
  const d = device;

  // ----- Nhan o dau trang -----
  const pill = $('#connPill');
  if (!serverOk) { pill.dataset.state = 'bad'; $('#connText').textContent = 'Mất kết nối server'; }
  else if (!d) { pill.dataset.state = 'wait'; $('#connText').textContent = 'Đang kết nối'; }
  else if (!d.mqttConnected) { pill.dataset.state = 'bad'; $('#connText').textContent = 'Mất kết nối Mosquitto'; }
  else if (d.online) { pill.dataset.state = 'ok'; $('#connText').textContent = 'Cân trực tuyến'; }
  else { pill.dataset.state = 'off'; $('#connText').textContent = 'Cân ngoại tuyến'; }

  if (d) {
    // ----- Ghi chu o tab Bang gia -----
    const note = $('#syncNote');
    if (!d.mqttConnected) {
      setNote(note, 'Server chưa kết nối được Mosquitto. Thay đổi vẫn được lưu và sẽ gửi cho cân sau.', 'warn');
    } else if (!d.online) {
      setNote(note, 'Cân đang ngoại tuyến. Mọi thay đổi đã được lưu và sẽ tự gửi khi cân kết nối lại.', 'warn');
    } else if (d.synced) {
      setNote(note, 'Cân đã nhận bảng giá mới nhất.', 'ok');
    } else {
      setNote(note, 'Đang gửi bảng giá cho cân...', '');
    }

    // ----- Tab Cai dat can -----
    const info = [
      ['Trạng thái', d.online ? 'Trực tuyến' : 'Ngoại tuyến'],
      ['Địa chỉ IP', d.ip || '-'],
      ['Cường độ Wi-Fi', d.rssi != null ? `${d.rssi} dBm` : '-'],
      ['Phiên bản firmware', d.fw || '-'],
      ['Thời gian hoạt động', fmtUptime(d.uptime)],
      ['Bản ghi chờ gửi', d.pending != null ? String(d.pending) : '-'],
      ['Đồng bộ giờ (NTP)', d.timeSynced == null ? '-' : d.timeSynced ? 'Đã đồng bộ' : 'Chưa có giờ'],
      ['Hệ số trên cân', d.cal != null ? Number(d.cal).toFixed(3) : '-'],
    ];
    $('#deviceInfo').innerHTML = info.map(([k, v]) => `<dt>${esc(k)}</dt><dd>${esc(v)}</dd>`).join('');
    $('#btnTare').disabled = !d.online;
    $('#btnCalibrate').disabled = !d.online;
  }

  renderGauge();
}

async function refreshDevice() {
  try {
    device = await api('GET', '/api/device');
    adoptDeviceWeight(device);
    renderDevice();
    return device;
  } catch {
    return null;
  }
}

// =====================================================================
//  Kenh du lieu truc tiep (Server-Sent Events)
// =====================================================================
function onWeight(w) {
  weight = w;
  lastWeightAt = Date.now();
  renderGauge();
}

function onRecord(r) {
  setLastWeigh(r);
  toast(`Vừa cân: ${r.name} ${fmtKg(r.grams)}, ${fmtMoney(r.total)} đ`);
  const inRange = (hist.from === null || r.ts >= hist.from) && (hist.to === null || r.ts <= hist.to);
  if (inRange) reloadHistoryLater();
}

async function checkSession() {
  try {
    const res = await fetch('/api/auth/me');
    const d = await res.json();
    if (!d.auth) location.href = '/login.html';
  } catch { /* server chua len, thu lai sau */ }
}

function connectStream() {
  const es = new EventSource('/api/stream');
  es.onopen = () => {
    serverOk = true;
    refreshDevice();
    loadProducts().catch(() => {});
    reloadHistoryLater();
  };
  es.onerror = () => {         // EventSource tu noi lai sau vai giay
    serverOk = false;
    renderDevice();
    checkSession();
  };
  es.addEventListener('weight', (e) => onWeight(JSON.parse(e.data)));
  es.addEventListener('record', (e) => onRecord(JSON.parse(e.data)));
  es.addEventListener('device', (e) => {
    device = JSON.parse(e.data);
    adoptDeviceWeight(device);
    renderDevice();
  });
  es.addEventListener('prices', () => loadProducts().catch(() => {}));
}

// =====================================================================
//  Cai dat can
// =====================================================================
async function loadSettings() {
  const s = await api('GET', '/api/settings');
  $('#calInput').value = s.cal;
}

$('#btnSaveCal').addEventListener('click', async () => {
  const cal = Number($('#calInput').value);
  if (!Number.isFinite(cal) || Math.abs(cal) < 1) {
    toast('Hệ số phải là một số có giá trị tuyệt đối từ 1 trở lên');
    return;
  }
  try {
    await api('POST', '/api/settings/cal', { cal });
    toast('Đã lưu hệ số hiệu chuẩn');
    refreshDevice();
  } catch (ex) {
    toast(ex.message);
  }
});

function showCmdResult(text, kind) {
  const el = $('#cmdResult');
  el.hidden = false;
  setNote(el, text, kind);
}

async function waitForResult(seqBefore, timeoutMs = 10000) {
  const t0 = Date.now();
  while (Date.now() - t0 < timeoutMs) {
    await sleep(700);
    const d = await refreshDevice();
    if (d && d.eventSeq > seqBefore) return d.lastEvent;
  }
  return null;
}

async function runCommand(button, url, body) {
  button.disabled = true;
  const before = device ? device.eventSeq : 0;
  try {
    await api('POST', url, body);
    showCmdResult('Đã gửi lệnh, đang chờ cân trả lời...', '');
    const ev = await waitForResult(before);
    if (!ev) showCmdResult('Cân chưa trả lời. Kiểm tra cân còn trực tuyến không rồi thử lại.', 'error');
    else showCmdResult(ev.text, ev.type === 'error' ? 'error' : 'ok');
    if (ev && ev.type === 'calibrated') loadSettings();
  } catch (ex) {
    showCmdResult(ex.message, 'error');
  } finally {
    button.disabled = !(device && device.online);
  }
}

$('#btnTare').addEventListener('click', () => runCommand($('#btnTare'), '/api/device/tare', {}));
$('#btnCalibrate').addEventListener('click', () => {
  const grams = Number($('#calGrams').value);
  if (!Number.isFinite(grams) || grams < 1 || grams > 5000) {
    toast('Nhập khối lượng vật chuẩn từ 1 đến 5000 gram');
    return;
  }
  runCommand($('#btnCalibrate'), '/api/device/calibrate', { grams });
});

// =====================================================================
//  Dang xuat va khoi dong
// =====================================================================
$('#btnLogout').addEventListener('click', async () => {
  try { await api('POST', '/api/auth/logout', {}); } catch { /* bo qua */ }
  location.href = '/login.html';
});

buildGauge();
renderGauge();
showTab(location.hash.slice(1));
loadProducts().catch((ex) => toast(ex.message));
loadSettings().catch(() => {});
api('GET', '/api/history?limit=1').then((d) => { if (d.rows[0]) setLastWeigh(d.rows[0]); }).catch(() => {});
refreshDevice();
connectStream();
setInterval(renderGauge, 1000);                                   // phat hien mat tin hieu so can
setInterval(() => { if (!document.hidden) refreshDevice(); }, 10000);   // du phong neu kenh SSE chap chon
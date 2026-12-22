'use strict';
const mqtt = require('mqtt');
const db = require('./database');
const events = require('./events');

const DEVICE_ID = process.env.DEVICE_ID || 'can01';
const topic = (name) => `scale/${DEVICE_ID}/${name}`;

let client = null;
const state = {
  status: null,      // ban tin status moi nhat tu ESP (giu lai thong tin cu khi ESP offline)
  statusAt: 0,
  pricesAck: null,
  lastEvent: null,   // ket qua lenh moi nhat (tare, hieu chuan...)
  eventSeq: 0,       // tang moi khi co su kien, de giao dien biet da co ket qua moi
  weight: null,      // so can truc tiep moi nhat { g, ok, st, ov, at }
};

const EVENT_TEXT = {
  tared: 'Đã đặt cân về 0.',
  tare_failed: 'Không đặt được về 0: cân không trả dữ liệu.',
  calibrate_failed:
    'Hiệu chuẩn thất bại: số cân chưa ổn định, chưa đặt vật chuẩn lên cân, hoặc khối lượng nhập không hợp lệ.',
};

function eventText(e) {
  if (e.type === 'tared') return EVENT_TEXT.tared;
  if (e.type === 'calibrated') return `Hiệu chuẩn xong. Hệ số mới: ${Number(e.cal).toFixed(3)}.`;
  if (e.type === 'error') return EVENT_TEXT[e.msg] || `Cân báo lỗi: ${e.msg || 'không rõ'}.`;
  return `Sự kiện: ${e.type}`;
}

// ---------------------------------------------------------------- gui xuong ESP
async function publishPrices() {
  if (!client || !client.connected) return false;
  const json = JSON.stringify(await db.buildPricesPayload());
  if (Buffer.byteLength(json) > 19000) {
    console.error('[MQTT] bảng giá quá lớn (>19 KB), ESP sẽ không nhận được');
    return false;
  }
  client.publish(topic('prices'), json, { qos: 1, retain: true });   // retained: ESP vao mang lai van nhan duoc ban moi nhat
  return true;
}

async function publishSettings() {
  if (!client || !client.connected) return false;
  const cal = Number(await db.getSetting('cal'));
  client.publish(topic('settings'), JSON.stringify({ cal }), { qos: 1, retain: true });
  return true;
}

function isOnline() {
  return !!(state.status && state.status.online && Date.now() - state.statusAt < 100000);
}

function sendCommand(cmd) {
  if (!client || !client.connected) {
    throw new db.HttpError(503, 'Server chưa kết nối được Mosquitto');
  }
  if (!isOnline()) {
    throw new db.HttpError(409, 'Cân đang ngoại tuyến, chưa gửi được lệnh');
  }
  client.publish(topic('cmd'), JSON.stringify(cmd), { qos: 0 });
}

async function getDeviceState() {
  const s = state.status || {};
  const online = isOnline();
  const serverPriceVersion = await db.getPriceVersion();
  return {
    deviceId: DEVICE_ID,
    mqttConnected: !!(client && client.connected),
    online,
    ip: s.ip || null,
    rssi: s.rssi ?? null,
    fw: s.fw || null,
    uptime: s.uptime ?? null,
    pending: s.pending ?? null,
    timeSynced: s.time ?? null,
    cal: s.cal ?? null,
    espPriceVersion: s.priceVer ?? null,
    serverPriceVersion,
    synced: online && s.priceVer === serverPriceVersion,
    lastEvent: state.lastEvent,
    eventSeq: state.eventSeq,
    weight: state.weight,        // so can cuoi cung (de ve gauge ngay khi mo trang)
    serverNow: Date.now(),       // de trinh duyet tinh "so can nay cu bao lau"
  };
}

async function broadcastDevice() {
  try {
    events.broadcast('device', await getDeviceState());
  } catch (e) {
    console.error('[SSE] lỗi gửi trạng thái cân:', e.message);
  }
}

// ---------------------------------------------------------------- nhan tu ESP
function validRecord(r) {
  return (
    r &&
    typeof r.id === 'string' && r.id.length > 0 && r.id.length <= 40 &&
    typeof r.code === 'string' && /^\d{3}$/.test(r.code) &&
    typeof r.name === 'string' &&
    Number.isInteger(r.price) && r.price >= 0 &&
    Number.isInteger(r.g) && r.g > 0 &&
    Number.isInteger(r.total) && r.total >= 0
  );
}

async function handleRecord(msg) {
  const ack = () => client.publish(topic('ack'), JSON.stringify({ id: msg && msg.id }), { qos: 1 });

  if (!validRecord(msg)) {
    console.error('[MQTT] bản ghi không hợp lệ, bỏ qua:', JSON.stringify(msg));
    if (msg && typeof msg.id === 'string') ack();   // ack de ESP khong gui lai mai mot ban hong
    return;
  }

  const hasTime = Number.isInteger(msg.ts) && msg.ts > 1700000000;
  const rec = {
    id: msg.id,
    ts: hasTime ? msg.ts : Math.floor(Date.now() / 1000),   // ESP chua co gio -> lay gio luc server nhan
    approx: !hasTime,
    code: msg.code,
    name: msg.name.slice(0, 40),
    price: msg.price,
    grams: msg.g,
    total: msg.total,
  };

  // Loi database thi KHONG ack: ESP se gui lai sau 8 giay, khong mat ban ghi
  const inserted = await db.insertRecord(rec);
  console.log(`[MQTT] ${inserted ? 'đã lưu' : 'bản ghi trùng'} ${rec.id}: ${rec.code} ${rec.grams} g ${rec.total} đ`);
  ack();

  if (inserted) {
    // Bao ngay cho dashboard dang mo: khong can load lai trang
    events.broadcast('record', {
      id: rec.id,
      ts: rec.ts,
      approx: rec.approx ? 1 : 0,
      code: rec.code,
      name: rec.name,
      price: rec.price,
      grams: rec.grams,
      total: rec.total,
    });
  }
}

async function handleEvent(msg) {
  state.eventSeq += 1;
  state.lastEvent = {
    seq: state.eventSeq,
    type: msg.type,
    cal: msg.cal ?? null,
    text: eventText(msg),
    at: Date.now(),
  };
  console.log('[MQTT] sự kiện từ cân:', state.lastEvent.text);
  events.broadcast('event', state.lastEvent);

  // Hieu chuan xong: luu he so moi vao database va dong bo lai (nguon chuan la server)
  if (msg.type === 'calibrated' && Number.isFinite(msg.cal)) {
    await db.setSetting('cal', msg.cal);
    await publishSettings();
  }
}

async function onMessage(t, buf) {
  let msg;
  try {
    msg = JSON.parse(buf.toString('utf8'));
  } catch {
    console.error('[MQTT] JSON lỗi ở topic', t);
    return;
  }

  // So can truc tiep: tin den lien tuc, giu cho nhe (khong cham database)
  if (t === topic('weight')) {
    if (!Number.isInteger(msg.g)) return;
    state.weight = { g: msg.g, ok: !!msg.ok, st: !!msg.st, ov: !!msg.ov, at: Date.now() };
    events.broadcast('weight', state.weight);
    return;
  }
  if (t === topic('record')) return handleRecord(msg);
  if (t === topic('status')) {
    state.status = { ...(state.status || {}), ...msg };    // giu thong tin cu khi ban tin chi co {"online":false}
    state.statusAt = Date.now();
    return broadcastDevice();
  }
  if (t === topic('prices_ack')) {
    state.pricesAck = { ...msg, at: Date.now() };
    return broadcastDevice();
  }
  if (t === topic('event')) return handleEvent(msg);
}

// ---------------------------------------------------------------- khoi dong
function start() {
  const url = process.env.MQTT_URL || 'mqtt://localhost:1883';
  client = mqtt.connect(url, {
    clientId: `server-${DEVICE_ID}-${Math.random().toString(16).slice(2, 8)}`,
    reconnectPeriod: 3000,
    connectTimeout: 5000,
  });

  client.on('connect', async () => {
    console.log(`[MQTT] đã kết nối ${url}`);
    client.subscribe(
      [topic('record'), topic('status'), topic('prices_ack'), topic('event'), topic('weight')],
      { qos: 1 }
    );
    try {
      // Dang lai bang gia va he so moi lan ket noi: du Mosquitto vua khoi dong lai va mat ban retained
      await publishPrices();
      await publishSettings();
    } catch (e) {
      console.error('[MQTT] lỗi gửi bảng giá/cấu hình ban đầu:', e.message);
    }
    broadcastDevice();
  });
  client.on('close', () => broadcastDevice());
  client.on('reconnect', () => console.log('[MQTT] đang kết nối lại...'));
  client.on('error', (e) => console.error('[MQTT] lỗi:', e.message));
  client.on('message', (t, buf) => {
    onMessage(t, buf).catch((e) => console.error('[MQTT] lỗi xử lý', t, e.message));
  });
}

module.exports = { start, publishPrices, publishSettings, sendCommand, getDeviceState };
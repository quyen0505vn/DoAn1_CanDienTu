'use strict';

// Server-Sent Events: mot kenh mot chieu server -> trinh duyet.
// Co du lieu moi (so can, ban ghi, trang thai can...) thi server day ngay xuong,
// trinh duyet khong can load lai hay hoi lien tuc.

const clients = new Set();

function addClient(req, res) {
  res.set({
    'Content-Type': 'text/event-stream',
    'Cache-Control': 'no-cache, no-transform',
    Connection: 'keep-alive',
    'X-Accel-Buffering': 'no',
  });
  res.flushHeaders();
  res.write('retry: 3000\n\n');     // mat ket noi thi trinh duyet tu noi lai sau 3 giay
  res.write(': connected\n\n');
  clients.add(res);
  req.on('close', () => clients.delete(res));
}

function broadcast(event, data) {
  if (clients.size === 0) return;
  const msg = `event: ${event}\ndata: ${JSON.stringify(data)}\n\n`;
  for (const res of clients) res.write(msg);
}

// Tin "ping" dinh ky de ket noi khong bi cat khi lau khong co du lieu
setInterval(() => {
  for (const res of clients) res.write(': ping\n\n');
}, 25000).unref();

module.exports = { addClient, broadcast };
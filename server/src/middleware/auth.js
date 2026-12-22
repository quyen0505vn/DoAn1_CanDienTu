'use strict';

// Moi duong dan deu phai dang nhap, tru cac duong dan trong openPaths
function authGate(openPaths) {
  const open = new Set(openPaths);
  return (req, res, next) => {
    if (open.has(req.path) || (req.session && req.session.auth)) return next();
    if (req.path.startsWith('/api/')) {
      return res.status(401).json({ error: 'Chưa đăng nhập' });
    }
    return res.redirect('/login.html');
  };
}

module.exports = { authGate };
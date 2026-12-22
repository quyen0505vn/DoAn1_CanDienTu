@echo off
chcp 65001 >nul
cd /d "%~dp0"
title Can dien tu - Server

:loop
echo [%date% %time%] Dang khoi dong server...
node src\server.js
echo.
echo Server da dung (ma loi %errorlevel%). Khoi dong lai sau 5 giay. Dong cua so nay de thoat.
timeout /t 5 /nobreak >nul
goto loop
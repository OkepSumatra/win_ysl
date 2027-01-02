@echo off
rem Melepas driver GPU: Windows kembali memakai driver layar bawaannya.
setlocal
cd /d "%~dp0"
rem /diam dijalankan pasang.cmd yang sudah punya hak administrator.
if not "%1"=="/diam" net session >nul 2>&1 || (powershell -NoProfile -Command "Start-Process -Verb RunAs cmd -ArgumentList '/c \"\"%~f0\"\" %*'" & exit /b)
set T=%SystemRoot%\System32\acpitabl.dat
if exist "%T%" fc /b "%T%" "%~dp0ssdt-gpu.aml" >nul 2>&1 && del "%T%"
if exist "%T%.lama" if not exist "%T%" ren "%T%.lama" acpitabl.dat
powershell -NoProfile -Command "$o=pnputil /enum-drivers; for($i=1;$i -lt $o.Count;$i++){ if($o[$i] -match 'yslgpu\.inf'){ $n=($o[$i-1] -split ':')[1].Trim(); pnputil /delete-driver $n /uninstall /force } }"
echo.
echo SELESAI. Driver GPU sudah dilepas.
if "%1"=="/diam" exit /b 0
choice /c YT /n /m "Nyalakan ulang sekarang? (Y/T) "
if not errorlevel 2 shutdown /r /t 3
exit /b 0

@echo off
rem Memasang driver GPU Adreno 506 (yslgpu) di Windows Redmi S2. Jalankan sebagai administrator (skrip ini memintanya sendiri).
rem Yang berubah: satu tabel ACPI tambahan (C:\Windows\System32\acpitabl.dat) dan satu paket driver. Partisi HP dan menu boot tidak disentuh.
setlocal
cd /d "%~dp0"
rem /diam dijalankan pasang.cmd yang sudah punya hak administrator.
if not "%1"=="/diam" net session >nul 2>&1 || (powershell -NoProfile -Command "Start-Process -Verb RunAs cmd -ArgumentList '/c \"\"%~f0\"\" %*'" & exit /b)
set T=%SystemRoot%\System32\acpitabl.dat
set H=%~dp0hasil-gpu.txt
echo Pemasangan driver GPU %date% %time%> "%H%"
bcdedit /enum {current} | findstr /i "testsigning.*Yes" >nul || (echo Mode uji belum menyala, dinyalakan sekarang.& bcdedit /set testsigning on >> "%H%" 2>&1)
if exist "%T%" (fc /b "%T%" "%~dp0ssdt-gpu.aml" >nul 2>&1 || (echo acpitabl.dat lain ditemukan, disimpan sebagai acpitabl.dat.lama& copy /y "%T%" "%T%.lama" >> "%H%"))
copy /y "%~dp0ssdt-gpu.aml" "%T%" >> "%H%" || goto gagal
certutil -f -addstore Root "%~dp0ysl.cer" >> "%H%" 2>&1
certutil -f -addstore TrustedPublisher "%~dp0ysl.cer" >> "%H%" 2>&1
rem GPU sedang tidak terlihat (tabelnya baru dipasang): catatan perangkat yang lama dibuang, supaya sesudah restart Windows memilih driver yang terbaru.
set HIDUP=
pnputil /enum-devices /connected /instanceid "ACPI\YSLG0001\0" 2>nul | find "YSLG0001" >nul && set HIDUP=1
if not defined HIDUP pnputil /remove-device "ACPI\YSLG0001\0" >> "%H%" 2>&1
pnputil /add-driver "%~dp0yslgpu.inf" /install >> "%H%" 2>&1
if errorlevel 1 if not errorlevel 259 goto gagal
rem Paket lama dibuang supaya Windows tidak pernah kembali memakainya dan kartunya tidak penuh (45 MB per paket). Label pnputil ikut bahasa Windows, jadi yang dicari hanya nama berkas dan nomor versinya.
rem Versi yang sama tetapi paketnya lain (tanda tangannya dibuat ulang setiap kali) hanya dibuang kalau GPU-nya sedang tidak dipakai.
powershell -NoProfile -Command "$b=((Get-Content '%~dp0yslgpu.inf') -match '^DriverVer' -replace '.*,','').Trim(); $ini=([regex]::Matches((Get-Content '%H%' -Raw),'oem\d+\.inf') | Select-Object -Last 1).Value; $o=pnputil /enum-drivers; for($i=1;$i -lt $o.Count;$i++){ if($o[$i] -match 'yslgpu\.inf'){ $v=($o[$i..[Math]::Min($i+6,$o.Count-1)] -join ' '); $n=($o[$i-1] -split ':')[1].Trim(); if($v -notmatch [regex]::Escape($b) -or ($ini -and $n -ne $ini -and -not $env:HIDUP)){ pnputil /delete-driver $n /force } } }" >> "%H%" 2>&1
echo.
echo SELESAI. GPU mulai dipakai sesudah Windows dinyalakan ulang.
echo Kalau driver menjatuhkan Windows dua kali, ia mati sendiri dan layar kembali seperti sebelumnya.
echo Untuk melepasnya jalankan LEPAS-GPU.cmd.
echo SELESAI>> "%H%"
if "%1"=="/diam" exit /b 0
choice /c YT /n /m "Nyalakan ulang sekarang? (Y/T) "
if not errorlevel 2 shutdown /r /t 3
exit /b 0
:gagal
echo GAGAL. Catatannya di "%H%":
type "%H%"
if not "%1"=="/diam" pause
exit /b 1

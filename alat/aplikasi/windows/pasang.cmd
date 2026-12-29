@echo off
rem Dijalankan sekali oleh Windows di HP: memasang driver Redmi S2 yang sudah ditaruh aplikasi di C:\ysl\driver. Boleh dijalankan lagi kapan saja sebagai administrator.
rem Runs once on the phone and installs the drivers the PC app placed in C:\ysl\driver. Safe to run again as administrator. Log: C:\ysl\hasil.txt
set H=C:\ysl\hasil.txt
title Redmi S2
echo.
echo   Memasang driver Redmi S2, sekitar satu menit. Jendela ini menutup sendiri.
echo   Installing the Redmi S2 drivers, about one minute. This window closes by itself.
echo ===== %date% %time% >> %H%
for %%s in (Root TrustedPublisher) do certutil -f -addstore %%s C:\ysl\driver\ysl.cer >> %H% 2>&1
pnputil /add-driver C:\ysl\driver\*.inf /subdirs /install >> %H% 2>&1
rem Tidur dan hibernasi tidak bisa dibangunkan di HP ini. Tombol power hanya mematikan dan menyalakan layar.
powercfg /hibernate off >> %H% 2>&1
powercfg /change standby-timeout-ac 0
powercfg /change standby-timeout-dc 0
powercfg /change monitor-timeout-ac 15
powercfg /change monitor-timeout-dc 5
for %%m in (setacvalueindex setdcvalueindex) do powercfg /%%m scheme_current sub_buttons pbuttonaction 4 >> %H% 2>&1
powercfg /setactive scheme_current >> %H% 2>&1
rem Driver yang sempat berhenti saat penyiapan Windows (HP restart di tengah percobaan) dinyalakan lagi.
ping -n 21 127.0.0.1 >nul
for %%d in (YSLK0001 YSLA0001 YSLW0001) do call :hidupkan %%d
for %%d in (YSLT0001 YSLK0001 YSLA0001 YSLW0001) do pnputil /enum-devices /instanceid "ACPI\%%d\0" /drivers >> %H% 2>&1
pnputil /enum-devices /problem >> %H% 2>&1
sc query YslPasang >nul 2>&1 && sc delete YslPasang >> %H% 2>&1
echo selesai %time% >> %H%
exit /b

:hidupkan
set P=HKLM\SYSTEM\CurrentControlSet\Enum\ACPI\%1\0\Device Parameters
reg query "%P%" /v Keadaan 2>nul | find "0x0" >nul && exit /b
reg query "%P%" >> %H% 2>&1
reg delete "%P%" /v Mencoba /f >> %H% 2>&1
pnputil /restart-device "ACPI\%1\0" >> %H% 2>&1
exit /b

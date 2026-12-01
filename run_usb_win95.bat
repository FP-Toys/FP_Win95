@echo off
chcp 65001 >nul
rem Tiny386 (Windows 95) for Nokia 215 4G (2024), UMS9117
rem Same settings that run FPDoom on this phone:
rem LCD 0x8181b3 -> forced ST7789P3 init (--lcd 0x8888b6), maps from TA-1618
cd /d "%~dp0"

echo ממתין לטלפון... החזק * וחבר את הכבל

.\spd_dump ^
  t117_exec_dist 0x314d ^
  fdl t117_fdl1.bin 0x6200 ^
  fdl tiny386.bin 0x801M

if %ERRORLEVEL% neq 0 goto end

cd workdir && ..\libc_server -- --bright 50 --rotate 3 --spi_mode 1 --bl_extra rgbw=0x14 --lcd 0x8888b6 tiny386 --mouse win95.ini

:end
pause

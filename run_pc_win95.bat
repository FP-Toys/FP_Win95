@echo off
cd /d "%~dp0pc"
rem Test the same disk image on the PC first (Ctrl+] grabs/releases the mouse)
tiny386.exe pc_win95.ini
pause

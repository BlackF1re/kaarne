@echo off
cd /d "%~dp0"
python serve.py
if errorlevel 1 echo Server failed. Check the Python installation and port 8765.
pause

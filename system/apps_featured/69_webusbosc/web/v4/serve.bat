@echo off
rem The web oscilloscope on http://localhost:8203/ (needs Python 3)
cd /d "%~dp0"
start "" http://localhost:8203/
python serve.py 8203

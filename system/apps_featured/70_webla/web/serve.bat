@echo off
rem The web logic analyzer on http://localhost:8204/ (needs Python 3)
cd /d "%~dp0"
start "" http://localhost:8204/
python serve.py 8204

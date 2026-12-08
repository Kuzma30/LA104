@echo off
rem The web pages of the DS203 programs on http://localhost:8203/ (needs Python 3)
cd /d "%~dp0"
start "" http://localhost:8203/
python serve.py 8203

@echo off
setlocal
cd /d "%~dp0"
py -3 -X utf8 tools\release.py build --profile run %*
exit /b %ERRORLEVEL%

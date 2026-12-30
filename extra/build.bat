@echo off
rem Builds x1_overlay.dll. g++ must be on PATH, or set W64DEVKIT to the w64devkit folder.
setlocal
if defined W64DEVKIT set "PATH=%W64DEVKIT%\bin;%PATH%"
cd /d "%~dp0"
g++ -std=c++17 -O2 -Wall -Wextra -Wno-unused-function -Wno-missing-field-initializers -Wno-cast-function-type -static -s -shared x1_overlay.cpp -o x1_overlay.dll || exit /b 1
echo build ok

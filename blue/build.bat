@echo off
rem Builds guard.dll and injector.exe. g++ must be on PATH, or set W64DEVKIT to the w64devkit folder.
setlocal
if defined W64DEVKIT set "PATH=%W64DEVKIT%\bin;%PATH%"
cd /d "%~dp0"
g++ -std=c++17 -O2 -Wall -Wextra -Wno-cast-function-type -static -s -shared guard.cpp -o guard.dll -luser32 -lpsapi -ladvapi32 || exit /b 1
g++ -std=c++17 -O2 -Wall -Wextra -Wno-missing-field-initializers -static -s -municode ..\src\injector.cpp -o injector.exe || exit /b 1
echo build ok

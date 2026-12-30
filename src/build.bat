@echo off
rem Builds injector.exe and the five DLLs into ..\bin. g++ must be on PATH, or set W64DEVKIT to the w64devkit folder.
setlocal
if defined W64DEVKIT set "PATH=%W64DEVKIT%\bin;%PATH%"
cd /d "%~dp0"
if not exist ..\bin mkdir ..\bin
set "F=-std=c++17 -O2 -Wall -Wextra -Wno-unused-function -Wno-missing-field-initializers -static -s"
g++ %F% -municode injector.cpp -o ..\bin\injector.exe || exit /b 1
for %%D in (q1_lives q2_time q3_health q4_ammo q5_slide) do (
  g++ %F% -shared %%D.cpp -o ..\bin\%%D.dll || exit /b 1
)
echo build ok

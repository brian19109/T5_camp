@echo off
rem Builds CampSuper.dll, CampSuper.exe, CampSuperCli.exe and resolve_check.exe with w64devkit. g++ must be on PATH, or set W64DEVKIT to the w64devkit folder.
setlocal
if defined W64DEVKIT set "PATH=%W64DEVKIT%\bin;%PATH%"
cd /d "%~dp0"
set "F=-std=c++17 -O2 -Wall -Wextra -Wno-unused-function -Wno-missing-field-initializers -Wno-cast-function-type -static -s"
g++ %F% -shared super.cpp -o CampSuper.dll -luser32 || exit /b 1
g++ %F% -municode launcher.cpp -o CampSuperCli.exe || exit /b 1
windres gui.rc -O coff -o gui.res || exit /b 1
g++ %F% -municode -mwindows gui.cpp gui.res -o CampSuper.exe -lcomdlg32 -lshell32 -lole32 -luuid || exit /b 1
del gui.res
g++ %F% -municode resolve_check.cpp -o resolve_check.exe || exit /b 1
echo build ok

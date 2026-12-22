@echo off
setlocal
pushd "%~dp0" || exit /b 1
if not defined LLVM_MINGW for /d %%d in ("build\llvm-mingw-*-ucrt-x86_64") do set "LLVM_MINGW=%%~fd"
if defined LLVM_MINGW set "PATH=%LLVM_MINGW%\bin;%PATH%"
where clang++.exe >nul 2>nul || (echo Please set LLVM_MINGW to the LLVM-MinGW folder. & exit /b 1)
if not exist build\native mkdir build\native
if not exist release mkdir release
set "target=release\DownloadOnly.exe"
set "mode=-mwindows"
set "define="
set "entry=src\main.cpp"
if /i "%~1"=="test" (
 set "target=build\native\VerifyNative.exe"
 set "entry=tests\verify.cpp"
 set "mode=-mconsole"
 set "define=-DTEST_BUILD"
)
windres.exe -I src -i src\resource.rc -o build\native\resource.o -O coff || goto fail
set "flags=%define% -std=c++20 -O2 -DNDEBUG -DUNICODE -D_UNICODE -D_WIN32_WINNT=0x0A00 -DWINVER=0x0A00 -Wall -Wextra -Wno-missing-field-initializers -Isrc -finput-charset=UTF-8"
for %%f in (catalog network render app favorites playlist) do (
 clang++.exe %flags% -c src\%%f.cpp -o build\native\%%f.o || goto fail
)
clang++.exe %flags% -static -municode %mode% -s "%entry%" build\native\catalog.o build\native\network.o build\native\render.o build\native\app.o build\native\favorites.o build\native\playlist.o build\native\resource.o -o "%target%" -ld2d1 -ldwrite -lwinhttp -lws2_32 -liphlpapi -lshlwapi -lcomctl32 -lshell32 -luser32 -lgdi32 -lole32 -luuid -lcrypt32 || goto fail
echo Built %target%
popd
exit /b 0
:fail
popd
exit /b 1

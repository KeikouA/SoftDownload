@echo off
setlocal
pushd "%~dp0" || exit /b 1
if not defined LLVM_MINGW for /d %%d in ("build\toolchains\llvm-mingw-*-ucrt-x86_64") do set "LLVM_MINGW=%%~fd"
if not defined LLVM_MINGW for /d %%d in ("build\llvm-mingw-*-ucrt-x86_64") do set "LLVM_MINGW=%%~fd"
if defined LLVM_MINGW set "PATH=%LLVM_MINGW%\bin;%PATH%"
where clang++.exe >nul 2>nul || (echo Please set LLVM_MINGW to the LLVM-MinGW folder. & exit /b 1)
set "obj=build\obj\app"
set "target=release\SoftDownload.exe"
set "mode=-mwindows"
set "define="
set "entry=src\main.cpp"
if /i "%~1"=="test" (
    set "obj=build\obj\test"
    set "target=build\tests\VerifyNative.exe"
    set "entry=tests\verify.cpp"
    set "mode=-mconsole"
    set "define=-DTEST_BUILD"
    if not exist build\tests\screenshots mkdir build\tests\screenshots || goto fail
) else (
    if not exist release mkdir release || goto fail
)
if not exist "%obj%" mkdir "%obj%" || goto fail

windres.exe -I src\resources -i src\resources\resource.rc -o "%obj%\resource.o" -O coff || goto fail
set "flags=%define% -std=c++20 -O2 -DNDEBUG -DUNICODE -D_UNICODE -D_WIN32_WINNT=0x0A00 -DWINVER=0x0A00 -Wall -Wextra -Wno-missing-field-initializers -Isrc -finput-charset=UTF-8"
for %%f in (src\core\transfer.cpp src\core\links.cpp src\core\catalog.cpp src\core\network.cpp src\core\favorites.cpp src\ui\app.cpp src\ui\render.cpp src\ui\playlist.cpp) do (
    clang++.exe %flags% -c "%%f" -o "%obj%\%%~nf.o" || goto fail
)
clang++.exe %flags% -static -municode %mode% -s "%entry%" ^
    "%obj%\transfer.o" "%obj%\links.o" "%obj%\catalog.o" "%obj%\network.o" "%obj%\favorites.o" ^
    "%obj%\app.o" "%obj%\render.o" "%obj%\playlist.o" "%obj%\resource.o" ^
    -o "%target%" -ld2d1 -ldwrite -lwinhttp -lws2_32 -liphlpapi -lshlwapi -lcomctl32 -lshell32 -luser32 -lgdi32 -lole32 -luuid -lcrypt32 || goto fail
echo Built %target%
popd
exit /b 0
:fail
popd
exit /b 1

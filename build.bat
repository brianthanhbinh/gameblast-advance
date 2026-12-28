@echo off
title Building GameBlast Advance...
cd /d "%~dp0"

set DEVKITARM=C:\devkitPro\devkitARM\bin

if not exist "%DEVKITARM%\arm-none-eabi-gcc.exe" (
    echo [ERROR] devkitARM not found at %DEVKITARM%
    echo Please install devkitPro GBA tools first.
    pause
    exit /b 1
)

echo [1/3] Compiling main.c...
"%DEVKITARM%\arm-none-eabi-gcc.exe" -mthumb -mthumb-interwork -O2 -Wall -fomit-frame-pointer -ffast-math -o gameblast_advance.elf main.c -specs=gba.specs
if errorlevel 1 (
    echo.
    echo [ERROR] Build failed! Check the compiler errors above.
    pause
    exit /b 1
)

echo [2/3] Generating gameblast_advance.gba...
"%DEVKITARM%\arm-none-eabi-objcopy.exe" -O binary gameblast_advance.elf gameblast_advance.gba
del /q gameblast_advance.elf

if exist "%DEVKITARM%\gbafix.exe" (
    echo [3/3] Fixing GBA ROM header...
    "%DEVKITARM%\gbafix.exe" gameblast_advance.gba -t"GAMEBLAST" -c"GBLA" -m"00" -r0 >nul
)

echo.
echo [SUCCESS] Built gameblast_advance.gba!

:: 1. Check C:\mgba\mGBA.exe
if exist "C:\mgba\mGBA.exe" (
    start "" "C:\mgba\mGBA.exe" "%~dp0gameblast_advance.gba"
    exit /b 0
)

:: 2. Check Program Files
if exist "%ProgramFiles%\mGBA\mGBA.exe" (
    start "" "%ProgramFiles%\mGBA\mGBA.exe" "%~dp0gameblast_advance.gba"
    exit /b 0
)

:: 3. Check if mGBA is in system PATH
where mgba.exe >nul 2>&1
if not errorlevel 1 (
    start "" mgba.exe "%~dp0gameblast_advance.gba"
    exit /b 0
)

:: 4. Check if Windows already has a default emulator associated with .gba files
assoc .gba >nul 2>&1
if not errorlevel 1 (
    start "" "%~dp0gameblast_advance.gba"
    exit /b 0
)

:: 5. Fallback if no emulator is installed at all
echo.
echo [INFO] No GBA emulator detected on this PC.
echo Your ROM is ready at: %~dp0gameblast_advance.gba
echo Open it with mGBA, VisualBoyAdvance, RetroArch, or copy it to a GBA flashcart.
pause

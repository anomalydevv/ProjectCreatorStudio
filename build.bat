@echo off
setlocal
cd /d "%~dp0"

where cmake >nul 2>nul
if errorlevel 1 (
    echo [HATA] CMake bulunamadi. CMake 3.20+ kurulu oldugundan emin olun.
    exit /b 1
)

echo [1/2] Yapilandiriliyor (raylib ilk seferde indirilir)...
cmake -S . -B build -G "MinGW Makefiles" -DCMAKE_BUILD_TYPE=Release
if errorlevel 1 exit /b 1

echo [2/2] Derleniyor...
cmake --build build -j 8
if errorlevel 1 exit /b 1

echo.
echo Derleme tamamlandi: build\ProjectCreator.exe
endlocal

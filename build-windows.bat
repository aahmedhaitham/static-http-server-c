@echo off
setlocal
cd /d "%~dp0"
where gcc >nul 2>&1
if errorlevel 1 (
    echo GCC not found. Install native MinGW-w64 GCC and put its bin folder on PATH.
    exit /b 1
)
if not exist build mkdir build
gcc -std=c11 -O2 -Wall -Wextra -Wpedantic -Werror -D_WIN32_WINNT=0x0601 -Iinclude src/main.c src/http.c src/security.c src/server.c src/cache.c src/thread_pool.c src/platform.c -o build/httpserver.exe -lws2_32
if errorlevel 1 exit /b 1
gcc -std=c11 -O2 -Wall -Wextra -Wpedantic -Werror -D_WIN32_WINNT=0x0601 -Iinclude tests/unit.c src/cache.c src/security.c src/http.c src/platform.c -o build/unit.exe -lws2_32
if errorlevel 1 exit /b 1
echo Built build\httpserver.exe and build\unit.exe

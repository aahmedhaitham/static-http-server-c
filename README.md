# Static File HTTP Server

Systems Programming — Project 83

A small HTTP server written in C using TCP sockets and file handling. It serves one client at a time from a selected directory, without an existing HTTP server library.

## Features

- Serves HTML, CSS, images, text and other static files.
- Supports GET and HEAD requests and HTTP status codes.
- Validates file paths and rejects unsafe access.
- Reads files in chunks and sends their contents to the client.
- Includes a browser demonstration of successful and failed requests.

## Run on Windows

Install native MinGW-w64 GCC (for example MSYS2 UCRT64) and add its bin directory to PATH. Check that `gcc --version` works in Command Prompt.

In the project directory, run:

```bat
build-windows.bat
build\httpserver.exe
```

Open http://localhost:8080/ in a browser. Press Ctrl+C to stop. To change the port and document root:

```bat
build\httpserver.exe 8081 www
```

Run the tests:

```bat
build\unit.exe
powershell -NoProfile -ExecutionPolicy Bypass -File tests\windows-test.ps1
```

## Run on Linux

```bash
make
./build/httpserver
make test
```

## Structure

- `src/` — C implementation
- `include/` — headers and operating system wrappers
- `www/` — sample files and browser demonstration
- `tests/` — unit and integration tests
- `docs/` — report and discussion guide

The server is intended for local demonstrations. HTTPS, uploads, persistent connections and public deployment are outside its scope.

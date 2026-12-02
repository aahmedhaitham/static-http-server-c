# Static File HTTP Server

Systems Programming — Project 83

This project is a simple HTTP server written in C. The main goal is to understand how a web server works using TCP sockets, file handling and multithreading without relying on an existing HTTP library.

## Features

- Serves HTML, CSS, images, text files and other static files from the `www/` directory.
- Supports GET and HEAD requests with appropriate HTTP status codes.
- Handles multiple clients using a fixed thread pool and a FIFO queue.
- Includes an LRU cache for small files using a hash table and a doubly linked list.
- Prevents directory traversal and rejects symbolic links and Windows reparse points.
- Provides a browser demo with live cache statistics.

## How it works

The server listens for TCP connections and adds each accepted client to a queue. A worker thread reads the HTTP request, checks the requested path, and sends the file or an error response. Small files can be cached in memory, while large files are sent in chunks.

## Run on Windows (no WSL required)

Install a native MinGW-w64 GCC compiler (for example through MSYS2 UCRT64). Add the compiler's bin directory to Windows PATH and check that `gcc --version` works in Command Prompt.

From the project folder in Command Prompt:

```bat
build-windows.bat
build\httpserver.exe
```

Open http://localhost:8080/ in your browser. Press Ctrl+C to stop.

To run the tests from Command Prompt:

```bat
build\unit.exe
powershell -NoProfile -ExecutionPolicy Bypass -File tests\windows-test.ps1
powershell -NoProfile -ExecutionPolicy Bypass -File tests\windows-benchmark.ps1
```

## Run on Linux

```bash
sudo apt install build-essential curl
make
./build/httpserver
```

```bash
make test
make benchmark
make sanitize
```

The default configuration is port 8080, 4 worker threads and 16 cache entries. To change these values, pass the port, document root, worker count and cache capacity in that order. For example, on Windows: `build\httpserver.exe 8081 www 4 16`. Set cache capacity to 0 to disable caching.

## Project structure

- `src/` — C implementation
- `include/` — shared interfaces and OS wrappers
- `www/` — sample files and browser demo
- `tests/` — unit tests, integration tests and benchmark
- `docs/` — report and test results

The platform layer uses Winsock, Windows synchronization and file APIs on Windows, and POSIX interfaces on Linux. The HTTP parser, thread-pool algorithm and cache logic are shared. GitHub Actions runs separate Windows and Linux build/test jobs. The recorded benchmark results are from Linux.

The server supports basic HTTP/1.x requests on localhost. HTTPS, persistent connections and file uploads are outside the current scope.

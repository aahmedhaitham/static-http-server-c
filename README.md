# Static File HTTP Server

Systems Programming — Project 83

This project is a simple HTTP server written in C. The main goal is to understand how a web server works using TCP sockets, file handling and multithreading without relying on an existing HTTP library.

## Features

- Serves HTML, CSS, images, text files and other static files from the `www/` directory.
- Supports GET and HEAD requests with appropriate HTTP status codes.
- Handles multiple clients using a fixed thread pool and a FIFO queue.
- Includes an LRU cache for small files using a hash table and a doubly linked list.
- Prevents directory traversal and rejects symbolic links.
- Provides a browser demo with live cache statistics.

## How it works

The server listens for TCP connections and adds each accepted client to a queue. A worker thread reads the HTTP request, checks the requested path, and sends the file or an error response. Small files can be cached in memory, while large files are sent in chunks.

## Running the server

Requirements: Linux or Ubuntu on WSL, a C compiler, Make and curl.

Install the build tools if needed:

```bash
sudo apt install build-essential curl
```

Build and start the server from the project directory:

```bash
make
./build/httpserver
```

Open http://localhost:8080/ in your browser. Press Ctrl+C in the terminal to stop the server.

The default configuration is port 8080, 4 worker threads and 16 cache entries. These values can be changed:

```bash
./build/httpserver 8080 www 4 16
```

Set the last argument to 0 to disable the cache.

## Testing

```bash
make test
make benchmark
make sanitize
```

The tests cover file responses, invalid requests, unsafe paths, cache eviction and concurrent clients. Measured results and the project report are in the `docs/` folder. The benchmark compares different worker counts and caching configurations.

## Project structure

- `src/` — C implementation
- `include/` — shared header file
- `www/` — sample files and browser demo
- `tests/` — unit tests, integration tests and benchmark
- `docs/` — report and test results

The server is designed for local use and supports basic HTTP/1.x requests. HTTPS, persistent connections and file uploads are outside the current scope.

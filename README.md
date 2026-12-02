# Static File HTTP Server — Idea 83

A small HTTP server written from scratch in C11 for Systems Programming. It uses Linux POSIX sockets, a bounded worker pool, safe file access, and an optional LRU file cache. No HTTP framework or third-party C library is required.

## Quick start (Windows 10/11)

Use Ubuntu in WSL2, not Windows PowerShell for the C build. If WSL is not installed, open PowerShell as administrator and run `wsl --install -d Ubuntu`, then restart if prompted and finish Ubuntu setup. In the Ubuntu terminal:

```bash
sudo apt update
sudo apt install build-essential curl git
cd /path/to/static-http-server
make
./build/httpserver
```

For an extracted Windows Downloads folder, the path is typically `/mnt/c/Users/YOUR_WINDOWS_USERNAME/Downloads/static-http-server`. Replace the placeholder with your real account name. On Linux, use the same build and run commands directly.

Open **http://localhost:8080/** in your browser. The GUI is served by the actual C process (HTML/CSS are static file assets, not another server). Click the file, missing-file, unsafe-path, and metrics cards. The metrics page is generated directly by C. Use the browser's Network panel to see real status codes.

Press Ctrl+C in the server terminal to stop it. No administrator privileges or internet connection are needed to run the compiled server.

## Command-line configuration

```text
./build/httpserver [port] [document-root] [worker-count] [cache-entries]
```

Defaults: 8080, www, 4 workers, 16 cached files. The server deliberately listens only on 127.0.0.1. Valid ranges: port 1024–65535, workers 1–32, cache entries 0–256. Cache 0 disables caching.

```bash
./build/httpserver 8081 www 8 32
./build/httpserver 8080 www 1 0
```

Run one server per port. Use another terminal to test:

```bash
curl -i http://localhost:8080/sample.txt
curl -I http://localhost:8080/sample.svg
curl -i http://localhost:8080/missing.txt
curl -i --path-as-is http://localhost:8080/../secret.txt
curl -i http://localhost:8080/%2e%2e%2fsecret.txt
curl -i -X POST http://localhost:8080/
curl http://localhost:8080/__status
```

## Features

- Basic HTTP/1.0 and HTTP/1.1 request parsing; GET and HEAD only.
- Static HTML, CSS, text, JSON, SVG, binary and other regular files, with MIME types and Content-Length.
- 200, 400, 403, 404, 405, 408, 414, 431, 500, and 503 responses.
- Bounded headers, socket I/O timeouts, percent decoding, traversal and symbolic-link protection, and regular-file checks.
- Fixed thread pool and bounded FIFO queue of 64 accepted connections.
- Hash-table + doubly linked list LRU cache; stale entries invalidated using file metadata. Only files <= 64 KiB are cached; larger files stream in 16 KiB chunks.
- Runtime counters, request status logs, SIGINT/SIGTERM clean resource shutdown.

## Repository layout

```text
src/main.c          startup, socket, signal and accept loop
src/http.c          HTTP parser and response helpers
src/security.c      path decoding and safe filesystem access
src/server.c        request routing, file transfer, live metrics
src/thread_pool.c   synchronized worker queue
src/cache.c         LRU algorithm and file identity
include/server.h    shared types and module interfaces
www/                functional browser demo and sample files
tests/              C unit tests and Bash integration/benchmark scripts
docs/               report, discussion guide and measured results
.github/workflows/  GitHub Actions build/test workflow
Makefile            compilation and test commands
```

## Test and benchmark

```bash
make test          # parser, paths, cache, real HTTP requests, concurrency
make benchmark     # 400 requests per configuration, 8 concurrent clients
make sanitize      # ASan + UBSan (also attempts leak detection)
make clean
make
```

In a restricted ptrace-based test environment where LeakSanitizer cannot attach, run `ASAN_OPTIONS=detect_leaks=0 make sanitize`. This disables only leak checking; it is not a substitute for a leak test on a normal machine. Use `make clean && make` to return to release binaries after sanitizer builds. Tests use temporary content and random high ports; override with TEST_PORT or BENCH_PORT if a port conflicts.

Actual outputs are in docs/test-results.txt, docs/sanitizer-results.txt, docs/benchmark-results.csv and docs/environment.txt. A benchmark measures end-to-end curl throughput, including curl process overhead and OS page caching; it does not isolate pure server performance.

## Known limitations

Local educational server, not production-ready. No TLS, authentication, uploads, persistent connections, HTTP/2, range requests, compression, directory listing or full HTTP grammar. Only root "/" maps to index.html. All symlinks and dot segments are rejected; trusted administrators must control the document root (including hard links and mount points). Concurrent file edits during transmission can produce a truncated or inconsistent response; use atomic file replacement outside active transfers. The 3-second socket timeout is an inactivity timeout, not a total request or transfer deadline. Queue overflow gets 503; shutdown closes queued connections and waits for active workers. A matching metadata snapshot is not a cryptographic freshness guarantee. Logging records chosen status, not proof all bytes were delivered.

## GitHub submission

Create an empty repository on GitHub, then in the extracted project folder:

```bash
git init -b main
git add .
git commit -m "Implement static HTTP server in C"
git remote add origin https://github.com/YOUR-USERNAME/YOUR-REPOSITORY.git
git push -u origin main
```

Replace the example URL with the real team repository. The included Actions workflow runs tests when pushes and pull requests occur. Each team member should review the code, reproduce tests, and contribute genuine commits to their assigned module. Do not commit build binaries or credentials. Complete the report's team roster and course fields before submitting.

## References

- Systems Programming Project Catalog, pp. 2–4 and 35, Idea 83.
- RFC 9110, HTTP Semantics: https://www.rfc-editor.org/rfc/rfc9110
- RFC 9112, HTTP/1.1: https://www.rfc-editor.org/rfc/rfc9112
- Linux manual pages available locally: `man 2 socket`, `man 2 bind`, `man 2 listen`, `man 2 accept`, `man 2 recv`, `man 2 send`, `man 2 openat`, `man 2 fstat`, `man 3 pthread_create`, `man 3 pthread_cond_wait`.

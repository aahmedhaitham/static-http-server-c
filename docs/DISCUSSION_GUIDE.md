# Discussion preparation — Project 83

Use the actual source as the reference. The aim is to understand, not memorize. Start the server and trace a request through the shared C modules and the OS-specific platform layer.

## 60-second explanation
Our server opens a TCP socket, binds it to a local port and listens for incoming connections. It accepts each client and places the socket in a bounded FIFO queue. A worker removes a socket, receives the HTTP header, validates the method, path and headers, and opens a regular file beneath the configured root. It sends an HTTP status line, response headers and the exact file bytes. A thread-safe LRU cache stores small file contents. Large files stream in chunks. The browser interface exercises the real server and displays live cache statistics.

## Read the code in this order

### include/platform.h and src/platform.c
The server runs natively on Windows and Linux. The platform header defines socket_t, file_t, mutex_t, cond_t and thread_t. On Windows, SOCKET and HANDLE must not be treated as int file descriptors. Winsock requires WSAStartup and WSACleanup, closesocket releases a socket, and WSAGetLastError reports network errors. Linux uses POSIX descriptors and errno. Windows reads files using ReadFile and closes file handles with CloseHandle. Windows workers use _beginthreadex, SRWLOCK and CONDITION_VARIABLE; Linux uses pthreads. The algorithm itself is shared.
- Windows file lookups use CreateFileA, FILE_FLAG_OPEN_REPARSE_POINT, GetFileInformationByHandle and GetFinalPathNameByHandleA. Reject reparse points in path components and ensure the final handle belongs to the canonical root. The layer assumes a trusted administrator controls the root; unlike Linux openat, the Windows implementation does not walk directory handles using relative names.
- Windows uses volume serial, file index, byte length, write time and change time for cache validation. Linux uses stat device/inode and nanosecond timestamps.
- set_stop_handler registers a Windows console handler or POSIX signal handler. wait_listener uses Windows select or Linux poll with a 250 ms timeout.

### include/server.h
Constants are fixed bounds, not arbitrary buffer lengths. Request.head indicates that no body must be sent. Functions expose only the module operations other modules need. extern declares shared globals defined once in main.c.

### src/main.c
- number(): strtol converts a string and checks errno, trailing text and range. Invalid argument => usage and nonzero exit.
- open_root(): keeps an open root handle. Linux uses open with O_DIRECTORY, Windows uses CreateFileA with FILE_FLAG_BACKUP_SEMANTICS.
- socket(AF_INET, SOCK_STREAM): IPv4 TCP endpoint. No HTTP library is involved.
- set_reuse(): Linux uses SO_REUSEADDR for local restart; Windows uses SO_EXCLUSIVEADDRUSE to prevent address sharing.
- sockaddr_in: address structure. htons converts the 16-bit port to network byte order; htonl does so for the IPv4 address.
- bind(): assigns local address/port. listen(): makes the socket passive with an OS backlog. accept(): obtains a new connected socket; listener remains separate.
- set_stop_handler(): sets up Ctrl+C handling with a flag. Windows uses SetConsoleCtrlHandler; Linux uses sigaction.
- pool_start(): create reusable worker threads before accepting requests.
- wait_listener(): use poll on Linux or select on Windows to wait until the listener is ready or 250 ms passes. EINTR means retry because a signal interrupted the call.
- SO_RCVTIMEO / SO_SNDTIMEO: bound idle socket calls; not total deadlines.
- pool_submit(): transfers client FD ownership to a worker; if full, send 503 and close.
- cleanup: close listener, join workers before destroying cache, close root. Order prevents use-after-free.

### src/http.c
- reason(): maps numeric status to human-readable reason.
- http_read(): memset initializes the request; recv appends into a fixed array; TCP has no message boundaries, so loop until CRLF CRLF. Keep one extra byte for terminating NUL.
- Negative recv: EINTR retry, timeout => 408, other errors => no response. Zero signals EOF.
- Parse request line by separating method, target and version; reject invalid version or oversized target.
- Iterate each header line, validate field names and values, require exactly one nonempty Host in HTTP/1.1. Reject Transfer-Encoding and nonzero Content-Length because request bodies are not supported.
- GET and HEAD allowed; other alphabetic methods get 405 if header validation succeeds.
- send_all(): handles partial sends and EINTR; advances pointer and reduces remaining count. On Linux MSG_NOSIGNAL prevents SIGPIPE on an abandoned client; Winsock returns an error instead.
- http_send_header(): snprintf produces a bounded header with correct Content-Length, MIME type and Connection: close. Check snprintf length before sending.
- http_error(): constructs a short plain-text response; HEAD suppresses body but retains corresponding GET length.
- mime_type(): choose by extension (not actual file contents); fallback is application/octet-stream.

### src/security.c
- hex(): convert one hexadecimal digit for URL decoding; -1 denotes invalid.
- normalize_path(): strip query, decode percentages once, reject malformed escape, backslash, control byte and residual percent. Collapse repeated separators. Root maps to index.html.
- Reject "." and ".." components after decoding; prevents raw and encoded traversal. Do not trust a browser to sanitize requests.
- open_error(): map common errno values to 403, 404 or 500.
- Linux open_static(): duplicate root FD, split into components, use openat(dir, component) with O_NOFOLLOW. Intermediate directories require O_DIRECTORY; O_NONBLOCK avoids opening FIFO in blocking mode.
- On Linux every intermediate FD is closed; fstat checks final open descriptor is a regular file. Opening and validating the same FD avoids a separate pathname check followed by a vulnerable open.

### src/server.c
- requests: C11 atomic counter, because workers increment simultaneously.
- dashboard(): snapshot cache counters while locked, format real HTML with snprintf; no JavaScript necessary.
- read_exact(): loop until desired bytes read; handle EINTR, fail on early EOF.
- serve_file(): open safely, check file length and type; HEAD skips body.
- Small file: try cache, else read exact size and file_info again before inserting into cache. Copy cache hit into caller's stack buffer before unlock.
- Large file: send header; repeatedly read up to 16384 bytes and send exactly that chunk; stop at original file length.
- Close file in every path. Once response begins, a mid-transfer failure cannot be turned into a second HTTP response; client detects missing bytes via Content-Length.
- serve_client(): read request, count it, normalize target, route reserved __status or static file, issue errors and log. Worker closes client.

### src/thread_pool.c
- Fixed circular array: first is head index, count is occupied slots. Tail insertion at (first + count) % QUEUE_CAP; modulo wraps.
- A mutex makes modifications to count and indices exclusive. Condition variable sleeps workers when queue empty; it avoids busy waiting.
- pthread_cond_wait atomically unlocks while waiting and relocks before returning. A while loop rechecks condition even on a spurious wakeup.
- Worker removes FD under lock, unlocks before network I/O, then handles and closes FD.
- pool_start(): allocate thread IDs and create threads; rollback joins already-created workers if creation fails.
- pool_submit(): enqueue under lock and signal one waiting thread; full queue reports overload.
- pool_stop(): set stopping, close pending FDs, broadcast to wake idle workers, join active workers, free thread array.

### src/cache.c
- Entry contains path key, fstat metadata, allocated data, doubly linked recency pointers and hash collision chain.
- hash(): unsigned rolling hash (wraparound is defined); bucket selection using modulo. Chaining handles collisions; strcmp verifies exact key.
- same_file(): compare device, inode, size, modification and change times (nanosecond precision). Prevent serving old bytes after common file changes.
- find(): traverse only the selected chain.
- unlink_list()/push_front(): update both neighbors and front/back, including singleton or empty list.
- remove_entry(): pointer-to-pointer traversal finds the chain link pointing to the entry, removes from hash table and list, frees all allocations.
- cache_get(): under mutex, metadata match -> copy bytes, move to front, increment hits. Stale entry -> delete, count miss.
- cache_put(): reject oversized entries/zero capacity, allocate entry/key/data, copy; on allocation failure safely abandon caching. Under mutex remove same key if present; if full remove back (least recent); insert in bucket and at front.
- cache_stats(): return consistent counters under lock; cache_destroy() runs after all workers join.
- Average lookup is O(1) with a well-distributed hash; worst case O(n). List recency updates are O(1). Copying a file is O(file size). Maximum configured cached payload is 256 × 64 KiB = 16 MiB plus metadata and temporary worker buffers.

## Likely discussion questions

1. **Why TCP instead of UDP?** HTTP/1.x here requires ordered reliable byte delivery; TCP gives a stream and retransmission.
2. **Why read in a loop?** One recv may yield a partial request, even on localhost.
3. **Why Content-Length?** It tells clients how many body bytes to expect; HEAD reports GET length but omits the body.
4. **What does 404 vs 403 mean?** Missing resource versus refused access or unsafe path.
5. **Why not concatenate root and URL?** Traversal and symlinks may escape the directory. Linux anchors lookups with openat + O_NOFOLLOW; Windows rejects reparse points and checks the final canonical path.
6. **What is a race condition?** Behavior depending on timing of concurrent events, e.g., two workers writing the same queue count. Mutexes serialize shared mutations.
7. **Why fixed workers instead of one thread per client?** Bound worker resource use and avoid repeated creation; the bounded queue limits pending connections.
8. **What if every worker is busy?** Requests wait in FIFO; at capacity additional accepts return 503.
9. **How does LRU differ from FIFO?** LRU promotes a hit; FIFO retains insertion order. For A,B,A,C with two slots, LRU evicts B, FIFO evicts A.
10. **Why not use only a linked list?** Finding an arbitrary file would take linear search; hash table helps locate entry directly.
11. **Can the mutex protect against stale content?** It protects cache data structures; metadata validation handles common external edits. It cannot guarantee a coherent snapshot during concurrent file writes.
12. **What if a client disconnects?** send_all reports failure; Linux MSG_NOSIGNAL stops SIGPIPE from ending the process; Windows returns Winsock errors; worker closes descriptors.
13. **How are memory leaks prevented?** Free allocated cache data/keys/entries on eviction and shutdown, free worker array after joining, close each descriptor. Run leak checking on a normal machine.
14. **Why stream large files?** Bound memory use and avoid allocating/reading the full file into memory.
15. **What happened in the benchmark?** Throughput varied by configuration; localhost curl process startup and OS page cache mask gains. Do not claim caching always speeds up requests.
16. **How can an HTTP server be improved?** Absolute request deadlines, event-driven epoll, TLS, connection reuse, range requests and stronger cache validation.
17. **Why no GUI bonus?** GUI is the required way of demonstrating actual server operations; the algorithms are the proposed systems-level bonus.

## Live demonstration order (4–6 minutes)
1. Show source and build script. Run the unit and integration tests (see README); explain one parser case and one traversal case.
2. Run build\httpserver.exe on Windows or ./build/httpserver on Linux and visit http://localhost:8080/.
3. Open text, SVG and JSON cards. Inspect HTTP Network details.
4. Show missing/unsafe requests and verify status via curl -i --path-as-is.
5. Refresh sample.txt several times, then visit /__status and explain hits/misses.
6. For eviction, restart with capacity 2; request three distinct small files; inspect counters. Browser may request CSS too, so use curl for deterministic demonstration.
7. Run make benchmark after stopping the demo; compare all four configurations.
8. Stop with Ctrl+C and explain the cleanup order.

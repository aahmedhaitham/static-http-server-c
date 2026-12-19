# Optional bonus: Least Recently Used (LRU) cache

The server still handles one connection at a time using C and Winsock. LRU is the only new algorithm. No worker pool is used. The browser and HTTP status codes are unchanged.

## How it works

Before looking in the cache, the server opens and validates the requested file using its existing security checks. A valid GET request for a file up to 64 KiB checks a hash table keyed by the normalized path. File identity, size and timestamps are compared using the open file handle. A matching entry is a hit: return its bytes from memory and move it to the front of the recency list. A missing entry is a miss: read the file, save its bytes if the metadata is unchanged, and send the response. A changed entry is invalidated. A missing or forbidden file is never served from the cache. HEAD sends metadata only and does not update recency. Larger files or unavailable metadata bypass the cache and use existing streaming.

`src/cache.c` uses eight hash buckets (FNV-1a hashing and collision chains) and a doubly linked list. The front is most recently used; the back is least recently used. Four fixed entries store up to 256 KiB total file data plus metadata. There is no heap allocation. Moving an entry or unlinking it from the recency list is O(1); hash lookup is expected O(1) for a fixed number of entries, with collisions handled by traversal. Finding a free slot scans four entries. The cache is in-memory only and is empty when the process starts.

File freshness is checked on each request; the Windows signature includes volume, file ID, length, creation time, last write and change time. Filesystem timestamps are not cryptographic content verification: unusual filesystems, deliberate metadata manipulation, or concurrent edits can limit freshness guarantees. This is a local teaching server, not a production HTTP cache. OS file caching and validation costs mean an LRU hit does not necessarily improve latency; no speedup is claimed without a benchmark.

## Windows demonstration

Stop the existing server, rebuild with `build-windows.bat`, then run `build\httpserver.exe` and open `http://localhost:8080/`. Click Text file twice. The terminal shows `[GET] 200 OK | sample.txt | ready: ... ms` then `[cache] HIT sample.txt | ready: ... ms` (if the file is not already cached). The browser response stays the same. Edit and save the file in VS Code; the next GET should log INVALIDATE and a timed file read, and return the new contents. For a deterministic eviction demonstration, use the integration tests: fill the cache with A, B, C, D, hit A, then request E; B is evicted, not A. Request B again to see another timed file read (a cache miss). The browser does not need to expose a special cache endpoint.

## Testing

```powershell
.\build-windows.bat
.\build\unit.exe
powershell -NoProfile -ExecutionPolicy Bypass -File tests\windows-test.ps1
```

The C unit tests exercise lookup, collision handling, binary data, recency-based eviction, invalidation, empty files, size limits and reset. The integration tests verify actual HTTP bodies and cache logs, large-file bypass, HEAD behavior, file modifications and deletion. Existing security and HTTP tests must still pass. Windows verification must be performed on the updated build; earlier Windows results apply only to the base server.

## Discussion questions

- Why LRU rather than FIFO? LRU updates recency on each hit; FIFO would evict the first inserted item regardless of subsequent use.
- Why use a hash table and linked list? Lookup by path is fast; list updates avoid shifting array elements, and the tail identifies the eviction candidate.
- Why open the file even on a hit? Security checks and freshness validation must not be bypassed by cached bytes.
- Why cap the file size and entry count? The server has a predictable memory budget; large files are streamed in chunks.
- Does LRU guarantee faster responses? No. It avoids reading file contents again, but the OS already caches files and metadata checks still cost time.
- What is different from browser caching? This is a server-side memory cache. HTTP responses still request no browser storage via Cache-Control: no-store.

Course reference: Project 54 in the Systems Programming Project Catalog describes a hash table and linked-list LRU cache. This is an extension of Project 83, not a second standalone project.

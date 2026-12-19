#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")/.."
tmp=$(mktemp -d)
pid=""
cleanup() { if [[ -n "$pid" ]]; then kill "$pid" 2>/dev/null || true; wait "$pid" || true; fi; rm -rf "$tmp"; }
trap cleanup EXIT
root="$tmp/www"
cp -r www "$root"
mkdir "$root/nested"
printf 'nested content' > "$root/nested/a b.txt"
printf 'outside root' > "$tmp/secret.txt"
ln -s "$tmp/secret.txt" "$root/leak.txt"
ln -s "$tmp" "$root/outside"
mkfifo "$root/pipe"
touch "$root/empty.txt"
dd if=/dev/urandom of="$root/large.bin" bs=1024 count=200 status=none
port=${TEST_PORT:-$((20000 + RANDOM % 20000))}
base="http://127.0.0.1:$port"
./build/httpserver "$port" "$root" >"$tmp/server.log" 2>&1 &
pid=$!
for i in {1..50}; do
    if grep -q Listening "$tmp/server.log"; then break; fi
    if ! kill -0 "$pid" 2>/dev/null; then cat "$tmp/server.log"; exit 1; fi
    sleep .1
done
grep -q Listening "$tmp/server.log"
request() { curl --noproxy '*' -sS --max-time 8 "$@"; }
status() {
    local expected=$1 label=$2; shift 2
    local actual
    actual=$(request -o /dev/null -w '%{http_code}' "$@")
    [[ "$actual" == "$expected" ]] || { echo "FAIL: $label: expected $expected, got $actual"; exit 1; }
    echo "PASS: $label ($actual)"
}
status 200 index "$base/"
request "$base/sample.txt" | cmp - "$root/sample.txt"
echo 'PASS: exact text response'
request "$base/sample.svg" | cmp - "$root/sample.svg"
echo 'PASS: exact SVG response'
request "$base/large.bin" | cmp - "$root/large.bin"
echo 'PASS: large binary streaming (204800 bytes)'
status 200 empty "$base/empty.txt"
[[ $(request "$base/empty.txt" | wc -c) == 0 ]]
request "$base/nested/a%20b.txt?foo=bar" | cmp - "$root/nested/a b.txt"
echo 'PASS: encoded filename and query'
status 404 missing "$base/missing.txt"
status 403 traversal --path-as-is "$base/../secret.txt"
status 403 encoded-traversal --path-as-is "$base/%2e%2e%2fsecret.txt"
status 403 double-encoding --path-as-is "$base/%252e%252e/secret.txt"
status 403 symlink "$base/leak.txt"
status 403 symlink-directory "$base/outside/secret.txt"
status 403 fifo "$base/pipe"
status 403 directory "$base/nested"
status 400 malformed-escape "$base/bad%2"
status 405 unsupported-method -X POST "$base/"
status 400 missing-host -H 'Host:' "$base/"
request -I "$base/sample.svg" > "$tmp/headers"
grep -qi '^Content-Type: image/svg+xml' "$tmp/headers"
grep -qi "^Content-Length: $(wc -c < "$root/sample.svg")" "$tmp/headers"
echo 'PASS: HEAD response metadata'
request -I "$base/missing.txt" | grep -q '404 Not Found'
echo 'PASS: HEAD missing file'
grep -Fxq '[HEAD] 404 Not Found' "$tmp/server.log"
grep -Fxq '[GET] 200 OK' "$tmp/server.log"
echo 'PASS: request method logging'
long=$(printf 'x%.0s' {1..1100})
status 414 long-uri "$base/$long"
long=$(printf 'x%.0s' {1..8500})
status 431 oversized-header -H "X-Test: $long" "$base/"
printf 'before' > "$root/change.txt"
request "$base/change.txt" | grep -q before
printf 'after!' > "$root/change.txt"
request "$base/change.txt" | grep -q after!
echo 'PASS: updated file contents served'
# Four small files fill the cache; a hit makes A recent, so B is evicted.
for name in a b c d e; do printf 'cache-%s' "$name" > "$root/lru-$name.txt"; done
for name in a b c d; do request "$base/lru-$name.txt" | cmp - "$root/lru-$name.txt"; done
request "$base/lru-a.txt" | cmp - "$root/lru-a.txt"
request -I "$base/lru-b.txt" >/dev/null
request "$base/lru-e.txt" | cmp - "$root/lru-e.txt"
request "$base/lru-b.txt" | cmp - "$root/lru-b.txt"
grep -Eq '^\[cache\] HIT lru-a\.txt \| ready: [0-9]+\.[0-9]{3} ms$' "$tmp/server.log"
grep -Eq '^\[GET\] 200 OK \| lru-a\.txt \| ready: [0-9]+\.[0-9]{3} ms$' "$tmp/server.log"
if grep -Fq '[cache] MISS ' "$tmp/server.log"; then echo "FAIL: unexpected MISS label"; exit 1; fi
grep -Fxq '[cache] EVICT lru-b.txt' "$tmp/server.log"
[[ $(grep -Ec '^\[GET\] 200 OK \| lru-b\.txt \| ready: [0-9]+\.[0-9]{3} ms$' "$tmp/server.log") == 2 ]]
grep -Fxq '[cache] BYPASS large.bin' "$tmp/server.log"
echo 'PASS: real LRU hit, least-recently-used eviction, HEAD and large-file bypass'
printf 'old!' > "$root/lru-change.txt"
request "$base/lru-change.txt" | grep -qx 'old!'
printf 'new!' > "$root/lru-change.txt"
request "$base/lru-change.txt" | grep -qx 'new!'
grep -Fxq '[cache] INVALIDATE lru-change.txt' "$tmp/server.log"
rm "$root/lru-change.txt"
status 404 cache-deletion "$base/lru-change.txt"
echo 'PASS: same-size file modification and deletion invalidate cached data'
kill -TERM "$pid"; wait "$pid"; pid=""
grep -q 'Server stopped.' "$tmp/server.log"
echo 'PASS: graceful process shutdown'
echo 'All integration checks passed.'

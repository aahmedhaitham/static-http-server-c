#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")/.."
tmp=$(mktemp -d); pid=""
cleanup() { if [[ -n "$pid" ]]; then kill "$pid" 2>/dev/null || true; wait "$pid" || true; fi; rm -rf "$tmp"; }
trap cleanup EXIT
cp -r www "$tmp/root"
dd if=/dev/urandom of="$tmp/root/bench.bin" bs=1024 count=32 status=none
port=${BENCH_PORT:-$((20000 + RANDOM % 20000))}
base="http://127.0.0.1:$port"
export base
echo 'Configuration,requests,elapsed_ms,requests_per_second'
for workers in 1 4; do
  for cache in 0 16; do
    ./build/httpserver "$port" "$tmp/root" "$workers" "$cache" > "$tmp/server.log" 2>&1 &
    pid=$!
    for i in {1..50}; do
      if grep -q Listening "$tmp/server.log"; then break; fi
      if ! kill -0 "$pid" 2>/dev/null; then cat "$tmp/server.log" >&2; exit 1; fi
      sleep .1
    done
    grep -q Listening "$tmp/server.log"
    curl --noproxy '*' -fsS --max-time 8 "$base/bench.bin" -o /dev/null
    start=$(date +%s%N)
    seq 1 400 | xargs -P 8 -I '{}' sh -c 'curl --noproxy "*" -fsS --max-time 8 "$base/bench.bin" -o /dev/null'
    end=$(date +%s%N)
    ms=$(( (end - start) / 1000000 )); [[ $ms -gt 0 ]]
    awk -v w="$workers" -v c="$cache" -v ms="$ms" 'BEGIN {printf "workers=%d cache=%d,400,%d,%.1f\n",w,c,ms,400000/ms}'
    kill -TERM "$pid"; wait "$pid"; pid=""
  done
done

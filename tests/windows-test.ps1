$ErrorActionPreference = 'Stop'
$curl = Join-Path $env:SystemRoot 'System32\curl.exe'
if (-not (Test-Path $curl)) { throw 'Windows native curl.exe is required' }
$project = Split-Path -Parent $PSScriptRoot
Set-Location $project
$root = Join-Path ([IO.Path]::GetTempPath()) ("http83-" + [guid]::NewGuid())
New-Item -ItemType Directory $root | Out-Null
$proc = $null
function Assert($condition, $message) {
    if (-not $condition) { throw "FAIL: $message" }
    Write-Host "PASS: $message"
}
try {
    Copy-Item www\* $root -Recurse
    New-Item -ItemType Directory (Join-Path $root 'nested') | Out-Null
    [IO.File]::WriteAllText((Join-Path $root 'nested\a b.txt'),'nested content')
    [IO.File]::WriteAllBytes((Join-Path $root 'empty.txt'),[byte[]]@())
    $data = New-Object byte[] 204800
    (New-Object Random).NextBytes($data)
    [IO.File]::WriteAllBytes((Join-Path $root 'large.bin'),$data)
    $port = Get-Random -Minimum 20000 -Maximum 40000
    $base = "http://127.0.0.1:$port"
    $log = Join-Path $root 'server.log'
    $errlog = Join-Path $root 'errors.log'
    $proc = Start-Process -FilePath (Join-Path $project 'build\httpserver.exe') -ArgumentList @($port, ('"' + $root + '"')) -RedirectStandardOutput $log -RedirectStandardError $errlog -PassThru -WindowStyle Hidden
    for ($i=0; $i -lt 50; $i++) {
        if ($proc.HasExited) { throw (Get-Content $errlog -Raw) }
        if ((Test-Path $log) -and (Get-Content $log -Raw) -match 'Listening') { break }
        Start-Sleep -Milliseconds 100
    }
    Assert ((Get-Content $log -Raw) -match 'Listening') 'server started'
    function Status($expected,$path,$label,[string[]]$extra=@()) {
        $code = & $curl --noproxy 127.0.0.1 -sS --max-time 8 -o NUL -w '%{http_code}' @extra "$base$path"
        if ($LASTEXITCODE -ne 0) { throw "curl failed: $label" }
        Assert ($code -eq "$expected") "$label ($code)"
    }
    Status 200 '/' 'index'
    $out = Join-Path $root 'download.tmp'
    & $curl --noproxy 127.0.0.1 -fsS "$base/sample.txt" -o $out
    Assert ((Get-FileHash $out).Hash -eq (Get-FileHash (Join-Path $root 'sample.txt')).Hash) 'exact text response'
    & $curl --noproxy 127.0.0.1 -fsS "$base/large.bin" -o $out
    Assert ((Get-FileHash $out).Hash -eq (Get-FileHash (Join-Path $root 'large.bin')).Hash) 'exact large binary response'
    Status 200 '/empty.txt' 'empty file'
    Status 200 '/nested/a%20b.txt?q=1' 'encoded filename and query'
    Status 404 '/missing.txt' 'missing file'
    Status 403 '/../secret.txt' 'traversal' @('--path-as-is')
    Status 403 '/%2e%2e%2fsecret.txt' 'encoded traversal' @('--path-as-is')
    Status 403 '/%252e%252e/secret.txt' 'double encoding'
    Status 403 '/sample.txt:stream' 'alternate data stream'
    Status 403 '/NUL.txt' 'DOS device name'
    Status 403 '/nested' 'directory'
    Status 405 '/' 'unsupported method' @('-X','POST')
    Status 400 '/' 'missing host' @('-H','Host:')
    $head = & $curl --noproxy 127.0.0.1 -fsSI "$base/sample.svg"
    Assert (($head -join "`n") -match 'Content-Type: image/svg\+xml') 'HEAD MIME'
    $changed = Join-Path $root 'change.txt'
    [IO.File]::WriteAllText($changed,'before')
    Assert ((& $curl --noproxy 127.0.0.1 -fsS "$base/change.txt") -eq 'before') 'initial file read'
    [IO.File]::WriteAllText($changed,'after!')
    Assert ((& $curl --noproxy 127.0.0.1 -fsS "$base/change.txt") -eq 'after!') 'updated file contents'
    foreach ($name in @('a','b','c','d','e')) {
        [IO.File]::WriteAllText((Join-Path $root "lru-$name.txt"), "cache-$name")
    }
    foreach ($name in @('a','b','c','d','a')) {
        Assert ((& $curl --noproxy 127.0.0.1 -fsS "$base/lru-$name.txt") -eq "cache-$name") "LRU body $name"
    }
    & $curl --noproxy 127.0.0.1 -fsSI "$base/lru-b.txt" | Out-Null
    if ($LASTEXITCODE -ne 0) { throw 'HEAD failed' }
    Assert ((& $curl --noproxy 127.0.0.1 -fsS "$base/lru-e.txt") -eq 'cache-e') 'fifth cache file'
    Assert ((& $curl --noproxy 127.0.0.1 -fsS "$base/lru-b.txt") -eq 'cache-b') 'evicted file served again'
    $cacheLog = Get-Content $errlog
    Assert (@($cacheLog | Where-Object { $_ -cmatch '^\[cache\] HIT lru-a\.txt \| ready: [0-9]+\.[0-9]{3} ms$' }).Count -eq 1) 'cache hit'
    Assert (@($cacheLog | Where-Object { $_ -cmatch '^\[GET\] 200 OK \| lru-a\.txt \| ready: [0-9]+\.[0-9]{3} ms$' }).Count -eq 1) 'first file read shows timing'
    Assert (@($cacheLog | Where-Object { $_.StartsWith('[cache] MISS ') }).Count -eq 0) 'no MISS label'
    Assert ($cacheLog -contains '[cache] EVICT lru-b.txt') 'least recently used eviction'
    Assert (@($cacheLog | Where-Object { $_ -cmatch '^\[GET\] 200 OK \| lru-b\.txt \| ready: [0-9]+\.[0-9]{3} ms$' }).Count -eq 2) 'evicted file is a cache miss'
    Assert ($cacheLog -contains '[cache] BYPASS large.bin') 'large files bypass cache'
    $sameSize = Join-Path $root 'lru-change.txt'
    [IO.File]::WriteAllText($sameSize, 'old!')
    Assert ((& $curl --noproxy 127.0.0.1 -fsS "$base/lru-change.txt") -eq 'old!') 'initial cached contents'
    [IO.File]::WriteAllText($sameSize, 'new!')
    # Explicit timestamp change also works on filesystems with coarse timestamps.
    [IO.File]::SetLastWriteTimeUtc($sameSize, [DateTime]::UtcNow.AddSeconds(5))
    Assert ((& $curl --noproxy 127.0.0.1 -fsS "$base/lru-change.txt") -eq 'new!') 'same-size file modification'
    Assert ((Get-Content $errlog) -contains '[cache] INVALIDATE lru-change.txt') 'stale cache invalidation'
    Remove-Item -LiteralPath $sameSize
    Status 404 '/lru-change.txt' 'deleted cached file'
    Write-Host 'All Windows integration checks passed.'
} finally {
    if ($proc -and -not $proc.HasExited) { Stop-Process -Id $proc.Id -Force; $proc.WaitForExit() }
    Remove-Item $root -Recurse -Force
}

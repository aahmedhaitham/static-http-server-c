$ErrorActionPreference = 'Stop'
$project = Split-Path -Parent $PSScriptRoot
Set-Location $project
Add-Type -AssemblyName System.Net.Http
$root = Join-Path ([IO.Path]::GetTempPath()) ("http83-bench-" + [guid]::NewGuid())
New-Item -ItemType Directory $root | Out-Null
$data = New-Object byte[] 32768
(New-Object Random).NextBytes($data)
[IO.File]::WriteAllBytes((Join-Path $root 'bench.bin'),$data)
Write-Output 'Configuration,requests,elapsed_ms,requests_per_second'
try {
    foreach ($workers in @(1,4)) {
        foreach ($cache in @(0,16)) {
            $port = Get-Random -Minimum 20000 -Maximum 40000
            $base = "http://127.0.0.1:$port"
            $log = Join-Path $root 'server.log'
            $errlog = Join-Path $root 'errors.log'
            $proc = Start-Process -FilePath (Join-Path $project 'build\httpserver.exe') -ArgumentList @($port, ('"' + $root + '"'), $workers, $cache) -RedirectStandardOutput $log -RedirectStandardError $errlog -PassThru -WindowStyle Hidden
            $client = New-Object System.Net.Http.HttpClient
            try {
                for ($i=0; $i -lt 50; $i++) {
                    if ($proc.HasExited) { throw (Get-Content $errlog -Raw) }
                    if ((Test-Path $log) -and (Get-Content $log -Raw) -match 'Listening') { break }
                    Start-Sleep -Milliseconds 100
                }
                $warm = $client.GetByteArrayAsync("$base/bench.bin").GetAwaiter().GetResult()
                if ($warm.Length -ne 32768) { throw 'Warmup length mismatch' }
                $clock = [Diagnostics.Stopwatch]::StartNew()
                for ($group=0; $group -lt 50; $group++) {
                    $tasks = @(1..8 | ForEach-Object { $client.GetByteArrayAsync("$base/bench.bin") })
                    foreach ($t in $tasks) {
                        if ($t.GetAwaiter().GetResult().Length -ne 32768) { throw 'Response length mismatch' }
                    }
                }
                $clock.Stop()
                $ms=$clock.Elapsed.TotalMilliseconds
                Write-Output ("workers={0} cache={1},400,{2:F0},{3:F1}" -f $workers,$cache,$ms,(400000/$ms))
            } finally {
                $client.Dispose()
                if (-not $proc.HasExited) { Stop-Process -Id $proc.Id -Force; $proc.WaitForExit() }
            }
        }
    }
} finally { Remove-Item $root -Recurse -Force }

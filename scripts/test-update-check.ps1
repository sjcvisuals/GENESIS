# Runs genesis_update_check_smoke against local feeds covering every way a check can end:
# up to date, update found, feed error, and cancelled mid-check.
#
#   .\scripts\test-update-check.ps1 -Exe build\Release\genesis_update_check_smoke.exe

param(
    [Parameter(Mandatory = $true)][string]$Exe,
    [int]$Port = 8766
)

$ErrorActionPreference = "Stop"
$Exe = (Resolve-Path $Exe).Path
$env:GENESIS_UPDATE_FEED = $null

$server = Start-Job -ArgumentList $Port -ScriptBlock {
    param($Port)
    $listener = [System.Net.HttpListener]::new()
    $listener.Prefixes.Add("http://127.0.0.1:$Port/")
    $listener.Start()
    $held = @()
    while ($true) {
        $ctx = $listener.GetContext()
        $path = $ctx.Request.Url.AbsolutePath
        if ($path -eq "/hang.xml") {
            # Never answered: keeps the check in flight until it is cancelled.
            $held += $ctx
            continue
        }
        if ($path -eq "/missing.xml") {
            $ctx.Response.StatusCode = 404
            $ctx.Response.Close()
            continue
        }
        $version = if ($path -eq "/newer.xml") { "999.0.0" } else { "0.0.1" }
        $xml = @"
<?xml version="1.0" encoding="utf-8"?>
<rss version="2.0" xmlns:sparkle="http://www.andymatuschak.org/xml-namespaces/sparkle">
  <channel><title>GENESIS</title>
    <item><title>$version</title>
      <enclosure url="http://127.0.0.1:$Port/Setup.exe" sparkle:version="$version" length="1" type="application/octet-stream"/>
    </item>
  </channel>
</rss>
"@
        $bytes = [System.Text.Encoding]::UTF8.GetBytes($xml)
        $ctx.Response.ContentType = "application/xml"
        $ctx.Response.OutputStream.Write($bytes, 0, $bytes.Length)
        $ctx.Response.Close()
    }
}

try {
    $ready = $false
    foreach ($i in 1..50) {
        try {
            Invoke-WebRequest "http://127.0.0.1:$Port/current.xml" -UseBasicParsing | Out-Null
            $ready = $true
            break
        } catch { Start-Sleep -Milliseconds 200 }
    }
    if (-not $ready) {
        Receive-Job $server
        throw "Local update feed did not start"
    }

    $cases = @(
        @{ Name = "up to date"; Feed = "current.xml"; Outcome = "up to date" },
        @{ Name = "update found"; Feed = "newer.xml"; Outcome = "update found" },
        @{ Name = "feed error"; Feed = "missing.xml"; Outcome = "error" },
        @{ Name = "cancelled"; Feed = "hang.xml"; Outcome = "dismissed"; Extra = @("--dismiss") }
    )
    $failed = @()
    foreach ($case in $cases) {
        Write-Host "== $($case.Name)"
        $smokeArgs = @("http://127.0.0.1:$Port/$($case.Feed)") + @($case.Extra | Where-Object { $_ })
        $output = & $Exe @smokeArgs 2>&1 | Out-String
        $code = $LASTEXITCODE
        Write-Host $output
        if ($code -ne 0 -or $output -notmatch "Update check ended: $($case.Outcome)") {
            $failed += $case.Name
        }
    }
    if ($failed) { throw "Update check smoke failed: $($failed -join ', ')" }
    Write-Host "All update check outcomes close the in-app panel."
} finally {
    Stop-Job $server -ErrorAction SilentlyContinue
    Remove-Job $server -Force -ErrorAction SilentlyContinue
}

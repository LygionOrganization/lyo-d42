$ErrorActionPreference = 'Stop'
$report = Join-Path ([System.IO.Path]::GetTempPath()) ('lyo-d42-verify-' + [guid]::NewGuid().ToString('N') + '.json')
try {
    $exe = Join-Path $PSScriptRoot 'Lyo-D42-Download-Tool.exe'
    $process = Start-Process -FilePath $exe -ArgumentList @('--verify', '--report', ('"' + $report + '"')) -WindowStyle Hidden -Wait -PassThru
    if (!(Test-Path -LiteralPath $report)) { throw 'Verification produced no report' }
    $result = Get-Content -LiteralPath $report -Raw | ConvertFrom-Json
    if ($process.ExitCode -ne 0 -or !$result.ok) { throw ('Verification failed: ' + $result.error) }
    Write-Output ('PASS: Lyo-D42 ' + $result.version + ', ' + $result.files + ' files. No hardware accessed.')
} finally {
    if (Test-Path -LiteralPath $report) { Remove-Item -LiteralPath $report }
}

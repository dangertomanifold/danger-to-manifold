# Parts, prices, dealers and wheels for the installed GT4 cars. The launcher runs it after a conversion, and after an update that
# brings a new finish-gt4-data.version. Exit code 0: done. It can be run again at any time and never touches the saves.
param(
    [Parameter(Mandatory)][string]$Runtime,
    [Parameter(Mandatory)][string]$ToolsRoot,
    [string]$Iso,
    [string]$Gt2,
    [string]$Python
)
$ErrorActionPreference = 'Stop'
. (Join-Path $PSScriptRoot 'windows-prerequisites.ps1')
try {
    $repo = Split-Path $PSScriptRoot -Parent
    $tool = @('tools', 'native/tools', '.', 'build') | ForEach-Object { Join-Path (Join-Path $repo $_) 'gt4specdbexport.exe' } |
        Where-Object { Test-Path -LiteralPath $_ } | Select-Object -First 1
    if (!$tool) { throw 'gt4specdbexport.exe is missing.' }
    New-Item -ItemType Directory -Force -Path $ToolsRoot | Out-Null
    $Python = Get-Gt2Python -Python $Python -ToolsRoot $ToolsRoot
    $env:PYTHONNOUSERSITE = '1'
    $env:PYTHONUTF8 = '1'
    $list = @((Join-Path $PSScriptRoot 'finish_gt4_data.py'), '--runtime', $Runtime, '--tool', $tool)
    if ($Iso) { $list += @('--iso', $Iso) }
    $ErrorActionPreference = 'Continue'
    & $Python -E -s @list 2>&1 | ForEach-Object { Write-Host $_ }
    exit $LASTEXITCODE
} catch {
    Write-Host "finish-gt4-data: $_"
    exit 1
}

param(
    [Parameter(Mandatory=$true)][string]$GameBin,
    [switch]$StrictAllsolid
)
$ErrorActionPreference = 'Stop'
$expected = [ordered]@{
    'vphysics.dll' = 'fb67731de574e015cfcbd5c2544098f4a2305695bbcd3c529356bc22890323bf'
    'engine.dll' = '677bbdc3430879a3c2bf25bd3a181791f2286e540260c946425746456cd3ce2f'
}
# Reject an unknown build BEFORE compiling or loading any game module.
foreach ($name in $expected.Keys) {
    $actual = (Get-FileHash -LiteralPath (Join-Path $GameBin $name) -Algorithm SHA256).Hash.ToLowerInvariant()
    if ($actual -ne $expected[$name]) {
        Write-Output "identity-rejected $name actual=$actual expected=$($expected[$name]); no module loaded"
        exit 10
    }
    Write-Output "identity-accepted $name sha256=$actual"
}
$repo = (Resolve-Path -LiteralPath (Join-Path $PSScriptRoot '../../../..')).Path
Push-Location -LiteralPath $repo
try {
    & (Join-Path $PSScriptRoot 'build-c02-query-probe.cmd')
    if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }
    $probe = Join-Path $repo '.superpowers/sdd/2026-10-10-portal-official-mechanism-rebuild.zh-CN/collision_query_probe.exe'
    foreach ($path in @($probe,(Join-Path $PSScriptRoot 'collision_query_probe.cpp'),(Join-Path $PSScriptRoot 'collision_query_oracle.h'))) {
        Write-Output "artifact-sha256 $((Get-FileHash -LiteralPath $path -Algorithm SHA256).Hash.ToLowerInvariant()) $path"
    }
    if ($StrictAllsolid) { & $probe $GameBin '--strict-allsolid' }
    else { & $probe $GameBin }
    $nativeExit = $LASTEXITCODE
    Write-Output "native-exit=$nativeExit strictAllsolid=$StrictAllsolid"
    exit $nativeExit
} finally { Pop-Location }

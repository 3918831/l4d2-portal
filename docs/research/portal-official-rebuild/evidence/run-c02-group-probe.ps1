param(
    [Parameter(Mandatory=$true)][string]$GameBin,
    [Parameter(Mandatory=$true)][ValidatePattern('^[a-z0-9-]+$')][string]$RunName,
    [string]$Python='C:\Python314\python.exe',
    [string]$InputBundle
)
$ErrorActionPreference='Stop'
$repo=(Resolve-Path -LiteralPath (Join-Path $PSScriptRoot '../../../..')).Path
$scratch=Join-Path $repo ".superpowers/sdd/2026-10-24-c02-official-groups.zh-CN/$RunName"
$out=Join-Path $PSScriptRoot "c02-groups-2026-10-24/$RunName"
if (Test-Path -LiteralPath $out) { throw 'Run directory already exists; use a new name to preserve evidence' }
$GameBin=(Resolve-Path -LiteralPath $GameBin).Path.TrimEnd('\')
$expected=[ordered]@{
    'engine.dll'='677bbdc3430879a3c2bf25bd3a181791f2286e540260c946425746456cd3ce2f'
    'vphysics.dll'='fb67731de574e015cfcbd5c2544098f4a2305695bbcd3c529356bc22890323bf'
    'tier0.dll'='b8455bc87953bccbcb83e84e6226412f73f4b570a00ae7d6a9eec0b1162dbae6'
    'vstdlib.dll'='c61c2bcf4f3d66187d5950ffb188221442799c6cc6a677c0f7e0ab71de759904'
}
$modules=@()
foreach ($name in $expected.Keys) {
    $path=Join-Path $GameBin $name
    $actual=(Get-FileHash -LiteralPath $path -Algorithm SHA256).Hash.ToLowerInvariant()
    if ($actual -ne $expected[$name]) { throw "identity rejected: $name; no module loaded" }
    $modules += [ordered]@{path=$path; sha256=$actual; executed=($name -ne 'engine.dll')}
}
New-Item -ItemType Directory -Force -Path $scratch,$out | Out-Null
$prepareArgs=@('prepare','--out',$scratch)
if ($InputBundle) { $prepareArgs += @('--input',(Resolve-Path -LiteralPath $InputBundle).Path) }
& $Python (Join-Path $repo 'tools/portal_group_experiment.py') @prepareArgs
if ($LASTEXITCODE -ne 0) { throw 'input preparation failed' }
Copy-Item -LiteralPath (Join-Path $scratch 'group-input.json') -Destination $out
& (Join-Path $PSScriptRoot 'build-c02-group-probe.cmd') $scratch *> (Join-Path $out 'build.log')
if ($LASTEXITCODE -ne 0) { throw "native build failed: see $out\build.log" }
$exe=Join-Path $scratch 'collision_group_probe.exe'
& $exe $GameBin (Join-Path $out 'native.jsonl') 1> (Join-Path $out 'native.stdout.txt') 2> (Join-Path $out 'native.stderr.txt')
$nativeExit=$LASTEXITCODE
$evaluationExit=$null
if ($nativeExit -eq 0) {
    & $Python (Join-Path $repo 'tools/portal_group_experiment.py') evaluate (Join-Path $out 'group-input.json') (Join-Path $out 'native.jsonl') --out (Join-Path $out 'result.json') *> (Join-Path $out 'evaluation.txt')
    $evaluationExit=$LASTEXITCODE
}
$paths=@($exe,(Join-Path $scratch 'group_inputs.h'),(Join-Path $out 'group-input.json'),
    (Join-Path $PSScriptRoot 'collision_group_probe.cpp'),(Join-Path $PSScriptRoot 'build-c02-group-probe.cmd'),$PSCommandPath,
    (Join-Path $repo 'tools/portal_group_geometry.py'),(Join-Path $repo 'tools/portal_group_experiment.py'),
    (Join-Path $repo 'tools/portal_trace_contract.py'),(Join-Path $repo 'tools/analyze_portal_query_comparison.py'),
    (Join-Path $repo 'src/Portal/PortalQueryComparisonPolicy.h'),(Join-Path $repo 'src/Portal/PortalBspQuery.h'),
    (Join-Path $repo 'Reference Code/portal-sdk-2013/src/game/shared/portal/PortalSimulation.cpp'),
    (Join-Path $repo 'Reference Code/portal-sdk-2013/src/game/shared/portal/portal_util_shared.cpp'),
    (Join-Path $repo 'Reference Code/portal-sdk-2013/src/game/shared/portal/portal_gamemovement.cpp'),
    (Join-Path $out 'native.jsonl'))
if (Test-Path -LiteralPath (Join-Path $out 'result.json')) { $paths += Join-Path $out 'result.json' }
$artifacts=@()
foreach ($path in $paths) { $artifacts += [ordered]@{path=$path; sha256=(Get-FileHash -LiteralPath $path -Algorithm SHA256).Hash.ToLowerInvariant()} }
[ordered]@{schema='c02-groups-receipt-1'; run=$RunName; utc=(Get-Date).ToUniversalTime().ToString('o'); modules=$modules; artifacts=$artifacts; nativeExit=$nativeExit; evaluationExit=$evaluationExit; gameAttached=$false} |
    ConvertTo-Json -Depth 6 | Set-Content -LiteralPath (Join-Path $out 'receipt.json') -Encoding utf8
Write-Output "nativeExit=$nativeExit evaluationExit=$evaluationExit evidence=$out"
if ($nativeExit -ne 0 -or $evaluationExit -ne 0) { throw 'experiment did not pass; evidence retained' }

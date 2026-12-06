param(
    [Parameter(Mandatory=$true)][string]$GameBin,
    [string]$Python = 'C:\Python314\python.exe'
)
$ErrorActionPreference = 'Stop'
$repo = (Resolve-Path -LiteralPath (Join-Path $PSScriptRoot '../../../..')).Path
$out = Join-Path $repo '.superpowers/sdd/2026-10-24-c02-offline-replay-and-contract.zh-CN/native'
$evidence = Join-Path $PSScriptRoot 'c02-offline-2026-10-24'
$GameBin = (Resolve-Path -LiteralPath $GameBin).Path.TrimEnd('\')
$expected = [ordered]@{
    'engine.dll' = '677bbdc3430879a3c2bf25bd3a181791f2286e540260c946425746456cd3ce2f'
    'vphysics.dll' = 'fb67731de574e015cfcbd5c2544098f4a2305695bbcd3c529356bc22890323bf'
    'tier0.dll' = 'b8455bc87953bccbcb83e84e6226412f73f4b570a00ae7d6a9eec0b1162dbae6'
    'vstdlib.dll' = 'c61c2bcf4f3d66187d5950ffb188221442799c6cc6a677c0f7e0ab71de759904'
}
$identity = @()
foreach ($name in $expected.Keys) {
    $path = Join-Path $GameBin $name
    $actual = (Get-FileHash -LiteralPath $path -Algorithm SHA256).Hash.ToLowerInvariant()
    if ($actual -ne $expected[$name]) { throw "identity-rejected $name; no module loaded" }
    $identity += [ordered]@{ path=$path; sha256=$actual; executed=($name -ne 'engine.dll') }
}
New-Item -ItemType Directory -Force -Path $out,$evidence | Out-Null
$captures = @(Get-ChildItem -LiteralPath (Join-Path $repo 'TestLog/官方原理复刻测试/C02/2') -Filter '*.c02.jsonl' | Sort-Object Name | ForEach-Object FullName)
& $Python (Join-Path $repo 'tools/portal_c02_replay.py') prepare @captures --out $out
if ($LASTEXITCODE -ne 0) { throw 'capture validation failed' }
& (Join-Path $PSScriptRoot 'build-c02-capture-replay.cmd') $out *> (Join-Path $out 'build.log')
if ($LASTEXITCODE -ne 0) { throw "native build failed; see $out\build.log" }
$exe = Join-Path $out 'collision_capture_replay.exe'
& $exe $GameBin (Join-Path $evidence 'native-replay.jsonl') 1> (Join-Path $evidence 'native-replay.stdout.txt') 2> (Join-Path $evidence 'native-replay.stderr.txt')
$nativeExit = $LASTEXITCODE
if ($nativeExit -ne 0) { throw "native replay failed: $nativeExit; incomplete output is not evidence of success" }
& $Python (Join-Path $repo 'tools/portal_c02_replay.py') compare (Join-Path $out 'replay-input.json') (Join-Path $evidence 'native-replay.jsonl') --out (Join-Path $evidence 'native-comparison.json')
if ($LASTEXITCODE -ne 0) { throw 'native output validation failed' }
$artifacts = @()
foreach ($path in @($exe,(Join-Path $out 'replay_inputs.h'),(Join-Path $out 'replay-input.json'),
    (Join-Path $PSScriptRoot 'collision_capture_replay.cpp'),(Join-Path $repo 'tools/portal_c02_replay.py'),
    (Join-Path $PSScriptRoot 'build-c02-capture-replay.cmd'),$PSCommandPath,
    (Join-Path $repo 'src/Portal/PortalQueryComparisonPolicy.h'),(Join-Path $repo 'src/Portal/PortalBspQuery.h'),
    (Join-Path $evidence 'native-replay.jsonl'),(Join-Path $evidence 'native-comparison.json'))) {
    $artifacts += [ordered]@{path=$path; sha256=(Get-FileHash -LiteralPath $path -Algorithm SHA256).Hash.ToLowerInvariant()}
}
[ordered]@{ schema='c02-native-receipt-1'; utc=(Get-Date).ToUniversalTime().ToString('o'); modules=$identity; artifacts=$artifacts; nativeExit=$nativeExit; gameAttached=$false } |
    ConvertTo-Json -Depth 6 | Set-Content -LiteralPath (Join-Path $evidence 'native-receipt.json') -Encoding utf8

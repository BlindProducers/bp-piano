# Run only on a fresh CI runner.
$ErrorActionPreference = 'Stop'
if ($env:GITHUB_ACTIONS -ne 'true') { throw 'Requires a disposable runner' }
$exe = (Get-Item "dist/BP-Piano-*-Windows-x64.exe").FullName
$bundle = "$env:LOCALAPPDATA\Programs\Common\VST3\BP Piano.vst3"
$factory = Join-Path ([Environment]::GetFolderPath('MyDocuments')) 'BLIND PRODUCERS PLUGINS\BP Piano\Factory'

function Install-Selection($selection) {
    $process = Start-Process $exe -Wait -PassThru -ArgumentList "/VERYSILENT /SUPPRESSMSGBOXES /NORESTART /COMPONENTS=$selection"
    if ($process.ExitCode) { throw "Install failed for $selection ($($process.ExitCode))" }
}

Install-Selection 'factory'
if (Test-Path $bundle) { throw 'Factory only installed VST3' }
foreach ($source in Get-ChildItem 'presets/*.bppreset') {
    $copy = Join-Path $factory $source.Name
    if ((Get-FileHash $copy).Hash -ne (Get-FileHash $source).Hash) { throw $copy }
}
Remove-Item $copy
Install-Selection 'vst3'
if (Test-Path $copy) { throw 'VST3 only installed factory presets' }
if (!(Test-Path "$bundle\Contents\Resources\NOTICE.txt")) { throw 'Missing notices' }
$reader = Get-Item "$bundle\Contents\x86_64-win\BP-Piano-Prism.dll" -ErrorAction Stop
if ((Get-FileHash $reader).Hash -ne (Get-FileHash 'build/_deps/bp_prism-src/dynamic/release/bin/prism.dll').Hash) {
    throw 'Prism DLL mismatch'
}
# Reinstall over one edited factory sound and a user sound with the same name.
$edited = Join-Path $factory 'Side B.bppreset'
$user = Join-Path (Split-Path $factory) 'User'
New-Item $user -ItemType Directory -Force | Out-Null
$custom = Join-Path $user 'Side B.bppreset'
Copy-Item (Join-Path $factory 'Concert Grand.bppreset') $edited -Force
Copy-Item $edited $custom
$expected = (Get-FileHash $edited).Hash
Install-Selection 'vst3,factory'
if ((Get-FileHash $edited).Hash -ne $expected -or (Get-FileHash $custom).Hash -ne $expected) {
    throw 'Reinstallation changed a custom preset'
}
if (!(Test-Path $copy)) { throw 'Reinstallation did not restore a missing factory preset' }
& build/bin/Release/validator.exe $bundle
if ($LASTEXITCODE) { throw 'VST3 validation failed' }

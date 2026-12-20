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
& build/bin/Release/validator.exe $bundle
if ($LASTEXITCODE) { throw 'VST3 validation failed' }

$ErrorActionPreference = 'Stop'
$first = Start-Process -FilePath "$PWD/build/process.exe" -ArgumentList A -WindowStyle Hidden -PassThru -RedirectStandardOutput "$PWD/build/a.log"
& ./build/process.exe B
$secondExit = $LASTEXITCODE
$first.WaitForExit()
Get-Content build/a.log
if ($first.ExitCode -or $secondExit) {throw 'Network test failed'}

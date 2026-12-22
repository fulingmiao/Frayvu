param(
  [Parameter(Mandatory=$true)][string]$Package,
  [Parameter(Mandatory=$true)][string]$Release,
  [Parameter(Mandatory=$true)][string]$Destination
)
$ErrorActionPreference='Stop'
$target=[IO.Path]::GetFullPath($Destination)
if(Test-Path -LiteralPath $target){throw "Choose a new extraction directory"}
[void][IO.Directory]::CreateDirectory($target)
$packageFile=(Resolve-Path -LiteralPath $Package).Path
$exe=(Resolve-Path -LiteralPath $Release).Path
$proc=Start-Process -FilePath "$env:WINDIR\System32\msiexec.exe" -ArgumentList @('/a', ('"'+$packageFile+'"'),'/qn','/norestart',('TARGETDIR="'+$target+'"'),'/L*v',('"'+$target+'\administrative.log"')) -WindowStyle Hidden -PassThru -Wait
if($proc.ExitCode -ne 0){throw "Administrative extraction failed $($proc.ExitCode)"}
$binary=@(Get-ChildItem -LiteralPath $target -Recurse -Filter '*.exe' -File)
$libs=@(Get-ChildItem -LiteralPath $target -Recurse -Filter '*.dll' -File)
if($binary.Count -ne 1 -or $libs.Count -ne 0 -or $binary[0].Name -ne 'WinkNyaLive.exe'){throw 'Unexpected installation files'}
if((Get-FileHash -LiteralPath $binary[0].FullName).Hash -ne (Get-FileHash -LiteralPath $exe).Hash){throw 'Release and MSI payload differ'}
"PASS   $($binary[0].Length) bytes   $($binary[0].Name)   no bundled DLLs"

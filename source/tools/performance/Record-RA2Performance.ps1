# Explicit, short, external performance capture. No injection, no game memory
# reads, no modification of global ETW sampling settings or another session.
[CmdletBinding()]
param(
 [Parameter(Mandatory=$true)][ValidateRange(1,2147483647)][int]$HostPid,
 [Parameter(Mandatory=$true)][ValidateRange(1,2147483647)][int]$GamePid,
 [ValidateSet('Faults','CPU')][string]$Mode='Faults',
 [ValidateRange(3,60)][int]$Seconds=10,
 [string]$OutputDirectory=(Join-Path (Get-Location) 'RA2Performance')
)
$ErrorActionPreference='Stop'
if($HostPid -eq $GamePid){throw 'Host and game must be separate processes.'}
$principal=New-Object Security.Principal.WindowsPrincipal([Security.Principal.WindowsIdentity]::GetCurrent())
if(-not $principal.IsInRole([Security.Principal.WindowsBuiltInRole]::Administrator)){throw 'Run this explicitly from an elevated PowerShell.'}
$hostProcess=Get-Process -Id $HostPid
$gameProcess=Get-Process -Id $GamePid
$wpr=(Get-Command wpr.exe -CommandType Application -ErrorAction Stop).Source
$profile=Join-Path $PSScriptRoot 'RA2Performance.wprp'
if(-not (Test-Path -LiteralPath $profile -PathType Leaf)){throw 'Missing WPR profile.'}
$instance='RA2Perf-'+[guid]::NewGuid().ToString('N')
$dir=Join-Path $OutputDirectory $instance
New-Item -ItemType Directory -Path $dir -ErrorAction Stop | Out-Null
$etl=Join-Path $dir 'RA2Performance.etl'
$metadata=[ordered]@{
 instance=$instance; mode=$Mode; seconds=$Seconds
 hostPid=$HostPid; hostName=$hostProcess.ProcessName
 gamePid=$GamePid; gameName=$gameProcess.ProcessName
 startUtc=[datetime]::UtcNow.ToString('o'); endUtc=$null; completed=$false
 hostStartUtc=$hostProcess.StartTime.ToUniversalTime().ToString('o')
 gameStartUtc=$gameProcess.StartTime.ToUniversalTime().ToString('o')
}
function Save-Metadata { $metadata | ConvertTo-Json | Set-Content -LiteralPath (Join-Path $dir 'capture.json') -Encoding UTF8 }
Save-Metadata
$owned=$false
try{
 Write-Warning 'ETW is system-wide; the trace may contain other processes, paths and stacks. Share only after review. Fault stacks can perturb performance.'
 & $wpr -start ($profile+'!RA2'+$Mode) -instancename $instance
 if($LASTEXITCODE -ne 0){throw "WPR start failed ($LASTEXITCODE); no other session will be stopped."}
 $owned=$true
 Start-Sleep -Seconds $Seconds
 & $wpr -status collectors -details -instancename $instance 2>&1 | Out-File -LiteralPath (Join-Path $dir 'status.txt')
 & $wpr -stop $etl -instancename $instance
 if($LASTEXITCODE -ne 0){throw "WPR stop failed ($LASTEXITCODE)."}
 $owned=$false
 $metadata.completed=$true
} finally {
 if($owned){
  # Only cancel the unique instance that this invocation successfully started.
  & $wpr -cancel -instancename $instance
 }
 $metadata.endUtc=[datetime]::UtcNow.ToString('o')
 Save-Metadata
}
Write-Output $dir

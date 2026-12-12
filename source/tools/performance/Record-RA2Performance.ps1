# Explicit, short, external performance capture. No injection, no game memory
# reads, no modification of global ETW sampling settings or another session.
[CmdletBinding()]
param(
 [Parameter(Mandatory=$true)][ValidateRange(0,2147483647)][int]$HostPid,
 [Parameter(Mandatory=$true)][ValidateRange(1,2147483647)][int]$GamePid,
 [ValidateSet('Faults','CPU','Allocations','Display')][string]$Mode='Faults',
 [ValidateSet('Unspecified','ToolboxOn','OverlayHidden','ToolboxOff')][string]$Scenario='Unspecified',
 [ValidateRange(0,30)][int]$LeadInSeconds=0,
 [ValidateRange(3,60)][int]$Seconds=10,
 [string]$OutputDirectory=(Join-Path (Get-Location) 'RA2Performance')
)
$ErrorActionPreference='Stop'
if($HostPid -eq $GamePid){throw 'Host and game must be separate processes.'}
if($HostPid -eq 0 -and $Mode -ne 'Display'){throw 'HostPid=0 is allowed only for Display baseline.'}
if($Scenario -eq 'ToolboxOff' -and $HostPid -ne 0){throw 'ToolboxOff requires HostPid=0.'}
if($HostPid -eq 0 -and $Scenario -in @('ToolboxOn','OverlayHidden')){throw 'This scenario requires a live Host PID.'}
$principal=New-Object Security.Principal.WindowsPrincipal([Security.Principal.WindowsIdentity]::GetCurrent())
if(-not $principal.IsInRole([Security.Principal.WindowsBuiltInRole]::Administrator)){throw 'Run this explicitly from an elevated PowerShell.'}
$hostProcess=$null
if($HostPid -gt 0){$hostProcess=Get-Process -Id $HostPid}
$gameProcess=Get-Process -Id $GamePid
$wpr=(Get-Command wpr.exe -CommandType Application -ErrorAction Stop | Select-Object -First 1).Source
$profile=Join-Path $PSScriptRoot 'RA2Performance.wprp'
if(-not (Test-Path -LiteralPath $profile -PathType Leaf)){throw 'Missing WPR profile.'}
$instance='RA2Perf-'+[guid]::NewGuid().ToString('N')
$dir=Join-Path $OutputDirectory $instance
New-Item -ItemType Directory -Path $dir -ErrorAction Stop | Out-Null
$etl=Join-Path $dir 'RA2Performance.etl'
$profiles=@($profile+'!RA2'+$Mode)
if($Mode -eq 'Display'){
 # Installed Windows profiles, not guessed provider keyword masks.
 $profiles=@(($profile+'!RA2CPU'),'GPU','DesktopComposition')
}
$hostStartUtc=$null;if($hostProcess){$hostStartUtc=$hostProcess.StartTime.ToUniversalTime().ToString('o')}
$metadata=[ordered]@{
 instance=$instance; mode=$Mode; seconds=$Seconds; scenario=$Scenario; leadInSeconds=$LeadInSeconds; profiles=$profiles
 hostAbsentRequested=($HostPid -eq 0); profileDetailsExitCode=$null
 hostPid=$HostPid; hostName=$hostProcess.ProcessName
 gamePid=$GamePid; gameName=$gameProcess.ProcessName
 startUtc=[datetime]::UtcNow.ToString('o'); endUtc=$null; completed=$false
 recordingStartUtc=$null; recordingEndUtc=$null; actualRecordingSeconds=$null
 statusExitCode=$null; stopExitCode=$null; cancelExitCode=$null; failure=$null
 counterSnapshots='process-counters.json'; counterSnapshotError=$null
 hostStartUtc=$hostStartUtc
 gameStartUtc=$gameProcess.StartTime.ToUniversalTime().ToString('o')
}
function Save-Metadata { $metadata | ConvertTo-Json | Set-Content -LiteralPath (Join-Path $dir 'capture.json') -Encoding UTF8 }
# Boundary observations supplement ETW; do not poll processes during capture.
# Process and thread creation times distinguish reused PIDs/TIDs.
function Get-ProcessObservation([int]$ProcessId,[string]$Role,[string]$ExpectedStartUtc) {
 $p=$null
 $o=[ordered]@{role=$Role; pid=$ProcessId; observedUtc=[datetime]::UtcNow.ToString('o'); valid=$false; error=$null; threads=@(); threadErrors=0}
 try {
  $p=Get-Process -Id $ProcessId -ErrorAction Stop
  $o.startUtc=$p.StartTime.ToUniversalTime().ToString('o')
  if($o.startUtc -ne $ExpectedStartUtc){throw 'Process identity changed (PID reused).'}
  $o.name=$p.ProcessName
  $o.cpuMs=$p.TotalProcessorTime.TotalMilliseconds
  $o.userCpuMs=$p.UserProcessorTime.TotalMilliseconds
  $o.kernelCpuMs=$p.PrivilegedProcessorTime.TotalMilliseconds
  $o.workingSetBytes=$p.WorkingSet64
  $o.privateBytes=$p.PrivateMemorySize64
  $o.virtualBytes=$p.VirtualMemorySize64
  $o.handleCount=$p.HandleCount
  $o.threads=@(foreach($t in $p.Threads){
   try {
    [ordered]@{tid=$t.Id; startUtc=$t.StartTime.ToUniversalTime().ToString('o'); cpuMs=$t.TotalProcessorTime.TotalMilliseconds; userCpuMs=$t.UserProcessorTime.TotalMilliseconds; kernelCpuMs=$t.PrivilegedProcessorTime.TotalMilliseconds}
   } catch { $o.threadErrors++ }
  })
  $o.valid=$true
 } catch { $o.error=$_.Exception.Message }
 finally { if($null -ne $p){$p.Dispose()} }
 return $o
}
function Get-CounterBoundary {
 if($HostPid -gt 0){Get-ProcessObservation $HostPid 'Host' $metadata.hostStartUtc}
 Get-ProcessObservation $GamePid 'Game+Runtime' $metadata.gameStartUtc
}
$counterBefore=@()
$counterAfter=@()
Save-Metadata
$owned=$false
try{
 Write-Warning 'ETW is system-wide; the trace may contain other processes, paths and stacks. Share only after review. Fault stacks can perturb performance.'
 if($Mode -eq 'Display'){
  & $wpr -profiledetails ($profiles -join '+') 2>&1 | Out-File -LiteralPath (Join-Path $dir 'profile-details.txt')
  $metadata.profileDetailsExitCode=$LASTEXITCODE
  if($LASTEXITCODE -ne 0){throw 'Display profile unavailable: install a matching Windows Performance Toolkit and inspect profile-details.txt.'}
 }
 if($LeadInSeconds -gt 0){Write-Host "Return to the game now. Recording begins in $LeadInSeconds seconds.";Start-Sleep -Seconds $LeadInSeconds}
 $counterBefore=@(Get-CounterBoundary)
 $startArguments=@(foreach($selected in $profiles){'-start';$selected})
 & $wpr @startArguments -instancename $instance
 if($LASTEXITCODE -ne 0){throw "WPR start failed ($LASTEXITCODE); no other session will be stopped."}
 $owned=$true
 $metadata.recordingStartUtc=[datetime]::UtcNow.ToString('o')
 $clock=[Diagnostics.Stopwatch]::StartNew()
 Save-Metadata
 Start-Sleep -Seconds $Seconds
 try {
  & $wpr -status collectors -details -instancename $instance 2>&1 | Out-File -LiteralPath (Join-Path $dir 'status.txt')
  $metadata.statusExitCode=$LASTEXITCODE
 } catch {
  $metadata.statusExitCode=$LASTEXITCODE
  Write-Warning "WPR status failed: $($_.Exception.Message)"
 }
 $clock.Stop()
 $metadata.actualRecordingSeconds=$clock.Elapsed.TotalSeconds
 $metadata.recordingEndUtc=[datetime]::UtcNow.ToString('o')
 & $wpr -stop $etl -instancename $instance
 $metadata.stopExitCode=$LASTEXITCODE
 if($LASTEXITCODE -ne 0){throw "WPR stop failed ($LASTEXITCODE)."}
 $owned=$false
 if(-not (Test-Path -LiteralPath $etl -PathType Leaf) -or (Get-Item -LiteralPath $etl).Length -le 0){throw 'WPR stop returned success but no nonempty ETL exists.'}
 $metadata.completed=$true
} catch {
 $metadata.failure=$_.Exception.Message
 throw
} finally {
 if($owned){
  # Only cancel the unique instance that this invocation successfully started.
  try {
   & $wpr -cancel -instancename $instance
   $metadata.cancelExitCode=$LASTEXITCODE
  } catch { Write-Warning "WPR cleanup failed: $($_.Exception.Message)" }
 }
 # Counter collection is deliberately outside the measured ETW interval.
 try {
  $counterAfter=@(Get-CounterBoundary)
  [ordered]@{schema=1; note='Boundary observations include WPR startup/stop overhead; use ETL for exact interval attribution. Missing threads are not zero CPU.'; before=$counterBefore; after=$counterAfter} |
   ConvertTo-Json -Depth 6 | Set-Content -LiteralPath (Join-Path $dir 'process-counters.json') -Encoding UTF8
 } catch { $metadata.counterSnapshotError=$_.Exception.Message }
 $metadata.endUtc=[datetime]::UtcNow.ToString('o')
 Save-Metadata
}
Write-Output $dir

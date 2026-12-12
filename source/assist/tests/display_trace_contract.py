"""Source contracts for opt-in external recording, not live ETW results."""
from pathlib import Path
root=Path(__file__).resolve().parents[2]
s=(root/'tools/performance/Record-RA2Performance.ps1').read_text()
assert "$profiles=@(($profile+'!RA2CPU'),'GPU','DesktopComposition')" in s
assert s.index('-profiledetails')<s.index('& $wpr @startArguments')
assert "$metadata.profileDetailsExitCode=$LASTEXITCODE" in s
assert "$HostPid -eq 0 -and $Mode -ne 'Display'" in s
assert "if($HostPid -gt 0){Get-ProcessObservation" in s
assert s.index('$owned=$true')>s.index('& $wpr @startArguments')
assert '& $wpr -cancel -instancename $instance' in s
assert 'ReadProcessMemory' not in s and 'Stop-Process' not in s
print('PASS display profiles, explicit no-Host baseline, preflight, owned-session cleanup')

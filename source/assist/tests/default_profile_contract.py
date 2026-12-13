"""Factory profile parity and portability, not a migration of existing user data."""
from pathlib import Path
from configparser import ConfigParser
import re
root=Path(__file__).resolve().parents[2]
header=(root/'shared/source/initial_profiles.h').read_text(encoding='utf-8')
profiles={}
for symbol,name in [('Assist','Assist.ini'),('Settings','settings.ini'),('Toolbox','Toolbox.ini')]:
    text=(root/'defaults'/name).read_text(encoding='utf-8-sig')
    match=re.search(r'inline constexpr wchar_t '+symbol+r'\[\]=L"\\xFEFF" LR"RA2INI\(([\s\S]*?)\)RA2INI";',header)
    assert match and match.group(1)==text, name+' shipped and embedded profiles differ'
    p=ConfigParser(interpolation=None)
    p.read_string(text)
    profiles[name]=p
a=profiles['Assist.ini'];s=profiles['settings.ini'];t=profiles['Toolbox.ini']
assert a['Display']['Capacity']=='1' and a['Display']['MinimapScale']=='200'
assert a['Display']['AdaptiveFPS']=='1' and a['Display']['MinimapSecondary']=='1'
assert a['Modes']['AutoRepair']=='1' and a['Modes']['RepairMs']=='500'
assert a['NativeOrders']['MovingAcquisition']=='1'
assert a['NativeOrders']['ExpandMovingAcquisitionUnits']=='0'
assert a['NativeOrders']['LocalScenarioDisguise']=='1'
assert a['NativeOrders']['DeprioritizeMindControlled']=='1'
assert a['Production']['ReserveNext']=='1' and a['Production']['ReserveShowAvailableUnits']=='0'
assert a['Rules']['AircraftWaypoints']=='1' and a['Rules']['IndependentChildControl']=='1'
assert a['TypeCatalogue']['Count']=='125' and not a.has_section('DebugEntries')
assert not s.has_section('Target') and s['Startup']['AutoStart']=='1'
assert s['overlay']['scalePercent']=='100' and s['overlay']['tabEnabled']=='0'
assert s['overlay']['buildings']=='1' and s['overlay']['otherPlayers']=='1'
assert all(t['Modules'][key]=='1' for key in ('Cursor','Units','Assist'))
assert 'CREATE_NEW' in header and 'ERROR_FILE_EXISTS' in header and 'ERROR_ALREADY_EXISTS' in header
assert 'Ra2Game412' not in header
print('PASS factory profile parity, portable defaults, stock catalogue and create-only migration')

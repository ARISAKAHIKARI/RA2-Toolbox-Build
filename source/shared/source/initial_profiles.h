#pragma once
#include <windows.h>
#include <string>
// First use only. Never replace an existing user profile during an update.
namespace initialprofiles {
inline constexpr wchar_t Assist[]=L"\xFEFF" LR"RA2INI([Display]
RenderParticles=1
RenderLasers=1
RenderVoxelLighting=1
RenderSpriteLighting=1
FPS=500
LabelRefreshVersion=1
TopMargin=20
LabelScalePercent=100
ConstructionScalePercent=100
Capacity=1
Iron=1
Production=1
AllTransports=0
Psychic=1
Crates=1
TextPanel=0
ToastMs=6000
CrateResults=0
DetailedStatus=0
EnemyMarkers=1
IdleAircraftIndicator=1
Frozen=1
PassengerBubbles=1
PassengerDangerOnly=0
DangerPassengers=1
ShroudStrategy=0
MinimapPosition=0
MinimapX=20
MinimapY=60
MinimapZoom=0
MinimapScale=200
MinimapMode=1
ParasiteMarker=1
CrateBuffMarkers=1
AdaptiveFPS=1
MinimapAlignX=0
MinimapAlignY=0
RenderUpgrade=0
UnifiedOverlay=1
RenderUpgradeLayer=1
RenderPaletteRange=0
RenderColorPrecision=0
RenderPixelScale=0
RenderMaterialRefresh=0
RenderSceneDetail=0
RenderPhysicalOutput=0
RenderVulkan=1
RenderDLSS5=0
MinimapSecondary=1
MinimapSecondaryX=10000
MinimapSecondaryY=10000
MinimapSecondaryWidth=320
SuperweaponDetached=0
SuperweaponCollapsed=0
SuperweaponX=20
SuperweaponY=150
SuperweaponScale=100
SuperweaponRows=8
SuperweaponPanel=0
PassengerOwn=0
PassengerAlways=0
RevealCloakedUnits=0
RevealMirageUnits=0
RevealEnemySpies=0
BuildTimeTooltip=1
HarvesterCounter=0
PowerDelta=0
RenderProcessing=0
RenderXbrzEnabled=0
RenderHighRefresh=0
EnemySpecialOnly=1
EnemySpecialMode=1
EnemySpecialEnabled=1
UnitPanel=1
OwnMarkers=0

[Hotkeys]
Repair=1618
Combat=1617
EmptyTransports=1620
Damaged=1604
IdleHarvester=1613
IdleEngineer=1605
IdleTransport=1622
ClearBeacons=1602
IronCurtain=593
ChronoSphere=599
AutoLoad=582
ExecuteAllMatches=1
IdleAircraft=77
Cheer=0
Taunt1=0
Taunt2=0
Taunt3=0
Taunt4=0
Taunt5=0
Taunt6=0
Taunt7=0
Taunt8=0
StickyGuard=1619
SleepMode=0
GuardMode=0
HarmlessMode=0
RevealMap=591
ViewZoomOut=1725
ViewZoomIn=1723
ViewZoomReset=1544
ToggleSidebar=122
PauseToggle=116
PauseStep=117
PlaceCompletedBuilding=578
DestructSelectedOwner=0
OverlayToggle=192
AttackOwnGround=1606

[Modes]
AutoRepair=1
RepairUnrepairable=0
RepairMs=500
AutoOreReturn=1
MagnetronMove=1
AntiTheft=1

[Rules]
AircraftWaypoints=1
IndependentChildControl=1

[Experimental]
SuperweaponPermanentGrant=0
HardwareMapVisibility=0
NativeTechProduction=0
BuildAnywhere=1
InfantryC4=0
C4HoldKey=1091
C4Mouse=1
RenderReveal=0
NativeAirWaypoints=1
RefreshStrategy=0
PlayerCommandOptionsVersion=1
ControlAll=0
SwitchPlayerEnabled=0
ScrollRefreshHz=120
TechEnhance=0
PlacementImplementation=2
NetworkHousePreserve=0
NativeSellCursor=0
NativeMegaGateway=0
ControlCommandOwner=0
InfantryEntryMode=0
EnemyBuildingSellOptInVersion=1
SmallMapClamp=0
SidebarEnabled=0
SidebarMode=0
TechProductionCompatibility=0
TechEnhanceImplementation=1
TechEnhanceCompareLevel=0
CrcMapIsClearShadow=0
DestructSelectedOwner=0
PrivateOutMode=0
NativeCombatQueries=1
ControlImplementation=1
ManualReveal=0
DolphinPierce=1
LongRangeASW=0
ChildControl=1
AirportMissileExperiment=1

[Tech]
Profile=2
DirectProduce=0
DefaultAllow=1
Exceptions=
Exceptions0=
Exceptions1=
Exceptions2=
Implementation=4

[TypeHotkeys]

[AutoCSUnits]

[Click]
SidebarWidth=160
SidebarTop=200
Enabled=1
Mode=0
IntervalMs=0

[NativeOrders]
MagnetronHoldKey=530
EjectAssist=1
EjectToggleKey=1621
VeteranPercent=200
ElitePercent=300
TargetPriority=0
RemoveUnattackedTargetBPenalty=1
DisableTargetEarlyStop=1
LocalScenarioDisguise=1
DeprioritizeMindControlled=1
MovingAcquisition=1
ExpandMovingAcquisitionUnits=0
TargetScanHz=10
AdvancedHoldKey=32785
UnloadKey=580
PathTimeoutFrames=90
TargetRangeExtraCells=2

[AutoCS]
HoldEnabled=0
HoldKey=583
Enabled=0
ToggleKey=1601

[OreTypes]
CustomMiners=0
CustomRefineries=0
Miners=HARV,CMIN
Refineries=GAREFN,NAREFN

[TypeSelection]
DoublePressMs=350
VariantKey=596

[Hooks]
Advanced=1
SmartUnload=1
Eject=1
AutoCS=0

[Scheduler]
Entry=0

[Orders]
MegaMissionBackend=0
ObjectEventBackend=0

[FeatureTypes]
AircraftCustom=0
Aircraft=ORCA,BEAG
DiskCustom=0
Disk=DISK
MagnetronCustom=0
Magnetron=TELE
AdvancedAttackCustom=0
AdvancedAttack=
LoadPassengerCustom=0
LoadPassenger=
LoadTransportCustom=0
LoadTransport=
EnterSourceCustom=0
EnterSource=
EnterTargetCustom=0
EnterTarget=
UnloadTransportCustom=0
UnloadTransport=
UnloadPassengerCustom=0
UnloadPassenger=
EscapeTransportCustom=0
EscapeTransport=
EscapePassengerCustom=0
EscapePassenger=
SellVehicleCustom=0
SellVehicle=
RepairBuildingCustom=0
RepairBuilding=
AntiTheftDefenseCustom=0
AntiTheftDefense=NALASR,GAPILL,YAGGUN
MissileDefenseCustom=0
MissileDefense=
MissileTargetCustom=0
MissileTarget=
BurstRefreshCustom=1
BurstRefresh=
DodgeCustom=0
Dodge=
MagnetronDropCustom=0
MagnetronDrop=TELE
SpiderDefenseCustom=0
SpiderDefense=HARV,CMIN

[Aircraft]
ZWaypoints=0
WaypointMode=2
WaypointHoldKey=0

[Production]
ReserveNext=1
ReminderLines=63
ReserveShowAvailableUnits=0

[Mouse]
OverrideNative=0
AdvancedButton=6
MagnetronButton=6
CSButton=1
EnterButton=6
AirFirstButton=2
AirSecondButton=3
DiskButton=6
AttackMoveButton=3
SellDrainedButton=1
SellVehicleButton=1
FuzzyOrderHoldKey=17
FuzzyOrderMouseButton=1
AreaOrderHoldKey=16
AreaOrderMouseButton=1
PatrolCircleHoldKey=90
PatrolCircleMouseButton=1
FormationQuickHoldKey=0
FormationQuickMouseButton=1

[AutoLoad]
Logic=0
RangeCells=30
SelectedVehiclePickup=1
VehiclesOnlyPickup=1

[Cooperative]
AdvancedEnter=1
AircraftSpread=1
AircraftAllocationPolicy=1
AirDamageRadiusCells=5
AirDamagePercent=120
EnterHoldKey=18
AirHoldKey1=0
AirHoldKey2=0

[SpecialClick]
DiskHoldKey=17
SellHoldKey=17
DiskPrimary=1
SellDrained=1
SellVehicles=1
SellEnemyBuildings=0
SellVehicleHoldKey=17
AttackMoveHoldKey=0

[AircraftQuota]
First=2
Second=3
Maximum=0

[AircraftQuotaOverrides]

[TypeCatalogue]
Count=125
Type0000=3|1|0|1200|ORCA|入侵者戰機
Type0001=3|7|0|1200|BEAG|黑鷹戰機
Type0002=16|0|0|200|E1|美國大兵
Type0003=16|1|0|100|E2|動員兵
Type0004=16|2|0|500|SHK|磁爆步兵
Type0005=16|3|0|500|ENGINEER|工程師
Type0006=16|4|0|600|JUMPJET|火箭飛行兵
Type0007=16|5|0|1000|GHOST|海豹部隊
Type0008=16|6|0|800|YURI|尤里複製人
Type0009=16|7|0|600|IVAN|瘋狂伊文
Type0010=16|8|0|600|DESO|輻射工兵
Type0011=16|9|0|200|DOG|警犬
Type0012=16|15|0|1500|CLEG|超時空軍團兵
Type0013=16|16|0|1000|SPY|間諜
Type0014=16|17|0|2000|CCOMAND|超時空突擊隊
Type0015=16|18|0|1000|PTROOP|心靈突擊隊
Type0016=16|19|0|1750|CIVAN|超時空伊文
Type0017=16|20|0|1500|YURIPR|尤里X
Type0018=16|21|0|600|SNIPE|狙擊手
Type0019=16|24|0|1500|TANY|譚雅
Type0020=16|25|0|300|FLAKT|防空步兵
Type0021=16|26|0|200|TERROR|恐怖份子
Type0022=16|27|0|500|SENGINEER|工程師
Type0023=16|28|0|200|ADOG|警犬
Type0024=16|45|0|500|YENGINEER|工程師
Type0025=16|46|0|400|GGI|重裝大兵
Type0026=16|47|0|200|INIT|尤里新兵
Type0027=16|48|0|1500|BORIS|菁英戰鬥兵
Type0028=16|49|0|500|BRUTE|狂獸人
Type0029=16|50|0|700|VIRUS|病毒狙擊手
Type0030=16|58|0|600|LUNR|登月火箭員
Type0031=16|63|0|200|YDOG|警犬
Type0032=16|64|0|200|YADOG|警犬
Type0033=40|0|0|3000|AMCV|盟軍機動基地車
Type0034=40|1|0|1400|HARV|武裝採礦車
Type0035=40|2|0|1750|APOC|天啟坦克
Type0036=40|3|0|900|HTNK|犀牛坦克
Type0037=40|4|1|900|SAPC|裝甲運兵船
Type0038=40|9|0|700|MTNK|灰熊坦克
Type0039=40|13|1|2000|CARRIER|航空母艦
Type0040=40|14|0|800|V3|V3 火箭發射車
Type0041=40|15|0|2000|ZEP|基洛夫空艇
Type0042=40|16|0|500|DRON|恐怖機器人
Type0043=40|17|0|500|HTK|防空履帶車
Type0044=40|18|1|1000|DEST|驅逐艦
Type0045=40|19|1|1000|SUB|颱風級攻擊潛艇
Type0046=40|20|1|1200|AEGIS|神盾巡洋艦
Type0047=40|21|1|900|LCRF|兩棲運輸艇
Type0048=40|22|1|2000|DRED|無畏級戰艦
Type0049=40|23|0|1000|SHAD|夜鷹直昇機
Type0050=40|24|1|1000|SQD|巨型烏賊
Type0051=40|25|1|500|DLPH|海豚
Type0052=40|26|0|3000|SMCV|蘇聯機動基地車
Type0053=40|27|0|900|TNKD|坦克殺手
Type0054=40|28|0|750|HOWI|榴彈砲
Type0055=40|29|0|1200|TTNK|磁能坦克
Type0056=40|31|0|700|LTNK|狂風坦克
Type0057=40|33|0|1400|CMIN|超時空採礦車
Type0058=40|34|0|1200|SREF|光稜坦克
Type0059=40|36|1|600|HYD|海蠍
Type0060=40|37|0|1000|MGTK|幻影坦克
Type0061=40|38|0|600|FV|多功能步兵戰鬥車
Type0062=40|41|0|1500|DTRUCK|自爆卡車
Type0063=40|55|1|900|YHVR|裝甲運兵船
Type0064=40|56|0|3000|PCV|尤里機動基地車
Type0065=40|57|0|1750|SMIN|奴隸礦場
Type0066=40|60|0|600|YTNK|蓋特機砲坦克
Type0067=40|61|0|2000|BFRT|戰鬥要塞
Type0068=40|62|0|1000|TELE|磁電坦克
Type0069=40|63|0|1000|CAOS|神經突擊車
Type0070=40|66|1|2000|BSUB|雷鳴攻擊潛艦
Type0071=40|67|0|1100|SCHP|武裝直升機
Type0072=40|69|0|1750|MIND|精神控制車
Type0073=40|70|0|1750|DISK|雷射幽浮
Type0074=40|72|0|600|ROBO|遙控坦克
Type0075=7|0|0|800|GAPOWR|發電廠
Type0076=7|1|0|2000|GAREFN|盟軍礦石精鍊廠
Type0077=7|3|0|500|GAPILE|盟軍兵營
Type0078=7|5|0|800|GADEPT|盟軍維修廠
Type0079=7|6|0|2000|GATECH|盟軍作戰實驗室
Type0080=7|9|0|600|NAPOWR|磁能反應爐
Type0081=7|10|0|2000|NATECH|蘇聯作戰實驗室
Type0082=7|11|0|500|NAHAND|蘇聯兵營
Type0083=7|13|0|1000|NARADR|雷達
Type0084=7|15|0|2000|NAREFN|蘇聯礦石精鍊廠
Type0085=7|18|0|1000|NAPSIS|心靈感應器
Type0086=7|20|0|500|NALASR|哨戒砲
Type0087=7|21|0|1000|NASAM|愛國者飛彈
Type0088=7|23|1|1000|GAYARD|盟軍造船廠
Type0089=7|24|0|2500|NAIRON|鐵幕裝置
Type0090=7|26|0|800|NADEPT|蘇聯維修工廠
Type0091=7|27|0|2500|GACSPH|超時空傳送儀
Type0092=7|29|0|5000|GAWEAT|天氣控制機
Type0093=7|53|0|1500|TESLA|磁爆線圈
Type0094=7|54|0|5000|NAMISL|核彈發射井
Type0095=7|55|0|1500|ATESLA|光稜塔
Type0096=7|61|1|1000|NAYARD|蘇聯船塢
Type0097=7|62|0|1500|GASPYSAT|間諜衛星
Type0098=7|63|0|1000|GAGAP|裂縫產生器
Type0099=7|64|0|2000|GTGCAN|巨砲
Type0100=7|65|0|1000|NANRCT|核子反應爐
Type0101=7|66|0|500|GAPILL|機槍碉堡
Type0102=7|67|0|1000|NAFLAK|防空砲
Type0103=7|72|0|2500|NACLON|複製中心
Type0104=7|73|0|2500|GAOREP|礦石精鍊器
Type0105=7|105|0|1000|GAAIRC|空指部
Type0106=7|135|0|1000|AMRADR|空指部
Type0107=7|301|0|600|YAPOWR|生化反應爐
Type0108=7|302|0|500|YABRCK|尤里兵營
Type0109=7|304|1|1000|YAYARD|尤里海軍船塢
Type0110=7|305|0|800|YADEPT|盟軍維修廠
Type0111=7|306|0|2000|YATECH|尤里作戰實驗室
Type0112=7|308|0|1000|YAGGUN|蓋特機砲
Type0113=7|309|0|1500|YAPSYT|心靈控制塔
Type0114=7|310|0|2500|NAINDP|工業工廠
Type0115=7|311|0|600|YAGRND|部隊回收廠
Type0116=7|312|0|2500|YAGNTC|基因突變器
Type0117=7|315|0|5000|YAPPET|心靈控制器
Type0118=7|342|0|400|NATBNK|坦克碉堡
Type0119=7|356|0|600|GAROBO|控制中心
Type0120=7|357|0|1750|YAREFN|奴隸礦場
Type0121=7|359|0|500|NABNKR|戰鬥碉堡
Type0122=7|7|0|2000|GAWEAP|盟軍戰車工廠
Type0123=7|14|0|2000|NAWEAP|蘇聯戰車工廠
Type0124=7|303|0|2000|YAWEAP|尤里戰車工廠

[ViewZoom]
Enabled=0
Percent=100

[Watch]
Enabled=1
DangerCarriers=1
PinKey=1623
PinKey2=1623
PinKey3=1623
SecondaryEnabled=0
SecondaryX=10000
SecondaryY=0

[Formation]
Enabled=1
HoldKey=18
MouseButton=2
RectangleKey=90
DispersedKey=88
CircleKey=67
FanKey=86
SquareKey=66
FrameKey=78

[Magnetron]
AutoDrop=1
Global=1

[Compute]
AdvancedAttack=0
Magnetron=0
OreReturn=0
AntiTheft=0
AdvancedEnter=0
AircraftSpread=0
Repair=0
AutoLoad=0
SmartUnload=0
Ejection=0
MissileDefense=0
BurstRefresh=1
Dodge=0
MagnetronGlobal=0
MagnetronDrop=0

[Dodge]
Enabled=1
Logic=0

[BurstRefresh]
Enabled=0
HoldEnabled=0
HoldKey=0

[MissileDefense]
TargetScope=0
Allocation=0
Enabled=1
ScanHz=10
SleepReserve=1

[Debug]
Diagnostics=0

[Combat]
FilterLowDamage=1
NativeFilterInMultiplayer=0

[AutomaticHotkeys]
MagnetronDrop=1607
ConstructionQueue=0
OreReturn=0
MinerDefense=1622
AntiTheft=0
Dodge=0
MissileDefense=0
MissileReserve=0
LowDamageFilter=0
MagnetronGlobal=0
BombBoard=1602

[SinglePlayer]
FPS=0
ExtendedWrench=1
ExtendedVehicleSell=1

[Input]
KeepUnlocked=0
BlockTriggerCamera=0

[BombBoard]
Enabled=1
RangeCells=8

[MinerDefense]
Enabled=1
ExtraRangeCells=4

[MOControls]
Features=7
Range=4
Squad=4
PatrolSize=4
NodeStep=2
LoopClose=3
LoopStep=3
AutoCommit=1

[Compatibility]
NoCodeWriteDefaultsVersion=1

[NativePiP]
Enabled=0
PinKey=0
)RA2INI";
inline constexpr wchar_t Settings[]=L"\xFEFF" LR"RA2INI([Cursor]
AutoScale=1
AspectFit=1
SystemCursorMenuGuard=0
SuperWeaponVisualCenter=1
Profile=
ScalePercent=100
HotspotOffsetX=0
HotspotOffsetY=0
GameWidth=0
GameHeight=0
ScreenWidth=0
ScreenHeight=0
WindowsScalePercent=0
WindowsScaleMode=0
PositionMode=0

[Animation]
Adaptive=1
Smooth=1
BlendMs=60

[Click]
Enabled=0

[Startup]
AutoStart=1
FocusRefresh=0
Mode=hide

[Display]
HarvesterCounter=0
PowerDelta=0
HUD=0
GameThreadRefresh=0
TargetFPS=0
PollHz=0

[overlay]
buildings=1
otherPlayers=1
tabEnabled=0
scalePercent=100
tabMode=2
topMargin=20
leftMargin=6
secondaryEnabled=0
secondaryX=0
secondaryY=0
)RA2INI";
inline constexpr wchar_t Toolbox[]=L"\xFEFF" LR"RA2INI([Modules]
Cursor=1
Units=1
Assist=1

[UI]
Page=3
Category5=2
VideoSection=0
PageIndex=4
PageLayoutVersion=2

[Video]
CursorEnabled=1
MonitorEnabled=1
)RA2INI";
template<size_t N> inline bool create(const std::wstring& path,const wchar_t(&text)[N]){
 HANDLE file=CreateFileW(path.c_str(),GENERIC_WRITE,FILE_SHARE_READ,nullptr,CREATE_NEW,FILE_ATTRIBUTE_NORMAL,nullptr);
 if(file==INVALID_HANDLE_VALUE){DWORD error=GetLastError();return error==ERROR_FILE_EXISTS||error==ERROR_ALREADY_EXISTS;}
 DWORD written=0;const DWORD bytes=DWORD((N-1)*sizeof(wchar_t));
 bool ok=WriteFile(file,text,bytes,&written,nullptr)&&written==bytes&&FlushFileBuffers(file);
 CloseHandle(file);if(!ok)DeleteFileW(path.c_str());return ok;
}
inline bool initialize(const std::wstring& root){
 return create(root+L"\\Assist.ini",Assist)&&create(root+L"\\settings.ini",Settings)&&create(root+L"\\Toolbox.ini",Toolbox);
}
}

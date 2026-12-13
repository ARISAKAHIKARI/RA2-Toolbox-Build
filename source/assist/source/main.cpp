#include "../../shared/source/feature_availability.h"
#include "../../shared/source/modern_ui.h"
#include "../../shared/source/disabled_choices.h"
#include "../../shared/source/ui_message_queue.h"
#include "../../shared/source/overlay_stack.h"
#include "../../shared/source/overlay_compositor.h"
#include "fast_world_overlay.h"
#include "../../unit_monitor/source/disk_cameo_library.h"
#include "../../shared/source/release_version.h"
#include "../../shared/source/overlay_visibility.h"
#include "shroud_policy.h"
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#ifndef UNICODE
#define UNICODE
#endif
#define _UNICODE
#include <windows.h>
#include "../../shared/source/bounded_shutdown.h"
#include <commctrl.h>
#include <objidl.h>
#include <gdiplus.h>
#include <shellapi.h>
#include <psapi.h>
#include <wct.h>
#include <algorithm>
#include <atomic>
#include <future>
#include "../../shared/source/latest_worker.h"
#include <chrono>
#include <string>
#include <vector>
#include <memory>
#include <optional>
#include <utility>
#include <unordered_map>
#include <unordered_set>
#include <set>
#include <cmath>
#include <cstdio>
#include <cstdint>
#include "protocol.h"
#include "target_selection_policy.h"
#include "moving_acquisition_state.h"
#include "feature_diagnostics.h"
#include "runtime_spikes_win.h"
#include "private_outlist.h"
#include "../../shared/source/debug_entry_policy.h"
#include "../../shared/source/native_sell_policy.h"
#ifdef RA2_CONSOLE_WEBVIEW2
#include "../../suite/source/console_model.h"
#include "../../suite/source/tactical_console_layout.h"
#endif
#include "reveal_permission.h"

#include "../../shared/source/host_game_input.h"
#include "../../shared/source/command_cursor_hint.h"
#include "../../shared/source/automatic_log.h"
#include "sample_health_log.h"
#include "game_core_isolation_host.h"
#include "../../shared/source/game_build_diagnostics.h"
#include <tlhelp32.h>
#include "../../shared/source/message_query.h"
#include "scheduler_policy.h"
#include "hook_policy.h"
#include "activation_diagnostic.h"
#include "command_delivery.h"
#include "control_link.h"
#include "event_delivery.h"
#include "tech_profile.h"
#include "../../shared/source/viewport_scale.h"
#include "../../shared/source/overlay_recovery.h"
#include "../../shared/source/overlay_display_lease.h"
#include "../../shared/source/monitor_refresh.h"
#include "../../shared/source/secondary_display.h"
#include "type_catalog.h"
#include "planner_task.h"
#include "planner_world_pool.h"
#include "value_task.h"
#include "../../suite/source/settings_categories.h"
#include "../../external_reader/source/render_profile.h"
#include "../../external_reader/source/native_image_bank.h"
#include "clock_ms.h"
#include "label_motion.h"
#include "display_sample_lease.h"
#include "crate_names.h"
#include "type_hotkey.h"
#include "hotkey_routes.h"
#include "hotkey_input_diagnostic.h"
#include "input_ownership.h"
#include "pointer_batch.h"
#include "child_control_policy.h"
#include "ui_layout.h"
#include "additional_settings.h"
#include "single_player_fps.h"
#include "placement_event_input.h"
#include "destruct_owner_input.h"
#include "native_viewport_host.h"
#include "settings_fold_layout.h"
#include "runtime_feature_demand.h"
#include "host_frame_demand.h"
#include "signatures.h"
#include "startup_dependency_policy.h"
#include "../../external_reader/source/watch_slots.h"
#include "view_zoom.h"
#include "superweapon_sidebar_host.h"
static swsidebar::Panel superweaponPanel;static swsidebar::Options superweaponOptions;
#include "../../external_reader/source/cooperative_reader.h"
#include "../../external_reader/source/shared_reader.h"
#include "../../external_reader/source/shared_scene.h"
#include "../../external_reader/source/monitor_world_source.h"
#include "../../external_reader/source/process_discovery.h"
#include "../../external_reader/source/tactical_sampler.h"
#ifdef RA2_UNIFIED
#include "suite_host.h"
#endif
#ifdef RA2_CONSOLE_WEBVIEW2
#include "../../shared/source/async_ini_store.h"
#define WritePrivateProfileStringW asyncini::write
#define WritePrivateProfileSectionW asyncini::writeSection
#define GetPrivateProfileStringW asyncini::cachedReadString
#define GetPrivateProfileIntW asyncini::cachedReadInt
#endif
using namespace assist;using namespace Gdiplus;
extern "C" __declspec(dllexport) const uint32_t AssistHostProtocolInfo[2]={Version,sizeof(Shared)};
extern "C" __declspec(dllexport) const MappingPrefixValue AssistHostMappingPrefix{};
namespace renderupgrade {static void stop();static void retireSession();static void shutdown();}
namespace watchhost {static void retireSession();static bool needsScene();}
namespace minimap {static void hide();static void clear();static void destroy();}
namespace watchwindows {static void hide();}
static uint32_t computeRequested=compute::Fixed;
static bool revealCloakedUnits=false,revealMirageUnits=false,revealEnemySpies=false;
static bool renderUpgradeEnabled=false,unifiedOverlayEnabled=false,renderPhysicalOutput=false,renderMaterialRefresh=true,renderHighRefresh=true,renderVulkanEnabled=true;static int renderUpgradeLayer=1,renderPaletteRange=1,renderPixelScale=3,renderSceneDetail=1,renderColorPrecision=1;
static bool renderProcessing=false,renderXbrzEnabled=false;
#if defined(RA2_UNIFIED) && defined(RA2_CONSOLE_WEBVIEW2)
static bool consoleClosePrepared=false;
#endif
static bool renderParticleEffects=true,renderLaserEffects=true,renderVoxelLighting=true,renderSpriteLighting=true;
static bool harvesterCounterEnabled=false,powerDeltaEnabled=false,buildTimeTooltipEnabled=false;
static int effectiveRenderDetail(){return 0;} // recovery: native source geometry
static int effectiveRenderPrecision(){return 0;}
static int effectiveRenderPalette(){return 0;}
static int effectiveRenderScale(){return 1;} // nearest source pixels, no reconstruction
static bool effectiveRenderInterpolation(){return false;}
static bool minimapEnabled=false,minimapSecondary=false;static int minimapMode=0,minimapScale=10,minimapPosition=0,minimapX=20,minimapY=60,minimapAlignX=0,minimapAlignY=0;
static int minimapSecondaryX=10000,minimapSecondaryY=10000,minimapSecondaryWidth=320;
static WORD socialKeys[9]{}; // Cheer, taunts 1..8; empty by default.
static WORD idleAircraftKey=MAKEWORD('P',HOTKEYF_CONTROL|HOTKEYF_ALT);
static void hideAircraftButton();static void destroyAircraftButton();
static void clearPassengerDisplay();
static void hideSidebarOverlay();
static bool visiblePanelCameoDemand(DWORD now);
static void paint();static void postDisplayFrame();
static void serviceAirPath();static void resetAirPath();static void airPathResult(int,int,uint32_t,uint32_t);
static void serviceConstruction();static void hideConstruction();static void resetConstruction();static void destroyConstruction();static void constructionResult(int,int,uint32_t,uint32_t);
static void resetPlacementEvent();static void updatePlacementEventUI();static void selectPlacementEvent();static void submitPlacementEvent();
static HWND ui,overlay,statusLabel,swList,techList,techSearch,swHotkey,rateEdit,marginEdit,check[7],keys[12],repairCheck,repairEdit;
static HFONT font,titleFont;static HBRUSH bgBrush,editBrush;static HWND game;static DWORD pid,gameThread;static HANDLE mapping,gameProcess;static HMODULE module;static gameinput::Subscription hook;static Shared*shared;
static void hideMapOverlay();
static void hideFixedOverlay(){overlaycompositor::host().hide(overlaycompositor::World);if(overlay&&IsWindowVisible(overlay))ShowWindow(overlay,SW_HIDE);}
static void hideWorldOverlay(){hideMapOverlay();hideFixedOverlay();}
static uint32_t lastReceiptWrite=0,lastReceiptMatch=0;
static Snapshot snap{},incoming{};static uint32_t ack,notice,oldMatch,snapshotSeq=~0u;static std::wstring root,statusText,toast;static DWORD toastUntil,lastFind,lastData,lastPulse;static bool toastActive=false;static int fps=visual::DefaultFPS,topMargin=20,repairMs=2000;static bool enabled=true,ready,techEnabled;static std::vector<int> techIndices;static std::wstring lastSearch;
static bool infoAdaptive=false;
static bool unitPanelEnabled=false; // independent, persisted, default-off visual option
static uint32_t panelMagnetronReceipt=0,panelMagnetronMatch=0;
static monitorrefresh::Tracker informationMonitor;
static int informationFPS(){return infoAdaptive?informationMonitor.rate():std::clamp(fps,5,500);}
static void publishSuiteDisplay();
struct DisplayCounters {DWORD since=0,samples=0,paints=0,uploads=0,maxGap=0;uint64_t readUs=0,maxReadUs=0;DWORD worldFrames=0,maxWorldJobAgeMs=0,maxWorldSourceAgeMs=0;uint64_t worldJobAgeMs=0,worldSourceAgeMs=0;};
static DisplayCounters displayCounters;
// Presentation diagnostics only: do not use these counters to renew data leases.
struct CameraDiagnostics {uint32_t start=0,observed=0,localRefresh=0,holdDrop=0,hwndDrop=0,compositorDrop=0;uint32_t previousPid=0,previousMatch=0;int x=0,y=0;bool valid=false;};
static CameraDiagnostics cameraDiagnostics;
static void critical(const std::wstring& s);
static void logCameraDiagnostics(DWORD now){
 auto&d=cameraDiagnostics;if(!d.start)d.start=now;const DWORD elapsed=now-d.start;if(elapsed<5000)return;
 critical(L"overlay-camera windowMs="+std::to_wstring(elapsed)+L" observedChanges="+std::to_wstring(d.observed)+L" localRefresh="+std::to_wstring(d.localRefresh)+L" holdDrops="+std::to_wstring(d.holdDrop)+L" hwndDrops="+std::to_wstring(d.hwndDrop)+L" compositorDrops="+std::to_wstring(d.compositorDrop)+L" scope=presentation-checks-not-distinct-frames");
 const auto fast=fastworld::host().stats();static fastworld::Statistics priorFast;
 critical(L"overlay-camera-fast moves="+std::to_wstring(fast.moves-priorFast.moves)+L" bitmapUploads="+std::to_wstring(fast.uploads-priorFast.uploads)+
  L" clipUpdates="+std::to_wstring(fast.clips-priorFast.clips)+L" viewportRaces="+std::to_wstring(fast.misses-priorFast.misses)+L" hides="+std::to_wstring(fast.hides-priorFast.hides)+
  L" coalesced="+std::to_wstring(fast.coalesced-priorFast.coalesced)+L" uploadLifetimeMaxUs="+std::to_wstring(fast.uploadMaxUs)+
  L" clipLifetimeMaxUs="+std::to_wstring(fast.clipMaxUs)+L" positionLifetimeMaxUs="+std::to_wstring(fast.positionMaxUs)+
  L" visualCommits="+std::to_wstring(fast.visualCommits-priorFast.visualCommits)+L" hwndMoves="+std::to_wstring(fast.hwndMoves-priorFast.hwndMoves)+
  L" legacyFallbacks="+std::to_wstring(fast.legacyFallbacks-priorFast.legacyFallbacks)+
  L" requestedHz="+std::to_wstring(fast.refreshHz)+L" cameraPublications="+std::to_wstring(fast.cameraPublications-priorFast.cameraPublications)+
  L" cameraChecks="+std::to_wstring(fast.cameraChecks-priorFast.cameraChecks)+L" windowChecks="+std::to_wstring(fast.windowChecks-priorFast.windowChecks)+L" windowMs="+std::to_wstring(elapsed)+
  L" fallbackStage="+std::to_wstring(fast.fallbackStage));priorFast=fast;
 const auto&gpu=gpupresent::displayAdmission;
 static uint64_t prevDeferred=0,prevContextBusy=0,prevPresentBusy=0,prevPresented=0,prevCommits=0;
 const auto deferred=gpu.deferred.load(),contextBusy=gpu.contextBusy.load(),presentBusy=gpu.presentBusy.load(),presented=gpu.presented.load(),commits=gpu.commits.load();
 critical(L"host-display-admission windowMs="+std::to_wstring(elapsed)+L" earlyDeferred="+std::to_wstring(deferred-prevDeferred)+
  L" contextBusy="+std::to_wstring(contextBusy-prevContextBusy)+L" presentBusy="+std::to_wstring(presentBusy-prevPresentBusy)+
  L" presented="+std::to_wstring(presented-prevPresented)+L" visualCommits="+std::to_wstring(commits-prevCommits)+
  L" presentMaxUs="+std::to_wstring(gpu.presentMaxUs.load())+L" commitMaxUs="+std::to_wstring(gpu.commitMaxUs.load())+L" scope=host-only");
 prevDeferred=deferred;prevContextBusy=contextBusy;prevPresentBusy=presentBusy;prevPresented=presented;prevCommits=commits;
 d.start=now;d.observed=d.localRefresh=d.holdDrop=d.hwndDrop=d.compositorDrop=0;
}
static overlayui::Recovery overlayRecovery;
static int labelScalePercent=100,constructionScalePercent=100;
static visual::Motion motion;static visual::LabelView labelViews[MaxLabels];
#include "enemy_clusters.h"
static external::enemies::Frame clusteredEnemies;
static enemyclusters::GroupCache enemyGroups,ownedGroups;
static external::enemies::Frame clusteredOwned;
static visual::LabelView ownedViews[MaxLabels],clusteredOwnedViews[MaxLabels];
static visual::LabelView clusteredEnemyViews[MaxLabels];
static visual::Motion enemyMotion;static Snapshot enemySample{};static visual::LabelView enemyViews[MaxLabels];
static_assert(external::enemies::Maximum<=MaxLabels,"Enemy markers reuse the existing display Motion capacity");
struct EnemyRaster {std::wstring text;ARGB color{};std::unique_ptr<Bitmap> image;};
using EnemyRasterKey=std::tuple<uint32_t,uint32_t,int>;
static std::map<EnemyRasterKey,EnemyRaster> enemyRasters;static uint32_t enemyRasterMatch=0;
static void clearOwnedDisplay(){ownedGroups.clear();clusteredOwned.count=0;}
static void clearEnemyDisplay(){enemyMotion.clear();enemyRasters.clear();enemyGroups.clear();clusteredEnemies.count=0;enemyRasterMatch=0;}
struct LabelRaster {std::wstring text;ARGB color{};float width{};int used{},capacity{},centis{},shield{},frozenCentis{};std::unique_ptr<Bitmap> image;};static std::unordered_map<uint32_t,LabelRaster> labelRasters;
static visual::Motion statusMotion;static visual::LabelView statusViews[MaxLabels];static Snapshot statusSample;
static_assert(external::status::Maximum<=MaxLabels,"Unit status markers share the existing Motion capacity");
static assist::PlayerTestInfo playerChoices[32]{};static int playerChoiceCount;static uint32_t playerChoicesMatch;
static DWORD playerChoicesTick,playerChoicesPid;static std::wstring destructPendingTarget;
static int playerChoicesCurrent=-1;
static constexpr const wchar_t* DestructForeignNotice=L"联机跨所属方自毁需要私有操控队列已接管，或“保留事件所属方”完整就绪；当前条件不满足，本次不会发送。";
static uint64_t techAcknowledgedHash=0;static bool techMode;static bool autoRevealNewMatch=false;static uint32_t autoRevealMatch=0,autoRevealRetry=0,autoRevealDone=0,autoRevealPID=0;
static uint32_t schedulerMode=0,schedulerTarget=0,megaQueueMode=0,objectQueueMode=0;
static HWND schedulerEntryCombo,megaQueueCombo,objectQueueCombo;
static typecatalog::Catalogue savedTypes;static uint32_t catalogueRevision=0;
static typecatalog::WriteState catalogueWrites;
static uint32_t settingsRevision=1;
static bool shiftClickEnabled=true;static int shiftClickMode=0,shiftClickGap=0,shiftSidebarWidth=160,shiftSidebarTop=200;
static bool magnetronMode=false;static WORD magnetronKey;static HWND magnetronCheck,magnetronKeyEdit;
static bool hookAdvanced=true,hookSmartUnload=false,hookEject=false,hookAutoCS=false,diagEnabled=false;
static std::wstring bridgeFailure;static bool gameWindowFromYrpp=false;
static HWND hookChecks[4];static DWORD attachAt=0;static uint32_t paintRevision;static bool keysRegistered;static int scrollY;
static assist::delivery::Queue commandQueue;
static delivery::Item inFlightIntent;
static DWORD lastTechSampleWait;
static uint32_t inFlightMatch=0;static int inFlightRetries=0;static DWORD sentAt=0,lastStallLog=0;
static DWORD commandLatency,selectionLatency,plannerMicros,lastProcessCheck;
static external::ReadSession externalReader;
namespace readtrace=external::readfallback;
static readtrace::CallSites hostReadSites;
static external::TacticalSampler<external::SharedReadView> externalSampler(external::SharedReadView{&externalReader});
static DWORD externalAt,bridgeRetryAt;static int bridgeAttempts;static bool bridgeBlocked;
static const Snapshot* externalData;
static Snapshot externalPublished;static worldframe::Token externalWorldSource;static bool externalSourceConfirmed=false;
// Local presentation generation; distinct even when a new UI setting
// projects the same sealed source in the same game frame.
static uint64_t externalProjectionRevision=0;
static bool ensureBridge();static void mergeExternal();
static bool updatingControls=false;
struct ControlUpdate {bool previous=updatingControls;ControlUpdate(){updatingControls=true;}~ControlUpdate(){updatingControls=previous;}};

// 0=Ra2Tool predefined list, 1=Ra2Tool-style [tech] custom list, 2=legacy all/none.
static int techProfile=0,techImplementation=0;static bool techDirectProduce=false;
static techprofile::Lists ra2CustomTech;
static bool techDefault=true;static std::set<std::string> techExceptions;
static std::set<std::string> profileExceptions[3];
static bool techAllowed(const assist::Type& t){
 if(techImplementation==2)return true;
 bool base=techprofile::allowed(ra2CustomTech,techProfile,t.kind,t.index,techDefault);
 return base != (techExceptions.count(t.id)!=0);
}
static WORD hotkeys[12];static const int actions[]={Repair,CombatSelection,EmptyTransports,DamagedSelection,IdleHarvester,IdleEngineer,IdleTransport,ClearBeacons,RevealMap,SelectIron,SelectChrono,AutoBoard};
static std::vector<int> registeredKeyIDs;
static const wchar_t* labels[]={L"自动维修",L"选择作战单位",L"选择空载运输载具",L"选择受损单位",L"选择空闲矿车",L"选择空闲工程师",L"定位空闲运输载具",L"清除信标",L"高危：地图全开",L"铁幕目标选择",L"超时空目标选择",L"自动装车"};
static const char* iniKeys[]={"Repair","Combat","EmptyTransports","Damaged","IdleHarvester","IdleEngineer","IdleTransport","ClearBeacons","RevealMap","IronCurtain","ChronoSphere","AutoLoad"};
struct Binding{std::string id;WORD key;};static std::vector<Binding> swBindings;
static HWND typeList,typeKey,typeCS,csCheck,csKeyEdit,csStatus,tapEdit,typeIdEdit;
static std::vector<Binding> typeBindings;static std::set<std::string> csUnits;
static HWND advancedKeyEdit,unloadKeyEdit,nativeStatus,ejectCheck,ejectKeyEdit;static WORD advancedKey,unloadKey,ejectKey;static bool ejectMode,removeUnattackedTargetBPenalty=true,disableTargetEarlyStop=true,movingAcquisition=false,expandMovingAcquisitionUnits=false,targetDisguisedUnits=false,deprioritizeMindControlled=false;static int advancedScanHz=10,advancedTargetPriority=0,advancedRangeCells=2;static int pathTimeout=90,veteranPercent=200,elitePercent=300;
static WORD csKey,csHoldKey;static bool csMode,csHoldEnabled,oreMode,buildAnywhereMode;static int doubleMs=350,toastMs=6000;
static HWND oreCheck,oreStatus,anywhereCheck,toastEdit,csHoldCheck,csHoldEdit,detailCheck;
static bool showDetails=false;
static bool repairUnrepairable=false;
static oreconfig::Config oreTypes{};static std::wstring oreMiners=L"HARV,CMIN",oreRefineries=L"GAREFN,NAREFN";
static featuretypes::Config featureTypes{};static std::wstring featureTypeText[featuretypes::Count];static int featureTypeIndex=0;
static uint8_t pendingSelectionTypes[MaxTypes];
static delivery::Item pendingSelection;static bool hasSelection;static uint32_t selectionAck;
static std::atomic<HWND> calculationWindow{nullptr};static std::atomic<DWORD> calculationPID{0};
static void calculationCompleted(){if(HWND window=calculationWindow.load()){const DWORD process=calculationPID.load();if(process)PostMessageW(window,DataMessage,process,0);}}
static void bindCalculations(){calculationPID.store(pid);calculationWindow.store(ui);}
static planner::Task plannerTask;
static asyncwork::Latest<planner::TaskInput,planner::TaskOutput> plannerWorker([](const planner::TaskInput&i){return plannerTask.run(i);},calculationCompleted);
static planner::Statistics plannerState;static uint64_t planningGeneration=1,planningSerial=0;static bool planningBusy=false;
static std::vector<planner::Receipt> plannerReceipts;
static compute::ValueTask<dodgecompute::Input,dodgecompute::Result> dodgeTask(dodgecompute::calculate,calculationCompleted);
static compute::ValueTask<burstcompute::Input,burstcompute::Result> burstTask(burstcompute::calculate,calculationCompleted);
// The sole missile worker owns this scratch; reset never exposes it to the UI.
static missilecompute::Workspace missileWorkspace;
static compute::ValueTask<missilecompute::Input,missilecompute::Result> missileTask([](missilecompute::Input&i){return missilecompute::calculateWithWorkspace(i,missileWorkspace);},calculationCompleted);
static compute::ValueTask<unloadcompute::Input,unloadcompute::Result> unloadTask(unloadcompute::calculate,calculationCompleted);
static compute::ValueTask<compute::LoadInput,compute::LoadResult> loadTask([](compute::LoadInput&i){static auto work=std::make_unique<loading::Workspace>();return compute::load(i,*work);},calculationCompleted);
static compute::ValueTask<compute::RepairInput,compute::RepairResult> repairTask(compute::repair,calculationCompleted);
static void resetPlanning(){calculationWindow.store(nullptr);calculationPID.store(0);++planningGeneration;planningBusy=false;plannerWorker.invalidate();plannerState={};plannerReceipts.clear();plannerMicros=0;dodgeTask.invalidate();burstTask.invalidate();missileTask.invalidate();unloadTask.invalidate();loadTask.invalidate();repairTask.invalidate();}
static long worldRevision=-1;static uint32_t plannerAck;static int submittedPlanFrame;static std::vector<planner::Order> submittedPlan;
static typekeys::Tap typeTap,variantTap,formationTap;
static hotkeyroute::Registry hotkeyRegistry;static hotkeyroute::Pending hotkeyPending;
static int registeredHotkeyMode=0;
struct HotkeyDiagnostics {
 uint32_t messages=0,sampled=0,actions=0,blocked=0,fallbacks=0,queued=0,dialogHandled=0,traceDropped=0;
 DWORD lastError=0;
 std::vector<WORD> occupied;
};
static HotkeyDiagnostics hotkeyDiagnostics;
static hotkeydiagnostic::Monitor hotkeyInputMonitor;
static uint32_t hotkeyBindingRevision=0;
static std::wstring hotkeyDiagnosticState();
static pointerinput::PendingMatches pointerMatches;
static std::wstring infantryEntryResult;static uint32_t infantryEntryResultMatch=0;
static void serviceHotkeyBatch();
static uint32_t commandMatch();
static bool formationInputOwns(){return shared&&inputownership::ownsFormation(shared->formationPreview.active,shared->formationPreview.match,commandMatch(),shared->formationConsumedUntil,sampleClock(shared));}
static bool formationHotkey(WORD);
static AdditionalSettings extra;static HWND extraControls[ExtraControlCount];
static bool debugPageActive=false;static void updateDebugEntries(bool force=false);
static std::unordered_map<std::string,cooperative::Quota> targetQuotas;static std::vector<std::string> quotaTypeIDs;
static uint32_t cooperativeDelivered=0,cooperativeReceipt=0;
static cooperative::Request cooperativePending{},cooperativeSourcePool{};
static std::vector<cooperative::Assignment> submittedCooperative,acceptedCooperative,processedCooperative;
static bool retryCooperative=false;
static bool saveAdditionalSettings();static uint32_t additionalFlags();static void syncAdditional();static void serviceCooperative();static void servicePointer(std::optional<external::display::State>* display);static void fillExtraTypes(bool force);
static void changedSetting();static void syncSecondaryLayoutControls();
static void syncSettingDependencies(bool force=false,bool immediate=false);
static void readSnapshot();static void syncTypeConfig();static void fillTypeBindings(bool force=false);static void typeBindingFields();
static std::wstring path(const wchar_t*s){return root+L"\\"+s;}static std::wstring wide(const char*s){std::wstring w;while(*s)w+=wchar_t((unsigned char)*s++);return w;}
static std::wstring hoverHelp;
static void setConsoleFeedback(HWND control,const std::wstring&text);
static void setConsoleTooltip(HWND control,const std::wstring&text);
static void updateConsoleFoldErrors();
static void setConsoleRuntimeError(HWND control,bool failed){
#ifdef RA2_CONSOLE_WEBVIEW2
 if(!control)return;
 const bool prior=GetPropW(control,L"RA2.Console.RuntimeError")!=nullptr;
 if(prior==failed)return;
 if(failed)SetPropW(control,L"RA2.Console.RuntimeError",reinterpret_cast<HANDLE>(1));
 else RemovePropW(control,L"RA2.Console.RuntimeError");
#else
 (void)control;(void)failed;
#endif
}
static uint64_t attachAttempts=0;
static bool secondaryDisplayRequested();
// Read the actual label rather than retaining an HWND-keyed cache across
// console recreation. Only short, non-editable display captions use this.
static void setDisplayCaption(HWND control,const wchar_t*text){
 if(!control||!text)return;
 wchar_t current[256]{};
 const int length=GetWindowTextW(control,current,256);
 // A full buffer may be truncated. Never suppress an update in that case.
 if(length>=0&&length<255&&lstrcmpW(current,text)==0)return;
 SetWindowTextW(control,text);
}
static void setStatus(const std::wstring&s){if(statusText!=s){statusText=s;if(hoverHelp.empty())SetWindowTextW(statusLabel,s.c_str());}}
static bool activeToast(DWORD now){if(toastActive&&int32_t(now-toastUntil)>=0)toastActive=false;return toastActive;}
static void notify(const std::wstring&s){toast=s;toastUntil=GetTickCount()+DWORD(toastMs);toastActive=true;setStatus(s);}
static void diag(const std::wstring &s){
 if(!diagEnabled||root.empty())return;
 autolog::ErrorGuard error;
 std::wstring line=L"["+std::to_wstring(GetTickCount())+L"] "+s+L"\r\n";
 int size=WideCharToMultiByte(CP_UTF8,0,line.c_str(),int(line.size()),nullptr,0,nullptr,nullptr);
 if(size<=0)return;
 std::string data(size,'\0');
 if(!WideCharToMultiByte(CP_UTF8,0,line.c_str(),int(line.size()),data.data(),size,nullptr,nullptr))return;
 std::lock_guard<std::mutex> lock(autolog::state().mutex);
 autolog::append(path(L"Assist-debug.log"),data,8*1024*1024);
}
static void critical(const std::wstring& s){autolog::write(s);diag(s);}
static std::wstring hex32(DWORD value);
static featurediag::Tracker hostFeatureDiag;
static featurediag::Effects hostFeatureEffects(){
 featurediag::Effects effects;
 effects.liveReads=externalReader.totalRemoteCalls;effects.sampleReads=externalReader.totalSealedHits;
 effects.readFailures=externalReader.totalRemoteFailures;effects.readBytes=externalReader.totalRemoteRequestedBytes;
 return effects;
}
#define HOST_FEATURE_MEASURE(stage, expression) hostFeatureDiag.run(featurediag::stage,[&](){return (expression);},hostFeatureEffects)
static void logFeatureReport(const wchar_t* domain,const featurediag::Report& report){
 const bool host=wcscmp(domain,L"host")==0;
 std::wstring lines=std::wstring(L"feature-window domain=")+domain+L" match="+std::to_wstring(report.match)+
  L" serial="+std::to_wstring(report.serial)+L" intervalMs="+std::to_wstring(report.intervalMs)+
  L" sourceTick="+std::to_wstring(report.tick)+L" interrupted="+std::to_wstring(report.interrupted)+
  (host?L" readScope=host-externalReader bytes=remote-requested":L" readScope=runtime-checked bytes=successful");
 for(unsigned i=0;i<featurediag::Count;++i){
  const auto&r=report.rows[i];if(!r.calls)continue;
  lines+=std::wstring(L"\r\nfeature domain=")+domain+L" name="+featurediag::Names[i]+
   L" match="+std::to_wstring(report.match)+L" firstFrame="+std::to_wstring(r.firstFrame)+L" lastFrame="+std::to_wstring(r.lastFrame)+
   L" calls="+std::to_wstring(r.calls)+L" sameFrameCalls="+std::to_wstring(r.sameFrameCalls)+
   L" totalUs="+std::to_wstring(r.totalUs)+L" avgUs="+std::to_wstring(r.totalUs/r.calls)+L" maxUs="+std::to_wstring(r.maxUs)+
   L" liveReads="+std::to_wstring(r.liveReads)+L" sampleReads="+std::to_wstring(r.sampleReads)+L" readFailures="+std::to_wstring(r.readFailures)+
   L" readBytes="+std::to_wstring(r.readBytes)+L" trueResults="+std::to_wstring(r.trueResults)+L" falseResults="+std::to_wstring(r.falseResults)+
   L" positiveResults="+std::to_wstring(r.positiveResults)+L" zeroResults="+std::to_wstring(r.zeroResults)+L" negativeResults="+std::to_wstring(r.negativeResults)+
   L" submitted="+std::to_wstring(r.sent)+L" queued="+std::to_wstring(r.queued)+L" rejected="+std::to_wstring(r.rejected)+L" observed="+std::to_wstring(r.observed);
 }
 diag(lines);
}
static void runtimeSpikeDiagnostic(DWORD now){
 static DWORD lastAt=0;
 static uint32_t owner=0,pid=0,seen[runtimespike::ReportSlots]{};
 if(!shared){owner=pid=0;return;}
 if(owner!=shared->owner||pid!=shared->pid){
  owner=shared->owner;pid=shared->pid;lastAt=0;for(auto&serial:seen)serial=0;
 }
 if(DWORD(now-lastAt)<500)return;lastAt=now;
 wchar_t name[64];runtimespike::mapName(name,pid,owner);
 HANDLE mapping=OpenFileMappingW(FILE_MAP_READ,FALSE,name);if(!mapping)return;
 const auto*wire=static_cast<const runtimespike::Wire*>(MapViewOfFile(mapping,FILE_MAP_READ,0,0,sizeof(runtimespike::Wire)));
 runtimespike::Report report;const bool valid=wire&&runtimespike::readReport(wire,report);
 if(wire)UnmapViewOfFile(wire);CloseHandle(mapping);if(!valid)return;
 for(unsigned i=0;i<runtimespike::ReportSlots;++i){
  const auto&w=report.slots[i];
  // Close a stopped/paused dispatch window too, even when there is no more
  // work to roll it forward. Each retained window is logged exactly once.
  if(!w.serial||!w.slow4||w.serial==seen[i]||
     (!w.sealed&&DWORD(now-w.started)<runtimespike::WindowMs+500))continue;
  seen[i]=w.serial;const auto&p=w.peak;const auto&c=p.context;
  std::wstring line=L"runtime-spike match="+std::to_wstring(c.match)+L" frame="+std::to_wstring(c.frame)+
   L" peakTick="+std::to_wstring(c.tick)+L" windowMs="+std::to_wstring(DWORD(w.observed-w.started))+
   L" callbacks="+std::to_wstring(w.calls)+L" over4ms="+std::to_wstring(w.slow4)+L" over8ms="+std::to_wstring(w.slow8)+
   L" over16ms="+std::to_wstring(w.slow16)+L" peakUs="+std::to_wstring(p.totalUs)+L" unattributedUs="+std::to_wstring(p.unattributedUs)+
   L" interrupted="+std::to_wstring(p.interrupted)+L" request="+std::to_wstring(c.request)+L" command="+std::to_wstring(c.command)+
   L" inputEdge="+std::to_wstring(c.inputEdge)+L" indexedUnits="+std::to_wstring(c.indexedUnits)+L" nativeTasks="+std::to_wstring(c.nativeTasks);
  for(const auto&stage:p.top)if(stage.us)line+=std::wstring(L" ")+runtimespike::stageName(stage.stage)+L"Us="+std::to_wstring(stage.us);
  critical(line);
 }
}
static void featureDiagnostic(DWORD now){
 runtimeSpikeDiagnostic(now);
 static DWORD lastAt=0,lastSourceTick=0;static uint32_t lastOwner=0,lastPid=0,lastMatch=0,lastSerial=0;
 if(!diagEnabled){hostFeatureDiag.stop();lastOwner=lastPid=lastMatch=lastSerial=lastSourceTick=0;return;}
 if(hostFeatureDiag.due(now)){featurediag::Report report;hostFeatureDiag.take(now,report);logFeatureReport(L"host",report);}
 if(!shared)return;
 if(DWORD(now-lastAt)<500)return;lastAt=now;
 if(lastOwner!=shared->owner||lastPid!=shared->pid){lastOwner=shared->owner;lastPid=shared->pid;lastMatch=lastSerial=lastSourceTick=0;}
 wchar_t name[64];featurediag::mapName(name,shared->pid,shared->owner);
 HANDLE mapping=OpenFileMappingW(FILE_MAP_READ,FALSE,name);if(!mapping)return;
 const auto* wire=static_cast<const featurediag::Wire*>(MapViewOfFile(mapping,FILE_MAP_READ,0,0,sizeof(featurediag::Wire)));
 featurediag::Report report;const bool valid=wire&&featurediag::readReport(wire,report);
 if(wire)UnmapViewOfFile(wire);CloseHandle(mapping);
 if(!valid||DWORD(now-report.tick)>5000||(lastMatch==report.match&&lastSerial==report.serial&&lastSourceTick==report.tick))return;
 if(lastMatch==report.match&&lastSerial&&report.serial>lastSerial+1)
  diag(L"feature-window-gap domain=runtime lost="+std::to_wstring(report.serial-lastSerial-1));
 lastMatch=report.match;lastSerial=report.serial;lastSourceTick=report.tick;logFeatureReport(L"runtime",report);
 diag(L"feature-state flags="+std::to_wstring(shared->flags)+L" computeApplied="+std::to_wstring(shared->computeApplied)+
  L" runtimeTracking="+std::to_wstring(shared->runtimeTracking)+L" plannerTracking="+std::to_wstring(shared->plannerTracking)+
  L" graphSerial="+std::to_wstring(shared->worldSampleSerial)+L" graphFrame="+std::to_wstring(shared->worldSampleFrame)+
  L" graphReuseHits="+std::to_wstring(shared->sampling.reuseHits)+L" indexUnavailable="+std::to_wstring(shared->sampling.indexUnavailable)+
  L" graphAttempts="+std::to_wstring(shared->sampling.syncGraphAttempts)+L" graphCompleted="+std::to_wstring(shared->sampling.syncGraphCompleted)+
  L" graphBlockers="+hex32(shared->reservedAssist91Tail)+
  L" loadMode="+std::to_wstring(shared->loadMode)+L" dodgeEnabled="+std::to_wstring(shared->dodgeEnabled)+
  L" missileEnabled="+std::to_wstring(shared->missileEnabled)+L" minerDefenseEnabled="+std::to_wstring(shared->minerDefenseEnabled)+
  L" bombBoardEnabled="+std::to_wstring(shared->bombBoardEnabled));
}
static const wchar_t* runtimeStage(LONG stage){
 switch(stage){
 case runtime::CallbackSeen:return L"callback-seen";case runtime::Connected:return L"connected";
 case runtime::EntryRejected:return L"entry-rejected";case runtime::LegacyRuntime:return L"legacy-DLL-loaded";
 case runtime::ControllerBusy:return L"other-controller-alive";case runtime::OwnerOpenFailed:return L"owner-open-failed";
 case runtime::OwnerNotAlive:return L"owner-not-alive";case runtime::WatchdogPinFailed:return L"watchdog-pin-failed";
 case runtime::WatchdogTimerFailed:return L"watchdog-timer-failed";case runtime::MappingFailed:return L"mapping-failed";
 default:return L"no-reported-callback";
 }
}
static std::wstring hex32(DWORD value){wchar_t out[16];swprintf(out,16,L"0x%08X",unsigned(value));return out;}
struct StartupProbeDiagnosticCache {DWORD pid=0;uint64_t generation=0;std::wstring fingerprint;bool modulesPending=false;DWORD moduleError=0;};
static StartupProbeDiagnosticCache startupProbeDiagnosticCache[2];
static void resetStartupProbeDiagnostics(){for(auto&cache:startupProbeDiagnosticCache)cache={};}
static const wchar_t* startupProbeDependency(uint32_t address){
 switch(startupdependency::dependency(address)){
 case startupdependency::Dependency::ClearBeacons:return L"optional-ClearBeacons feature=清除信标";
 case startupdependency::Dependency::Reveal:return L"optional-Reveal feature=原生全图";
 case startupdependency::Dependency::LocalNative:return L"local-native feature=原生功能局部依赖";
 case startupdependency::Dependency::Unused:return L"unused-native feature=无直接调用的历史入口";
 default:return L"Core";
 }
}
static std::wstring startupProbeTargetRegion(DWORD target,HANDLE query,DWORD queryError){
 MEMORY_BASIC_INFORMATION region{};
 if(!query||VirtualQueryEx(query,reinterpret_cast<LPCVOID>(uintptr_t(target)),&region,sizeof region)!=sizeof region)
  return L" targetQuery=unavailable Win32="+std::to_wstring(query?GetLastError():queryError);
 const wchar_t*type=region.Type==MEM_IMAGE?L"MEM_IMAGE":region.Type==MEM_PRIVATE?L"MEM_PRIVATE":region.Type==MEM_MAPPED?L"MEM_MAPPED":L"none";
 const wchar_t*state=region.State==MEM_COMMIT?L"MEM_COMMIT":region.State==MEM_RESERVE?L"MEM_RESERVE":region.State==MEM_FREE?L"MEM_FREE":L"unknown";
 return std::wstring(L" targetType=")+type+L" targetState="+state+L" targetProtect="+hex32(region.Protect)+
  L" targetAllocationProtect="+hex32(region.AllocationProtect)+L" targetAllocationBase="+hex32(DWORD(uintptr_t(region.AllocationBase)))+
  L" targetRegionBase="+hex32(DWORD(uintptr_t(region.BaseAddress)))+L" targetRegionSize="+std::to_wstring(uint64_t(region.RegionSize));
}
static std::wstring startupProbeTargetModule(DWORD target,const std::vector<MODULEENTRY32W>&modules,DWORD error){
 if(error)return L" targetModule=unavailable Win32="+std::to_wstring(error);
 for(const auto&entry:modules){const uint64_t base=uint64_t(uintptr_t(entry.modBaseAddr));
  if(uint64_t(target)>=base&&uint64_t(target)-base<entry.modBaseSize){
   std::wstring name=entry.szModule;const auto slash=name.find_last_of(L"\\/");if(slash!=std::wstring::npos)name.erase(0,slash+1);
   return L" targetModule="+name+L" targetRva="+hex32(DWORD(uint64_t(target)-base));
  }
 }
 return L" targetModule=not-in-module-snapshot";
}
static void logStartupProbeDifferences(bool optionalOnly){
 autolog::ErrorGuard errorGuard;
 struct Evidence {std::wstring text;DWORD target=0;bool jump=false;};
 std::vector<Evidence> evidence;std::wstring fingerprint;unsigned differences=0,unreadable=0;
 HANDLE query=nullptr;bool queryAttempted=false;DWORD queryError=0;
 for(const auto&s:Signatures){
  if((!startupdependency::requiredAtStartup(s.address))!=optionalOnly)continue;
  Evidence item;item.text=L" pid="+std::to_wstring(pid)+L" dependency="+startupProbeDependency(s.address)+L" site="+hex32(s.address);
  uint8_t actual[12]{};
  if(!externalReader.readFresh(s.address,actual,s.length)){
   ++unreadable;item.text=L"startup-probe-unreadable"+item.text+L" Win32="+std::to_wstring(externalReader.lastReadError);
  }else if(memcmp(actual,s.bytes,s.length)){
   ++differences;std::wstring expected,found;wchar_t byte[4];
   for(unsigned j=0;j<s.length;++j){swprintf(byte,4,L"%02X",unsigned(s.bytes[j]));expected+=byte;swprintf(byte,4,L"%02X",unsigned(actual[j]));found+=byte;}
   item.text=L"startup-probe-byte-difference"+item.text+L" expected="+expected+L" actual="+found;
   if(s.length>=5&&actual[0]==0xE9){
    DWORD displacement=0;memcpy(&displacement,actual+1,sizeof displacement);item.target=DWORD(s.address)+5u+displacement;item.jump=true;
    if(!queryAttempted){queryAttempted=true;query=OpenProcess(PROCESS_QUERY_INFORMATION,FALSE,pid);if(!query)queryError=GetLastError();}
    item.text+=L" jump=E9 target="+hex32(item.target)+startupProbeTargetRegion(item.target,query,queryError);
   }
  }else continue;
  fingerprint+=item.text+L"\n";evidence.push_back(std::move(item));
 }
 if(query)CloseHandle(query);
 auto&cache=startupProbeDiagnosticCache[optionalOnly?1:0];const uint64_t generation=externalReader.generation();
 const bool sameIdentity=cache.pid==pid&&cache.generation==generation;
 const bool retryModules=sameIdentity&&cache.fingerprint==fingerprint&&cache.modulesPending;
 if(sameIdentity&&cache.fingerprint==fingerprint&&!retryModules)return;
 if(!sameIdentity){cache.modulesPending=false;cache.moduleError=0;}
 const bool hadEvidence=sameIdentity&&!cache.fingerprint.empty();cache.pid=pid;cache.generation=generation;cache.fingerprint=std::move(fingerprint);
 if(evidence.empty()&&!hadEvidence)return;
 // Metadata is evidence only. The host does not evaluate the in-process
 // MRGA replacement-body compatibility guard or authorize either command.
 std::vector<MODULEENTRY32W> modules;DWORD moduleError=0;
 if(std::any_of(evidence.begin(),evidence.end(),[](const Evidence&item){return item.jump;})){
  HANDLE snapshot=CreateToolhelp32Snapshot(TH32CS_SNAPMODULE|TH32CS_SNAPMODULE32,pid);
  if(snapshot==INVALID_HANDLE_VALUE)moduleError=GetLastError();
  else{MODULEENTRY32W entry{};entry.dwSize=sizeof entry;
   if(Module32FirstW(snapshot,&entry))do{modules.push_back(entry);if(modules.size()>=256)break;}while(Module32NextW(snapshot,&entry));
   else moduleError=GetLastError();
   CloseHandle(snapshot);
  }
 }
 const bool repeatedModuleFailure=retryModules&&moduleError&&moduleError==cache.moduleError;
 cache.modulesPending=moduleError!=0;cache.moduleError=moduleError;
 if(repeatedModuleFailure)return;
 critical(L"startup-probe-dependencies pid="+std::to_wstring(pid)+L" scope="+(optionalOnly?L"optional":L"core")+
  L" byteDifferences="+std::to_wstring(differences)+L" unreadable="+std::to_wstring(unreadable)+L" compatibility=host-not-evaluated");
 for(auto&item:evidence){if(item.jump)item.text+=startupProbeTargetModule(item.target,modules,moduleError);critical(item.text);}
}
static void logLoadedGameModules(){
 autolog::ErrorGuard error;
 HANDLE snapshot=CreateToolhelp32Snapshot(TH32CS_SNAPMODULE|TH32CS_SNAPMODULE32,pid);
 if(snapshot==INVALID_HANDLE_VALUE){autolog::write(L"game-modules unavailable Win32="+std::to_wstring(GetLastError()));return;}
 MODULEENTRY32W entry{};entry.dwSize=sizeof entry;std::wstring line=L"game-modules pid="+std::to_wstring(pid)+L" names-and-bases=";
 unsigned count=0;if(Module32FirstW(snapshot,&entry))do{if(++count>64){line+=L" [truncated]";break;}
  line+=std::wstring(entry.szModule)+L"@"+hex32(DWORD(uintptr_t(entry.modBaseAddr)))+L";";
 }while(Module32NextW(snapshot,&entry));CloseHandle(snapshot);autolog::write(line);
}
// Formatting/UTF-8 conversion/rotating file I/O belong to a single Host
// background writer. The collector retains bounded pending evidence while
// that writer is busy; the UI never builds a multi-megabyte log string.
struct DependencyLogRequest {DWORD tick;std::wstring file;bool diagnostic;std::vector<std::wstring> producer;};
struct DependencyLogResult {};
static std::atomic<bool> dependencyWriterBusy{false};
static asyncwork::Latest<DependencyLogRequest,DependencyLogResult> dependencyWriter([](const DependencyLogRequest&r){
 struct Release {~Release(){dependencyWriterBusy.store(false,std::memory_order_release);}} release;
 static std::wstring chunk;static std::string bytes;chunk.clear();
 constexpr size_t ChunkChars=128*1024;chunk.reserve(ChunkChars);bytes.reserve(ChunkChars*2);
 size_t records=0;uint64_t writtenBytes=0;bool written=true;
 const auto prefix=L"tick="+std::to_wstring(r.tick)+L" ";
 auto flush=[&]{
  if(chunk.empty())return;
  const int n=WideCharToMultiByte(CP_UTF8,0,chunk.data(),int(chunk.size()),nullptr,0,nullptr,nullptr);
  if(n<=0){written=false;chunk.clear();return;}
  bytes.resize(size_t(n));
  const bool ok=WideCharToMultiByte(CP_UTF8,0,chunk.data(),int(chunk.size()),bytes.data(),n,nullptr,nullptr)==n&&
   autolog::append(r.file,bytes,64ll*1024*1024);
  written=written&&ok;if(ok)writtenBytes+=size_t(n);chunk.clear();
 };
 auto line=[&](const std::wstring&value){
  if(chunk.size()+prefix.size()+value.size()+2>ChunkChars)flush();
  chunk+=prefix;chunk+=value;chunk+=L"\r\n";++records;
 };
 external::displayaudit::collector().drain(line);
 for(const auto&entry:r.producer)line(entry);
 flush();
 if(records)autolog::write(L"display-dependency-file records="+std::to_wstring(records)+
  L" bytes="+std::to_wstring(writtenBytes)+L" written="+std::to_wstring(written)+
  L" diagnostic="+std::to_wstring(r.diagnostic)+L" worker=async");
 return std::make_shared<const DependencyLogResult>();
});
static void logHostCameoHealth(DWORD now);
static void logSamplingHealth(DWORD now){
 logHostCameoHealth(now);
 static DWORD producerLogAt=0;
 if(pid&&(!producerLogAt||DWORD(now-producerLogAt)>=5000)){
  producerLogAt=now;
  const bool canDrain=!dependencyWriterBusy.load(std::memory_order_acquire);
  std::vector<std::wstring> producerLines;
  const auto dependencyLog=[&](std::wstring line){producerLines.push_back(std::move(line));};
  static worldframe::artwork::Reader artAudit;
  worldframe::ViewportFrame auditViewport;
  if(externalReader.displayViewport(incoming.match,auditViewport)){
   if(canDrain)artAudit.drainReports(auditViewport.world,[&](const worldframe::artwork::Report&r,uint32_t revision){
    const auto k=unsigned(r.root.kind);
    if(r.result==worldframe::artwork::Result::SlowJob){
     dependencyLog(L"artwork-producer-slow-job pid="+std::to_wstring(pid)+L" match="+std::to_wstring(auditViewport.world.match)+
      L" revision="+std::to_wstring(revision)+L" kind="+(k<worldframe::artwork::KindCount?worldframe::artwork::kindNames[k]:L"unknown")+
      L" root="+hex32(r.root.address)+L" detail="+hex32(r.root.second)+L" durationMs="+std::to_wstring(r.failedBytes)+
      L" attempt="+std::to_wstring(r.attempts));
     return;
    }
    if(r.result==worldframe::artwork::Result::ValidationRetired){
     dependencyLog(L"artwork-rotation-trigger pid="+std::to_wstring(pid)+L" match="+std::to_wstring(auditViewport.world.match)+L" revision="+std::to_wstring(revision)+
      L" reason=leaf-repair-rejected-or-structural-change kind="+(k<worldframe::artwork::KindCount?worldframe::artwork::kindNames[k]:L"unknown")+
      L" root="+hex32(r.root.address)+L" detail="+hex32(r.root.second)+L" address="+hex32(r.failedAddress)+L" bytes="+std::to_wstring(r.failedBytes));
     return;
    }
    const wchar_t* event=r.result==worldframe::artwork::Result::Repaired?L"artwork-producer-local-repair":r.result==worldframe::artwork::Result::ValidationRetired?L"artwork-producer-validation-retire":r.result==worldframe::artwork::Result::LocalInvalidated?L"artwork-producer-local-invalidate":r.result==worldframe::artwork::Result::IniDomainInvalidated?L"artwork-producer-ini-domain-invalidate":r.result==worldframe::artwork::Result::ArchiveDomainInvalidated?L"artwork-producer-mix-domain-invalidate":r.result==worldframe::artwork::Result::StringsDomainInvalidated?L"artwork-producer-csf-domain-invalidate":L"artwork-producer-miss";
    dependencyLog(std::wstring(event)+L" pid="+std::to_wstring(pid)+L" match="+std::to_wstring(auditViewport.world.match)+
     L" revision="+std::to_wstring(revision)+L" kind="+(k<worldframe::artwork::KindCount?worldframe::artwork::kindNames[k]:L"unknown")+
     L" root="+hex32(r.root.address)+L" detail="+hex32(r.root.second)+L" status="+std::to_wstring(unsigned(r.result))+
     L" attempts="+std::to_wstring(r.attempts)+L" readAddress="+hex32(r.failedAddress)+L" bytes="+std::to_wstring(r.failedBytes));
   });
   worldframe::artwork::Progress progress;
   std::wstring report=L"artwork-producer-audit revision="+std::to_wstring(artAudit.revision())+L" overflow="+std::to_wstring(artAudit.reportOverflow());
   if(artAudit.progress(progress)){
    report+=L" pending="+std::to_wstring(progress.pending)+L" entries="+std::to_wstring(progress.entries)+L" bytes="+std::to_wstring(progress.bytes);
    for(unsigned k=0;k<worldframe::artwork::KindCount;++k)
     report+=L" "+std::wstring(worldframe::artwork::kindNames[k])+L"="+std::to_wstring(progress.ready[k])+L"/"+std::to_wstring(progress.discovered[k])+L"/"+std::to_wstring(progress.failed[k]);
   }
   autolog::write(report);
  }else if(!pid)artAudit.close();
  if(canDrain){
   dependencyWriterBusy.store(true,std::memory_order_release);
   try{dependencyWriter.submit({now,path(L"logs\\DisplayDependencies.log"),external::displayaudit::diagnosticEnabled(),std::move(producerLines)});}
   catch(...){dependencyWriterBusy.store(false,std::memory_order_release);autolog::write(L"display-dependency-file worker-submit-failed");}
  }
  const auto uploads=overlaycompositor::host().uploadStatistics();
  if(uploads.requestedHz)autolog::write(L"overlay-upload requestedHz="+std::to_wstring(uploads.requestedHz)+L" effectiveHz="+std::to_wstring(uploads.effectiveHz)+
   L" monitorHz="+std::to_wstring(uploads.monitorHz)+L" completed="+std::to_wstring(uploads.count)+L" composes="+std::to_wstring(uploads.composes)+
   L" copiedPixels="+std::to_wstring(uploads.copiedPixels)+L" deferredBeforeCompose="+std::to_wstring(uploads.deferredBeforeCompose)+
   L" contextDiscards="+std::to_wstring(uploads.contextDiscards)+L" lateCompletePresented="+std::to_wstring(uploads.lateCompletePresented)+
   L" failures="+std::to_wstring(uploads.failures)+L" scope=context-lifetime;HWND-not-vblank");
  external::radar::SharedSceneProvider<external::ProcessReader>::Statistics sceneStats;
  if(external::radar::sharedSceneProvider<external::ProcessReader>().tryStatistics(sceneStats)){
   autolog::write(L"shared-scene-work attempts="+std::to_wstring(sceneStats.attempts)+L" captures="+std::to_wstring(sceneStats.captures)+
    L" reused="+std::to_wstring(sceneStats.reused)+L" deferred="+std::to_wstring(sceneStats.deferred)+
    L" failed="+std::to_wstring(sceneStats.failed)+L" contextReads="+std::to_wstring(sceneStats.contextReads)+
    L" contextReused="+std::to_wstring(sceneStats.contextReused)+L" sameTokenDeferred="+std::to_wstring(sceneStats.sameTokenDeferred)+
    L" upgrades="+std::to_wstring(sceneStats.upgrades)+L" scope=host-lifetime");
  }
  for(bool tactical:{false,true}){worldframe::DisplayHealth h;if(!externalReader.displayProducerHealth(tactical,h))continue;
   autolog::write(L"display-producer lane="+std::wstring(tactical?L"tactical":L"scene")+L" pid="+std::to_wstring(pid)+
    L" match="+std::to_wstring(h.match)+L" stage="+worldframe::displayStageName(h.stage)+L" frame="+std::to_wstring(h.frame)+
    L" attempts="+std::to_wstring(h.attempts)+L" captured="+std::to_wstring(h.captured)+L" published="+std::to_wstring(h.published)+
    L" failures="+std::to_wstring(h.failures)+L" consecutive="+std::to_wstring(h.consecutive)+L" maxConsecutive="+std::to_wstring(h.maxConsecutive)+
    L" blocked="+std::to_wstring(h.blocked)+L" lastSuccessAgoMs="+std::to_wstring(h.lastSuccess?std::max<int32_t>(0,int32_t(now-h.lastSuccess)):0)+L" neverPublished="+std::to_wstring(!h.lastSuccess)+
    L" maxGapMs="+std::to_wstring(h.maxGapMs)+L" updatedAgoMs="+std::to_wstring(std::max<int32_t>(0,int32_t(now-h.updated)))+
    L" captureMs="+std::to_wstring(h.captureMs)+L" modelMs="+std::to_wstring(h.modelMs)+L" publishMs="+std::to_wstring(h.publishMs)+
    L" calls="+std::to_wstring(h.calls)+L" readBytes="+std::to_wstring(h.readBytes)+L" pages="+std::to_wstring(h.pages)+L" budgetLevel="+std::to_wstring(h.budgetLevel)+
    L" missingGroups="+hex32(h.missingGroups)+L" firstModelReadFailure="+hex32(h.firstModelReadFailure)+L" profile="+hex32(h.profile)+
    L" sceneWorkMs="+std::to_wstring(h.sceneWorkMs)+L" scenePeriodMs="+std::to_wstring(h.scenePeriodMs)+
    L" artBudgetMs="+std::to_wstring(h.artBudgetMs)+L" artLoadMs="+std::to_wstring(h.artLoadMs)+L" artVerifyMs="+std::to_wstring(h.artVerifyMs)+
    L" artPasses="+std::to_wstring(h.artPasses)+L" artOverruns="+std::to_wstring(h.artOverruns)+L" artMaxMs="+std::to_wstring(h.artMaxMs)+
    L" artLoadTotalMs="+std::to_wstring(h.artLoadTotalMs)+L" artVerifyTotalMs="+std::to_wstring(h.artVerifyTotalMs));
   worldframe::DisplayImportStats imported;
   if(externalReader.tryDisplayImportStats(tactical,imported))
    autolog::write(L"display-import lane="+std::wstring(tactical?L"tactical":L"scene")+L" pid="+std::to_wstring(pid)+
     L" match="+std::to_wstring(imported.match)+L" attempts="+std::to_wstring(imported.attempts)+L" accepted="+std::to_wstring(imported.accepted)+
     L" races="+std::to_wstring(imported.races)+L" lastUs="+std::to_wstring(imported.lastUs)+L" maxUs="+std::to_wstring(imported.maxUs)+
     L" totalUs="+std::to_wstring(imported.totalUs)+L" bytes="+std::to_wstring(imported.bytes)+
     L" baseImports="+std::to_wstring(imported.baseImports)+L" baseBytes="+std::to_wstring(imported.baseBytes)+
     L" baseReused="+std::to_wstring(imported.baseReused)+L" deltaReused="+std::to_wstring(imported.deltaReused)+
     L" baseGrowths="+std::to_wstring(imported.baseGrowths)+L" deltaGrowths="+std::to_wstring(imported.deltaGrowths)+
     L" baseGrowthBytes="+std::to_wstring(imported.baseGrowthBytes)+L" deltaGrowthBytes="+std::to_wstring(imported.deltaGrowthBytes)+
     L" deltaBytes="+std::to_wstring(imported.deltaBytes)+L" sharedPages="+std::to_wstring(imported.sharedPages)+L" dynamicPages="+std::to_wstring(imported.dynamicPages)+
     L" reuseHits="+std::to_wstring(imported.reuseHits)+L" preflightRejects="+std::to_wstring(imported.preflightRejects)+
     L" discardedImportBytes="+std::to_wstring(imported.discardedImportBytes)+L" dynamicSharedPages="+std::to_wstring(imported.dynamicSharedPages)+L" dynamicSavedBytes="+std::to_wstring(imported.dynamicSavedBytes)+
     L" tacticalPayloadBytes="+std::to_wstring(imported.tacticalPayloadBytes)+L" tacticalWriteBytes="+std::to_wstring(imported.tacticalWriteBytes)+
     L" tacticalReuseHits="+std::to_wstring(imported.tacticalReuseHits));
  }
 }
 // Host only: no game-memory I/O, no file write on the native callback,
 // no per-frame strings or sampling-thread mutex. Seqlock ensures the
 // sampleFrame/pages/reads/bytes/serial fields describe one publication.
 static samplinglog::Monitor monitor;
 if(!shared||incoming.status!=1||!pid){monitor.reset();return;}
 samplinglog::Input input{};
 input.pid=pid;input.match=incoming.match;input.tick=now;
 input.controlFrame=incoming.frame;input.controlUs=incoming.controlMicros;
 input.scanUs=incoming.scanMicros;input.worldUs=incoming.worldMicros;
 bool coherent=false;
 for(unsigned n=0;n<3;++n){
  const LONG before=shared->worldSampleSeq;
  if(before&1)continue;
  MemoryBarrier();
  input.serial=shared->worldSampleSerial;
  input.sampleFrame=shared->worldSampleFrame;
  input.pages=shared->worldSamplePages;
  input.reads=shared->worldSampleReads;
  input.bytes=shared->worldSampleBytes;
  MemoryBarrier();
  const LONG after=shared->worldSampleSeq;
  if(before==after&&!(after&1)){coherent=true;break;}
 }
 if(!coherent)return; // IPC publication is currently incomplete; retry later.
 input.failures=shared->worldSampleFailures;
 samplinglog::Summary summary{};
 // These are cumulative counters of this one Host ProcessReader session.
 // Other independent Host tasks have their own sessions and are not counted.
 static uint64_t previousRemoteCalls=0,previousRemoteBytes=0,
                 previousRemoteFailures=0,previousSealedHits=0;
 static decltype(externalReader.remoteBySource) previousSources{};
 static readtrace::Totals previousSites{};
 static decltype(externalReader.displayMisses) previousDisplay{};
 const auto beginReaderWindow=[&]{
  previousRemoteCalls=externalReader.totalRemoteCalls;
  previousRemoteBytes=externalReader.totalRemoteRequestedBytes;
  previousRemoteFailures=externalReader.totalRemoteFailures;
  previousSealedHits=externalReader.totalSealedHits;
  previousSources=externalReader.remoteBySource;
  previousSites=externalReader.readFallback.totals;
  previousDisplay=externalReader.displayMisses;
  hostReadSites.reset();
 };
 const auto priorWindow=monitor.windowRevision();
 if(!monitor.observe(input,summary)){
  if(monitor.windowRevision()!=priorWindow)beginReaderWindow();
  return;
 }
 const uint64_t hostRPMCalls=externalReader.totalRemoteCalls-previousRemoteCalls;
 const uint64_t hostRPMBytes=externalReader.totalRemoteRequestedBytes-previousRemoteBytes;
 const uint64_t hostRPMFailures=externalReader.totalRemoteFailures-previousRemoteFailures;
 const uint64_t hostSealedHits=externalReader.totalSealedHits-previousSealedHits;
 const uint64_t rateMilliHz=summary.periodMs?
   uint64_t(summary.publications)*1000000ull/summary.periodMs:0;
 autolog::write(L"sampling-health pid="+std::to_wstring(pid)+
  L" match="+std::to_wstring(incoming.match)+
  L" windowMs="+std::to_wstring(summary.periodMs)+
  L" logicFrames="+std::to_wstring(summary.logicFrames)+
  L" publications="+std::to_wstring(summary.publications)+
  L" publicationsMilliHz="+std::to_wstring(rateMilliHz)+
  L" failuresDelta="+std::to_wstring(summary.failures)+
  L" controlFrame="+std::to_wstring(input.controlFrame)+
  L" sampleFrame="+std::to_wstring(input.sampleFrame)+
  L" frameLag="+std::to_wstring(summary.lastFrameLag)+
  L" maxFrameLag="+std::to_wstring(summary.maxFrameLag)+
  L" publishObservedAgoMs="+std::to_wstring(summary.lastPublicationObservedAgoMs)+
  L" lastPages="+std::to_wstring(summary.lastPages)+
  L" lastReads="+std::to_wstring(summary.lastReads)+
  L" lastBytes="+std::to_wstring(summary.lastBytes)+
  L" lastIsBoundaryOnly="+std::to_wstring(summary.sampleEverSeen&&summary.lastPages==0)+
  L" observedCallbacks="+std::to_wstring(summary.observations)+
  L" controlPeakUs="+std::to_wstring(summary.controlPeakUs)+
  L" scanPeakUs="+std::to_wstring(summary.scanPeakUs)+
  L" worldPeakUs="+std::to_wstring(summary.worldPeakUs)+
  L" controlOver16667Us="+std::to_wstring(summary.controlOver16msSamples)+
  L" scanOver16667Us="+std::to_wstring(summary.scanOver16msSamples)+
  L" hostReaderRPMCalls="+std::to_wstring(hostRPMCalls)+
  L" hostReaderRPMRequestedBytes="+std::to_wstring(hostRPMBytes)+
  L" hostReaderRPMFailures="+std::to_wstring(hostRPMFailures)+
  L" hostReaderSealedHits="+std::to_wstring(hostSealedHits)+
  L" hostReaderScope=externalReader-only"+ 
  L" starved="+std::to_wstring(summary.starved)+
  L" reasonBreakdown=sampling-work");
 // Attribute the same physical RPM totals to disjoint acquisition paths.
 // This is diagnostic only; no additional read or game-thread request.
 {
  const wchar_t*names[]={L"visual",L"pageFill",L"prefetch",L"fresh",L"explicitLive"};
  std::wstring line=L"sampling-rpm-sources pid="+std::to_wstring(pid)+L" match="+std::to_wstring(input.match)+L" windowMs="+std::to_wstring(summary.periodMs);
  for(unsigned i=0;i<unsigned(external::RemoteReadSource::Count);++i){const auto&v=externalReader.remoteBySource[i];const auto&p=previousSources[i];
   line+=L" "+std::wstring(names[i])+L"Calls="+std::to_wstring(v.calls-p.calls)+L" "+names[i]+L"Bytes="+std::to_wstring(v.bytes-p.bytes)+L" "+names[i]+L"Failures="+std::to_wstring(v.failures-p.failures);}
  autolog::write(line+L" scope=externalReader-only");}
 {
   const auto fields=readtrace::summarize(externalReader.readFallback.totals,previousSites);
   const auto context=L" pid="+std::to_wstring(pid)+L" match="+std::to_wstring(input.match)+L" windowMs="+std::to_wstring(summary.periodMs);
   if(!fields.empty())autolog::write(L"sampling-rpm-fallbacks"+context+L" format=calls/bytes/failures"+fields);
   const auto callSites=hostReadSites.summarize();
   if(!callSites.empty())autolog::write(L"sampling-rpm-callsites"+context+callSites);
   std::wstring misses;
   for(unsigned i=0;i<unsigned(worldframe::DisplayReadState::Count);++i){
    const uint64_t delta=externalReader.displayMisses[i]-previousDisplay[i];
    if(delta)misses+=L" "+std::wstring(worldframe::displayReadName(static_cast<worldframe::DisplayReadState>(i)))+L"="+std::to_wstring(delta);
   }
   if(!misses.empty())autolog::write(L"sampling-display-misses"+context+misses);
 }
 beginReaderWindow();

 // Version 112: detailed failure reasons and worker throughput, again only
 // in the five-second Host summary. Counters can change independently while
 // the x86 worker is running, so deltas are approximate diagnostic evidence.
 if(!shared)return;
 const auto&d=shared->sampling;
 const std::array<uint32_t,28> values={
  d.captureCalls,d.gateDeferred,d.workerDeferred,d.requestsQueued,
  d.strictAdopted,d.candidateAdopted,d.indexUnavailable,d.strictWorldRejected,
  d.workerStarted,d.workerPublished,d.workerExact,d.workerCandidate,
  d.workerStale,d.workerWorldChanged,d.workerBudget,d.workerRosterFailed,
  d.workerGraphIncomplete,d.workerRejected,
  d.syncGraphAttempts,d.syncGraphCompleted,d.boundaryAttempts,d.boundaryCompleted,d.reuseHits,
  d.graphHostDemand,d.graphDisplayOnly,d.graphNoHost,d.graphCatalogue,d.graphRequestedPages
 };
 static std::array<uint32_t,28> prior{};
 static uint32_t previousPID=0,previousMatch=0;
 const bool reset=previousPID!=pid||previousMatch!=incoming.match;
 if(reset){prior=values;previousPID=pid;previousMatch=incoming.match;}
 const auto delta=[&](size_t i){return reset?0u:uint32_t(values[i]-prior[i]);};
 // The published count is worker completions, including cross-frame
 // observation-only graphs. It is NOT the number of strict native authorizations.
 const uint64_t workerCompletedMilliHz=summary.periodMs?
   uint64_t(delta(9))*1000000ull/summary.periodMs:0;
 const uint32_t lastWorkerMeanBytesPerCall=d.workerLastCalls?
   d.workerLastBytes/d.workerLastCalls:0;
 const uint64_t hostReaderMeanBytesPerCall=hostRPMCalls?
   hostRPMBytes/hostRPMCalls:0;
 autolog::write(L"sampling-work pid="+std::to_wstring(pid)+
  L" match="+std::to_wstring(incoming.match)+
  L" warmup="+std::to_wstring(reset)+
  L" captureInvoked="+std::to_wstring(delta(0))+
  L" coalescedGate="+std::to_wstring(delta(1))+
  L" workerBusy="+std::to_wstring(delta(2))+
  L" jobsQueued="+std::to_wstring(delta(3))+
  L" strictAdopted="+std::to_wstring(delta(4))+
  L" candidateAdopted="+std::to_wstring(delta(5))+
  L" indexUnavailable="+std::to_wstring(delta(6))+
  L" strictWorldReject="+std::to_wstring(delta(7))+
  L" workerStarted="+std::to_wstring(delta(8))+
  L" workerPublished="+std::to_wstring(delta(9))+
  L" workerCompletedMilliHz="+std::to_wstring(workerCompletedMilliHz)+
  L" workerExact="+std::to_wstring(delta(10))+
  L" workerCandidate="+std::to_wstring(delta(11))+
  L" workerStale="+std::to_wstring(delta(12))+
  L" workerWorldChanged="+std::to_wstring(delta(13))+
  L" workerBudget="+std::to_wstring(delta(14))+
  L" workerRosterFailed="+std::to_wstring(delta(15))+
  L" workerGraphIncomplete="+std::to_wstring(delta(16))+
  L" workerRejected="+std::to_wstring(delta(17))+
  L" lastWorkerMs="+std::to_wstring(d.workerLastDurationMs)+
  L" lastWorkerUs="+std::to_wstring(d.workerLastDurationUs)+
  L" maxWorkerMs="+std::to_wstring(d.workerMaxDurationMs)+
  L" lastWorkerCalls="+std::to_wstring(d.workerLastCalls)+
  L" lastWorkerBytes="+std::to_wstring(d.workerLastBytes)+
  L" lastWorkerMeanBytesPerCall="+std::to_wstring(lastWorkerMeanBytesPerCall)+
  L" hostReaderMeanBytesPerRPM="+std::to_wstring(hostReaderMeanBytesPerCall)+
  L" lastWorkerPages="+std::to_wstring(d.workerLastPages)+
  L" capturedFromFrame="+std::to_wstring(d.workerFirstFrame)+
  L" capturedThroughFrame="+std::to_wstring(d.workerLastFrame)+
  L" scope=worker-aggregates;not-per-frame-atomic");
 autolog::write(L"sampling-admission pid="+std::to_wstring(pid)+
  L" match="+std::to_wstring(incoming.match)+
  L" warmup="+std::to_wstring(reset)+
  L" syncGraphAttempts="+std::to_wstring(delta(18))+
  L" syncGraphCompleted="+std::to_wstring(delta(19))+
  L" boundaryAttempts="+std::to_wstring(delta(20))+
  L" boundaryCompleted="+std::to_wstring(delta(21))+
  L" reuseHits="+std::to_wstring(delta(22))+
  L" graphHostDemand="+std::to_wstring(delta(23))+
  L" graphDisplayOnly="+std::to_wstring(delta(24))+
  L" graphNoHost="+std::to_wstring(delta(25))+
  L" graphCatalogue="+std::to_wstring(delta(26))+
  L" graphRequestedPages="+std::to_wstring(delta(27))+
  L" lastGraphAdmissionMask="+hex32(shared?uint32_t(shared->reservedAssist91Tail):0)+
  L" asyncJobsQueued="+std::to_wstring(delta(3))+
  L" scope=sync-graph-attempts;subscription-context-exclusive;catalogue-requests-overlap");
 prior=values;
 // Connection-shared Host cache, without blocking on a capture or changing IPC.
 worldframe::VisualCache::Statistics v{};
 if(externalReader.tryVisualStatistics(v)){
  static worldframe::VisualCache::Statistics old{};
  static uint64_t visualGeneration=0;static uint32_t visualMatch=0,visualAt=0;
  const bool resetVisual=visualGeneration!=externalReader.generation()||visualMatch!=incoming.match||
    v.captures<old.captures||v.failed<old.failed||v.reused<old.reused||
    v.buildInitial<old.buildInitial||v.buildRevision<old.buildRevision||v.buildProfile<old.buildProfile||
    v.buildRefresh<old.buildRefresh||v.buildSameSource<old.buildSameSource||
    v.coveredLeases<old.coveredLeases||v.repairedReports<old.repairedReports||v.retiredReports<old.retiredReports||
    v.repairAttempts<old.repairAttempts||v.repairedPages<old.repairedPages||v.deferredRepairs<old.deferredRepairs;
  if(resetVisual)old=v;
  autolog::write(L"sampling-visual-cache pid="+std::to_wstring(pid)+
   L" match="+std::to_wstring(incoming.match)+
   L" warmup="+std::to_wstring(resetVisual)+
   L" windowMs="+std::to_wstring(resetVisual?0u:uint32_t(now-visualAt))+
   L" captures="+std::to_wstring(v.captures-old.captures)+
   L" reused="+std::to_wstring(v.reused-old.reused)+
   L" failed="+std::to_wstring(v.failed-old.failed)+
   L" buildInitial="+std::to_wstring(v.buildInitial-old.buildInitial)+
   L" buildRevision="+std::to_wstring(v.buildRevision-old.buildRevision)+
   L" buildProfile="+std::to_wstring(v.buildProfile-old.buildProfile)+
   L" buildRefresh="+std::to_wstring(v.buildRefresh-old.buildRefresh)+
   L" buildSameSource="+std::to_wstring(v.buildSameSource-old.buildSameSource)+
   L" coveredLeases="+std::to_wstring(v.coveredLeases-old.coveredLeases)+
   L" repairedReports="+std::to_wstring(v.repairedReports-old.repairedReports)+
   L" retiredReports="+std::to_wstring(v.retiredReports-old.retiredReports)+
   L" repairAttempts="+std::to_wstring(v.repairAttempts-old.repairAttempts)+
   L" repairedPages="+std::to_wstring(v.repairedPages-old.repairedPages)+
   L" deferredRepairs="+std::to_wstring(v.deferredRepairs-old.deferredRepairs)+
   L" scope=shared-host-visual-cache;build-reasons-exclusive-except-same-source");
  old=v;visualGeneration=externalReader.generation();visualMatch=incoming.match;visualAt=now;
 }
}
// Low-frequency Host-side evidence, independent of the game callback.
 // Resolve PSAPI dynamically so no new import-library dependency is required.
 static void logDiscoveryFaultWindows();
 static void logResourcePressure(const wchar_t*stage,bool force=false){
  static DWORD loggedAt=0;const DWORD now=GetTickCount();
  if(!force&&loggedAt&&DWORD(now-loggedAt)<10000)return;loggedAt=now;
  logDiscoveryFaultWindows();
  MEMORYSTATUSEX mem{};mem.dwLength=sizeof(mem);const bool memoryOK=GlobalMemoryStatusEx(&mem)!=FALSE;
  using MemoryInfo=BOOL(WINAPI*)(HANDLE,PPROCESS_MEMORY_COUNTERS,DWORD);
  using PerformanceInfo=BOOL(WINAPI*)(PPERFORMANCE_INFORMATION,DWORD);
  static const auto memoryInfo=reinterpret_cast<MemoryInfo>(GetProcAddress(GetModuleHandleW(L"kernel32.dll"),"K32GetProcessMemoryInfo"));
  static const auto performanceInfo=reinterpret_cast<PerformanceInfo>(GetProcAddress(GetModuleHandleW(L"kernel32.dll"),"K32GetPerformanceInfo"));
  PROCESS_MEMORY_COUNTERS_EX host{};host.cb=sizeof(host);
  const bool hostOK=memoryInfo&&memoryInfo(GetCurrentProcess(),reinterpret_cast<PPROCESS_MEMORY_COUNTERS>(&host),sizeof(host));
  static DWORD priorFaults=0,priorFaultAt=0;static bool priorFaultValid=false;
  const DWORD faultWindow=hostOK&&priorFaultValid?DWORD(now-priorFaultAt):0;
  const DWORD faultDelta=faultWindow?DWORD(host.PageFaultCount-priorFaults):0;
  if(hostOK){priorFaults=host.PageFaultCount;priorFaultAt=now;priorFaultValid=true;}else priorFaultValid=false;
  PERFORMANCE_INFORMATION system{};system.cb=sizeof(system);
  const bool systemOK=performanceInfo&&performanceInfo(&system,sizeof(system));
  const uint64_t commitFree=systemOK&&system.CommitLimit>system.CommitTotal?uint64_t(system.CommitLimit-system.CommitTotal)*system.PageSize:0;
  auto&pressure=external::nativeimages::pressureActive;
  const bool stressed=external::rendermemory::imagePressure(pressure.load(std::memory_order_relaxed),memoryOK,mem.ullAvailPhys,systemOK,commitFree);
  pressure.store(stressed,std::memory_order_relaxed);
  auto&imageBank=external::nativeimages::bank();
  const auto before=imageBank.stats();static uint64_t lastEvictedBytes=0;
  const auto churn=before.evictedBytes-lastEvictedBytes;lastEvictedBytes=before.evictedBytes;
  const auto budget=external::rendermemory::imageBudget(imageBank.limit(),stressed,memoryOK,mem.ullAvailPhys,systemOK,commitFree,churn);
  const size_t imageTrimmed=imageBank.setBudget(budget);
  const auto imageStats=imageBank.stats();
  DWORD handles=0;const bool handlesOK=GetProcessHandleCount(GetCurrentProcess(),&handles)!=FALSE;
  const auto mb=[](uint64_t bytes){return std::to_wstring(bytes/(1024*1024));};
  autolog::write(std::wstring(L"resource-pressure stage=")+stage+L" pid="+std::to_wstring(pid)+
   L" memoryValid="+std::to_wstring(memoryOK)+L" ramTotalMiB="+mb(mem.ullTotalPhys)+
   L" ramAvailableMiB="+mb(mem.ullAvailPhys)+L" ramLoadPct="+std::to_wstring(mem.dwMemoryLoad)+
   L" commitValid="+std::to_wstring(systemOK)+L" commitMiB="+mb(uint64_t(system.CommitTotal)*system.PageSize)+
   L" commitLimitMiB="+mb(uint64_t(system.CommitLimit)*system.PageSize)+
   L" hostMemoryValid="+std::to_wstring(hostOK)+L" hostPrivateMiB="+mb(host.PrivateUsage)+
   L" hostWorkingSetMiB="+mb(host.WorkingSetSize)+L" hostPeakWorkingSetMiB="+mb(host.PeakWorkingSetSize)+
   L" hostPid="+std::to_wstring(GetCurrentProcessId())+L" hostPageFaults="+std::to_wstring(host.PageFaultCount)+L" hostFaultWindowMs="+std::to_wstring(faultWindow)+L" hostFaultDelta="+std::to_wstring(faultDelta)+
   L" handleCountValid="+std::to_wstring(handlesOK)+L" handles="+std::to_wstring(handles)+
   L" gdi="+std::to_wstring(GetGuiResources(GetCurrentProcess(),GR_GDIOBJECTS))+
   L" user="+std::to_wstring(GetGuiResources(GetCurrentProcess(),GR_USEROBJECTS))+
   L" readPageMiB="+mb(uint64_t(external::readpages::sharedBudget().used())*external::readpages::PageBytes)+
   L" imagePressure="+std::to_wstring(stressed)+L" imageBankMiB="+mb(imageStats.resident)+
   L" imageBankLimitMiB="+mb(imageBank.limit())+L" imageTrimmedMiB="+mb(imageTrimmed)+
   L" imageBankEntries="+std::to_wstring(imageStats.entries)+L" imageBankHits="+std::to_wstring(imageStats.hits)+
   L" imageBankMisses="+std::to_wstring(imageStats.misses)+
   L" imageBankInsertions="+std::to_wstring(imageStats.insertions)+L" imageBankEvictions="+std::to_wstring(imageStats.evictions)+
   L" imageBankEvictedBytes="+std::to_wstring(imageStats.evictedBytes)+L" imageBankChurnBytes="+std::to_wstring(churn)+
   L" imageBankPressureEvictions="+std::to_wstring(imageStats.trimmed)+L" imageBankPressureBytes="+std::to_wstring(imageStats.trimmedBytes)+
   L" imageBankRejected="+std::to_wstring(imageStats.rejected)+
   L" imageBankProtectedBytes="+std::to_wstring(imageStats.protectedBytes)+L" imageBankProtectedEntries="+std::to_wstring(imageStats.protectedEntries)+
   L" imageBankPromotions="+std::to_wstring(imageStats.promotions)+L" imageBankDemotions="+std::to_wstring(imageStats.demotions)+
   L" imageBankProtectedHits="+std::to_wstring(imageStats.protectedHits)+L" imageBankProbationHits="+std::to_wstring(imageStats.probationHits));
  const auto materials=imageBank.materialStats();
  static std::array<external::nativeimages::MaterialStats,external::nativeimages::MaterialClasses> previousMaterials{};
  std::wstring detail=L"image-bank-material format=hits/misses/inserts/evictions/evictedBytes/residentBytes";
  for(unsigned i=0;i<materials.size();++i){
   const auto&v=materials[i];const auto&p=previousMaterials[i];
   if(!v.hits&&!v.misses&&!v.insertions&&!v.evictions&&!v.resident)continue;
   detail+=L" "+(i==10?std::wstring(L"voxel"):i==0?std::wstring(L"other"):L"kind"+std::to_wstring(i-1))+L"="+
    std::to_wstring(v.hits-p.hits)+L"/"+std::to_wstring(v.misses-p.misses)+L"/"+std::to_wstring(v.insertions-p.insertions)+L"/"+
    std::to_wstring(v.evictions-p.evictions)+L"/"+std::to_wstring(v.evictedBytes-p.evictedBytes)+L"/"+std::to_wstring(v.resident);
  }
  previousMaterials=materials;autolog::write(detail);
 }
// Optional OS wait-chain observation on a dedicated Host worker. No
// debugger, thread suspension or synchronous wait on the game/UI thread.
// WCT describes currently observed waits, not a full call stack.
// Windows WCT ABI constants; older MinGW/Zig wct.h omits these macros.
static constexpr DWORD GameWaitMaxNodes=16;
static constexpr DWORD GameWaitOutOfProc=0x1;
struct GameWaitRequest{DWORD pid,tid;uint32_t match;uint64_t birth;};
struct GameWaitResult{};
static std::shared_ptr<const GameWaitResult> sampleGameWait(const GameWaitRequest&r){
 SetThreadPriority(GetCurrentThread(),THREAD_PRIORITY_BELOW_NORMAL);
 const HMODULE adv=GetModuleHandleW(L"advapi32.dll");
 const auto open=adv?reinterpret_cast<decltype(&OpenThreadWaitChainSession)>(GetProcAddress(adv,"OpenThreadWaitChainSession")):nullptr;
 const auto query=adv?reinterpret_cast<decltype(&GetThreadWaitChain)>(GetProcAddress(adv,"GetThreadWaitChain")):nullptr;
 const auto close=adv?reinterpret_cast<decltype(&CloseThreadWaitChainSession)>(GetProcAddress(adv,"CloseThreadWaitChainSession")):nullptr;
 if(!open||!query||!close){autolog::write(L"game-thread-wait unavailable api");return {};}
 HANDLE t=OpenThread(THREAD_QUERY_INFORMATION|SYNCHRONIZE,FALSE,r.tid);
 if(!t)return {};
 FILETIME birth{},exit{},kernel{},user{};
 const bool identity=GetProcessIdOfThread(t)==r.pid&&GetThreadTimes(t,&birth,&exit,&kernel,&user)&&
  ((uint64_t(birth.dwHighDateTime)<<32)|birth.dwLowDateTime)==r.birth;
 if(!identity){CloseHandle(t);return {};}
 HWCT session=open(0,nullptr);
 if(!session){const DWORD error=GetLastError();CloseHandle(t);autolog::write(L"game-thread-wait openError="+std::to_wstring(error));return {};}
 for(unsigned i=0;i<5&&WaitForSingleObject(t,0)==WAIT_TIMEOUT;++i){
  WAITCHAIN_NODE_INFO nodes[GameWaitMaxNodes]{};DWORD count=GameWaitMaxNodes;BOOL cycle=FALSE;
  const BOOL ok=query(session,0,GameWaitOutOfProc,r.tid,&count,nodes,&cycle);
  const DWORD error=ok?0:GetLastError();
  std::wstring line=L"game-thread-wait pid="+std::to_wstring(r.pid)+L" tid="+std::to_wstring(r.tid)+
   L" match="+std::to_wstring(r.match)+L" sample="+std::to_wstring(i)+L" ok="+std::to_wstring(ok)+
   L" error="+std::to_wstring(error)+L" cycle="+std::to_wstring(cycle)+L" format=objectType/status[/pid/tid/waitMs/contextSwitches]";
  if(ok)for(DWORD n=0;n<count&&n<GameWaitMaxNodes;++n){
   const auto&node=nodes[n];line+=L" node"+std::to_wstring(n)+L"="+std::to_wstring(unsigned(node.ObjectType))+L"/"+std::to_wstring(unsigned(node.ObjectStatus));
   if(node.ObjectType==WctThreadType)line+=L"/"+std::to_wstring(node.ThreadObject.ProcessId)+L"/"+std::to_wstring(node.ThreadObject.ThreadId)+
    L"/"+std::to_wstring(node.ThreadObject.WaitTime)+L"/"+std::to_wstring(node.ThreadObject.ContextSwitches);
  }
  autolog::write(line);if(i<4)Sleep(50);
 }
 close(session);CloseHandle(t);return std::make_shared<const GameWaitResult>();
}
// Sample the game thread from Host only, on the existing bridge-health cadence.
// CPU time includes original game + Runtime, not just the instrumented callbacks.
// The remaining wall time is NOT necessarily lock waiting (idle/ready/waiting
// cannot be separated without scheduler events).
static void logGameThreadCpu(DWORD now){
 struct Sample {DWORD pid=0,tid=0,tick=0;uint32_t match=0;uint64_t birth=0,kernel=0,user=0;int frame=-1;};
 static Sample prior;
 if(!pid||!gameThread){prior={};return;}
 HANDLE t=OpenThread(THREAD_QUERY_INFORMATION,FALSE,gameThread);
 if(!t){prior={};autolog::write(L"game-thread-cpu unavailable error="+std::to_wstring(GetLastError()));return;}
 FILETIME birth{},exit{},kernel{},user{};
 const bool valid=GetProcessIdOfThread(t)==pid&&GetThreadTimes(t,&birth,&exit,&kernel,&user);
 GROUP_AFFINITY affinity{};const bool affinityValid=GetThreadGroupAffinity(t,&affinity)!=FALSE;
 CloseHandle(t);
 if(!valid){prior={};return;}
 const auto n=[](const FILETIME& f){return (uint64_t(f.dwHighDateTime)<<32)|f.dwLowDateTime;};
 const Sample current{pid,gameThread,now,uint32_t(incoming.match),n(birth),n(kernel),n(user),incoming.frame};
 if(prior.pid==current.pid&&prior.tid==current.tid&&prior.birth==current.birth&&prior.match==current.match&&
    current.kernel>=prior.kernel&&current.user>=prior.user&&current.frame>=prior.frame){
  const DWORD wall=DWORD(now-prior.tick);
  if(wall){
   const uint64_t kernelUs=(current.kernel-prior.kernel)/10,userUs=(current.user-prior.user)/10;
   autolog::write(L"game-thread-cpu pid="+std::to_wstring(pid)+L" tid="+std::to_wstring(gameThread)+
    L" match="+std::to_wstring(current.match)+L" intervalMs="+std::to_wstring(wall)+
    L" userUs="+std::to_wstring(userUs)+L" kernelUs="+std::to_wstring(kernelUs)+
    L" cpuUs="+std::to_wstring(userUs+kernelUs)+L" logicFrames="+std::to_wstring(int64_t(current.frame)-prior.frame)+
    L" affinity="+(affinityValid?std::to_wstring(uint64_t(affinity.Mask)):L"unknown")+
    L" scope=whole-game-thread");
   const int64_t frames=int64_t(current.frame)-prior.frame;
   static DWORD waitAt=0;
   // Observe a brief burst only on sustained low logic rate, at most once
   // per five seconds. Never change the game's timing or synchronization.
   if(wall>=1000&&frames>=5&&frames*1000<45ll*wall&&(!waitAt||DWORD(now-waitAt)>=5000)){
    waitAt=now;static asyncwork::Latest<GameWaitRequest,GameWaitResult> worker(sampleGameWait);
    worker.submit({current.pid,current.tid,current.match,current.birth});
   }
  }
 }
 prior=current;
}
static void logBridgeHealth(bool force=false){
 readtrace::Scope readSite(externalReader.readFallback,readtrace::Site::BridgeDiagnostics);
 // Independent five-second interval, even when bridge-health logs more often
 // for command changes. File I/O happens on this Host caller only.
 logSamplingHealth(GetTickCount());logResourcePressure(L"periodic");
 static DWORD loggedAt=0,previousPid=0;static LONG previousStage=0;static DWORD previousError=0,previousFault=0;static int previousStatus=0;
 static bool previousData=false,previousSubscribed=false,previousHostEnabled=false;static uint32_t previousMatch=0;
 static int previousCS=0;static uint32_t previousQueued=0,previousRejected=0;
 const DWORD now=GetTickCount();const auto h=gameinput::health(hook);
 static DWORD roundStarted=0;
 // This is an observed tagged-wake gap, not a Runtime execution duration.
 // Record both sides of a long pending-wake interval, including recovery.
 static DWORD timingPid=0,observedCallbackTick=0,reportedStallTick=0;
 static LONG observedCallbacks=0,observedDispatches=0;
 static bool timingValid=false;
 if(timingPid!=pid){timingPid=pid;timingValid=false;reportedStallTick=0;}
 if(pid&&h.diagnosticValid&&h.callbacks){
  const DWORD age=int32_t(now-h.callbackTick)<0?0u:DWORD(now-h.callbackTick);
  if(timingValid&&h.callbacks!=observedCallbacks){
   const DWORD gap=DWORD(h.callbackTick-observedCallbackTick);
   // Only adjacent observed callbacks establish an actual inter-wake gap.
   if(DWORD(h.callbacks-observedCallbacks)==1&&gap>=100&&incoming.frame<600&&incoming.status==1)
    autolog::write(L"startup-wake-gap pid="+std::to_wstring(pid)+L" match="+std::to_wstring(incoming.match)+L" frame="+std::to_wstring(incoming.frame)+L" taggedGapMs="+std::to_wstring(gap)+L" dispatchDelta="+std::to_wstring(DWORD(h.dispatches-observedDispatches))+L" scope=tagged-wake-not-execution");
  }
  if(h.wakePending&&age>=100&&incoming.frame<600&&incoming.status==1&&(!reportedStallTick||reportedStallTick!=h.callbackTick)){
   reportedStallTick=h.callbackTick;
   autolog::write(L"startup-wake-pending pid="+std::to_wstring(pid)+L" match="+std::to_wstring(incoming.match)+L" frame="+std::to_wstring(incoming.frame)+L" callbackAgeMs="+std::to_wstring(age)+L" callbacks="+std::to_wstring(h.callbacks)+L" dispatches="+std::to_wstring(h.dispatches)+L" ready="+std::to_wstring(h.ready)+L" lastPublishedScanUs="+std::to_wstring(incoming.scanMicros)+L" scope=tagged-wake-not-execution");
  }
  timingValid=true;observedCallbackTick=h.callbackTick;observedCallbacks=h.callbacks;observedDispatches=h.dispatches;
 }
 static DWORD nativePid=0,nativeSerial=0,probePid=0,probeAt=0;
 static uint32_t probeMatch=0;static std::wstring previousProbe;
 if(h.nativeValid&&h.nativeSerial&&(nativePid!=pid||nativeSerial!=h.nativeSerial)){
  nativePid=pid;nativeSerial=h.nativeSerial;
  const wchar_t* site=h.nativeAddress==0x6F49DE?L"discovery-owner-null-candidate":
   h.nativeAddress==0x70AF6C?L"sight-owner-null-candidate":h.nativeAddress==0x65DC17?L"entry-edge-owner-null-candidate":L"other";
  autolog::write(L"native-exception firstChance=1 fatal=unknown pid="+std::to_wstring(pid)+L" serial="+std::to_wstring(h.nativeSerial)+
   L" code="+hex32(h.nativeCode)+L" address="+hex32(h.nativeAddress)+L" site="+site+
   L" operation="+std::to_wstring(h.nativeOperation)+L" access="+hex32(h.nativeAccess)+
   L" thread="+std::to_wstring(h.nativeThread)+L" tick="+std::to_wstring(h.nativeTick)+
   L" eax="+hex32(h.nativeEax)+L" ecx="+hex32(h.nativeEcx)+L" esi="+hex32(h.nativeEsi)+L" ebp="+hex32(h.nativeEbp));
 }
 if(pid&&incoming.status==1&&(pid!=previousPid||incoming.match!=previousMatch||previousStatus!=1)){
  roundStarted=now;
  logLoadedGameModules();
 }
 // Platform DLLs may change code after the first attachment. Sample a small
 // fixed byte set on the host, logging only changes, never authorizing patches.
 if(pid&&incoming.status==1&&(pid!=probePid||incoming.match!=probeMatch||DWORD(now-probeAt)>=1000)){
  auto current=gamebuild::describe([](uint32_t at,void*out,size_t n){return externalReader.readFresh(at,out,n);});
  if(pid!=probePid||incoming.match!=probeMatch||current!=previousProbe){
   autolog::write(L"runtime-code-evidence frame="+std::to_wstring(incoming.frame)+L" "+current);
   if(probePid==pid)logLoadedGameModules();previousProbe=std::move(current);
  }
  probePid=pid;probeMatch=incoming.match;probeAt=now;
 }
 const bool hasDiagnostic=h.diagnosticValid||h.diagnosticCached;
 const LONG stage=hasDiagnostic?h.stage:runtime::Unseen;
 const DWORD error=h.postError?h.postError:(hasDiagnostic?h.error:0);
 const bool data=lastData&&DWORD(now-lastData)<1500;
 // Input conversions can bypass the host request mailbox. Observe their existing
 // published counters too; log on the host at most twice/sec during sustained input.
 const bool ordersChanged=incoming.csConverted!=previousCS||incoming.queueSent!=previousQueued||incoming.commandRejected!=previousRejected;
 if(!force&&enabled==previousHostEnabled&&pid==previousPid&&stage==previousStage&&error==previousError&&data==previousData&&
    h.subscribed==previousSubscribed&&h.faultSerial==previousFault&&incoming.status==previousStatus&&incoming.match==previousMatch&&DWORD(now-loggedAt)<(ordersChanged?500u:roundStarted&&DWORD(now-roundStarted)<10000?1000u:5000u))return;
 loggedAt=now;previousHostEnabled=enabled;previousPid=pid;previousStage=stage;previousError=error;previousData=data;
 previousSubscribed=h.subscribed;previousMatch=incoming.match;previousFault=h.faultSerial;previousStatus=incoming.status;
 previousCS=incoming.csConverted;previousQueued=incoming.queueSent;previousRejected=incoming.commandRejected;
 // This runs on the host UI thread. Runtime only writes fixed-size IPC fields.
 logGameThreadCpu(now);
 autolog::write(std::wstring(L"bridge-health pid=")+std::to_wstring(pid)+L" expectedTid="+std::to_wstring(gameThread)+
  L" hwnd="+std::to_wstring(uintptr_t(game))+(gameWindowFromYrpp?L" windowSource=YRpp-0xB73550":L" windowSource=validated-fallback-or-none")+L" subscription="+std::to_wstring(hook)+
  L" hostEnabled="+std::to_wstring(enabled)+L" secondaryRequested="+std::to_wstring(secondaryDisplayRequested())+L" attachAttempts="+std::to_wstring(attachAttempts)+
  L" stage="+(hasDiagnostic?runtimeStage(stage):!pid?L"no-target":!hook?L"not-subscribed":L"diagnostic-busy-or-unavailable")+L" diagnosticValid="+std::to_wstring(h.diagnosticValid)+L" diagnosticCached="+std::to_wstring(h.diagnosticCached)+
  L" callbackCount="+std::to_wstring(h.callbacks)+L" callbackTid="+std::to_wstring(h.callbackThread)+
  L" callbackAgeMs="+(h.callbacks?std::to_wstring(int32_t(now-h.callbackTick)<0?0u:DWORD(now-h.callbackTick)):L"unknown")+
  L" runtimeBase="+std::to_wstring(h.runtimeBase)+L" hookRva="+std::to_wstring(h.hookRva)+
  L" dispatches="+std::to_wstring(h.dispatches)+L" runtimeEnabled="+std::to_wstring(h.enabled)+
  L" ready="+std::to_wstring(h.ready)+L" wakePending="+std::to_wstring(h.wakePending)+
  L" postError="+std::to_wstring(h.postError)+L" runtimeError="+std::to_wstring(h.error)+
  L" faultSerial="+std::to_wstring(h.faultSerial)+L" exceptionCode="+hex32(h.faultCode)+
  L" exceptionAddress="+hex32(h.faultAddress)+
  L" accessOp="+std::to_wstring(h.faultOperation)+L" accessAddress="+hex32(h.faultAccess)+
  L" faultBoundary="+std::to_wstring(h.faultBoundary)+L" faultThread="+std::to_wstring(h.faultThread)+
  L" faultTick="+std::to_wstring(h.faultTick)+L" faultCommand="+std::to_wstring(h.faultCommand)+
  L" faultPhase="+std::to_wstring(h.faultPhase)+L" faultSource="+hex32(h.faultSource)+L" faultTarget="+hex32(h.faultTarget)+
  L" exceptionObserver="+std::to_wstring(h.observeState)+L" observerError="+std::to_wstring(h.observeError)+
  L" nativeExceptionCount="+std::to_wstring(h.nativeSerial)+
  L" match="+std::to_wstring(incoming.match)+L" status="+std::to_wstring(incoming.status)+
  L" commandStatus="+std::to_wstring(incoming.commandStatus)+L" fresh="+std::to_wstring(data)+
  L" displayReadStatus="+std::to_wstring(snap.readStatus)+L" displayRenderStatus="+std::to_wstring(snap.renderStatus)+
  L" commandChat="+std::to_wstring(incoming.chat)+L" hotkeyMode="+std::to_wstring(registeredHotkeyMode)+
  L" hotkeyGroups="+std::to_wstring(hotkeyRegistry.groups.size())+L" hotkeyPending="+std::to_wstring(hotkeyPending.count)+
  L" hotkeyMessages="+std::to_wstring(hotkeyDiagnostics.messages)+L" hotkeySampled="+std::to_wstring(hotkeyDiagnostics.sampled)+
  L" hotkeyActions="+std::to_wstring(hotkeyDiagnostics.actions)+L" hotkeyBlocked="+std::to_wstring(hotkeyDiagnostics.blocked)+
  L" hotkeyFallbacks="+std::to_wstring(hotkeyDiagnostics.fallbacks)+L" hotkeyLastError="+std::to_wstring(hotkeyDiagnostics.lastError)+hotkeyDiagnosticState()+
  L" request="+std::to_wstring(shared?shared->request:0)+L" ack="+std::to_wstring(shared?shared->ack:0)+
  L" unloadPending="+std::to_wstring(incoming.unloadPending)+L" unloadIssued="+std::to_wstring(incoming.unloadIssued)+
  L" lastSubmitError="+std::to_wstring(incoming.lastSubmitError)+L" controlFrame="+std::to_wstring(incoming.frame)+L" techOpen="+std::to_wstring(incoming.techOpen)+
  L" techVisible="+std::to_wstring(incoming.techVisible)+L" techUnavailable="+std::to_wstring(incoming.techUnavailable)+
  L" techError="+std::to_wstring(incoming.techError)+
  L" session="+std::to_wstring(incoming.session)+L" featureFlags="+hex32(shared?shared->flags:0)+
  L" csHook="+std::to_wstring(incoming.csHookStatus)+L" csConverted="+std::to_wstring(incoming.csConverted)+
  L" nativeHook="+std::to_wstring(incoming.nativeHookStatus)+L" clickHook="+std::to_wstring(shared?shared->clickHookStatus:0)+
  L" inputPatchMask="+std::to_wstring(incoming.inputPatchMask)+L" hookConflicts="+std::to_wstring(incoming.hookConflicts)+
  L" installedCodePatches="+std::to_wstring(incoming.hookInstalled)+L" nativeAirMode="+std::to_wstring(incoming.nativeAirStatus)+
  L" zoomStatus="+std::to_wstring(shared?shared->viewZoomStatus:0)+L" zoomApplied="+std::to_wstring(shared?shared->viewZoomApplied:100)+L" refreshMode="+std::to_wstring(shared?shared->scrollRefreshMode:0)+L" scrollHz="+std::to_wstring(shared?shared->scrollRefreshHz:0)+L" scrollStatus="+std::to_wstring(shared?shared->scrollRefreshStatus:0)+L" scrollDraws="+std::to_wstring(shared?shared->scrollRefreshDraws:0)+L" extraRenderMilliHz="+std::to_wstring(shared?shared->scrollRefreshRateMilli:0)+L" extraRenderMaxGapUs="+std::to_wstring(shared?shared->scrollRefreshMaxGapUs:0)+
  L" nativePipStatus="+std::to_wstring(shared?shared->nativePipStatus:0)+L" nativePipFrames="+std::to_wstring(shared?shared->nativePipFrames:0)+L" nativePipUs="+std::to_wstring(shared?shared->nativePipMicros:0)+
  L" renderReveal="+std::to_wstring(shared?shared->renderReveal:0)+L" renderStatus="+std::to_wstring(incoming.renderRevealStatus)+
  L" computeRequested="+hex32(shared?shared->computeRequested:0)+L" computeApplied="+hex32(shared?shared->computeApplied:0)+
  L" placementStatus="+std::to_wstring(incoming.placementStatus)+L" controlStatus="+std::to_wstring(shared?shared->playerControlStatus:0)+
  L" houseRequested="+std::to_wstring(shared?shared->networkHousePreserve:0)+L" houseStatus="+std::to_wstring(shared?shared->networkHouseStatus:0)+
  L" crcShadowRequested="+std::to_wstring(shared?shared->crcMapShadow:0)+L" crcShadowStatus="+std::to_wstring(shared?shared->crcMapShadowStatus:0)+
  L" crcShadowTracked="+std::to_wstring(shared?shared->crcMapShadowTracked:0)+L" crcShadowSubstitutions="+std::to_wstring(shared?shared->crcMapShadowSubstitutions:0)+L" crcShadowFaults="+std::to_wstring(shared?shared->crcMapShadowFaults:0)+
  L" burstEnabled="+std::to_wstring(shared?shared->burstEnabled:0)+L" burstHeld="+std::to_wstring(shared?shared->burstHeld:0)+
  L" burstActive="+std::to_wstring(shared?shared->burstActive:0)+L" burstIssued="+std::to_wstring(shared?shared->burstIssued:0)+
  L" burstInside="+std::to_wstring(shared&&compute::inside(shared->computeApplied,compute::BurstRefresh))+
  L" burstTask="+std::to_wstring(shared?shared->burstTask:0)+L" burstComputed="+std::to_wstring(shared?shared->burstComputed:0)+
  L" dodgeActive="+std::to_wstring(shared?shared->dodgeActive:0)+L" dodgeIssued="+std::to_wstring(shared?shared->dodgeIssued:0)+
  L" queueSent="+std::to_wstring(incoming.queueSent)+L" queueFull="+std::to_wstring(incoming.queueFull)+
  L" commandRejected="+std::to_wstring(incoming.commandRejected)+L" lastSubmitError="+std::to_wstring(incoming.lastSubmitError)+
  L" entryContended="+std::to_wstring(incoming.entryContended)+L" entryWrongThread="+std::to_wstring(incoming.entryWrongThread)+
  L" scanUs="+std::to_wstring(incoming.scanMicros)+L" controlUs="+std::to_wstring(incoming.controlMicros)+
  L" worldUs="+std::to_wstring(incoming.worldMicros)+L" displayUs="+std::to_wstring(incoming.displayMicros)+
  L" sampleFrame="+std::to_wstring(shared?shared->worldSampleFrame:-1)+L" samplePages="+std::to_wstring(shared?shared->worldSamplePages:0)+
  L" sampleReads="+std::to_wstring(shared?shared->worldSampleReads:0)+L" sampleBytes="+std::to_wstring(shared?shared->worldSampleBytes:0)+L" sampleFailures="+std::to_wstring(shared?shared->worldSampleFailures:0)+
  L" planWorldFrame="+std::to_wstring(shared?shared->world.frame:-1)+L" planActors="+std::to_wstring(shared?shared->world.count:0)+
  L" planRequest="+std::to_wstring(shared?shared->planRequest:0)+L" planAck="+std::to_wstring(shared?shared->planAck:0)+L" planResult="+std::to_wstring(shared?shared->planResult:0)+
  L" planAcceptedMask="+std::to_wstring(shared?shared->planAcceptedMask:0)+L" planRejectedMask="+std::to_wstring(shared?shared->planRejectedMask:0)+
  L" privateOutMode="+std::to_wstring(shared?shared->privateOutMode:0)+L" privateOutStatus="+std::to_wstring(shared?shared->privateOutStatus:0));
}
static int value(const wchar_t*sec,const wchar_t*key,int def){return GetPrivateProfileIntW(sec,key,def,path(L"Assist.ini").c_str());}
static bool saveWriteOK=true;
static void write(const wchar_t*sec,const wchar_t*key,int n){
 if(!WritePrivateProfileStringW(sec,key,std::to_wstring(n).c_str(),path(L"Assist.ini").c_str()))saveWriteOK=false;
}
static bool writeSection(const wchar_t* section,const std::vector<std::pair<std::string,int>>& entries){
 std::wstring block;
 for(const auto& entry:entries){
  if(!typecatalog::validId(entry.first))continue;
  block+=wide(entry.first.c_str())+L"="+std::to_wstring(entry.second);
  block.push_back(L'\0');
 }
 block.push_back(L'\0');if(block.size()==1)block.push_back(L'\0');
 return WritePrivateProfileSectionW(section,block.c_str(),path(L"Assist.ini").c_str())!=FALSE;
}
// Type names/IDs are persisted separately from the live snapshot. This keeps both
// lists editable after the game exits, without altering engine memory or hooks.
static std::wstring catalogueKey(size_t i){wchar_t name[32];swprintf(name,32,L"Type%04u",unsigned(i));return name;}
static std::wstring catalogueValue(const assist::Type& t){
 std::wstring name=(const wchar_t*)t.name;
 for(auto&c:name)if(c==L'|'||c==L'\n'||c==L'\r')c=L' ';
 return std::to_wstring(t.kind)+L"|"+std::to_wstring(t.index)+L"|"+
        std::to_wstring(t.naval)+L"|"+std::to_wstring(t.cost)+L"|"+
        wide(t.id)+L"|"+name;
}
static bool saveCatalogue(){
 if(!catalogueWrites.needsWrite(catalogueRevision))return true;
 catalogueWrites.attempted(GetTickCount());
 // One profile operation replaces the whole generated catalogue; hundreds of
 // synchronous per-type INI writes used to block the UI after first discovery.
 std::wstring block=L"Count="+std::to_wstring(savedTypes.types.size());block.push_back(L'\0');
 for(size_t i=0;i<savedTypes.types.size();++i){block+=catalogueKey(i)+L"="+catalogueValue(savedTypes.types[i]);block.push_back(L'\0');}
 block.push_back(L'\0');
 bool okay=WritePrivateProfileSectionW(L"TypeCatalogue",block.c_str(),path(L"Assist.ini").c_str())!=FALSE;
 if(okay)catalogueWrites.completed(catalogueRevision);return okay;
}
static void loadCatalogue(){
 const auto file=path(L"Assist.ini");
 int count=std::clamp(int(GetPrivateProfileIntW(L"TypeCatalogue",L"Count",0,file.c_str())),0,int(typecatalog::MaxSavedTypes));
 for(int i=0;i<count;++i){
  wchar_t line[256]{};auto key=catalogueKey(size_t(i));
  GetPrivateProfileStringW(L"TypeCatalogue",key.c_str(),L"",line,256,file.c_str());
  std::wstring fields[6],raw=line;size_t from=0;bool complete=true;
  for(int k=0;k<5;++k){size_t sep=raw.find(L'|',from);if(sep==std::wstring::npos){complete=false;break;}fields[k]=raw.substr(from,sep-from);from=sep+1;}
  if(!complete)continue;fields[5]=raw.substr(from);
  assist::Type t{};t.kind=_wtoi(fields[0].c_str());t.index=_wtoi(fields[1].c_str());
  t.naval=_wtoi(fields[2].c_str());t.cost=_wtoi(fields[3].c_str());
  if(t.kind!=-1&&t.kind!=3&&t.kind!=7&&t.kind!=16&&t.kind!=40)continue;
  if(t.index<-1||t.index>4095||fields[4].size()>=sizeof(t.id)||fields[5].size()>=std::size(t.name))continue;
  bool ascii=true;std::string id;
  for(wchar_t c:fields[4]){if(c<33||c>126){ascii=false;break;}id.push_back(char(c));}
  if(!ascii||!typecatalog::validId(id))continue;
  std::memcpy(t.id,id.data(),id.size());
  for(size_t c=0;c<fields[5].size();++c)t.name[c]=uint16_t(fields[5][c]);
  if(!t.name[0])for(size_t c=0;c<id.size()&&c<std::size(t.name)-1;++c)t.name[c]=uint16_t(id[c]);
  savedTypes.remember(t);
 }
}
static void rememberLiveTypes(){
 if(snap.status!=1||snap.typeCount<=0)return;
 static typecatalog::ObservedCatalogue observed;
 const auto now=GetTickCount();
 if(observed.changed(snap.match,snap.types,size_t(std::min(snap.typeCount,MaxTypes)),now)){
  bool changed=false;
  for(int i=0;i<snap.typeCount&&i<MaxTypes;++i)
   changed=savedTypes.remember(snap.types[i])||changed;
  if(changed)++catalogueRevision;
 }
 if(catalogueRevision&&catalogueWrites.due(catalogueRevision,now)&&!saveCatalogue())
  diag(L"TypeCatalogue write failed: check Assist.ini permissions");
}
static UINT modifiers(WORD key){BYTE f=HIBYTE(key);return MOD_NOREPEAT|((f&HOTKEYF_CONTROL)?MOD_CONTROL:0)|((f&HOTKEYF_ALT)?MOD_ALT:0)|((f&HOTKEYF_SHIFT)?MOD_SHIFT:0);}
static std::wstring keyText(WORD key){return keygesture::describe(key,modernui::hotkeyName(key));}
static bool foregroundGame(){if(!game||!IsWindow(game)||IsIconic(game))return false;HWND fg=GetForegroundWindow();if(fg==game)return true;DWORD fgPid=0;GetWindowThreadProcessId(fg,&fgPid);return fgPid&&fgPid==pid;}
static void pollOverlayVisibility(){
 readtrace::Scope readSite(externalReader.readFallback,readtrace::Site::OverlayHotkey);
 const uint32_t binding=extra.overlayKey;
 const bool down=(GetAsyncKeyState(int(binding&255))&0x8000)!=0;
 const unsigned modifiers=((GetAsyncKeyState(VK_SHIFT)&0x8000)?HOTKEYF_SHIFT:0)|
  ((GetAsyncKeyState(VK_CONTROL)&0x8000)?HOTKEYF_CONTROL:0)|((GetAsyncKeyState(VK_MENU)&0x8000)?HOTKEYF_ALT:0);
 uint8_t chat=1;
 const bool eligible=foregroundGame()&&externalReader.valid()&&
  !(GetAsyncKeyState(VK_LWIN)&0x8000)&&!(GetAsyncKeyState(VK_RWIN)&0x8000);
 // Only a physical press can toggle presentation. Check live dialog/chat at
 // that edge, not hundreds of times a second while the key is untouched.
 if(overlayvisibility::sampleKeyChecked(1,{uintptr_t(game),pid},binding,down,eligible,modifiers==((binding>>8)&7),GetTickCount(),[&]{
  return externalReader.readFresh(0xA8BC60+25,&chat,1)&&!chat&&
   external::display::inspect([](uint32_t at,void*out,size_t n){return externalReader.readFresh(at,out,n);}).visible();
 })){
  overlayvisibility::toggle();
 }
 static uint32_t observedRevision=0;const auto next=overlayvisibility::revision.load();
 if(next!=observedRevision){observedRevision=next;if(shared)shared->nativePipVisible=overlayvisibility::visible()?1u:0u;++paintRevision;postDisplayFrame();}
}
static void wakeGame(){
 if(gameinput::wake(hook))lastPulse=GetTickCount();
}
static void wakeGamePeriodic(DWORD periodMs){
 if(gameinput::wakePeriodic(hook,periodMs))lastPulse=GetTickCount();
}
// Secondary read-only displays keep their own lifetime when the game overlay
// or command module is disabled. A missing/invalid world still stops rendering.
static bool secondaryDisplayRequested(){return minimapSecondary||extra.watchSecondary;}
static secondarydisplay::Monitor secondaryDisplayMonitor;
static bool secondaryDisplayAvailable(){return secondaryDisplayRequested()&&secondaryDisplayMonitor.get(game,ui,GetTickCount()).available();}
static bool formationDisplayRequested(){return shared&&extra.formationEnabled&&!snap.chat&&
 shared->formationPreview.active&&shared->formationPreview.match==incoming.match&&incoming.match;}
static bool displayFrameRequested(){return overlayvisibility::visible()&&
 ((enabled&&foregroundGame()&&(snap.renderStatus==1||formationDisplayRequested()))||
 (snap.renderStatus==1&&secondaryDisplayAvailable()));}
static bool commandChannelReady();
// The Runtime owns command readiness, including pause/menu state. A failed
// external viewport/display sample must not disable unrelated gameplay keys.
// Freshness is checked at dispatch; a delayed callback does not churn bindings.
static bool commandHotkeyContext(){return enabled&&foregroundGame()&&commandChannelReady()&&!incoming.chat;}
static int desiredHotkeyMode(){
 if(commandHotkeyContext())return 2;
 if(!foregroundGame()||snap.renderStatus!=1||snap.chat)return 0;
 return !enabled&&extra.watchSecondary&&snap.readStatus==1?1:0;
}
static uint32_t commandMatch();static uint32_t displayMatch();
static bool destructOwnerKeyConflict(WORD key);
static void synchronizeHotkeyKeys(){uint8_t down[256]{};hotkeyRegistry.readKeys(down,[](unsigned key){return (GetAsyncKeyState(int(key))&0x8000)!=0;});hotkeyRegistry.synchronize(down,registeredHotkeyMode==1?displayMatch():commandMatch(),GetTickCount());}
static bool registerKey(int id,WORD key){return hotkeyRegistry.add(id,key,extra.allHotkeys,[](int slot,WORD chord){
 if(keygesture::sampledOnly(chord))return true;
 auto& occupied=hotkeyDiagnostics.occupied;
 if(std::find(occupied.begin(),occupied.end(),chord)!=occupied.end())return false;
 if(!RegisterHotKey(ui,slot,modifiers(chord),LOBYTE(chord))){
  const DWORD error=GetLastError();
  hotkeyDiagnostics.lastError=error;
  const bool inUse=error==ERROR_HOTKEY_ALREADY_REGISTERED;
  critical(L"hotkey-registration id="+std::to_wstring(slot)+L" key="+std::to_wstring(chord)+
   (inUse?L" route=occupied Win32=":L" route=foreground-poll Win32=")+std::to_wstring(error));
  if(inUse){occupied.push_back(chord);return false;}
  ++hotkeyDiagnostics.fallbacks;
  return true;
 }
 registeredKeyIDs.push_back(slot);return true;});}
// Snapshot only configured bindings, never typed text. Repeated foreground
// registration with the same table is identified by its logged mode/revision.
static void logHotkeyBindings(){
 std::wstring table=L" mode="+std::to_wstring(registeredHotkeyMode)+L" autoLoadKey="+std::to_wstring(hotkeys[11])+L" groups="+std::to_wstring(hotkeyRegistry.groups.size());
 for(const auto&g:hotkeyRegistry.groups){table+=L" [id="+std::to_wstring(g.id)+L" physical="+std::to_wstring(g.key)+L" actions=";
  for(size_t n=0;n<g.actions.size();++n){if(n)table+=L",";table+=std::to_wstring(g.actions[n])+L":"+std::to_wstring(g.bindings[n]);}table+=L"]";}
 static std::wstring previous;if(table==previous)return;previous=table;++hotkeyBindingRevision;
 critical(L"hotkey-bindings revision="+std::to_wstring(hotkeyBindingRevision)+table);
}
static bool commandFresh(DWORD now);
static void requestNativePipPin(){
 if(!extra.nativePip)return;const DWORD now=GetTickCount();
 if(!shared||!commandFresh(now)){notify(L"等待当前对局连接。");return;}
 shared->nativePipPinMatch=commandMatch();shared->nativePipPinTick=now;MemoryBarrier();++shared->nativePipPinRequest;wakeGame();
}
static void registerKeys(){
 for(int id:registeredKeyIDs)UnregisterHotKey(ui,id);
 registeredKeyIDs.clear();hotkeyRegistry.clear();hotkeyPending.clear();typeTap.clear();variantTap.clear();formationTap.clear();
 hotkeyDiagnostics.fallbacks=0;hotkeyDiagnostics.lastError=0;hotkeyDiagnostics.occupied.clear();
 registeredHotkeyMode=desiredHotkeyMode();keysRegistered=registeredHotkeyMode!=0;
 if(!keysRegistered){logHotkeyBindings();return;}
 int failures=0;
 auto finish=[&]{
  synchronizeHotkeyKeys();logHotkeyBindings();
  if(!hotkeyDiagnostics.occupied.empty()){
   std::wstring keys;
   for(WORD chord:hotkeyDiagnostics.occupied){
    if(!keys.empty())keys+=L" / ";
    keys+=keyText(chord);
   }
   notify(L"以下快捷键已被系统或其他应用占用，请更换组合。\n"+keys);
  }else if(failures)notify(L"有 "+std::to_wstring(failures)+L" 个快捷键冲突或注册失败，请更换组合，修改后自动生效。");
 };
 if(registeredHotkeyMode==1){
  for(int i=0;i<3;++i)if(external::watch::firstBinding(extra.watchKeys,i)&&!registerKey(1730+i,WORD(extra.watchKeys[i])))++failures;
  finish();return;
 }
 for(int i=0;i<12;++i)if((i!=8||extra.manualReveal)&&LOBYTE(hotkeys[i])&&!registerKey(1000+i,hotkeys[i]))++failures;
 for(size_t i=0;i<swBindings.size()&&i<64;++i){auto&b=swBindings[i];if((b.id=="IronCurtainSpecial"&&b.key==hotkeys[9])||(b.id=="ChronoSphereSpecial"&&b.key==hotkeys[10]))continue;if(LOBYTE(b.key)&&!registerKey(int(1020+i),b.key))++failures;}
 for(size_t i=0;i<typeBindings.size()&&i<512;++i){auto&b=typeBindings[i];if(!typekeys::firstForKey(typeBindings,unsigned(i)))continue;if(typekeys::reservedByFormation(b.key,extra.formationEnabled,WORD(extra.formationHold))){++failures;continue;}if(!registerKey(int(1100+i),b.key))++failures;}
 for(const auto&entry:autofeatures::Entries)if(entry.setting){const WORD key=WORD(extra.automaticKeys[entry.feature]);if(LOBYTE(key)&&!registerKey(entry.action,key))++failures;}
 if(LOBYTE(ejectKey)&&!registerKey(1696,ejectKey))++failures;
 if(hookSmartUnload&&LOBYTE(unloadKey)&&!registerKey(1698,unloadKey))++failures;
 if(extra.nativePip&&LOBYTE(extra.nativePipKey)&&!registerKey(1750,WORD(extra.nativePipKey)))++failures;
 if(featureavailability::AutoCS&&hookAutoCS&&LOBYTE(csKey)&&!registerKey(1699,csKey))++failures;
 if(extra.sidebarEnabled&&LOBYTE(extra.sidebarKey)&&!registerKey(1734,WORD(extra.sidebarKey)))++failures;
 if(extra.viewZoomEnabled){for(int i=0;i<3;++i)if(!registerKey(1720+i,WORD(extra.viewZoomKeys[i])))++failures;}
 if(LOBYTE(extra.stickyKey)&&!registerKey(1723,WORD(extra.stickyKey)))++failures;
 if(buildAnywhereMode&&extra.placementImplementation==buildingmodes::PlacementEvent&&LOBYTE(extra.placementEventKey)&&!registerKey(placementeventhost::Hotkey,WORD(extra.placementEventKey)))++failures;
 for(int i=0;i<selectedmode::Count;++i)if(LOBYTE(extra.missionModeKeys[i])&&!registerKey(1724+i,WORD(extra.missionModeKeys[i])))++failures;
 if(extra.watchEnabled||extra.watchSecondary)for(int i=0;i<3;++i)if(external::watch::firstBinding(extra.watchKeys,i)&&!registerKey(1730+i,WORD(extra.watchKeys[i])))++failures;
 if(LOBYTE(idleAircraftKey)&&!registerKey(1701,idleAircraftKey))++failures;
 for(int i=0;i<9;++i)if(LOBYTE(socialKeys[i])&&!registerKey(1710+i,socialKeys[i]))++failures;
 if(featureavailability::VariantSelection&&LOBYTE(extra.variantKey)&&!registerKey(1700,WORD(extra.variantKey)))++failures;
 // Destruction never joins a colliding/fanout group, including later edits.
 if(extra.destructSelectedOwner&&LOBYTE(extra.destructSelectedOwnerKey)){
  if(destructOwnerKeyConflict(WORD(extra.destructSelectedOwnerKey))||!destructownerhost::exclusive(hotkeyRegistry,extra.destructSelectedOwnerKey)||
     !registerKey(destructownerhost::Hotkey,WORD(extra.destructSelectedOwnerKey)))++failures;
 }
 finish();
}
static std::wstring serializeIDs(const std::set<std::string>& ids){
 std::wstring result;for(const auto& id:ids){if(!result.empty())result+=L",";result+=wide(id.c_str());}return result;
}
static std::set<std::string> parseIDs(const std::wstring& text){
 std::set<std::string> ids;std::string id;
 for(wchar_t c:text+L","){
  if(c==L','){if(typecatalog::validId(id))ids.insert(id);id.clear();}
  else if(c>32&&c<127)id+=char(c);
 }
 return ids;
}
static void chooseTechProfile(int next){
 profileExceptions[techProfile]=techExceptions;
 techProfile=std::clamp(next,0,2);
 techExceptions=profileExceptions[techProfile];
}
static bool save(){++settingsRevision;saveWriteOK=true;for(int i=0;i<12;++i)write(L"Hotkeys",wide(iniKeys[i]).c_str(),hotkeys[i]);write(L"Display",L"FPS",fps);write(L"Display",L"AdaptiveFPS",infoAdaptive);write(L"Display",L"UnitPanel",unitPanelEnabled);write(L"Display",L"LabelRefreshVersion",1);write(L"Display",L"TopMargin",topMargin);
 write(L"Display",L"LabelScalePercent",labelScalePercent);write(L"Display",L"ConstructionScalePercent",constructionScalePercent);
 for(int i=0;i<7;++i){const wchar_t*names[]={L"Capacity",L"Iron",L"Production",L"AllTransports",L"Psychic",L"Crates",L"TextPanel"};write(L"Display",names[i],SendMessageW(check[i],BM_GETCHECK,0,0)==BST_CHECKED);}
 write(L"Modes",L"AutoRepair",SendMessageW(repairCheck,BM_GETCHECK,0,0)==BST_CHECKED);write(L"Modes",L"RepairUnrepairable",repairUnrepairable);write(L"Experimental",L"NativeTechProduction",techMode);write(L"Modes",L"RepairMs",repairMs);
 write(L"Tech",L"Profile",techProfile);write(L"Tech",L"Implementation",techImplementation);write(L"Tech",L"DirectProduce",techDirectProduce);write(L"Tech",L"DefaultAllow",techDefault);
 profileExceptions[techProfile]=techExceptions;
 std::wstring ids=serializeIDs(techExceptions);
 saveWriteOK=(WritePrivateProfileStringW(L"Tech",L"Exceptions",ids.c_str(),path(L"Assist.ini").c_str())!=FALSE)&&saveWriteOK;
 for(int p=0;p<3;++p){std::wstring key=L"Exceptions"+std::to_wstring(p),v=serializeIDs(profileExceptions[p]);
  saveWriteOK=(WritePrivateProfileStringW(L"Tech",key.c_str(),v.c_str(),path(L"Assist.ini").c_str())!=FALSE)&&saveWriteOK;}
 for(auto&b:swBindings)write(L"SuperHotkeys",wide(b.id.c_str()).c_str(),b.key);
 // Replace each multisz section with one Win32 profile operation. Do not
 // delete the old section first: a crash between erase/rebuild lost bindings.
 std::vector<std::pair<std::string,int>> bindingItems,csItems;
 for(const auto&b:typeBindings)if(LOBYTE(b.key))bindingItems.push_back({b.id,b.key});
 for(const auto&id:csUnits)csItems.push_back({id,1});
 saveWriteOK=writeSection(L"TypeHotkeys",bindingItems)&&saveWriteOK;
 saveWriteOK=writeSection(L"AutoCSUnits",csItems)&&saveWriteOK;
 write(L"Click",L"SidebarWidth",shiftSidebarWidth);write(L"Click",L"SidebarTop",shiftSidebarTop);write(L"Click",L"Enabled",shiftClickEnabled);write(L"Click",L"Mode",shiftClickMode);write(L"Click",L"IntervalMs",shiftClickGap);write(L"Display",L"ToastMs",toastMs);write(L"Modes",L"AutoOreReturn",oreMode);write(L"Modes",L"MagnetronMove",magnetronMode);write(L"NativeOrders",L"MagnetronHoldKey",magnetronKey);write(L"Experimental",L"BuildAnywhere",buildAnywhereMode);write(L"AutoCS",L"HoldEnabled",csHoldEnabled);write(L"AutoCS",L"HoldKey",csHoldKey);
 write(L"OreTypes",L"CustomMiners",oreTypes.customMiners);write(L"OreTypes",L"CustomRefineries",oreTypes.customRefineries);
 saveWriteOK=(WritePrivateProfileStringW(L"OreTypes",L"Miners",oreMiners.c_str(),path(L"Assist.ini").c_str())!=FALSE)&&saveWriteOK;
 saveWriteOK=(WritePrivateProfileStringW(L"OreTypes",L"Refineries",oreRefineries.c_str(),path(L"Assist.ini").c_str())!=FALSE)&&saveWriteOK;
 write(L"TypeSelection",L"DoublePressMs",doubleMs);write(L"AutoCS",L"Enabled",csMode);write(L"AutoCS",L"ToggleKey",csKey);
 write(L"NativeOrders",L"EjectAssist",ejectMode);write(L"NativeOrders",L"EjectToggleKey",ejectKey);write(L"NativeOrders",L"VeteranPercent",veteranPercent);write(L"NativeOrders",L"ElitePercent",elitePercent);
 // Keep the legacy LocalScenarioDisguise INI key so existing preferences survive the policy change.
 write(L"NativeOrders",L"TargetRangeExtraCells",advancedRangeCells);write(L"NativeOrders",L"TargetPriority",advancedTargetPriority);write(L"NativeOrders",L"RemoveUnattackedTargetBPenalty",removeUnattackedTargetBPenalty);write(L"NativeOrders",L"DisableTargetEarlyStop",disableTargetEarlyStop);write(L"NativeOrders",L"LocalScenarioDisguise",targetDisguisedUnits);write(L"NativeOrders",L"DeprioritizeMindControlled",deprioritizeMindControlled);write(L"NativeOrders",L"MovingAcquisition",movingAcquisition);write(L"NativeOrders",L"ExpandMovingAcquisitionUnits",expandMovingAcquisitionUnits);write(L"NativeOrders",L"TargetScanHz",advancedScanHz);write(L"NativeOrders",L"AdvancedHoldKey",advancedKey);write(L"NativeOrders",L"UnloadKey",unloadKey);write(L"NativeOrders",L"PathTimeoutFrames",pathTimeout);
 write(L"Hooks",L"Advanced",hookAdvanced);write(L"Hooks",L"SmartUnload",hookSmartUnload);
 write(L"Hooks",L"Eject",hookEject);write(L"Hooks",L"AutoCS",hookAutoCS);
 write(L"Display",L"CrateResults",0);
 write(L"Display",L"DetailedStatus",showDetails);
 write(L"Scheduler",L"Entry",int(schedulerTarget));
 write(L"Orders",L"MegaMissionBackend",int(megaQueueMode));
 write(L"Orders",L"ObjectEventBackend",int(objectQueueMode));
 saveWriteOK=saveAdditionalSettings()&&saveWriteOK;saveWriteOK=saveCatalogue()&&saveWriteOK;syncTypeConfig();return saveWriteOK;
}
static uint32_t flags(){const uint32_t bits[]={Capacity,Iron,Production,AllTransports,Psychic,Crates,TextPanel};uint32_t r=0;for(int i=0;i<7;++i)if(SendMessageW(check[i],BM_GETCHECK,0,0)==BST_CHECKED)r|=bits[i];if(SendMessageW(repairCheck,BM_GETCHECK,0,0)==BST_CHECKED)r|=AutoRepair;r|=hookpolicy::resolve({hookAdvanced,hookSmartUnload,hookEject,hookAutoCS},true,ejectMode,csMode);if(magnetronMode||extra.magnetronGlobal)r|=MagnetronInput|NativeOrders;if(oreMode)r|=AutoOreReturn;if(buildAnywhereMode)r|=BuildAnywhere;if(csHoldEnabled)r|=CustomCS;if(repairUnrepairable)r|=RepairUnrepairable;return r|additionalFlags();}
static bool commandFocus(){
 HWND fg=GetForegroundWindow();
#ifdef RA2_UNIFIED
 return delivery::focusIsRelevant(foregroundGame(),suite::frontend.contains(fg));
#else
 HWND rootUi=ui?GetAncestor(ui,GA_ROOT):nullptr;
 return delivery::focusIsRelevant(foregroundGame(),
  fg==ui||fg==rootUi||(fg&&(GetAncestor(fg,GA_ROOT)==ui||GetAncestor(fg,GA_ROOT)==rootUi)));
#endif
}
#include "read_only_lifecycle.h"
static controllink::View commandLink(){return {shared!=nullptr,lastData!=0,shared&&(shared->stop!=0||!readonly::commands(shared)),
 incoming.status,incoming.commandStatus,incoming.match};}
static uint32_t commandMatch(){return controllink::identity(commandLink());}
static uint32_t displayMatch(){return externalData&&externalData->status==1?externalData->match:snap.match;}
static bool uninitializedBridgeTimedOut(){return shared&&!commandMatch()&&attachAt&&DWORD(GetTickCount()-attachAt)>8000&&(!lastData||DWORD(GetTickCount()-lastData)>8000)&&shared->request==shared->ack;}
static bool commandChannelReady(){return controllink::ready(commandLink());}
static bool commandFresh(DWORD now){return commandChannelReady()&&DWORD(now-lastData)<1500;}
// These observations explain admission without granting input or changing focus.
static std::wstring hotkeyDiagnosticState(){
 const DWORD now=GetTickCount();const HWND foreground=GetForegroundWindow();DWORD foregroundPid=0,windowPid=0;
 const DWORD foregroundTid=foreground?GetWindowThreadProcessId(foreground,&foregroundPid):0;
 const bool windowValid=game&&IsWindow(game);const DWORD windowTid=windowValid?GetWindowThreadProcessId(game,&windowPid):0;
 return std::wstring(L" hotkeyGate=")+hotkeydiagnostic::name(hotkeyInputMonitor.gate)+
  L" hotkeyServiceCalls="+std::to_wstring(hotkeyInputMonitor.calls)+L" hotkeyPollReads="+std::to_wstring(hotkeyInputMonitor.reads)+
  L" hotkeyServiceBlocked="+std::to_wstring(hotkeyInputMonitor.blocked)+
  L" hotkeyFormationBlocked="+std::to_wstring(hotkeyInputMonitor.perGate[size_t(hotkeydiagnostic::Gate::FormationOwned)])+
  L" hotkeyMiddleBlocked="+std::to_wstring(hotkeyInputMonitor.perGate[size_t(hotkeydiagnostic::Gate::MiddleOwned)])+
  L" hotkeyPhysicalPresses="+std::to_wstring(hotkeyInputMonitor.configuredPresses)+L" hotkeyHeldOnSync="+std::to_wstring(hotkeyInputMonitor.heldOnSync)+
  L" hotkeyChordMatches="+std::to_wstring(hotkeyInputMonitor.chordMatches)+L" hotkeyModifierMismatches="+std::to_wstring(hotkeyInputMonitor.mismatches)+
  L" hotkeyQueued="+std::to_wstring(hotkeyDiagnostics.queued)+L" hotkeyDialogHandled="+std::to_wstring(hotkeyDiagnostics.dialogHandled)+
  L" hotkeyTraceDropped="+std::to_wstring(hotkeyDiagnostics.traceDropped)+L" hotkeyBindingRevision="+std::to_wstring(hotkeyBindingRevision)+
  L" autoLoadKey="+std::to_wstring(hotkeys[11])+L" hostTick="+std::to_wstring(now)+
  L" foreground="+std::to_wstring(foregroundGame())+L" foregroundHwnd="+std::to_wstring(uintptr_t(foreground))+
  L" foregroundPid="+std::to_wstring(foregroundPid)+L" foregroundTid="+std::to_wstring(foregroundTid)+
  L" gameWindowHwnd="+std::to_wstring(uintptr_t(game))+L" gameWindowValid="+std::to_wstring(windowValid)+L" gameWindowIconic="+std::to_wstring(windowValid&&IsIconic(game))+
  L" gameWindowPid="+std::to_wstring(windowPid)+L" gameWindowTid="+std::to_wstring(windowTid)+
  L" formationActive="+std::to_wstring(shared?shared->formationPreview.active:0)+L" formationMatch="+std::to_wstring(shared?shared->formationPreview.match:0)+
  L" formationConsumedUntil="+std::to_wstring(shared?shared->formationConsumedUntil:0)+
  L" middleActive="+std::to_wstring(shared?shared->moOrdersPreview.active:0)+L" middleMatch="+std::to_wstring(shared?shared->moOrdersPreview.match:0);
}
static bool hotkeyTraceAllowed(){
 static DWORD started=0;static uint32_t count=0;const DWORD now=GetTickCount();
 if(DWORD(now-started)>=1000){started=now;count=0;}if(count>=64){++hotkeyDiagnostics.traceDropped;return false;}++count;return true;
}
static void traceHotkeyService(bool context,bool connected,bool formationOwned,bool middleOwned){
 using Gate=hotkeydiagnostic::Gate;
 const Gate gate=!context?(!enabled?Gate::Disabled:!game||!IsWindow(game)?Gate::NoGame:incoming.chat?Gate::Chat:!commandChannelReady()?Gate::ConnectionNotReady:Gate::NotForeground):
  !connected?Gate::Stale:formationOwned?Gate::FormationOwned:middleOwned?Gate::MiddleOwned:Gate::Ready;
 if(hotkeyInputMonitor.begin(gate,pid,commandMatch(),hotkeyBindingRevision,GetTickCount())&&hotkeyTraceAllowed())
  critical(L"hotkey-service pid="+std::to_wstring(pid)+L" mode="+std::to_wstring(registeredHotkeyMode)+hotkeyDiagnosticState());
}
static void traceHotkeyKeys(const uint8_t*keys){
 hotkeyInputMonitor.observe(keys,hotkeyRegistry.groups,[](hotkeydiagnostic::Event event){
  if(!hotkeyTraceAllowed())return;
  critical(std::wstring(L"hotkey-physical kind=")+(event.kind==hotkeydiagnostic::Kind::Press?L"press":L"held-on-sync")+
   L" id="+std::to_wstring(event.id)+L" key="+std::to_wstring(event.key)+L" actualModifiers="+std::to_wstring(event.actualModifiers)+
   L" modifiersMatch="+std::to_wstring(event.modifiersMatch)+L" gate="+hotkeydiagnostic::name(hotkeyInputMonitor.gate)+
   L" pid="+std::to_wstring(pid)+L" match="+std::to_wstring(commandMatch()));
 });
}
// Log configured action edges only, never raw keyboard sampling or per-frame
// diagnostics. Automatic edge records plus bounded service observations separate
// missing input from admission and command failure; chat/background text is not sampled.
static void logHotkeyInput(const wchar_t* stage,int id=0,uint16_t key=0,DWORD messageTick=0){
 if(!hotkeyTraceAllowed())return;
 const DWORD now=GetTickCount();
 const auto* group=hotkeyRegistry.find(id);
 const std::wstring line=std::wstring(L"hotkey-input stage=")+stage+L" id="+std::to_wstring(id)+L" key="+std::to_wstring(key)+
  L" pid="+std::to_wstring(pid)+L" match="+std::to_wstring(commandMatch())+
  L" enabled="+std::to_wstring(enabled)+L" foreground="+std::to_wstring(foregroundGame())+
  L" commandReady="+std::to_wstring(commandChannelReady())+L" fresh="+std::to_wstring(commandFresh(now))+
  L" commandStatus="+std::to_wstring(incoming.commandStatus)+L" chat="+std::to_wstring(incoming.chat)+
  L" displayRenderStatus="+std::to_wstring(snap.renderStatus)+L" messageAgeMs="+std::to_wstring(messageTick?DWORD(now-messageTick):0)+
  L" pending="+std::to_wstring(hotkeyPending.count)+L" backlog="+std::to_wstring(commandQueue.size)+
  L" registrySynchronized="+std::to_wstring(hotkeyRegistry.synchronized)+L" bindingFound="+std::to_wstring(group!=nullptr)+
  L" registryWaiting="+std::to_wstring(group&&group->waiting)+L" registrySuppressed="+std::to_wstring(group&&group->suppressed)+
  L" registryDown="+std::to_wstring(group&&group->down)+L" registryFence="+std::to_wstring(group&&group->fenceTimed?group->fenceTick:0)+
  L" registryEdge="+std::to_wstring(group&&group->edgeTimed?group->edgeTick:0);
 critical(line);
}
static uint32_t currentHardwareBudget(){return shared&&commandFresh(GetTickCount())?shared->hardwareSlotBudget:0;}
static uint32_t requestedHardwareTags(){
 return (extra.privateOutMode==2?slotbudget::PrivateOut:0u)|((extra.keepInputUnlocked||extra.blockTriggerCamera)?slotbudget::Trigger:0u)|(extra.singlePlayerFPS>0?slotbudget::FPS:0u)|(extra.mapVisibility?slotbudget::Map:0u)|(extra.parameterControlRequested()?slotbudget::Control:0u)|(techMode&&techImplementation==buildingmodes::TechParameters?slotbudget::Full:0u)|
  (extra.techEnhance&&extra.techEnhanceImplementation==1?(slotbudget::Enhance|(extra.techEnhanceCompareLevel?slotbudget::Compare:0u)):0u);
}
static bool hardwareBudgetAvailable(uint32_t additional){
 const auto budget=currentHardwareBudget(),wanted=requestedHardwareTags()|additional;
 // Without a fresh register snapshot this is a saved four-slot plan only.
 // Runtime still admits installation using actual registers and ownership.
 return slotbudget::known(budget)?slotbudget::allows(budget,wanted):!(wanted&~1023u)&&slotbudget::count(wanted)<=4;
}
static std::wstring hardwareBudgetReason(uint32_t additional){
 const auto budget=currentHardwareBudget();if(!slotbudget::known(budget))return L"硬件断点预设超出预算：需要 "+std::to_wstring(slotbudget::count(requestedHardwareTags()|additional))+L" 槽，总计只有 4 槽";
 return L"硬件断点不足：本次需要新增 "+std::to_wstring(slotbudget::needed(budget,requestedHardwareTags()|additional))+L" 槽，空闲 "+std::to_wstring(slotbudget::free(budget))+L" 槽";
}
static std::wstring hardwareBudgetStatus(){
 const auto budget=currentHardwareBudget();const auto planned=slotbudget::count(requestedHardwareTags());
 std::wstring text=L"硬件断点：预设 "+std::to_wstring(planned)+L" / 4 槽";
 if(planned>4)text+=L"（超出预算，请关闭一项）";
 if(slotbudget::known(budget))text+=L" · 实际本工具 "+std::to_wstring(slotbudget::owned(budget))+L" · 其他占用 "+std::to_wstring(slotbudget::foreign(budget))+L" · 空闲 "+std::to_wstring(slotbudget::free(budget));
 else text+=L" · 实际占用未测定，启用时复核";
 return text;
}

static bool networkHouseReady(){return extra.networkHouseRequested()&&shared&&shared->networkHousePreserve&&shared->networkHouseStatus==1;}
static std::wstring commandWaitReason(){
 if(!shared)return bridgeFailure.empty()?L"正在连接游戏，指令尚未提交。":bridgeFailure;
 const auto health=gameinput::health(hook);
 if(health.diagnosticValid&&health.stage<0)return L"无法建立游戏连接，请查看 logs/Runtime.log。";
 if(health.postError)return L"游戏暂未响应，指令尚未提交。";
 if(lastData&&!shared->stop&&incoming.status>=0&&DWORD(GetTickCount()-lastData)<1500)
  if(const auto*reason=activation::message(incoming.commandStatus))return reason;
 if(!lastData||!incoming.match){
  if(!health.callbacks)return L"只读连接可用，尚未收到游戏内 Hook 回调；详情见 logs/Runtime.log。";
  if(!health.dispatches)return L"Hook 已回调，正在等待游戏内连接完成；详情见 logs/Runtime.log。";
  return L"游戏已连接，等待可操作的玩家与对局。";
 }
 if(shared->stop)return L"游戏连接正在重建，请稍候。";
 if(incoming.status<0)return L"游戏操作发生异常，已停止发送指令；请重启游戏。详情见 logs/Runtime.log。";
 if(DWORD(GetTickCount()-lastData)>=1500)return L"游戏数据已超过 1.5 秒未更新，等待恢复。";
 if(incoming.status!=1)return L"当前对局尚不可操作，等待游戏恢复。";
 if(const auto*reason=activation::message(incoming.commandStatus))return reason;
 if(incoming.commandStatus!=1)return foregroundGame()?L"游戏已暂停或正在显示菜单，恢复后继续。":L"请切回游戏并恢复运行。";
 if(incoming.chat)return L"请关闭游戏聊天输入框后继续。";
 if(shared->request!=shared->ack)return L"正在等待上一条指令处理完成。";
 return L"正在处理已排队的指令。";
}
static void logCommandWait(){
 const auto health=gameinput::health(hook);
 critical(L"command waiting: "+commandWaitReason()+L" pid="+std::to_wstring(pid)+
  L" thread="+std::to_wstring(gameThread)+L" match="+std::to_wstring(commandMatch())+
  L" status="+std::to_wstring(incoming.status)+L" commandStatus="+std::to_wstring(incoming.commandStatus)+
  L" chat="+std::to_wstring(incoming.chat)+L" dataAge="+std::to_wstring(lastData?DWORD(GetTickCount()-lastData):0)+
  L" dispatches="+std::to_wstring(health.dispatches)+L" readyBits="+std::to_wstring(health.ready)+
  L" wakePending="+std::to_wstring(health.wakePending)+L" postError="+std::to_wstring(health.postError)+
  L" request="+std::to_wstring(shared?shared->request:0)+L" ack="+std::to_wstring(shared?shared->ack:0));
}
static bool userCommand(int c){return c!=OpenTech;}
static DWORD discoverGamePid(); // Same window filter used by attach(), without installing a second Hook.
static bool queueCommand(int c,int arg,int arg2,uint32_t match,int retries=0,DWORD delayMs=0,uint32_t token=0,uint64_t typeHash=0,const delivery::Item*retained=nullptr){
 if(c==PlaceCompletedBuilding)return false; // A frozen placement is never deferred.
 if(c==DestructPlayer)return false; // Current selection is valid only at this input edge.
 if(c==AttackOwnGround)return false; // Never resolve a delayed input against a later selection.
 if(!enabled)return false;
 if(c==RevealMap&&(!extra.experimentalReveal||extra.renderReveal))return false;
 DWORD now=GetTickCount();
 if(!game||!pid||!IsWindow(game)||(shared&&lastData&&incoming.status<0))return false;
 delivery::Item intent{c,arg,arg2,pid,match,retained?retained->created:now,retries,now+delayMs,token,
                       typeHash?typeHash:typeListHash(snap.types,snap.typeCount),retained&&retained->awaitingSample};
 bool queued=intent.awaitingSample?commandQueue.park(intent,now,token):commandQueue.add(intent);
 if(queued){diag(L"staged command="+std::to_wstring(c)+L" pid="+std::to_wstring(pid)+L" match="+std::to_wstring(match)+L" backlog="+std::to_wstring(commandQueue.size));wakeGame();}
 return queued;
}
static void send(int command,int arg=0,int arg2=0,int retries=0,bool fromQueue=false,uint32_t requestToken=0,const delivery::Item*queuedIntent=nullptr){
 if(command==PlaceCompletedBuilding){notify(L"建筑放置须使用原生事件放置快捷键重新提交。");return;}
 if((command==Produce||command==CancelTechProduction)&&!buildingmodes::toolOrders(techImplementation,snap.techOpen)){notify(L"原生面板模式请使用游戏建造栏生产或取消。");return;}
 if(!enabled){notify(L"战术控制已暂停，请先启用后再发送指令。");return;}
 if(command==AttackOwnGround&&!shared&&game)ensureBridge(); // Connect, without staging a stale selection action.
 const DWORD inputAt=GetTickCount();const uint32_t inputPID=pid,inputMatch=commandMatch();const Shared*inputConnection=shared;
 if(command==AttackOwnGround&&(arg||arg2||requestToken||fromQueue||retries||!shared||!game||!pid||!IsWindow(game)||
    !commandFocus()||!commandFresh(inputAt)||incoming.chat||shared->request!=shared->ack||shared->ack!=ack||commandQueue.size||hasSelection||
    shared->selectRequest!=shared->selectAck||shared->pointer.request!=shared->pointer.ack||shared->viewZoomBusy)){
  notify(L"攻击脚下未提交：请等待当前对局及命令连接就绪，再重新按键或点击。");return;
 }
 // Whole-House destruction is an immediate explicit input action. Never
 // carry it across a reconnect, busy bridge or deferred command queue.
 if(command==DestructPlayer&&(!extra.destructSelectedOwner||arg||arg2||requestToken||!shared||!game||!pid||!IsWindow(game)||!commandFresh(GetTickCount())||
    !commandFocus()||incoming.chat||shared->request!=shared->ack||shared->ack!=ack||commandQueue.size||fromQueue||retries||hasSelection||
    shared->selectRequest!=shared->selectAck||shared->pointer.request!=shared->pointer.ack||shared->viewZoomBusy)){
  notify(L"自毁请求未提交：请先开启功能，并等待当前对局及命令连接就绪后重新执行。");return;
 }
 const bool panelCommand=commandsampling::panelMode(command);
 const DWORD panelInputAt=queuedIntent?queuedIntent->created:inputAt;
 // Panel retries require a no-execution receipt for the original click.
 // An unrelated reservation can keep waiting while the mailbox is free.
 if(panelCommand){
  const bool modeValid=command==SetPanelStance?unitmodes::validStance(arg):
   command==SetPanelMagnetron?unitmodes::validMode(arg):arg==0||arg==1;
  if(!modeValid||!requestToken||(fromQueue&&(!queuedIntent||!queuedIntent->awaitingSample))||retries||
     !shared||!inputMatch||!commandFocus()||!commandFresh(inputAt)||incoming.chat||shared->request!=shared->ack||shared->ack!=ack||
     (!fromQueue&&commandQueue.blocksPanelInput())||hasSelection||shared->selectRequest!=shared->selectAck||shared->pointer.request!=shared->pointer.ack)return;
 }
 const bool reservation=command==ProduceReserved||command==ProduceDeferred;
 const uint32_t intentPID=queuedIntent?queuedIntent->pid:inputPID;
 const uint32_t intentMatch=queuedIntent?queuedIntent->match:inputMatch;
 const uint64_t intentTypes=queuedIntent?queuedIntent->typeHash:typeListHash(snap.types,snap.typeCount);
 if(reservation&&(!intentPID||!intentMatch||!inputConnection||pid!=intentPID||commandMatch()!=intentMatch)){
  constructionResult(-13,0,uint32_t(arg2),requestToken);return;
 }
 if(command==OpenTech)arg2=techImplementation;
 if(command==AutoBoard&&!fromQueue)arg=(extra.loadPickupSelected?AutoBoardPickupSelected:0)|
  (extra.loadPickupVehiclesOnly?AutoBoardPickupVehiclesOnly:0);
 if(command==RevealMap&&(!extra.experimentalReveal||(!fromQueue&&!extra.manualReveal))){notify(L"请先开启允许手动地图揭示。");return;}
 if(command==RevealMap&&extra.renderReveal){notify(L"请先将黑幕绘制方式设为关闭；当前绘制补丁与原生揭示不能同时执行。");return;}
 DWORD now=GetTickCount();
 if(game&&!shared)ensureBridge();
 if(command==SmartUnload&&!hookSmartUnload){notify(L"智能卸载功能开关已关闭。");return;}
 if(!game||!pid||!IsWindow(game)){
  // The Tab/cursor bridges may already see a brand-new game while this bridge
  // is still negotiating an old mapping. Capture one explicit UI action for
  // that particular visible game PID and execute it only after a fresh round ACK.
  DWORD candidate=discoverGamePid();
  if(userCommand(command)&&candidate&&commandQueue.add({command,arg,arg2,candidate,delivery::UnknownMatch,now,retries})){
   lastFind=now-2000;notify(L"已发现游戏，指令等待新对局连接后自动提交。");
  }else notify(L"尚未发现可连接的游戏窗口。");
  return;
 }
 if(snap.status<0){notify(L"游戏操作暂不可用，本次指令未执行。");return;}
 readSnapshot();now=GetTickCount();
 if((reservation||queuedIntent)&&(pid!=intentPID||commandMatch()!=intentMatch||shared!=inputConnection||
    (queuedIntent&&delivery::expired(*queuedIntent,now,pid,commandMatch(),true)))){
  if(reservation)constructionResult(-13,0,uint32_t(arg2),requestToken);
  else if(command==AirPathMove)airPathResult(-4,0,uint32_t(arg),requestToken);
  else notify(L"等待期间对局或命令连接已改变，本次指令已取消。");
  return;
 }
 if(panelCommand&&(pid!=inputPID||!inputMatch||commandMatch()!=inputMatch||shared!=inputConnection||DWORD(now-panelInputAt)>commandsampling::PanelFreshMs))return;
 if(command==AttackOwnGround&&(pid!=inputPID||!inputMatch||commandMatch()!=inputMatch||shared!=inputConnection||DWORD(now-inputAt)>150)){
  notify(L"攻击脚下未提交：输入已过期或对局已改变，请重新执行。");return;
 }
 if(command==DestructPlayer&&(pid!=inputPID||!inputMatch||commandMatch()!=inputMatch||shared!=inputConnection||DWORD(now-inputAt)>150)){
  notify(L"自毁请求未提交：输入已过期或对局已改变，请重新选择并执行。");return;
 }
 // arg=0 asks Runtime to validate every current selected unit/UID/House,
 // reject mixed owners and recheck the cross-House network adapter there.
 if(typeIndexedCommand(command,arg)&&intentTypes!=typeListHash(snap.types,snap.typeCount)){
  if(fromQueue&&(command==ProduceReserved||command==ProduceDeferred))constructionResult(-13,0,uint32_t(arg2),requestToken);
  else notify(L"单位清单已改变，请重新选择后提交。");return;
 }
 if(shared&&lastData&&incoming.status<0){notify(commandWaitReason());return;}
 bool connected=shared&&delivery::bridgeReady(incoming.status,commandFresh(now),incoming.chat,
                                               shared->request==ack&&shared->ack==ack);
 // Mode syncing must not enqueue automatically every 50ms.
 // Explicit gameplay commands are staged while the match is loading or bridge is busy.
 if(!connected||(!fromQueue&&!panelCommand&&userCommand(command)&&
                 (commandQueue.nextReadyIndex(now)>=0||commandQueue.has(command)))){
  if(panelCommand)return;
  if(command==AttackOwnGround){notify(L"攻击脚下未提交：连接正忙，请重新执行。");return;}
  if(command==DestructPlayer){notify(L"自毁请求未提交：游戏状态已改变，请重新选择所属方后点击。");return;}
  if(userCommand(command)&&queueCommand(command,arg,arg2,(reservation||queuedIntent)?intentMatch:commandMatch(),
                                       retries,0,requestToken,intentTypes,queuedIntent)){
   if(!queuedIntent||!queuedIntent->awaitingSample){logCommandWait();notify(L"指令已排队，尚未提交。"+commandWaitReason());}
   return;
  }
  if(userCommand(command)&&commandQueue.size>=delivery::Capacity){notify(L"待处理命令已满，本次未加入，请稍后再试。");return;}
  notify(commandWaitReason());
  return;
 }
 if(userCommand(command)&&(!queuedIntent||!queuedIntent->awaitingSample))critical(L"command-submit command="+std::to_wstring(command)+L" match="+std::to_wstring(commandMatch())+
  L" request="+std::to_wstring(shared->request+1)+L" source="+(fromQueue?std::wstring(L"queue"):std::wstring(L"input"))+
  (command==AutoBoard?L" pickupOptions="+std::to_wstring(arg):std::wstring{}));
 else diag(L"send command="+std::to_wstring(command)+L" match="+std::to_wstring(snap.match)+L" req="+std::to_wstring(shared->request+1));
 if(command==OpenTech){int requested=0;
  for(int i=0;i<MaxTypes;++i){shared->techAllowed[i]=i<snap.typeCount&&techAllowed(snap.types[i]);requested+=shared->techAllowed[i]!=0;}
  diag(L"Tech request implementation="+std::to_wstring(techImplementation)+L" profile="+std::to_wstring(techProfile)+L" selected="+std::to_wstring(requested)+L" match="+std::to_wstring(snap.match));
 }
 inFlightMatch=(reservation||queuedIntent)?intentMatch:commandMatch();inFlightRetries=retries;sentAt=now;
 inFlightIntent=queuedIntent?*queuedIntent:delivery::Item{command,arg,arg2,pid,inFlightMatch,panelCommand?panelInputAt:now,retries,0,requestToken,intentTypes};
 shared->requestTypeHash=intentTypes;
 shared->requestToken=requestToken;shared->command=command;shared->arg=arg;shared->arg2=arg2;
 shared->requestTick=panelCommand?panelInputAt:now;shared->requestMatch=reservation?intentMatch:commandMatch();
 MemoryBarrier();
 if(command==RevealMap)revealpermission::beforeRequest(shared->flags,extra.experimentalReveal,[&]{InterlockedIncrement((volatile LONG*)&shared->request);});
 else InterlockedIncrement((volatile LONG*)&shared->request);
 wakeGame();
}
// A priority mailbox within the same Shared protocol. Game-side selection is
// consumed by tick() under the same manager lease, without a separate hook.
static uint32_t pendingSelectionObject=0;
static void serviceSelection(){
 if(!shared)return;if(!enabled||!readonly::commands(shared)){hasSelection=false;return;}DWORD now=GetTickCount();uint32_t receipt=shared->selectAck;
 if(receipt!=selectionAck){MemoryBarrier();selectionAck=receipt;
  selectionLatency=DWORD(now-shared->selectTick);
  if(!hasSelection&&shared->selectResult==-8)notify(L"请先关闭游戏聊天输入框。");
  if(diagEnabled)diag(L"selection ack="+std::to_wstring(receipt)+L" result="+std::to_wstring(shared->selectResult)+L" count="+std::to_wstring(shared->selectCount));
 }
 if(!hasSelection)return;
 if(pendingSelection.pid!=pid||!pendingSelection.match||pendingSelection.match!=snap.match||DWORD(now-pendingSelection.created)>1500){hasSelection=false;return;}
 if((pendingSelection.arg>=0||pendingSelection.arg==-3)&&pendingSelection.typeHash!=typeListHash(snap.types,snap.typeCount)){
  hasSelection=false;notify(L"单位清单已改变，请重新选择后提交。");return;
 }
 if(!commandFocus()||!commandFresh(now)||snap.chat)return;
 if(shared->selectRequest!=shared->selectAck){wakeGame();return;}
 shared->selectObjectID=pendingSelectionObject;shared->selectIndex=pendingSelection.arg;shared->selectGlobal=pendingSelection.arg2;
 shared->selectTick=pendingSelection.created;shared->selectMatch=pendingSelection.match;shared->selectTypeHash=pendingSelection.typeHash;memcpy(shared->selectTypes,pendingSelectionTypes,sizeof pendingSelectionTypes);
 MemoryBarrier();InterlockedIncrement((volatile LONG*)&shared->selectRequest);hasSelection=false;
 wakeGame();
}
static void sendSelection(int index,bool global,const uint8_t* mask=nullptr,uint32_t object=0){
 if(!enabled){notify(L"战术控制已暂停，请先启用后再选兵。");return;}
 // Freeze the identity that gave meaning to the index/mask before any
 // connection refresh. Selection never acquires a later match identity.
 const delivery::Item intent{SelectType,index,int(global),pid,snap.match,GetTickCount(),0,0,0,typeListHash(snap.types,snap.typeCount)};
 pendingSelectionObject=object;
 if(mask)memcpy(pendingSelectionTypes,mask,sizeof pendingSelectionTypes);else memset(pendingSelectionTypes,0,sizeof pendingSelectionTypes);
 if(!shared)ensureBridge();
 pendingSelection=intent;hasSelection=true;
 serviceSelection();
}
static void logPlanning(const planner::World&w,const wchar_t* reason){
 static DWORD lastLog;DWORD now=GetTickCount();if(lastLog&&DWORD(now-lastLog)<5000)return;lastLog=now;
 int miners=0,full=0,paused=0,automatic=0;uint32_t firstID=0;double firstLoad=0;int firstLimit=0,firstMission=0;
 for(int i=0;i<w.count;++i){const auto&a=w.actors[i];if(!(a.flags&planner::Harvester))continue;
  ++miners;double load=ore::storageAmount(a.storage);full+=a.storageLimit>0&&load>=a.storageLimit;
  paused+=(a.flags&planner::OrePaused)!=0;automatic+=ore::automaticMission(a.mission);
  if(!firstID){firstID=a.id;firstLoad=load;firstLimit=a.storageLimit;firstMission=a.mission;}
 }
 critical(L"planner reason="+std::wstring(reason)+L" match="+std::to_wstring(w.match)+
  L" worldFrame="+std::to_wstring(w.frame)+L" controlFrame="+std::to_wstring(snap.frame)+L" ageMs="+std::to_wstring(DWORD(now-w.tick))+
  L" oreEnabled="+std::to_wstring(shared&&(shared->flags&AutoOreReturn)!=0)+L" miners="+std::to_wstring(miners)+
  L" full="+std::to_wstring(full)+L" manualPaused="+std::to_wstring(paused)+L" automaticMission="+std::to_wstring(automatic)+
  L" refineries="+std::to_wstring(w.refineryCount)+L" sampleMiner="+std::to_wstring(firstID)+
  L" cargo="+std::to_wstring(firstLoad)+L" capacity="+std::to_wstring(firstLimit)+L" mission="+std::to_wstring(firstMission)+
  L" jobs="+std::to_wstring(plannerState.queued)+L" issued="+std::to_wstring(plannerState.issued)+
  L" oreBypasses="+std::to_wstring(plannerState.oreBypasses)+L" yieldAttempts="+std::to_wstring(plannerState.oreYieldAttempts)+L" turnTimeouts="+std::to_wstring(plannerState.oreTurnTimeouts)+
  L" planRequest="+std::to_wstring(shared->planRequest)+L" planAck="+std::to_wstring(shared->planAck)+
  L" result="+std::to_wstring(shared->planResult)+L" accepted="+std::to_wstring(shared->planAcceptedMask)+L" rejected="+std::to_wstring(shared->planRejectedMask));
}
template<class Input,class Output>static void serviceValueTask(compute::ValueTask<Input,Output>&worker,volatile uint32_t&request,volatile uint32_t&computed,
 const Input&source,Output&destination,volatile long*inputSequence=nullptr,volatile long*resultSequence=nullptr,uint32_t cadence=0){
 // Publish a completed in-flight result against its original source serial.
 // A newer captured frame must not starve a slower but still valid result.
 auto result=worker.get();
 if(result&&result->generation==planningGeneration&&compute::newer(result->task,computed)&&result->value.match==uint32_t(snap.match)&&
    freshness::valid(result->value.match,snap.match,result->value.tick,result->value.frame,GetTickCount(),snap.frame,freshness::Cooperative)){
  if(resultSequence)InterlockedIncrement(resultSequence);MemoryBarrier();destination=result->value;computed=result->task;MemoryBarrier();if(resultSequence)InterlockedIncrement(resultSequence);wakeGame();
 }
 const uint32_t task=request;if(!task||task==computed)return;
 const long batch=shared->computeFrameSeq;if(batch&1)return;
 const long seq=inputSequence?*inputSequence:0;if(seq&1)return;MemoryBarrier();
 if(worker.needs(planningGeneration,task,seq)&&worker.ready(GetTickCount(),cadence)){
  auto input=worker.acquire();compute::copyInput(*input,source);MemoryBarrier();
  if(batch!=shared->computeFrameSeq||task!=request||(inputSequence&&seq!=*inputSequence)||input->match!=uint32_t(snap.match)||input->frame!=shared->computeFrame||input->match!=shared->computeFrameMatch)return;
  worker.submit(planningGeneration,task,seq,std::move(input));worker.started(GetTickCount());
 }
}
static void serviceCalculationTasks(){
 if(!shared||!commandFresh(GetTickCount()))return;bindCalculations();
 serviceValueTask(dodgeTask,shared->dodgeTask,shared->dodgeComputed,shared->dodgeInput,shared->dodgeResult,&shared->dodgeInputSeq,&shared->dodgeResultSeq);
 serviceValueTask(burstTask,shared->burstTask,shared->burstComputed,shared->burstInput,shared->burstResult,&shared->burstInputSeq,&shared->burstResultSeq);
 serviceValueTask(missileTask,shared->missileTask,shared->missileComputed,shared->missileInput,shared->missileResult,&shared->missileInputSeq,&shared->missileResultSeq,1000u/std::clamp(uint32_t(shared->missileScanHz),1u,60u));
 serviceValueTask(unloadTask,shared->unloadTask,shared->unloadComputed,shared->unloadInput,shared->unloadResult,&shared->unloadInputSeq,&shared->unloadResultSeq);
 serviceValueTask(loadTask,shared->loadTask,shared->loadComputed,shared->loadInput,shared->loadResult,nullptr,&shared->loadResultSeq);
 serviceValueTask(repairTask,shared->repairTask,shared->repairComputed,shared->repairInput,shared->repairResult,nullptr,&shared->repairResultSeq);
}
static planner::Parameters plannerParameters(){
 planner::Parameters p;p.flags=compute::plannerFlags(shared->flags,shared->computeApplied,false);p.modes=compute::magnetronIntents(shared->computeApplied,false);
 p.veteran=veteranPercent;p.elite=elitePercent;p.timeout=pathTimeout;p.hz=advancedScanHz;p.priority=int(targetselection::packScanOptions(uint32_t(advancedTargetPriority),removeUnattackedTargetBPenalty,disableTargetEarlyStop,movingAcquisition,expandMovingAcquisitionUnits,targetDisguisedUnits,deprioritizeMindControlled));p.range=advancedRangeCells;
 p.drop=extra.magnetronDrop&&!compute::inside(shared->computeApplied,compute::MagnetronDrop);p.observeDrop=extra.magnetronDrop&&!compute::inside(shared->computeApplied,compute::MagnetronDrop);return p;
}
static void plannerStatistics(){
 shared->plannerTracking=plannerState.tracking;
 if(!compute::inside(shared->computeApplied,compute::Ore)){snap.oreYielded=plannerState.yielded;snap.oreQueued=plannerState.queued;snap.oreDocking=plannerState.docking;snap.oreIssued=plannerState.issued;
  snap.oreDelivered=plannerState.oreDelivered;snap.oreUnverified=plannerState.oreUnverified;}
 snap.magnetShots=incoming.magnetShots+plannerState.magnetShots;snap.magnetUnverified=incoming.magnetUnverified+plannerState.magnetUnverified;
}
static void servicePlanner(){
 if(!shared||!enabled||snap.status!=1||!commandFresh(GetTickCount()))return;bindCalculations();
 plannerStatistics();
 const uint32_t receipt=shared->planAck;
 if(receipt!=plannerAck){MemoryBarrier();plannerAck=receipt;const uint32_t accepted=shared->planAcceptedMask,rejected=shared->planRejectedMask;
  if(diagEnabled)diag(L"plan ack="+std::to_wstring(receipt)+L" result="+std::to_wstring(shared->planResult)+L" accepted="+std::to_wstring(accepted)+L" rejected="+std::to_wstring(rejected));
  for(size_t i=0;i<submittedPlan.size()&&i<planner::MaxOrders;++i){
   auto kind=planner::Receipt::Expired;if(accepted&(1u<<i))kind=planner::Receipt::Accepted;
   else if((rejected&(1u<<i))&&shared->planResult!=-7)kind=planner::Receipt::Rejected;
   plannerReceipts.push_back({submittedPlan[i],submittedPlanFrame,kind});
  }
  submittedPlan.clear();
 }
 if(shared->planRequest!=shared->planAck)return;
 // Only a completed immutable value can enter the existing command mailbox.
 // Changing settings, chat, source expiry or a new bridge rejects old orders;
 // expiration is returned to the worker before its next stateful step.
 if(planningBusy){
  auto result=plannerWorker.get();if(!result||result->generation!=planningGeneration||result->serial!=planningSerial)return;
  planningBusy=false;if(result->match==uint32_t(snap.match)){plannerState=result->statistics;plannerMicros=result->micros;}else{plannerState={};plannerMicros=0;}plannerStatistics();
  if(result->parameters==plannerParameters()&&!snap.chat&&freshness::valid(result->match,snap.match,result->tick,result->frame,GetTickCount(),snap.frame,freshness::Tactical)){
   submittedPlan=result->orders;
   if(!submittedPlan.empty()){
    memcpy(shared->plan,submittedPlan.data(),submittedPlan.size()*sizeof(planner::Order));shared->planCount=int(submittedPlan.size());shared->planMatch=result->match;shared->planTick=result->tick;shared->planFrame=result->frame;submittedPlanFrame=result->frame;
    MemoryBarrier();InterlockedIncrement((volatile LONG*)&shared->planRequest);wakeGame();return;
   }
  }else for(const auto&o:result->orders)plannerReceipts.push_back({o,result->frame,planner::Receipt::Expired});
 }
 const auto parameters=plannerParameters();if(!parameters.flags&&!parameters.drop&&!parameters.observeDrop&&!plannerState.tracking&&plannerReceipts.empty())return;
 const long batch=shared->computeFrameSeq;if(batch&1)return;
 const long seq=shared->worldSeq;if((seq&1)||seq==worldRevision||snap.chat)return;
 static planner::WorldPool inputWorlds;auto input=inputWorlds.acquire();if(!input)return;auto&w=*input;MemoryBarrier();
 w.match=shared->world.match;w.tick=shared->world.tick;w.frame=shared->world.frame;w.count=shared->world.count;w.intentCount=shared->world.intentCount;w.refineryCount=shared->world.refineryCount;w.inputSerial=shared->world.inputSerial;w.combatCount=shared->world.combatCount;
 if(!planner::validWorldCounts(w.count,w.intentCount,w.refineryCount)||w.combatCount<0||w.combatCount>planner::MaxCombatProbes)return;
 memcpy(w.combat,shared->world.combat,size_t(w.combatCount)*sizeof(planner::CombatProbe));memcpy(w.actors,shared->world.actors,size_t(w.count)*sizeof(planner::Actor));memcpy(w.intents,shared->world.intents,size_t(w.intentCount)*sizeof(planner::Intent));memcpy(w.refineries,shared->world.refineries,size_t(w.refineryCount)*sizeof(planner::Refinery));MemoryBarrier();
 if(seq!=shared->worldSeq||batch!=shared->computeFrameSeq||w.frame>shared->computeFrame||w.match!=shared->computeFrameMatch)return;
 if(w.match==uint32_t(snap.match)&&w.frame>snap.frame){wakeGame();return;}
 worldRevision=seq;
 if(!freshness::valid(w.match,snap.match,w.tick,w.frame,GetTickCount(),snap.frame,freshness::Tactical)){logPlanning(w,L"stale-source");wakeGame();return;}
 planner::TaskInput job;job.generation=planningGeneration;job.serial=++planningSerial;job.world=std::move(input);job.parameters=plannerParameters();job.receipts=std::move(plannerReceipts);plannerReceipts.clear();
 planningBusy=true;plannerWorker.submit(std::move(job));
}

struct RetiredBridge {Shared*state;HANDLE mapping;HMODULE module;gameinput::Subscription hook;HWND window;DWORD lastWake;DWORD thread;std::shared_ptr<const external::ProcessConnection> process;};
static std::vector<RetiredBridge> retiredBridges;
static bool bridgeClosePending=false;
static constexpr UINT_PTR BridgeCloseTimer=3902;
static void wakeRetiredBridge(RetiredBridge&r){
 // HWND destruction does not destroy a thread's message queue. Wake that
 // queue directly so the existing hook can acknowledge its own stop.
 gameinput::wake(r.hook);
 HANDLE thread=OpenThread(SYNCHRONIZE,FALSE,r.thread);
 bool ended=thread?WaitForSingleObject(thread,0)==WAIT_OBJECT_0:GetLastError()==ERROR_INVALID_PARAMETER;
 if(thread)CloseHandle(thread);
 if(!ended)return;
 auto candidate=external::discovery::scan(r.state->pid).best;
 if(candidate.pid!=r.state->pid||!candidate.window||!candidate.thread)return;
 auto cleanup=gameinput::install(gameentry::Client::Assist,candidate.thread,r.state->pid,candidate.window);
 if(!cleanup)return;
 gameinput::release(gameentry::Client::Assist,r.hook);r.hook=cleanup;r.window=candidate.window;r.thread=candidate.thread;
 gameinput::wake(r.hook);
}
static void reapBridges(){DWORD now=GetTickCount();for(size_t i=0;i<retiredBridges.size();){auto&r=retiredBridges[i];bool dead=r.process&&!r.process->alive();if(!r.process){HANDLE process=OpenProcess(SYNCHRONIZE,FALSE,r.state->pid);dead=process?WaitForSingleObject(process,0)==WAIT_OBJECT_0:GetLastError()==ERROR_INVALID_PARAMETER;if(process)CloseHandle(process);}
 if(r.state->stop==2||dead){DWORD finished=r.state->pid;gameinput::release(gameentry::Client::Assist,r.hook);UnmapViewOfFile(r.state);CloseHandle(r.mapping);retiredBridges.erase(retiredBridges.begin()+i);if(finished==pid)bridgeRetryAt=0;}
 else{if(DWORD(now-r.lastWake)>=100){r.lastWake=now;wakeRetiredBridge(r);}++i;}}
}
static void releaseBridge(){
 external::setMonitorWorldProducer({});
 // Logical lease loss happens here, even if a retired view stays mapped for
 // Runtime cleanup. Never wait for a later paint to notice shared=nullptr.
 nativeviewhost::mappingLost(shared);
 commandcursor::clear();
 if(hook)logBridgeHealth(true); // preserve the last IPC evidence before unmapping
 resetPlanning();submittedPlan.clear();worldRevision=-1;plannerAck=0;hasSelection=false;selectionAck=0;cooperativeDelivered=cooperativeReceipt=0;retryCooperative=false;submittedCooperative.clear();acceptedCooperative.clear();processedCooperative.clear();cooperativeSourcePool={};
 if(shared&&hook){shared->stop=1;wakeGame();retiredBridges.push_back({shared,mapping,module,hook,game,GetTickCount(),gameThread,externalReader.connectionIdentity()});}
 else{if(hook)gameinput::release(gameentry::Client::Assist,hook);if(shared)UnmapViewOfFile(shared);if(mapping)CloseHandle(mapping);}
 hook=0;shared=nullptr;mapping=nullptr;module=nullptr;lastData=attachAt=lastPulse=0;incoming={};snapshotSeq=~0u;lastReceiptWrite=lastReceiptMatch=0;reapBridges();
}
static coreisolation::HostLease gameCoreIsolation;
static void syncGameCoreIsolation(){
 if(!game||!pid||!gameThread)return;
 DWORD actualPid=0;const DWORD actualTid=GetWindowThreadProcessId(game,&actualPid);
 if(actualPid!=pid||actualTid!=gameThread)return;
 static DWORD reportedPid=0,reportedTid=0;static std::wstring reported;
 std::wstring result;
 if(!value(L"Performance",L"GameCoreIsolation",1)){
  if(gameCoreIsolation.active()){const bool restored=gameCoreIsolation.reset();result=L"disabled host-restored="+std::to_wstring(restored);}
  else result=L"disabled";
 }else result=gameCoreIsolation.attach(pid,gameThread);
 if(result!=L"unchanged"&&(reportedPid!=pid||reportedTid!=gameThread||reported!=result)){
  critical(L"game-core-isolation pid="+std::to_wstring(pid)+L" tid="+std::to_wstring(gameThread)+L" "+result);
  reportedPid=pid;reportedTid=gameThread;reported=result;
 }
}
static void retireHostCameos();
static void retirePreviewWorkers();
static void detach(const wchar_t*reason=L"unspecified"){if(gameCoreIsolation.active()){const bool restored=gameCoreIsolation.reset();critical(L"game-core-isolation detach restore="+std::to_wstring(restored));}retireHostCameos();logResourcePressure(L"detach-begin",true);renderupgrade::retireSession();watchhost::retireSession();retirePreviewWorkers();overlaycompositor::host().retireSession();clearPassengerDisplay();watchwindows::hide();minimap::clear();hideAircraftButton();resetConstruction();resetAirPath();resetPlacementEvent();hotkeyPending.clear();pointerMatches.clear();
 resetPlanning();submittedPlan.clear();worldRevision=-1;plannerAck=0;hasSelection=false;selectionAck=0;
 DWORD exitCode=0;bool exitKnown=gameProcess&&GetExitCodeProcess(gameProcess,&exitCode);
 critical(L"detach pid="+std::to_wstring(pid)+L" reason="+reason+L" hostEnabled="+std::to_wstring(enabled)+L" processExitCode="+(exitKnown?hex32(exitCode):L"unavailable")+
  L" stillActive="+std::to_wstring(exitKnown&&exitCode==STILL_ACTIVE));commandQueue.clear();inFlightMatch=0;inFlightRetries=0;sentAt=0;lastStallLog=0;typeTap.clear();
 releaseBridge();externalData=nullptr;externalWorldSource.reset();externalSourceConfirmed=false;externalPublished={};externalSampler.reset();externalReader.close();externalAt=0;
 bridgeAttempts=0;bridgeBlocked=false;bridgeRetryAt=0;bridgeFailure.clear();
 if(gameProcess)CloseHandle(gameProcess);gameProcess=nullptr;lastProcessCheck=0;game=nullptr;pid=0;gameThread=0;snap={};overlayRecovery.suspend();motion.clear();statusMotion.clear();labelRasters.clear();clearEnemyDisplay();clearOwnedDisplay();hideWorldOverlay();hideSidebarOverlay();
 logResourcePressure(L"detach-dispatched",true); // asynchronous retire may still be in flight
}
static bool boundGameAlive(){
 if(!game||!IsWindow(game))return false;
 DWORD actualPid=0;DWORD actualThread=GetWindowThreadProcessId(game,&actualPid);
 if(actualPid!=pid||actualThread!=gameThread||!actualPid)return false;
 return (gameProcess&&WaitForSingleObject(gameProcess,0)==WAIT_TIMEOUT)||externalReader.alive();
}
// The process list is authoritative for discovery; window selection is a
// separate step. This avoids rejecting protected launchers just because the
// game window is hidden, owned, or not the largest top-level window.
static DWORD discoverGamePid(){return external::discovery::scan().best.pid;}
static bool bridgeFailed(const std::wstring&reason,DWORD error=0){
 const auto text=reason+(error?L"（错误代码 "+std::to_wstring(error)+L"）":L"");
 if(bridgeFailure!=text){bridgeFailure=text;critical(L"command bridge failure: "+text+L" pid="+std::to_wstring(pid)+L" thread="+std::to_wstring(gameThread));}
 setStatus(text);return false;
}
static bool bridgeConnectFailed(const std::wstring&reason,DWORD error=0){
 // Loading, installation and cleanup may block. Start the quiet retry window
 // after they finish, so a timeout cannot consume its own backoff.
 bridgeRetryAt=GetTickCount()+(bridgeAttempts>=3?30000:2000);
 return bridgeFailed(reason,error);
}
// A new Host cannot assume identity projection while a previous controller's
// Runtime may still own R. Probe before the first read-only sample as well as
// before creating a command mapping; an absent name alone cannot retire a
// previously observed active lease. The helper owns the bounded retry clock.
static void observeNativeViewportPrior(const Shared*prior,bool valid){
 const auto expected=nativeviewhost::processIdentity();
 if(valid&&prior&&prior->pid==expected.pid)nativeviewhost::probeExisting(expected,prior);
 else nativeviewhost::probeUnknown(expected);
}
static void probeNativeViewportMapping(){
 if(!pid||shared||!nativeviewhost::probeDue())return;
 const auto expected=nativeviewhost::processIdentity();
 if(!expected.pid||expected.pid!=pid){nativeviewhost::probeUnknown(expected);return;}
 wchar_t name[100];mappingName(name,expected.pid);
 HANDLE probe=OpenFileMappingW(FILE_MAP_READ,FALSE,name);
 if(!probe){
  const DWORD error=GetLastError();
  if(error==ERROR_FILE_NOT_FOUND)nativeviewhost::probeAbsent(expected);
  else nativeviewhost::probeUnknown(expected);
  return;
 }
 const Shared*view=static_cast<const Shared*>(MapViewOfFile(probe,FILE_MAP_READ,0,0,sizeof(Shared)));
 if(view){
  const bool valid=view->magic==Magic&&view->version==Version&&view->pid==expected.pid;
  if(valid)nativeviewhost::probeExisting(expected,view);
  else nativeviewhost::probeUnknown(expected);
  UnmapViewOfFile(view);
 }else nativeviewhost::probeUnknown(expected);
 CloseHandle(probe);
}
static bool ensureBridge(){
 if(!enabled&&(!secondaryDisplayRequested()||!externalReader.canRead()))return false;
 // A paused secondary consumer needs the same Runtime producer, admitted
 // strictly as read-only before its first callback; it never enables commands.
 if(shared)return true;
 // Runtime feature maintenance still checks local playable state and exact signatures.
 if(!game)return false;
 DWORD now=GetTickCount();
 probeNativeViewportMapping();
 if(!game||bridgeBlocked||(bridgeRetryAt&&int32_t(now-bridgeRetryAt)<0))return false;
 if(!gameinput::runtimeAvailable()){
  const DWORD error=GetLastError();
  if(error==ERROR_IO_PENDING){bridgeRetryAt=GetTickCount()+75;bridgeFailure.clear();setStatus(L"正在连接游戏运行组件，请稍候。");return false;}
  ++bridgeAttempts;return bridgeConnectFailed(L"运行组件缺失或版本不匹配，请完整更新工具箱",error);
 }
 // Validate before allocating a command mapping or counting an install
 // attempt. A broker which is still starting retains its process and mailbox.
 const HMODULE candidateModule=gameinput::runtimeModule();
 if(!gameinput::assistIdentity(candidateModule,Version,sizeof(Shared),MappingPrefix.text)){
  const DWORD error=GetLastError();
  if(error==ERROR_IO_PENDING){bridgeRetryAt=GetTickCount()+75;bridgeFailure.clear();setStatus(L"正在连接游戏运行组件，请稍候。");return false;}
  ++bridgeAttempts;bridgeBlocked=true;diag(L"Assist bridge protocol/structure mismatch");
  return bridgeConnectFailed(L"运行组件版本不匹配，请完整更新工具箱。",error);
 }
 now=GetTickCount();
 gameinput::NativeWindowProbe native{};
 if(!gameinput::nativeWindow(pid,gameThread,&native)){
  // Readiness is not an installation failure. Retry promptly without using
  // the failure backoff or leaving an uninitialized mapping behind.
  static DWORD lastProbe=0,probePid=0;
  if(pid!=probePid||DWORD(now-lastProbe)>=5000){lastProbe=now;probePid=pid;
   critical(L"native-window-check read="+std::to_wstring(native.read)+L" raw="+hex32(native.raw)+
    L" owner="+std::to_wstring(native.owner)+L" actualTid="+std::to_wstring(native.thread)+
    L" expectedPid="+std::to_wstring(pid)+L" expectedTid="+std::to_wstring(gameThread)+L" error="+std::to_wstring(native.error));
  }
  bridgeRetryAt=GetTickCount()+250;return bridgeFailed(L"等待游戏主窗口就绪，功能将自动连接",native.error);
 }
 ++bridgeAttempts;bridgeRetryAt=now+(bridgeAttempts>=3?30000:2000);
 critical(L"bridge-connect-attempt="+std::to_wstring(bridgeAttempts)+L" pid="+std::to_wstring(pid)+L" thread="+std::to_wstring(gameThread));
 wchar_t n[100];mappingName(n,pid);
 mapping=CreateFileMappingW(INVALID_HANDLE_VALUE,nullptr,PAGE_READWRITE,0,sizeof(Shared),n);
 DWORD mappingError=GetLastError();if(!mapping)return bridgeConnectFailed(L"创建命令共享内存失败",mappingError);
 if(mappingError==ERROR_ALREADY_EXISTS){
  Shared*prior=(Shared*)MapViewOfFile(mapping,FILE_MAP_ALL_ACCESS,0,0,sizeof(Shared));
  const DWORD viewError=prior?0:GetLastError();
  bool valid=prior&&prior->magic==Magic&&prior->version==Version&&prior->pid==pid;
  observeNativeViewportPrior(prior,valid);
  bool ours=valid&&prior->owner==GetCurrentProcessId(),ownerDead=false;
  if(valid&&!ours){HANDLE process=OpenProcess(SYNCHRONIZE,FALSE,prior->owner);ownerDead=process?WaitForSingleObject(process,0)==WAIT_OBJECT_0:GetLastError()==ERROR_INVALID_PARAMETER;if(process)CloseHandle(process);}
  bool stopped=valid&&(ours||ownerDead)&&prior->stop==2;
  if(!stopped){
   if(valid&&(ours||ownerDead)){
    bool pending=false;for(const auto&r:retiredBridges)if(r.state->pid==pid)pending=true;
    if(!pending){prior->stop=1;HMODULE cleanupModule=gameinput::runtimeModule();auto cleanupHook=gameinput::install(gameentry::Client::Assist,gameThread,pid,game);
     if(cleanupHook){retiredBridges.push_back({prior,mapping,cleanupModule,cleanupHook,game,now-100,gameThread,externalReader.connectionIdentity()});prior=nullptr;mapping=nullptr;reapBridges();}
    }
   }
   std::wstring reason=!valid?L"已有命令映射的大小/协议不匹配；请退出游戏和旧工具箱，再启动新版本。":
    (!ours&&!ownerDead?L"另一工具箱仍持有此游戏的命令连接；请先关闭旧工具箱。":L"旧命令桥尚未完成卸载；若持续等待，请退出游戏并重新启动。");
   if(prior)UnmapViewOfFile(prior);if(mapping)CloseHandle(mapping);mapping=nullptr;
   return bridgeConnectFailed(reason,viewError);
  }
  UnmapViewOfFile(prior);
 }
 shared=(Shared*)MapViewOfFile(mapping,FILE_MAP_ALL_ACCESS,0,0,sizeof(Shared));if(!shared){DWORD error=GetLastError();releaseBridge();return bridgeConnectFailed(L"映射命令共享内存失败",error);}
 uint32_t hostWindow=gameinput::windowToken(ui);if(!hostWindow){releaseBridge();return bridgeConnectFailed(L"工具箱窗口句柄无法与 32 位运行组件互通",ERROR_INVALID_WINDOW_HANDLE);}
 memset(shared,0,sizeof *shared);shared->viewportHostCapabilities=nativeviewportprojection::HostHandshake;
 shared->debugVisible=(debugPageActive?featurediag::ProbeBit:0u)|(diagEnabled?featurediag::LogBit:0u);
 shared->magic=Magic;shared->version=Version;shared->pid=pid;shared->owner=GetCurrentProcessId();shared->hostWindow=hostWindow;shared->heartbeat=now;shared->readOnly=enabled?0u:1u;shared->readOnlyRequest=enabled?0u:1u;shared->flags=enabled?flags():0u;shared->scanMs=8;shared->repairMs=repairMs;shared->externalDisplay=1;shared->driverMode=schedulerMode;shared->driverTarget=schedulerTarget;
 shared->megaQueueMode=megaQueueMode;shared->objectQueueMode=objectQueueMode;shared->driverStatus=0;if(enabled){syncAdditional();syncTypeConfig();}
 shared->clockTick=now;shared->clockStart=0;shared->clockFrequency=0;
 module=candidateModule;
 hook=gameinput::install(gameentry::Client::Assist,gameThread,pid,game);
 if(!hook){DWORD error=GetLastError();std::wstring stage=gameinput::installationStage();releaseBridge();
  if(error==ERROR_IO_PENDING){
   // No subscription was acquired. Keep retiring the old Target without
   // charging its asynchronous cleanup to the installation failure budget.
   if(bridgeAttempts>0)--bridgeAttempts;
   bridgeRetryAt=GetTickCount()+75;bridgeFailure.clear();setStatus(L"正在连接游戏运行组件，请稍候。");return false;
  }
  const auto capacity=gameinput::capacity();
  critical(L"hook-install-failed stage="+stage+L" Win32="+std::to_wstring(error)+
   L" hostBits="+std::to_wstring(sizeof(void*)*8)+L" targets="+std::to_wstring(capacity.targets)+L"/8 subscriptions="+std::to_wstring(capacity.subscriptions)+L"/32");logLoadedGameModules();
  if(stage==L"target-slots")return bridgeConnectFailed(L"8 个游戏进程连接槽已占用；这不是功能数量限制，请查看旧连接清理日志",error);
  if(stage==L"subscription-slots")return bridgeConnectFailed(L"32 个功能订阅槽已占用，请查看旧订阅清理日志",error);
  return bridgeConnectFailed(L"无法建立游戏操作连接（"+stage+L"）",error);}
 external::setMonitorWorldProducer(externalReader.connectionIdentity());
 bridgeFailure.clear();ack=notice=0;lastData=0;attachAt=now;wakeGame();
 wchar_t dllPath[32768]={},transportName[96];uint64_t moduleBase=0,hookRva=0;
#ifdef _WIN64
 GetModuleFileNameW(nullptr,dllPath,32768);wchar_t*name=wcsrchr(dllPath,L'\\');
 if(name&&size_t(name-dllPath)+1+sizeof(L"GameRuntime.dll")/sizeof(wchar_t)<=32768)wcscpy(name+1,L"GameRuntime.dll");else dllPath[0]=0;
 moduleBase=runtimebroker::client().moduleBase();hookRva=runtimebroker::client().hookRva();
#else
 GetModuleFileNameW(module,dllPath,32768);moduleBase=uintptr_t(module);hookRva=uintptr_t(GetProcAddress(module,"GameRuntimeHook"))-uintptr_t(module);
#endif
 runtime::mapName(transportName,pid,GetCurrentProcessId());
 critical(std::wstring(L"hook-installed dll=")+dllPath+L" moduleValidationBase="+std::to_wstring(moduleBase)+
  L" export=GameRuntimeHook stdcallArgs=3 hookType=WH_GETMESSAGE rva="+
  std::to_wstring(hookRva)+
  L" pid="+std::to_wstring(pid)+L" thread="+std::to_wstring(gameThread)+L" hwnd="+std::to_wstring(uintptr_t(game))+
  L" runtimeMap="+transportName+L" runtimeVersion="+std::to_wstring(runtime::Version)+L" runtimeBytes="+std::to_wstring(sizeof(runtime::Control))+
  L" assistMap="+n+L" assistVersion="+std::to_wstring(Version)+L" assistBytes="+std::to_wstring(sizeof(Shared)));
 logBridgeHealth(true);return true;
}
// Record discovery failures in the automatic log, even without a Runtime lease.
static void logDiscovery(const external::discovery::Scan&scan,DWORD openError,DWORD elapsed){
 const std::wstring summary=L"candidates="+std::to_wstring(scan.processCount)+L" windows="+std::to_wstring(scan.windowCount)+
  L" selectedPid="+std::to_wstring(scan.best.pid)+L" selectedTid="+std::to_wstring(scan.best.thread)+
  L" enumerated="+std::to_wstring(scan.enumeratedProcesses)+L" knownNames="+std::to_wstring(scan.nameCandidates)+
  L" descriptions="+std::to_wstring(scan.descriptionMatches)+L" descriptionChecks="+std::to_wstring(scan.descriptionCandidates)+
  L" descriptionPending="+std::to_wstring(scan.descriptionPending)+
  L" remembered="+std::to_wstring(scan.rememberedMatches)+L" explicitSelection="+std::to_wstring(scan.explicitSelection)+
  L" fingerprints="+std::to_wstring(scan.fingerprintMatches)+L" fingerprintChecks="+std::to_wstring(scan.fingerprintCandidates)+
  L" fingerprintMismatches="+std::to_wstring(scan.fingerprintMismatches)+
  L" descriptionErrors="+std::to_wstring(scan.descriptionErrors)+L" lastDescriptionError="+std::to_wstring(scan.lastDescriptionError)+
  L" queryErrors="+std::to_wstring(scan.queryErrors)+L" lastQueryError="+std::to_wstring(scan.lastQueryError)+
  L" snapshotError="+std::to_wstring(scan.snapshotError)+L" openError="+std::to_wstring(openError);
 static std::wstring previous;static DWORD loggedAt=0;const DWORD now=GetTickCount();
 if(summary==previous&&DWORD(now-loggedAt)<15000)return;
 previous=summary;loggedAt=now;
 critical(L"game-discovery attempt="+std::to_wstring(attachAttempts)+L" hostEnabled="+std::to_wstring(enabled)+
  L" scanMs="+std::to_wstring(elapsed)+L" "+summary);
}
static bool attach(const external::discovery::Scan&scan,DWORD scanMs,uint64_t expectedCreation){
 ++attachAttempts;
 if(!scan.best.pid){
  logDiscovery(scan,0,scanMs);
  if(scan.snapshotError)setStatus(L"进程快照失败，Win32="+std::to_wstring(scan.snapshotError));
  else if(!scan.processCount)setStatus(L"未发现游戏进程；请到“调试 → 游戏进程连接”搜索，或把程序加入检测名单。");
  else setStatus(L"找到多个游戏进程但没有匹配窗口，无法安全选择只读 PID");
  return false;
 }
 const auto&c=scan.best;
 if(!externalReader.open(c.pid)){
  DWORD code=externalReader.lastOpenError;logDiscovery(scan,code,scanMs);
  setStatus(L"找到游戏进程，但只读连接失败 (Win32="+std::to_wstring(code)+L")");
  diag(L"external OpenProcess failed pid="+std::to_wstring(c.pid)+L" error="+std::to_wstring(code));return false;
 }
 // A result from the discovery worker is only a candidate, not a lease.
 // Check birth identity again after opening, before accepting its PID.
 {const auto opened=externalReader.connectionIdentity();FILETIME created{},exited{},kernel{},user{};
  if(!expectedCreation||!opened||!externalReader.alive()||!GetProcessTimes(opened->handle,&created,&exited,&kernel,&user)||
     ((uint64_t(created.dwHighDateTime)<<32)|created.dwLowDateTime)!=expectedCreation){externalReader.close();logDiscovery(scan,ERROR_NOT_FOUND,scanMs);return false;}}
 if(scan.explicitSelection){
  const auto selected=external::targetselection::current();const auto opened=externalReader.connectionIdentity();
  FILETIME created{},exited{},kernel{},user{};
  const bool valid=opened&&c.pid==selected.selectedPid&&externalReader.alive()&&
   GetProcessTimes(opened->handle,&created,&exited,&kernel,&user)&&
   ((uint64_t(created.dwHighDateTime)<<32)|created.dwLowDateTime)==selected.selectedCreation;
  if(!valid){externalReader.close();logDiscovery(scan,ERROR_NOT_FOUND,scanMs);setStatus(L"所选进程已退出或发生变化，请刷新进程列表后重新选择。");return false;}
 }
 logDiscovery(scan,0,scanMs);
 pid=c.pid;gameThread=c.thread;
 {readtrace::Scope readSite(externalReader.readFallback,readtrace::Site::GameWindow);
  game=external::discovery::resolveYrppWindow(externalReader,pid,c.window,&gameThread,&gameWindowFromYrpp);}
 syncGameCoreIsolation();
 {const auto process=externalReader.connectionIdentity();FILETIME created{},exited{},kernel{},user{};
  const uint64_t creation=process&&GetProcessTimes(process->handle,&created,&exited,&kernel,&user)?(uint64_t(created.dwHighDateTime)<<32)|created.dwLowDateTime:0;
  nativeviewhost::bindProcess(pid,creation);}
 critical(L"read-attached pid="+std::to_wstring(pid)+L" hwnd="+std::to_wstring(uintptr_t(game))+L" tid="+std::to_wstring(gameThread)+(gameWindowFromYrpp?L" windowSource=YRpp-0xB73550":L" windowSource=validated-fallback-or-none"));
 {readtrace::Scope readSite(externalReader.readFallback,readtrace::Site::BridgeDiagnostics);
  critical(gamebuild::describe([](uint32_t at,void*out,size_t n){return externalReader.readFresh(at,out,n);}));}
 wchar_t imagePath[32768]{};DWORD pathLength=32768;
 if(externalReader.imagePath(imagePath,&pathLength)){
  critical(std::wstring(L"game-image path=")+imagePath);
  um::diskcameos::service().requestPath(std::wstring(imagePath,pathLength));
 }
 logLoadedGameModules();
 gameProcess=OpenProcess(SYNCHRONIZE|PROCESS_QUERY_LIMITED_INFORMATION,FALSE,pid);
 if(!gameProcess)gameProcess=OpenProcess(SYNCHRONIZE,FALSE,pid); // Liveness still works when exit-code query access is denied.
 setStatus(L"已连接只读 PID "+std::to_wstring(pid)+
  (game?L"，正在校验内存布局…":L"，尚无可用窗口；控制功能保持关闭"));return true;
}
// Single-flight automatic process discovery. Never enumerate system processes
// or read candidate EXEs in the UI/control tick when no game is connected.
// Policy changes and explicit reconnects retire outstanding results. A worker
// publishes only immutable discovery metadata; attachment remains UI-owned.
struct AutoDiscoveryRequest {uint64_t serial=0,policy=0,generation=0;};
struct AutoDiscoveryResult {external::discovery::Scan scan;DWORD elapsed=0,finished=0,faults=0;uint64_t serial=0,policy=0,generation=0,creation=0;bool faultValid=false,failed=false;};
static bool discoveryFaultCount(DWORD&value){
 using Query=BOOL(WINAPI*)(HANDLE,PPROCESS_MEMORY_COUNTERS,DWORD);
 static const auto query=reinterpret_cast<Query>(GetProcAddress(GetModuleHandleW(L"kernel32.dll"),"K32GetProcessMemoryInfo"));
 PROCESS_MEMORY_COUNTERS counts{};counts.cb=sizeof counts;
 if(!query||!query(GetCurrentProcess(),&counts,sizeof counts))return false;
 value=counts.PageFaultCount;return true;
}
static asyncwork::Latest<AutoDiscoveryRequest,AutoDiscoveryResult> automaticDiscovery([](const AutoDiscoveryRequest&request){
 auto result=std::make_shared<AutoDiscoveryResult>();result->serial=request.serial;result->policy=request.policy;result->generation=request.generation;
 const DWORD started=GetTickCount();DWORD before=0,after=0;const bool valid=discoveryFaultCount(before);
 try{
  result->scan=external::discovery::scan();
  if(result->scan.best.pid){HANDLE p=OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION,FALSE,result->scan.best.pid);
   if(p){FILETIME created{},exited{},kernel{},user{};if(GetProcessTimes(p,&created,&exited,&kernel,&user))result->creation=(uint64_t(created.dwHighDateTime)<<32)|created.dwLowDateTime;CloseHandle(p);}}
 }catch(...){result->failed=true;}
 result->faultValid=valid&&discoveryFaultCount(after);if(result->faultValid)result->faults=DWORD(after-before);
 result->finished=GetTickCount();result->elapsed=result->finished-started;
 return std::shared_ptr<const AutoDiscoveryResult>(result);
});
static uint64_t automaticDiscoveryGeneration=0,automaticDiscoverySerial=0,automaticDiscoveryActive=0;
static DWORD automaticDiscoveryStarted=0;
static uint64_t discoveryWindows=0,discoveryWindowFaults=0,discoveryWindowMs=0;
static void logDiscoveryFaultWindows(){
 static uint64_t windows=0,faults=0,ms=0;
 if(discoveryWindows==windows)return;
 autolog::write(L"discovery-fault-windows scans="+std::to_wstring(discoveryWindows-windows)+L" processFaultDelta="+std::to_wstring(discoveryWindowFaults-faults)+L" elapsedMs="+std::to_wstring(discoveryWindowMs-ms)+L" scope=whole-process-overlapping-scan-not-causal");
 windows=discoveryWindows;faults=discoveryWindowFaults;ms=discoveryWindowMs;
}
static void pollAutomaticDiscovery(DWORD now){
 if(automaticDiscoveryActive){
  auto result=automaticDiscovery.get();
  if(!result||result->serial!=automaticDiscoveryActive){
   if(DWORD(now-automaticDiscoveryStarted)<15000)return;
   automaticDiscovery.invalidate();automaticDiscoveryActive=0;
   diag(L"automatic discovery worker completion timeout");
  }else{
   automaticDiscoveryActive=0;
   if(result->faultValid){++discoveryWindows;discoveryWindowFaults+=result->faults;discoveryWindowMs+=result->elapsed;}
   if(result->failed)diag(L"automatic discovery worker failed");
   else if(!pid&&!game&&result->policy==external::targetselection::revision()&&result->generation==automaticDiscoveryGeneration&&DWORD(now-result->finished)<5000){
    attach(result->scan,result->elapsed,result->creation);return;
   }
  }
 }
 if(DWORD(now-lastFind)<2000)return;
 lastFind=now;automaticDiscoveryStarted=now;
 if(!++automaticDiscoverySerial)++automaticDiscoverySerial;
 automaticDiscoveryActive=automaticDiscoverySerial;
 try{automaticDiscovery.submit({automaticDiscoveryActive,external::targetselection::revision(),automaticDiscoveryGeneration});}
 catch(...){automaticDiscoveryActive=0;diag(L"automatic discovery worker could not submit");}
}
static EnemyRasterKey enemyRasterKey(const external::enemies::Marker&m){return {m.type,m.owner,m.quantity};}
static uint32_t statusOptions(){return (extra.parasiteMarker?external::status::Parasite:0)|(extra.crateBuffMarkers?external::status::CrateBuffs:0);}
// Publication membership, not the age of a retained observation, decides
// display eligibility. A retained model keeps its own frame/tick.
template<class Frame>static bool publishedMarker(const Frame&f,const Snapshot&source,bool complete,int maximum){
 return complete&&f.match==source.match&&f.tick&&f.frame>=0&&f.frame<=source.frame&&f.count>=0&&f.count<=maximum;
}
static bool retainedPanel(){
 return externalWorldSource&&externalWorldSource->tacticalDisplay&&
  (externalWorldSource->tacticalDisplay->retained&external::presentation::Tactical::Panel);
}
static void updateStatusDisplay(const Snapshot&source){
 const auto&f=externalSampler.unitStatuses();
 if(!statusOptions()||snap.renderStatus!=1||!publishedMarker(f,source,externalSampler.unitStatusesCurrent(),external::status::Maximum)){statusMotion.clear();return;}
 const uint32_t variant=statusOptions();
 if(statusMotion.reusePublished(externalProjectionRevision,variant,f.match,f.frame,f.tick,source.cameraX,source.cameraY,f.count))return;
 statusSample.labels=f.count;statusSample.match=f.match;statusSample.sampledTick=f.tick;statusSample.frame=f.frame;
 statusSample.cameraX=source.cameraX;statusSample.cameraY=source.cameraY;
 for(int i=0;i<f.count;++i){const auto&m=f.items[i];statusSample.label[i]={m.id,m.x,m.y};}
 statusMotion.updatePublished(statusSample,f.frame,externalProjectionRevision,variant);
}
static bool enemyTextEnabled(){return extra.enemyMarkers||(extra.enemySpecialOnly&&extra.enemySpecialMode==0);}
static bool enemyTextCurrent(){return extra.enemyMarkers?externalSampler.enemyMarkersCurrent():externalSampler.specialEnemyMarkersCurrent();}
static const external::enemies::Frame&enemyTextFrame(){return extra.enemyMarkers?externalSampler.enemyMarkers():externalSampler.specialEnemyMarkers();}
static void updateEnemyDisplay(const Snapshot&source){
 const auto&f=enemyTextFrame();
 if(!enemyTextEnabled()||snap.renderStatus!=1||!publishedMarker(f,source,enemyTextCurrent(),external::enemies::Maximum)){clearEnemyDisplay();return;}
 if(enemyRasterMatch!=f.match){clearEnemyDisplay();enemyRasterMatch=f.match;}
 // Keep the historical raster bound even on a reused marker publication.
 if(enemyRasters.size()>4096)enemyRasters.clear();
 const uint32_t variant=extra.enemyMarkers?1u:2u;
 if(enemyMotion.reusePublished(externalProjectionRevision,variant,f.match,f.frame,f.tick,source.cameraX,source.cameraY,f.count))return;
 enemySample.labels=f.count;enemySample.match=f.match;enemySample.sampledTick=f.tick;enemySample.frame=f.frame;
 enemySample.cameraX=source.cameraX;enemySample.cameraY=source.cameraY;
 for(int i=0;i<f.count;++i){const auto&m=f.items[i];enemySample.label[i]={m.id,m.x,m.y,0,0,0,0,0,m.color,0};}
 enemyMotion.updatePublished(enemySample,f.frame,externalProjectionRevision,variant);
}
// An unfinished publication leaves the last complete frame available for drawing.
static bool externalProjectionHeld=false;
static bool holdExternalProjection(DWORD now,const wchar_t*trigger){
 if(!externalData||externalReader.displayFrameRetired(externalWorldSource))return false;
 static DWORD reportedAt=0;
 if(!externalProjectionHeld&&(!reportedAt||DWORD(now-reportedAt)>=500)){
  reportedAt=now;
  critical(L"visual-projection hold trigger="+std::wstring(trigger)+
   L" match="+std::to_wstring(externalData->match)+L" retainedFrame="+std::to_wstring(externalData->frame)+
   L" ageMs="+std::to_wstring(DWORD(now-externalWorldSource->key.tick))+
   L" demand="+hex32(externalReader.worldDemand())+L" bind="+external::worldBindName(externalReader.lastWorldBind)+
   L" displaySlot="+worldframe::displayReadName(externalReader.lastDisplayRead));
 }
 externalProjectionHeld=true;externalSourceConfirmed=false;return true;
}
static void discardExternalWorld(){
 externalProjectionHeld=false;
 externalData=nullptr;externalPublished={};externalWorldSource.reset();externalSourceConfirmed=false;externalSampler.reset();
 snap.readStatus=snap.renderStatus=0;snap.labels=snap.selected=snap.transports=snap.used=snap.capacity=snap.threatCount=snap.crateCount=0;
 motion.clear();statusMotion.clear();labelRasters.clear();clearEnemyDisplay();clearOwnedDisplay();clearPassengerDisplay();
}
static void mergeExternal(){
 if(!externalData)return;
 if(commandMatch()&&externalPublished.match!=commandMatch()){discardExternalWorld();return;}
 const auto&d=*externalData;
 bool control=commandMatch()!=0; // preserve authoritative command identity/catalogue even when display data is delayed
 // External snapshots are display data, never authoritative for a live
 // command bridge. An incompatible EXE layout must not disable a healthy DLL.
 snap.readStatus=d.status;
 snap.bridgeStatus=shared&&lastData&&DWORD(GetTickCount()-lastData)<1500?incoming.status:0;
 snap.commandStatus=commandChannelReady()?1:0;
 const bool externalValid=d.status==1&&externalWorldSource;
 snap.renderStatus=externalValid&&d.renderStatus==1?1:0;
 snap.status=gateway::chooseVisibleStatus({snap.readStatus,snap.bridgeStatus,snap.commandStatus,snap.renderStatus});
 if(!externalValid){motion.clear();statusMotion.clear();labelRasters.clear();clearEnemyDisplay();clearOwnedDisplay();return;}
 if(!control){snap.frame=d.frame;snap.session=d.session;snap.chat=d.chat;}
 snap.match=controllink::mergedIdentity(commandLink(),d.match);
 snap.width=d.width;snap.height=d.height;snap.sampledTick=d.sampledTick;snap.cameraX=d.cameraX;snap.cameraY=d.cameraY;
 snap.labels=std::clamp(d.labels,0,MaxLabels);memcpy(snap.label,d.label,size_t(snap.labels)*sizeof(Label));
 snap.selected=d.selected;snap.transports=d.transports;snap.used=d.used;snap.capacity=d.capacity;snap.credits=d.credits;
 snap.factories=d.factories;snap.busyFactories=d.busyFactories;snap.pausedFactories=d.pausedFactories;snap.completedFactories=d.completedFactories;
 // Command catalogue and superweapons stay with the authenticated bridge
 // identity; a delayed callback does not authorize an external epoch switch.
 if(!control){
  snap.typeCount=std::clamp(d.typeCount,0,MaxTypes);memcpy(snap.types,d.types,size_t(snap.typeCount)*sizeof(Type));
  snap.swCount=std::clamp(d.swCount,0,MaxSW);memcpy(snap.supers,d.supers,size_t(snap.swCount)*sizeof(Super));
 }
 snap.threatCount=std::clamp(d.threatCount,0,MaxThreats);memcpy(snap.threats,d.threats,size_t(snap.threatCount)*sizeof(Threat));
 snap.crateCount=std::clamp(d.crateCount,0,MaxCrates);memcpy(snap.crates,d.crates,size_t(snap.crateCount)*sizeof(CrateMark));
 if(snap.readStatus==1){rememberLiveTypes();if(snap.renderStatus==1)motion.updatePublished(snap,d.frame,externalProjectionRevision,0);else motion.clear();if(labelRasters.size()>size_t(snap.labels+32)){std::unordered_set<uint32_t> live;for(int i=0;i<snap.labels;++i)live.insert(snap.label[i].id);for(auto i=labelRasters.begin();i!=labelRasters.end();)if(!live.count(i->first))i=labelRasters.erase(i);else ++i;}}else{motion.clear();labelRasters.clear();}
 updateEnemyDisplay(d);updateStatusDisplay(d);
}
#include "../../external_reader/source/attack_trace.h"
#include "../../shared/source/pipeline_timing.h"
// Capture only a bounded sample of actual logical dependency failures, on
// the reader's own thread. This does not request missing game bytes and is
// independent of the separate supplement-read diagnostic.
static bool hostDependencyStack(external::displayaudit::StackTrace&trace)noexcept{
 // Process-wide ceiling even if many sessions/consumers are created.
 static std::atomic<uint64_t> gate{0};
 const uint64_t second=GetTickCount64()/1000;
 auto old=gate.load(std::memory_order_relaxed);
 for(;;){
  if((old>>16)==second&&(old&65535u)>=64)return false;
  const uint64_t next=(second<<16)|((old>>16)==second?(old&65535u)+1:1);
  if(gate.compare_exchange_weak(old,next,std::memory_order_relaxed))break;
 }
 void* frames[16]{};
 trace.hostPid=GetCurrentProcessId();trace.thread=GetCurrentThreadId();
 trace.imageBase=reinterpret_cast<uintptr_t>(GetModuleHandleW(nullptr));
 trace.depth=CaptureStackBackTrace(1,16,frames,nullptr);
 for(unsigned i=0;i<trace.depth;++i)trace.pcs[i]=reinterpret_cast<uintptr_t>(frames[i]);
 return trace.depth!=0;
}
static pipelineperf::ResourceSample hostResourceProbe()noexcept{
 pipelineperf::ResourceSample sample;sample.thread=GetCurrentThreadId();
 DWORD faults=0;sample.faultValid=discoveryFaultCount(faults);sample.faults=faults;
 FILETIME created{},exited{},kernel{},user{};
 if(GetThreadTimes(GetCurrentThread(),&created,&exited,&kernel,&user)){
  auto ticks=[](const FILETIME&t){return (uint64_t(t.dwHighDateTime)<<32)|t.dwLowDateTime;};
  sample.cpuValid=true;sample.cpu100ns=ticks(kernel)+ticks(user);
 }
 return sample;
}
static external::attacktrace::Recorder attackRecorder;
namespace childdisplay {static void configure(external::presentation::Options&options);}
static void sampleExternal(DWORD now,const worldframe::ViewportFrame*viewport=nullptr){
 readtrace::Scope readSite(externalReader.readFallback,readtrace::Site::Information);
 using Options=external::presentation::Options;
 const bool displayActive=(enabled&&foregroundGame())||secondaryDisplayAvailable();
 if(!externalReader.valid())return;
 // Declare the scene profile from enabled consumers, not only from workers
 // that have already passed their viewport/geometry admission gates.
 // Keep this lease separate from the Tactical lane and do not sample here.
 if(displayActive&&overlayvisibility::visible()){
  const bool watch=watchhost::needsScene();
  const bool radar=(enabled&&minimapEnabled)||minimapSecondary;
  uint32_t sceneDemand=0;
  if(watch||radar||(enabled&&(renderUpgradeEnabled||external::presentation::settings().get().profile.revealUnits!=0)))sceneDemand|=worldframe::Visual|worldframe::HostVisualPassengers;
  if(watch)sceneDemand|=worldframe::HostVisualCombat;
  if(enabled&&extra.enemySpecialOnly&&extra.enemySpecialMode==1){
   const auto*model=externalWorldSource?externalWorldSource->tacticalDisplay.get():nullptr;
   const bool known=model&&externalSourceConfirmed&&model->state.match==commandMatch()&&
    (model->options.features&Options::SpecialModels)&&(model->complete&external::presentation::Tactical::Special)&&
    !(model->retained&external::presentation::Tactical::Special);
   // Retain the old startup/recovery demand on unknown samples. A complete
   // empty roster needs no independent full scene/art just for this feature.
   if(!known||model->special.count>0)sceneDemand|=worldframe::Visual|worldframe::Resources|worldframe::HostVisualCombat;
  }
  if(enabled&&extra.formationEnabled&&formationDisplayRequested())sceneDemand|=worldframe::Resources|worldframe::Visual;
  // A retained visible panel must renew artwork demand even if the next
  // tactical import or viewport gate temporarily prevents paint from running.
  if(enabled&&unitPanelEnabled&&visiblePanelCameoDemand(now))sceneDemand|=worldframe::Resources;
  if(sceneDemand)externalReader.subscribeDisplay(sceneDemand);
 }
 if(!displayActive&&game&&IsIconic(game)&&shared&&commandMatch()&&commandFresh(now)){
  externalReader.serviceIdleWorld();externalAt=0;externalSourceConfirmed=false;return;
 }
 probeNativeViewportMapping();
 nativeviewhost::Transform transform;
 const bool viewportKnown=nativeviewhost::sampleTransform(shared,transform);
 const auto match=commandMatch();const auto displayFlags=flags();
 Options options{displayFlags,statusOptions(),0,transform};
 if(extra.enemyMarkers)options.features|=Options::Enemies;
 if(extra.enemySpecialOnly){options.features|=Options::Special;if(extra.enemySpecialMode==1)options.features|=Options::SpecialModels;}
 options.viewportRate(informationFPS());
 if(extra.ownMarkers)options.features|=Options::Owned;
 if(unitPanelEnabled)options.features|=Options::Panel;
 if(!match)options.features|=Options::ReadSuperweapons;
 if(shared&&match&&!snap.chat&&(shared->techEnhance&4u)!=0)options.features|=Options::AirportRally;
 if(enabled&&match&&extra.superweaponPanel)options.features|=Options::SuperweaponPanel;
 if(viewportKnown)options.features|=Options::ViewportReady;
 if(enabled&&shared&&match&&shared->offlineToolMask&&foregroundGame())options.features|=Options::OfflineToolCursor;
 if(enabled&&extra.passengerBubbles)options.features|=Options::InspectCargo;
 if(enabled&&extra.dangerPassengers)options.features|=Options::WarnCargo;
 if(extra.passengerOwn)options.features|=Options::OwnCargo;
 if(extra.passengerAlways)options.features|=Options::AllCargo;
 if(extra.passengerBubbles&&extra.passengerDangerOnly)options.features|=Options::DangerousCargo;
 const auto&stopped=plannerState.stopped;
 options.stoppedCount=uint32_t(std::min(stopped.size(),options.stopped.size()));
 std::copy_n(stopped.begin(),options.stoppedCount,options.stopped.begin());
 childdisplay::configure(options);
 externalReader.configureDisplay(options);
 const auto rebase=[&]{
  if(!viewport||!viewport->view.valid()||!externalWorldSource||
     !viewport->world.sameWorld(externalWorldSource->key)||viewport->view.transform!=transform)return false;
  const auto&view=viewport->view;
  if(externalPublished.cameraX==view.cameraX&&externalPublished.cameraY==view.cameraY)return false;
  externalSampler.rebaseCamera(view.cameraX,view.cameraY);
  externalPublished=externalSampler.state();externalData=&externalPublished;return true;
 };
 if(externalWorldSource&&((match&&externalWorldSource->key.match!=match)||
    (viewport&&!externalWorldSource->key.sameWorld(viewport->world))||
    !externalWorldSource->tacticalDisplay||!(externalWorldSource->tacticalDisplay->options.compatible(options))))discardExternalWorld();
 if(externalWorldSource&&externalReader.displayFrameRetired(externalWorldSource))discardExternalWorld();
 if(viewport&&viewport->display.readable&&!viewport->display.visible()){
  if(externalWorldSource)discardExternalWorld();
 }
 const DWORD displayNow=sampleRenderClock(nullptr);
 const DWORD period=displayActive?16:250;
 if(externalAt&&DWORD(displayNow-externalAt)<period){if(rebase())mergeExternal();return;}

 const DWORD gap=externalAt?DWORD(displayNow-externalAt):0;
 LARGE_INTEGER sampleStart{},sampleEnd{},sampleFrequency{};QueryPerformanceCounter(&sampleStart);
 externalAt=displayNow;
 const bool passengers=enabled&&(extra.passengerBubbles||extra.dangerPassengers);
 uint32_t demand=worldframe::HostVisualBase;
 if((displayFlags&(Capacity|AllTransports))||passengers||unitPanelEnabled)demand|=worldframe::HostVisualPassengers;
 if(passengers||extra.enemyMarkers||extra.enemySpecialOnly||(displayFlags&Psychic))demand|=worldframe::HostVisualCombat;
 if(displayFlags&Crates)demand|=worldframe::HostVisualCrates;
 if(!match)demand|=worldframe::HostVisualCatalogue;
 externalReader.setWorldDemand(demand);
 external::WorldFrameScope scope(externalReader,match);
 const auto source=externalReader.worldFrameToken();
 const auto*prepared=source?source->tacticalDisplay.get():nullptr;
 if(!scope||!prepared||!prepared->ready()||!(prepared->options.compatible(options))||
    (viewport&&(!viewport->world.sameWorld(source->key)||!viewport->display.visible()))){
  if(externalWorldSource&&!holdExternalProjection(now,!scope?L"snapshot-bind":!prepared?L"runtime-projection-pending":L"context-changed"))discardExternalWorld();
  if(rebase())mergeExternal();
  // Wake game-owned observation only until its first viewport arrives.
  if(shared&&!viewport)wakeGame();
  return;
 }
 if(externalWorldSource&&!externalWorldSource->key.sameWorld(source->key))discardExternalWorld();
 externalProjectionHeld=false;
 externalSourceConfirmed=true; // a complete accepted display is not a timed lease
 if(source==externalWorldSource){if(rebase())mergeExternal();return;}
 externalSampler.adoptDisplay(*prepared);
 externalWorldSource=source;
 // Rebase the newly adopted model before its single Host state copy.
 // The ordinary camera-only path still uses rebase() above.
 if(viewport&&viewport->view.valid()&&viewport->world.sameWorld(source->key)&&viewport->view.transform==transform)
  externalSampler.rebaseCamera(viewport->view.cameraX,viewport->view.cameraY);
 externalPublished=externalSampler.state();externalData=&externalPublished;
 if(++externalProjectionRevision==0)++externalProjectionRevision;
 mergeExternal();
 if(diagEnabled)attackRecorder.sample([](uint32_t p,void*out,size_t n){return externalReader.readOptional(p,out,n);},
  [](const std::string&s){critical(std::wstring(s.begin(),s.end()));},now,externalReader.generation(),externalData->match,
  "flags="+std::to_string(displayFlags)+" global="+std::to_string(extra.magnetronGlobal)+" drop="+std::to_string(extra.magnetronDrop)+
  "toolEnabled="+std::to_string(enabled)+" sent="+std::to_string(incoming.queuedEvents));
  QueryPerformanceCounter(&sampleEnd);QueryPerformanceFrequency(&sampleFrequency);
  const uint64_t cost=sampleFrequency.QuadPart>0?uint64_t(sampleEnd.QuadPart-sampleStart.QuadPart)*1000000/uint64_t(sampleFrequency.QuadPart):0;
  auto&dc=displayCounters;if(!dc.since)dc.since=displayNow;
  ++dc.samples;dc.maxGap=std::max(dc.maxGap,gap);dc.readUs+=cost;dc.maxReadUs=std::max(dc.maxReadUs,cost);
  const auto displayState=externalSampler.displayState();
  static int previousVisible=-1;int visible=externalData->renderStatus;
  if(visible!=previousVisible){previousVisible=visible;
   critical(L"overlay visibility="+std::to_wstring(visible)+L" tactical="+std::to_wstring(displayState.tactical)+
    L" specialDialog="+std::to_wstring(displayState.specialDialog)+L" dialogCount="+std::to_wstring(displayState.dialogCount)+
    L" readable="+std::to_wstring(displayState.readable)+L" frame="+std::to_wstring(externalData->frame));
  }
  DWORD elapsed=displayNow-dc.since;
  if(elapsed>=5000){
   critical(L"display targetHz="+std::to_wstring(displayActive?60:4)+L" windowMs="+std::to_wstring(elapsed)+
    L" samples="+std::to_wstring(dc.samples)+L" paintCalls="+std::to_wstring(dc.paints)+L" uploads="+std::to_wstring(dc.uploads)+
    L" meanReadUs="+std::to_wstring(dc.samples?dc.readUs/dc.samples:0)+L" maxReadUs="+std::to_wstring(dc.maxReadUs)+
    L" maxSampleGapMs="+std::to_wstring(dc.maxGap)+L" labels="+std::to_wstring(externalData->labels)+
    L" worldFrames="+std::to_wstring(dc.worldFrames)+L" meanWorldJobAgeMs="+std::to_wstring(dc.worldFrames?dc.worldJobAgeMs/dc.worldFrames:0)+L" maxWorldJobAgeMs="+std::to_wstring(dc.maxWorldJobAgeMs)+
    L" meanWorldSourceAgeMs="+std::to_wstring(dc.worldFrames?dc.worldSourceAgeMs/dc.worldFrames:0)+L" maxWorldSourceAgeMs="+std::to_wstring(dc.maxWorldSourceAgeMs)+
    L" foreground="+std::to_wstring(foregroundGame()));
   dc={};dc.since=displayNow;
  }
}
static void schedulerDiagnostic(){
 if(!shared)return;
 static int lastMode=-1,lastStatus=999;
 int mode=int(shared->driverMode),status=int(shared->driverStatus);
 if(mode==lastMode&&status==lastStatus)return;
 lastMode=mode;lastStatus=status;
 diag(L"scheduler mode="+std::to_wstring(mode)+L" status="+std::to_wstring(status)+
      L" entry="+std::to_wstring(shared->driverTarget)+
      L" gameFrameCallbacks="+std::to_wstring(shared->driverTicks));
}
static void performanceDiagnostic(){
 if(!shared||!diagEnabled)return;
 static DWORD loggedAt=0;const DWORD now=GetTickCount();if(DWORD(now-loggedAt)<1000)return;loggedAt=now;
 hardwareperf::Snapshot hardware{};bool hardwareReady=false;
 for(unsigned i=0;i<2;++i){const long seq=shared->hardwarePerfSeq;if(seq&1)continue;MemoryBarrier();hardware=shared->hardwarePerf;MemoryBarrier();if(seq==shared->hardwarePerfSeq){hardwareReady=hardware.version==hardwareperf::Version&&hardware.serial;break;}}
 if(hardwareReady&&hardware.intervalMs){
  const uint64_t hitsPerSecond=uint64_t(hardware.delta.exceptions)*1000/hardware.intervalMs;
  diag(L"hardware-performance intervalMs="+std::to_wstring(hardware.intervalMs)+L" ownedExceptions="+std::to_wstring(hardware.delta.exceptions)+
   L" ownedExceptionsPerSecond="+std::to_wstring(hitsPerSecond)+L" controlCallbacks="+std::to_wstring(hardware.delta.control)+L" changed="+std::to_wstring(hardware.delta.changed)+
   L" admissionChecks="+std::to_wstring(hardware.delta.admissionChecks)+L" guardWorldCaptures="+std::to_wstring(hardware.delta.worldCaptures)+
   L" observedLogicFrames="+std::to_wstring(hardware.observedLogicFrames)+L" firstFrame="+std::to_wstring(hardware.firstLogicFrame)+L" lastFrame="+std::to_wstring(hardware.lastLogicFrame));
 }
 for(unsigned i=0;i<2;++i){const long seq=shared->worldSampleSeq;if(seq&1)continue;MemoryBarrier();
  const uint32_t serial=shared->worldSampleSerial,pages=shared->worldSamplePages,reads=shared->worldSampleReads,bytes=shared->worldSampleBytes,rosters=shared->worldSampleRosters,failures=shared->worldSampleFailures;const int frame=shared->worldSampleFrame;
  MemoryBarrier();if(seq!=shared->worldSampleSeq)continue;if(serial)diag(L"world-sampling serial="+std::to_wstring(serial)+L" frame="+std::to_wstring(frame)+
   L" pages="+std::to_wstring(pages)+L" liveReads="+std::to_wstring(reads)+L" liveBytes="+std::to_wstring(bytes)+L" inventories="+std::to_wstring(rosters)+L" failedCaptures="+std::to_wstring(failures));break;
 }
}
static void logCommandReceipts(const Snapshot& s){
 if(s.match!=lastReceiptMatch){lastReceiptMatch=s.match;
  lastReceiptWrite=s.receiptWrite-s.receiptCount;}
 uint32_t available=s.receiptWrite-lastReceiptWrite;
 if(available>RecentReceiptCapacity){lastReceiptWrite=s.receiptWrite-RecentReceiptCapacity;available=RecentReceiptCapacity;}
 for(uint32_t j=0;j<available;++j){
  const auto& e=s.recentReceipts[(lastReceiptWrite+j)%RecentReceiptCapacity];
  if(!e.serial||e.match!=s.match)continue;
  if(e.owner==uint8_t(taskarbiter::Owner::AutoLoad)&&e.flags>=uint8_t(loading::PickupTrace::NoCell)&&e.flags<=uint8_t(loading::PickupTrace::CandidateRejected)){
   if(e.flags==uint8_t(loading::PickupTrace::CandidateRejected)){
    static constexpr const wchar_t* reasons[]={L"unknown",L"type-or-state",L"reserved",L"active-mission",L"range-or-capacity"};
    critical(L"autoload-candidate unit="+std::to_wstring(e.unit)+L" reject="+reasons[e.observedAt<5?e.observedAt:0]);continue;
   }
   static constexpr const wchar_t* stages[]={L"no-rally-cell",L"move-deferred",L"move-queued",L"rally-abandoned",L"rally-stalled",L"enter-queued",L"enter-deferred"};
   critical(L"autoload-pickup frame="+std::to_wstring(e.queuedAt)+L" vehicle="+std::to_wstring(e.unit)+
    L" mode="+(e.failure?L"vehicle-only":L"paired")+L" stage="+stages[e.flags-uint8_t(loading::PickupTrace::NoCell)]+
    L" cell="+std::to_wstring(e.target)+L" attempt="+std::to_wstring(e.phase)+L" submitError="+std::to_wstring(e.observedAt));continue;
  }
  static_assert(uint8_t(loading::PickupTrace::CandidateRejected)<movingacquisition::TypeBlocked,
                "moving acquisition diagnostics must not overlap boarding traces");
  if(e.flags>=movingacquisition::TypeBlocked&&e.flags<=movingacquisition::Held){
   static constexpr const wchar_t* stages[]={L"type-block",L"actor-block",L"route-block",L"ownership-block",L"route-established",L"awaiting-target",L"scan-empty",L"scan-unknown-or-live-recheck-blocked",L"winner",L"queue-rejected",L"queued",L"target-observed",L"target-lost",L"unobserved-timeout",L"weapon-block",L"target-held"};
   std::wstring detail=L" detail="+std::to_wstring(e.observedAt);
   if(e.flags==movingacquisition::TypeBlocked&&!(e.observedAt&0x80000000u)){
    const auto bits=e.observedAt;
    detail+=L" MobileFire="+std::to_wstring(bool(bits&1))+L" OpportunityFire="+std::to_wstring(bool(bits&2))+
     L" CanPassiveAcquire="+std::to_wstring(bool(bits&4))+L" Turret="+std::to_wstring(bool(bits&8))+
     L" expansion="+std::to_wstring(bool(bits&64))+L" harmless="+std::to_wstring(bool(bits&128));
   }else if(e.flags==movingacquisition::WeaponBlocked)detail+=L" FireWhileMoving="+std::to_wstring(bool(e.observedAt&1))+
     L" fireParticles="+std::to_wstring(bool(e.observedAt&2))+L" sparkParticles="+std::to_wstring(bool(e.observedAt&4));
   const auto message=L"moving-acquisition frame="+std::to_wstring(e.queuedAt)+L" unit="+std::to_wstring(e.unit)+
    L" stage="+stages[e.flags-movingacquisition::TypeBlocked]+L" mission="+std::to_wstring(int(e.phase)-1)+L" queued="+std::to_wstring(int(e.owner)-1)+
    detail+L" target="+std::to_wstring(e.target);
   autolog::writeDeferred(message);diag(message);continue;
  }
  if(e.flags>=0x60&&e.flags<=0x6f){
   const wchar_t* stage=L"unknown";
   switch(e.flags){case 0x60:stage=L"registered";break;case 0x61:stage=L"manual-pause";break;
   case 0x62:stage=L"read-unavailable";break;case 0x63:stage=L"route-or-actor-block";break;
   case 0x64:stage=L"mission-block";break;case 0x65:stage=L"registration-rejected";break;
   case 0x66:stage=L"tracked";break;case 0x67:stage=L"mode-disabled";break;
   case 0x68:stage=L"planner-step";break;case 0x69:stage=L"order-accepted";break;
   case 0x6a:stage=L"order-rejected";break;case 0x6b:stage=L"order-deferred";break;}
   critical(L"magnetron-task frame="+std::to_wstring(e.queuedAt)+L" unit="+std::to_wstring(e.unit)+
    L" stage="+stage+L" stance="+std::to_wstring(int(e.phase)-2)+L" mode="+std::to_wstring(int(e.owner)-2)+
    L" detail="+std::to_wstring(e.observedAt)+L" target="+std::to_wstring(e.target));continue;
  }
  if((e.flags>=0x70&&e.flags<=0x7c)||(e.flags>=0x81&&e.flags<=0x88)){
   const wchar_t* stage=L"released";
   switch(e.flags){
   case 0x70:stage=L"registered";break;case 0x71:stage=L"first-submit";break;
   case 0x72:stage=L"matching";break;case 0x73:stage=L"pursuit";break;case 0x74:stage=L"attack-range";break;
   case 0x75:stage=L"retry-wait";break;case 0x76:stage=L"pending";break;case 0x77:stage=L"rearm";break;
   case 0x78:stage=L"unknown";break;case 0x79:stage=L"inactive";break;case 0x7a:stage=L"queue-busy";break;
   case 0x7b:stage=L"submit-rejected";break;case 0x7c:stage=L"resubmitted";break;
   }
   critical(L"child-task frame="+std::to_wstring(e.queuedAt)+L" unit="+std::to_wstring(e.unit)+L" target="+std::to_wstring(e.target)+
    L" stage="+stage+L" transition="+std::to_wstring(e.flags)+L" sends="+std::to_wstring(e.observedAt&0xffffu)+
    L" mission="+std::to_wstring(int(e.phase)-1)+L" queued="+std::to_wstring(int(e.owner)-1)+L" detail="+std::to_wstring(e.observedAt>>16));continue;
  }
  if(!diagEnabled)continue;
  diag(L"task receipt serial="+std::to_wstring(e.serial)+
    L" match="+std::to_wstring(e.match)+L" unit="+std::to_wstring(e.unit)+
    L" target="+std::to_wstring(e.target)+L" owner="+std::to_wstring(e.owner)+
    L" phase="+std::to_wstring(e.phase)+L" failure="+std::to_wstring(e.failure));
 }
 lastReceiptWrite=s.receiptWrite;
}
#include "activation_host.h"
static void readSnapshot(){
 static Snapshot candidate;
 if(shared)for(int tries=0;tries<2;++tries){uint32_t a=shared->seq;if(a&1)continue;if((!lastData&&!a)||a==snapshotSeq)break;
  MemoryBarrier();memcpy(&candidate,&shared->data,sizeof candidate);MemoryBarrier();if(a!=uint32_t(shared->seq))continue;
  incoming=candidate;
  bool first=!lastData;snap=incoming;snapshotSeq=a;lastData=GetTickCount();
  logCommandReceipts(incoming);
  static int loggedPlacement=0,loggedNativeAir=0,loggedRenderReveal=0,loggedC4=0;
  if(incoming.placementStatus!=loggedPlacement||incoming.nativeAirStatus!=loggedNativeAir||incoming.renderRevealStatus!=loggedRenderReveal||incoming.c4TestStatus!=loggedC4){
   autolog::write(L"experimental-patches placement="+std::to_wstring(incoming.placementStatus)+L" nativeAir="+std::to_wstring(incoming.nativeAirStatus)+L" renderReveal="+std::to_wstring(incoming.renderRevealStatus)+L" c4Beta="+std::to_wstring(incoming.c4TestStatus)+L" installed="+std::to_wstring(incoming.hookInstalled)+L" conflicts="+std::to_wstring(incoming.hookConflicts));
   loggedPlacement=incoming.placementStatus;loggedNativeAir=incoming.nativeAirStatus;loggedRenderReveal=incoming.renderRevealStatus;loggedC4=incoming.c4TestStatus;
  }
  static uint32_t loggedMatch=0,loggedFlags=0,loggedSent=0;static int loggedReady=-1;static DWORD entryAt=0,entryLogAt=0;
  const DWORD logNow=GetTickCount();const bool changed=incoming.match!=loggedMatch||incoming.commandStatus!=loggedReady||shared->flags!=loggedFlags;
  if(incoming.match!=loggedMatch){entryAt=logNow;entryLogAt=0;loggedSent=0;}
  if(changed||(entryAt&&DWORD(logNow-entryAt)<3000&&DWORD(logNow-entryLogAt)>=250)){
   diag(L"entry-state match="+std::to_wstring(incoming.match)+L" frame="+std::to_wstring(incoming.frame)+
    L" session="+std::to_wstring(incoming.session)+L" ready="+std::to_wstring(incoming.commandStatus)+
    L" flags="+std::to_wstring(shared->flags)+L" queued="+std::to_wstring(incoming.queueSent)+
    L" newQueued="+std::to_wstring(incoming.queueSent-loggedSent)+L" rejected="+std::to_wstring(incoming.commandRejected)+
    L" pendingCommand="+std::to_wstring(shared->request!=shared->ack)+L" pointer="+std::to_wstring(shared->pointer.request!=shared->pointer.ack)+
    L" patches="+std::to_wstring(incoming.inputPatchMask));
   loggedMatch=incoming.match;loggedReady=incoming.commandStatus;loggedFlags=shared->flags;loggedSent=incoming.queueSent;entryLogAt=logNow;
  }
  static DWORD optionalProbeAt=0,optionalProbePid=0;static uint64_t optionalProbeGeneration=0;
  if(first){resetStartupProbeDiagnostics();optionalProbeAt=logNow-5000;optionalProbePid=0;optionalProbeGeneration=0;}
  const uint64_t probeGeneration=externalReader.generation();
  if(pid&&incoming.status==1&&(pid!=optionalProbePid||probeGeneration!=optionalProbeGeneration||DWORD(logNow-optionalProbeAt)>=5000)){
   optionalProbeAt=logNow;optionalProbePid=pid;optionalProbeGeneration=probeGeneration;logStartupProbeDifferences(true);
  }
  static DWORD activationLogAt=0;static int activationState=0;
  if(incoming.commandStatus>=2&&incoming.commandStatus<=4&&
     (activationState!=incoming.commandStatus||DWORD(logNow-activationLogAt)>=5000)){
   activationState=incoming.commandStatus;activationLogAt=logNow;
   int players=0;uint8_t oos=0;int ring[3]{};
   externalReader.readFresh(0xA8B54C,&players,4);externalReader.readFresh(0xA8B8C2,&oos,1);externalReader.readFresh(0x8B41F8,ring,sizeof ring);
   critical(L"activation-wait state="+std::to_wstring(incoming.commandStatus)+L" frame="+std::to_wstring(incoming.frame)+
    L" players="+std::to_wstring(players)+L" nativeOOS="+std::to_wstring(oos)+L" DoList="+std::to_wstring(ring[0])+L"/"+std::to_wstring(ring[1])+L"/"+std::to_wstring(ring[2]));
   if(incoming.commandStatus==3)logStartupProbeDifferences(false);
  }else if(incoming.commandStatus==1)activationState=0;
  snap.bridgeStatus=incoming.status;
  snap.commandStatus=incoming.commandStatus;
  if(first)diag(L"command bridge status="+std::to_wstring(incoming.status));
  if(incoming.status<0){
   bridgeBlocked=true;std::vector<delivery::Item> canceledReservations;
   for(int i=0;i<commandQueue.size;++i)if(commandQueue.slots[i].command==ProduceReserved||commandQueue.slots[i].command==ProduceDeferred)canceledReservations.push_back(commandQueue.slots[i]);
   commandQueue.clear();for(const auto&it:canceledReservations)constructionResult(-13,0,uint32_t(it.arg2),it.token);
   hasSelection=false;
  }else bridgeAttempts=0;break;
 }
 mergeExternal();logFeatureActivation(GetTickCount());
}
struct TextRaster{std::wstring text;float size;ARGB color;std::unique_ptr<Bitmap> image;};static std::vector<TextRaster> textRasters;
static void drawText(Graphics&g,const std::wstring&s,float x,float y,float size,Color color){
 static thread_local std::vector<TextRaster> textRasters;
 if(s.empty())return;for(auto&r:textRasters)if(r.text==s&&r.size==size&&r.color==color.GetValue()){g.DrawImage(r.image.get(),x-4,y-4,float(r.image->GetWidth()),float(r.image->GetHeight()));return;}
 if(textRasters.size()>=256)textRasters.clear();int w=std::max(16,int(s.size()*size+12)),h=int(size*2.2f+12);
 auto bitmap=std::make_unique<Bitmap>(w,h,PixelFormat32bppPARGB);{Graphics raster(bitmap.get());raster.Clear(Color(0,0,0,0));raster.SetSmoothingMode(SmoothingModeAntiAlias);
 FontFamily family(L"Microsoft YaHei UI");GraphicsPath path;StringFormat fmt;fmt.SetFormatFlags(StringFormatFlagsNoWrap);path.AddString(s.c_str(),-1,&family,FontStyleBold,size,PointF(4,4),&fmt);Pen edge(Color(235,5,9,16),3);edge.SetLineJoin(LineJoinRound);raster.DrawPath(&edge,&path);SolidBrush brush(color);raster.FillPath(&brush,&path);}
 g.DrawImage(bitmap.get(),x-4,y-4,float(w),float(h));textRasters.push_back({s,size,color.GetValue(),std::move(bitmap)});
}
struct GlyphRaster {wchar_t ch;ARGB color;float advance;std::unique_ptr<Bitmap> image;};static std::vector<GlyphRaster> glyphRasters;
static const GlyphRaster& glyph(wchar_t ch,Color color){
 static thread_local std::vector<GlyphRaster> glyphRasters;
 for(auto&r:glyphRasters)if(r.ch==ch&&r.color==color.GetValue())return r;
 auto bm=std::make_unique<Bitmap>(25,34,PixelFormat32bppPARGB);{Graphics g(bm.get());g.Clear(Color(0,0,0,0));g.SetSmoothingMode(SmoothingModeAntiAlias);
 FontFamily family(L"Microsoft YaHei UI");GraphicsPath p;StringFormat fmt;fmt.SetFormatFlags(StringFormatFlagsNoWrap);p.AddString(&ch,1,&family,FontStyleBold,13,PointF(4,4),&fmt);Pen edge(Color(235,5,9,16),3);edge.SetLineJoin(LineJoinRound);g.DrawPath(&edge,&p);SolidBrush brush(color);g.FillPath(&brush,&p);}
 glyphRasters.push_back({ch,color.GetValue(),ch==L' '?4.f:ch<128?7.5f:13.f,std::move(bm)});return glyphRasters.back();
}
static void drawLabel(Graphics&g,const visual::LabelView&l,float sx,float sy,int labelScalePercent){
 static thread_local std::unordered_map<uint32_t,LabelRaster> labelRasters;if(labelRasters.size()>4096)labelRasters.clear();
 const float zoom=viewport::factor(labelScalePercent);
 if(l.advanced){SolidBrush red(l.advanced==2?Color(255,255,190,45):Color(255,255,0,0));PointF mark[]={{l.x*sx-3*zoom,l.y*sy-7*zoom},{l.x*sx+3*zoom,l.y*sy-7*zoom},{l.x*sx,l.y*sy-3*zoom}};g.FillPolygon(&red,mark,3);}
 auto&r=labelRasters[l.id];ARGB owner=l.ownerColor?l.ownerColor:0xffeeeeeeu;
 if(!r.image||r.used!=l.used||r.capacity!=l.capacity||r.centis!=l.centis||r.frozenCentis!=l.frozenCentis||r.color!=owner){
  std::vector<std::pair<std::wstring,Color>> lines;auto seconds=[](int n){wchar_t t[40];swprintf(t,40,L"%d.%02ds",n/100,n%100);return std::wstring(t);};
  if(l.frozenCentis)lines.push_back({seconds(l.frozenCentis),Color(255,100,220,255)});
  if(l.centis)lines.push_back({seconds(l.centis),Color(owner)});
  if(l.capacity)lines.push_back({std::to_wstring(l.used)+L"/"+std::to_wstring(l.capacity),Color(owner)});
  float width=0;for(const auto&line:lines){float row=0;for(wchar_t c:line.first)row+=glyph(c,line.second).advance;width=std::max(width,row);}
  int w=std::max(1,int(std::ceil(width))+10);r.image=std::make_unique<Bitmap>(w,std::max(34,int(lines.size())*14+20),PixelFormat32bppPARGB);
  {Graphics strip(r.image.get());strip.Clear(Color(0,0,0,0));float y=0;for(const auto&line:lines){float row=0;for(wchar_t c:line.first)row+=glyph(c,line.second).advance;float x=(width-row)*.5f;for(wchar_t c:line.first){auto&tile=glyph(c,line.second);strip.DrawImage(tile.image.get(),x,y,25.f,34.f);x+=tile.advance;}y+=14;}}
  r.color=owner;r.width=width;r.used=l.used;r.capacity=l.capacity;r.centis=l.centis;r.frozenCentis=l.frozenCentis;r.shield=int(lines.size());
 }
 if(r.shield)g.DrawImage(r.image.get(),l.x*sx-(r.width*.5f+4)*zoom,l.y*sy-(20+(r.shield-1)*14.f)*zoom,r.image->GetWidth()*zoom,r.image->GetHeight()*zoom);
}
#include "game_assets_host.h"
#include "formation_host.h"
#include "special_unit_overlay_host.h"
#include "mo_orders_host.h"
#include "status_draw.h"
#include "passenger_draw.h"
#include "watch_host.h"
static void drawEnemyMarker(Graphics&g,const external::enemies::Marker&m,const visual::LabelView&v,float sx,float sy){
 static thread_local std::map<EnemyRasterKey,EnemyRaster> enemyRasters;if(enemyRasters.size()>4096)enemyRasters.clear();
 float x=v.x*sx,y=v.y*sy;Pen edge(Color(245,5,9,16),4.f),mark(Color(m.color),2.f);
 if(m.kind==3){g.DrawRectangle(&edge,x-7,y-7,14.f,14.f);g.DrawRectangle(&mark,x-7,y-7,14.f,14.f);}
 else{PointF points[]={{x,y-7},{x+7,y},{x,y+7},{x-7,y}};g.DrawPolygon(&edge,points,4);g.DrawPolygon(&mark,points,4);}
 std::wstring text;
 for(int i=0;i<(m.quantity>1?14:18)&&m.name[i];++i)if(m.name[i]>=32&&m.name[i]!=127)text.push_back(wchar_t(m.name[i]));
 if(!text.empty()&&text.back()>=0xD800&&text.back()<=0xDBFF)text.pop_back();
 if(text.empty())text+=m.kind==3?L"建筑":L"单位";
 if(m.quantity>1)text+=L" ×"+std::to_wstring(m.quantity);
 auto&r=enemyRasters[enemyRasterKey(m)];
 if(!r.image||r.text!=text){
  const int width=std::clamp(int(text.size())*13+12,48,280);r.image=std::make_unique<Bitmap>(width,36,PixelFormat32bppPARGB);
  Graphics raster(r.image.get());raster.Clear(Color(0,0,0,0));raster.SetSmoothingMode(SmoothingModeAntiAlias);
  FontFamily family(L"Microsoft YaHei UI");GraphicsPath path;StringFormat fmt;fmt.SetFormatFlags(StringFormatFlagsNoWrap);
  path.AddString(text.c_str(),-1,&family,FontStyleBold,12,PointF(4,4),&fmt);Pen outline(Color(245,5,9,16),3);outline.SetLineJoin(LineJoinRound);
  raster.DrawPath(&outline,&path);SolidBrush brush(Color(255,255,235,235));raster.FillPath(&brush,&path);r.text=text;
 }
 g.DrawImage(r.image.get(),x+8,y+4,float(r.image->GetWidth()),float(r.image->GetHeight()));
}
#include "native_hotkeys_host.h"
#include "placement_event_host.h"
#include "placement_event_drawing.h"
#include "air_path_host.h"
#include "air_path_events_host.h"
static void serviceAirPath(){serviceAirEventFeedback();airway::service();}
static void resetAirPath(){airway::reset();}
static void airPathResult(int r,int n,uint32_t id,uint32_t token){airway::result(r,n,id,token);}
#include "aircraft_indicator.h"
enum class ViewportConsumer : unsigned {Render,Minimap,Count};
static void logViewportFallback(ViewportConsumer consumer,const wchar_t* action,const wchar_t* reason,DWORD now){
 struct Previous {DWORD tick=0;uint32_t match=0;const wchar_t* action=nullptr;const wchar_t* reason=nullptr;};
 static std::array<Previous,unsigned(ViewportConsumer::Count)> previous{};
 auto& last=previous[unsigned(consumer)];const auto match=displayMatch();
 if(last.tick&&last.match==match&&last.action==action&&last.reason==reason&&DWORD(now-last.tick)<500)return;
 last={now,match,action,reason};
 critical(L"viewport-fallback consumer="+std::wstring(consumer==ViewportConsumer::Render?L"render":L"minimap")+
  L" action="+action+L" reason="+reason+L" match="+std::to_wstring(match)+L" frame="+std::to_wstring(snap.frame));
}
#include "minimap_overlay.h"
#include "render_upgrade_host.h"
static void requestReservationSound(){
 // Best-effort UI feedback must never occupy or delay a production order.
 if(!shared||!commandFresh(GetTickCount())||shared->uiSoundRequest!=shared->uiSoundAck)return;
 shared->uiSoundTick=GetTickCount();shared->uiSoundMatch=commandMatch();
 MemoryBarrier();InterlockedIncrement((volatile LONG*)&shared->uiSoundRequest);wakeGame();
}
static void publishReservationPolicy(const construction::InputPolicy&p){
 if(!shared)return;InterlockedIncrement(&shared->reservePolicySeq);shared->reservePolicy=p;MemoryBarrier();InterlockedIncrement(&shared->reservePolicySeq);
}
static bool takeReservationClick(construction::InputClick&click){
 if(!shared||shared->reserveInput==shared->reserveConsumed)return false;
 uint32_t serial=shared->reserveInput;MemoryBarrier();click=shared->reserveClick;MemoryBarrier();
 if(serial!=shared->reserveInput)return false;
 publishReservationPolicy({}); // close authorization before releasing the input slot
 MemoryBarrier();shared->reserveConsumed=serial;return true;
}
static overlaydisplay::ReadLease informationDisplayLease;
static overlaydisplay::Context passiveProbeContext;
static uint32_t passiveProbeTick=0;static bool passiveProbeReady=false,passiveProbeEligible=false;
static overlaydisplay::Context passiveDisplayContext(const RECT&client){
 return {uintptr_t(game),pid,displayMatch(),int(client.right-client.left),int(client.bottom-client.top),snap.width,snap.height};
}
static overlaydisplay::State passiveDisplayState(const external::display::State&state,const RECT&client){
 const bool eligible=(enabled&&foregroundGame()&&!snap.chat)||secondaryDisplayAvailable();
 passiveProbeContext=passiveDisplayContext(client);passiveProbeTick=GetTickCount();passiveProbeEligible=eligible;
 const auto result=informationDisplayLease.inspect(passiveProbeContext,eligible,state.readable,state.visible(),snap.renderStatus==1&&!externalProjectionHeld,passiveProbeTick,550);
 passiveProbeReady=result==overlaydisplay::State::Ready;return result;
}
static overlaydisplay::State passiveDisplayState(){
 readtrace::Scope readSite(externalReader.readFallback,readtrace::Site::DisplayGate);
 RECT client{};if(!game||!GetClientRect(game,&client)){passiveProbeReady=false;informationDisplayLease.reset();return overlaydisplay::State::Hidden;}
 const bool eligible=(enabled&&foregroundGame()&&!snap.chat)||secondaryDisplayAvailable();
 if(!eligible){passiveProbeReady=false;informationDisplayLease.reset();return overlaydisplay::State::Hidden;}
 // Connected displays consume Runtime's viewport publication rather than
 // probing native UI fields on every paint/queue/hover check. An absent
 // publication suspends input; it is not evidence that the UI disappeared.
 if(const auto match=commandMatch()){
  worldframe::ViewportFrame viewport{};
  if(!externalReader.displayViewport(match,viewport)||!viewport.display.readable)
   return overlaydisplay::State::Hold;
  if(!viewport.display.visible())return overlaydisplay::State::Hidden;
  return snap.renderStatus==1&&!externalProjectionHeld?overlaydisplay::State::Ready:overlaydisplay::State::Hold;
 }
 // Unauthenticated/read-only startup keeps its existing discovery path.
 if(passiveProbeReady&&snap.renderStatus==1&&!externalProjectionHeld&&passiveProbeEligible==eligible&&passiveProbeContext==passiveDisplayContext(client)&&uint32_t(GetTickCount()-passiveProbeTick)<8)return overlaydisplay::State::Ready;
 return passiveDisplayState(external::display::inspectLive([](uint32_t at,void*out,size_t n){return externalReader.readFresh(at,out,n);}),client);
}
static bool constructionDisplayVisible(){
 return enabled&&foregroundGame()&&!snap.chat&&passiveDisplayState()!=overlaydisplay::State::Hidden;
}
static bool constructionDisplayFresh(){
 return enabled&&foregroundGame()&&!snap.chat&&passiveDisplayState()==overlaydisplay::State::Ready;
}
#include "construction_host.h"
#include "../../external_reader/source/sidebar_shapes.h"
static external::sidebar::Cache sidebarShapes;
static void serviceSuperweaponPanel(){
 readtrace::Scope readSite(externalReader.readFallback,readtrace::Site::SuperweaponPanel);
 if(!overlayvisibility::visible()||!constructionDisplayVisible()){superweaponPanel.hide();return;}
 nativeviewhost::Transform transform;if(!nativeviewhost::sampleTransform(shared,transform)){superweaponPanel.hide();return;}
 superweaponOptions.enabled=enabled&&extra.superweaponPanel&&overlayvisibility::visible();
 const auto source=externalWorldSource;
 const auto*model=source&&source->tacticalDisplay?source->tacticalDisplay.get():nullptr;
 const auto*weapons=model&&(model->complete&external::presentation::Tactical::Superweapons)&&model->superweapons.valid(model->state)&&model->state.match==commandMatch()?&model->superweapons:nullptr;
 superweaponPanel.update(game,pid,commandMatch(),enabled&&foregroundGame()&&!snap.chat&&commandFresh(GetTickCount())&&constructionDisplayFresh(),superweaponOptions,weapons,
  [](uint32_t at,void*out,size_t n){return externalReader.readFresh(at,out,n);},
  [](int index,uint32_t instance,uint32_t type){send(SelectSuper,index,int(instance),0,false,type);},
  [](const swsidebar::Options&options){superweaponOptions=options;changedSetting();},transform.active?transform.physical.x+transform.physical.w:0,transform,buildreserve::occupiedRect());
 if(!nativeviewhost::stable(shared,transform))superweaponPanel.hide();
}
static void serviceConstruction(){buildreserve::service();serviceSuperweaponPanel();}
static void hideConstruction(){buildreserve::hide();superweaponPanel.hide();}
static void resetConstruction(){buildreserve::reset();superweaponPanel.destroy();}
static void destroyConstruction(){buildreserve::destroy();superweaponPanel.destroy();}
static void constructionResult(int r,int n,uint32_t id,uint32_t token){buildreserve::result(r,n,id,token);}
struct Surface{HDC dc{};HBITMAP bitmap{},old{};BYTE*bits{};int w{},h{};~Surface(){clear();}void clear(){if(dc){if(old&&old!=HGDI_ERROR)SelectObject(dc,old);DeleteDC(dc);}if(bitmap)DeleteObject(bitmap);dc=nullptr;bitmap=old=nullptr;bits=nullptr;w=h=0;}bool resize(int x,int y){if(x==w&&y==h&&dc)return true;clear();if(x<1||y<1||x>8192||y>8192)return false;BITMAPINFO bi{};bi.bmiHeader.biSize=sizeof(BITMAPINFOHEADER);bi.bmiHeader.biWidth=x;bi.bmiHeader.biHeight=-y;bi.bmiHeader.biPlanes=1;bi.bmiHeader.biBitCount=32;HDC screen=GetDC(nullptr);dc=CreateCompatibleDC(screen);bitmap=CreateDIBSection(screen,&bi,DIB_RGB_COLORS,(void**)&bits,nullptr,0);ReleaseDC(nullptr,screen);if(!bitmap||!dc){clear();return false;}old=(HBITMAP)SelectObject(dc,bitmap);if(!old||old==HGDI_ERROR){clear();return false;}w=x;h=y;return true;}};static Surface surface;
#include "watch_windows.h"
#include "world_presentation.h"
#include "../../shared/source/frame_pool.h"
namespace worldrender {
struct Job {uint32_t pid,match,tick;int w,h,clientW,clientH;POINT origin;std::function<void(Graphics&)> draw;overlaycompositor::Context context;POINT relative{};uint64_t projection=0;DWORD sourceTick=0;worldpresentation::ScrollGeometry scroll;worldframe::Key world{};external::mainview::View view{};bool cameraBound=true;};
struct Frame {uint32_t pid,match,tick;int w,h,clientW,clientH;std::vector<uint32_t> pixels;overlaycompositor::Context context;POINT relative{};uint64_t projection=0;DWORD sourceTick=0;worldpresentation::ScrollGeometry scroll;worldframe::Key world{};external::mainview::View view{};bool cameraBound=true;};
static std::shared_ptr<const Frame> rasterize(const Job&j){
 if(j.w<1||j.h<1||j.w>8192||j.h>8192||uint64_t(j.w)*j.h>16*1024*1024)return {};
 // Each raster worker owns its pool; published pixels remain immutable until
 // all consumers release them. Bound retained buffers to normal HUD sizes.
 static thread_local asyncwork::FramePool<Frame,3> pool;
 auto out=uint64_t(j.w)*j.h<=4*1024*1024?pool.acquire():std::make_shared<Frame>();out->pid=j.pid;out->match=j.match;out->tick=j.tick;out->w=j.w;out->h=j.h;out->clientW=j.clientW;out->clientH=j.clientH;out->context=j.context;out->relative=j.relative;out->projection=j.projection;out->sourceTick=j.sourceTick;out->scroll=j.scroll;out->world=j.world;out->view=j.view;out->cameraBound=j.cameraBound;const auto retained=std::min(out->pixels.size(),size_t(j.w)*j.h);out->pixels.resize(size_t(j.w)*j.h);std::fill_n(out->pixels.begin(),retained,0u);
 Bitmap bm(j.w,j.h,j.w*4,PixelFormat32bppPARGB,reinterpret_cast<BYTE*>(out->pixels.data()));{Graphics g(&bm);j.draw(g);}return out;
}
static asyncwork::Latest<Job,Frame> worker(rasterize);
static std::shared_ptr<const Frame> displayed;
static std::shared_ptr<const Frame> legacyPixels;
static int displayedCameraX=0,displayedCameraY=0;
static overlaycomposition::Rect legacyBounds{};
static void recordPresented(const std::shared_ptr<const Frame>&frame){
 if(frame==displayed)return;
 const DWORD now=GetTickCount(),jobAge=DWORD(now-frame->tick),sourceAge=frame->sourceTick?DWORD(now-frame->sourceTick):0;
 auto&c=displayCounters;++c.worldFrames;c.worldJobAgeMs+=jobAge;c.maxWorldJobAgeMs=std::max(c.maxWorldJobAgeMs,jobAge);
 c.worldSourceAgeMs+=sourceAge;c.maxWorldSourceAgeMs=std::max(c.maxWorldSourceAgeMs,sourceAge);
}
static worldpresentation::Submission submission;
static bool submit(Job input){
 nativeviewhost::Transform transform;if(!nativeviewhost::sampleTransform(shared,transform)||input.projection!=nativeviewhost::key(transform))return false;
 submission.submitted();input.context=overlaycompositor::host().capture(uintptr_t(game),pid);
 // Capture the camera the pixels actually use; World commits it with the
 // completed bitmap when the full-scene renderer is inactive.
 input.context.cameraX=snap.cameraX;input.context.cameraY=snap.cameraY;
 worker.submit(std::move(input));return true;
}
static void invalidate(){overlaycompositor::host().hide(overlaycompositor::World);if(!submission.invalidate())return;worker.invalidate();displayed.reset();legacyPixels.reset();}
static bool presentedMatches(const overlaycompositor::Context&context,const RECT&client,uint64_t projection){
 return displayed&&displayed->pid==pid&&displayed->match==snap.match&&displayed->projection==projection&&
  displayed->clientW==client.right&&displayed->clientH==client.bottom&&displayed->context.token==context.token;
}
static bool retainPresented(const overlaycompositor::Context&context,const RECT&client,uint64_t projection,int x,int y,DWORD){
 if(!presentedMatches(context,client,projection)||(displayed->cameraBound&&(x!=displayedCameraX||y!=displayedCameraY)))return false;
 if(context.token)return overlaycompositor::host().touch(overlaycompositor::World,uintptr_t(game),pid);
 return IsWindowVisible(overlay)!=FALSE;
}
static bool publishFrame(const std::shared_ptr<const Frame>&frame,const overlaycompositor::Context&context,
                         const overlaycomposition::Rect&area,const overlaycomposition::Rect&clip,int x,int y,DWORD now){
 if(context.token){
  auto pixels=std::shared_ptr<const std::vector<uint32_t>>(frame,&frame->pixels);
  overlaycompositor::Surface layer{overlaycompositor::World,10,context,area,frame->cameraBound,255,std::move(pixels),clip};
  const bool accepted=renderUpgradeEnabled?overlaycompositor::host().publish(std::move(layer)):
   overlaycompositor::host().replaceGroupAt(context,{overlaycompositor::World},{std::move(layer)});
  if(accepted){recordPresented(frame);displayed=frame;displayedCameraX=x;displayedCameraY=y;}
  return accepted;
 }
 overlaycompositor::host().hide(overlaycompositor::World);
 // The compatibility HWND has no per-layer radar cutout. During the
 // radar-only transition, keep it hidden until the compositor can mask it.
 if((shared&&shared->sidebarStatus==3)||(extra.sidebarEnabled&&extra.sidebarMode==1)){hideFixedOverlay();return false;}
 const auto crop=clip.w>0?overlaycomposition::intersection(area,clip):area;
 POINT origin{};if(!ClientToScreen(game,&origin))return false;
 origin.x+=crop.x;origin.y+=crop.y;
 const overlaycomposition::Rect bounds{origin.x,origin.y,crop.w,crop.h};
 const bool shown=frame==displayed&&IsWindowVisible(overlay);
 if(shown&&bounds==legacyBounds&&(!frame->cameraBound||(displayedCameraX==x&&displayedCameraY==y)))return true;
 if(frame!=legacyPixels){
  legacyPixels.reset();
  if(!surface.resize(frame->w,frame->h))return false;
  memcpy(surface.bits,frame->pixels.data(),frame->pixels.size()*4);legacyPixels=frame;
 }
 POINT source{crop.x-area.x,crop.y-area.y};
 SIZE size{crop.w,crop.h};BLENDFUNCTION blend{AC_SRC_OVER,0,255,AC_SRC_ALPHA};
 bool ok=UpdateLayeredWindow(overlay,nullptr,&origin,&size,surface.dc,&source,0,&blend,ULW_ALPHA)!=0;
 overlayRecovery.submitted(ok);
 if(ok){
  recordPresented(frame);displayed=frame;displayedCameraX=x;displayedCameraY=y;legacyBounds=bounds;++displayCounters.uploads;
  overlaystack::place(overlay,overlaystack::Layer::World,0,0,0,0,SWP_NOMOVE|SWP_NOSIZE|SWP_NOACTIVATE|SWP_SHOWWINDOW);
 }
 return ok;
}
static void hold(){
 const auto frame=displayed;if(!frame)return;
 const auto committed=overlaycompositor::host().capture(uintptr_t(game),pid);
 const auto&context=committed.token&&!renderUpgradeEnabled?renderupgrade::informationContext:committed;
 RECT client{};int x=snap.cameraX,y=snap.cameraY;const DWORD now=GetTickCount();
 if(context.token){x=context.cameraX;y=context.cameraY;}

 if(context.token==committed.token&&GetClientRect(game,&client)&&
    presentedMatches(context,client,nativeviewhost::key(externalSampler.sampledViewport()))){
  if((!frame->cameraBound||(x==displayedCameraX&&y==displayedCameraY))&&retainPresented(context,client,frame->projection,x,y,now))return;
  // During a display-only read gap, scroll the already displayed map pixels
  // within their original freshness bound. Fixed screen content stays put.
  overlaycomposition::Rect area{frame->relative.x,frame->relative.y,frame->w,frame->h},clip;
  if((!frame->cameraBound||worldpresentation::placeCameraFrame(area,clip,frame->scroll,now,frame->tick,
                                         frame->context.cameraX,frame->context.cameraY,x,y))&&
     publishFrame(frame,context,area,clip,x,y,now))return;
 }
 ++cameraDiagnostics.holdDrop;hideFixedOverlay();
}
static void present(bool movable){auto frame=worker.get();
 nativeviewhost::Transform transform;if(!nativeviewhost::sampleTransform(shared,transform)||!frame||frame->projection!=nativeviewhost::key(transform)||frame->pid!=pid||frame->match!=snap.match){hideFixedOverlay();return;}
 auto context=overlaycompositor::host().capture(uintptr_t(game),pid);
 if(context.token&&IsWindowVisible(overlay))ShowWindow(overlay,SW_HIDE);
 RECT client{};if(!GetClientRect(game,&client)||client.right!=frame->clientW||client.bottom!=frame->clientH){hideFixedOverlay();return;}
 int x=snap.cameraX,y=snap.cameraY;
 if(context.token){
  const auto&view=renderUpgradeEnabled?context:renderupgrade::informationContext;
  if(frame->context.token!=context.token||view.token!=context.token){hideFixedOverlay();return;}
  context=view;x=view.cameraX;y=view.cameraY;
 }
 overlaycomposition::Rect area{frame->relative.x,frame->relative.y,frame->w,frame->h},clip;
 const DWORD now=GetTickCount();
 if(frame->cameraBound&&!worldpresentation::placeCameraFrame(area,clip,movable?frame->scroll:worldpresentation::ScrollGeometry{},
                                         now,frame->tick,frame->context.cameraX,frame->context.cameraY,x,y)){
  // A frame with fixed HUD elements cannot scroll as a unit. Keep its last
  // presented pixels at the committed camera until a replacement is ready.
  if(retainPresented(context,client,frame->projection,x,y,now))return;
  if(context.token)++cameraDiagnostics.compositorDrop;else ++cameraDiagnostics.hwndDrop;
  hideFixedOverlay();return;
 }
 publishFrame(frame,context,area,clip,x,y,now);
}
}
namespace worldmap {
// Normal HUD rasterization and camera-only presentation are separate lanes.
// The latter retains the completed pixels even while Tactical or GDI+ lags.
static asyncwork::Latest<worldrender::Job,worldrender::Frame> worker(worldrender::rasterize);
static worldpresentation::Submission submission;
static fastworld::Config current;
static std::shared_ptr<const worldrender::Frame> handed;static DWORD submittedAt=0;
static std::vector<specialoverlay::Identity> submittedModels;
static bool retryDue(DWORD now){const auto complete=worker.get();return submittedAt&&DWORD(now-submittedAt)>=200&&(!complete||complete->tick!=submittedAt);}
static void clearContent(){
 if(submission.invalidate())worker.invalidate();
 handed.reset();submittedAt=0;submittedModels.clear();fastworld::host().hide();overlaycompositor::host().hide(overlaycompositor::WorldMap);
}
static void invalidate(){clearContent();current={};}
static bool sameSource(){return current.valid()&&externalWorldSource&&current.world.sameWorld(externalWorldSource->key)&&
 current.game==game&&current.world.pid==pid&&current.world.match==snap.match;}
static void service(const worldframe::ViewportFrame*viewport,const nativeviewhost::Transform&transform,const RECT&client){
 if(!externalWorldSource||(shared&&(shared->sidebarStatus==2||shared->sidebarStatus<0||shared->viewZoomBusy))){invalidate();return;}
 if(viewport){
  if(viewport->status!=external::mainview::ReadStatus::Ready||!viewport->display.visible()||!viewport->view.valid()||
     viewport->view.transform!=transform||!viewport->world.sameWorld(externalWorldSource->key)){invalidate();return;}
  fastworld::Config next{game,viewport->world,viewport->view,int(client.right),int(client.bottom),shared&&shared->sidebarStatus==3,
   worldframe::acquireClient(pid,externalReader.generation()),informationFPS()};
  if(!current.same(next)){invalidate();current=std::move(next);}else current.refreshHz=next.refreshHz;
 }else if(!sameSource()||current.view.transform!=transform||current.width!=client.right||current.height!=client.bottom){invalidate();return;}
 if(!sameSource())return;
 if(!submittedModels.empty()&&!specialoverlayhost::confirmed(submittedModels))clearContent();
 const auto context=overlaycompositor::host().capture(uintptr_t(game),pid);
 // An opaque replacement scene (and its feedback) owns its own committed
 // camera. Keep the map pixels as a separate reprojectable compositor layer
 // in that mode, rather than moving them ahead of the scene on the desktop.
 const bool scene=renderUpgradeEnabled||external::presentation::settings().get().profile.revealUnits!=0;
 const bool composite=scene&&context.token&&context.match==current.world.match&&context.width==current.width&&
  context.height==current.height&&context.projection==nativeviewhost::key(transform);
 const auto frame=worker.get();
 if(!frame||!frame->world.sameWorld(current.world)||!fastworld::sameGeometry(frame->view,current.view)||
    frame->clientW!=current.width||frame->clientH!=current.height)return;
 if(composite)fastworld::host().hide();
 else{overlaycompositor::host().hide(overlaycompositor::WorldMap);fastworld::host().configure(current);}
 auto pixels=std::shared_ptr<const std::vector<uint32_t>>(frame,&frame->pixels);
 const overlaycomposition::Rect area{frame->relative.x,frame->relative.y,frame->w,frame->h};
 if(composite){
  auto source=context;source.cameraX=frame->context.cameraX;source.cameraY=frame->context.cameraY;
  overlaycompositor::Surface layer{overlaycompositor::WorldMap,9,source,area,true,255,std::move(pixels),frame->scroll.clip};
  layer.cameraOffset={frame->scroll.scaleX,frame->scroll.scaleY};overlaycompositor::host().publish(std::move(layer));
 }else fastworld::host().publish({frame->world,frame->view,frame->clientW,frame->clientH,frame->context.cameraX,frame->context.cameraY,
  area,frame->scroll.clip,{frame->scroll.scaleX,frame->scroll.scaleY},std::move(pixels)});
 if(handed!=frame){worldrender::recordPresented(frame);handed=frame;}
}
static bool submit(worldrender::Job job){
 if(!sameSource()||job.clientW!=current.width||job.clientH!=current.height||!job.scroll.clip.w||!job.scroll.clip.h)return false;
 job.world=current.world;job.view=current.view;job.context.cameraX=snap.cameraX;job.context.cameraY=snap.cameraY;
 submittedAt=job.tick;worker.submit(std::move(job));submission.submitted();return true;
}
static void shutdown(){invalidate();worker.shutdown();fastworld::host().shutdown();}
}
static void hideMapOverlay(){worldmap::invalidate();}

namespace formationoverlay {
constexpr uint64_t Layer=26;
static asyncwork::Latest<worldrender::Job,worldrender::Frame> worker(worldrender::rasterize);
static worldpresentation::Submission submission;
static formationhost::Drawing requested;
static uint64_t requestedToken=0;
static DWORD requestedAt=0;
static void hide(){
 if(submission.invalidate()){worker.invalidate();requested={};requestedToken=0;requestedAt=0;overlaycompositor::host().hide(Layer);}
}
static bool update(const worldframe::ViewportFrame*viewport=nullptr){
 const auto desired=renderupgrade::informationContext;
 const auto&retainedView=renderupgrade::viewLease.view();
 // A valid current viewport can drive geometry placeholders even while the
 // scene renderer is waiting for its own resource/radar preparation.
 const auto&view=viewport&&viewport->display.visible()&&viewport->world.match==desired.match&&
  viewport->world.pid==pid&&viewport->view.valid()&&viewport->view.cameraX==desired.cameraX&&
  viewport->view.cameraY==desired.cameraY?viewport->view:retainedView;
 if(!formationhost::visible()){hide();return false;}
 const auto reject=[&](const wchar_t*reason){
  static DWORD last=0;const DWORD now=GetTickCount();if(!last||DWORD(now-last)>=1000){
   last=now;critical(L"formation-render-gate reason="+std::wstring(reason)+L" match="+std::to_wstring(commandMatch())+
    L" desiredMatch="+std::to_wstring(desired.match)+L" contextToken="+std::to_wstring(desired.token)+
    L" units="+std::to_wstring(formationhost::geometry?formationhost::geometry->count:0));
  }hide();return false;
 };
 if(!desired.token||desired.match!=commandMatch())return reject(L"compositor-context");
 if(!view.valid()||!nativeviewhost::stable(shared,view.transform))return reject(L"viewport");
 const auto committed=overlaycompositor::host().capture(uintptr_t(game),pid);
 if(committed.token!=desired.token)return reject(L"context-not-committed");
 const auto context=renderUpgradeEnabled?committed:desired;
 viewport::Scale scale;if(!scale.set(view.screenW,view.screenH,context.width,context.height))return reject(L"raster-size");
 auto drawing=formationhost::drawing(view.transform,context.cameraX,context.cameraY,view.screenW,view.screenH);
 const auto frame=worker.get();
 bool presented=false;
 if(frame&&frame->context.token==context.token&&
    frame->context.cameraX==context.cameraX&&frame->context.cameraY==context.cameraY){
  auto pixels=std::shared_ptr<const std::vector<uint32_t>>(frame,&frame->pixels);
  overlaycompositor::Surface layer{Layer,11,context,{frame->relative.x,frame->relative.y,frame->w,frame->h},true,255,std::move(pixels)};
  presented=renderUpgradeEnabled?overlaycompositor::host().publish(std::move(layer)):
   overlaycompositor::host().replaceGroupAt(context,{Layer},{std::move(layer)});
 }
 const bool changed=requestedToken!=context.token||!formationhost::sameDrawing(requested,drawing);
 const DWORD now=GetTickCount();
 constexpr DWORD RetryMs=100;
 const bool latestPresented=presented&&frame->tick==requestedAt;
 // Keep the main overlay eligible until the independent layer has pixels.
 // An unchanged raster request may have failed and still needs a retry.
 if(!submission.required(changed)&&(latestPresented||DWORD(now-requestedAt)<RetryMs))return presented;
 int left=context.width,top=context.height,right=0,bottom=0;
 formationhost::bounds(drawing,[&](float x,float y,float w,float h){
  const int x0=std::clamp(int(std::floor(x*scale.x)),0,context.width),x1=std::clamp(int(std::ceil((x+w)*scale.x)),0,context.width);
  const int y0=std::clamp(int(std::floor(y*scale.y)),0,context.height),y1=std::clamp(int(std::ceil((y+h)*scale.y)),0,context.height);
  if(x1>x0&&y1>y0){left=std::min(left,x0);top=std::min(top,y0);right=std::max(right,x1);bottom=std::max(bottom,y1);}
 });
 if(right<=left||bottom<=top)return reject(L"empty-clipped-bounds");
 auto draw=[drawing,scale,left,top](Graphics&g){
  g.SetSmoothingMode(SmoothingModeAntiAlias);g.ScaleTransform(scale.x,scale.y);
  g.TranslateTransform(-float(left)/scale.x,-float(top)/scale.y);formationhost::draw(g,drawing);
 };
 worldrender::Job job{pid,context.match,now,right-left,bottom-top,context.width,context.height,{},std::move(draw),context,{left,top}};
 worker.submit(std::move(job));submission.submitted();requested=std::move(drawing);requestedToken=context.token;requestedAt=now;
 return presented;
}
}
#include "sidebar_overlay.h"
#include "unit_info_panel_host.h"
static void retirePreviewWorkers(){
 worldrender::invalidate();worldmap::invalidate();formationoverlay::hide();
 formationhost::retireSession();specialoverlayhost::retireSession();
}
static bool visiblePanelCameoDemand(DWORD now){const auto match=commandMatch();return hostcameo::manager().inFlightFor(match)||unitpanelhost::panel.needsCameoResources(now,match);}
static void retireHostCameos(){hostcameo::manager().retire();}
static void logHostCameoHealth(DWORD now){
 static DWORD last=0;
 if(!pid||(last&&DWORD(now-last)<5000))return;
 last=now;
 const auto d=hostcameo::manager().diagnostics();
 autolog::write(L"hud-cameo-health pid="+std::to_wstring(pid)+
  L" requests="+std::to_wstring(d.requests)+L" ready="+std::to_wstring(d.ready)+
  L" provisional="+std::to_wstring(d.provisional)+L" pending="+std::to_wstring(d.pending)+
  L" decodeFailed="+std::to_wstring(d.decodeFailed)+L" worldMismatch="+std::to_wstring(d.worldMismatch)+
  L" invalid="+std::to_wstring(d.invalid)+L" identityRejected="+std::to_wstring(d.identityRejected)+
  L" exceptions="+std::to_wstring(d.exceptions)+L" timeouts="+std::to_wstring(d.timeouts)+
  L" resets="+std::to_wstring(d.resets)+L" scopePending="+std::to_wstring(d.scopePending)+
  L" palettePending="+std::to_wstring(d.palettePending)+L" imagePending="+std::to_wstring(d.imagePending)+
  L" lastPendingType="+std::to_wstring(d.lastPendingType)+L" lastPendingBind="+std::to_wstring(d.lastPendingBind)+
  L" lastDisplayRead="+std::to_wstring(d.lastDisplayRead)+L" lastFilesPending="+std::to_wstring(d.lastFilesPending)+
  L" lastResourceMissing="+std::to_wstring(d.lastResourceMissing)+L" lastDiskFallback="+std::to_wstring(d.lastDiskFallback)+
  L" lastLiveReady="+std::to_wstring(d.lastLiveReady)+L" activeTicket="+std::to_wstring(d.activeTicket)+L" activeAgeMs="+std::to_wstring(d.activeAge)+
  L" workerStarts="+std::to_wstring(d.workerStarts)+L" workerFinishes="+std::to_wstring(d.workerFinishes)+
  L" workerRetirements="+std::to_wstring(d.workerRetirements)+L" workerTicket="+std::to_wstring(d.workerTicket)+
  L" lastPendingStage="+std::to_wstring(uint32_t(d.lastAttempt.stage))+L" lastTypeID="+wide(d.lastAttempt.id.c_str())+
  L" nativeCameo="+wide(d.lastAttempt.nativeName.c_str())+L" resolvedCameo="+wide(d.lastAttempt.resolvedName.c_str())+
  L" lastFailureType="+std::to_wstring(d.lastFailureType)+L" lastFailureStage="+std::to_wstring(uint32_t(d.lastFailureAttempt.stage))+
  L" lastFailureID="+wide(d.lastFailureAttempt.id.c_str())+L" lastFailureNative="+wide(d.lastFailureAttempt.nativeName.c_str())+L" lastFailureResolved="+wide(d.lastFailureAttempt.resolvedName.c_str())+
  L" lastTimeoutType="+std::to_wstring(d.lastTimeoutType)+L" scope=host-cameo-cumulative");
}
static void hideSidebarOverlay(){sidebaroverlay::invalidate();}
// Presentation uses only the completed tactical selection model. Command
// execution still has its independent freshness and native identity guards.
static bool unitPanelDisplayConfirmedEmpty(){
 if(!unitPanelEnabled||!externalSourceConfirmed||!externalData||!externalWorldSource||
    externalData->status!=1||externalData->renderStatus!=1||
    externalWorldSource->key.pid!=pid||
    externalWorldSource->key.match!=externalData->match||
    (commandMatch()&&commandMatch()!=externalData->match))return false;
 const auto&model=externalSampler.selectionPanel();
 return externalSampler.selectionPanelCurrent()&&model.match==externalData->match&&model.frame==externalData->frame&&
        model.selected==0&&externalData->selected==0;
}
static void hideEmptyUnitPanel(){
 if(!unitPanelEnabled||!foregroundGame()||unitPanelDisplayConfirmedEmpty()){
  panelMagnetronReceipt=panelMagnetronMatch=0;unitpanelhost::panel.hide();
 }
}
 #include "child_control_display.h"
#include "airport_rally_display.h"
static void paint(){
 readtrace::EventScope event(externalReader.readFallback,readtrace::Event::Paint);
 readtrace::Scope reads(externalReader.readFallback,readtrace::Site::Hud);
 static pipelineperf::Window timings(L"host-paint",{L"total",L"information",L"world-handoff",L"panels",L"hud",L"preflight",L"hidden-cleanup",L"viewport",L"projection-gates"});pipelineperf::Scope total(timings,0,critical);
 ++displayCounters.paints;
 pipelineperf::Scope preflight(timings,5);
 hideEmptyUnitPanel(); // also during an information HOLD or missing viewport
 const bool visible=overlayvisibility::visible();preflight.finish();
 if(!visible){pipelineperf::Scope hidden(timings,6);formationoverlay::hide();unitpanelhost::panel.hide();renderupgrade::stop();worldrender::invalidate();hideSidebarOverlay();overlayRecovery.suspend();hideWorldOverlay();hideAircraftButton();minimap::hide();watchhost::suspend();watchwindows::hide();hideConstruction();clearPassengerDisplay();return;}
 pipelineperf::Scope viewportTiming(timings,7);
 {readtrace::Scope probe(externalReader.readFallback,readtrace::Site::FormationDisplay);formationhost::observe();}
 worldframe::ViewportFrame viewport;
 const bool viewportReady=externalReader.displayViewport(commandMatch(),viewport);
 const auto displayState=viewportReady?viewport.display:external::display::State{};viewportTiming.finish();
 {pipelineperf::Scope sample(timings,1);if(enabled||secondaryDisplayRequested())sampleExternal(GetTickCount(),viewportReady?&viewport:nullptr);} // Display cadence is independent of command servicing.
 // Hide a freshly confirmed empty selection before any viewport/HOLD gate.
 if(unitPanelDisplayConfirmedEmpty()){
  panelMagnetronReceipt=panelMagnetronMatch=0;unitpanelhost::panel.hide();
 }
 {auto&d=cameraDiagnostics;if(snap.renderStatus==1){if(d.valid&&d.previousPid==pid&&d.previousMatch==snap.match&&(d.x!=snap.cameraX||d.y!=snap.cameraY))++d.observed;d.x=snap.cameraX;d.y=snap.cameraY;d.previousPid=pid;d.previousMatch=snap.match;d.valid=true;}else d.valid=false;logCameraDiagnostics(GetTickCount());}
 nativeviewhost::PaintView paintView(viewportReady?&viewport:nullptr);
 RECT r{};GetClientRect(game,&r);POINT origin{};ClientToScreen(game,&origin);
 // The scene renderer validates its own live view. An unrelated information
 // scan can fail for one refresh without invalidating that completed scene.
 // Pass the readable/hidden distinction through before the legacy UI gates.
 {pipelineperf::Scope handoff(timings,2);readtrace::Scope probe(externalReader.readFallback,readtrace::Site::RenderHandoff);
  renderupgrade::update(origin,r,displayState,paintView);}
 // The input publication and live viewport are sufficient for the preview.
 const bool independentFormation=[&]{readtrace::Scope probe(externalReader.readFallback,readtrace::Site::FormationDisplay);return formationoverlay::update(viewportReady?&viewport:nullptr);}();
 // The map and watch windows consume their own immutable scene and viewport.
 // Never make their scheduling conditional on Tactical's projection revision.
 const bool battlefield=displayState.visible();
 const DWORD renderNow=sampleRenderClock(shared);
 if(battlefield&&viewportReady&&viewport.view.valid()){
  pipelineperf::Scope panels(timings,3);
  {readtrace::Scope probe(externalReader.readFallback,readtrace::Site::Minimap);
   minimap::update(origin,r,displayState,viewport.view.transform,paintView);}
  {readtrace::Scope probe(externalReader.readFallback,readtrace::Site::Watch);
   watchhost::update(renderNow,&viewport);watchwindows::update(origin,r,battlefield);}
 }else if(displayState.readable&&!battlefield){
  minimap::hide();watchhost::suspend();watchwindows::hide();
 }
 pipelineperf::Scope projectionGates(timings,8);
 nativeviewhost::Transform viewportTransform;
 if(!nativeviewhost::sampleTransform(shared,viewportTransform)||externalSampler.sampledViewport()!=viewportTransform){
  panelMagnetronReceipt=panelMagnetronMatch=0;
  if(enabled&&foregroundGame()&&!snap.chat&&(!displayState.readable||displayState.visible()))unitpanelhost::panel.miss(displayMatch());else unitpanelhost::panel.hide();
  worldrender::invalidate();hideWorldOverlay();clearPassengerDisplay();return;
 }
 static uint64_t projectionKey=~uint64_t(0);const uint64_t currentProjection=nativeviewhost::key(viewportTransform);
 if(projectionKey!=currentProjection){projectionKey=currentProjection;++paintRevision;clearPassengerDisplay();worldrender::invalidate();}
 motion.projection(viewportTransform.generation);statusMotion.projection(viewportTransform.generation);enemyMotion.projection(viewportTransform.generation);
 const auto mapClip=nativeviewhost::clip(viewportTransform,snap.width,snap.height);
 if(enabled&&foregroundGame()&&!snap.chat)worldmap::service(viewportReady?&viewport:nullptr,viewportTransform,r);
 const auto passive=displayState.readable&&!displayState.visible()?overlaydisplay::State::Hidden:
  (externalData&&externalWorldSource&&snap.renderStatus==1?overlaydisplay::State::Ready:overlaydisplay::State::Hold);
 if(passive==overlaydisplay::State::Hidden){unitpanelhost::panel.hide();worldrender::invalidate();hideSidebarOverlay();overlayRecovery.suspend();hideWorldOverlay();hideAircraftButton();minimap::hide();watchwindows::hide();hideConstruction();clearPassengerDisplay();return;}
 if(passive==overlaydisplay::State::Hold){
  // Retain existing pixels only. Do not rebuild from a failed information
  // sample, refresh an input authorization, or renew the read-failure lease.
  if(!enabled||!foregroundGame()||snap.chat){unitpanelhost::panel.hide();worldrender::invalidate();hideSidebarOverlay();overlayRecovery.suspend();hideWorldOverlay();hideAircraftButton();minimap::hidePrimary();watchwindows::hidePrimary();hideConstruction();clearPassengerDisplay();return;}
  // The previously committed pixels are reused for a bounded visual handoff.
  worldrender::hold();
  // Missing information cannot renew the panel's own visibility lease.
  // Disable stale controls immediately; hide only after the existing grace.
  panelMagnetronReceipt=panelMagnetronMatch=0;unitpanelhost::panel.miss(displayMatch());
  overlaycompositor::host().touch(sidebaroverlay::Layer,uintptr_t(game),pid);return;
 }
 {static worldpresentation::ContextRevision prior;auto c=overlaycompositor::host().capture(uintptr_t(game),pid);
  if(prior.changed(c.token,c.cameraX,c.cameraY,snap.cameraX,snap.cameraY))++paintRevision;}
 projectionGates.finish();pipelineperf::Scope hud(timings,4);
 if(!enabled||!foregroundGame()||snap.chat){unitpanelhost::panel.hide();worldrender::invalidate();hideSidebarOverlay();overlayRecovery.suspend();hideWorldOverlay();hideAircraftButton();hideConstruction();clearPassengerDisplay();return;}
 if(!externalSampler.crateDisplayCurrent(GetTickCount()))snap.crateCount=0;
 DWORD now=sampleClock(shared);int labelCount=motion.render(renderNow,labelViews);
 for(int i=0;i<labelCount;++i)nativeviewhost::localPoint(viewportTransform,labelViews[i].x,labelViews[i].y);
 const auto&statusFrame=externalSampler.unitStatuses();
 int statusCount=statusOptions()&&externalData&&publishedMarker(statusFrame,*externalData,externalSampler.unitStatusesCurrent(),external::status::Maximum)?std::min(statusFrame.count,statusMotion.render(renderNow,statusViews)):0;
 const auto&rawEnemyFrame=enemyTextFrame();
 for(int i=0;i<statusCount;++i)nativeviewhost::localPoint(viewportTransform,statusViews[i].x,statusViews[i].y);
 int rawEnemyCount=enemyTextEnabled()&&externalData&&publishedMarker(rawEnemyFrame,*externalData,enemyTextCurrent(),external::enemies::Maximum)?std::min(rawEnemyFrame.count,enemyMotion.render(renderNow,enemyViews)):0;
 int enemyCount=rawEnemyCount?enemyclusters::render(rawEnemyFrame,enemyViews,rawEnemyCount,enemyGroups.update(rawEnemyFrame),clusteredEnemies,clusteredEnemyViews):0;
 std::copy(clusteredEnemyViews,clusteredEnemyViews+enemyCount,enemyViews);
 const auto&ownedFrame=externalSampler.ownedMarkers();
 if(extra.ownMarkers&&externalData&&publishedMarker(ownedFrame,*externalData,externalSampler.ownedMarkersCurrent(),external::enemies::Maximum)){
  // Owned anchors are stored before camera subtraction. Only the local
  // player's records can enter this independent grouping cache.
  int count=0;
  for(int i=0;i<ownedFrame.count;++i){
   const auto&m=ownedFrame.items[i];if(m.owner!=ownedFrame.house||!m.owner)continue;
   visual::LabelView v{};v.id=m.id;v.x=external::ownedmarkers::screen(m.x,snap.cameraX);v.y=external::ownedmarkers::screen(m.y,snap.cameraY);v.ownerColor=m.color;ownedViews[count++]=v;
  }
  int groups=enemyclusters::render(ownedFrame,ownedViews,count,ownedGroups.update(ownedFrame),clusteredOwned,clusteredOwnedViews);
  if(!enemyCount){clusteredEnemies.width=clusteredOwned.width;clusteredEnemies.height=clusteredOwned.height;}
  for(int i=0;i<groups&&enemyCount<external::enemies::Maximum;++i){
   if(clusteredOwned.items[i].owner!=ownedFrame.house)continue;
   clusteredEnemies.items[enemyCount]=clusteredOwned.items[i];enemyViews[enemyCount++]=clusteredOwnedViews[i];
  }
 }else clearOwnedDisplay();
 clusteredEnemies.count=enemyCount;
 for(int i=0;i<enemyCount;++i)nativeviewhost::localPoint(viewportTransform,enemyViews[i].x,enemyViews[i].y);
 const auto&enemyFrame=clusteredEnemies;
 updateAircraftButton(origin,r);{readtrace::Scope probe(externalReader.readFallback,readtrace::Site::SpecialDisplay);specialoverlayhost::update(viewportTransform);}
 const auto formationDrawing=[&]{readtrace::Scope probe(externalReader.readFallback,readtrace::Site::FormationDisplay);return independentFormation?formationhost::Drawing{}:
  formationhost::drawing(viewportTransform,snap.cameraX,snap.cameraY,snap.width,snap.height);}();
 const auto specialDrawing=specialoverlayhost::drawing();
 const auto moDrawing=moordershost::drawing();
 const auto placementDrawing=placementdrawing::capture();
 const auto childDrawing=[&]{readtrace::Scope probe(externalReader.readFallback,readtrace::Site::ChildDisplay);return childdisplay::drawing(viewportTransform,viewportReady?&viewport:nullptr);}();
 auto opaquePanels=overlaystack::opaqueBoxes(game,snap.width,snap.height);
 static std::vector<RECT> priorOpaquePanels;const bool opaqueChanged=priorOpaquePanels.size()!=opaquePanels.size()||(!opaquePanels.empty()&&memcmp(priorOpaquePanels.data(),opaquePanels.data(),opaquePanels.size()*sizeof(RECT)));if(opaqueChanged){priorOpaquePanels=opaquePanels;++paintRevision;}
 auto passengerBubbles=passengerView(renderNow,viewportTransform,externalWorldSource);
 auto airLines=airway::lines();auto directAirLines=airEventLines(viewportTransform);airLines.insert(airLines.end(),directAirLines.begin(),directAirLines.end());
 {readtrace::Scope probe(externalReader.readFallback,readtrace::Site::AirportDisplay);airportdisplay::append(airLines,viewportTransform);}
 auto nativeBadges=buildreserve::nativeBadges();
 uint32_t pausedTabs=0,idleTabs=0;
 if(flags()&Production)externalSampler.productionReminders(extra.productionReminderMask,idleTabs,pausedTabs);
 idleTabs|=pausedTabs;
 const auto sidebarSource=externalWorldSource;
 idleTabs=sidebarShapes.update([&](uint32_t at,void*out,size_t size){return sidebarSource&&sidebarSource->read(at,out,size);},renderNow,pid,displayMatch(),snap.width,snap.height,idleTabs,pausedTabs);
 // Display the same completed tactical sample in a separate non-activating
 // click-owning HWND. The background overlay stays click-through and never
 // decodes a second selection/cargo list on its render thread.
 const auto&selectionModel=externalSampler.selectionPanel();
 if(unitPanelDisplayConfirmedEmpty()){panelMagnetronReceipt=panelMagnetronMatch=0;unitpanelhost::panel.hide();}
 else if(unitPanelEnabled&&externalData&&(externalSampler.selectionPanelCurrent()||retainedPanel())&&selectionModel.selected>0&&selectionModel.match==externalData->match&&
    (selectionModel.frame==externalData->frame||retainedPanel())&&snap.width>0&&snap.height>0&&
    mapClip.w>0&&mapClip.h>0){
  // Anchor to the native tactical area, not the full client rectangle:
  // the latter includes the bottom command toolbar and sidebar.
  auto panelClip=mapClip;
  if(!viewportTransform.active){
   if(viewportReady&&viewport.view.valid())panelClip=viewport.view.physical();
   else panelClip.h=std::max(0,panelClip.h-32);
  }
  const auto clientClip=overlaydpi::clientBox({panelClip.x,panelClip.y,panelClip.x+panelClip.w,panelClip.y+panelClip.h},snap.width,snap.height,r.right,r.bottom);
  const auto panelScale=overlaydpi::Scale::fromCanvas(snap.width,snap.height,r.right,r.bottom);
  const auto inset=overlaydpi::inset(clientClip,panelScale);
  const int screenX=origin.x+inset.left,screenBottom=origin.y+inset.bottom;
  const int available=std::max(0,inset.right-inset.left);
  // Match the full published Runtime selection with this visual selection.
  // A delayed projection never authorizes a click on a different cohort.
  static unitmodes::PanelState lastPanelModes;
  unitmodes::PanelState panelState{};bool panelStateReady=false;
  const DWORD panelNow=GetTickCount();const uint32_t panelMatch=commandMatch();
  panelMagnetronReceipt=panelMagnetronMatch=0;
  if(!retainedPanel()&&shared&&enabled&&commandFresh(panelNow)){
   for(int attempt=0;attempt<2;++attempt){
    const long seq=shared->seq;if(seq&1)continue;MemoryBarrier();
    panelState=shared->unitPanelState;MemoryBarrier();
    if(seq!=shared->seq)continue;
    panelStateReady=unitmodes::panelCohortCurrent(panelState,panelMatch,selectionModel.selection,panelNow,300);
    break;
   }
  }
  const bool panelModesVisible=!retainedPanel()&&(panelStateReady||unitmodes::panelCohortCurrent(lastPanelModes,panelMatch,selectionModel.selection,panelNow,550));
  if(panelStateReady){lastPanelModes=panelState;panelMagnetronReceipt=panelState.receipt;panelMagnetronMatch=panelState.match;}
  else if(panelModesVisible)panelState=lastPanelModes;
  else panelState={};
  unitpanelhost::panel.modePermissions(hookAdvanced,extra.magnetronGlobal,extra.magnetronDrop,extra.longRangeASW,extra.dolphinPierce);
  unitpanelhost::panel.unitMode(panelModesVisible&&panelState.stanceCount==selectionModel.selected?panelState.commonStance:selectionModel.commonMode,[](int next){
   if(!panelMagnetronReceipt||panelMagnetronMatch!=commandMatch()||!foregroundGame()||snap.chat)return;
   if(unitmodes::stanceAllowed(next,hookAdvanced))send(SetPanelStance,next,0,0,false,panelMagnetronReceipt);
  });
  const int mode=panelState.magnetCount?panelState.commonMagnet:unitmodes::Hidden;
  unitpanelhost::panel.magnetronMode(mode,[](int next){
   if(!panelMagnetronReceipt||panelMagnetronMatch!=commandMatch()||!foregroundGame()||snap.chat)return;
   if(unitmodes::magnetronAllowed(next,extra.magnetronGlobal,extra.magnetronDrop))send(SetPanelMagnetron,next,0,0,false,panelMagnetronReceipt);
  });
  unitpanelhost::panel.aswMode(panelState.aswCount?panelState.commonASW:unitmodes::Hidden,[](int next){
   if(!panelMagnetronReceipt||panelMagnetronMatch!=commandMatch()||!foregroundGame()||snap.chat)return;
   if(unitmodes::specialAllowed(next,extra.longRangeASW))send(SetPanelASW,next,0,0,false,panelMagnetronReceipt);
  });
  unitpanelhost::panel.dolphinMode(panelState.dolphinCount?panelState.commonDolphin:unitmodes::Hidden,[](int next){
   if(!panelMagnetronReceipt||panelMagnetronMatch!=commandMatch()||!foregroundGame()||snap.chat)return;
   if(unitmodes::dolphinAllowed(next,extra.dolphinPierce))send(SetPanelDolphin,next,0,0,false,panelMagnetronReceipt);
  });
  // Retained selection is display-only, but its same-world icon demand must
  // stay alive. The cameo worker validates generation/match/scenario/cells
  // before and after decoding; this does not authorize a retained command.
  if(externalWorldSource)unitpanelhost::panel.refreshCameos(selectionModel,
   externalReader.connectionIdentity(),externalWorldSource,GetTickCount(),[]{externalReader.subscribeDisplay(worldframe::Resources);});
  unitpanelhost::panel.update(selectionModel,screenX,screenBottom,available,std::max(0,inset.bottom-inset.top),panelScale,panelStateReady,panelModesVisible);
 }else if(unitPanelEnabled){panelMagnetronReceipt=panelMagnetronMatch=0;
  if(externalWorldSource&&externalWorldSource->tacticalDisplay&&(externalWorldSource->tacticalDisplay->unavailable&external::presentation::Tactical::Panel))unitpanelhost::panel.hide();
  else if(retainedPanel()&&selectionModel.selected==0)unitpanelhost::panel.hide();
  else unitpanelhost::panel.miss(displayMatch());}
 else unitpanelhost::panel.hide();
 bool tabPhase=(renderNow/400)%2==0;bool spiderPhase=(renderNow/650)%2==0;
 if(sidebaroverlay::update(origin,r,nativeBadges,buildreserve::nativeBadgeTab(),idleTabs,tabPhase,opaquePanels)){nativeBadges.clear();idleTabs=0;}
 bool panel=SendMessageW(check[6],BM_GETCHECK,0,0)==BST_CHECKED;
 bool hasToast=panel&&activeToast(now);bool summary=panel&&snap.transports;
 // Keep world-anchored pixels isolated from cursor/gesture and fixed UI.
 // The map worker never bakes a transient screen-space panel/radar mask.
 // Both passes still draw exclusively from the already imported models.
 const bool hasMapContent=specialDrawing.frame||enemyCount||labelCount||statusCount||snap.threatCount||snap.crateCount||!passengerBubbles.empty()||!airLines.empty();
 const bool otherCameraBound=!childDrawing.empty()||placementDrawing.active||moDrawing.active||formationDrawing.active;
 const bool hasOtherContent=otherCameraBound||hasToast||summary||idleTabs||!nativeBadges.empty();
 if(hasOtherContent)worldrender::present(false);
 else{worldrender::invalidate();overlayRecovery.suspend();hideFixedOverlay();}
 if(!hasMapContent)worldmap::clearContent();
 if(!hasMapContent&&!hasOtherContent)return;
 viewport::Scale view;if(!view.set(snap.width,snap.height,r.right,r.bottom)){hideWorldOverlay();return;}
 const int physicalW=r.right,physicalH=r.bottom;r.right=view.gameWidth;r.bottom=view.gameHeight;
 const float sx=1,sy=1; // Positions, glyphs, icons and bounds share game-pixel space.
 const float top=float(std::clamp(topMargin,0,std::max(0,int(r.bottom)-90)));
 const float panelW=std::min(float(std::max(1,int(r.right)-16)),std::max(330.f,hasToast?float(toast.size()*12+24):330.f));
 const float panelX=(r.right-panelW)*.5f;
 const auto drawingClip=worldmap::current.valid()?worldmap::current.view.physical():mapClip;
 const overlaycomposition::Rect nativeClip{drawingClip.x,drawingClip.y,drawingClip.w,drawingClip.h};
 const int margin=(uint64_t(view.width(drawingClip.w+192))*view.height(drawingClip.h+192)<=16*1024*1024&&
  view.width(drawingClip.w+192)<=8190&&view.height(drawingClip.h+192)<=8190)?96:0;
 const auto drawCoverage=fastworld::coverage(nativeClip,margin);
 const overlaycomposition::CameraOffset nativeScale{viewportTransform.active?double(viewportTransform.physical.w)/viewportTransform.logical.w:1.,
  viewportTransform.active?double(viewportTransform.physical.h)/viewportTransform.logical.h:1.};
 struct Bounds {int left,up,right=0,bottom=0;bool valid()const{return right>left&&bottom>up;}};
 Bounds map{drawCoverage.x+drawCoverage.w,drawCoverage.y+drawCoverage.h,drawCoverage.x,drawCoverage.y},other{view.gameWidth,view.gameHeight};
 auto include=[&](Bounds&b,float x,float y,float w,float h){
  const auto limits=&b==&map?drawCoverage:overlaycomposition::Rect{0,0,view.gameWidth,view.gameHeight};
  int x0=std::clamp(int(std::floor(x)),limits.x,limits.x+limits.w),y0=std::clamp(int(std::floor(y)),limits.y,limits.y+limits.h);
  int x1=std::clamp(int(std::ceil(x+w)),limits.x,limits.x+limits.w),y1=std::clamp(int(std::ceil(y+h)),limits.y,limits.y+limits.h);
  if(x1>x0&&y1>y0){b.left=std::min(b.left,x0);b.up=std::min(b.up,y0);b.right=std::max(b.right,x1);b.bottom=std::max(b.bottom,y1);}
 };
 auto inCoverage=[drawCoverage](float x,float y){return x>=drawCoverage.x&&y>=drawCoverage.y&&x<drawCoverage.x+drawCoverage.w&&y<drawCoverage.y+drawCoverage.h;};
 auto includeOther=[&](float x,float y,float w,float h){include(other,x,y,w,h);};
 if(placementDrawing.active||moDrawing.active)includeOther(0,0,r.right,r.bottom);
 formationhost::bounds(formationDrawing,includeOther);childdisplay::bounds(childDrawing,includeOther);
 if(specialDrawing.frame){const auto&b=specialDrawing.bounds;include(map,b.x,b.y,b.w,b.h);}
 for(const auto&b:passengerBubbles)include(map,b.left,b.top,b.width,b.height+6);
 for(const auto&b:nativeBadges)includeOther(b.x*sx,b.y*sy,b.w*sx,b.h*sy);
 for(auto l:airLines){include(map,std::min(l.x,l.tx)*sx-6,std::min(l.y,l.ty)*sy-6,std::abs(l.x-l.tx)*sx+12,std::abs(l.y-l.ty)*sy+12);
  if(l.kind==4)include(map,l.tx-8,l.ty-27,32,35);
 }
 if(idleTabs)for(int i=0;i<4;++i)if(idleTabs&(1u<<i)){const auto&f=sidebarShapes.frames[i];includeOther(f.x*sx,f.y*sy,f.width*sx,f.height*sy);}
 if(hasToast||summary)includeOther(panelX-3,top-3,panelW+6,(hasToast&&summary)?62.f:32.f);
 for(int i=0;i<labelCount;++i){auto&l=labelViews[i];float z=viewport::factor(labelScalePercent);include(map,l.x*sx-140*z,l.y*sy-70*z,280*z,110*z);}
 for(int i=0;i<snap.crateCount;++i){auto c=snap.crates[i];nativeviewhost::localPoint(viewportTransform,c.x,c.y);include(map,c.x*sx-110,c.y*sy-33,220,46);}
 for(int i=0;i<snap.threatCount;++i){auto t=snap.threats[i];nativeviewhost::localPoint(viewportTransform,t.x,t.y);nativeviewhost::localPoint(viewportTransform,t.tx,t.ty);include(map,std::min(t.x,t.tx)*sx-10,std::min(t.y,t.ty)*sy-10,std::abs(t.x-t.tx)*sx+20,std::abs(t.y-t.ty)*sy+20);}
 for(int i=0;i<statusCount;++i){const auto&v=statusViews[i];const auto&m=statusFrame.items[i];auto b=statusbadges::bounds(v.x,v.y,m.buffs,m.parasite!=0);include(map,b.x,b.y,b.w,b.h);}
 for(int i=0;i<enemyCount;++i){const auto&v=enemyViews[i];if(inCoverage(v.x,v.y))include(map,v.x*sx-10,v.y*sy-12,300,54);}
 if(!map.valid())worldmap::clearContent();
 if(!other.valid()){worldrender::invalidate();hideFixedOverlay();}
 // The two dirty caches and worker submissions are independent; the
 // camera-only HWND doesn't consult either cache when a viewport arrives.
 static Snapshot drawn{};static visual::LabelView drawnViews[MaxLabels];static int drawnCount,drawnLabelScale;
 static bool lastToast,lastSummary;static std::wstring oldToast;static int oldW,oldH,oldMargin;static uint32_t revision;
 static external::enemies::Marker drawnEnemies[external::enemies::Maximum];static visual::LabelView drawnEnemyViews[MaxLabels];static int drawnEnemyCount,drawnEnemyWidth,drawnEnemyHeight;
 static external::status::Marker drawnStatuses[external::status::Maximum];static visual::LabelView drawnStatusViews[MaxLabels];static int drawnStatusCount,drawnStatusWidth,drawnStatusHeight;
 static std::weak_ptr<const specialoverlayhost::Frame> drawnSpecial;
 static std::vector<specialoverlay::Identity> drawnSpecialIds;
 static childdisplay::Drawing drawnChildren;static formationhost::Drawing drawnFormation;
 static bool drawnSpiderPhase=false;static moordershost::Drawing drawnMo;static placementdrawing::Drawing drawnPlacement;
 static uint32_t drawnIdleTabs=0,drawnShapeRevision=0;static bool drawnTabPhase=false,drawnOtherCameraBound=false;
 static std::vector<PassengerVisual> drawnPassengers;static std::vector<airway::Line> drawnAirLines;static std::vector<construction::NativeBadge> drawnBadges;
 static uint64_t otherToken=0;static overlaycomposition::Rect drawnCoverage{};
 const auto compositor=overlaycompositor::host().capture(uintptr_t(game),pid);
 const bool sizeChanged=drawn.width!=snap.width||drawn.height!=snap.height||oldW!=physicalW||oldH!=physicalH;
 const double dx=int64_t(drawn.cameraX)-snap.cameraX,dy=int64_t(drawn.cameraY)-snap.cameraY;
 const double px=dx*nativeScale.x,py=dy*nativeScale.y;
 const auto views=[&](const visual::LabelView&a,const visual::LabelView&b){return fastworld::translatedXY(a,b,px,py,.13);};
 const auto markers=[&](const auto&a,const auto&b){return fastworld::translatedXY(a,b,dx,dy,0.);};
 const auto gameLines=[&](const Threat&a,const Threat&b){return fastworld::translatedLine(a,b,dx,dy,0.);};
 const auto canvasLines=[&](const airway::Line&a,const airway::Line&b){return fastworld::translatedLine(a,b,px,py,1.);};
 const auto bubbles=[&](const PassengerVisual&a,const PassengerVisual&b){
  return a.id==b.id&&a.color==b.color&&a.width==b.width&&a.height==b.height&&a.danger==b.danger&&a.lines==b.lines&&
   fastworld::withinTolerance(a.left+px,b.left,.13)&&fastworld::withinTolerance(a.top+py,b.top,.13)&&fastworld::withinTolerance(a.anchor+px,b.anchor,.13);
 };
 // A cached combined map raster can outlive the special-model worker.
 // Retire it before reprojecting a now-native-visible actor, not just mark
 // it dirty for a later asynchronous redraw.
 if(!drawnSpecialIds.empty()&&(!specialDrawing.frame||(drawnSpecial.lock()!=specialDrawing.frame&&
    !specialoverlay::containsIdentities(specialDrawing.frame->identities,drawnSpecialIds)))){
  worldmap::clearContent();drawnSpecialIds.clear();drawnSpecial.reset();drawnCoverage={};
 }
 const bool covers=fastworld::covers(drawnCoverage,nativeClip,nativeScale,drawn.cameraX,drawn.cameraY,snap.cameraX,snap.cameraY);
 bool mapChanged=sizeChanged||!covers||drawnSpecial.lock()!=specialDrawing.frame||drawnLabelScale!=labelScalePercent||(statusCount&&drawnSpiderPhase!=spiderPhase)||
  drawnPassengers.size()!=passengerBubbles.size()||!fastworld::translatedArray(drawnPassengers.data(),passengerBubbles.data(),int(passengerBubbles.size()),bubbles)||
  drawnAirLines.size()!=airLines.size()||!fastworld::translatedArray(drawnAirLines.data(),airLines.data(),int(airLines.size()),canvasLines)||
  drawnCount!=labelCount||!fastworld::translatedArray(drawnViews,labelViews,labelCount,views)||drawn.threatCount!=snap.threatCount||drawn.crateCount!=snap.crateCount||
  !fastworld::translatedArray(drawn.threats,snap.threats,snap.threatCount,gameLines)||!fastworld::translatedArray(drawn.crates,snap.crates,snap.crateCount,markers)||
  drawnEnemyCount!=enemyCount||drawnEnemyWidth!=enemyFrame.width||drawnEnemyHeight!=enemyFrame.height||!fastworld::translatedArray(drawnEnemyViews,enemyViews,enemyCount,views)||!fastworld::translatedArray(drawnEnemies,enemyFrame.items,enemyCount,markers)||
  drawnStatusCount!=statusCount||drawnStatusWidth!=statusFrame.width||drawnStatusHeight!=statusFrame.height||!fastworld::translatedArray(drawnStatusViews,statusViews,statusCount,views)||!fastworld::translatedArray(drawnStatuses,statusFrame.items,statusCount,markers);
 bool otherChanged=sizeChanged||opaqueChanged||otherToken!=compositor.token||drawnOtherCameraBound!=otherCameraBound||
  (otherCameraBound&&revision!=paintRevision)||!(drawnChildren==childDrawing)||!placementdrawing::same(drawnPlacement,placementDrawing)||
  !moordershost::sameDrawing(drawnMo,moDrawing)||!formationhost::sameDrawing(drawnFormation,formationDrawing)||drawnBadges!=nativeBadges||
  drawnShapeRevision!=sidebarShapes.revision||drawnIdleTabs!=idleTabs||(idleTabs&&drawnTabPhase!=tabPhase)||oldMargin!=topMargin||
  lastSummary!=summary||lastToast!=hasToast||(hasToast&&oldToast!=toast)||drawn.transports!=snap.transports||drawn.used!=snap.used||drawn.capacity!=snap.capacity;
 if(other.valid())otherChanged=worldpresentation::recoveryDue(overlayRecovery,GetTickCount(),{uintptr_t(game),pid,snap.match,physicalW,physicalH},compositor.token!=0,IsWindowVisible(overlay)!=0)||otherChanged;
 const bool submitMap=map.valid()&&(worldmap::submission.required(mapChanged)||worldmap::retryDue(GetTickCount()));
 const bool submitOther=other.valid()&&worldrender::submission.required(otherChanged);
 if(!submitMap&&!submitOther)return;
 if(!nativeviewhost::stable(shared,viewportTransform)){
  panelMagnetronReceipt=panelMagnetronMatch=0;unitpanelhost::panel.miss(displayMatch());worldrender::invalidate();hideWorldOverlay();return;
 }
 auto makeJob=[&](const Bounds&b,std::function<void(Graphics&)> draw){
  const int x=view.left(b.left),y=view.top(b.up),w=std::max(1,view.width(float(b.right))-x),h=std::max(1,view.height(float(b.bottom))-y);
  auto raster=[view,b,draw=std::move(draw)](Graphics&g){g.SetSmoothingMode(SmoothingModeAntiAlias);g.ScaleTransform(view.x,view.y);
   g.TranslateTransform(-worldpresentation::rasterOrigin(b.left,view.x),-worldpresentation::rasterOrigin(b.up,view.y));draw(g);};
  worldrender::Job job{pid,snap.match,GetTickCount(),w,h,physicalW,physicalH,{origin.x+x,origin.y+y},std::move(raster)};
  job.relative={x,y};job.projection=currentProjection;job.sourceTick=snap.sampledTick;return job;
 };
 if(submitMap&&worldmap::sameSource()&&worldmap::current.view.screenW==snap.width&&worldmap::current.view.screenH==snap.height){
  auto labels=std::vector<visual::LabelView>(labelViews,labelViews+labelCount),enemies=std::vector<visual::LabelView>(enemyViews,enemyViews+enemyCount),statuses=std::vector<visual::LabelView>(statusViews,statusViews+statusCount);
  auto enemyMarkers=std::vector<external::enemies::Marker>(enemyFrame.items,enemyFrame.items+enemyCount);
  auto statusMarkers=std::vector<external::status::Marker>(statusFrame.items,statusFrame.items+statusCount);
  auto threats=std::vector<Threat>(snap.threats,snap.threats+snap.threatCount);auto crates=std::vector<CrateMark>(snap.crates,snap.crates+snap.crateCount);
  for(auto&t:threats){nativeviewhost::localPoint(viewportTransform,t.x,t.y);nativeviewhost::localPoint(viewportTransform,t.tx,t.ty);}for(auto&c:crates)nativeviewhost::localPoint(viewportTransform,c.x,c.y);
  auto draw=[=,labelViews=std::move(labels),enemyViews=std::move(enemies),statusViews=std::move(statuses),enemyMarkers=std::move(enemyMarkers),statusMarkers=std::move(statusMarkers),threats=std::move(threats),crates=std::move(crates),labelScale=labelScalePercent](Graphics&g){
   // No fixed-window cutouts in the source pixels. The fast HWND and scene
   // compositor apply destination-space clip/occlusion after translation.
   specialoverlayhost::draw(g,specialDrawing,false);
   for(int i=0;i<enemyCount;++i){const auto&v=enemyViews[i];if(inCoverage(v.x,v.y))drawEnemyMarker(g,enemyMarkers[i],v,sx,sy);}
   Pen flightPen(Color(210,130,235,160),1.5f);flightPen.SetEndCap(LineCapArrowAnchor);
   for(auto l:airLines){if(l.kind==4){airportdisplay::draw(g,l);continue;}flightPen.SetColor(l.kind==1||l.kind==2?Color(240,255,112,100):l.kind==3?Color(230,255,220,105):Color(210,130,235,160));g.DrawLine(&flightPen,float(l.x)*sx,float(l.y)*sy,float(l.tx)*sx,float(l.ty)*sy);if(l.kind==1||l.kind==2){g.DrawRectangle(&flightPen,float(l.tx)*sx-4,float(l.ty)*sy-4,8.f,8.f);if(l.kind==2){g.DrawLine(&flightPen,float(l.tx)*sx-4,float(l.ty)*sy,float(l.tx)*sx+4,float(l.ty)*sy);}}else g.DrawEllipse(&flightPen,float(l.tx)*sx-3,float(l.ty)*sy-3,6.f,6.f);}
   Pen threatPen(Color(185,245,114,223),1.6f);threatPen.SetEndCap(LineCapArrowAnchor);
   for(const auto&t:threats){float x=t.x*sx,y=t.y*sy,tx=t.tx*sx,ty=t.ty*sy;g.DrawLine(&threatPen,x,y,tx,ty);g.DrawEllipse(&threatPen,tx-7,ty-7,14.f,14.f);}
   Pen cratePen(Color(245,255,205,82),2.f);
   for(const auto&c:crates){float x=c.x*sx,y=c.y*sy;g.DrawRectangle(&cratePen,x-10,y-9,20.f,18.f);std::wstring text=c.preview<0?L"随机箱":std::wstring(L"预设 · ")+crateName(c.preview);drawText(g,text,x-text.size()*6,y-29,12,Color(255,255,216,117));}
   for(int i=0;i<statusCount;++i)drawUnitStatus(g,statusMarkers[i],statusViews[i],spiderPhase);
   for(int i=0;i<labelCount;++i)drawLabel(g,labelViews[i],sx,sy,labelScale);
   for(const auto&b:passengerBubbles)drawPassengerBubble(g,b);
  };
  auto job=makeJob(map,std::move(draw));const auto clip=worldmap::current.view.physical();
  const int x=view.left(clip.x),y=view.top(clip.y);
  job.scroll={{x,y,view.left(clip.x+clip.w)-x,view.top(clip.y+clip.h)-y},
   double(view.x)*(viewportTransform.active?double(viewportTransform.physical.w)/viewportTransform.logical.w:1.),
   double(view.y)*(viewportTransform.active?double(viewportTransform.physical.h)/viewportTransform.logical.h:1.)};
  if(worldmap::submit(std::move(job))){
   drawn.cameraX=snap.cameraX;drawn.cameraY=snap.cameraY;drawnCoverage=drawCoverage;drawnSpecial=specialDrawing.frame;drawnSpecialIds=specialDrawing.frame?specialDrawing.frame->identities:std::vector<specialoverlay::Identity>{};worldmap::submittedModels=drawnSpecialIds;drawnLabelScale=labelScalePercent;
   drawn.threatCount=snap.threatCount;drawn.crateCount=snap.crateCount;memcpy(drawn.threats,snap.threats,sizeof(Threat)*snap.threatCount);memcpy(drawn.crates,snap.crates,sizeof(CrateMark)*snap.crateCount);
   drawnCount=labelCount;memcpy(drawnViews,labelViews,sizeof(visual::LabelView)*labelCount);
   drawnEnemyCount=enemyCount;drawnEnemyWidth=enemyFrame.width;drawnEnemyHeight=enemyFrame.height;memcpy(drawnEnemyViews,enemyViews,sizeof(visual::LabelView)*enemyCount);memcpy(drawnEnemies,enemyFrame.items,sizeof(external::enemies::Marker)*enemyCount);
   drawnStatusCount=statusCount;drawnStatusWidth=statusFrame.width;drawnStatusHeight=statusFrame.height;memcpy(drawnStatusViews,statusViews,sizeof(visual::LabelView)*statusCount);memcpy(drawnStatuses,statusFrame.items,sizeof(external::status::Marker)*statusCount);
   drawnSpiderPhase=spiderPhase;drawnPassengers=passengerBubbles;drawnAirLines=airLines;
  }
 }
 if(submitOther){
  std::array<external::sidebar::Frame,4> shapes;
  for(int i=0;i<4;++i)if(idleTabs&(1u<<i))shapes[i]=sidebarShapes.frames[i];
  auto draw=[=,shapes=std::move(shapes),used=snap.used,capacity=snap.capacity,toast=toast](Graphics&g) mutable {
   for(const auto&b:opaquePanels)g.SetClip(RectF(float(b.left),float(b.top),float(b.right-b.left),float(b.bottom-b.top)),CombineModeExclude);
   if(idleTabs&&tabPhase){auto state=g.Save();g.SetInterpolationMode(InterpolationModeNearestNeighbor);g.SetPixelOffsetMode(PixelOffsetModeHalf);
    for(int i=0;i<4;++i)if(idleTabs&(1u<<i)){auto&f=shapes[i];Bitmap shape(f.width,f.height,f.width*4,PixelFormat32bppPARGB,reinterpret_cast<BYTE*>(f.pixels.data()));g.DrawImage(&shape,RectF(f.x*sx,f.y*sy,f.width*sx,f.height*sy));}g.Restore(state);
   }
   for(const auto&b:nativeBadges){SolidBrush tag(Color(230,97,67,14));g.FillRectangle(&tag,b.x*sx,b.y*sy,b.w*sx,b.h*sy);
    std::wstring numbers;int count=0;for(int i=0;i<construction::Capacity;++i)if(b.positions&(1u<<i)){++count;numbers+=std::to_wstring(i+1)+L" ";}
    if(count>construction::VisibleCapacity)numbers=L"×"+std::to_wstring(count);
    drawText(g,numbers,b.x*sx+2,b.y*sy,std::max(8.f,10.f*sy),Color(255,255,239,158));}
   auto mapState=g.Save();if(viewportTransform.active)g.SetClip(RectF(float(mapClip.x),float(mapClip.y),float(mapClip.w),float(mapClip.h)),CombineModeIntersect);
   childdisplay::draw(g,childDrawing);g.Restore(mapState);
   formationhost::draw(g,formationDrawing);moordershost::draw(g,moDrawing);placementdrawing::draw(g,placementDrawing);
   float y=top;
   if(summary){std::wstring text=L"载员 "+std::to_wstring(used)+L" / "+std::to_wstring(capacity)+L" · 剩余 "+std::to_wstring(std::max(0,capacity-used));SolidBrush bg(Color(150,13,21,31));g.FillRectangle(&bg,panelX,y,panelW,26.f);drawText(g,text,panelX+10,y+4,13,Color::White);y+=30;}
   if(hasToast){SolidBrush bg(Color(155,13,21,31));g.FillRectangle(&bg,panelX,y,panelW,27.f);drawText(g,toast,panelX+10,y+4,12,Color(255,220,233,247));}
  };
  auto job=makeJob(other,std::move(draw));job.cameraBound=otherCameraBound;
  if(worldrender::submit(std::move(job))){
   drawn.transports=snap.transports;drawn.used=snap.used;drawn.capacity=snap.capacity;oldMargin=topMargin;revision=paintRevision;lastSummary=summary;lastToast=hasToast;oldToast=toast;
   drawnChildren=childDrawing;drawnFormation=formationDrawing;drawnPlacement=placementDrawing;drawnMo=moDrawing;drawnShapeRevision=sidebarShapes.revision;drawnBadges=nativeBadges;drawnIdleTabs=idleTabs;drawnTabPhase=tabPhase;drawnOtherCameraBound=otherCameraBound;otherToken=compositor.token;
  }
 }
 drawn.width=snap.width;drawn.height=snap.height;oldW=physicalW;oldH=physicalH;

}
#include "frame_clock.h"
// Resolve on the UI/control thread; drawing only reads the cached target.
static void syncInformationRate(bool force=false){
 HWND fallback=ui;
#ifdef RA2_UNIFIED
 if(suite::parent())fallback=suite::parent();
#endif
 if(infoAdaptive)informationMonitor.update(game,fallback,GetTickCount(),force);
 const int rate=informationFPS();static int lastRate=0;static bool lastAdaptive=false;
 clockState(displayFrameRequested(),rate);
 if(force||rate!=lastRate||infoAdaptive!=lastAdaptive){
  lastRate=rate;lastAdaptive=infoAdaptive;++paintRevision;
  if(rateEdit)EnableWindow(rateEdit,!infoAdaptive);
  if(auto status=GetDlgItem(ui,9161))setDisplayCaption(status,(L"当前："+std::to_wstring(rate)+L" Hz").c_str());
  publishSuiteDisplay();
 }
}
static WORD binding(const char*id){for(auto&b:swBindings)if(b.id==id)return b.key;return 0;}
static std::vector<std::string> visibleSuperIDs;
static std::string selectedSuperID(){
 int row=int(SendMessageW(swList,CB_GETCURSEL,0,0));
 return row>=0&&row<int(visibleSuperIDs.size())?visibleSuperIDs[row]:std::string{};
}
static void fillSW(){
 if(SendMessageW(swList,CB_GETDROPPEDSTATE,0,0))return;
 static std::wstring old;std::wstring hash;
 for(int i=0;i<snap.swCount;++i){auto&s=snap.supers[i];hash+=wide(s.id)+L"|"+std::to_wstring(s.ready)+L"|"+std::to_wstring(s.frames/15)+L"|"+keyText(binding(s.id))+L";";}
 if(hash==old)return;old=hash;
 std::string keep=selectedSuperID();ControlUpdate guard;
 SendMessageW(swList,CB_RESETCONTENT,0,0);visibleSuperIDs.clear();int chosen=0;
 for(int i=0;i<snap.swCount;++i){auto&s=snap.supers[i];std::wstring name=(const wchar_t*)s.name;
  std::wstring line=name+L"  "+(s.ready?L"就绪":std::to_wstring((s.frames+14)/15)+L" 游戏秒")+L"  ["+keyText(binding(s.id))+L"]";
  int row=int(SendMessageW(swList,CB_ADDSTRING,0,(LPARAM)line.c_str()));
  if(row<0)continue;visibleSuperIDs.push_back(s.id);if(keep==s.id)chosen=row;
 }
 if(!visibleSuperIDs.empty())SendMessageW(swList,CB_SETCURSEL,chosen,0);
 const auto selected=selectedSuperID();
 SendMessageW(swHotkey,HKM_SETHOTKEY,selected.empty()?0:binding(selected.c_str()),0);
}
static void fillTech(bool force=false){
 wchar_t text[160]{};GetWindowTextW(techSearch,text,160);std::wstring search=text;
 for(auto&c:search)c=towlower(c);
 static uint32_t revisionFilled=~0u;static std::wstring lastFilter;
 if(!force&&revisionFilled==catalogueRevision&&lastFilter==search)return;
 revisionFilled=catalogueRevision;lastFilter=search;
 int oldPos=int(SendMessageW(techList,LB_GETCURSEL,0,0));
 std::string selectedID=(oldPos>=0&&oldPos<int(techIndices.size()))?
   typecatalog::idOf(savedTypes.types[techIndices[oldPos]]):std::string();
 SendMessageW(techList,WM_SETREDRAW,FALSE,0);SendMessageW(techList,LB_RESETCONTENT,0,0);
 techIndices.clear();int chosen=-1;
 for(size_t i=0;i<savedTypes.types.size();++i){
  auto&t=savedTypes.types[i];
  std::wstring name=(const wchar_t*)t.name;
  std::wstring line=(techAllowed(t)?L"[开] ":L"[关] ")+name+L"  ["+wide(t.id)+L"]";
  if(t.kind>=0)line+=L"  $"+std::to_wstring(t.cost);
  std::wstring low=line;for(auto&c:low)c=towlower(c);
  if(!search.empty()&&low.find(search)==std::wstring::npos)continue;
  int pos=int(SendMessageW(techList,LB_ADDSTRING,0,(LPARAM)line.c_str()));
  if(pos>=0){techIndices.push_back(int(i));if(typecatalog::idOf(t)==selectedID)chosen=pos;}
 }
 if(chosen>=0)SendMessageW(techList,LB_SETCURSEL,chosen,0);
 SendMessageW(techList,WM_SETREDRAW,TRUE,0);InvalidateRect(techList,nullptr,TRUE);
}
static int liveTypeIndex(const assist::Type& t){
 if(snap.status!=1)return -1;
 for(int i=0;i<snap.typeCount&&i<MaxTypes;++i)
  if(snap.types[i].kind==t.kind&&typecatalog::idOf(snap.types[i])==typecatalog::idOf(t))return i;
 return -1;
}

static std::wstring submitDiagnostic(){
 static const wchar_t* reasons[]={L"无提交层错误",L"对局代次不匹配",L"不支持的会话类型",L"命令桥未就绪",L"聊天框占用",L"非游戏线程",L"队列已满或帧预算耗尽",L"构造参数被拒绝",L"构造失败",L"游戏计时回调不可用"};
 int e=snap.lastSubmitError;
 return std::wstring(e>=0&&e<10?reasons[e]:L"未知提交错误")+L"；会话="+std::to_wstring(snap.session)+
  L"，已入队="+std::to_wstring(snap.queueSent)+L"，全局未提交累计="+std::to_wstring(snap.commandRejected)+
  L"，满="+std::to_wstring(snap.queueFull)+L"，计时失败="+std::to_wstring(snap.queueTimingFailure);
}
static void result(){if(!shared)return;uint32_t a=shared->ack;if(a==ack)return;MemoryBarrier();ack=a;commandLatency=sentAt?DWORD(GetTickCount()-sentAt):0;int r=shared->result,n=shared->count,c=shared->command;
 if(!enabled||!readonly::commands(shared)){sentAt=0;inFlightMatch=0;inFlightRetries=0;inFlightIntent={};return;}
 if(userCommand(c)&&(r!=CommandAwaitingSample||!inFlightIntent.awaitingSample)){
  auto report=L"command-result command="+std::to_wstring(c)+L" result="+std::to_wstring(r)+L" count="+std::to_wstring(n)+L" ack="+std::to_wstring(a);
  if(c==AutoBoard)report+=L" loadUnits="+std::to_wstring(snap.loadUnits)+L" loadVehicles="+std::to_wstring(snap.loadVehicles)+
    L" loadWaiting="+std::to_wstring(snap.loadWaiting)+L" loadUnassigned="+std::to_wstring(snap.loadUnassigned);
  if(c==SmartUnload)report+=L" unloadPending="+std::to_wstring(snap.unloadPending)+L" unloadIssued="+std::to_wstring(snap.unloadIssued);
  critical(report);
 }
 else diag(L"ack command="+std::to_wstring(c)+L" result="+std::to_wstring(r)+L" count="+std::to_wstring(n)+L" ack="+std::to_wstring(a));
 if(r==CommandAwaitingSample){
  const DWORD now=GetTickCount();
  if(c==OpenTech){lastTechSampleWait=now;return;}
  if(c==SelectType&&commandQueue.has(SelectType))return;
  if(sentAt&&inFlightIntent.command==c&&inFlightIntent.pid==pid&&inFlightIntent.match==commandMatch()&&
     inFlightIntent.match==shared->requestMatch&&commandQueue.park(inFlightIntent,now,uint32_t(n))){
   if(!inFlightIntent.awaitingSample&&!commandsampling::panelMode(c)&&c!=ProduceReserved&&c!=ProduceDeferred&&c!=AirPathMove)
    notify(L"指令已收到，正在等待所需样本。");
   return;
  }
  if(commandsampling::panelMode(c)){notify(L"未能及时复核所选单位，本次状态切换已取消。");return;}
  if(c==ProduceReserved||c==ProduceDeferred){constructionResult(-7,0,uint32_t(shared->arg2),shared->requestToken);return;}
  if(c==AirPathMove){airPathResult(-7,0,uint32_t(shared->arg),shared->requestToken);return;}
  notify(L"当前样本不足，本次指令已取消。请重新执行。");return;
 }
 if(r==CommandSelectionChanged){notify(L"等待期间选区或单位命令已改变，请重新选择后执行。");return;}
 if(c==SetPanelDolphin){notify(r>0&&n>0?L"已配置 "+std::to_wstring(n)+L" 只海豚的穿刺模式。":L"穿刺状态未修改，请重新选择。");return;}
 if(c==SetPanelASW){notify(r>0&&n>0?L"已配置 "+std::to_wstring(n)+L" 艘驱逐舰的反潜模式。":L"反潜状态未修改，请重新选择。");return;}
 if(c==SetPanelStance){notify(r>0&&n>0?L"已配置 "+std::to_wstring(n)+L" 个所选单位的持续状态。":L"单位状态未修改：选区、单位类型或连接状态已改变。");return;}
 if(c==SetPanelMagnetron){
  notify(r>0&&n>0?L"已修改 "+std::to_wstring(n)+L" 个所选磁电单位的状态。":L"磁电状态未修改：选区、单位类型或连接状态已改变。");return;
 }
 if(c==AttackOwnGround){
  std::wstring message=r==SelectionBatchStaged?L"攻击脚下批次已接收，将继续核对剩余单位。":r>0?(n?L"攻击脚下请求已入队："+std::to_wstring(n)+L" 个单位；开火仍遵循原生射程、冷却和弹药。":L"没有可下令的己方地面单位。"):
   L"攻击脚下未全部提交（已入队 "+std::to_wstring(n)+L" 个）："+(r==-41?L"所选单位仍处于 Sticky。":r==-40?L"当前会话不支持此指令。":r==-42?L"所选单位超过 8192 个。":L"指令过期、单位状态改变或事件提交失败，请重新执行。");
  setConsoleFeedback(GetDlgItem(ui,9176),message);setConsoleRuntimeError(GetDlgItem(ui,9176),r<0);notify(message);return;
 }
 if(c==PlaceCompletedBuilding){
  notify(r==2?(shared->placementPreview.active?L"已自动匹配当前栏的完成建筑：地基预览已开启，左键放置，右键或 Esc 取消。":L"已取消放置预览。"):r>0&&n==1?L"建筑放置事件已提交；是否落地以游戏结果为准。":L"预览未开启：请先退出原生建造／维修／出售／超武鼠标指针，确认当前建筑／防御栏有已完成产品。");
  updatePlacementEventUI();return;
 }
 if(c==OpenTech&&r==-45){if(shared&&shared->techParameterStatus<0)notify(L"参数拦截未能启用；请查看下方参数拦截状态与错误。其他工具占用的硬件断点不会被覆盖。");else notify(L"正在等待硬件断点安装或还原，完成后自动继续；请查看下方参数拦截状态。");return;}
 if(c==OpenTech&&r==-43){notify(L"暂不能切换科技模式：当前模式仍有依赖其权限的生产任务。请先完成并放置、或取消相应生产；清理后会继续切换。");return;}
 if(c==OpenTech&&r==-44){notify(L"科技规则数据尚未完成应用或恢复，请查看状态；原值恢复完成前不会切换实现。");return;}
 if(c==DestructPlayer){
  std::wstring message;
  if(r==2&&n==1)message=L"已触发单机 AI 所属方的原生自毁；完整销毁以游戏为准。";
  else if(r>0&&n==1)message=L"自毁请求已提交："+destructPendingTarget+L"。";
  else if(r==-42)message=std::wstring(L"自毁请求未入队：")+DestructForeignNotice;
  else if(r==-7)message=L"自毁请求未入队：请选择同一所属方的存活单位；空选、混合所属方或选取身份改变时不执行。";
  else if(r==-4)message=L"自毁请求未入队：对局已改变，请重新选择后执行。";
  else if(r==-8)message=L"自毁请求未入队：请先关闭游戏聊天输入框。";
  else if(r==-6)message=L"自毁请求未入队：事件队列已满或提交失败，请稍后重新点击。";
  else if(r==-12)message=L"自毁请求未入队：当前游戏版本不支持此事件入口。";
  else message=L"自毁请求未入队；请确认当前对局与所选所属方仍有效。";
  if(r==-10||r==-15){critical(L"Destruct command exception result="+std::to_wstring(r));logBridgeHealth(true);}
  if(r==-6)critical(L"Destruct submission failed: "+submitDiagnostic());
  setConsoleFeedback(GetDlgItem(ui,9186),message);setConsoleRuntimeError(GetDlgItem(ui,9186),r<0);notify(message);return;
 }
 if(c==SelectSuper&&shared->arg==-1){if(r>0)notify(L"已取消超级武器目标选择。");return;}
 if(c==AirPathMove){airPathResult(r,n,uint32_t(shared->arg),shared->requestToken);return;}
 if(c==AutoBoard&&r==AutoBoardStaged){notify(L"已保存本次装车选区，正在等待采样和分配。");return;}
 if(c==Repair&&r==RepairStaged){notify(L"已接收一键维修，将检查并安排符合条件的建筑。");return;}
 if(selectedmode::index(c)>=0&&r==SelectionBatchStaged){
  notify(std::wstring(selectedmode::label(selectedmode::index(c)))+L"批次已接收，将继续核对剩余单位。");return;
 }
 if(c==StickyGuard&&r==-40){notify(L"当前会话不支持 Sticky 指令。");return;}
 if(selectedmode::index(c)>=0&&r==-40){notify(L"当前会话不支持任务模式指令。");return;}
 if(selectedmode::index(c)>=0&&r==-41){notify(L"所选单位仍处于 Sticky，普通任务模式不能保证解除。");return;}
 if(c==ProduceReserved||c==ProduceDeferred){constructionResult(r,n,uint32_t(shared->arg2),shared->requestToken);return;}
 // A newer selection (e.g. a double-tap upgrade) supersedes this ACK.
 // Do not overwrite it with a retry of the older single-tap request.
 if(c==SelectType&&commandQueue.has(SelectType)){
  diag(L"selection ACK superseded by newer pending selection");return;
 }
 const bool sameTypes=!typeIndexedCommand(c,shared->arg)||shared->requestTypeHash==typeListHash(snap.types,snap.typeCount);
 if(c==SelectType&&sameTypes&&snap.status==1&&
    delivery::retrySelection(r,inFlightRetries,GetTickCount(),sentAt,
      inFlightMatch,snap.match,foregroundGame(),snap.chat)){
  if(queueCommand(c,shared->arg,shared->arg2,inFlightMatch,1,60,shared->requestToken,shared->requestTypeHash,&inFlightIntent)){
   diag(L"retry transient selection after same-match stale ACK");return;
  }
 }
 // Retry only after an explicit expired/no-game receipt, never on missing ACK.
 // A command already submitted to the game must never be replayed speculatively.
 if((c==RevealMap||c==AutoBoard||c==Produce)&&(r==-7||r==-3||
    (c==Produce&&r==-6)||(c==RevealMap&&r==-14))&&inFlightRetries<(r==-14?20:c==Produce?6:2)&&
    sameTypes&&snap.status==1&&inFlightMatch==snap.match&&game&&pid){
  if(queueCommand(c,shared->arg,shared->arg2,inFlightMatch,inFlightRetries+1,r==-14?300:c==Produce?50:100,
                  shared->requestToken,shared->requestTypeHash,&inFlightIntent)){
   notify(L"游戏暂未接收指令，已安排有限重试，无需重复按键。");return;
  }
 }
 if(c==RevealMap&&r<0&&extra.mapStrategy==3){autoRevealMatch=0;autoRevealRetry=GetTickCount()+2000;}
 if(c==RevealMap&&r==-22){notify(L"全图 CRC 原值镜像尚未就绪，本次未揭示；请查看实验功能状态。若本局已揭示，请在新对局揭示前开启。");return;}
 if(r==-10||r==-15){critical(L"command exception result="+std::to_wstring(r)+L" command="+std::to_wstring(c));logBridgeHealth(true);}
 if(r<0){const wchar_t*s=r==-10?L"游戏操作发生异常，已暂停发送指令；请重启游戏。详情见 logs/Runtime.log。":r==-15?L"无法确认本次装车条件，操作未执行；其他功能仍可用。详情见 logs/Runtime.log。":r==-3?L"当前没有可操作的对局。":r==-5?L"超级武器尚未就绪或当前不可用。":r==-6?L"指令未能提交，详细原因已记录到日志。":r==-7?L"指令已过期或对局已改变，本次未执行。":r==-8?L"请先关闭游戏聊天输入框。":r==-9?L"缺少可用的匹配工厂 / 供电，或已达建造上限。":r==-11?L"此游戏版本暂不支持科技生产，功能未启用。":r==-12?L"此游戏版本暂不支持该操作。":r==-22?L"喝彩或嘲讽尚在冷却，请稍后再试。":r==-23?L"本局已关闭嘲讽；快捷键不能更改其他玩家的接收设置。":r==-21?L"地图揭示未获允许或绘制方式冲突，本次未执行。":r==-20?L"当前版本不支持此操作。":r==-13?L"此操作仅支持单机。":r==-14?L"地图尚未完成初始化，稍后重试。":L"所选目标已失效，请刷新后重试。";if(r==-6)critical(L"command submission failed: "+submitDiagnostic());notify(s);return;}
 if(c==Repair)notify(n?L"已安排维修 "+std::to_wstring(n)+L" 座受损建筑。":L"没有需要维修的己方建筑。");
 else if(c==RevealMap){autoRevealDone=inFlightMatch;notify(L"已执行当前对局的地图揭示。");}
 else if(c==Cheer)notify(L"喝彩已提交。");
 else if(c==Taunt)notify(L"嘲讽已交给原生发送命令。");
 else if(c==ClearBeacons)notify(L"已清理己方信标。");
 else if(c==OpenTech){techAcknowledgedHash=shared->requestTypeHash;techEnabled=shared->arg!=0;notify(!techEnabled?L"科技生产已关闭。":shared->arg2==buildingmodes::TechParameters?L"实验性参数拦截已启用，请使用游戏原生建造栏；本模式不改游戏指令或规则。":shared->arg2==buildingmodes::TechData?L"高危：规则数据模式已启用，请使用游戏原生建造栏；规则影响所有玩家和 AI。":L"科技生产已启用，允许 "+std::to_wstring(n)+L" 项。请从本面板选择单位生产。");}
 else if(c==SwitchPlayer||c==RestorePlayer){pointerMatches.clear();commandQueue.clear();notify(c==RestorePlayer?L"已恢复原操控方。":L"已切换操控方；自动功能将按新操控方重新启动。");}
 else if(c==CancelTechProduction)notify(L"已请求取消生产。");
 else if(c==Produce)notify(L"生产请求已提交；是否接受以游戏生产队列为准。");
 else if(c==SelectSuper||c==SelectIron||c==SelectChrono)notify(r==2?L"超级武器事件已入队；实际执行以游戏为准。":L"已选择超级武器，请在地图上选择目标。");
 else if(c==SmartUnload)notify(n?L"已安排卸载 "+std::to_wstring(n)+L" 辆载具。":L"没有可卸载的已选载具。");
 else if(c==StickyGuard)notify(eventdelivery::isMultiplayer(snap.session)?L"Sticky 同步请求已入队："+std::to_wstring(n)+L" 个单位；联机退出尚未实现。":L"已切换 Sticky 驻守："+std::to_wstring(n)+L" 个单位；手动下令解除。");
 else if(selectedmode::index(c)>=0)notify(n?std::wstring(selectedmode::label(selectedmode::index(c)))+L"请求已入队："+std::to_wstring(n)+L" 个单位；实际执行以游戏为准。":L"没有可下令的己方地面单位。");
 else if(c==CancelAdvanced)notify(L"已取消所选单位的自动任务。");
 else if(c==AutoBoard){if(!snap.loadUnits)notify(L"请先框选要装车的步兵或载具。");else if(!snap.loadVehicles)notify(L"所选或附近没有可用的己方运输车辆。");else notify(L"登车指令已提交 "+std::to_wstring(n)+L" 个，等待会合或登车 "+std::to_wstring(snap.loadWaiting)+L" 个，未分配 "+std::to_wstring(snap.loadUnassigned)+L" 个。"+(r==2?L"已自动排队，无需重复按键。":L""));}
 else notify(n?L"已选择 / 定位 "+std::to_wstring(n)+L" 个单位。":L"没有符合条件的己方单位。");
}
static void serviceCommandQueue(DWORD now){
 if(!shared||!enabled)return;
 bool revealQueued=commandQueue.has(RevealMap);
 std::vector<delivery::Item> expiredJobs;
 const uint32_t activeMatch=commandMatch();
 for(int i=0;i<commandQueue.size;++i){
  const auto&it=commandQueue.slots[i];
  if((it.command==ProduceReserved||it.command==ProduceDeferred||it.command==AirPathMove)&&
     delivery::expired(it,now,pid,activeMatch,activeMatch!=0))expiredJobs.push_back(it);
 }
 const int expired=commandQueue.expire(now,pid,activeMatch,activeMatch!=0);
 for(const auto&it:expiredJobs){
  if(it.command==AirPathMove)airPathResult(-4,0,uint32_t(it.arg),it.token);
  else constructionResult(-13,0,uint32_t(it.arg2),it.token);
 }
 if(revealQueued&&!commandQueue.has(RevealMap)&&extra.mapStrategy==3&&autoRevealDone!=commandMatch()&&
    (shared->request==shared->ack||shared->command!=RevealMap))autoRevealMatch=0;
 if(expired){diag(L"discarded stale queued commands="+std::to_wstring(expired));notify(L"等待的命令已过期或对局改变，已取消，避免误操作。");}
 delivery::Item queued{};int index=0;
 const bool panelReady=!hasSelection&&shared->selectRequest==shared->selectAck&&shared->pointer.request==shared->pointer.ack;
 if(commandQueue.peek(now,pid,activeMatch,activeMatch!=0,queued,&index,panelReady)&&commandFocus()&&
    delivery::bridgeReady(incoming.status,commandFresh(now),incoming.chat,shared->request==ack&&shared->ack==ack)){
  commandQueue.discard(index);
  if(typeIndexedCommand(queued.command,queued.arg)&&queued.typeHash!=typeListHash(snap.types,snap.typeCount)){
   if(queued.command==ProduceReserved||queued.command==ProduceDeferred)constructionResult(-13,0,uint32_t(queued.arg2),queued.token);
   else notify(L"单位清单已改变，旧的待处理指令已取消。");
  }
  else send(queued.command,queued.arg,queued.arg2,queued.retries,true,queued.token,&queued);
 }
 static DWORD waitLoggedAt=0;
 if(commandQueue.size&&DWORD(now-waitLoggedAt)>=2000){waitLoggedAt=now;logCommandWait();}
 if(DWORD(now-lastTechSampleWait)>=delivery::SampleRetryMs&&commandFresh(now)&&
    shared->request==ack&&shared->ack==ack&&(snap.techOpen!=(techMode?techImplementation+1:0)||(techMode&&techAcknowledgedHash!=typeListHash(snap.types,snap.typeCount)))&&!snap.techError)send(OpenTech,techMode);
}
static void publishSuiteDisplay(){
 if(!ready)return;
 external::presentation::Profile profile;profile.motion=renderHighRefresh;profile.gpu=renderVulkanEnabled;profile.material=effectiveRenderInterpolation();profile.detail=effectiveRenderDetail();profile.precision=effectiveRenderPrecision();profile.palette=effectiveRenderPalette();profile.scale=effectiveRenderScale();
 profile.revealUnits=0; // Use the existing enemy markers; model reveal remains suspended.
 profile.overlayShroudOpacity=uint8_t(shroudpolicy::overlayOpacity(extra.mapStrategy));
 profile.particles=renderParticleEffects;profile.lasers=renderLaserEffects;profile.voxelLighting=renderVoxelLighting;profile.spriteLighting=renderSpriteLighting;external::presentation::settings().publish(profile);
#ifdef RA2_UNIFIED
 suite::DisplayState state;
 state.values={extra.scrollRefreshMode,int(extra.enemyMarkers),int(SendMessageW(check[1],BM_GETCHECK,0,0)==BST_CHECKED),int(SendMessageW(check[0],BM_GETCHECK,0,0)==BST_CHECKED),int(SendMessageW(check[3],BM_GETCHECK,0,0)==BST_CHECKED),int(extra.frozen),int(extra.parasiteMarker),int(extra.crateBuffMarkers),labelScalePercent,fps,shroudpolicy::uiIndex(extra.mapStrategy),int(extra.passengerBubbles),int(extra.dangerPassengers),int(infoAdaptive)};
 for(int i=suite::RenderUpgrade;i<suite::DisplayOptionCount;++i){auto control=GetDlgItem(ui,suite::displaySpecs[i].id);if(!control)continue;const auto type=suite::displaySpecs[i].control;
  if(type==suite::DisplayControl::Check)state.values[i]=SendMessageW(control,BM_GETCHECK,0,0)==BST_CHECKED;
  else if(type==suite::DisplayControl::Choice)state.values[i]=int(SendMessageW(control,CB_GETCURSEL,0,0));
  else if(type==suite::DisplayControl::Hotkey)state.values[i]=int(SendMessageW(control,HKM_GETHOTKEY,0,0));
  else{BOOL ok=FALSE;state.values[i]=int(GetDlgItemInt(ui,suite::displaySpecs[i].id,&ok,FALSE));}
 }
 wchar_t renderText[1024]{};GetDlgItemTextW(ui,9303,renderText,1024);state.renderStatus=renderText;
 state.infoRate=informationFPS();
 state.assistEnabled=enabled;state.refreshStatus=shared?shared->scrollRefreshStatus:0;
 state.rateMilli=shared?int(shared->scrollRefreshRateMilli):0;state.gapUs=shared?int(shared->scrollRefreshMaxGapUs):0;
 suite::publishDisplaySettings(state);
#endif
}
static void updateControlModeStatus(DWORD now){
 const int status=shared?shared->playerControlStatus:0;const bool fresh=shared&&commandFresh(now);
 std::wstring label=extra.controlImplementation==0?L"硬件控制（不改指令）：":extra.controlImplementation==1?L"高危 · 原生控制判定 Hook：":L"高危 · Master 基本指令修改：";
 const wchar_t* hardwareError=status==-11?L"原生入口不兼容":status==-12?L"没有空闲断点，请关闭一项科技参数功能后重试":status==-13?L"Windows 线程操作或恢复失败":status==-14?L"断点已被其他工具改变":status==-15?L"线程归属不匹配":status==-16?L"旧控制或所属方补丁尚未还原":L"应用或还原未完成，请检查日志";
 label+=status<0?hardwareError:!fresh?(extra.controlAll?L"等待对局及连接就绪":L"关闭"):
  !extra.controlAll?(status?L"等待还原":L"关闭"):status==int(extra.controlRequest())?(extra.parameterControlRequested()?L"已启用，原指令及归属保留":extra.masterControlRequested()?L"三处指令已修改，联机效果未验证":L"已启用，联机效果未验证"):L"等待切换完成";
 if(fresh)label+=L" · 当前玩家 "+std::to_wstring(shared->playerCurrent+1);
 SetWindowTextW(GetDlgItem(ui,865),label.c_str());
}
static void updateModeStatus(DWORD now){
 readtrace::Scope readSite(externalReader.readFallback,readtrace::Site::ModeStatus);
 int phase=!enabled?1:!game?2:snap.status<0?3:(snap.status!=1||(shared&&commandMatch()&&snap.commandStatus!=1))?4:0;
 static int oldPhase=-1;static DWORD last; if(phase==oldPhase&&DWORD(now-last)<200)return;oldPhase=phase;last=now;publishSuiteDisplay();updateControlModeStatus(now);
 {const auto text=hardwareBudgetStatus();
  setDisplayCaption(GetDlgItem(ui,9473),text.c_str());}
 auto riskText=[&](bool wanted,int state)->std::wstring{if(state==-2)return L"启用或关闭失败，请查看日志";if(state==-1)return L"不支持此游戏版本";if(!wanted)return state==1?L"等待恢复":L"关闭";return phase?L"等待游戏就绪":state==1?L"已启用（实验性）":L"等待生效";};
 std::wstring enhancement=L"高危 · 科技加强：";
 if(shared&&shared->techEnhanceStatus<0)enhancement+=shared->techEnhanceCount?L"仍有未还原字段（"+std::to_wstring(shared->techEnhanceCount)+L" 项），请查看日志":L"字段不兼容或已被修改，请查看日志";
 else if(extra.techEnhanceImplementation==0&&((techImplementation==buildingmodes::TechParameters&&techMode)||snap.techOpen==5))enhancement+=L"由原生面板参数拦截模式暂停；退出后恢复独立开关设置";
 else if((techImplementation==buildingmodes::TechData&&techMode)||snap.techOpen==4)enhancement+=L"由原生面板规则数据模式协调；退出并还原后恢复独立开关设置";
 else if(!extra.techEnhance)enhancement+=L"关闭";
 else if(!shared||phase)enhancement+=L"等待游戏就绪";
 else if(shared->techEnhanceStatus==1)enhancement+=L"已启用（"+std::to_wstring(shared->techEnhanceCount)+L" 项）";
 else enhancement+=L"等待生效";
 setDisplayCaption(GetDlgItem(ui,9098),enhancement.c_str());
 {const int p=shared?shared->techEnhanceParameterStatus:0;const wchar_t*label=p==1?L"已安装":p==2?L"等待安装／恢复":p==-1?L"原生入口不兼容":p==-2?L"没有空闲硬件断点":p==-3?L"Windows 线程操作失败":p==-4?L"断点已被其他工具改变":p==-5?L"线程归属不匹配":p==-6?L"与当前科技模式不兼容":p==-7?L"当前生产未完成，等待安全切换":p==-8?L"Ares 已替换原生比较流程，请选择规则模式":L"关闭";
  std::wstring text=std::wstring(L"科技加强参数拦截：")+label;
  if(shared){text+=L" · 占用 "+std::to_wstring(shared->techEnhanceParameterSlots)+L" 槽 · 命中 "+std::to_wstring(shared->techEnhanceParameterExceptions)+L" 次";if(p<0)text+=L" · 错误 "+std::to_wstring(shared->techEnhanceParameterError);}
  if(shared&&extra.techProductionCompatibility)text+=L" · 额外许可放行 "+std::to_wstring(shared->techProductionEnhancePasses)+L" 次";
  setDisplayCaption(GetDlgItem(ui,9471),text.c_str());setConsoleRuntimeError(GetDlgItem(ui,9471),p<0);
 }

 {const int s=shared?shared->mapVisibilityStatus:0;
  std::wstring text=L"硬件黑幕显示：";
  text+=s==-6?L"请先关闭其他地图显示／揭示模式":s==-1?L"原生显示入口不兼容":s==-2?L"没有空闲硬件断点":s<0?L"断点配置或还原失败":!extra.mapVisibility?(s?L"等待释放槽位":L"关闭"):s==1?L"已启用 · 1 槽":L"等待游戏就绪";
  if(shared&&extra.mapVisibility)text+=L" · 命中 "+std::to_wstring(shared->mapVisibilityExceptions)+L" 次";
  setDisplayCaption(GetDlgItem(ui,9493),text.c_str());setConsoleRuntimeError(GetDlgItem(ui,9493),s<0);
 }
 {const int s=shared?shared->superweaponGrantStatus:0;
  std::wstring text=L"持续授予超武：";
  text+=!extra.superweaponGrant?L"关闭（已有授予保留本局）":s==-1?L"原生函数不兼容":s==-2?L"超武／玩家身份不匹配":s==-3?L"原生授予结果异常":phase||s!=1?L"等待游戏就绪":L"已启用";
  if(extra.superweaponGrant&&s==1&&shared)text+=L" · "+std::to_wstring(shared->superweaponGrantCount)+L" 项 · 游戏帧 "+std::to_wstring(shared->superweaponGrantFrame);
  setDisplayCaption(GetDlgItem(ui,9491),text.c_str());setConsoleRuntimeError(GetDlgItem(ui,9491),extra.superweaponGrant&&s<0);
 }
 {const int s=shared?shared->singlePlayerFPSStatus:0;std::wstring text=L"单机游戏 FPS：";
  text+=!extra.singlePlayerFPS?L"原版速度":s==-6?L"联机不生效":s==-1?L"原生限速入口不兼容":s==-2?L"没有空闲硬件断点":s<0?L"限速配置失败":s==1?L"目标 "+std::to_wstring(extra.singlePlayerFPS)+L" FPS":L"等待单机游戏就绪";
  setDisplayCaption(GetDlgItem(ui,9495),text.c_str());setConsoleRuntimeError(GetDlgItem(ui,9495),s<0&&s!=-6);
 }
 {const bool live=shared&&!phase&&commandFresh(now);const uint32_t active=live?shared->minerDefenseActive:0;
  const auto&participants=featureTypes.filters[featuretypes::SpiderDefense];
  std::wstring text=L"点杀蜘蛛：";
  text+=!extra.minerDefenseEnabled?(active?L"正在恢复工作":L"关闭"):active?L"正在处理 "+std::to_wstring(active)+L" 个单位":participants.custom&&!participants.count?L"清单为空，未选择参与单位":!live?L"等待对局与连接就绪":L"监视中";
  if(live&&(extra.minerDefenseEnabled||active))text+=L" · 已下达点杀 "+std::to_wstring(shared->minerDefenseAttacks)+L" 次 / 已下达恢复 "+std::to_wstring(shared->minerDefenseResumes)+L" 次";
  setDisplayCaption(GetDlgItem(ui,9498),text.c_str());
 }
 {const bool live=shared&&!phase&&commandFresh(now);const bool overflow=live&&shared->missileManualOverflow;
  std::wstring text=L"防空火控：";
  text+=!extra.missileDefense?(live&&shared->missileHeld?L"正在结束旧火控":L"关闭"):!live?L"等待对局与连接就绪":overflow?L"已暂停，手动优先记录已满。手动任务完成后可关闭再开启火控。":L"监视中";
  if(live&&extra.missileDefense&&!overflow)text+=L" · 参与单位 "+std::to_wstring(shared->missileSources)+L" / 空中目标 "+std::to_wstring(shared->missileTargets);
  setDisplayCaption(GetDlgItem(ui,9499),text.c_str());setConsoleRuntimeError(GetDlgItem(ui,9499),extra.missileDefense&&overflow);
 }
 updatePlacementEventUI();
 std::wstring riskStatus=extra.placementImplementation==buildingmodes::PlacementEvent?
  std::wstring(L"原生事件放置：")+(!buildAnywhereMode?L"关闭":phase?L"等待游戏就绪":snap.placementStatus==2?L"已就绪；自动匹配当前建筑／防御栏，按配置键预览，左键放置":snap.placementStatus<0?L"旧补丁未能还原或版本不兼容，未启用":L"等待旧补丁还原并启用"):
  L"高危 · 随处建造："+riskText(buildAnywhereMode,snap.placementStatus);
 std::wstring airStatus=L"飞机路径点：";airStatus+=!extra.nativeAirWaypoints?L"关闭":phase?L"等待游戏就绪":snap.nativeAirStatus==2?L"原生规划事件 · 按游戏路径点键":snap.nativeAirStatus<0?L"等待旧补丁恢复或版本不支持":L"等待原生事件入口";
 setDisplayCaption(GetDlgItem(ui,866),airStatus.c_str());
 {const bool live=shared&&!phase&&commandFresh(now);const int state=live?shared->inputUnlockStatus:3;
  std::wstring text=L"保持操作权限：";text+=!extra.keepInputUnlocked?L"关闭":!live||state==3?L"等待游戏命令就绪":state<0?L"未能解除输入锁，请查看游戏版本与连接":L"已启用";
  if(live&&extra.keepInputUnlocked)text+=L" · 已解除 "+std::to_wstring(shared->inputUnlockCount)+L" 次输入锁";
  if(live&&extra.keepInputUnlocked)text+=shared->triggerInputStatus==1?L" · 重复锁定拦截已就绪":L" · 重复锁定拦截未就绪";
  setDisplayCaption(GetDlgItem(ui,9537),text.c_str());setConsoleRuntimeError(GetDlgItem(ui,9537),extra.keepInputUnlocked&&live&&state<0);
  std::wstring camera=L"触发视角保护：";camera+=!extra.blockTriggerCamera?L"关闭":!live?L"等待游戏":shared->triggerInputStatus==1?L"已就绪":shared->triggerInputStatus<0?L"未就绪（槽位、入口或线程不可用）":L"等待安装";
  if(live&&extra.blockTriggerCamera)camera+=L" · 已拦截 "+std::to_wstring(shared->triggerCameraBlocked)+L" 次";
  setDisplayCaption(GetDlgItem(ui,9539),camera.c_str());
  std::wstring queue=L"操控私有队列：";queue+=!extra.privateOutMode?L"原实现":!live?L"等待游戏":privateout::statusText(shared->privateOutStatus);
  if(live)queue+=L" · 待发 "+std::to_wstring(shared->privateOutPending)+L" · 已接管 "+std::to_wstring(shared->privateOutAccepted)+L" · 已提交 "+std::to_wstring(shared->privateOutSent)+L" · 拒绝 "+std::to_wstring(shared->privateOutRejected)+L" · 取消 "+std::to_wstring(shared->privateOutCancelled);
  setDisplayCaption(GetDlgItem(ui,9751),queue.c_str());
  std::wstring sell=L"联机快捷键变卖：";sell+=!live?L"等待游戏":shared->sellDirectStatus<0?L"请求未发送（目标失效或发送条件不满足）":shared->sellDirectPending?L"等待发送时机":L"已就绪";
  if(live)sell+=L" · 已发 "+std::to_wstring(shared->sellDirectSent)+L" · 待发 "+std::to_wstring(shared->sellDirectPending)+L" · 拒绝 "+std::to_wstring(shared->sellDirectRejected);
  if(extra.privateOutMode)sell=L"联机快捷键变卖：使用上方操控私有队列的状态与计数";
  setDisplayCaption(GetDlgItem(ui,9540),playertest::SellAvailable?sell.c_str():L"快捷键变卖：暂不可用");}
 {std::wstring text=L"绑弹步兵自动上车：";text+=!extra.bombBoardEnabled?L"关闭":phase?L"等待对局":L"监视中";
  if(shared&&extra.bombBoardEnabled&&!phase)text+=L" · 发现 "+std::to_wstring(shared->bombBoardActive)+L" / 已下令 "+std::to_wstring(shared->bombBoardIssued)+L" / 待匹配 "+std::to_wstring(shared->bombBoardWaiting);
  setDisplayCaption(GetDlgItem(ui,9532),text.c_str());}
 {const uint32_t active=moorders::gestureEnabled(extra.moFeatures,extra.formationEnabled);const auto invalid=moorders::gestureInvalid(extra.moGestures,active),conflict=moorders::gestureConflicts(extra.moGestures,active);
  const wchar_t*names[]={L"模糊下令",L"区域目标分配",L"自定义巡逻圈",L"快速占位"};std::wstring text=invalid?L"无效按住键（请使用持续按住）：":conflict?L"重复配置，冲突项暂停接管：":L"按键配置：无冲突";
  uint32_t mask=invalid?invalid:conflict;for(int i=0;i<4;++i)if(mask&(1u<<i)){text+=names[i];text+=L" ";}setDisplayCaption(GetDlgItem(ui,9460),text.c_str());}
 {std::wstring text=L"手势下令：";const int state=shared?int32_t(shared->moOrderStatus):0;
  if(!shared||phase)text+=L"等待游戏命令就绪";
  else if(state==-16)text+=L"已停止后续下令；已提交的原生计划节点不会撤销";
  else if(state==-17)text+=L"已有原生计划路径或计划状态未确认，未接管本次巡逻";
  else if(state==-15)text+=L"原生计划入口未就绪，未开始巡逻";
  else if(state==-14)text+=L"手势配置冲突，未下达命令";
  else if(state==-7)text+=L"请求已过期，停止后续下令";
  else if(state==-4)text+=L"选择或目标不可用，未继续下令";
  else if(state<0)text+=L"已停止，请重新选择并操作";
  else if(!(extra.moFeatures&7u))text+=L"关闭";
  else if(state==1)text+=L"正在提交";
  else if(state==2)text+=L"指令提交完成";
  else if(state==3)text+=L"等待目标区域的统一样本";
  else text+=L"等待操作";
  if(shared&&(shared->moOrderAccepted||shared->moOrderRejected))text+=L" · 已提交 "+std::to_wstring(shared->moOrderAccepted)+L" / 已跳过 "+std::to_wstring(shared->moOrderRejected);
  setDisplayCaption(GetDlgItem(ui,9461),text.c_str());}
 setDisplayCaption(GetDlgItem(ui,807),riskStatus.c_str());
 std::wstring renderText=(extra.mapStrategy!=0)?L"高危 · 地图显示：":L"地图显示：";renderText+=extra.mapStrategy==3?(autoRevealDone&&autoRevealDone==commandMatch()?L"自动地图全开已执行":L"等待自动地图全开"):snap.renderRevealStatus==-2?L"启用或关闭失败，请查看日志":!extra.renderReveal?L"关闭":phase?L"等待游戏就绪":snap.renderRevealStatus==1?L"已启用":L"等待生效";
 setDisplayCaption(GetDlgItem(ui,809),renderText.c_str());
 {int c=shared?shared->smallMapClampStatus:0;const wchar_t*status=c==1?L"已安装单轴／双轴修正":c==2?L"当前地图无需修正":c==3?L"等待有效几何":c==-2?L"入口冲突或还原未完成":L"关闭";setDisplayCaption(GetDlgItem(ui,9464),(std::wstring(L"小图相机：")+status).c_str());}
 {const int s=shared?shared->nativePipStatus:0;const wchar_t*text=s==3?L"跟随单位":s==2?L"固定区域":s==1?L"等待战场绘制":s==-1?L"当前渲染布局不兼容":s==-2?L"离屏资源尚未就绪":s<0?L"异常已暂停":L"关闭";
  std::wstring status=std::wstring(L"原生画中画：")+text;if(shared&&s>1)status+=L" · 绘制 "+std::to_wstring(shared->nativePipMicros)+L" μs · 累计 "+std::to_wstring(shared->nativePipFrames)+L" 帧";setDisplayCaption(GetDlgItem(ui,uilayout::NativePipStatus),status.c_str());setConsoleRuntimeError(GetDlgItem(ui,uilayout::NativePipStatus),s<0);}
 {int s=shared?shared->sidebarStatus:0;const wchar_t*status=s==1?L"已全部隐藏":s==3?L"只保留雷达":s==2?L"等待绘制安全点":s==-1?L"不支持当前显示几何":s==-2?L"版本或 Hook 冲突":s==-3?L"原生布局切换失败":L"完整";setDisplayCaption(GetDlgItem(ui,9407),(std::wstring(L"侧边栏：")+status).c_str());}
 {int p=shared?shared->pauseViewStatus:0;const wchar_t*status=p==1?L"运行中":p==2?L"已暂停":p==3?L"等待前进一帧":p==-1?L"仅支持单机／战役":p==-2?L"版本或 Hook 冲突":p==-3?L"原生暂停调用失败":p==-4?L"跨过多帧，已暂停":L"关闭";
  std::wstring text=std::wstring(L"逐帧操作：")+status;setDisplayCaption(GetDlgItem(ui,9406),text.c_str());}
 {int z=shared?shared->viewZoomStatus:viewzoom::Waiting;std::wstring text=L"视角缩放：";
  if(!shared)text+=extra.viewZoomEnabled?L"等待连接":L"关闭";
  else switch(z){case viewzoom::Off:text+=L"100%";break;case viewzoom::Applied:text+=(viewzoom::caption(shared->viewZoomApplied)?std::wstring(viewzoom::caption(shared->viewZoomApplied)):std::to_wstring(shared->viewZoomApplied)+L"%")+L" · "+std::to_wstring(shared->viewZoomWidth)+L" × "+std::to_wstring(shared->viewZoomHeight);break;
   case viewzoom::Renderer:text+=L"需要带 Zoom 接口的 CnC-DDraw";break;case viewzoom::Native:text+=L"游戏版本不兼容，或游戏使用原生窗口模式";break;
   case viewzoom::Dimensions:text+=L"目标地图光栅超出范围（64–8192，最多 4000 万像素）";break;
   case viewzoom::ResizeFailed:text+=L"切换失败，已恢复上一次倍率";break;case viewzoom::RestoreFailed:text+=L"恢复失败，请重新启动游戏";break;
   case viewzoom::Fault:text+=L"原生切换异常，请重新启动游戏";break;
   case viewzoom::Presentation:text+=L"存在黑边或渲染器改变视窗大小；请用等比例普通窗口模式";break;
   default:text+=L"等待游戏前台就绪 / 松开鼠标";break;}
  setDisplayCaption(GetDlgItem(ui,9093),text.c_str());
 }
 if(shared&&shared->scrollRefreshStatus==1&&shared->scrollRefreshRateMilli){wchar_t label[160];swprintf(label,160,L"%s · 绘制调用 %.1f Hz（非屏幕 FPS） · 最长间隔 %.1f ms",extra.scrollRefreshMode==3?L"强制高刷":extra.scrollRefreshMode==2?L"全部（实验性）":L"鼠标＋拖屏（实验性）",shared->scrollRefreshRateMilli/1000.0,shared->scrollRefreshMaxGapUs/1000.0);setDisplayCaption(GetDlgItem(ui,888),label);}
 else setDisplayCaption(GetDlgItem(ui,888),!extra.scrollRefreshMode?L"高刷策略：仅鼠标（沿用鼠标页设置）":shared&&shared->scrollRefreshStatus<0?L"高刷策略：接口不兼容，保持原版画面刷新":shared&&shared->scrollRefreshStatus==1?(extra.scrollRefreshMode==3?L"高刷策略：强制高刷 · 实验性功能已启用":extra.scrollRefreshMode==2?L"高刷策略：全部 · 实验性功能已启用":L"高刷策略：鼠标＋拖屏 · 实验性功能已启用"):L"高刷策略：等待游戏前台就绪");
 const int lowDamage=shared?shared->lowDamageStatus:0;
 setConsoleTooltip(GetDlgItem(ui,9182),lowDamage<0?L"应用或还原未完成，请检查日志":!extra.lowDamageFilter?L"关闭":lowDamage==1?L"高危：原生索敌及工具自动命令":lowDamage==2?L"仅工具自动命令":L"等待就绪");
 setConsoleFeedback(GetDlgItem(ui,9184),lowDamage<0?L"低伤害过滤应用或还原未完成，请检查日志中的冲突。":L"");
 {
  const bool fresh=shared&&commandFresh(now);
  auto stateText=[&](bool requested,int state){return state<0?L"不可用或还原失败，请检查游戏版本或功能冲突":
   !fresh?(requested?L"等待对局及连接就绪":L"关闭"):state==2?L"正在处理待发事件并恢复":
   state==1?(requested?L"已启用（实验性）":L"正在关闭"):requested?L"等待适配启用":L"关闭";};
  std::wstring network=L"高危 · 事件所属方保留：";if(shared&&shared->networkHouseStatus<0)network+=stateText(extra.networkHouseRequested(),shared->networkHouseStatus);else if(extra.basicControlRequested()){network+=L"当前控制模式下不请求启用";if(shared&&shared->networkHouseStatus)network+=L"（旧状态待还原或检查）";}else network+=stateText(extra.networkHouseRequested(),shared?shared->networkHouseStatus:0);
  setDisplayCaption(GetDlgItem(ui,9188),network.c_str());
  std::wstring sell=L"高危 · 原生变卖鼠标指针：";
  if(fresh&&extra.nativeSellCursor&&eventdelivery::isMultiplayer(incoming.session)&&!networkHouseReady()&&shared->nativeSellCursorStatus==0)sell+=L"等待事件所属方保留已启用";
  else if(shared&&nativesell::failureText(shared->nativeSellCursorStatus))sell+=nativesell::failureText(shared->nativeSellCursorStatus);
  else sell+=stateText(extra.nativeSellCursor,shared?shared->nativeSellCursorStatus:0);
  setDisplayCaption(GetDlgItem(ui,9190),sell.c_str());
  std::wstring mega=L"高危 · 原生成功入口观察：";mega+=stateText(extra.nativeMegaGateway,shared?shared->nativeMegaGatewayStatus:0);
  setDisplayCaption(GetDlgItem(ui,9192),mega.c_str());
  std::wstring owner=L"高危 · 控制命令所属方：";
  if(shared&&shared->controlCommandOwnerStatus<0)owner+=stateText(extra.commandOwnerRequested(),shared->controlCommandOwnerStatus);
  else if(extra.basicControlRequested())owner+=L"当前控制模式下不请求启用";
  else if(extra.controlCommandOwner&&!extra.controlAll)owner+=L"等待开启跨玩家操控";
  else if(fresh&&extra.commandOwnerRequested()&&eventdelivery::isMultiplayer(incoming.session)&&!networkHouseReady())owner+=L"等待事件所属方保留已启用";
  else owner+=stateText(extra.commandOwnerRequested(),shared?shared->controlCommandOwnerStatus:0);
  setDisplayCaption(GetDlgItem(ui,9194),owner.c_str());
  const int cs=shared?shared->crcMapShadowStatus:0;std::wstring crc=L"高危 · 全图 CRC 原值镜像：";
  if(cs==-4||cs==-3)crc+=L"原值不可信，请在新对局揭示前开启";
  else if(cs==-5)crc+=L"仅支持联机的自动地图全开";
  else if(cs==-6)crc+=L"暂不支持Ares/Phobos扩展";
  else if(cs<0)crc+=L"站点不兼容或恢复冲突";
  else if(!fresh)crc+=extra.crcMapShadow?L"等待新对局及连接":L"关闭";
  else if(cs==1){crc+=extra.crcMapShadow?L"实验已启用":L"正在关闭";crc+=L" · 跟踪"+std::to_wstring(shared->crcMapShadowTracked)+L"方 · 替代"+std::to_wstring(shared->crcMapShadowSubstitutions)+L"次";}
  else crc+=extra.crcMapShadow?L"等待适配":L"关闭";
  setDisplayCaption(GetDlgItem(ui,9197),crc.c_str());
 }
 setDisplayCaption(GetDlgItem(ui,813),(L"步兵强制进入建筑（暂不可用）："+(extra.c4Test&&snap.c4TestStatus==1&&!phase&&infantryEntryResultMatch==commandMatch()&&!infantryEntryResult.empty()?infantryEntryResult:riskText(extra.c4Test,snap.c4TestStatus))).c_str());
 std::wstring progress=snap.techError==-44?L"高危 · 科技规则数据尚未完成应用或恢复，不能视为已关闭；请查看日志。\n":snap.techError==-43?L"当前科技模式仍生效；请完成并放置或取消相应生产后等待切换。\n":
  snap.techOpen==5?L"实验性 · 原生面板参数拦截（不改指令／规则）：":snap.techOpen==4?L"高危 · 原生面板规则数据模式：":snap.techOpen>0?L"高危旧模式 · 生产进度：":techMode&&techImplementation==buildingmodes::TechParameters?L"等待参数拦截模式就绪：":techMode&&techImplementation==buildingmodes::TechData?L"高危 · 等待规则数据模式就绪：":L"生产进度：";
 if(shared&&(techImplementation==buildingmodes::TechParameters||snap.techOpen==5)){
  const int state=shared->techParameterStatus;const wchar_t*label=state==1?L"已安装":state==2?L"等待安装／恢复":state==-1?L"原生查询不兼容":state==-2?L"没有空闲硬件断点":state==-3?L"Windows 线程操作失败":state==-4?L"断点状态已被其他工具改变":state==-5?L"线程归属不匹配":L"关闭";
  progress+=std::wstring(L"\n参数拦截：")+label+L" · 命中 "+std::to_wstring(shared->techParameterExceptions)+L" 次";
  if(extra.techProductionCompatibility)progress+=L" · 额外许可放行 "+std::to_wstring(shared->techProductionFullPasses)+L" 次";
  if(state<0)progress+=L" · 错误 "+std::to_wstring(shared->techParameterError);progress+=L"\n";
 }
 worldframe::ViewportFrame productionViewport{};
 if(techMode&&commandFresh(now)&&externalReader.displayViewport(commandMatch(),productionViewport)&&
    productionViewport.productionProgress.valid(commandMatch(),productionViewport.world.house)){
  const wchar_t* names[]={L"建筑",L"防御",L"步兵",L"战车",L"舰船",L"飞机"};
  for(unsigned j=0;j<productionViewport.productionProgress.step.size();++j){
   const int step=productionViewport.productionProgress.step[j];
   progress+=names[j];progress+=L" ";
   if(step>=0)progress+=std::to_wstring(step*100/54)+L"%";
   else progress+=step==external::production::Progress::Idle?L"空闲":L"—";
   progress+=(j==1?L"\n":L"   ");
  }
 }else progress+=L"未启用 / 等待游戏";
 setDisplayCaption(GetDlgItem(ui,815),progress.c_str());
 const wchar_t*phaseText=phase==1?L"已暂停":phase==2?L"未连接":phase==3?L"暂不可用":commandMatch()?L"等待游戏恢复":L"正在读取对局";
 std::wstring nt=!phase&&snap.nativeHookStatus<0?L"战术暂不可用，相关功能已停用":L"";
 if(!phase&&commandQueue.size)nt+=L" | 待处理命令 "+std::to_wstring(commandQueue.size);
 if(!phase&&magnetronMode&&snap.magnetUnverified)nt+=L" · 磁电命令未确认 "+std::to_wstring(snap.magnetUnverified);
 if(snap.hookConflicts>0)nt+=L" · 检测到功能冲突，请查看日志";
 if(shared&&snap.lastSubmitError)nt+=L" · 部分指令未执行，请查看日志";
 setConsoleTooltip(hookChecks[0],L"移动任务 "+std::to_wstring(snap.advancedUnits));
 setConsoleTooltip(hookChecks[1],L"待处理乘员 "+std::to_wstring(snap.unloadPending));
 setConsoleTooltip(ejectCheck,L"逃生跟踪 "+std::to_wstring(snap.ejectWatched));
 setConsoleTooltip(magnetronCheck,L"磁电攻击 "+std::to_wstring(snap.magnetShots)+L" · 未确认 "+std::to_wstring(snap.magnetUnverified));
 static std::wstring oldNativeText;if(nt!=oldNativeText){oldNativeText=nt;setConsoleFeedback(nativeStatus,nt);}
 bool csRequested=(csMode&&hookAutoCS)||csHoldEnabled;
 std::wstring csText=L"自动 CS："+std::wstring(featureavailability::AutoCS?(csMode?(hookAutoCS?L"开":L"未允许"):L"关"):L"暂不可用")+L" · 按键 CS："+(csHoldEnabled?(LOBYTE(csHoldKey)?L"开":L"仅鼠标"):L"关");
 if(phase)csText+=L" · "+std::wstring(phaseText);else if(csRequested)csText+=snap.csHookStatus<0?L" · 暂不可用":snap.csHookStatus==1?L" · 已就绪":L" · 等待对局";
 setConsoleTooltip(csCheck,csText);setConsoleTooltip(csHoldEdit,csText);
 const std::wstring csError=!phase&&csRequested&&snap.csHookStatus<0?L"移动攻击暂不可用，请检查日志。":L"";
 static std::wstring oldCSText;if(csError!=oldCSText){oldCSText=csError;setConsoleFeedback(csStatus,csError);}
 std::wstring oreText=oreMode?L"排队 "+std::to_wstring(snap.oreQueued)+L" · 进场 "+std::to_wstring(snap.oreDocking):L"自动卸矿已关闭";
 if(oreMode){oreText+=L" · 完成卸矿 "+std::to_wstring(snap.oreDelivered)+
   L" · 未确认 "+std::to_wstring(snap.oreUnverified);}
 if(phase)oreText+=L" · "+std::wstring(phaseText);else if(snap.oreManual)oreText+=L" · 手动接管 "+std::to_wstring(snap.oreManual);
 static std::wstring oldOreText;if(oreText!=oldOreText){oldOreText=oreText;SetWindowTextW(oreStatus,oreText.c_str());}
 setConsoleRuntimeError(GetDlgItem(ui,9197),shared&&shared->crcMapShadowStatus<0);
 setConsoleRuntimeError(GetDlgItem(ui,9188),shared&&shared->networkHouseStatus<0);
 setConsoleRuntimeError(GetDlgItem(ui,865),shared&&shared->playerControlStatus<0);
 setConsoleRuntimeError(GetDlgItem(ui,815),snap.techError<0||(shared&&shared->techParameterStatus<0));
 setConsoleRuntimeError(GetDlgItem(ui,9194),shared&&shared->controlCommandOwnerStatus<0);
 setConsoleRuntimeError(GetDlgItem(ui,9184),shared&&shared->lowDamageStatus<0);
 setConsoleRuntimeError(GetDlgItem(ui,9190),shared&&shared->nativeSellCursorStatus<0);
 setConsoleRuntimeError(GetDlgItem(ui,9192),shared&&shared->nativeMegaGatewayStatus<0);
 setConsoleRuntimeError(GetDlgItem(ui,9098),shared&&shared->techEnhanceStatus<0);
 setConsoleRuntimeError(GetDlgItem(ui,9093),shared&&shared->viewZoomStatus<0);
 setConsoleRuntimeError(GetDlgItem(ui,9407),shared&&shared->sidebarStatus<0);
 setConsoleRuntimeError(GetDlgItem(ui,9406),shared&&shared->pauseViewStatus<0);
 setConsoleRuntimeError(GetDlgItem(ui,9464),shared&&shared->smallMapClampStatus<0);
 setConsoleRuntimeError(nativeStatus,snap.nativeHookStatus<0||snap.hookConflicts>0||(shared&&snap.lastSubmitError));
 setConsoleRuntimeError(csStatus,csRequested&&snap.csHookStatus<0);
 updateConsoleFoldErrors();
}
static void updatePlayerTestUI(bool force=false){
 if(!playertest::Available)return;
 const DWORD now=GetTickCount();
 const bool ready=enabled&&game&&pid&&shared&&commandFresh(now)&&!incoming.chat;
 const bool idle=ready&&shared->request==shared->ack&&shared->ack==ack&&!commandQueue.size;
 const bool cached=ready&&playerChoicesTick&&DWORD(now-playerChoicesTick)<500&&playerChoicesPid==pid&&playerChoicesMatch==commandMatch();
 EnableWindow(GetDlgItem(ui,862),idle&&cached&&playerChoiceCount>0);
 EnableWindow(GetDlgItem(ui,9185),idle&&extra.destructSelectedOwner);
 if(!ready){playerChoicesTick=0;return;}
 static DWORD last=0;if(!force&&DWORD(now-last)<200)return;last=now;
 playerChoicesTick=0;EnableWindow(GetDlgItem(ui,862),FALSE);
 PlayerTestInfo list[32]{};int count=0,current=-1,status=0;uint32_t epoch=0;
 long before=shared->seq;if(before&1)return;MemoryBarrier();count=shared->playerCount;
 if(count<0||count>32)return;memcpy(list,shared->players,size_t(count)*sizeof(list[0]));current=shared->playerCurrent;status=shared->playerControlStatus;epoch=shared->data.match;
 MemoryBarrier();if(before!=shared->seq)return;
 bool changed=count!=playerChoiceCount||current!=playerChoicesCurrent||pid!=playerChoicesPid||epoch!=playerChoicesMatch||memcmp(list,playerChoices,size_t(count)*sizeof(list[0]));
 if(changed){int old=int(SendDlgItemMessageW(ui,862,CB_GETCURSEL,0,0));
  PlayerTestInfo selected{};if(pid==playerChoicesPid&&epoch==playerChoicesMatch&&old>=0&&old<playerChoiceCount)selected=playerChoices[old];
  SendDlgItemMessageW(ui,862,CB_RESETCONTENT,0,0);int chosen=-1;
  for(int i=0;i<count;++i){list[i].name[20]=0;std::wstring label=L"所属方 #"+std::to_wstring(list[i].index)+L" · "+std::wstring((wchar_t*)list[i].name)+L" · "+(list[i].human?L"人类":L"AI")+(list[i].index==current?L" · 当前本方":L"");
   SendDlgItemMessageW(ui,862,CB_ADDSTRING,0,(LPARAM)label.c_str());if(list[i].pointer==selected.pointer&&list[i].id==selected.id&&list[i].index==selected.index)chosen=i;}
  memcpy(playerChoices,list,sizeof list);playerChoiceCount=count;playerChoicesMatch=epoch;SendDlgItemMessageW(ui,862,CB_SETCURSEL,chosen,0);
 }
 playerChoicesTick=now;playerChoicesPid=pid;playerChoicesCurrent=current;
 EnableWindow(GetDlgItem(ui,862),idle&&epoch==commandMatch()&&count>0);
}
#include "shift_click_host.h"
#include "offline_tool_host.h"
#include "child_cursor_host.h"
#include "command_cursor_host.h"
// Read-only pinning has no dependency on the game command queue. Retain the
// same key validation and single/double-press routing as normal shortcuts.
static void dispatchReadOnlyWatchKeys(const hotkeyroute::Group& group){
 for(int id:group.actions)if(id>=1730&&id<=1732)watchhost::pin(extra.watchKeys[id-1730]);
}
static bool readOnlyWatchHotkey(WPARAM id,LPARAM event){
 if(enabled)return false;
 if(desiredHotkeyMode()!=1||id<1730||id>1732)return true;
 const auto* group=hotkeyRegistry.find(int(id));
 WORD key=MAKEWORD(HIWORD(event),((LOWORD(event)&MOD_SHIFT)?HOTKEYF_SHIFT:0)|((LOWORD(event)&MOD_CONTROL)?HOTKEYF_CONTROL:0)|((LOWORD(event)&MOD_ALT)?HOTKEYF_ALT:0));
 if(!group||hotkeyroute::canonical(key)!=group->key)return true;
 hotkeyroute::Group selected;
 if(hotkeyRegistry.message(int(id),DWORD(GetMessageTime()),GetTickCount(),displayMatch(),selected))dispatchReadOnlyWatchKeys(selected);
 return true;
}
static void serviceReadOnlyWatchKeys(){
 bool active=desiredHotkeyMode()==1;uint32_t match=displayMatch();
 if(!active){hotkeyRegistry.cancel(GetTickCount());return;}
 uint8_t down[256]{};hotkeyRegistry.readKeys(down,[](unsigned key){return (GetAsyncKeyState(int(key))&0x8000)!=0;});
 // Registration synchronizes held keys. The registry also synchronizes its
 // first sample/epoch change without erasing a valid WM_HOTKEY already seen.
 hotkeyRegistry.sample(down,GetTickCount(),match,[](const hotkeyroute::Group& group){dispatchReadOnlyWatchKeys(group);});
 hotkeyroute::Group selected;
 while(hotkeyRegistry.expired(GetTickCount(),match,selected))dispatchReadOnlyWatchKeys(selected);
}
// A connection check must never turn the feature host off or replay a request.
static void requestGameReconnect(){
 const DWORD now=GetTickCount();enabled=true;
 if(shared&&incoming.status==-2){
  commandQueue.clear();hotkeyPending.clear();pointerMatches.clear();sentAt=0;inFlightMatch=0;
  resetConstruction();resetAirPath();releaseBridge();
 }
 ++automaticDiscoveryGeneration;lastFind=now-2000;lastProcessCheck=now-250;
 if(!shared){bridgeBlocked=false;bridgeAttempts=0;bridgeRetryAt=0;bridgeFailure.clear();}
 registerKeys(); // Also re-arm the physical-key fallback on an existing connection.
 if(shared&&!commandFresh(now))gameinput::repair(hook);
#ifdef RA2_UNIFIED
 suite::reportEnabled(2,true);
#endif
 critical(L"connection-retry requested hostEnabled=1 pid="+std::to_wstring(pid)+L" subscription="+std::to_wstring(hook)+L" existingMapping="+std::to_wstring(shared!=nullptr));
 if(shared&&incoming.status==-2)setStatus(L"游戏操作异常，指令功能仍暂停；连接检查不会重发未确认的指令。");
 else if(shared&&incoming.status==-1)setStatus(L"当前游戏版本不兼容；已保留连接和错误信息。");
 else setStatus(shared?L"已请求检查游戏连接。":L"正在检查游戏连接…");
}
// Allowlist/search edits never disrupt a healthy session. A new explicit live
// PID selection is a separate action and goes through the existing retirement.
static void serviceGameTargetPreference(){
 static uint64_t seenRevision=0,selectedCreation=0;static DWORD selectedPid=0;
 const uint64_t revision=external::targetselection::revision();if(revision==seenRevision)return;
 const auto policy=external::targetselection::current();seenRevision=policy.revision;
 if(policy.selectedPid==selectedPid&&policy.selectedCreation==selectedCreation)return;
 selectedPid=policy.selectedPid;selectedCreation=policy.selectedCreation;
 if(!selectedPid||!external::targetselection::preferredAlive(policy))return;
 if(pid!=selectedPid||!externalReader.alive()){
  if(pid||shared)detach(L"user-selected-process");
 }
 requestGameReconnect();
}
// Keep the producer lease alive without publishing tactical input or options.
static void maintainReadOnlyBridge(DWORD now){
 if(!shared)return;
 readonly::request(*shared,[]{MemoryBarrier();});
 shared->heartbeat=now;shared->foreground=0;shared->flags=0;shared->scanMs=8;
 shared->plannerTracking=shared->runtimeTracking=shared->cooperativeFrameWanted=0;
 shared->externalDisplay=1;shared->viewportHostCapabilities=nativeviewhost::capabilityRequest(shared);
 gameinput::setPointerContext(hook,commandMatch(),false);pointerMatches.clear();
 gameinput::setFastTactical(hook,false);gameinput::setFrameSampling(hook,true);
 if(DWORD(now-lastPulse)>=16)wakeGamePeriodic(16);
}
// Stop command work while preserving the shared read-only session and pins.
static void pauseAssistControls(){
 if(!secondaryDisplayRequested()){detach(L"host-paused");clockState(false,informationFPS());registerKeys();setStatus(L"已暂停。");return;}
 commandQueue.clear();sentAt=0;inFlightMatch=0;inFlightRetries=0;hotkeyPending.clear();pointerMatches.clear();
 resetConstruction();resetAirPath();resetPlacementEvent();
 resetPlanning();submittedPlan.clear();worldRevision=-1;plannerAck=0;hasSelection=false;selectionAck=0;
 cooperativeDelivered=cooperativeReceipt=0;retryCooperative=false;submittedCooperative.clear();acceptedCooperative.clear();processedCooperative.clear();cooperativeSourcePool={};
 if(!shared&&externalReader.canRead())ensureBridge();maintainReadOnlyBridge(GetTickCount());
 worldrender::invalidate();hideSidebarOverlay();overlayRecovery.suspend();hideWorldOverlay();hideAircraftButton();hideConstruction();
 minimap::hidePrimary();watchwindows::hidePrimary();clearPassengerDisplay();
 sampleExternal(GetTickCount());registerKeys();clockState(displayFrameRequested(),informationFPS());
 setStatus(L"战术控制已暂停，副屏信息继续显示。");
}
static bool serviceReadOnlyDisplays(DWORD now){
 // A quick off/on must wait for Runtime to cancel and retire the old work.
 if(enabled&&(!shared||(!shared->readOnly&&readonly::settled(*shared))))return false;
 if(enabled&&shared&&shared->readOnly&&readonly::settled(*shared))return false;
 if(!secondaryDisplayRequested()&&!enabled){if(shared)releaseBridge();return true;}
 if(!shared&&externalReader.canRead())ensureBridge();
 now=GetTickCount();maintainReadOnlyBridge(now);
 if(shared){
  {readtrace::Scope probe(externalReader.readFallback,readtrace::Site::BridgeSnapshot);readSnapshot();}
  {readtrace::Scope probe(externalReader.readFallback,readtrace::Site::CommandResult);result();}
  if(uninitializedBridgeTimedOut())releaseBridge();
 }
 sampleExternal(now);serviceReadOnlyWatchKeys();clockState(displayFrameRequested(),informationFPS());
 if(snap.renderStatus!=1){minimap::hide();watchwindows::hide();}
 return true;
}
static void tick(){
#if defined(RA2_UNIFIED) && defined(RA2_CONSOLE_WEBVIEW2)
 if(consoleClosePrepared)return;
#endif
 pipelineperf::setResourceProbe(diagEnabled?hostResourceProbe:nullptr);
 external::displayaudit::setStackProbe(diagEnabled?hostDependencyStack:nullptr);
 enum Stage {Total,Entry,Settings,Target,ReadOnly,Sampling,RuntimeSync,Commands,RuntimeCadence,AfterCommands,Display,Panels};
 static pipelineperf::Window timings(L"host-control",{L"total",L"entry",L"settings",L"target",L"read-only",L"world-sample",
  L"runtime-sync",L"command-services",L"runtime-cadence",L"after-commands",L"display-gates",L"panels"});
 enum DetailStage {DetailTotal,TargetPreference,Reap,BridgeHealth,DebugEntries,CameoPoll,VisibilityInput,Dependencies,RateSync,HideDisplays,ModeStatus,PlayerStatus,Keys,DisabledDetach};
 static pipelineperf::Window detail(L"host-control-detail",{L"total",L"target-preference",L"reap",L"bridge-health",L"debug-entries",
  L"cameo-poll",L"visibility-input",L"dependencies",L"rate-sync",L"hide-displays",L"mode-status",L"player-status",L"register-keys",L"disabled-detach"});
 pipelineperf::Scope detailTotal(detail,DetailTotal,critical);
 readtrace::EventScope event(externalReader.readFallback,readtrace::Event::ControlTick);
 {
  pipelineperf::Scope phase(timings,Entry);
  {pipelineperf::Scope part(detail,TargetPreference);serviceGameTargetPreference();}
  {pipelineperf::Scope part(detail,Reap);reapBridges();}
  {pipelineperf::Scope part(detail,BridgeHealth);logBridgeHealth();}
  {pipelineperf::Scope part(detail,DebugEntries);updateDebugEntries();}
 }
 DWORD now=GetTickCount();static DWORD lastControl;
 if(lastControl&&DWORD(now-lastControl)<8)return;
 pipelineperf::Scope total(timings,Total,critical);
 lastControl=now;
 // Worker completions and the 15s watchdog must not depend on a selected
 // unit, viewport admission or WM_PAINT. Release abandoned resource demand
 // as soon as an outstanding icon job completes, even with the panel hidden.
 if(pid){pipelineperf::Scope part(detail,CameoPoll);hostcameo::manager().poll(now);}
 {
  pipelineperf::Scope phase(timings,Settings);
  {pipelineperf::Scope part(detail,VisibilityInput);pollOverlayVisibility();}
  {pipelineperf::Scope part(detail,Dependencies);syncSettingDependencies();}
  {pipelineperf::Scope part(detail,RateSync);syncInformationRate();}
  {pipelineperf::Scope part(detail,HideDisplays);
   if(!displayFrameRequested()){minimap::hide();watchwindows::hide();watchhost::suspend();}
   else if(!secondaryDisplayAvailable()){minimap::hideSecondary();watchwindows::hideSecondary();}
  }
  {pipelineperf::Scope part(detail,ModeStatus);updateModeStatus(now);}
  {pipelineperf::Scope part(detail,PlayerStatus);updatePlayerTestUI();}
  {pipelineperf::Scope part(detail,Keys);if(registeredHotkeyMode!=desiredHotkeyMode())registerKeys();}
  if(!enabled&&!secondaryDisplayRequested()){pipelineperf::Scope part(detail,DisabledDetach);if(pid||shared)detach(L"host-disabled");clockState(false,informationFPS());return;}
 }
 pipelineperf::Scope targetTiming(timings,Target);
 static DWORD lastCoreLeasePoll=0;
 if(pid&&game&&gameThread&&DWORD(now-lastCoreLeasePoll)>=1000){lastCoreLeasePoll=now;syncGameCoreIsolation();}
 if(pid&&DWORD(now-lastProcessCheck)>=250){lastProcessCheck=now;
  readtrace::Scope probe(externalReader.readFallback,readtrace::Site::GameWindow);
  if(!externalReader.alive()){detach(L"target-exited");lastFind=now-2000;}
  else {DWORD nextThread=0;bool authoritative=false;
   HWND next=external::discovery::resolveYrppWindow(externalReader,pid,boundGameAlive()?game:nullptr,&nextThread,&authoritative);
   if(next&&(next!=game||nextThread!=gameThread)){
    critical(L"game window rebound pid="+std::to_wstring(pid)+L" thread="+std::to_wstring(nextThread));
    const bool sameThread=nextThread==gameThread;
    if(!sameThread||!hook||gameinput::rebindWindow(hook,next)){
     if(!sameThread){releaseBridge();commandQueue.clear();sentAt=0;inFlightMatch=0;resetConstruction();resetAirPath();}
     game=next;gameThread=nextThread;gameWindowFromYrpp=authoritative;bridgeRetryAt=0;bridgeBlocked=false;bridgeAttempts=0;
      syncGameCoreIsolation();
    }
   }else if(!next){game=nullptr;lastFind=now-2000;}
  }
 }
 if(!game){commandcursor::clear();minimap::hide();watchwindows::hide();
  readtrace::Scope probe(externalReader.readFallback,readtrace::Site::GameWindow);
  clockState(false,informationFPS());
  if(pid&&externalReader.valid()){
   // Read-only attachment is independent of the window/WH_GETMESSAGE bridge.
   // Never send commands while HWND/thread ID are unavailable.
   if(!externalReader.alive()){detach(L"target-exited");lastFind=now-2000;}
   else {
    sampleExternal(now);
    if(DWORD(now-lastFind)>=2000){lastFind=now;
     const auto status=externalSampler.probe();
     setStatus(std::wstring(L"只读 PID ")+std::to_wstring(pid)+L" · "+
       external::layout::description(status.stage)+L" · Win32="+
       std::to_wstring(externalReader.lastReadError)+L"（无窗口，不发送指令）");
     const auto found=external::discovery::scan(pid);
     DWORD nextThread=0;
     HWND resolved=external::discovery::resolveYrppWindow(externalReader,pid,found.best.window,&nextThread,&gameWindowFromYrpp);
     if(resolved){
      if(shared&&gameThread!=nextThread){releaseBridge();commandQueue.clear();sentAt=0;inFlightMatch=0;}
      if(!hook||gameThread!=nextThread||gameinput::rebindWindow(hook,resolved)){
       game=resolved;gameThread=nextThread;
        syncGameCoreIsolation();
       critical(L"read-only PID acquired game window "+std::to_wstring(pid));
      }
     }
    }
    return;
   }
  }
  pollAutomaticDiscovery(now);
  return;
 }
 targetTiming.finish();
 if(diagEnabled)hostFeatureDiag.begin(GetTickCount(),snap.match,snap.frame);else hostFeatureDiag.stop();
 {
  pipelineperf::Scope phase(timings,ReadOnly);
  if(serviceReadOnlyDisplays(now)){featureDiagnostic(GetTickCount());return;}
 }
 // The shared-world consumer needs Runtime to publish its first frame.
 // A readable enabled session is demand by itself; waiting for externalData
 // here creates a cold-start cycle hidden by old enabled-hook settings.
 {pipelineperf::Scope phase(timings,Sampling);HOST_FEATURE_MEASURE(HostSample,sampleExternal(now));}
 pipelineperf::Scope bridgeTiming(timings,RuntimeSync);
 uint32_t configured=flags();
 bool needsBridge=(enabled&&externalReader.canRead())||debugPageActive||runtimeFeatureDemand(configured,extra,techMode,buildTimeTooltipEnabled)||(shared&&shared->minerDefenseActive)||(externalData&&externalData->status==1)||commandQueue.size||hasSelection||externalSampler.flashCount;
 if(needsBridge&&!shared)ensureBridge();
 now=GetTickCount(); // ensureBridge may have created attachAt after tick entry.
 static samplingcadence::LocalRate simulationRate;
 if(shared){
  shared->heartbeat=now;shared->foreground=foregroundGame();shared->flags=configured;shared->unitPanelWanted=unitPanelEnabled&&shared->foreground;shared->debugVisible=(debugPageActive?featurediag::ProbeBit:0u)|(diagEnabled?featurediag::LogBit:0u);{readtrace::Scope probe(externalReader.readFallback,readtrace::Site::SettingsSync);syncAdditional();}shared->scanMs=8;shared->repairMs=repairMs;
  // Settings are published while the Runtime fence is still closed.
  MemoryBarrier();shared->readOnly=0;
  // The high marker announces this Host's handshake; low capability bits are
  // granted only after Runtime publishes a stable, compatible viewport.
  shared->viewportHostCapabilities=nativeviewhost::capabilityRequest(shared);
  gameinput::setFastTactical(hook,shared->dodgeEnabled||shared->dodgeActive||shared->scrollRefreshHz);
  DWORD wakePeriod=shared->foreground?16:(shared->bombBoardEnabled||shared->minerDefenseEnabled||shared->minerDefenseActive||shared->dodgeEnabled||shared->dodgeActive||shared->missileEnabled||shared->missileHeld||((configured|shared->plannerTracking)&(AdvancedInput|MagnetronInput|AutoOreReturn|AirWaypoints|AntiTheft))?64:500);
  const bool minimized=IsIconic(game);
  if(minimized)wakePeriod=std::max<DWORD>(wakePeriod,125);
  if(DWORD(now-lastPulse)>=wakePeriod)wakeGamePeriodic(wakePeriod);
  {readtrace::Scope probe(externalReader.readFallback,readtrace::Site::BridgeSnapshot);readSnapshot();}hideEmptyUnitPanel();schedulerDiagnostic();performanceDiagnostic();
  bridgeTiming.finish();
  {
  pipelineperf::Scope phase(timings,Commands);
  {readtrace::Scope probe(externalReader.readFallback,readtrace::Site::Selection);HOST_FEATURE_MEASURE(HostSelection,serviceSelection());}{readtrace::Scope probe(externalReader.readFallback,readtrace::Site::CommandResult);HOST_FEATURE_MEASURE(HostResult,result());}{readtrace::Scope probe(externalReader.readFallback,readtrace::Site::CommandQueue);HOST_FEATURE_MEASURE(HostCommand,serviceCommandQueue(GetTickCount()));}
  {readtrace::Scope probe(externalReader.readFallback,readtrace::Site::Calculation);HOST_FEATURE_MEASURE(HostCalculation,serviceCalculationTasks());}{readtrace::Scope probe(externalReader.readFallback,readtrace::Site::Planner);HOST_FEATURE_MEASURE(HostPlanner,servicePlanner());}
  std::optional<external::display::State> pointerDisplay;
  {readtrace::Scope probe(externalReader.readFallback,readtrace::Site::Cooperative);HOST_FEATURE_MEASURE(HostCooperative,serviceCooperative());}{readtrace::Scope probe(externalReader.readFallback,readtrace::Site::Pointer);HOST_FEATURE_MEASURE(HostPointer,servicePointer(&pointerDisplay));}
  {readtrace::Scope probe(externalReader.readFallback,readtrace::Site::CommandCursor);HOST_FEATURE_MEASURE(HostPointer,serviceCommandCursorHint(pointerDisplay));}
  {readtrace::Scope probe(externalReader.readFallback,readtrace::Site::Hotkeys);HOST_FEATURE_MEASURE(HostHotkey,serviceHotkeyBatch());}{readtrace::Scope probe(externalReader.readFallback,readtrace::Site::Construction);HOST_FEATURE_MEASURE(HostConstruction,serviceConstruction());}{readtrace::Scope probe(externalReader.readFallback,readtrace::Site::AirPath);HOST_FEATURE_MEASURE(HostAirPath,serviceAirPath());}
  }
  pipelineperf::Scope cadenceTiming(timings,RuntimeCadence);
  now=GetTickCount(); // snapshot/queue services may have advanced lastData/sentAt.
  const uint32_t runtimeActionFlags=AutoRepair|EjectAssist|AdvancedInput|SmartUnloadOrders|AutoOreReturn|MagnetronInput|AdvancedEnter|AircraftSpread|AirWaypoints|AntiTheft;
  const bool runtimeActionSampling=(shared->flags&runtimeActionFlags)||shared->magnetronGlobal||shared->magnetronDrop||
   shared->missileEnabled||shared->dodgeEnabled||shared->burstEnabled||shared->burstHoldEnabled||shared->burstHeld||
   shared->minerDefenseEnabled||shared->bombBoardEnabled||shared->loadMode||shared->cooperativeFrameWanted||
   shared->formationPolicy.enabled||shared->moFeatures||shared->runtimeTracking||shared->plannerTracking||
   shared->privateOutMode||shared->keepInputUnlocked||shared->blockTriggerCamera;
  const bool frameSampling=enabled&&(shared->superweaponGrant||shared->externalDisplay||
   shared->computeApplied!=compute::All||runtimeActionSampling);
  const bool fastLocal=simulationRate.update(frameSampling&&shared->foreground&&commandFresh(now)&&eventdelivery::isSingleplayer(snap.session),
    uint32_t(snap.match),snap.frame,now);
  gameinput::setFrameSampling(hook,frameSampling,false,fastLocal);
  if(uninitializedBridgeTimedOut()){
   critical(L"uninitialized command bridge timeout; retry before any match is authenticated");logBridgeHealth(true);logLoadedGameModules();releaseBridge();
  }else if(!minimized&&lastData&&DWORD(now-lastData)>8000){
   // A live game's delayed callback is not a new match. Keep mapping, epoch,
   // outstanding serial and job state; never replay an unacknowledged request.
   wakeGame();
  }
 }else simulationRate={};
 bridgeTiming.finish();
 pipelineperf::Scope afterTiming(timings,AfterCommands);
 featureDiagnostic(GetTickCount());
 updateModeStatus(now);
 // A responsive overlay is not proof that a command was consumed.
 // Re-wake the game queue and log the stall; never re-submit an unacknowledged order.
 if(shared&&shared->request!=shared->ack&&sentAt&&DWORD(now-sentAt)>1000&&
    DWORD(now-lastStallLog)>1500){
  lastStallLog=now;
  diag(L"command ack pending ms="+std::to_wstring(DWORD(now-sentAt))+L" command="+std::to_wstring(shared->command)+L" request="+std::to_wstring(shared->request)+L" ack="+std::to_wstring(shared->ack)+L" dataAgeMs="+std::to_wstring(lastData?DWORD(now-lastData):0));
  wakeGame(); // Only the game-side entry may acknowledge execution.
 }
 static int lastLoggedPatchMask=-1;
 static uint32_t lastQueueFull=0,lastTimingFaults=0,lastPlanDeferred=0,lastRejected=0,lastSent=0;
 if(diagEnabled&&lastData&&(snap.queueFull!=lastQueueFull||snap.queueTimingFailure!=lastTimingFaults||snap.planDeferred!=lastPlanDeferred||snap.commandRejected!=lastRejected||snap.queueSent!=lastSent)){
  diag(L"mega_queue status="+std::to_wstring(snap.megaQueueStatus)+L" ok="+
      std::to_wstring(snap.megaQueueAccepted)+L" rejected="+std::to_wstring(snap.megaQueueRejected));
 diag(L"outqueue sent="+std::to_wstring(snap.queueSent)+L" full="+std::to_wstring(snap.queueFull)+L" timingErrors="+std::to_wstring(snap.queueTimingFailure)+L" planDeferred="+std::to_wstring(snap.planDeferred)+L" queued="+std::to_wstring(snap.queuedEvents)+L" observedMission="+std::to_wstring(snap.observedEvents)+L" readStatus="+std::to_wstring(snap.readStatus)+L" bridgeStatus="+std::to_wstring(snap.bridgeStatus));
  lastQueueFull=snap.queueFull;lastTimingFaults=snap.queueTimingFailure;lastPlanDeferred=snap.planDeferred;lastRejected=snap.commandRejected;lastSent=snap.queueSent;
  diag(L"submit "+submitDiagnostic()+L" entryThread="+std::to_wstring(snap.entryThread)+L" entries="+std::to_wstring(snap.entryCalls)+L" reentrant="+std::to_wstring(snap.entryReentrant)+L" contended="+std::to_wstring(snap.entryContended)+L" wrongThread="+std::to_wstring(snap.entryWrongThread));
 }
 if(lastData&&snap.inputPatchMask!=lastLoggedPatchMask){lastLoggedPatchMask=snap.inputPatchMask;diag(L"hook patches installed mask="+std::to_wstring(lastLoggedPatchMask));}
 afterTiming.finish();
 pipelineperf::Scope displayTiming(timings,Display);
 if(!shared||!shared->foreground||!formationDisplayRequested()){
  readtrace::Scope probe(externalReader.readFallback,readtrace::Site::FormationDisplay);
  formationhost::observe();if(!formationhost::visible())formationoverlay::hide();
 }
 clockState(displayFrameRequested(),informationFPS());
 const bool passiveVisible=snap.renderStatus==1||passiveDisplayState()!=overlaydisplay::State::Hidden;
 if(!passiveVisible){overlayRecovery.suspend();hideWorldOverlay();hideSidebarOverlay();hideAircraftButton();minimap::hide();watchwindows::hide();hideConstruction();}
 else if(!foregroundGame()||snap.chat){overlayRecovery.suspend();hideWorldOverlay();hideSidebarOverlay();hideAircraftButton();minimap::hidePrimary();watchwindows::hidePrimary();hideConstruction();}
 displayTiming.finish();
 pipelineperf::Scope panelTiming(timings,Panels);
 if(snap.status==-2){setStatus(L"游戏操作异常，指令功能已暂停；信息显示仍可使用。");if(!passiveVisible)hideWorldOverlay();return;}
 if(snap.status==-1){setStatus(L"当前游戏版本不兼容，指令功能已暂停；信息显示仍可使用。");if(!passiveVisible)hideWorldOverlay();return;}
 if(snap.status!=1){
  if(!activeToast(now)){readtrace::Scope probe(externalReader.readFallback,readtrace::Site::StatusProbe);externalSampler.probe();
   setStatus(L"正在读取当前对局；若长时间未恢复，请查看日志。");
  }
  if(!passiveVisible)hideWorldOverlay();return;
 }
 if(snap.bridgeStatus==1&&snap.readStatus!=1&&!activeToast(now)){
  readtrace::Scope probe(externalReader.readFallback,readtrace::Site::StatusProbe);externalSampler.probe();
  setStatus(L"游戏已连接，正在更新单位信息。");
 }
 if(snap.match!=oldMatch){diag(L"match changed "+std::to_wstring(oldMatch)+L" -> "+std::to_wstring(snap.match));oldMatch=snap.match;notice=snap.noticeSerial;techEnabled=false;resetPlacementEvent();toastUntil=0;toastActive=false;typeTap.clear();autoRevealMatch=autoRevealDone=0;} // persistent catalogue lists are revision-driven, not match-driven
 if(autoRevealPID!=pid){autoRevealPID=pid;autoRevealMatch=autoRevealDone=autoRevealRetry=0;}
 if(autoRevealNewMatch&&extra.experimentalReveal&&int32_t(now-autoRevealRetry)>=0&&commandFresh(now)&&snap.status==1&&snap.match&&autoRevealMatch!=commandMatch()){
  if(queueCommand(RevealMap,0,0,commandMatch()))autoRevealMatch=commandMatch();
 }
 notice=snap.noticeSerial;
 syncTypeConfig();
 static DWORD panelTick;if(DWORD(now-panelTick)<200)return;panelTick=now;
 // Record the actual cold-panel substage rather than attributing every
 // startup spike to the entire control loop. Only log expensive calls.
 const auto panelCall=[&](const wchar_t* name,auto work){
  LARGE_INTEGER begin{},end{},frequency{};QueryPerformanceCounter(&begin);
  work();QueryPerformanceCounter(&end);QueryPerformanceFrequency(&frequency);
  const auto us=frequency.QuadPart?uint64_t(end.QuadPart-begin.QuadPart)*1000000ull/uint64_t(frequency.QuadPart):0;
  if(us>=5000)autolog::write(std::wstring(L"host-panel-cost stage=")+name+L" match="+std::to_wstring(snap.match)+L" frame="+std::to_wstring(snap.frame)+L" us="+std::to_wstring(us)+L" catalogueRevision="+std::to_wstring(catalogueRevision)+L" savedTypes="+std::to_wstring(savedTypes.types.size()));
 };
 panelCall(L"superweapon",[]{fillSW();});panelCall(L"technology",[]{fillTech();});
 panelCall(L"type-bindings",[]{fillTypeBindings();});panelCall(L"quota-types",[]{fillExtraTypes(false);});
 if(!activeToast(now)&&snap.readStatus==1){
  if(!commandFresh(now)||commandQueue.size||(shared&&shared->request!=shared->ack)){setStatus(commandWaitReason());return;}
  auto ms=[](uint32_t us){wchar_t text[24];swprintf(text,24,L"%.2f",us/1000.0);return std::wstring(text);};
  std::wstring s=L"选中 "+std::to_wstring(snap.selected)+L" · 指令响应 "+std::to_wstring(commandLatency)+L" ms · 选兵响应 "+std::to_wstring(selectionLatency)+L" ms";
  if(showDetails)s+=L"\r\n处理 "+ms(snap.controlMicros)+L" · 读取 "+ms(snap.worldMicros)+L" · 显示 "+ms(snap.displayMicros)+L" · 规划 "+ms(plannerMicros)+L" ms";
  setStatus(s);
 }

}
struct PageControl {HWND hwnd;int page;uilayout::Rect rect;int visibleHeight;std::wstring help;int fold=0;uilayout::Rect fullRect{};bool foldHidden=false;bool feedbackHidden=false;};static std::vector<PageControl> pageControls;static int activePage=0;static HWND featureSearch;
static int activeFoldGroup=0;static std::set<int>openedSettingGroups,failedSettingGroups;
static void applySettingsFolds(){
 std::vector<settingsfold::Item> items;for(const auto&c:pageControls)items.push_back({c.page,c.fullRect.y,c.visibleHeight,c.fold,c.feedbackHidden});
 auto visibleGroups=openedSettingGroups;visibleGroups.insert(failedSettingGroups.begin(),failedSettingGroups.end());
 const auto placed=settingsfold::layout(items,visibleGroups);
 for(size_t n=0;n<pageControls.size();++n){auto&c=pageControls[n];c.rect=c.fullRect;c.rect.y=placed[n].y;c.foldHidden=placed[n].hidden;}
 std::set<int>groups;for(const auto&c:pageControls)if(c.fold)groups.insert(c.fold);
 for(int id:groups)setDisplayCaption(GetDlgItem(ui,id),failedSettingGroups.count(id)?L"错误 · 已展开":openedSettingGroups.count(id)?L"收起设置":L"展开设置");
}
static int pageBottom(){int bottom=uilayout::BodyTop;for(const auto&c:pageControls)if(c.page==activePage&&!c.foldHidden)bottom=std::max(bottom,c.rect.y+c.visibleHeight);return bottom+6;}
static unsigned panelDpi=96;static int scrollX=0;static bool arrangingPanel=false;
static int logical(int n){return MulDiv(n,96,int(panelDpi));}
static void layoutPanel(bool repaintNow=true){
 if(!ui||arrangingPanel)return;arrangingPanel=true;
#ifdef RA2_CONSOLE_WEBVIEW2
 // The visible MVVM view owns scrolling, folds and responsive layout. These
 // compatibility controls only retain values and original command semantics.
 for(const auto&c:pageControls)if(c.page>=0){
  // Compare the control's own visibility bit, not IsWindowVisible:
  // its compatibility parent may be hidden while this page is selected.
  const bool wanted=c.page==activePage;
  const bool shown=(GetWindowLongPtrW(c.hwnd,GWL_STYLE)&WS_VISIBLE)!=0;
  if(shown!=wanted)ShowWindow(c.hwnd,wanted?SW_SHOWNA:SW_HIDE);
 }
 arrangingPanel=false;return;
#endif
 RECT client{};GetClientRect(ui,&client);int height=logical(client.bottom),width=logical(client.right),maximum=uilayout::maxScroll(pageBottom(),height);scrollY=std::clamp(scrollY,0,maximum);scrollX=std::clamp(scrollX,0,std::max(0,uilayout::Width-width));
 auto px=[](int n){return modernui::scale(n,panelDpi);};HDWP batch=BeginDeferWindowPos(int(pageControls.size()));
 for(const auto&c:pageControls){int cid=GetDlgCtrlID(c.hwnd);if(cid>=910&&cid<=915)ShowWindow(c.hwnd,activePage==0?SW_SHOWNA:SW_HIDE);auto r=uilayout::visible(c.rect,c.page,height,width,scrollY);r.x-=scrollX;
  if(c.page>=0){int top=std::max(0,uilayout::BodyTop-r.y),bottom=std::min(c.visibleHeight,uilayout::bodyBottom(height)-r.y);bool shown=c.page==activePage&&!c.foldHidden&&bottom>top;
   HRGN region=CreateRectRgn(0,shown?px(top):0,px(r.w),shown?px(bottom):0);if(!SetWindowRgn(c.hwnd,region,FALSE))DeleteObject(region);
  }
  UINT flags=SWP_NOZORDER|SWP_NOACTIVATE|SWP_NOCOPYBITS|SWP_NOREDRAW;
  if(c.page>=0)flags|=c.page==activePage&&!c.foldHidden?SWP_SHOWWINDOW:SWP_HIDEWINDOW;
  if(batch)batch=DeferWindowPos(batch,c.hwnd,nullptr,px(r.x),px(r.y),px(r.w),px(r.h),flags);
  else SetWindowPos(c.hwnd,nullptr,px(r.x),px(r.y),px(r.w),px(r.h),flags);
 }
 if(!batch||!EndDeferWindowPos(batch))for(const auto&c:pageControls){int cid=GetDlgCtrlID(c.hwnd);if(cid>=910&&cid<=915)ShowWindow(c.hwnd,activePage==0?SW_SHOWNA:SW_HIDE);auto r=uilayout::visible(c.rect,c.page,height,width,scrollY);r.x-=scrollX;SetWindowPos(c.hwnd,nullptr,px(r.x),px(r.y),px(r.w),px(r.h),SWP_NOZORDER|SWP_NOACTIVATE|SWP_NOCOPYBITS|SWP_NOREDRAW|(c.page<0?0:c.page==activePage&&!c.foldHidden?SWP_SHOWWINDOW:SWP_HIDEWINDOW));}
 int viewport=std::max(1,uilayout::bodyBottom(height)-uilayout::BodyTop);SCROLLINFO si{sizeof si,SIF_RANGE|SIF_PAGE|SIF_POS|SIF_DISABLENOSCROLL};si.nMin=0;si.nMax=maximum+viewport-1;si.nPage=viewport;si.nPos=scrollY;SetScrollInfo(ui,SB_VERT,&si,TRUE);
 si.nMax=uilayout::Width-1;si.nPage=std::max(1,width);si.nPos=scrollX;SetScrollInfo(ui,SB_HORZ,&si,TRUE);
 arrangingPanel=false;RedrawWindow(ui,nullptr,nullptr,RDW_INVALIDATE|RDW_ERASE|RDW_ALLCHILDREN|(repaintNow?RDW_UPDATENOW:0));
}
static void setConsoleFeedback(HWND control,const std::wstring&text){
 if(!control)return;SetWindowTextW(control,text.c_str());
 for(auto&c:pageControls)if(c.hwnd==control){const bool hidden=text.empty();if(c.feedbackHidden!=hidden){c.feedbackHidden=hidden;applySettingsFolds();layoutPanel();}return;}
}
// Error visibility is a separate overlay on the user's fold preference.
// Never overwrite openedSettingGroups to reveal a failed apply/restore.
static void updateConsoleFoldErrors(){
 std::set<int>next;
 if(shared&&shared->crcMapShadowStatus<0)next.insert(9613);
 if(shared&&shared->networkHouseStatus<0)next.insert(9614);
 if(shared&&shared->playerControlStatus<0)next.insert(9612);
 if(snap.techError<0||(shared&&shared->techParameterStatus<0))next.insert(9607);
 if(next==failedSettingGroups)return;failedSettingGroups=std::move(next);applySettingsFolds();layoutPanel(false);
}
static void setConsoleTooltip(HWND control,const std::wstring&text){
 if(!control)return;for(const auto&c:pageControls)if(c.hwnd==control){const auto next=c.help+(text.empty()?L"":L"\n"+text);const auto old=reinterpret_cast<const std::wstring*>(GetPropW(control,L"RA2.Tip.Text"));if(!old||*old!=next)modernui::tip(control,next);return;}
}
static void applyPanelDpi(unsigned dpi){
 dpi=modernui::panelDpi(dpi,false);if(dpi==panelDpi&&ready)return;panelDpi=dpi;
 HFONT next=modernui::makeFont(modernui::BodyPixels,panelDpi);if(next){for(const auto&c:pageControls){SendMessageW(c.hwnd,WM_SETFONT,(WPARAM)next,FALSE);if(GetPropW(c.hwnd,L"RA2.Heading.Font"))modernui::heading(c.hwnd,panelDpi);}auto old=font;font=next;if(old)DeleteObject(old);}
 layoutPanel();
}
static bool toggleSettingsFold(int id){
 if(!id||std::none_of(pageControls.begin(),pageControls.end(),[&](const auto&c){return c.fold==id;}))return false;
 if(failedSettingGroups.count(id)){notify(L"此项仍有错误，相关状态保持展开；错误解除后恢复原收纳设置。");return true;}
 if(openedSettingGroups.erase(id)){
  // A fold can also be invoked from accessibility or a posted command while
  // an edit still owns focus. Never leave focus inside the hidden settings.
  HWND focused=GetFocus();for(const auto&c:pageControls)if(c.fold==id&&c.hwnd==focused){SetFocus(GetDlgItem(ui,id));break;}
 }else openedSettingGroups.insert(id);
 applySettingsFolds();layoutPanel();return true;
}
static void scrollTo(int position){scrollY=position;layoutPanel();}
// Pack complete control rows into the five product categories.
// Row intervals keep labels/inputs aligned while removing old page whitespace.
#include "hover_help.h"
static void finalizeTacticalLayout(){
 std::vector<int> originalPages;for(const auto&c:pageControls)originalPages.push_back(c.page);
 int bottoms[suite::categories::Count];std::fill(std::begin(bottoms),std::end(bottoms),uilayout::BodyTop+12);
 for(int section:{0,1,2,5,3,6,4}){
  std::vector<size_t> items;for(size_t i=0;i<pageControls.size();++i)if(originalPages[i]==section)items.push_back(i);
  std::stable_sort(items.begin(),items.end(),[](size_t a,size_t b){return pageControls[a].rect.y<pageControls[b].rect.y;});
  for(size_t at=0;at<items.size();){size_t end=at+1;const int top=pageControls[items[at]].rect.y;int bottom=top+pageControls[items[at]].visibleHeight;
   while(end<items.size()&&pageControls[items[end]].rect.y<bottom){auto&c=pageControls[items[end++]];bottom=std::max(bottom,c.rect.y+c.visibleHeight);}
   std::vector<int> ids;std::wstring rowHelp;for(size_t i=at;i<end;++i){int id=GetDlgCtrlID(pageControls[items[i]].hwnd);if(id){ids.push_back(id);if(rowHelp.empty())rowHelp=controlHelp(id,L"");}}
   int category=suite::categories::row(section,ids.data(),unsigned(ids.size()));
   // Every row inside a named fold inherits the fold button's page. This
   // keeps all of its controls together when one legacy section is split
   // across the three new top-level control pages.
   const int fold=pageControls[items[at]].fold;
   const bool foldOwned=fold!=0&&std::all_of(items.begin()+at,items.begin()+end,[&](size_t index){return pageControls[index].fold==fold;});
   if(foldOwned)category=suite::categories::row(section,&fold,1);
#ifdef RA2_CONSOLE_WEBVIEW2
   if(!foldOwned)for(int id:ids)if(const auto* feature=suite::consolelayout::ownerFeature(id)){category=feature->page;break;}
#endif
   int&y=bottoms[category];
   for(size_t i=at;i<end;++i){auto&c=pageControls[items[i]];wchar_t label[512]{};GetWindowTextW(c.hwnd,label,512);if(c.help.empty())c.help=controlHelp(GetDlgCtrlID(c.hwnd),L"");if(c.help.empty())c.help=rowHelp.empty()?controlHelp(0,label):rowHelp;c.rect.y=y+c.rect.y-top;c.page=category;
#ifdef RA2_UNIFIED
    if(category==suite::categories::Video){c.page=-3;ShowWindow(c.hwnd,SW_HIDE);}
#endif
    modernui::tip(c.hwnd,c.help);
   }
   y+=bottom-top+14;at=end;
  }
 }
#ifdef RA2_UNIFIED
 for(auto&c:pageControls){int id=GetDlgCtrlID(c.hwnd);if(id==430||(id>=910&&id<=915)){c.page=-3;ShowWindow(c.hwnd,SW_HIDE);}}
#endif
 for(auto&c:pageControls)c.fullRect=c.rect;applySettingsFolds();
 activePage=suite::categories::Keyboard;scrollY=scrollX=0;layoutPanel();
}

#ifdef RA2_CONSOLE_WEBVIEW2
static void prepareConsoleSettingsModel(){
 struct Group {int fold;const wchar_t*name;};
 static constexpr Group groups[]={{9601,L"飞机分配攻击"},{9602,L"队形排列与快速占位"},{9603,L"防空火控"},{9604,L"喝彩与嘲讽快捷键"},{9605,L"矿车自动卸矿"},{9606,featuretypes::AdvancedAttackTitle},{9607,L"科技设置"},{9608,L"组合选兵绑定"},{9610,L"命令类型手动指定"},{9611,L"超级武器目标选择"},{9612,L"跨玩家控制实现"},{9613,L"全图 CRC 原值镜像"},{9614,L"事件所属方保留"},{9615,L"下令与巡逻"}};
 constexpr size_t count=sizeof(groups)/sizeof(groups[0]);int groupPages[count],groupRows[count];
 std::fill(std::begin(groupPages),std::end(groupPages),-999);std::fill(std::begin(groupRows),std::end(groupRows),-999);
 for(const auto&c:pageControls)for(size_t i=0;i<count;++i)if(GetDlgCtrlID(c.hwnd)==groups[i].fold){groupPages[i]=c.page;groupRows[i]=c.fullRect.y;}
 // Export every setting without changing native fold preferences. The DOM
 // owns its own collapsed set; header controls remain outside its detail body.
 for(const auto&c:pageControls){
  const int id=GetDlgCtrlID(c.hwnd);bool foldButton=false;
  SetPropW(c.hwnd,L"RA2.Console.Row",reinterpret_cast<HANDLE>(INT_PTR(c.fullRect.y)+1));
  SetPropW(c.hwnd,L"RA2.Console.Column",reinterpret_cast<HANDLE>(INT_PTR(c.fullRect.x)+1));
  for(size_t i=0;i<count;++i){const auto&g=groups[i];
   // Some feature controls predate their native fold row. Keep their semantic
   // group complete without changing categories, native folds or command IDs.
   const bool extraHeader=g.fold==9615&&id>=9400&&id<=9402;
   const bool extraDetail=(g.fold==9607&&id==896)||(g.fold==9615&&((id>=9440&&id<=9445)||id==9460||id==9461));
   const bool header=extraHeader||(!extraDetail&&!c.fold&&groupPages[i]==c.page&&groupRows[i]==c.fullRect.y);
   if(c.fold!=g.fold&&!header&&!extraDetail)continue;
   SetPropW(c.hwnd,L"RA2.Console.Group",reinterpret_cast<HANDLE>(const_cast<wchar_t*>(g.name)));
   SetPropW(c.hwnd,L"RA2.Console.Collapsible",reinterpret_cast<HANDLE>(1));
   if(!openedSettingGroups.count(g.fold))SetPropW(c.hwnd,L"RA2.Console.CollapsedDefault",reinterpret_cast<HANDLE>(1));
   if(header&&id!=g.fold)SetPropW(c.hwnd,L"RA2.Console.GroupHeader",reinterpret_cast<HANDLE>(1));
   else if(extraDetail)RemovePropW(c.hwnd,L"RA2.Console.GroupHeader");
   foldButton|=id==g.fold;
  }
  // Explicit ownership supersedes the Win32 fold and label heuristics.
  using namespace suite::consolelayout;
  const auto* entry=ownerFeature(id);
  const int key=entry?entry->key:0;
  const wchar_t* section=entry?entry->section:nullptr;
  const wchar_t* title=entry?entry->title:nullptr;
  if(key){
   SetPropW(c.hwnd,L"RA2.Console.Feature",reinterpret_cast<HANDLE>(INT_PTR(key)));
   SetPropW(c.hwnd,L"RA2.Console.Section",const_cast<wchar_t*>(section));
   SetPropW(c.hwnd,L"RA2.Console.Group",const_cast<wchar_t*>(title));
   if(entry&&entry->primary&&id==key)SetPropW(c.hwnd,L"RA2.Console.GroupHeader",reinterpret_cast<HANDLE>(1));
   else RemovePropW(c.hwnd,L"RA2.Console.GroupHeader");
  }
  if(const wchar_t* caption=suite::consolelayout::label(id))
   SetPropW(c.hwnd,L"RA2.Console.Label",const_cast<wchar_t*>(caption));
  // Skip headings and captions which belong only to the Win32 presentation.
  const bool captionsOnly=(c.page==suite::categories::Rules||c.page==suite::categories::Experimental)&&(id==0||id==904);
  // Presentation only: command IDs, dispatch and confirmation rules are unchanged.
  // Explicit metadata avoids guessing action severity from localized labels.
  if(id==423||id==449||id==453)SetPropW(c.hwnd,L"RA2.Console.ActionRole",reinterpret_cast<HANDLE>(1));
  else if(id==108||id==426||id==443||id==814||id==9185)SetPropW(c.hwnd,L"RA2.Console.ActionRole",reinterpret_cast<HANDLE>(2));
  if(id==9185||id==9176)SetPropW(c.hwnd,L"RA2.Console.Immediate",reinterpret_cast<HANDLE>(1));
  if(foldButton||captionsOnly||id==431||id==445||id==446||id==447||id==905||id==989||id==990||id==991){SetPropW(c.hwnd,L"RA2.Console.Skip",reinterpret_cast<HANDLE>(1));ShowWindow(c.hwnd,SW_HIDE);}
 }
 layoutPanel();
}
#endif

static HWND placedControl(uilayout::Placement placement,const wchar_t*cls,const wchar_t*text,int id,DWORD style){
 if(!wcscmp(text,L"自动保存"))return HWND{};
 auto r=placement.rect;HWND c=CreateWindowExW((!wcscmp(cls,L"EDIT")||!wcscmp(cls,L"LISTBOX"))?WS_EX_CLIENTEDGE:0,cls,text,WS_CHILD|WS_VISIBLE|WS_CLIPSIBLINGS|style,r.x,r.y,r.w,r.h,ui,(HMENU)(INT_PTR)id,GetModuleHandleW(nullptr),nullptr);
 SendMessageW(c,WM_SETFONT,(WPARAM)font,TRUE);modernui::style(c);if(id==989||id==832||(id>=900&&id<=905))modernui::heading(c);pageControls.push_back({c,placement.page,r,!wcscmp(cls,L"COMBOBOX")?26:r.h,{},activeFoldGroup});if(placement.page==-3)ShowWindow(c,SW_HIDE);return c;
}
static HWND control(const wchar_t*cls,const wchar_t*text,int x,int y,int w,int h,int id,DWORD style=0){return placedControl(uilayout::legacy(id,{x,y,w,h}),cls,text,id,style);}
static HWND pageControl(int page,const wchar_t*cls,const wchar_t*text,int x,int y,int w,int h,int id,DWORD style=0){return placedControl({page,{x,y+8,w,h}},cls,text,id,style);}
static void bindSuper(){std::string id=selectedSuperID();if(id.empty()){notify(L"进入对局并获得超武后即可绑定。");return;}WORD key=(WORD)SendMessageW(swHotkey,HKM_GETHOTKEY,0,0);bool found=false;for(auto&b:swBindings)if(b.id==id){b.key=key;found=true;}if(!found)swBindings.push_back({id,key});bool persisted=save();registerKeys();fillSW();if(!persisted)notify(L"快捷键已生效，但自动保存失败，请检查 Assist.ini 写入权限。");}
#include "type_bindings_ui.h"
#include "extra_settings_io.h"
#include "debug_entries_ui.h"
#include "pointer_host.h"
static void submitDestructSelectedOwner(){
 if(!extra.destructSelectedOwner){notify(L"请先自愿开启高危的“自毁选定单位的所属方”。");return;}
 destructPendingTarget=L"当前选定单位的所属方";
 const uint32_t before=shared?shared->request:0;
 send(DestructPlayer,0,0,0,false,0);
 if(shared&&shared->request!=before&&shared->command==DestructPlayer)
  setConsoleFeedback(GetDlgItem(ui,9186),L"等待自毁请求入队回执：当前选定单位的所属方");
}
static LRESULT CALLBACK proc(HWND w,UINT msg,WPARAM wp,LPARAM lp);
#include "automatic_hotkeys_host.h"
#include "hotkey_host.h"
#include "auto_settings_ui.h"
#include "ui_dependencies.h"
static_assert(BridgeCloseTimer!=AutoSaveTimer&&BridgeCloseTimer!=1&&BridgeCloseTimer!=2,"distinct close cleanup timer");
static LRESULT CALLBACK proc(HWND w,UINT msg,WPARAM wp,LPARAM lp){
#if defined(RA2_UNIFIED) && defined(RA2_CONSOLE_WEBVIEW2)
 if(msg==suite::PrepareClose){
  if(!consoleClosePrepared){
   consoleClosePrepared=true;
   stopClock();KillTimer(w,1);KillTimer(w,2);
   for(int id:registeredKeyIDs)UnregisterHotKey(w,id);registeredKeyIDs.clear();
   // Finish interaction-owned geometry before the single final snapshot.
   // These owner-thread callbacks may mark auto-save pending; consume that
   // marker below instead of queuing a second full save.
   watchwindows::finishDrag();watchwindows::hide();minimap::hide();
   if(GetCapture())ReleaseCapture();hideConstruction();
   KillTimer(w,AutoSaveTimer);autoSavePending=false;
   if(!save())notify(L"设置保存失败，请检查 Assist.ini 的写入权限。");
  }
  suite::closePrepared(2);return 0;
 }
#endif
 if(bridgeClosePending){
  if(msg==WM_TIMER&&wp==BridgeCloseTimer){
   reapBridges();
   if(retiredBridges.empty()){KillTimer(w,BridgeCloseTimer);DestroyWindow(w);}
   return 0;
  }
  // Retired subscriptions keep the Runtime awake; stop all new Host work
  // while the sender restores its patches and acknowledges detach.
  if(msg==WM_TIMER||msg==WM_COMMAND||msg==WM_HOTKEY||msg==FrameMessage||msg==renderupgrade::ReadyMessage||
     msg==InputMessage||msg==ControlMessage||msg==DataMessage)return 0;
#ifdef RA2_UNIFIED
  if(msg==suite::ModuleEnable||msg==suite::ApplyDisplaySetting||
     msg==suite::RefreshRateChanged||msg==suite::DisplaySettingsChanged)return 0;
#endif
 }
#if defined(RA2_UNIFIED) && defined(RA2_CONSOLE_WEBVIEW2)
 if(consoleClosePrepared){
  if(msg==FrameMessage){InterlockedExchange(&framePending,0);return 0;}
  if(msg==InputMessage){InterlockedExchange(&inputPending,0);return 0;}
  if(msg==ControlMessage){InterlockedExchange(&controlPending,0);return 0;}
  if(msg==renderupgrade::ReadyMessage){renderupgrade::readyPending=false;return 0;}
  if(msg==DataMessage){if(shared&&wp==pid)InterlockedExchange(&shared->hostNotifyPending,0);return 0;}
  if(msg==WM_COMMAND||msg==WM_HOTKEY||msg==WM_TIMER||msg==WM_DISPLAYCHANGE||msg==WM_SETTINGCHANGE||
     msg==suite::ModuleEnable||msg==suite::ApplyDisplaySetting||msg==suite::DisplaySettingsChanged||msg==suite::RefreshRateChanged)return 0;
 }
#endif
#ifdef RA2_UNIFIED
 if(suite::layoutMessage(w,msg,lp))return 0;
 if(msg==suite::SelectCategory){int page=std::clamp(int(wp),0,int(suite::categories::Count)-1);if(activePage!=page)scrollY=scrollX=0;activePage=page;debugPageActive=page==suite::categories::Debug;if(shared)shared->debugVisible=(debugPageActive?featurediag::ProbeBit:0u)|(diagEnabled?featurediag::LogBit:0u);updateDebugEntries(true);SetWindowTextW(GetDlgItem(w,989),suite::categories::name(page));layoutPanel();return 0;}
 if(msg==suite::RefreshRateChanged){syncRefreshRate();return 0;}
 if(msg==suite::ApplyDisplaySetting){
  if(!ready||!suite::validDisplayEdit(int(wp),int(lp)))return 0;
  const auto& spec=suite::displaySpecs[int(wp)];HWND control=GetDlgItem(w,spec.id);if(!control)return 0;
  int notification=BN_CLICKED;
  {ControlUpdate guard;
   if(spec.control==suite::DisplayControl::Check)SendMessageW(control,BM_SETCHECK,lp?BST_CHECKED:BST_UNCHECKED,0);
   else if(spec.control==suite::DisplayControl::Hotkey){SendMessageW(control,HKM_SETHOTKEY,lp,0);notification=EN_CHANGE;}
   else if(spec.control==suite::DisplayControl::Choice){SendMessageW(control,CB_SETCURSEL,lp,0);notification=CBN_SELCHANGE;}
   else {SetWindowTextW(control,std::to_wstring(int(lp)).c_str());notification=EN_CHANGE;}
  }
  // The value is already assigned. Dispatch directly to its owner: the styled
  // parent subclass treats a WM_COMMAND/BN_CLICKED as a physical toggle.
  proc(w,WM_COMMAND,MAKEWPARAM(spec.id,notification),(LPARAM)control);publishSuiteDisplay();return 0;
 }

 if(msg==suite::ModuleEnable){critical(L"host-module-enable value="+std::to_wstring(bool(wp)));if(wp)requestGameReconnect();else{enabled=false;pauseAssistControls();suite::reportEnabled(2,false);}return 0;}
#endif
 if(msg==modernui::DpiMessage){applyPanelDpi(unsigned(wp));return 0;}
 switch(msg){case WM_CREATE:{ui=w;panelDpi=modernui::windowDpi(w);
 placedControl({-1,{20,14,280,30}},L"STATIC",L"战术控制",989,0);
 placedControl({-1,{305,20,320,22}},L"STATIC",L"设置修改后自动保存",0,0);
 {const wchar_t* titles[]={L"键盘操作",L"键鼠操作",L"自动任务",L"显示设置",L"高级设置",L"单位清单"};for(int i:{0,1,2,5})placedControl({-1,{20+(i==5?3:i)*154,46,145,26}},L"BUTTON",titles[i],910+i,BS_PUSHBUTTON|WS_TABSTOP);}
 featureSearch=placedControl({-1,{20,80,470,28}},L"EDIT",L"",990,ES_AUTOHSCROLL|WS_TABSTOP);
 SendMessageW(featureSearch,EM_SETCUEBANNER,TRUE,(LPARAM)L"搜索功能，例如：装车、铁幕、CS");
 placedControl({-1,{505,80,120,28}},L"BUTTON",L"定位功能",991,BS_PUSHBUTTON|WS_TABSTOP);
#include "tactical_controls.h"
 EnableWindow(GetDlgItem(w,420),TRUE);
 statusText=L"正在寻找游戏…";statusLabel=control(L"STATIC",statusText.c_str(),20,1370,605,44,430);
#ifdef RA2_CONSOLE_WEBVIEW2
 SetPropW(statusLabel,L"RA2.Console.Status",reinterpret_cast<HANDLE>(1));SetPropW(statusLabel,L"RA2.Console.StatusText",reinterpret_cast<HANDLE>(&statusText));
#endif
 control(L"BUTTON",L"重新连接游戏",20,1420,200,28,431,BS_PUSHBUTTON|WS_TABSTOP);control(L"BUTTON",L"退出",435,1420,190,28,433,BS_PUSHBUTTON|WS_TABSTOP);EnableWindow(unloadKeyEdit,TRUE);EnableWindow(hookChecks[1],TRUE);SetWindowTextW(hookChecks[1],L"智能卸载");finalizeTacticalLayout();createDebugEntryControls();applyPanelDpi(panelDpi);ready=true;updateDebugEntries(true);syncSettingDependencies(true);fillTech(true);fillTypeBindings(true);SetTimer(w,1,250,nullptr);SetTimer(w,2,80,nullptr);registerKeys();return 0;}
 case WM_DISPLAYCHANGE:informationMonitor.invalidate();secondaryDisplayMonitor.invalidate();minimap::invalidateDisplays();watchwindows::invalidateDisplays();syncInformationRate(true);if(enabled||secondaryDisplayRequested())paint();return 0;
 case WM_SIZE:layoutPanel();return 0;
 case WM_DPICHANGED:{applyPanelDpi(HIWORD(wp));if(!(GetWindowLongPtrW(w,GWL_STYLE)&WS_CHILD)&&!GetPropW(w,L"RA2.Suite.Managed")){auto r=(RECT*)lp;SetWindowPos(w,nullptr,r->left,r->top,r->right-r->left,r->bottom-r->top,SWP_NOZORDER|SWP_NOACTIVATE);}return 0;}
 case WM_HSCROLL:{SCROLLINFO si{sizeof si,SIF_ALL};GetScrollInfo(w,SB_HORZ,&si);switch(LOWORD(wp)){case SB_LINELEFT:scrollX-=28;break;case SB_LINERIGHT:scrollX+=28;break;case SB_PAGELEFT:scrollX-=int(si.nPage);break;case SB_PAGERIGHT:scrollX+=int(si.nPage);break;case SB_THUMBTRACK:case SB_THUMBPOSITION:scrollX=si.nTrackPos;break;}layoutPanel();return 0;}
 case modernui::FocusMessage:{if(GetFocus()!=(HWND)lp)return 0;for(const auto&c:pageControls)if(c.hwnd==(HWND)lp&&c.page>=0){if(c.foldHidden){openedSettingGroups.insert(c.fold);applySettingsFolds();layoutPanel();}int top=c.rect.y-scrollY,bottom=top+c.visibleHeight;RECT client{};GetClientRect(w,&client);if(top<uilayout::BodyTop)scrollTo(c.rect.y-uilayout::BodyTop);else if(bottom>uilayout::bodyBottom(logical(client.bottom)))scrollTo(c.rect.y+c.visibleHeight-uilayout::bodyBottom(logical(client.bottom)));break;}return 0;}
 case WM_VSCROLL:{SCROLLINFO si{sizeof si,SIF_ALL};GetScrollInfo(w,SB_VERT,&si);int next=scrollY;switch(LOWORD(wp)){case SB_LINEUP:next-=28;break;case SB_LINEDOWN:next+=28;break;case SB_PAGEUP:next-=int(si.nPage);break;case SB_PAGEDOWN:next+=int(si.nPage);break;case SB_THUMBTRACK:next=si.nTrackPos;break;default:return 0;}scrollTo(next);return 0;}
 case WM_MOUSEWHEEL:{int amount=pagewheel::delta(w,wp,84);if(amount)scrollTo(scrollY-amount);return 0;}

 case FrameMessage:{if(enabled||secondaryDisplayRequested())paint();InterlockedExchange(&framePending,0);return 0;}
 case renderupgrade::ReadyMessage:{
  readtrace::EventScope event(externalReader.readFallback,readtrace::Event::RenderReady);
  readtrace::Scope reads(externalReader.readFallback,readtrace::Site::RenderCompletion);
  renderupgrade::presentCompleted();renderupgrade::readyPending=false;return 0;}
 case InputMessage:{
  readtrace::EventScope event(externalReader.readFallback,readtrace::Event::InputPoll);
  readtrace::Scope reads(externalReader.readFallback,readtrace::Site::ShiftClick);
  shiftClickTick();InterlockedExchange(&inputPending,0);return 0;}
 case ControlMessage:{tick();InterlockedExchange(&controlPending,0);return 0;}
 case DataMessage:{
  if(shared&&wp==pid){
   readtrace::EventScope event(externalReader.readFallback,readtrace::Event::RuntimeNotify);
   static pipelineperf::Window timings(L"host-data",{L"total",L"snapshot",L"command-services"});
   pipelineperf::Scope total(timings,0,critical);
   InterlockedExchange(&shared->hostNotifyPending,0);
   {pipelineperf::Scope snapshotTiming(timings,1);
    {readtrace::Scope probe(externalReader.readFallback,readtrace::Site::BridgeSnapshot);readSnapshot();}
    hideEmptyUnitPanel();}
   pipelineperf::Scope commandsTiming(timings,2);
   if(!enabled||!readonly::commands(shared)){
    hasSelection=false;pointerMatches.clear();gameinput::setPointerContext(hook,commandMatch(),false);
    {readtrace::Scope probe(externalReader.readFallback,readtrace::Site::CommandResult);result();}
    return 0;
   }
   {readtrace::Scope probe(externalReader.readFallback,readtrace::Site::Selection);serviceSelection();}
   {readtrace::Scope probe(externalReader.readFallback,readtrace::Site::CommandResult);result();}
   {readtrace::Scope probe(externalReader.readFallback,readtrace::Site::CommandQueue);serviceCommandQueue(GetTickCount());}
   {readtrace::Scope probe(externalReader.readFallback,readtrace::Site::Calculation);serviceCalculationTasks();}
   {readtrace::Scope probe(externalReader.readFallback,readtrace::Site::Planner);servicePlanner();}
   {readtrace::Scope probe(externalReader.readFallback,readtrace::Site::Cooperative);serviceCooperative();}
   {readtrace::Scope probe(externalReader.readFallback,readtrace::Site::Pointer);servicePointer();}
   {readtrace::Scope probe(externalReader.readFallback,readtrace::Site::Hotkeys);serviceHotkeyBatch();}
   {readtrace::Scope probe(externalReader.readFallback,readtrace::Site::Construction);serviceConstruction();}
   {readtrace::Scope probe(externalReader.readFallback,readtrace::Site::AirPath);serviceAirPath();}
  }
  return 0;
 }
 case WM_TIMER:if(wp==2){updateHoverHelp();return 0;}if(wp==AutoSaveTimer){flushAutoSettings();return 0;}tick();return 0;
 case WM_HOTKEY:{
  readtrace::EventScope event(externalReader.readFallback,readtrace::Event::WindowHotkey);
  if(!readOnlyWatchHotkey(wp,lp))handleHotkey(wp,lp);return 0;}
 case WM_COMMAND:{readtrace::EventScope event(externalReader.readFallback,readtrace::Event::UiCommand);int id=LOWORD(wp);
 if(id==9770&&HIWORD(wp)==BN_CLICKED){
  if(updatingControls)return 0;
  unitPanelEnabled=SendDlgItemMessageW(w,9770,BM_GETCHECK,0,0)==BST_CHECKED;
  externalSampler.unitPanelEnabled(unitPanelEnabled);
  if(!unitPanelEnabled)unitpanelhost::panel.hide();
  changedSetting();paint();return 0;
 }
 if(debugEntryCommand(id,HIWORD(wp)))return 0;
 DependencyCommandRefresh dependencyRefresh;
 if(HIWORD(wp)==BN_CLICKED&&toggleSettingsFold(id))return 0;
 // The unavailable renderer can be stopped if an older configuration enabled
 // it. New enables are rejected; accepted disables use the normal save/stop path.
 if(id==9300){
  const bool closing=!updatingControls&&HIWORD(wp)==BN_CLICKED&&renderUpgradeEnabled&&SendDlgItemMessageW(w,id,BM_GETCHECK,0,0)!=BST_CHECKED;
  if(!closing){SendDlgItemMessageW(w,id,BM_SETCHECK,renderUpgradeEnabled?BST_CHECKED:BST_UNCHECKED,0);EnableWindow(GetDlgItem(w,id),renderUpgradeEnabled);return 0;}
  EnableWindow(GetDlgItem(w,id),FALSE);
 }
 if(ready&&!updatingControls&&rejectUnavailableSetting(id,HIWORD(wp)))return 0;
 if(id==9300||id==9301||id==9302||id==9304||id==9305||id==9306||id==9307||id==9308||id==9309||id==9310||id==9313||id==9314||(id>=9320&&id<=9327)||(id>=9760&&id<=9762)){
  if(updatingControls)return 0;
  if(id==9302||id==9304||id==9305||id==9308||id==9309){if(HIWORD(wp)!=CBN_SELCHANGE)return 0;int choice=int(SendDlgItemMessageW(w,id,CB_GETCURSEL,0,0));if(choice<0||choice>(id==9305?3:1))return 0;if(id==9302)renderUpgradeLayer=std::clamp(choice,0,1);else if(id==9304)renderPaletteRange=std::clamp(choice,0,1);else if(id==9309)renderColorPrecision=std::clamp(choice,0,1);else if(id==9308)renderSceneDetail=std::clamp(choice,0,1);else renderPixelScale=std::clamp(choice,0,3);}
  else{if(HIWORD(wp)!=BN_CLICKED)return 0;bool on=SendDlgItemMessageW(w,id,BM_GETCHECK,0,0)==BST_CHECKED;if(id==9300)renderUpgradeEnabled=on;else if(id==9306)renderPhysicalOutput=on;else if(id==9307)renderMaterialRefresh=on;else if(id==9310)renderVulkanEnabled=on;else if(id==9313)renderProcessing=on;else if(id==9314)renderXbrzEnabled=on;else if(id==9320)renderParticleEffects=on;else if(id==9321)renderLaserEffects=on;else if(id==9322)renderVoxelLighting=on;else if(id==9323)renderSpriteLighting=on;else if(id==9324)renderHighRefresh=on;else if(id==9325)harvesterCounterEnabled=on;else if(id==9326)powerDeltaEnabled=on;else if(id==9327)buildTimeTooltipEnabled=on;else if(id==9760||id==9761||id==9762){revealCloakedUnits=revealMirageUnits=revealEnemySpies=false;}else unifiedOverlayEnabled=on;}
  if(id==9327){syncAdditional();wakeGame();}
  renderupgrade::stop();++paintRevision;changedSetting();paint();
  if(!renderUpgradeEnabled)SetWindowTextW(GetDlgItem(w,9303),unifiedOverlayEnabled?L"统一覆盖层：世界信息＋主屏统计；交互窗口尚未合并":L"渲染升级：关闭");
  return 0;
 }
 if(id==862&&HIWORD(wp)==CBN_SELCHANGE){if(!updatingControls)updatePlayerTestUI(true);return 0;}
 if(id==9185&&HIWORD(wp)==BN_CLICKED){if(!updatingControls)submitDestructSelectedOwner();return 0;}
 if(id==863||id==864){
  if(!playertest::SwitchAvailable){notify(L"切换操控方暂不可用。");return 0;}
  if(!shared||!commandFresh(GetTickCount())||shared->request!=shared->ack){notify(L"请等待游戏就绪后再切换。");return 0;}
  if(id==864)send(RestorePlayer);
  else {int row=int(SendDlgItemMessageW(w,862,CB_GETCURSEL,0,0));
   if(!extra.switchPlayerEnabled)notify(L"请先启用切换操控方实验性功能。");
   else if(playerChoicesMatch!=commandMatch()||row<0||row>=playerChoiceCount)notify(L"玩家列表已更新，请重新选择。");
   else send(SwitchPlayer,int(playerChoices[row].pointer),int(playerChoices[row].id));
  }return 0;
 }

 if(updatingControls)return 0;
 if(id>=910&&id<=915){for(const auto&c:pageControls)if(GetDlgCtrlID(c.hwnd)==900+id-910){scrollTo(c.rect.y-uilayout::BodyTop);break;}return 0;}

 if(autoSettingChanged(id,HIWORD(wp)))return 0;
 if(id==762&&HIWORD(wp)==CBN_SELCHANGE){
  const int selected=int(SendMessageW(objectQueueCombo,CB_GETCURSEL,0,0));
  if(selected==0||selected==1){objectQueueMode=uint32_t(selected);save();
   notify(L"维修与出售兼容模式已保存，重启游戏和工具箱后生效。");}
  return 0;
 }
 if(id==761&&HIWORD(wp)==CBN_SELCHANGE){
  int selected=int(SendMessageW(megaQueueCombo,CB_GETCURSEL,0,0));
  if(selected==0||selected==1){megaQueueMode=uint32_t(selected);save();
    notify(L"移动指令兼容模式已保存，重启游戏和工具箱后生效。兼容选项为实验性功能。");}
  return 0;
 }
 if(id==760&&HIWORD(wp)==CBN_SELCHANGE){
  int v=int(SendMessageW(schedulerEntryCombo,CB_GETCURSEL,0,0));
  if(v>=0&&v<=6){schedulerTarget=uint32_t(v);save();notify(L"连接设置已保存，重启游戏和工具箱后生效。");}
  return 0;
 }
if(id==991){wchar_t query[128]{};GetWindowTextW(featureSearch,query,128);std::wstring needle=query;for(auto&ch:needle)ch=towlower(ch);
 if(needle.empty()){scrollTo(0);return 0;}
 for(const auto&c:pageControls)if(c.page==activePage){wchar_t label[512]{};GetWindowTextW(c.hwnd,label,512);std::wstring text=std::wstring(label)+L" "+c.help;for(auto&ch:text)ch=towlower(ch);if(text.find(needle)!=std::wstring::npos){if(c.foldHidden){openedSettingGroups.insert(c.fold);applySettingsFolds();}scrollTo(c.rect.y-uilayout::BodyTop-12);notify(L"已找到匹配功能；悬停查看说明。");return 0;}}
 notify(L"未找到匹配功能，请换一个关键词。");return 0;}if(id==750||id==754||id==755){
  if(id==750&&!readAdditionalControls())return 0;
  extra.variantKey=SendMessageW(extraControls[VariantKey],HKM_GETHOTKEY,0,0);
  if(id==754){extra.disk=SendMessageW(extraControls[DiskEnabled],BM_GETCHECK,0,0)==BST_CHECKED;extra.sellDrained=SendMessageW(extraControls[SellDrainedEnabled],BM_GETCHECK,0,0)==BST_CHECKED;extra.sellVehicles=SendMessageW(extraControls[SellVehiclesEnabled],BM_GETCHECK,0,0)==BST_CHECKED;extra.sellEnemy=playertest::SellAvailable&&SendMessageW(extraControls[SellEnemyEnabled],BM_GETCHECK,0,0)==BST_CHECKED;}
  bool okay=save();registerKeys();notify(okay?L"设置已保存并应用。":L"保存失败，请检查 Assist.ini 写入权限。");return 0;
 }
 if(id==702||id==705||id>=719&&id<=723){
  extra.enter=SendMessageW(extraControls[EnterEnabled],BM_GETCHECK,0,0)==BST_CHECKED;extra.air=SendMessageW(extraControls[AirEnabled],BM_GETCHECK,0,0)==BST_CHECKED;
  extra.disk=SendMessageW(extraControls[DiskEnabled],BM_GETCHECK,0,0)==BST_CHECKED;extra.sellDrained=SendMessageW(extraControls[SellDrainedEnabled],BM_GETCHECK,0,0)==BST_CHECKED;extra.sellVehicles=SendMessageW(extraControls[SellVehiclesEnabled],BM_GETCHECK,0,0)==BST_CHECKED;extra.sellEnemy=playertest::SellAvailable&&SendMessageW(extraControls[SellEnemyEnabled],BM_GETCHECK,0,0)==BST_CHECKED;extra.frozen=SendMessageW(extraControls[FrozenEnabled],BM_GETCHECK,0,0)==BST_CHECKED;
  ++paintRevision;save();return 0;
 }
 if(id==713&&HIWORD(wp)==CBN_SELCHANGE){int row=int(SendMessageW(extraControls[QuotaType],CB_GETCURSEL,0,0));if(row>=0&&row<int(quotaTypeIDs.size())){SetWindowTextW(extraControls[QuotaID],wide(quotaTypeIDs[row].c_str()).c_str());readTargetQuota();}return 0;}
 if(id==751){readTargetQuota();return 0;}
 if(id==752){auto type=quotaID();if(type.empty()){notify(L"请输入有效的对象 ID。");return 0;}cooperative::Quota q;
  if(!extraNumber(QuotaFirst,0,512,q.first)||!extraNumber(QuotaSecond,0,512,q.second)||!extraNumber(QuotaMaximum,0,512,q.maximum)){notify(L"受击数需要在 0–512 之间。");return 0;}
  if(SendMessageW(extraControls[QuotaOverride],BM_GETCHECK,0,0)==BST_CHECKED)targetQuotas[type]=q;else targetQuotas.erase(type);
  notify(save()?L"此类型的受击数已保存。":L"保存失败，请检查 Assist.ini 写入权限。");return 0;
 }
 if(id>=100&&id<112){if(id==100){save();notify(L"自动维修开关已保存，每局自动应用。");}else send(actions[id-100]);return 0;}if(id==400){BOOL ok;int nextRepair=GetDlgItemInt(w,312,&ok,FALSE);if(!ok){notify(L"请输入有效的维修间隔。");return 0;}repairMs=std::clamp(nextRepair,500,30000);SetWindowTextW(repairEdit,std::to_wstring(repairMs).c_str());for(int i=0;i<12;++i)hotkeys[i]=(WORD)SendMessageW(keys[i],HKM_GETHOTKEY,0,0);save();notify(L"快捷键已保存。");registerKeys();}
 else if(id==401){BOOL validRate,validMargin;int nextRate=GetDlgItemInt(w,310,&validRate,FALSE),nextMargin=GetDlgItemInt(w,311,&validMargin,FALSE);if(!validRate||!validMargin){notify(L"请输入有效的刷新率和上边距。");return 0;}fps=std::clamp(nextRate,5,500);topMargin=std::clamp(nextMargin,0,4096);SetWindowTextW(rateEdit,std::to_wstring(fps).c_str());SetWindowTextW(marginEdit,std::to_wstring(topMargin).c_str());++paintRevision;save();syncInformationRate(true);notify(L"显示设置已保存。");}
 else if(id>=300&&id<307&&ready){++paintRevision;save();}else if(id==412)bindSuper();else if(id==420){techMode=SendDlgItemMessageW(w,420,BM_GETCHECK,0,0)==BST_CHECKED;
  save();if(snap.status==1)send(OpenTech,techMode);}else if(id==421&&HIWORD(wp)==EN_CHANGE&&ready)fillTech();
 else if(id==896&&HIWORD(wp)==CBN_SELCHANGE&&ready){int selected=int(SendDlgItemMessageW(w,896,CB_GETCURSEL,0,0));techImplementation=buildingmodes::technology(selected);save();fillTech(true);updatePlacementEventUI();if(techMode&&snap.status==1)send(OpenTech,1);}
 else if(id>=424&&id<=426){if(shared&&shared->request!=shared->ack){notify(L"上一条指令处理中，请稍后修改清单。");return 0;}int pos=(int)SendMessageW(techList,LB_GETCURSEL,0,0);if(id==424){std::string typeID;
 if(pos>=0&&pos<int(techIndices.size()))typeID=savedTypes.types[techIndices[pos]].id;
 else {wchar_t raw[80]{};GetWindowTextW(techSearch,raw,80);
  for(wchar_t c:std::wstring(raw)){if(c>32&&c<127)typeID.push_back(char(c));else {typeID.clear();break;}}
  if(!typecatalog::validId(typeID)){notify(L"请选择已缓存科技，或在搜索框输入有效的游戏对象 ID 后点击切换。");return 0;}
  if(savedTypes.ensure(typeID)){++catalogueRevision;if(!saveCatalogue())notify(L"单位缓存写入失败，请检查 Assist.ini 权限。");}
 }if(techExceptions.count(typeID))techExceptions.erase(typeID);else techExceptions.insert(typeID);}else{chooseTechProfile(2);techDefault=id==425;techExceptions.clear();}bool persisted=save();fillTech(true);if(pos>=0)SendMessageW(techList,LB_SETCURSEL,pos,0);
 if(!persisted)notify(L"自定义科技保存失败，请检查 Assist.ini 写入权限。");
 else if(techEnabled)send(OpenTech,1);
 else notify(L"自定义科技清单已保存；开启面板后生效。");}
 else if(id==427||id==428){
  if(shared&&shared->request!=shared->ack){notify(L"上一条科技指令尚未处理。 ");return 0;}
  chooseTechProfile((id==427)?0:1);bool persisted=save();fillTech(true);
  if(!persisted)notify(L"方案保存失败，请检查 Assist.ini 写入权限。");
  else if(techEnabled)send(OpenTech,1);
  else notify(id==427?L"已选择 Ra2Tool 预设清单并保存。":L"已选择 Assist.ini [tech] 自定义清单并保存。");
 }
 else if(id==814){int i=int(SendMessageW(techList,LB_GETCURSEL,0,0));if(techEnabled&&i>=0&&i<int(techIndices.size())){int live=liveTypeIndex(savedTypes.types[techIndices[i]]);if(live>=0)send(CancelTechProduction,live);}}
 else if(id==423||(id==422&&HIWORD(wp)==LBN_DBLCLK)){if(!buildingmodes::toolOrders(techImplementation,snap.techOpen)){notify(L"原生面板模式请使用游戏建造栏生产或取消；此清单只配置允许的类型。");return 0;}int i=(int)SendMessageW(techList,LB_GETCURSEL,0,0);if(!techEnabled)notify(L"先开启自定义科技。");else if(i>=0&&i<(int)techIndices.size()){auto&t=savedTypes.types[techIndices[i]];int live=liveTypeIndex(t);if(!techAllowed(t))notify(L"此项目已从开启清单中排除。");else if(live<0)notify(L"此单位在当前对局不可用。");else send(Produce,live);}}
 else if(id==410&&HIWORD(wp)==CBN_SELCHANGE){ControlUpdate guard;auto type=selectedSuperID();SendMessageW(swHotkey,HKM_SETHOTKEY,type.empty()?0:binding(type.c_str()),0);}
 else if(id==449){
  wchar_t raw[64]{};GetWindowTextW(typeIdEdit,raw,64);std::string id;
  bool okay=true;for(wchar_t c:std::wstring(raw)){
   if(c<33||c>126){okay=false;break;}id.push_back(char(c));
  }
  if(!okay||!typecatalog::validId(id)){notify(L"请输入有效的英文单位 ID（最多 23 字节）。");return 0;}
  if(savedTypes.ensure(id)){
   ++catalogueRevision;
   if(!saveCatalogue())notify(L"保存单位 ID 失败：请检查 Assist.ini 写入权限。");
   else notify(L"已加入离线单位列表；进入对局后自动匹配该 ID。");
  }else notify(L"单位 ID 已存在，或缓存列表已满。");
  fillTypeBindings(true);
  int target=savedTypes.find(id);
  if(target>=0){
   int rows=int(SendMessageW(typeList,CB_GETCOUNT,0,0));
   for(int k=0;k<rows;++k)if(int(SendMessageW(typeList,CB_GETITEMDATA,k,0))==target){
    SendMessageW(typeList,CB_SETCURSEL,k,0);typeBindingFields();break;
   }
  }
  SetWindowTextW(typeIdEdit,L"");
 }
 else if(id==440&&HIWORD(wp)==CBN_SELCHANGE)typeBindingFields();
 else if(id==442||id==443)bindType(id==443);
 else if(id==445){int i=selectedTypeIndex();if(i>=0){std::string type=savedTypes.types[i].id;if(SendMessageW(typeCS,BM_GETCHECK,0,0)==BST_CHECKED)csUnits.insert(type);else csUnits.erase(type);save();fillTypeBindings(true);}else notify(L"请从已缓存列表中选择单位类型。");}
 else if(id==446){csMode=SendMessageW(csCheck,BM_GETCHECK,0,0)==BST_CHECKED;if(csMode){hookAutoCS=true;SendMessageW(hookChecks[3],BM_SETCHECK,BST_CHECKED,0);}save();registerKeys();notify(csMode?L"自动移动攻击（CS）已开启，对允许的单位生效。":L"自动移动攻击（CS）已关闭。");}
 else if(id==448){WORD next=(WORD)SendMessageW(csKeyEdit,HKM_GETHOTKEY,0,0);if(keyConflict(next,"",true)){notify(L"此快捷键已经被其他功能使用。");return 0;}csKey=next;save();registerKeys();notify(L"自动 CS 开关快捷键已保存。");}
 else if(id==452){WORD nextA=WORD(SendMessageW(advancedKeyEdit,HKM_GETHOTKEY,0,0)),nextU=WORD(SendMessageW(unloadKeyEdit,HKM_GETHOTKEY,0,0));WORD oldA=advancedKey,oldU=unloadKey;advancedKey=unloadKey=0;
 bool conflict=keyConflict(nextA,"",false)||keyConflict(nextU,"",false)||(!extra.allHotkeys&&LOBYTE(nextA)&&comparableKey(nextA)==comparableKey(nextU));advancedKey=oldA;unloadKey=oldU;
 if(conflict){notify(L"快捷键冲突，请使用不同组合。");return 0;}advancedKey=nextA;unloadKey=nextU;save();registerKeys();notify(L"原生联机指令快捷键已保存。");}
 else if(id==458||id==459||id==465||id==466){
  hookAdvanced=SendMessageW(hookChecks[0],BM_GETCHECK,0,0)==BST_CHECKED;
  hookSmartUnload=SendMessageW(hookChecks[1],BM_GETCHECK,0,0)==BST_CHECKED;
  hookEject=ejectMode;
  hookAutoCS=SendMessageW(hookChecks[3],BM_GETCHECK,0,0)==BST_CHECKED;
  save();registerKeys();diag(L"hook switches flags="+std::to_wstring(flags()));notify(L"功能开关已保存。");}
 else if(id==455){ejectMode=SendMessageW(ejectCheck,BM_GETCHECK,0,0)==BST_CHECKED;hookEject=ejectMode;if(ejectMode){hookEject=true;SendMessageW(hookChecks[2],BM_SETCHECK,BST_CHECKED,0);}save();notify(ejectMode?L"逃生助手已开启：跟踪选中的己方载具，为幸存乘员安排部署或其他后续任务。":L"逃生助手已关闭。");}
 else if(id==457){WORD next=WORD(SendMessageW(ejectKeyEdit,HKM_GETHOTKEY,0,0)),old=ejectKey;ejectKey=0;bool conflict=keyConflict(next,"",false);ejectKey=old;if(conflict){notify(L"快捷键冲突，请换一个组合。");return 0;}ejectKey=next;save();registerKeys();notify(L"幸存乘员开关快捷键已保存。");}

 else if(id==454)send(CancelAdvanced);
 else if(id==477){magnetronMode=SendMessageW(magnetronCheck,BM_GETCHECK,0,0)==BST_CHECKED;save();registerKeys();notify(magnetronMode?L"磁电轮换攻击已开启；按配置的增强鼠标键点地面；按住键可留空。":L"磁电轮换攻击已关闭。");}
 else if(id==479){WORD next=WORD(SendMessageW(magnetronKeyEdit,HKM_GETHOTKEY,0,0)),prior=magnetronKey;magnetronKey=0;bool conflict=keyConflict(next,"",false);magnetronKey=prior;if(conflict){notify(L"此按键与已有功能冲突。");return 0;}magnetronKey=next;save();registerKeys();notify(L"磁电轮换攻击按住键已保存。");}
 else if(id==470){oreMode=SendMessageW(oreCheck,BM_GETCHECK,0,0)==BST_CHECKED;save();notify(oreMode?L"矿车自动卸矿已开启。":L"矿车自动卸矿已关闭，矿车继续使用游戏内卸矿方式。");}
 else if(id==472){BOOL valid;int nextToast=GetDlgItemInt(w,471,&valid,FALSE);if(!valid){notify(L"请输入有效的提示时长。");return 0;}toastMs=std::clamp(nextToast,500,60000);SetWindowTextW(toastEdit,std::to_wstring(toastMs).c_str());save();notify(L"提示时长已保存。");}
 else if(id==480){BOOL valid;int next=GetDlgItemInt(w,444,&valid,FALSE);if(!valid){notify(L"请输入有效的双按间隔。");return 0;}doubleMs=std::clamp(next,20,5000);SetWindowTextW(tapEdit,std::to_wstring(doubleMs).c_str());typeTap.clear();save();notify(L"双按间隔已保存。");}
 else if(id==481){showDetails=SendMessageW(detailCheck,BM_GETCHECK,0,0)==BST_CHECKED;save();}
 else if(id==473){csHoldEnabled=SendMessageW(csHoldCheck,BM_GETCHECK,0,0)==BST_CHECKED;save();}
 else if(id==475){WORD next=WORD(SendMessageW(csHoldEdit,HKM_GETHOTKEY,0,0));WORD prior=csHoldKey;csHoldKey=0;bool conflict=keyConflict(next,"",false);csHoldKey=prior;if(conflict){notify(L"此按键与已有功能冲突。");return 0;}csHoldKey=next;save();notify(L"CS 按键已保存；留空直接按增强鼠标键，非空按住键配合点击。");}
 else if(id==476){buildAnywhereMode=SendMessageW(anywhereCheck,BM_GETCHECK,0,0)==BST_CHECKED;
  resetPlacementEvent();registerKeys();updatePlacementEventUI();
  notify(extra.placementImplementation==buildingmodes::PlacementEvent?(buildAnywhereMode?L"原生事件放置已开启：自动匹配当前建筑／防御栏；按配置键预览，左键放置、右键或 Esc 取消。":L"原生事件放置已关闭。"):
   buildAnywhereMode?L"高危：扩展建筑放置范围已开启，可能影响联机同步。":L"扩展建筑放置范围已关闭，等待游戏恢复默认限制。");
  save();}
 else if(id==431){requestGameReconnect();}
 else if(id==433)PostMessageW(w,WM_CLOSE,0,0);return 0;}
 case WM_CTLCOLORSTATIC:case WM_CTLCOLORBTN:{HDC dc=(HDC)wp;SetBkMode(dc,OPAQUE);int id=GetDlgCtrlID((HWND)lp);SetTextColor(dc,id>=900&&id<=905?modernui::Accent:id==989?modernui::Text:modernui::Muted);SetBkColor(dc,modernui::Background);return (LRESULT)bgBrush;}
 case WM_CTLCOLOREDIT:case WM_CTLCOLORLISTBOX:{HDC dc=(HDC)wp;SetTextColor(dc,modernui::Text);SetBkColor(dc,modernui::Field);return (LRESULT)editBrush;}
 case WM_CLOSE:
#ifdef RA2_UNIFIED
 if(wp!=suite::CloseToken){suite::requestClose();return 0;}
#endif
 if(!bridgeClosePending){
  shutdownPlatformHookProbe();shutdownGameProcessSelectionUI();
#if !defined(RA2_UNIFIED) || !defined(RA2_CONSOLE_WEBVIEW2)
  boundedshutdown::begin();
#endif
  bridgeClosePending=true;
#if defined(RA2_UNIFIED) && defined(RA2_CONSOLE_WEBVIEW2)
  if(!consoleClosePrepared)
#endif
   flushAutoSettings();
  stopClock();KillTimer(w,1);KillTimer(w,2);
  for(int id:registeredKeyIDs)UnregisterHotKey(w,id);registeredKeyIDs.clear();
  detach(L"host-close");
 }
 if(retiredBridges.empty()){DestroyWindow(w);return 0;}
 // Leave a blocked game-side gate mapped; the independent process deadline
 // bounds all restoration and worker joins without touching the game process.
 setStatus(L"正在退出；恢复最多等待 2 秒，超时跳过。");
 SetWindowTextW(GetAncestor(w,GA_ROOT),L"红警工具箱 · 正在退出（恢复最多等待 2 秒）…");
 SetTimer(w,BridgeCloseTimer,100,nullptr);return 0;
 case WM_DESTROY:dependencyWriter.shutdown();automaticDiscovery.shutdown();unitpanelhost::panel.destroy();hostcameo::manager().shutdown();shutdownPlatformHookProbe();shutdownGameProcessSelectionUI();formationoverlay::worker.shutdown();worldmap::shutdown();renderupgrade::shutdown();worldrender::worker.shutdown();sidebaroverlay::worker.shutdown();formationhost::shutdown();specialoverlayhost::shutdown();watchhost::shutdown();watchwindows::destroy();minimap::destroy();destroyAircraftButton();destroyConstruction();KillTimer(w,AutoSaveTimer);KillTimer(w,BridgeCloseTimer);
#if defined(RA2_UNIFIED) && defined(RA2_CONSOLE_WEBVIEW2)
 if(!consoleClosePrepared)
#endif
  save();
 stopClock();KillTimer(w,1);KillTimer(w,2);detach(L"host-destroy");autolog::shutdownDeferred();for(int id:registeredKeyIDs)UnregisterHotKey(w,id);registeredKeyIDs.clear();PostQuitMessage(0);return 0;}return DefWindowProcW(w,msg,wp,lp);}
int WINAPI wWinMain(HINSTANCE h,HINSTANCE,LPWSTR,int show){SetProcessDPIAware();HANDLE single=CreateMutexW(nullptr,FALSE,L"Local\\RA2Assist_v013_Host");if(GetLastError()==ERROR_ALREADY_EXISTS){MessageBoxW(nullptr,L"战术助手已在运行。",L"尤里战术助手",MB_OK);return 0;}
 wchar_t p[2048];GetModuleFileNameW(nullptr,p,2048);root=p;root.resize(root.find_last_of(L"\\/"));autolog::initialize(root);autolog::write(L"host-start criticalLog=automatic rotation=2MiB+2 backups; verbose Debug.Diagnostics is independent");loadAdditionalSettings();
 megaQueueMode=value(L"Orders",L"MegaMissionBackend",0)==1?1u:0u;
 externalReader.readFallback.callSites=&hostReadSites;
 objectQueueMode=value(L"Orders",L"ObjectEventBackend",0)==1?1u:0u;
 schedulerMode=0;schedulerTarget=0; // Message manager is the only entry.
 infoAdaptive=value(L"Display",L"AdaptiveFPS",0)!=0;
 unitPanelEnabled=value(L"Display",L"UnitPanel",0)!=0;externalSampler.unitPanelEnabled(unitPanelEnabled);
 int refreshRevision=value(L"Display",L"LabelRefreshVersion",0);fps=visual::initialFPS(value(L"Display",L"FPS",visual::DefaultFPS),refreshRevision);if(refreshRevision<1){write(L"Display",L"FPS",fps);write(L"Display",L"LabelRefreshVersion",1);}topMargin=std::clamp(value(L"Display",L"TopMargin",20),0,4096);
 labelScalePercent=viewport::percent(value(L"Display",L"LabelScalePercent",100));constructionScalePercent=viewport::percent(value(L"Display",L"ConstructionScalePercent",100));
 techProfile=std::clamp(value(L"Tech",L"Profile",value(L"main",L"CustomTech",0)?1:0),0,2);
 techImplementation=buildingmodes::technology(value(L"Tech",L"Implementation",0));
 // The [tech] format mirrors Ra2Tool.ini; entries are technology TYPE ARRAY indices.
 for(int kind:{7,16,40,3}){
  std::wstring key=std::to_wstring(kind);
  wchar_t valueBuf[8192];
  GetPrivateProfileStringW(L"tech",key.c_str(),L"",valueBuf,8192,path(L"Assist.ini").c_str());
  std::string values;
  for(const wchar_t* t=valueBuf;*t;++t)if(*t<=127)values.push_back(char(*t));
  ra2CustomTech.types[kind]=techprofile::parseIndexes(values);
 }
 techDirectProduce=value(L"Tech",L"DirectProduce",0)!=0;
 techDefault=value(L"Tech",L"DefaultAllow",1)!=0;wchar_t techIDs[16384];GetPrivateProfileStringW(L"Tech",L"Exceptions",L"",techIDs,16384,path(L"Assist.ini").c_str());std::string techID;for(wchar_t*c=techIDs;;++c){if(!*c||*c==L','){if(!techID.empty())techExceptions.insert(techID);techID.clear();if(!*c)break;}else if(*c>L' '&&*c<127)techID+=(char)*c;}
 profileExceptions[techProfile]=techExceptions;
 for(int p=0;p<3;++p){
  auto k=L"Exceptions"+std::to_wstring(p);wchar_t buf[16384]{};
  GetPrivateProfileStringW(L"Tech",k.c_str(),L"__NOT_SET__",buf,16384,path(L"Assist.ini").c_str());
  if(wcscmp(buf,L"__NOT_SET__"))profileExceptions[p]=parseIDs(buf);
 }
 techExceptions=profileExceptions[techProfile];
 // Technology uses sidebar entries and vanilla production; old rule-override flags are ignored.
 hookAdvanced=value(L"Hooks",L"Advanced",value(L"NativeOrders",L"EnableInputHooks",0))!=0;
 hookSmartUnload=value(L"Hooks",L"SmartUnload",0)!=0;
 hookEject=value(L"Hooks",L"Eject",0)!=0;
 hookAutoCS=featureavailability::AutoCS&&value(L"Hooks",L"AutoCS",0)!=0;
 diagEnabled=value(L"Debug",L"Diagnostics",0)!=0;
 autoRevealNewMatch=shroudpolicy::automaticReveal(extra.mapStrategy);
 techMode=value(L"Experimental",L"NativeTechProduction",0)!=0;repairMs=std::clamp(value(L"Modes",L"RepairMs",2000),500,30000);
 const WORD defaults[]={'R','Q','T','D','M','E','V','B','O','I','C','L'};static_assert(sizeof(defaults)/sizeof(defaults[0])==12);for(int i=0;i<12;++i)hotkeys[i]=(WORD)value(L"Hotkeys",wide(iniKeys[i]).c_str(),MAKEWORD(defaults[i],HOTKEYF_CONTROL|HOTKEYF_ALT));
 wchar_t section[8192];GetPrivateProfileSectionW(L"SuperHotkeys",section,8192,path(L"Assist.ini").c_str());for(wchar_t*s=section;*s;s+=wcslen(s)+1){std::wstring line=s;size_t e=line.find(L'=');if(e==std::wstring::npos)continue;std::string id;for(size_t i=0;i<e&&i<23;++i)id+=(char)line[i];swBindings.push_back({id,(WORD)_wtoi(line.c_str()+e+1)});}
 for(const wchar_t* sec:{L"TypeHotkeys",L"AutoCSUnits"}){wchar_t entries[32768];GetPrivateProfileSectionW(sec,entries,32768,path(L"Assist.ini").c_str());for(wchar_t* p=entries;*p;p+=wcslen(p)+1){std::wstring line=p;size_t e=line.find(L'=');if(e==std::wstring::npos)continue;std::string id;for(size_t j=0;j<e&&j<23;++j)if(line[j]>32&&line[j]<127)id+=char(line[j]);if(id.empty())continue;int v=_wtoi(line.c_str()+e+1);if(!wcscmp(sec,L"TypeHotkeys")){if(LOBYTE(v)&&typeBindings.size()<512)typeBindings.push_back({id,WORD(v)});}else if(v)csUnits.insert(id);}}
 loadCatalogue();
 // Upgrade existing saved bindings to visible, editable offline entries even
 // before the first game snapshot is cached by this version.
 for(const auto&b:typeBindings)if(savedTypes.ensure(b.id))++catalogueRevision;
 for(const auto&id:csUnits)if(savedTypes.ensure(id))++catalogueRevision;
 // Preserve already-saved technology exceptions in the offline list too,
 // even when upgrading from a version which did not persist the type catalogue.
 for(const auto& exceptions:profileExceptions)
  for(const auto&id:exceptions)if(savedTypes.ensure(id))++catalogueRevision;
 if(catalogueRevision&&!saveCatalogue())diag(L"Initial offline catalogue save failed");
 ejectMode=value(L"NativeOrders",L"EjectAssist",0)!=0;hookEject=ejectMode;ejectKey=WORD(value(L"NativeOrders",L"EjectToggleKey",MAKEWORD('J',HOTKEYF_CONTROL|HOTKEYF_ALT)));veteranPercent=std::clamp(value(L"NativeOrders",L"VeteranPercent",200),100,10000);elitePercent=std::clamp(value(L"NativeOrders",L"ElitePercent",300),veteranPercent,10000);
 shiftSidebarWidth=std::clamp(value(L"Click",L"SidebarWidth",GetPrivateProfileIntW(L"Click",L"SidebarWidth",160,path(L"settings.ini").c_str())),32,600);shiftSidebarTop=std::clamp(value(L"Click",L"SidebarTop",GetPrivateProfileIntW(L"Click",L"SidebarTop",200,path(L"settings.ini").c_str())),0,2000);
 shiftClickEnabled=value(L"Click",L"Enabled",GetPrivateProfileIntW(L"Click",L"Enabled",0,path(L"settings.ini").c_str()))!=0;shiftClickMode=std::clamp(value(L"Click",L"Mode",GetPrivateProfileIntW(L"Click",L"Mode",0,path(L"settings.ini").c_str())),0,2);shiftClickGap=std::clamp(value(L"Click",L"IntervalMs",GetPrivateProfileIntW(L"Click",L"IntervalMs",0,path(L"settings.ini").c_str())),0,250);
 advancedRangeCells=std::clamp(value(L"NativeOrders",L"TargetRangeExtraCells",2),0,30);advancedTargetPriority=std::clamp(value(L"NativeOrders",L"TargetPriority",0),0,1);removeUnattackedTargetBPenalty=value(L"NativeOrders",L"RemoveUnattackedTargetBPenalty",1)!=0;disableTargetEarlyStop=value(L"NativeOrders",L"DisableTargetEarlyStop",1)!=0;targetDisguisedUnits=value(L"NativeOrders",L"LocalScenarioDisguise",0)!=0;deprioritizeMindControlled=value(L"NativeOrders",L"DeprioritizeMindControlled",0)!=0;movingAcquisition=value(L"NativeOrders",L"MovingAcquisition",0)!=0;expandMovingAcquisitionUnits=value(L"NativeOrders",L"ExpandMovingAcquisitionUnits",0)!=0;advancedScanHz=std::clamp(value(L"NativeOrders",L"TargetScanHz",10),10,60);advancedKey=WORD(value(L"NativeOrders",L"AdvancedHoldKey",MAKEWORD('G',HOTKEYF_ALT)));unloadKey=WORD(value(L"NativeOrders",L"UnloadKey",MAKEWORD('U',HOTKEYF_CONTROL|HOTKEYF_ALT)));pathTimeout=std::clamp(value(L"NativeOrders",L"PathTimeoutFrames",90),30,900);
 doubleMs=std::clamp(value(L"TypeSelection",L"DoublePressMs",350),20,5000);csMode=featureavailability::AutoCS&&value(L"AutoCS",L"Enabled",0)!=0&&hookAutoCS;csKey=WORD(value(L"AutoCS",L"ToggleKey",MAKEWORD('A',HOTKEYF_CONTROL|HOTKEYF_ALT)));
 toastMs=std::clamp(value(L"Display",L"ToastMs",6000),500,60000);showDetails=value(L"Display",L"DetailedStatus",0)!=0;
 magnetronMode=value(L"Modes",L"MagnetronMove",0)!=0;magnetronKey=WORD(value(L"NativeOrders",L"MagnetronHoldKey",MAKEWORD('M',HOTKEYF_ALT)));
 repairUnrepairable=value(L"Modes",L"RepairUnrepairable",0)!=0;
 {wchar_t text[13000]{};GetPrivateProfileStringW(L"OreTypes",L"Miners",L"HARV,CMIN",text,13000,path(L"Assist.ini").c_str());oreMiners=text;
 GetPrivateProfileStringW(L"OreTypes",L"Refineries",L"GAREFN,NAREFN",text,13000,path(L"Assist.ini").c_str());oreRefineries=text;
 oreconfig::parse(oreMiners,oreTypes.miners,oreTypes.minerCount);oreconfig::parse(oreRefineries,oreTypes.refineries,oreTypes.refineryCount);
 oreTypes.customMiners=value(L"OreTypes",L"CustomMiners",0)!=0;oreTypes.customRefineries=value(L"OreTypes",L"CustomRefineries",0)!=0;}
 oreMode=value(L"Modes",L"AutoOreReturn",0)!=0;buildAnywhereMode=value(L"Experimental",L"BuildAnywhere",0)!=0;
 csHoldEnabled=value(L"AutoCS",L"HoldEnabled",0)!=0;csHoldKey=WORD(value(L"AutoCS",L"HoldKey",MAKEWORD('G',HOTKEYF_CONTROL)));
 INITCOMMONCONTROLSEX cc{sizeof cc,ICC_WIN95_CLASSES};InitCommonControlsEx(&cc);GdiplusStartupInput gi;ULONG_PTR token;GdiplusStartup(&token,&gi,nullptr);font=modernui::makeFont();bgBrush=CreateSolidBrush(modernui::Background);editBrush=CreateSolidBrush(modernui::Field);
 WNDCLASSW wc{};wc.hInstance=h;wc.lpfnWndProc=DefWindowProcW;wc.lpszClassName=L"RA2AssistOverlay010";wc.hCursor=LoadCursorW(nullptr,IDC_ARROW);RegisterClassW(&wc);overlay=CreateWindowExW(WS_EX_LAYERED|WS_EX_TRANSPARENT|WS_EX_TOPMOST|WS_EX_TOOLWINDOW|WS_EX_NOACTIVATE,wc.lpszClassName,L"",WS_POPUP,0,0,1,1,nullptr,nullptr,h,nullptr);
 wc.lpfnWndProc=proc;wc.lpszClassName=L"RA2Assist010";wc.hbrBackground=bgBrush;wc.hIcon=LoadIconW(nullptr,IDI_APPLICATION);RegisterClassW(&wc);RECT work{};SystemParametersInfoW(SPI_GETWORKAREA,0,&work,0);ui=CreateWindowExW(0,wc.lpszClassName,L"战术助手 v" RA2_RELEASE_VERSION_W,WS_OVERLAPPED|WS_CAPTION|WS_SYSMENU|WS_MINIMIZEBOX|WS_THICKFRAME|WS_VSCROLL|WS_HSCROLL|WS_CLIPCHILDREN, CW_USEDEFAULT,CW_USEDEFAULT,685,std::min(1084,int(work.bottom-work.top)-20),nullptr,nullptr,h,nullptr);
#ifdef RA2_UNIFIED
#ifdef RA2_CONSOLE_WEBVIEW2
 prepareConsoleSettingsModel();
#endif
 enabled=suite::enabled(2);suite::registerPane(2,ui,proc);publishSuiteDisplay();
#else
 ShowWindow(ui,show);
#endif
 syncInformationRate(true);startClock();uimessages::Queue messages;MSG m;while(messages.get(m)>0){const bool hotkeyMessage=m.message==WM_HOTKEY;if(hotkeyMessage){++hotkeyDiagnostics.queued;logHotkeyInput(L"queue",int(m.wParam),0,DWORD(m.time));}const bool dialogHandled=IsDialogMessageW(ui,&m)!=FALSE;if(hotkeyMessage&&dialogHandled)++hotkeyDiagnostics.dialogHandled;if(!dialogHandled){TranslateMessage(&m);DispatchMessageW(&m);}}DestroyWindow(overlay);surface.clear();textRasters.clear();glyphRasters.clear();labelRasters.clear();DeleteObject(font);DeleteObject(bgBrush);DeleteObject(editBrush);GdiplusShutdown(token);CloseHandle(single);return 0;}






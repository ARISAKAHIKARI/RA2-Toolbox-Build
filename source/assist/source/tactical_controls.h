// Included by WM_CREATE. Feature controls are created in visual/Tab order.
// IDs and setting handlers remain stable across the presentation redesign.
int section=0,rowY=0;
auto item=[&](const wchar_t* cls,const wchar_t* text,int x,int width,int id,DWORD style=0,int height=26){return pageControl(section,cls,text,x,rowY,width,height,id,style);};
auto label=[&](const wchar_t* text,int x=20,int width=605){return item(L"STATIC",text,x,width,0);};
// The legacy Win32 columns have their own headings. Web rows name each editor.
auto columnHeading=[&](const wchar_t*text,int x,int width){
 if(auto h=label(text,x,width))SetPropW(h,L"RA2.Console.Skip",reinterpret_cast<HANDLE>(1));
};
auto next=[&](int height=26){rowY+=height+12;};
auto note=[&](const wchar_t* text,int=26){if(pageControls.empty())return;const int y=pageControls.back().rect.y;for(auto i=pageControls.rbegin();i!=pageControls.rend()&&i->page==section&&i->rect.y==y;++i)i->help=text;};
auto heading=[&](int page,int id,const wchar_t* title,const wchar_t* hint){section=page;rowY=0;item(L"STATIC",title,20,605,id,0,30);next(30);note(hint,44);};
auto consoleFeature=[&](size_t first,const wchar_t* name,HWND master){
 for(size_t i=first;i<pageControls.size();++i)SetPropW(pageControls[i].hwnd,L"RA2.Console.Group",const_cast<wchar_t*>(name));
 if(master)SetPropW(master,L"RA2.Console.GroupHeader",reinterpret_cast<HANDLE>(1));
};
auto toggle=[&](int id,const wchar_t* text,bool checked,int x=20,int width=605){auto h=item(L"BUTTON",text,x,width,id,BS_AUTOCHECKBOX|WS_TABSTOP);SendMessageW(h,BM_SETCHECK,checked?BST_CHECKED:BST_UNCHECKED,0);return h;};
auto button=[&](int id,const wchar_t* text,int x=20,int width=605){return item(L"BUTTON",text,x,width,id,BS_PUSHBUTTON|WS_TABSTOP);};
auto key=[&](int id,uint32_t binding,int x=345,int width=280,bool hold=false){auto h=item(HOTKEY_CLASSW,L"",x,width,id,WS_TABSTOP);if(hold){modernui::mouseOnly(h);modernui::holdKey(h);}SendMessageW(h,HKM_SETHOTKEY,binding,0);return h;};
auto automaticToggle=[&](int id,const wchar_t*text,bool checked){
 auto h=toggle(id,text,checked,20,306);const auto*entry=autofeatures::byControl(id);
 if(entry&&entry->setting)key(entry->keyControl,extra.automaticKeys[entry->feature]);return h;
};
auto edit=[&](int id,const std::wstring& text,int x=290,int width=335,bool numeric=false){return item(L"EDIT",text.c_str(),x,width,id,(numeric?ES_NUMBER:ES_AUTOHSCROLL)|WS_TABSTOP);};
auto combo=[&](int id,int x=290,int width=335,int drop=240){return item(L"COMBOBOX",L"",x,width,id,CBS_DROPDOWNLIST|WS_VSCROLL|WS_TABSTOP,drop);};
auto choices=[&](HWND h,std::initializer_list<const wchar_t*> names,int current){for(auto name:names)SendMessageW(h,CB_ADDSTRING,0,(LPARAM)name);SendMessageW(h,CB_SETCURSEL,current,0);};
auto number=[&](int id,const wchar_t* title,int value,const wchar_t* range){label(title,20,260);auto h=edit(id,std::to_wstring(value),290,90,true);label(range,397,228);next();return h;};
auto mouse=[&](int slot){auto h=extraControls[MouseFirst+slot]=combo(729+slot,510,115,180);choices(h,{L"停用",L"中键",L"侧键 1",L"侧键 2",L"右键",L"左键"},extra.mouseButtons[slot]==6?5:extra.mouseButtons[slot]);return h;};
auto holdPresetControl=[&](int preset,int custom,uint32_t binding){extraControls[preset]=combo(700+preset,240,100,180);choices(extraControls[preset],{L"仅鼠标",L"Alt",L"Ctrl",L"Shift",L"自定义"},holdPreset(binding));extraControls[custom]=key(700+custom,binding,350,148,true);};

heading(0,900,L"键盘快捷操作",L"按一次快捷键执行或切换；选择单位后可直接装车、卸载或启用逃生。 ");
columnHeading(L"操作 / 功能开关",20,306);columnHeading(L"快捷键",345,280);next();
for(int i:{11,1,2,3,4,5,6,7}){
 button(100+i,labels[i],20,306);keys[i]=key(200+i,hotkeys[i]);next();
}
hookChecks[1]=toggle(459,L"智能卸载",hookSmartUnload,20,270);unloadKeyEdit=key(451,unloadKey,345,280);next();
label(L"喝彩与嘲讽快捷键",20,455);button(9604,L"展开设置",500,125);next();
activeFoldGroup=9604;
label(L"喝彩",20,306);key(870,socialKeys[0]);next();
for(int i=1;i<9;++i){auto text=L"嘲讽 "+std::to_wstring(i);label(text.c_str(),20,306);key(870+i,socialKeys[i]);next();}
note(L"绑定后由工具箱接管该组合；聊天和菜单中不接管。嘲讽仍遵循原版冷却与接收方设置。",44);
activeFoldGroup=0;
label(L"轮选空闲飞机",20,306);key(853,idleAircraftKey);next();
label(L"按当前武器选择同类单位",20,306);
extraControls[VariantKey]=key(724,extra.variantKey);
EnableWindow(extraControls[VariantKey],featureavailability::VariantSelection);
note(L"根据当前选中单位的普通武器与类型选择同类；单按选屏幕内，双按选全图。");next();
button(454,L"停止所选单位的自动任务");next();
label(L"组合选兵绑定",20,455);button(9608,L"展开设置",500,125);next();
note(L"组合选兵：多个单位类型可使用同一快捷键；单按选屏幕内，双按选全图。",44);
activeFoldGroup=9608;
typeList=combo(440,20,315,300);SetPropW(typeList,L"RA2.Console.Label",const_cast<wchar_t*>(L"单位类型"));typeKey=key(441,0,345,180);SetPropW(typeKey,L"RA2.Console.Label",const_cast<wchar_t*>(L"选兵快捷键"));button(443,L"解除绑定",537,88);next();
label(L"手动添加单位 ID",20,180);typeIdEdit=edit(467,L"",210,315);button(449,L"添加",537,88);next();
tapEdit=number(444,L"选兵双按间隔 / 毫秒",doubleMs,L"20–5000");
// Retain the legacy automatic-CS control for old settings handlers only.
typeCS=placedControl({-3,{0,0,1,1}},L"BUTTON",L"",445,BS_AUTOCHECKBOX);EnableWindow(typeCS,FALSE);
activeFoldGroup=0;
toggle(786,L"快捷键冲突时执行所有匹配功能",extra.allHotkeys);next();
note(L"同时执行多项功能时，同一单位后收到的命令可能替代前一条命令。",44);

heading(1,901,L"键鼠组合操作",L"按住配置键并点击目标；配置键留空时仅用鼠标。每项鼠标键可独立设置。");
columnHeading(L"功能开关",20,210);columnHeading(L"按住键 / 自定义组合",240,258);columnHeading(L"鼠标键",510,115);next();
hookChecks[0]=toggle(458,featuretypes::AdvancedAttackTitle,hookAdvanced,20,455);button(9606,L"展开设置",500,125);next();
activeFoldGroup=9606;
label(L"高级移动攻击快捷键",20,210);advancedKeyEdit=key(450,advancedKey,240,258,true);mouse(pointerinput::MouseAdvanced);next();
number(818,L"额外索敌距离 / 格",advancedRangeCells,L"0–30 · 默认 2");
label(L"目标优先级",20,260);choices(combo(802),{L"单位价值优先",L"弹头伤害比例优先"},advancedTargetPriority);next();
note(L"索敌范围为单位射程加额外距离；忽略伤害比例不超过 2% 的目标。",44);
activeFoldGroup=0;
toggle(821,L"移动中自动索敌增强",movingAcquisition);next();
note(L"普通战车移动时在武器射程内选择目标，沿用原目的地。",44);
EnableWindow(toggle(822,L"扩展移动索敌单位（IFV 等）",expandMovingAcquisitionUnits,40,585),movingAcquisition);next();
note(L"仅在移动索敌增强开启时生效；保留原版武器开火限制。",44);
label(L"公共自动索敌策略");next();
number(787,L"索敌频率 / 次每秒",advancedScanHz,L"10–60 · 默认 10");
toggle(819,L"移除未反击目标的 B 项扣分",removeUnattackedTargetBPenalty);next();
note(L"保留反击加分；仅作用于工具箱负责的自动索敌。",44);
toggle(820,L"取消 R1/R2 提前结束",disableTargetEarlyStop);next();
note(L"按原版环顺序扫描完整有效范围，保持同分处理；不扩大索敌范围。",44);
toggle(823,L"自动索敌包含伪装单位",targetDisguisedUnits);next();
 toggle(824,L"敌方临时心控单位威胁值最低",deprioritizeMindControlled);next();
 note(L"临时心控目标保留攻击资格但降到最低优先级；永久心控及手动指定攻击不受影响。",44);
magnetronCheck=toggle(477,L"磁电轮换攻击",magnetronMode,20,210);magnetronKeyEdit=key(478,magnetronKey,240,258,true);mouse(pointerinput::MouseMagnetron);next();
 automaticToggle(9042,L"磁电全局无限吸",extra.magnetronGlobal);next();note(L"自动接管空闲磁电，沿用轮换和类型清单；手动移动或攻击优先。关闭后停止自动接续。");
extraControls[EnterEnabled]=toggle(702,L"高级进驻",extra.enter,20,210);holdPresetControl(EnterPreset,EnterCustom,extra.enterKey);mouse(pointerinput::MouseEnter);next();
extraControls[AirEnabled]=toggle(705,L"飞机分配攻击",extra.air,20,455);button(9601,L"展开设置",500,125);next();
activeFoldGroup=9601;
label(L"飞机分配攻击 · 1",20,210);holdPresetControl(AirPreset1,AirCustom1,extra.airKey1);mouse(pointerinput::MouseAirFirst);next();
label(L"飞机分配攻击 · 2",20,210);holdPresetControl(AirPreset2,AirCustom2,extra.airKey2);mouse(pointerinput::MouseAirSecond);next();
label(L"飞机分配策略（1 / 2 共用）",20,260);extraControls[AircraftPolicy]=combo(9195);choices(extraControls[AircraftPolicy],{L"按数量配额（原模式 1 / 2）",L"范围战车 · 伤害覆盖",L"单目标 120% · 派出后取消选中"},extra.aircraftAllocationPolicy);next();
number(9794,L"范围战车 · 搜索半径 / 格",extra.aircraftDamageRadiusCells,L"1–64 · 默认 5");
 number(9795,L"范围战车 · 伤害覆盖 / %",extra.aircraftDamageCoveragePercent,L"1–500 · 默认 120");
 note(L"范围战车只选点击中心 X 格圆形内敌方战车（含边界）；预计伤害达到目标当前血量的 Y% 后优先改分其他可攻击战车，找不到未覆盖目标才允许追加。单目标策略仍固定为 120%，仅成功提交的飞机取消选中；数量配额模式不受这两个参数影响。左/右键需开启增强指令接管，单目标不支持 Shift 排队。",84);
label(L"飞机分配攻击数量");next();
extraControls[DefaultFirst]=number(710,L"攻击模式 1 / 架每目标",extra.defaults.first,L"0–512 · 0 为不优先");
extraControls[DefaultSecond]=number(711,L"攻击模式 2 / 架每目标",extra.defaults.second,L"0–512 · 0 为不优先");
extraControls[DefaultMaximum]=number(712,L"每个目标最多承受 / 架",extra.defaults.maximum,L"0–512 · 0 为不限");
extraControls[QuotaType]=combo(713,20,275,260);extraControls[QuotaID]=edit(714,L"",305,185);button(751,L"读取类型",505,120);next();
extraControls[QuotaOverride]=toggle(715,L"为所选目标类型单独设置分配数量",false);next();
extraControls[QuotaFirst]=number(716,L"所选类型 · 攻击模式 1",1,L"0–512");
extraControls[QuotaSecond]=number(717,L"所选类型 · 攻击模式 2",2,L"0–512");
extraControls[QuotaMaximum]=number(718,L"所选类型 · 最大数量",0,L"0–512 · 0 为不限");
activeFoldGroup=0;
extraControls[DiskEnabled]=toggle(719,L"飞碟主武器攻击",extra.disk,20,210);holdPresetControl(DiskPreset,DiskCustom,extra.diskKey);mouse(pointerinput::MouseDisk);next();
extraControls[SellDrainedEnabled]=toggle(720,L"出售被吸取目标",extra.sellDrained,20,210);holdPresetControl(SellPreset,SellCustom,extra.sellKey);mouse(pointerinput::MouseSellDrained);next();
extraControls[SellVehiclesEnabled]=toggle(721,L"出售战车",extra.sellVehicles,20,210);key(789,extra.sellVehicleKey,240,258,true);mouse(pointerinput::MouseSellVehicle);next();
note(L"出售战车不支持兰博玩；两种出售操作分别配置键盘和鼠标。",44);
label(L"直接攻击移动",20,210);{auto h=key(9797,extra.attackMoveKey,240,258,true);modernui::keyboardOnly(h);}mouse(pointerinput::MouseAttack);next();
note(L"按住配置的键并点击对应鼠标键，直接攻击移动只下达一次命令；键盘未绑定时保持原来的纯鼠标操作。高级移动攻击会持续重新选择目标。",44);
toggle(9400,L"模糊下令",(extra.moFeatures&1)!=0,20,210);{auto h=key(9440,extra.moGestures.keys[0],240,258,true);modernui::keyboardOnly(h);}choices(combo(9441,510,115,180),{L"停用",L"中键",L"侧键 1",L"侧键 2",L"右键",L"左键"},extra.moGestures.buttons[0]==6?5:int(extra.moGestures.buttons[0]));next();
toggle(9401,L"区域目标分配",(extra.moFeatures&2)!=0,20,210);{auto h=key(9442,extra.moGestures.keys[1],240,258,true);modernui::keyboardOnly(h);}choices(combo(9443,510,115,180),{L"停用",L"中键",L"侧键 1",L"侧键 2",L"右键",L"左键"},extra.moGestures.buttons[1]==6?5:int(extra.moGestures.buttons[1]));next();
toggle(9402,L"自定义巡逻圈",(extra.moFeatures&4)!=0,20,210);{auto h=key(9444,extra.moGestures.keys[2],240,258,true);modernui::keyboardOnly(h);}choices(combo(9445,510,115,180),{L"停用",L"中键",L"侧键 1",L"侧键 2",L"右键",L"左键"},extra.moGestures.buttons[2]==6?5:int(extra.moGestures.buttons[2]));next();
label(L"下令与巡逻参数",20,305);button(9615,L"展开设置",500,125);next();activeFoldGroup=9615;
number(9480,L"模糊搜索范围",int(extra.moOptions.range),L"2–16 格（全边长）");
number(9481,L"每组单位数",int(extra.moOptions.squad),L"2–16");
number(9482,L"点按巡逻大小",int(extra.moOptions.patrolSize),L"2–16 格（全边长）");
number(9483,L"轨迹采样间距",int(extra.moOptions.nodeStep),L"1–8 格");
number(9484,L"首尾闭环距离",int(extra.moOptions.loopClose),L"2–16 格");
number(9485,L"巡逻节点间距",int(extra.moOptions.loopStep),L"2–16 格");
toggle(9486,L"自动提交巡逻计划",extra.moOptions.commit!=0);next();activeFoldGroup=0;
note(L"按住配置键并按下对应鼠标键预览，松开鼠标提交；留空仅用鼠标。模糊下令分组攻击，区域分配按轨迹收集目标，巡逻按轨迹闭环。Esc停止后续下令；已提交的原生计划节点不会撤销，手动命令优先。",60);
item(L"STATIC",L"按键配置：无冲突",20,605,9460,0,40);next(40);
item(L"STATIC",L"手势下令：等待操作",20,605,9461,0,44);next(44);
toggle(9050,L"队形排列与快速占位",extra.formationEnabled,20,455);button(9602,L"展开设置",500,125);next();
activeFoldGroup=9602;
label(L"快速占位",20,210);{auto h=key(9446,extra.moGestures.keys[3],240,258,true);modernui::keyboardOnly(h);}choices(combo(9447,510,115,180),{L"停用",L"中键",L"侧键 1",L"侧键 2",L"右键",L"左键"},extra.moGestures.buttons[3]==6?5:int(extra.moGestures.buttons[3]));next();
note(L"快速占位共用队形开关；点按螺旋占位，拖线按弧长排位。步兵每格最多3个，车辆和飞机各1个。按住键留空表示纯鼠标，鼠标键可停用。",60);
label(L"队形拖拽鼠标键",20,260);choices(combo(9056),{L"右键",L"左键（覆盖原生下令）"},extra.formationMouse==1?1:0);next();
label(L"队形按住键",20,306);key(9051,extra.formationHold,345,280,true);modernui::keyboardOnly(GetDlgItem(ui,9051));next();
{const wchar_t* names[]={L"矩形横队",L"分散横队",L"圆形聚集",L"扇形（60°）",L"正方形聚集",L"空心框聚集"};const int ids[]={9052,9053,9054,9055,9057,9058};for(int n=0;n<6;++n){label(names[n],20,306);key(ids[n],extra.formationKeys[n]);modernui::pressKey(GetDlgItem(ui,ids[n]));modernui::keyboardOnly(GetDlgItem(ui,ids[n]));next();}}
note(L"按住队形键或双击 Alt 进入，点按提交当前预览；拖动方向决定朝向。形状可共用键，每敲一次切换，长按不重复。Esc 取消。提交后退出预览；成员不变时后续移动保持队形。",44);
note(L"正方形默认 B，空心框默认 N。框形未拖动时边框面积与中空面积约 3∶1，拖到最大变成单层边框；其余形状拖到最大为一横排。",44);
activeFoldGroup=0;
toggle(795,L"Shift 五连点",shiftClickEnabled,20,270);choices(combo(796),{L"自动兼容",L"始终追加四次点击",L"不追加点击"},shiftClickMode);next();
number(797,L"连续点击间隔 / 毫秒",shiftClickGap,L"0–250");
label(L"超级武器目标选择",20,455);button(9611,L"展开设置",500,125);next();
activeFoldGroup=9611;
columnHeading(L"超级武器",20,306);columnHeading(L"启用快捷键",345,280);next();
for(int i:{9,10}){button(100+i,labels[i],20,306);keys[i]=key(200+i,hotkeys[i]);next();}
swList=combo(410,20,315,260);SetPropW(swList,L"RA2.Console.Label",const_cast<wchar_t*>(L"超级武器类型"));swHotkey=key(411,0,345,280);SetPropW(swHotkey,L"RA2.Console.Label",const_cast<wchar_t*>(L"超级武器快捷键"));next();
note(L"启用超级武器后，使用游戏内目标鼠标指针选择位置。",26);
activeFoldGroup=0;

heading(2,902,L"自动功能",L"每项功能可独立设置开关快捷键；新快捷键默认留空。参数修改后自动保存并生效。");
columnHeading(L"功能开关",20,306);columnHeading(L"开关快捷键",345,280);next();
const size_t repairRows=pageControls.size();
repairCheck=toggle(100,labels[0],value(L"Modes",L"AutoRepair",0)!=0,20,306);keys[0]=key(200,hotkeys[0]);next();
repairEdit=number(312,L"自动维修间隔 / 毫秒",repairMs,L"500–30000 · 默认 2000");
note(L"检查受损建筑并发出维修请求的间隔；数值越小检查越频繁，不改变游戏内维修速度。",44);
toggle(780,L"允许维修通常不可维修的建筑",repairUnrepairable);next();
consoleFeature(repairRows,L"自动维修",repairCheck);
ejectCheck=toggle(455,L"载员自动逃生",ejectMode,20,306);ejectKeyEdit=key(456,ejectKey);next();
automaticToggle(899,L"磁电全局自动摔落",extra.magnetronDrop);next();
note(L"检测己方磁电吸起的载具，在建筑、地面单位、树木、矿柱、悬崖或不适合的水陆落点上方自动松开。包含手动强制吸起的己方、盟友与敌方载具；两栖和悬浮按各自通行类型处理，桥面和空中单位不计作障碍。",76);
const size_t productionRows=pageControls.size();
const auto productionMaster=automaticToggle(799,L"生产预定",extra.constructionQueue);next();
toggle(9796,L"显示已可生产单位（批量预定）",extra.constructionShowNativeUnits);next();
note(L"默认仅显示未来可造的步兵/载具和已有预定，隐藏原生生产栏已经能造的单位；勾选后可把已可生产单位加入工具箱 128 项批量队列。已预定项目始终可见。建筑/防御保留原逻辑。",60);
number(817,L"建筑预定面板缩放 / %",constructionScalePercent,L"50–250 · 默认 100");
consoleFeature(productionRows,L"生产预定",productionMaster);
oreCheck=toggle(470,L"矿车自动卸矿",oreMode,20,245);key(9504,extra.automaticKeys[autofeatures::OreReturn],280,205);button(9605,L"展开设置",500,125);next();
activeFoldGroup=9605;
oreStatus=item(L"STATIC",L"等待对局",20,605,0,0,44);next(44);
activeFoldGroup=0;
automaticToggle(9496,L"自动点杀蜘蛛",extra.minerDefenseEnabled);next();
note(L"默认由正在工作的己方武装矿车点杀敌方蜘蛛。可在“命令类型手动指定”中选择参与单位，独立于自动卸矿的矿车清单。玩家手动命令优先。",60);
number(9497,L"防蛛额外索敌距离 / 格",extra.minerDefenseRangeCells,L"0–30 · 默认 1");
note(L"蜘蛛进入武器射程＋N 格时点杀；目标死亡或离开射程＋N＋1 格后，矿车恢复采矿、卸矿或等待。其他单位只接管闲置警戒／区域警戒，结束后返回原位及原警戒状态。",76);
item(L"STATIC",L"点杀蜘蛛：关闭",20,605,9498,0,44);next(44);
automaticToggle(9530,L"绑弹步兵自动上车",extra.bombBoardEnabled);next();
number(9531,L"绑弹步兵寻找载具范围 / 格",extra.bombBoardRangeCells,L"1–64 · 默认 8");
note(L"己方步兵被绑炸弹后，寻找范围内最近且可进入、有空位的己方载具。手动下令后暂停处理这枚炸弹；没有合适载具时等待。",60);
item(L"STATIC",L"绑弹步兵自动上车：关闭",20,605,9532,0,44);next(44);
label(L"自动装车分配方式",20,260);extraControls[LoadLogic]=combo(700);choices(extraControls[LoadLogic],{L"就近优先",L"兵种均衡"},extra.loadMode);next();
extraControls[LoadRadius]=number(701,L"自动装车范围 / 格",extra.loadRadius,L"1–512");
toggle(uilayout::BoardingPickup,L"车和步兵双向会合",extra.loadPickupSelected);next();
toggle(uilayout::BoardingPickupVehiclesOnly,L"只框载具也接人",extra.loadPickupVehiclesOnly);next();
automaticToggle(804,L"防御建筑优先攻击渗透单位",extra.antiTheft);next();
automaticToggle(885,L"自动躲避空袭与碾压",extra.dodgeEnabled);next();
label(L"空袭躲避方式",20,260);choices(combo(895),{L"顺向移动 2 格",L"原版散开（Scatter）"},extra.dodgeMode);next();
note(L"指挥己方可移动地面单位躲避空袭和近距离碾压。遇到碾压威胁时使用原版散开。默认自动识别参与单位。",60);
toggle(880,L"防空火控",extra.missileDefense,20,245);key(9508,extra.automaticKeys[autofeatures::MissileDefense],280,205);button(9603,L"展开设置",500,125);next();
item(L"STATIC",L"防空火控：关闭",20,605,9499,0,44);next(44);
activeFoldGroup=9603;
label(L"目标范围",20,260);choices(combo(9040),{L"仅导弹类",L"所有敌方空中单位"},extra.missileScope);next();
label(L"火力分配",20,260);choices(combo(9041),{L"智能分配（血量与伤害）",L"平均分配"},extra.missileAllocation);next();
automaticToggle(9181,L"提前休眠留枪",extra.missileReserve);next();
number(881,L"火控检测频率 / 次每秒",extra.missileScanHz,L"1–60 · 默认 10");
note(L"智能分配以预计 120% 血量为覆盖线。提前休眠留枪：建筑、战车、步兵先 Sleep 等待已分配目标进入原生射程，冷却或多余火力继续等待；无候选时恢复 Guard。关闭留枪则沿用原版攻击接近。手动命令和队形优先。",60);
activeFoldGroup=0;
const size_t filterRows=pageControls.size();
const auto filterMaster=automaticToggle(9182,L"过滤低伤害自动目标",extra.lowDamageFilter);next();
toggle(9183,L"高危：修改原生索敌",extra.lowDamageNetwork);next();
note(L"需先开启“过滤低伤害自动目标”。默认仅过滤工具箱自动命令，单机与联机均不修改原生索敌。另开高危选项会改写原生判断：单机影响己方，联机影响全部阵营，可能不同步。",60);
item(L"STATIC",L"",20,605,9184);pageControls.back().feedbackHidden=true;next();
consoleFeature(filterRows,L"低伤害过滤",filterMaster);

// One visible Auto CS switch represents the previous two enable flags.
hookChecks[3]=placedControl({-3,{0,0,1,1}},L"BUTTON",L"",466,BS_AUTOCHECKBOX);
SendMessageW(hookChecks[3],BM_SETCHECK,hookAutoCS?BST_CHECKED:BST_UNCHECKED,0);ShowWindow(hookChecks[3],SW_HIDE);
csStatus=item(L"STATIC",L"",20,605,0,0,44);pageControls.back().feedbackHidden=true;next(44);
nativeStatus=item(L"STATIC",L"",20,605,0,0,44);pageControls.back().feedbackHidden=true;next(44);
// Keep the heading/button visible; all saved per-feature controls retain
// their HWND and values while the complete list is folded.
section=5;rowY=0;item(L"STATIC",L"命令类型手动指定",20,455,905,0,30);button(9610,L"展开设置",500,125);next(30);
note(L"每个功能独立设置。关闭限制时按功能本身的条件处理；开启且清单为空时不处理任何类型。");
activeFoldGroup=9610;
for(int i=0;i<2;++i){bool miner=i==0;toggle(781+i,miner?L"指定矿车类型":L"指定矿场类型",miner?oreTypes.customMiners:oreTypes.customRefineries);next();auto h=edit(783+i,miner?oreMiners:oreRefineries,20,605);SendMessageW(h,EM_SETLIMITTEXT,featuretypes::TypeListTextLimit,0);next();}
note(L"类型 ID 用逗号分隔；未启用清单时自动识别，启用后仅使用所列类型。",44);
for(int f=0;f<featuretypes::Count;++f){
 if(f==featuretypes::BurstRefresh)continue; // Retired slot; preserve its ABI index.
 auto caption=label(featuretypes::name(f),20,350);
#ifdef RA2_CONSOLE_WEBVIEW2
 SetPropW(caption,L"RA2.Console.Skip",reinterpret_cast<HANDLE>(1));
#endif
 toggle(9200+f*2,L"仅处理清单中的类型",featureTypes.filters[f].custom,380,245);next();
 auto h=edit(9201+f*2,featureTypeText[f],20,605);SendMessageW(h,EM_SETLIMITTEXT,featuretypes::TypeListTextLimit,0);SendMessageW(h,EM_SETCUEBANNER,TRUE,(LPARAM)L"单位类型 ID，以逗号分隔");next();
 note(f==featuretypes::SpiderDefense?L"填写参与点杀的己方地面载具或步兵类型 ID（不是蜘蛛 ID）。关闭时自动识别矿车；开启且留空时不处理任何单位。":L"用逗号分隔类型 ID。关闭限制时按功能条件自动识别；开启且留空时不处理任何类型。");
}
activeFoldGroup=0;

heading(3,903,L"战场信息",L"调整游戏内信息显示、缩放与位置；有效设置立即生效。");

label(L"黑幕绘制方式",20,260);
{auto h=item(L"COMBOBOX",L"",290,335,808,CBS_DROPDOWNLIST|CBS_OWNERDRAWFIXED|CBS_HASSTRINGS|WS_VSCROLL|WS_TABSTOP,240);
 choices(h,{L"关闭",L"高危：半透明绘制",L"高危：透明绘制",L"高危：原生揭示",L"高危：直接全图",L"已停用：半透明素材（SHP）",L"已停用：透明素材（SHP）"},shroudpolicy::uiIndex(extra.mapStrategy));
 disabledchoices::set(h,0x1f);}
next();
note(L"半透明模式保留深色黑幕轮廓，透明模式显示清晰地形；原生揭示会保存本局探索结果。特殊单位叠加跟随所选迷雾显示方式。");
item(L"STATIC",L"地图显示：关闭",20,605,809);next();
toggle(9199,L"高危：允许手动地图揭示",extra.manualReveal);next();
button(108,L"高危：立即揭示地图",20,306);keys[8]=key(208,hotkeys[8]);next();
note(L"默认 Ctrl＋Alt＋O，可改键。勾选只允许手动执行，不自动揭示；默认不启用 CRC 镜像。执行前需将上方黑幕绘制方式设为关闭，手动揭示会改变当前对局探索状态，仍有联机风险。",65);
const wchar_t* displayNames[]={L"载具载员与容量",L"铁幕 / 力场剩余时间",L"生产队列空闲提醒",L"显示未选中的载具",L"敌方索敌显示",L"箱子信息",L"战术文字提示"};
const wchar_t* displayIni[]={L"Capacity",L"Iron",L"Production",L"AllTransports",L"Psychic",L"Crates",L"TextPanel"};
#ifdef RA2_UNIFIED
// Keep the original setting owners and IDs; their visible entries live in the
// corresponding suite panes and send edits to this UI thread.
auto hiddenToggle=[&](int id,const wchar_t* text,bool on){auto h=placedControl({-3,{0,0,1,1}},L"BUTTON",text,id,BS_AUTOCHECKBOX);SendMessageW(h,BM_SETCHECK,on?BST_CHECKED:BST_UNCHECKED,0);ShowWindow(h,SW_HIDE);return h;};
for(int i=0;i<7;++i){bool on=value(L"Display",displayIni[i],0)!=0;if(i==0||i==1||i==3)check[i]=hiddenToggle(300+i,displayNames[i],on);else{check[i]=toggle(300+i,displayNames[i],on);next();}}
extraControls[FrozenEnabled]=hiddenToggle(723,L"冷冻剩余时间",extra.frozen);
extraControls[EnemyMarkersEnabled]=hiddenToggle(785,L"敌方单位提示",extra.enemyMarkers);
 hiddenToggle(9771,L"显示己方单位",extra.ownMarkers);
 hiddenToggle(9763,L"显示隐形、幻影和敌方间谍",extra.enemySpecialOnly);
 {auto h=placedControl({-3,{0,0,1,1}},L"COMBOBOX",L"",9764,CBS_DROPDOWNLIST);choices(h,{L"文字标记",L"真实模型叠加"},extra.enemySpecialMode);ShowWindow(h,SW_HIDE);}
hiddenToggle(9770,L"单位面板",unitPanelEnabled);
hiddenToggle(897,L"载具载员气泡",extra.passengerBubbles);hiddenToggle(898,L"危险载员常驻提示",extra.dangerPassengers);hiddenToggle(9533,L"载员气泡包含己方",extra.passengerOwn);hiddenToggle(9534,L"载员气泡常驻显示",extra.passengerAlways);
hiddenToggle(9772,L"仅显示危险载员",extra.passengerDangerOnly);
hiddenToggle(892,L"蜘蛛寄生标志",extra.parasiteMarker);hiddenToggle(893,L"火力 / 防御 / 速度强化",extra.crateBuffMarkers);
#else
for(int i=0;i<7;++i){check[i]=toggle(300+i,displayNames[i],value(L"Display",displayIni[i],0)!=0);next();}
extraControls[FrozenEnabled]=toggle(723,L"冷冻剩余时间",extra.frozen);next();
extraControls[EnemyMarkersEnabled]=toggle(785,L"显示敌方单位提示",extra.enemyMarkers);next();
 toggle(9771,L"显示己方单位（含聚类）",extra.ownMarkers);next();
 toggle(9763,L"显示隐形、幻影和敌方间谍",extra.enemySpecialOnly);next();
 label(L"特殊单位显示方式",20,200);choices(combo(9764,240,385,130),{L"文字标记",L"真实模型叠加"},extra.enemySpecialMode);next();
toggle(9770,L"单位面板",unitPanelEnabled);next();
toggle(897,L"载具载员气泡",extra.passengerBubbles);next();
toggle(9772,L"仅显示危险载员",extra.passengerDangerOnly,36,589);next();
toggle(898,L"危险载员常驻提示",extra.dangerPassengers);next();toggle(9533,L"载员气泡包含己方",extra.passengerOwn);next();toggle(9534,L"载员气泡常驻显示",extra.passengerAlways);next();
toggle(892,L"蜘蛛寄生标志",extra.parasiteMarker);next();
toggle(893,L"箱子强化标志",extra.crateBuffMarkers);next();
#endif
const wchar_t* lineNames[]={L"队列提醒：建筑",L"队列提醒：防御",L"队列提醒：步兵",L"队列提醒：载具",L"队列提醒：舰船",L"队列提醒：飞机"};
for(int i=0;i<6;++i){toggle(9070+i,lineNames[i],(extra.productionReminderMask&(1u<<i))!=0);next();}
toggle(9060,L"游戏内小窗跟踪",extra.watchEnabled);next();
toggle(9163,L"第二显示器显示小窗跟踪",extra.watchSecondary);next();
label(L"副屏跟踪组位置 X / Y",20,260);edit(9164,std::to_wstring(extra.watchSecondaryX),290,90,true);edit(9165,std::to_wstring(extra.watchSecondaryY),405,90,true);next();
note(L"位置范围 0–10000：0 为左／上，10000 为右／下；在副屏小窗顶部拖动可整体移动三个窗口。",44);
toggle(9061,L"危险载员自动跟踪",extra.watchDanger);next();
for(int n=0;n<3;++n){const wchar_t* names[]={L"跟踪窗口 1 快捷键",L"跟踪窗口 2 快捷键",L"跟踪窗口 3 快捷键"};label(names[n],20,306);key(9062+n,extra.watchKeys[n]);next();}
note(L"同键每按一次添加一个窗口，只使用该键绑定的空位。左击跳转；Shift＋右击关闭。组内目标死亡时，接替原选中组中距它 5 格内的最近单位。",44);
toggle(798,L"空闲飞机指示器",extra.idleAircraft);next();
#ifdef RA2_UNIFIED
rateEdit=placedControl({-3,{0,0,1,1}},L"EDIT",std::to_wstring(fps).c_str(),310,ES_NUMBER);
hiddenToggle(9160,L"自适应屏幕刷新率",infoAdaptive);
placedControl({-3,{0,0,1,1}},L"EDIT",std::to_wstring(labelScalePercent).c_str(),816,ES_NUMBER);
#else
toggle(9160,L"自适应屏幕刷新率",infoAdaptive);next();
rateEdit=number(310,L"手动信息刷新率 / Hz",fps,L"5–500");
item(L"STATIC",(L"当前："+std::to_wstring(informationFPS())+L" Hz").c_str(),20,605,9161);next();
number(816,L"载员与状态文字缩放 / %",labelScalePercent,L"50–250 · 默认 100");
#endif
marginEdit=number(311,L"文字提示上边距 / 像素",topMargin,L"0–4096");
toastEdit=number(471,L"战术提示时长 / 毫秒",toastMs,L"500–60000");
toggle(9325,L"矿车指示器（工作中 / 总数）",harvesterCounterEnabled);next();
toggle(9326,L"电量指示器（发电 − 耗电）",powerDeltaEnabled);next();
toggle(9327,L"原生建造栏提示框显示建造时间",buildTimeTooltipEnabled);next();
number(9494,L"单机游戏 FPS（0 = 原版）",extra.singlePlayerFPS,L"0 或 10–240");
note(L"控制单机游戏速度；可填 40、45、50，在原版 4、5 速之间细调。联机不生效。0 交回原版速度设置；实际速度受游戏计算耗时限制。",64);
item(L"STATIC",L"单机游戏 FPS：原版",20,605,9495,0,44);next(44);
EnableWindow(toggle(9300,L"渲染升级（暂不可开启）",renderUpgradeEnabled),renderUpgradeEnabled);next();
note(L"暂不支持开启；此前已开启时可在此关闭。");
toggle(9313,L"额外画质处理（关闭：基础快速绘制）",renderProcessing);next();
note(L"仅开启渲染升级时，跳过扩色、连续光照增强、精细 VXL与 xBRZ；仍执行基本素材解码和原生色盘映射。下方已保存的画质选项保留，需独立开启额外画质处理才生效。",64);
toggle(9306,L"4K 物理像素增强（独占全屏保留原分辨率 · 实验性）",renderPhysicalOutput);next();
label(L"渲染层级",20,260);{auto layer=combo(9302);choices(layer,{L"场景固定在信息层下方"},0);EnableWindow(layer,FALSE);}next();
toggle(9301,L"统一覆盖层（世界信息＋主屏统计）",unifiedOverlayEnabled);next();
label(L"所有覆盖层显隐（默认 · / `）",20,306);key(9420,extra.overlayKey);next();
note(L"统一显示或隐藏信息、统计、小地图、副相机与独立面板，控制功能继续运行。快捷键在游戏前台且未聊天时生效。",44);
label(L"256 色素材输出",20,260);choices(combo(9304),{L"原始 DAC（6-bit ×4，对照）",L"完整 24-bit RGB（6-bit→8-bit）"},renderPaletteRange);next();
label(L"颜色计算精度",20,260);choices(combo(9309),{L"兼容色阶（原有光照计算）",L"增强 RGB（连续光照＋匹配原色盘恢复）"},renderColorPrecision);next();
note(L"增强档使用连续光照和 32 位颜色输出，减少明暗色阶；原始色盘与运行时色盘匹配时，恢复更细的颜色。兼容档沿用原有光照计算。",72);
toggle(9324,L"高刷移动补帧（只读帧号取样）",renderHighRefresh);next();
note(L"按游戏帧号变化采样，在最新观测之间平滑显示单位移动。最多推演一个游戏帧，上限 25 ms；基础绘制和额外画质处理均可使用。",64);
label(L"场景精细度",20,260);choices(combo(9308),{L"原生像素合成（对照）",L"精细：VXL 自适应采样＋256 向转动＋物理像素合成"},renderSceneDetail);next();
toggle(9314,L"启用 xBRZ 边缘重建（独立开启）",renderXbrzEnabled);next();
label(L"素材边缘重建",20,260);choices(combo(9305),{L"面积采样（不使用 xBRZ）",L"最近邻（实际倍率）",L"xBRZ（实际倍率）",L"自适应 1–4× xBRZ"},renderPixelScale);next();
toggle(9310,L"优先硬件 GPU（主视图、副相机与小地图）",renderVulkanEnabled);next();
toggle(9320,L"粒子与动画效果",renderParticleEffects);next();toggle(9321,L"激光与光束效果",renderLaserEffects);next();
toggle(9322,L"VXL 实时光影重算",renderVoxelLighting);next();toggle(9323,L"SHP 实时光影重算",renderSpriteLighting);next();
note(L"基础与精细档均可由 GPU 合成场景、光照、深度、阴影与迷雾；精细档额外使用自适应 VXL，xBRZ 仍需独立开启。实景小地图缩小使用 GPU 分页面积采样，保留原尺寸遮挡。素材缓存复用；采样、姿态与材质准备仍在 CPU。设备或功能不可用时回退 CPU。",88);
note(L"SHP/TMP 使用 xBRZ 1.9 原版算法处理当前光照后的颜色，VXL 按实际输出比例重新采样几何。GPU 为同规则移植并执行设备自检，失败时保留上游 CPU 路径。非整数倍率先用 2–4× xBRZ，再缩至目标像素；实时光照或色盘变化会更新结果。",88);
note(L"按实际游戏视口与客户区比例提高合成分辨率，适配显示器物理像素。游戏覆盖整屏且 DPI、视口匹配时启用；独占全屏切换分辨率时沿用当前游戏分辨率。镜头范围和鼠标命中保持一致。",88);
note(L"采样、场景准备与呈现独立运行。游戏速度决定数据更新频率，屏幕和覆盖层设置决定显示刷新率；高刷移动让两次观测之间的位置变化更平滑。",88);
note(L"使用游戏素材重新合成战场画面，提供高分辨率显示、单位光影和画面效果。监控信息与交互面板位于场景上方；下方可分别设置 GPU、光影、粒子与缩放质量。",88);
item(L"STATIC",L"渲染升级：实验性，默认关闭",20,605,9303,0,180);next(180);
toggle(830,L"游戏内战术小地图",minimapEnabled);next();
toggle(9162,L"第二显示器显示小地图",minimapSecondary);next();
label(L"副屏小地图位置 X / Y",20,260);edit(9166,std::to_wstring(minimapSecondaryX),290,90,true);edit(9167,std::to_wstring(minimapSecondaryY),405,90,true);next();
number(9168,L"副屏小地图宽度 / 像素",minimapSecondaryWidth,L"160–4096 · 默认 320");
note(L"位置 0 为左／上，10000 为右／下；副屏小地图顶部可拖动，左上角或右下角可等比调整大小。副屏设置与游戏内小地图分开保存。",60);
label(L"小地图画面",20,260);choices(combo(9065),{L"示意",L"实景"},minimapMode);next();
number(831,L"小地图缩放 / %",minimapScale,L"5–200 · 默认 10");
note(L"实景模式 100% 对应地图原生像素大小；显示区域不足时等比适配。",36);
label(L"战术小地图位置",20,260);choices(combo(850),{L"原雷达左侧",L"画面左上",L"画面左下",L"自定义坐标"},minimapPosition);next();
label(L"自定义位置 X / Y",20,260);edit(851,std::to_wstring(minimapX),290,100,true);edit(852,std::to_wstring(minimapY),405,100,true);next();
label(L"自定义水平对齐",20,260);choices(combo(9100),{L"靠左",L"居中",L"靠右"},minimapAlignX);next();
label(L"自定义垂直对齐",20,260);choices(combo(9101),{L"靠上",L"居中",L"靠下"},minimapAlignY);next();
note(L"自定义坐标是布局框左上角，对齐决定地图在框内的位置。左上／左下预设按地图实际尺寸贴边；自动避开原雷达和飞机按钮。左击或拖动可移动主视角。",60);
detailCheck=toggle(481,L"显示运行耗时",showDetails);next();

// Stable operation rules: keep control, status and anonymous help on Rules.
section=6;rowY=0;
label(L"单位操作规则");next();
toggle(803,L"允许飞机使用路径点",extra.nativeAirWaypoints);next();
note(L"使用游戏路径点键和原生规划事件，不安装飞机权限或到达补丁，不逐段提交普通移动命令。");
item(L"STATIC",L"飞机路径点：关闭",20,605,866);next();
toggle(9790,L"子单位独立控制",extra.childControl);next();
note(L"开启后普通左键单选、框选、移动或攻击，Shift 追加/切换选择，T 选视野同类、双击 T 选全图同类。右键单击取消选区，右键拖屏不变。联机同步尚待实战验证。",85);

heading(4,904,L"高级与实验性设置",L"各项按实际实现单独标注。全图 CRC 原值镜像属于高危；原生武器／射程查询仍不标高危。详细限制悬停查看。");
toggle(uilayout::NativePipToggle,L"原生画中画（实验）",extra.nativePip);next();
label(L"固定区域／跟随选中单位快捷键",20,306);key(uilayout::NativePipShortcut,extra.nativePipKey);next();
button(uilayout::NativePipPin,L"固定当前区域／跟随选中单位",20,605);next();
note(L"使用游戏原生画面，在右上角观察另一区域。开启时固定当前视野；按快捷键或点击按钮，有选中单位时独立跟随，无选中时固定当前区域。左击小窗可跳转主视图。与工具箱游戏内小窗互斥，副屏小窗独立。",65);
item(L"STATIC",L"原生画中画：关闭",20,605,uilayout::NativePipStatus,0,44);next(44);
toggle(uilayout::OfflineWrenchToggle,L"扩展扳手维修",extra.offlineWrench);next();
toggle(uilayout::OfflineVehicleSellToggle,L"扩展变卖战车",extra.offlineVehicleSell);next();
toggle(9536,L"保持操作权限（解除触发输入锁）",extra.keepInputUnlocked);next();
note(L"恢复被剧情触发器限制的鼠标和操作状态，并可阻止重复锁定或强制切换视角。重复锁定拦截与视角保护共用一个硬件断点。",60);
item(L"STATIC",L"保持操作权限：关闭",20,605,9537,0,44);next(44);
toggle(9538,L"屏蔽触发切屏和强制视角移动",extra.blockTriggerCamera);next();
note(L"阻止开启后触发的镜头移动、定位、返回基地和强制放大；保留手动滚屏、地图边界变化及恢复缩放。与重复锁定拦截共用 1 槽；未就绪时不生效。",60);
item(L"STATIC",L"触发视角保护：关闭",20,605,9539,0,44);next(44);
button(9094,L"Sticky 驻守（实验性／支持联机进入）",20,306);key(9095,extra.stickyKey);next();note(L"所选地面单位进入 Sticky=6；默认 Ctrl+Alt+S，可改组合或双击。联机仅支持同步进入，重复键不重发，退出尚未实现。单机可再次按键或手动下令解除；实际进入后显示金色标记。");
for(int i=0;i<selectedmode::Count;++i){button(9170+2*i,selectedmode::label(i),20,306);key(9171+2*i,extra.missionModeKeys[i]);next();}
note(L"前三项为一次原版任务，默认未绑定；驻守是 Guard=5。攻击脚下默认 Ctrl+Alt+F，可改组合键或双击，对选中的己方步兵、战车各自下令；零射程武器按原生判定选择自身或当前格，不修改射程、冷却及弹药。这些命令不解除 Sticky。",84);
// Retired automatic CS: keep hidden HWNDs for legacy configuration handlers.
csCheck=placedControl({-3,{0,0,1,1}},L"BUTTON",L"",446,BS_AUTOCHECKBOX);EnableWindow(csCheck,FALSE);
csKeyEdit=placedControl({-3,{0,0,1,1}},HOTKEY_CLASSW,L"",447,0);SendMessageW(csKeyEdit,HKM_SETHOTKEY,csKey,0);EnableWindow(csKeyEdit,FALSE);
csHoldCheck=toggle(473,L"按键移动攻击（CS）",csHoldEnabled,20,210);csHoldEdit=key(474,csHoldKey,240,258,true);mouse(pointerinput::MouseCS);next();
note(L"按键 CS 使用原版移动攻击命令。");
toggle(9090,L"高危：视角缩放（实验性）",extra.viewZoomEnabled);next();
label(L"视角倍率",20,260);choices(combo(9091),{L"全图（MAX）",L"50%",L"66.7%",L"75%",L"80%",L"100%",L"125%",L"150%",L"200%",L"300%",L"400%"},viewzoom::index(extra.viewZoomPercent));next();
button(9092,L"恢复 100%",20,280);next();
note(L"实验性：只缩放地图区域，界面与鼠标同步映射；MAX按当前地图和视图区适配，超出表面上限时限制大小。缩放自动启用小地图尺寸防抖。",56);
{const wchar_t*names[]={L"缩小视野",L"放大视野",L"恢复100%"};for(int i=0;i<3;++i){label(names[i],20,306);auto h=key(9450+i,extra.viewZoomKeys[i]);modernui::pressKey(h);modernui::keyboardOnly(h);next();}}
note(L"缩放快捷键仅在开启视角缩放后生效；默认 Ctrl＋Alt＋减号／加号／退格。",44);
toggle(9463,L"高危：小图相机边界修正（实验性）",extra.smallMapClamp);next();
item(L"STATIC",L"小图相机：关闭",20,605,9464,0,44);next(44);
note(L"地图宽或高不足一屏时，只固定该轴的视野中心，另一轴仍可拖动；修改原生相机入口，默认关闭。",44);
toggle(9462,L"高危：启用侧栏显示实验",extra.sidebarEnabled);next();
label(L"右侧建造栏",20,260);choices(combo(9404),{L"完整侧栏",L"只保留雷达",L"隐藏侧栏"},int(extra.sidebarMode));next();
label(L"切换侧栏快捷键",20,306);{auto h=key(9453,extra.sidebarKey);modernui::pressKey(h);modernui::keyboardOnly(h);}next();
note(L"实验性：开启实验后默认 F11 循环切换完整／只保留雷达／隐藏。完整绘制一轮后，在安全点调整原生地图范围和显示表面；遇到其他程序改写或不兼容版本会拒绝启用。",44);item(L"STATIC",L"侧边栏：完整",20,605,9407);next();
toggle(9492,L"硬件黑幕显示（1 槽 · 实验性）",extra.mapVisibility);next();
note(L"使用一个共享硬件断点开放黑幕显示判断，保留地图探索状态。请与其他黑幕显示、手动揭示方式分别使用。",85);
item(L"STATIC",L"硬件黑幕显示：关闭",20,605,9493,0,44);next(44);

toggle(9490,L"高危：每帧持续授予全部超武（实验性）",extra.superweaponGrant);next();
note(L"默认关闭。对当前玩家的全部已注册超武，每个观察到的游戏帧执行一次原生持续授予，保留正常充能。关闭只停止后续授予，已有授予保留到本局结束。会改变超武状态，联机可能不同步。",85);
item(L"STATIC",L"持续授予超武：关闭",20,605,9491,0,44);next(44);

toggle(9405,L"独立超级武器面板",extra.superweaponPanel);next();
note(L"超武面板可拖动、折叠，点击超武后使用原生目标鼠标指针选择位置。",44);
toggle(9403,L"高危：暂停与逐帧（单机实验性）",(extra.moFeatures&16u)!=0);next();
label(L"暂停 / 恢复快捷键",20,306);{auto h=key(9454,extra.pauseKeys[0]);modernui::pressKey(h);modernui::keyboardOnly(h);}next();
label(L"前进一帧快捷键",20,306);{auto h=key(9455,extra.pauseKeys[1]);modernui::pressKey(h);modernui::keyboardOnly(h);}next();
note(L"仅单机／战役：暂停后按一次前进一帧。此项修改原生主循环；联机拒绝启用。切出游戏会自动恢复运行并取消待执行步进。",44);
item(L"STATIC",L"逐帧操作：关闭",20,605,9406,0,44);next(44);
item(L"STATIC",L"视角缩放：关闭",20,605,9093,0,48);next(48);
#ifdef RA2_UNIFIED
{auto h=placedControl({-3,{0,0,1,1}},L"COMBOBOX",L"",886,CBS_DROPDOWNLIST);choices(h,{L"仅鼠标",L"鼠标＋拖屏",L"全部",L"强制高刷（实验性 · 联机待验证）"},extra.scrollRefreshMode);}
#else
label(L"高刷策略（实验性）",20,260);choices(combo(886),{L"仅鼠标",L"鼠标＋拖屏",L"全部",L"强制高刷（实验性 · 联机待验证）"},extra.scrollRefreshMode);next();
number(887,L"画面目标刷新率 / 帧每秒",extra.scrollRefreshHz,L"30–500 · 默认 120");
EnableWindow(GetDlgItem(ui,886),FALSE);EnableWindow(GetDlgItem(ui,887),FALSE);
note(L"当前仅保留鼠标高刷；拖屏、全部及强制高刷暂不可用。",44);
item(L"STATIC",L"高刷策略：仅鼠标",20,605,888);next();
#endif

anywhereCheck=toggle(476,buildingmodes::placementCaption(extra.placementImplementation),buildAnywhereMode);next();
label(L"建造方式",20,180);choices(combo(9096,220,405,180),{L"高危：受控模式（默认）",L"高危：直接模式",L"原生事件（预览后点击）"},extra.placementImplementation);next();
label(L"已完成建筑",20,180);combo(9251,220,405,180);next();
label(L"切换自动放置预览",20,280);key(9252,extra.placementEventKey,345,280);next();
note(L"在当前建筑栏或防御栏选择已完成产品，按 Ctrl＋Alt＋G 预览地基，左键放置，右键或 Esc 取消。切换栏目、产品或原生工具会退出预览；游戏按原有规则检查落点。",85);
item(L"STATIC",L"功能状态：等待连接",20,605,807,0,44);next(44);
toggle(810,L"步兵强制进入建筑（暂不可用）",extra.c4Test,20,280);key(811,extra.c4Key,310,188,true);choices(combo(812,510,115,180),{L"停用",L"中键",L"侧键 1",L"侧键 2",L"右键",L"左键"},extra.c4Mouse==6?5:extra.c4Mouse);next();
label(L"进入实现",20,260);choices(combo(9180),{L"占领任务＋建筑格",L"爆破任务＋建筑格"},extra.c4Mode);next();
note(L"步兵强制进入暂时停用；已保存的配置、快捷键和鼠标绑定均不执行。高级进驻不受此项影响。",60);
item(L"STATIC",L"步兵强制进入建筑：关闭",20,605,813);next();
toggle(9791,L"远距离反潜（实验性）",extra.longRangeASW);next();
note(L"仅攻击模式下的原版驱逐舰：允许对己方传感器已探测的潜水单位使用反潜发射器。关闭时禁止选择远距反潜，已有模式不生效。",65);
toggle(9792,L"海豚穿刺（实验）",extra.dolphinPierce);next();
note(L"选中海豚后，在左下角切换模式。自动穿刺瞄准射程内敌人身后的有效格。向前模式在海豚停稳后朝正前方最远的合法格开火。",65);
item(L"STATIC",L"硬件断点：总计 4 槽 · 等待主线程检查",20,605,9473,0,44);next(44);
note(L"硬件断点总计 4 槽：科技全开、精确科技加强、玩家等级比较、控制全部、硬件黑幕显示、单机 FPS 各占 1 槽。实际占用未测定时可保存四槽内预设；启用时复核可用槽，槽位不足则不生效，关闭后释放。",65);
toggle(9097,L"科技加强",extra.techEnhance);next();
toggle(9768,L"实验：机场导弹生产",extra.airportMissileExperiment);next();
note(L"需同时开启科技加强。尝试无畏级和雷鸣潜艇导弹的原生生产，保留原生工厂与生产许可；导弹完成后的发射行为待实机确认。",65);
toggle(9769,L"实验：机场集结点",extra.airportRallyExperiment);next();
note(L"独立于科技加强。选中己方机场后点击有效地面格，使用原生集结点事件。",44);
label(L"加强实现",20,260);choices(combo(9470),{L"高危：规则数据（旧版）",L"实验性：精确科技等级（不改指令／规则）"},extra.techEnhanceImplementation);next();
toggle(9472,L"按等级 1 比较玩家科技等级（额外占一槽）",extra.techEnhanceCompareLevel);next();
item(L"STATIC",L"科技加强参数：关闭",20,605,9471,0,44);next(44);
note(L"开放奶牛、电影英雄等隐藏兵种。下方选择规则数据或精确科技等级实现；关闭后恢复原有科技等级。",44);
item(L"STATIC",L"科技加强：关闭",20,605,9098);next();
toggle(420,buildingmodes::technologyCaption(techImplementation),techMode,20,455);button(9607,L"展开设置",500,125);next();
label(L"实现方式",20,180);choices(combo(896,220,405,180),{L"高危：受控模式（默认）",L"高危：经典兼容",L"高危：直接模式",L"高危：原生面板（规则数据）",L"实验性：原生面板（参数拦截，不改指令／规则）"},techImplementation);next();
note(L"在原生建造栏开放许可清单中的项目。参数拦截通过一个硬件断点调整本方建造查询，保留工厂、阵营、海陆和限额条件；规则数据直接放宽建造规则，同时影响所有玩家和 AI。旧受控、经典模式可从工具箱生产，直接模式开放完整列表。关闭规则后，不再合法的在产项目可能被游戏取消。",85);
activeFoldGroup=9607;
toggle(9753,L"高危：硬件科技生产许可重查兼容",extra.techProductionCompatibility);next();
note(L"将本方许可清单扩展到侧栏以外的原生科技查询，用于补足生产过程中的许可复查。适用于参数拦截和精确科技等级模式，沿用现有断点槽位；关闭后按原范围查询。",65);
label(L"搜索科技许可",20,260);techSearch=edit(421,L"",290,335);SendMessageW(techSearch,EM_SETCUEBANNER,TRUE,(LPARAM)L"搜索名称或单位 ID");next();
techList=item(L"LISTBOX",L"",20,455,422,LBS_NOTIFY|WS_VSCROLL|WS_TABSTOP,152);
int listTop=rowY;button(423,L"生产所选",488,137);next();button(424,L"切换许可",488,137);next();button(425,L"全选",488,65);button(426,L"清空",560,65);next();button(427,L"兼容预设",488,137);rowY=listTop+164;
button(428,L"使用 INI 许可清单",20,285);button(814,L"取消所选类型的生产",320,305);next();
note(L"原生面板两种模式均请在游戏建造栏生产或取消；此清单只设置许可，不从工具箱下单。旧三种模式保留工具箱生产。完成建筑也可使用上方独立的原生事件放置。",65);
item(L"STATIC",L"生产进度：等待游戏",20,605,815,0,105);next(105);
activeFoldGroup=0;
label(L"操控入队实现",20,180);choices(combo(9750,210,415),{L"原生指令（无功能 Hook）"},0);EnableWindow(GetDlgItem(ui,9750),FALSE);next();
note(L"普通控制命令在 Runtime 游戏线程执行，不启用私有队列 Hook 或硬件断点。",85);
item(L"STATIC",L"操控私有队列：原实现",20,605,9751,0,65);next(65);
toggle(9191,L"原生命令入口观察（已停用）",false);EnableWindow(GetDlgItem(ui,9191),FALSE);next();
note(L"普通输入由公共消息入口与任务观察处理，不安装额外的命令观察 Hook。",65);
item(L"STATIC",L"原生命令仲裁：等待对局",20,605,9192,0,44);next(44);
note(L"使用游戏原生查询选择武器、检查射程和空中状态，供移动攻击、防空与飞机分配等功能使用。关闭时由工具箱读取字段计算。",85);
toggle(860,L"高危：操控其他玩家单位",extra.controlAll,20,455);button(9612,L"展开设置",500,125);next();
activeFoldGroup=9612;
label(L"控制实现",20,180);choices(combo(9250,210,415),{L"硬件控制（不改指令）",L"原生判定 Hook（高危）",L"Master 基本指令修改（高危）"},extra.controlImplementation);next();
note(L"开放跨所属方选中和下令。硬件模式保留单位归属，与科技功能共享断点；原生判定与 Master 模式可在下方切换。",65);
item(L"STATIC",L"跨玩家操控：等待连接",20,605,865);next();
activeFoldGroup=0;
toggle(9193,L"高危：命令使用单位所属方",extra.controlCommandOwner);next();
note(L"构造操控命令时使用单位当前所属方，配合原生判定 Hook 保留跨方指令的归属。联机同时开启事件所属方保留；硬件和 Master 模式使用各自的控制路径。",65);
item(L"STATIC",L"控制命令所属方：关闭",20,605,9194,0,44);next(44);
toggle(9196,L"高危：全图 CRC 原值镜像",extra.crcMapShadow,20,455);button(9613,L"展开设置",500,125);next();
note(L"在地图揭示后，向原生地图摘要提供揭示前的 MapIsClear 状态。新对局揭示前开启，配合自动或手动原生揭示；直接全图、MOD和局中加载暂不支持。",85);
activeFoldGroup=9613;
item(L"STATIC",L"高危 · 全图 CRC 原值镜像：关闭",20,605,9197,0,60);next(60);
activeFoldGroup=0;
toggle(9187,L"高危：保留事件所属方",extra.networkHousePreserve,20,455);button(9614,L"展开设置",500,125);next();
note(L"保留跨玩家操控事件的所属方信息，用于联机原生判定模式和原生变卖鼠标指针。与硬件控制、Master 模式互斥；切回原生判定模式后按已保存的开关恢复。",65);
activeFoldGroup=9614;
item(L"STATIC",L"事件所属方保留：关闭",20,605,9188,0,44);next(44);
activeFoldGroup=0;
EnableWindow(toggle(861,L"高危：切换操控方（暂不可用）",false),FALSE);next();
label(L"目标所属方（请明确选择）");next();
EnableWindow(combo(862,20,305,240),FALSE);EnableWindow(button(863,L"切换至所选玩家",340,285),FALSE);next();
EnableWindow(button(864,L"恢复原操控方",20,285),FALSE);next();
toggle(9253,L"高危：自毁选定单位的所属方",extra.destructSelectedOwner,20,455);EnableWindow(button(9185,L"立即自毁",500,125),extra.destructSelectedOwner);next();
note(L"自愿开启后，按快捷键或点击立即执行。读取游戏当下选定单位的所属方，一次提交原生整方自毁事件，影响其全部单位和建筑；混合所属方、选取过期或忙碌时拒绝且不补发。联机跨方需私有操控队列已接管，或“保留事件所属方”完整就绪；联机电脑方不支持。默认关闭、快捷键不绑定；不显示确认弹窗。",65);
label(L"自毁快捷键（默认不绑定）",20,306);key(9254,extra.destructSelectedOwnerKey);next();
note(L"必须使用独立快捷键；不允许与其他动作共享，即使已开启“执行所有匹配功能”。忙碌、失焦、聊天或超时后须重新按键。",44);
item(L"STATIC",L"",20,605,9186,0,52);pageControls.back().feedbackHidden=true;next(52);

toggle(9189,L"高危：原生变卖鼠标指针允许对手建筑",extra.nativeSellCursor);next();
note(L"启用后请自行点击游戏原版 $ 变卖按钮，再指向对手建筑。只放宽所属方资格，仍检查建筑能否出售；单机电脑建筑调用原版 Sell 接收器；其余沿用原版构造入队。联机电脑建筑不生效，原生鼠标指针仍需所属方保留已启用；与下面的特殊键鼠入口独立。",65);
item(L"STATIC",L"原生变卖鼠标指针：关闭",20,605,9190,0,44);next(44);
extraControls[SellEnemyEnabled]=toggle(722,L"快捷键变卖对手建筑（直接组包，暂不可用）",false);EnableWindow(extraControls[SellEnemyEnabled],FALSE);next();
item(L"STATIC",L"快捷键变卖：暂不可用",20,605,9540,0,44);next(44);
note(L"直接组包入口已停用，旧配置也不会启用。原生变卖鼠标指针仍使用上方的独立开关。",65);

toggle(788,L"优先执行增强指令",extra.overrideNative);next();
note(L"用于增强操作与普通地面命令冲突的情况；仅对支持的鼠标操作生效。",44);
label(L"移动指令兼容模式",20,260);megaQueueCombo=combo(761);choices(megaQueueCombo,{L"标准（推荐）",L"兼容模式（实验性）"},megaQueueMode);next();
label(L"维修与出售兼容模式",20,260);objectQueueCombo=combo(762);choices(objectQueueCombo,{L"标准（推荐）",L"兼容模式（实验性）"},objectQueueMode);next();
note(L"兼容模式需重启游戏和工具箱后生效。通常保持标准模式即可。",44);
// Retain the disabled compatibility control for old configuration handlers;
// it is not presented as an adjustable option.
schedulerEntryCombo=placedControl({-3,{0,0,1,1}},L"COMBOBOX",L"",760,CBS_DROPDOWNLIST);
choices(schedulerEntryCombo,{L"自动"},0);EnableWindow(schedulerEntryCombo,FALSE);ShowWindow(schedulerEntryCombo,SW_HIDE);




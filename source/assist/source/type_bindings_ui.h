// All editable unit bindings are based on the persistent catalogue, not the
// live match snapshot. Runtime selection still resolves IDs against the match.
static int selectedTypeIndex(){
 int pos=int(SendMessageW(typeList,CB_GETCURSEL,0,0));if(pos<0)return -1;
 int index=int(SendMessageW(typeList,CB_GETITEMDATA,pos,0));
 return index>=0&&index<int(savedTypes.types.size())&&savedTypes.types[index].kind!=7?index:-1;
}
static WORD typeBinding(const char* id){for(auto&b:typeBindings)if(b.id==id)return b.key;return 0;}
static WORD comparableKey(WORD k){auto value=keygesture::normalize(k);return keygesture::mode(value)==keygesture::Mode::Hold?WORD(value&~keygesture::ModeMask):value;}
static bool automaticKeyConflict(WORD key){
 if(extra.allHotkeys||!LOBYTE(key))return false;const WORD normalized=comparableKey(key);
 for(auto binding:extra.automaticKeys)if(comparableKey(WORD(binding))==normalized)return true;return false;
}
static bool keyConflict(WORD key,const std::string& ignore,bool toggle){
 if(!LOBYTE(key))return false;
 if(LOBYTE(extra.destructSelectedOwnerKey)&&hotkeyroute::canonical(key)==hotkeyroute::canonical(WORD(extra.destructSelectedOwnerKey)))return true;
 if(extra.allHotkeys)return false;key=comparableKey(key);
 for(auto k:hotkeys)if(comparableKey(k)==key)return true;
 if(automaticKeyConflict(key))return true;
 if(extra.nativePip&&comparableKey(WORD(extra.nativePipKey))==key)return true;
 for(auto&b:swBindings)if(comparableKey(b.key)==key)return true;
 if(ignore.empty())for(auto&b:typeBindings)if(comparableKey(b.key)==key)return true;
 if(comparableKey(idleAircraftKey)==key)return true;
 // Keep this list aligned with registerKeys, including optional active routes.
 if(extra.sidebarEnabled&&comparableKey(WORD(extra.sidebarKey))==key)return true;
 if(extra.viewZoomEnabled)for(auto binding:extra.viewZoomKeys)if(comparableKey(WORD(binding))==key)return true;
 if(comparableKey(WORD(extra.stickyKey))==key)return true;
 for(auto binding:extra.missionModeKeys)if(comparableKey(WORD(binding))==key)return true;
 if(extra.watchEnabled||extra.watchSecondary)for(auto binding:extra.watchKeys)if(comparableKey(WORD(binding))==key)return true;
 for(auto social:socialKeys)if(comparableKey(social)==key)return true;
 if(featureavailability::VariantSelection&&comparableKey(WORD(extra.variantKey))==key)return true;
 if(comparableKey(WORD(extra.placementEventKey))==key)return true;
 return (!toggle&&comparableKey(csKey)==key)||comparableKey(advancedKey)==key||comparableKey(unloadKey)==key||comparableKey(ejectKey)==key||comparableKey(csHoldKey)==key||comparableKey(magnetronKey)==key;
}
static bool destructOwnerKeyConflict(WORD key){
 if(!LOBYTE(key))return false;
 const auto physical=hotkeyroute::canonical(key);auto same=[&](uint32_t chord){return LOBYTE(chord)&&hotkeyroute::canonical(WORD(chord))==physical;};
 for(auto chord:hotkeys)if(same(chord))return true;
 for(auto chord:extra.automaticKeys)if(same(chord))return true;
 for(const auto&b:swBindings)if(same(b.key))return true;
 for(const auto&b:typeBindings)if(same(b.key))return true;
 for(auto chord:socialKeys)if(same(chord))return true;
 for(auto chord:extra.watchKeys)if(same(chord))return true;
 for(auto chord:extra.viewZoomKeys)if(same(chord))return true;
 for(auto chord:extra.missionModeKeys)if(same(chord))return true;
 for(auto chord:extra.formationKeys)if(same(chord))return true;
 for(auto chord:extra.pauseKeys)if(same(chord))return true;
 if(featureavailability::VariantSelection&&same(extra.variantKey))return true;
 for(uint32_t chord:{uint32_t(idleAircraftKey),uint32_t(csKey),uint32_t(advancedKey),uint32_t(unloadKey),uint32_t(ejectKey),uint32_t(csHoldKey),uint32_t(magnetronKey),extra.placementEventKey,extra.stickyKey,extra.sidebarKey,extra.overlayKey})if(same(chord))return true;
 return false;
}
static void syncTypeConfig(){
 if(!shared)return;
 if(memcmp(&shared->featureConfig,&featureTypes,sizeof featureTypes)){InterlockedIncrement(&shared->featureConfigSeq);MemoryBarrier();memcpy(&shared->featureConfig,&featureTypes,sizeof featureTypes);MemoryBarrier();InterlockedIncrement(&shared->featureConfigSeq);}
 if(memcmp(&shared->oreConfig,&oreTypes,sizeof oreTypes)){InterlockedIncrement(&shared->oreConfigSeq);MemoryBarrier();memcpy(&shared->oreConfig,&oreTypes,sizeof oreTypes);MemoryBarrier();InterlockedIncrement(&shared->oreConfigSeq);}
 shared->flags=flags();shared->repairMs=repairMs;shared->advancedRangeCells=advancedRangeCells;shared->advancedKey=advancedKey;shared->magnetronKey=magnetronKey;shared->csHoldKey=csHoldKey;shared->pathTimeout=pathTimeout;shared->veteranPercent=veteranPercent;shared->elitePercent=elitePercent;uint8_t mask[MaxTypes]{};
 static uint32_t syncedRevision,syncedMatch;static int syncedCount=-1;
 if(syncedRevision==settingsRevision&&syncedMatch==snap.match&&syncedCount==snap.typeCount&&shared->csMatch==snap.match)return;
 syncedRevision=settingsRevision;syncedMatch=snap.match;syncedCount=snap.typeCount;
 for(int i=0;i<snap.typeCount&&i<MaxTypes;++i)mask[i]=csUnits.count(snap.types[i].id)!=0;
 if(shared->csMatch==snap.match&&!memcmp(shared->csAllowed,mask,sizeof mask))return;
 InterlockedIncrement(&shared->csSeq);MemoryBarrier();shared->csMatch=snap.match;memcpy(shared->csAllowed,mask,sizeof mask);MemoryBarrier();InterlockedIncrement(&shared->csSeq);
}
static void typeBindingFields(){
 ControlUpdate guard;
 int i=selectedTypeIndex();const char*id=i>=0?savedTypes.types[i].id:"";
 SendMessageW(typeKey,HKM_SETHOTKEY,typeBinding(id),0);SendMessageW(typeCS,BM_SETCHECK,csUnits.count(id)?BST_CHECKED:BST_UNCHECKED,0);
 EnableWindow(typeCS,featureavailability::AutoCS&&i>=0&&(savedTypes.types[i].kind==16||savedTypes.types[i].kind==40));
}
static void fillTypeBindings(bool force){
 if(SendMessageW(typeList,CB_GETDROPPEDSTATE,0,0))return;
 static uint32_t previousRevision=~0u;if(!force&&previousRevision==catalogueRevision)return;previousRevision=catalogueRevision;
 // Catalogue revision already guards the non-forced path. Explicit edit
 // callers force refresh, so a second full string hash cannot avoid a rebuild.
 int old=selectedTypeIndex();std::string id=old>=0?savedTypes.types[old].id:"";
 SendMessageW(typeList,WM_SETREDRAW,FALSE,0);SendMessageW(typeList,CB_RESETCONTENT,0,0);
 SendMessageW(typeList,CB_INITSTORAGE,savedTypes.types.size(),savedTypes.types.size()*160);int chosen=0;
 for(size_t i=0;i<savedTypes.types.size();++i){auto&t=savedTypes.types[i];if(t.kind==7)continue;
  std::wstring line=std::wstring((const wchar_t*)t.name)+L" ["+wide(t.id)+L"] · "+keyText(typeBinding(t.id))+(csUnits.count(t.id)?L" · CS":L"");
  int members=typekeys::groupSize(typeBindings,typeBinding(t.id));if(members>1)line+=L" · 组合 "+std::to_wstring(members)+L" 种";
  if(t.kind<0)line+=L" · 待识别";
  int pos=int(SendMessageW(typeList,CB_ADDSTRING,0,(LPARAM)line.c_str()));
  if(pos>=0){SendMessageW(typeList,CB_SETITEMDATA,pos,i);if(id==t.id)chosen=pos;}
 }
 if(SendMessageW(typeList,CB_GETCOUNT,0,0)>0)SendMessageW(typeList,CB_SETCURSEL,chosen,0);
 SendMessageW(typeList,WM_SETREDRAW,TRUE,0);InvalidateRect(typeList,nullptr,TRUE);
 typeBindingFields();
}
static void bindType(bool remove){
 int i=selectedTypeIndex();if(i<0){notify(L"请先选中列表中的单位；离线也可以绑定。");return;}
 std::string id=savedTypes.types[i].id;WORD key=remove?0:WORD(SendMessageW(typeKey,HKM_GETHOTKEY,0,0));
 if(keyConflict(key,id,false)){notify(L"此快捷键已经被其他功能使用，请换一个。");return;}
 auto it=std::find_if(typeBindings.begin(),typeBindings.end(),[&](const Binding&b){return b.id==id;});
 if(!LOBYTE(key)){if(it!=typeBindings.end())typeBindings.erase(it);}
 else if(it!=typeBindings.end())it->key=key;
 else if(typeBindings.size()<512)typeBindings.push_back({id,key});
 else {notify(L"单位快捷键已达上限。");return;}
 typeTap.clear();bool persisted=save();registerKeys();fillTypeBindings(true);
 notify(!persisted?L"保存失败：请检查 Assist.ini 所在目录的写入权限。":
   LOBYTE(key)?typekeys::implicitDouble(typeBindings,key)?L"组合已保存：同快捷键合并选中，单按屏幕内、双按全图。":L"组合已保存：同手势合并选中，按配置的按下/松开手势触发；双击手势选全图。":L"已解除此单位快捷键。");
}

static void featureTypeFields(){ControlUpdate guard;const auto&f=featureTypes.filters[featureTypeIndex];
 SendMessageW(GetDlgItem(ui,791),BM_SETCHECK,f.custom?BST_CHECKED:BST_UNCHECKED,0);
 SetWindowTextW(GetDlgItem(ui,792),featureTypeText[featureTypeIndex].c_str());
}

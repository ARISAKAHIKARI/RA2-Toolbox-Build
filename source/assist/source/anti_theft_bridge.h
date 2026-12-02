// YRpp InfantryTypeClass: Ivan +EAE, Infiltrate +EBE, C4 +EC2, Engineer +EC3.
// Only raw capability reads here; ranking remains in the controller planner.
static bool antiTheftThreat(uint32_t p,uint32_t house){
 if(!p||kind(p)!=1||!nativeEnemy(p,house)||get<int>(p+0x6C)<=0||!get<bool>(p+0x74))return false;
 uint32_t t=typeOf(p,1);return t&&(get<bool>(t+0xEAE)||get<bool>(t+0xEBE)||get<bool>(t+0xEC2)||get<bool>(t+0xEC3));
}
static bool antiTheftBuilding(uint32_t p,bool reuseType=false){
 if(!p||kind(p)!=3||!refreshFeatureTypes())return false;
 const uint32_t type=typeOf(p,3);if(type<0x10000)return false;
 // Planning still checks each live building. Buildings of the same type
 // share the rule verdict for this frame and filter revision. Live delivery
 // and sealed readers keep their independent type evidence.
 struct TypeDecision {uint32_t type=0,match=0;int frame=-1;long revision=-1;bool allowed=false;};
 static TypeDecision byType[128];
 auto&previous=byType[((type>>4)^(type>>12)^(type>>20))&127u];
 const bool memoize=reuseType&&!sampleReadDepth;
 if(memoize&&previous.type==type&&previous.match==match&&previous.frame==snap.frame&&
    previous.revision==featureConfigRevision)return previous.allowed;
 char id[24]{};if(!read(type+0x24,id,23))return false;
 const bool allowed=featureConfig.filters[featuretypes::AntiTheftDefense].custom?
  featuretypes::allowed(featureConfig,featuretypes::AntiTheftDefense,id):
  oreconfig::equal(id,"NALASR")||oreconfig::equal(id,"GAPILL")||oreconfig::equal(id,"YAGGUN");
 if(memoize)previous={type,match,snap.frame,featureConfigRevision,allowed};
 return allowed;
}

#pragma once
#include <cstdint>
#include <string>
namespace assist::targetselection {
constexpr int clampUnengaged(int n){return n<-500?-500:n>500?500:n;}
struct ThreatOptions {int unengaged100=-100;bool fullRings=false,continuous=true;};
constexpr uint32_t packThreatOptions(ThreatOptions o){
 return uint32_t(clampUnengaged(o.unengaged100)+500)|(o.fullRings?1024u:0u)|(o.continuous?2048u:0u);
}
constexpr uint32_t DefaultThreatOptions=packThreatOptions({});
constexpr ThreatOptions unpackThreatOptions(uint32_t n){
 const unsigned value=n&1023u;
 if((n&~4095u)||value>1000u)return {};
 return {int(value)-500,(n&1024u)!=0,(n&2048u)!=0};
}
inline bool parseUnengaged100(const wchar_t* p,int& result){
 if(!p||!*p)return false;
 int sign=1;if(*p==L'-'||*p==L'+'){if(*p==L'-')sign=-1;++p;}
 if(*p<L'0'||*p>L'9')return false;
 int whole=0;
 while(*p>=L'0'&&*p<=L'9'){whole=whole*10+int(*p++-L'0');if(whole>5)return false;}
 int fraction=0,digits=0;
 if(*p==L'.'){
  ++p;if(*p<L'0'||*p>L'9')return false;
  while(*p>=L'0'&&*p<=L'9'){if(++digits>2)return false;fraction=fraction*10+int(*p++-L'0');}
 }
 if(*p)return false;
 if(digits==1)fraction*=10;
 const int n=whole*100+fraction;if(n>500)return false;
 result=sign*n;return true;
}
inline std::wstring formatUnengaged100(int n){
 n=clampUnengaged(n);const bool neg=n<0;if(neg)n=-n;
 return (neg?std::wstring(L"-"):std::wstring())+std::to_wstring(n/100)+L"."+
  (n%100<10?L"0":L"")+std::to_wstring(n%100);
}
}

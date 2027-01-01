#include "triaevum_ocarina_toggle.h"
#include <cstdio>
#include <map>
using T=Oot3dNativeGame::OcarinaToggle;
int bad=0; void C(bool b,const char*n){ if(!b){++bad;std::printf("FAIL %s\n",n);} }
int main(){ T t; const uint32_t R=T::kRight,B=T::kB,ZR=0x8000;
 C(t.Apply(R,false)==R,"opens"); C(t.Apply(R,true)==R,"same press held does not close"); C(t.Apply(0,true)==0,"release");
 C(t.Apply(R|ZR,true)==(B|ZR),"second press is B"); C(t.Apply(R,false)==B,"stays B until released, no reopening"); C(t.Apply(0,false)==0,"released");
 C(t.Apply(R,false)==R,"opens again"); t.Apply(0,false); C(t.Apply(B,true)==B,"circle untouched"); C(t.Apply(0x1|ZR,true)==(0x1|ZR),"notes untouched");
 std::map<uint32_t,uint32_t> m{{0x656B1C,0x006F72FC},{0x72F5C4,0x006F72FC},{0x006F733C,1}};
 auto g=[&](uint32_t a){auto i=m.find(a);return i==m.end()?0u:i->second;};
 C(T::Playing(g,g),"ocarina"); m[0x006F733C]=0; C(!T::Playing(g,g),"song list"); m[0x006F733C]=1; m[0x006F733D]=1; C(!T::Playing(g,g),"transition");
 m[0x006F733D]=0; m[0x72F5C8]=5; C(!T::Playing(g,g),"leaving"); m[0x72F5C8]=0; m[0x72F5C4]=9; C(!T::Playing(g,g),"other screen"); m.clear(); C(!T::Playing(g,g),"no game");
 std::printf("bad=%d\n",bad); return bad; }

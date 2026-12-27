// The Map tab: our own chart with every Site of Grace on it. Drag to move, wheel to zoom, double-click to go.
#pragma once
#include "map.h"
struct Pin { int g; Engine::MapPos at; float x,z; uint32_t flag; bool lit; };
struct MapView { float cx=0, cz=0, s=0, tx=0, tz=0, ts=0; };
static std::vector<Pin> pins; static Chart charts[3]; static std::future<Chart> chartJob[3]; static bool chartAsked[3]; static MapView view[3];
static int mapLayer=0, mapSel=-1; static bool pinsUnplaced=false;
static bool isPinned(uint32_t id) { return std::find(pinPlaces.begin(),pinPlaces.end(),id)!=pinPlaces.end(); }
static void pinPlace(uint32_t id) { auto i=std::find(pinPlaces.begin(),pinPlaces.end(),id); if (i==pinPlaces.end()) { pinPlaces.push_back(id); say("Added to Favorites"); } else { pinPlaces.erase(i); say("Removed from Favorites"); } saveSettings(); }
static bool pinButton(bool on) { return ImGui::Button(on?"Unpin":"Pin",ImVec2(74,36)); }

static void buildPins() {
  if (!pins.empty() || !E.itemsReady || E.land.empty()) return;
  for (int i=0;i<(int)IM_ARRAYSIZE(kGraces);i++) { if (kGraces[i].id==11102950) continue; auto* s=E.graceSpot(kGraces[i].id); if (!s) continue; auto m=E.place(*s); if (m.layer<0) { pinsUnplaced=true; continue; } pins.push_back({i,m,m.x,m.z,s->flag,false}); }
  // Nudge apart the ones that sit on top of each other, like the many floors of a castle.
  for (int it=0;it<40;it++) for (size_t a=0;a<pins.size();a++) for (size_t b=a+1;b<pins.size();b++) { if (pins[a].at.layer!=pins[b].at.layer) continue; float dx=pins[b].x-pins[a].x, dz=pins[b].z-pins[a].z, d=sqrtf(dx*dx+dz*dz); const float want=30; if (d>=want) continue;
      if (d<.01f) { dx=cosf((float)b*2.4f); dz=sinf((float)b*2.4f); d=1; } const float k=(want-std::min(d,want))/d*.5f; pins[a].x-=dx*k; pins[a].z-=dz*k; pins[b].x+=dx*k; pins[b].z+=dz*k; }
}
static ImU32 pinColor(int cat, float a) { return cat==0?ImGui::GetColorU32(ImVec4(.93f,.45f,.36f,a)):cat==7?gold(a):ImGui::GetColorU32(ImVec4(.72f,.80f,.86f,a)); }
static void focusOn(int g) { for (auto& p:pins) if (p.g==g) { mapSel=g; mapLayer=p.at.layer; auto& v=view[mapLayer]; v.tx=p.x; v.tz=p.z; v.ts=std::max(v.ts,.42f); } }

static void tabMap() {
  static char q[64]=""; static int show=0; int go=-1; buildPins();
  // top row: layers, search, filter
  const char* ln[]={"Lands Between","Underground","Realm of Shadow"}; for (int i=0;i<3;i++) { if (i) ImGui::SameLine(0,4); bool on=mapLayer==i; if (on) { ImGui::PushStyleColor(ImGuiCol_Button,ImVec4(.40f,.33f,.21f,1)); ImGui::PushStyleColor(ImGuiCol_Text,GOLD); } if (ImGui::Button(ln[i])) mapLayer=i; if (on) ImGui::PopStyleColor(2); }
  ImGui::SameLine(0,14); ImGui::SetNextItemWidth(190); ImGui::InputTextWithHint("##w","Find a place...",q,sizeof q); ImGui::SameLine(); ImGui::SetNextItemWidth(-1);
  if (ImGui::BeginCombo("##f",show==0?"Every grace":show==1?"Found":show==2?"Not found yet":kGraceCats[show-3])) { for (int i=0;i<3+(int)IM_ARRAYSIZE(kGraceCats);i++) if (ImGui::Selectable(i==0?"Every grace":i==1?"Found":i==2?"Not found yet":kGraceCats[i-3],show==i)) show=i; ImGui::EndCombo(); }
  auto d=ImGui::GetWindowDrawList(); const ImVec2 o=ImGui::GetCursorScreenPos(), z(ImGui::GetContentRegionAvail().x,ImGui::GetContentRegionAvail().y-92), e(o.x+z.x,o.y+z.y); const ImVec2 mid(o.x+z.x/2,o.y+z.y/2), m=ImGui::GetIO().MousePos;
  const bool locked=mapLayer==2 && !gDlc;
  // the chart is drawn on another thread the first time
  for (int i=0;i<3;i++) { if (!E.land.empty() && !chartAsked[i] && (i==mapLayer || charts[mapLayer].ok)) { chartAsked[i]=true; auto land=E.land; chartJob[i]=std::async(std::launch::async,[land,i]{ return chart::make(land,i); }); }
    if (chartJob[i].valid() && chartJob[i].wait_for(std::chrono::seconds(0))==std::future_status::ready) { charts[i]=chartJob[i].get(); chart::upload(charts[i]); auto& v=view[i]; v.tx=v.cx=charts[i].x0+charts[i].size/2; v.tz=v.cz=charts[i].z1-charts[i].size/2; v.ts=v.s=std::min(z.x,z.y)/charts[i].size*1.04f; } }
  auto& C=charts[mapLayer]; auto& V=view[mapLayer]; const bool ready=C.ok && !locked;
  d->AddRectFilled(o,e,IM_COL32(9,10,10,255)); ImGui::SetNextItemAllowOverlap(); ImGui::InvisibleButton("map",z); ImGui::SetItemKeyOwner(ImGuiKey_MouseWheelY); const bool over=ImGui::IsItemHovered(), held_=ImGui::IsItemActive(); int hot=-1;
  auto X=[&](float x){ return mid.x+(x-V.cx)*V.s; }; auto Y=[&](float zz){ return mid.y-(zz-V.cz)*V.s; };
  if (ready) {
    const float lo=std::min(z.x,z.y)/C.size*.9f, hi=1.6f; static ImVec2 from; static bool panning=false;
    if (over && ImGui::GetIO().MouseWheel!=0) { const float wx=V.tx+(m.x-mid.x)/V.ts, wz=V.tz-(m.y-mid.y)/V.ts; V.ts=std::clamp(V.ts*powf(1.28f,ImGui::GetIO().MouseWheel),lo,hi); V.tx=wx-(m.x-mid.x)/V.ts; V.tz=wz+(m.y-mid.y)/V.ts; }   // zoom towards the pointer
    if (ImGui::IsItemActivated()) { from=m; panning=false; } if (held_ && (panning || fabsf(m.x-from.x)+fabsf(m.y-from.y)>5)) { panning=true; auto dl=ImGui::GetIO().MouseDelta; V.tx-=dl.x/V.ts; V.tz+=dl.y/V.ts; V.cx=V.tx; V.cz=V.tz; }
    V.tx=std::clamp(V.tx,C.x0,C.x0+C.size); V.tz=std::clamp(V.tz,C.z1-C.size,C.z1); const float k=1-expf(-ImGui::GetIO().DeltaTime*14); V.cx+=(V.tx-V.cx)*k; V.cz+=(V.tz-V.cz)*k; V.s+=(V.ts-V.s)*k;
    d->PushClipRect(o,e,true); d->AddImage((ImTextureID)(intptr_t)C.tex,ImVec2(X(C.x0),Y(C.z1)),ImVec2(X(C.x0+C.size),Y(C.z1-C.size)));
    // which graces are lit: a few flags each frame
    { static size_t at=0; static DWORD fresh=0; if (E.info.loaded && !pins.empty()) { if (GetTickCount()-fresh>4000) { fresh=GetTickCount(); E.forgetFlagCache(); } for (int n=0;n<24;n++) { auto& p=pins[at++%pins.size()]; p.lit=p.flag && E.getFlag(p.flag); } } }
    auto shown_=[&](const Pin& p){ auto& g=kGraces[p.g]; if (p.at.layer!=mapLayer || (g.dlc&&!gDlc)) return false; if (*q) return has(g.name,q)||has(g.region,q); return show==0 || (show==1?p.lit:show==2?!p.lit:g.cat==show-3); };
    // nearest pin under the pointer
    float best=15*15; if (over && !panning) for (auto& p:pins) { if (!shown_(p)) continue; float dx=X(p.x)-m.x, dy=Y(p.z)-m.y, dd=dx*dx+dy*dy; if (dd<best) { best=dd; hot=p.g; } }
    const float r=std::clamp(3.4f+V.s*9,3.6f,8.f); const float t=GetTickCount()/1000.f;
    for (int pass=0;pass<2;pass++) for (auto& p:pins) { if (!shown_(p)) continue; const bool sel=p.g==mapSel, h=p.g==hot; if ((sel||h)!=(pass==1)) continue; const ImVec2 c(X(p.x),Y(p.z)); if (c.x<o.x-20||c.x>e.x+20||c.y<o.y-20||c.y>e.y+20) continue; const int cat=kGraces[p.g].cat; const float rr=r*(sel||h?1.35f:1);
      if (p.lit || sel || h) { d->AddCircleFilled(c,rr*2.3f,pinColor(cat,.13f),16); if (cat==7) d->AddLine(ImVec2(c.x,c.y-rr*2.4f),ImVec2(c.x,c.y+rr*1.8f),pinColor(cat,.45f),1.2f); }
      gem(d,c.x,c.y,rr+1.6f,IM_COL32(8,7,6,230)); gem(d,c.x,c.y,rr,pinColor(cat,p.lit||sel||h?1.f:.62f)); if (!p.lit) gem(d,c.x,c.y,rr*.52f,IM_COL32(20,17,13,255));
      if (isPinned(kGraces[p.g].id)) d->AddCircle(c,rr*1.9f,gold(.8f),20,1.2f);
      if (sel) { const float w=rr*2.1f+sinf(t*3.4f)*1.6f; gem(d,c.x,c.y,w,gold(.95f),false); } }
    // big faint region names while zoomed out
    if (V.s<.34f) { static std::vector<std::pair<std::string,std::array<float,3>>> reg[3]; static size_t made[3]; if (made[mapLayer]!=pins.size()) { made[mapLayer]=pins.size(); std::unordered_map<std::string,std::array<float,3>> r; for (auto& p:pins) if (p.at.layer==mapLayer && kGraces[p.g].cat==7) { auto& a=r[kGraces[p.g].region]; a[0]+=p.x; a[1]+=p.z; a[2]++; } reg[mapLayer].assign(r.begin(),r.end()); std::sort(reg[mapLayer].begin(),reg[mapLayer].end(),[](auto& a,auto& b){ return a.second[2]>b.second[2]; }); }
      const float a=std::clamp((.34f-V.s)/.08f,0.f,1.f)*.95f; std::vector<ImVec4> taken; for (auto& r:reg[mapLayer]) { if (r.second[2]<3 || r.first=="Realm of Shadow") continue; std::string t; for (char ch:r.first) t+=(char)toupper((unsigned char)ch); const float fs_=std::clamp(14*V.s/.09f,14.f,26.f); ImVec2 w=title->CalcTextSizeA(fs_,1e9f,0,t.c_str()); ImVec2 p(X(r.second[0]/r.second[2])-w.x/2,Y(r.second[1]/r.second[2])-w.y/2);
        ImVec4 b(p.x-6,p.y-3,p.x+w.x+6,p.y+w.y+3); bool clash=false; for (auto& u:taken) clash|=b.x<u.z&&b.z>u.x&&b.y<u.w&&b.w>u.y; if (clash) continue; taken.push_back(b);   // busiest regions first
        for (int k=0;k<8;k++) d->AddText(title,fs_,ImVec2(p.x+cosf(k*.785f)*1.8f,p.y+sinf(k*.785f)*1.8f),IM_COL32(8,7,5,(int)(150*a)),t.c_str()); d->AddText(title,fs_,p,ImGui::GetColorU32(ImVec4(.96f,.88f,.70f,a)),t.c_str()); } }
    // you
    auto me=E.you(); if (me.layer==mapLayer) { const ImVec2 c(X(me.x),Y(me.z)); const float w=fmodf(t*.8f,1.f); d->AddCircle(c,7+w*16,IM_COL32(150,215,255,(int)(200*(1-w))),28,1.6f); d->AddCircleFilled(c,5.6f,IM_COL32(8,10,12,255)); d->AddCircleFilled(c,4.2f,IM_COL32(160,220,255,255)); }
    // names: the chosen one, the one under the pointer, then as many as fit without touching
    std::vector<ImVec4> used; auto label=[&](const Pin& p, bool force){ const char* n=kGraces[p.g].name; const ImVec2 w=ImGui::CalcTextSize(n); ImVec2 a(X(p.x)-w.x/2,Y(p.z)+r+5); if (force) { a.x=std::clamp(a.x,o.x+6,std::max(o.x+6,e.x-w.x-6)); if (a.y+w.y>e.y-4) a.y=Y(p.z)-r-8-w.y; } ImVec4 b(a.x-5,a.y-1,a.x+w.x+5,a.y+w.y+1);
      if (!force) { if (b.x<o.x||b.z>e.x||b.y<o.y||b.w>e.y) return; for (auto& u:used) if (b.x<u.z&&b.z>u.x&&b.y<u.w&&b.w>u.y) return; } used.push_back(b);
      if (force) { d->AddRectFilled(ImVec2(b.x,b.y),ImVec2(b.z,b.w),IM_COL32(10,9,8,225),3); d->AddRect(ImVec2(b.x,b.y),ImVec2(b.z,b.w),gold(.45f),3); } else d->AddText(ImVec2(a.x+1,a.y+1),IM_COL32(0,0,0,220),n);
      d->AddText(a,force?gold(1):ImGui::GetColorU32(ImVec4(.92f,.89f,.83f,.86f)),n); };
    for (auto& p:pins) if (shown_(p) && p.g==hot) label(p,true); for (auto& p:pins) if (shown_(p) && p.g==mapSel && p.g!=hot) label(p,true);
    if (V.s>.24f || *q || show>2) for (auto& p:pins) if (p.g!=hot && p.g!=mapSel && shown_(p)) label(p,false);
    d->PopClipRect();
    if (hot>=0) ImGui::SetMouseCursor(ImGuiMouseCursor_Hand); if (over && ImGui::IsMouseDoubleClicked(0) && hot>=0) { mapSel=hot; go=hot; } else if (ImGui::IsItemDeactivated() && !panning && over && hot>=0) mapSel=hot;
    // key
    { const ImVec2 k(o.x+14,e.y-16); struct { const char* n; int cat; bool lit; } L[]={{"Grace",7,true},{"Dungeon",3,true},{"Boss room",0,true},{"Not found yet",7,false}}; float x=k.x, len=0; for (auto& l:L) len+=32+ImGui::CalcTextSize(l.n).x; d->AddRectFilled(ImVec2(o.x+1,e.y-32),ImVec2(o.x+len+8,e.y-1),IM_COL32(9,9,9,205)); for (auto& l:L) { gem(d,x,k.y,5,pinColor(l.cat,l.lit?1.f:.62f)); if (!l.lit) gem(d,x,k.y,2.6f,IM_COL32(20,17,13,255)); d->AddText(ImVec2(x+10,k.y-10),IM_COL32(200,192,176,210),l.n); x+=24+ImGui::CalcTextSize(l.n).x+8; } }
  }
  if (ready && pins.empty()) { const char* t="Couldn't match the graces to this copy of the game"; ImVec2 w=ImGui::CalcTextSize(t); d->AddText(ImVec2(mid.x-w.x/2,o.y+12),ImGui::GetColorU32(RED),t); }
  d->AddRect(o,e,gold(.45f)); for (int c=0;c<4;c++) gem(d,c&1?e.x:o.x,c&2?e.y:o.y,4,gold(.95f));
  const ImVec2 after=ImGui::GetCursorScreenPos();
  if (!ready) { const char* t=locked?"Only turn this on if you own Shadow of the Erdtree":C.ok||chartJob[mapLayer].valid()?"Drawing the map...":E.itemsReady&&!E.land.empty()&&chartAsked[mapLayer]?"The game didn't say where these places are":E.state==Attached?"Load your character and the map will appear":"Open Elden Ring and load in, and the map will appear";
    ImVec2 w=ImGui::CalcTextSize(t); d->AddText(ImVec2(mid.x-w.x/2,mid.y-w.y/2),ImGui::GetColorU32(DIM),t); if (locked) { ImGui::SetCursorScreenPos(ImVec2(mid.x-85,mid.y+18)); if (ImGui::Button("I own the DLC",ImVec2(170,34))) { gDlc=true; saveSettings(); } } }
  // search results on top of the map
  if (*q && !pins.empty()) { std::vector<const Pin*> hit; for (auto& p:pins) if ((!kGraces[p.g].dlc||gDlc) && (has(kGraces[p.g].name,q)||has(kGraces[p.g].region,q))) hit.push_back(&p); const float rows=std::clamp((float)hit.size(),1.f,9.f);
    ImGui::SetCursorScreenPos(ImVec2(e.x-308,o.y+8)); ImGui::PushStyleColor(ImGuiCol_ChildBg,ImVec4(.05f,.045f,.04f,.94f)); ImGui::BeginChild("hits",ImVec2(300,rows*29+18),ImGuiChildFlags_Borders|ImGuiChildFlags_AlwaysUseWindowPadding);
    for (auto* p:hit) { ImGui::PushID(p->g); if (ImGui::Selectable("##h",mapSel==p->g,ImGuiSelectableFlags_AllowDoubleClick)) { focusOn(p->g); if (ImGui::IsMouseDoubleClicked(0)) go=p->g; } ImGui::SameLine(10); ImGui::TextUnformatted(kGraces[p->g].name); if (ImGui::IsItemHovered()||ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenOverlapped)) ImGui::SetTooltip("%s",kGraces[p->g].region); ImGui::PopID(); }
    if (hit.empty()) ImGui::TextColored(DIM,"Nothing matches."); ImGui::EndChild(); ImGui::PopStyleColor(); }
  ImGui::SetCursorScreenPos(after);
  // what's chosen
  const bool any=mapSel>=0; auto& g=kGraces[any?mapSel:0]; const bool can=E.canWarp()&&(!g.dlc||gDlc);
  ImGui::PushFont(title); ImGui::TextColored(GOLD,"%s",any?g.name:"Pick a grace"); ImGui::PopFont(); ImGui::SameLine(0,14); ImGui::AlignTextToFramePadding(); ImGui::SetCursorPosY(ImGui::GetCursorPosY()-4); if (any) ImGui::TextColored(g.cat==0?RED:DIM,"%s",g.cat==0?"The boss's own room. If it's still alive, use the Bosses tab instead.":(std::string(g.region)+"  -  "+kGraceCats[g.cat]).c_str()); else ImGui::TextColored(DIM,"Double-click one to go there. Drag to move, scroll to zoom.");
  ImGui::BeginDisabled(!can||!any); if (ImGui::Button("Teleport",ImVec2(150,36))) go=mapSel; ImGui::EndDisabled(); ImGui::SameLine(); ImGui::BeginDisabled(!any); ImGui::PushID("pin"); if (pinButton(any&&isPinned(g.id))) pinPlace(g.id); ImGui::PopID(); ImGui::EndDisabled();
  ImGui::SameLine(); ImGui::BeginDisabled(!E.canWarp()); if (ImGui::Button("Roundtable Hold",ImVec2(150,36))) for (int i=0;i<(int)IM_ARRAYSIZE(kGraces);i++) if (kGraces[i].id==11102950) go=i; ImGui::EndDisabled();
  ImGui::SameLine(); auto me=E.you(); ImGui::BeginDisabled(me.layer<0); if (ImGui::Button("Find me",ImVec2(100,36))) { mapLayer=me.layer; auto& v=view[mapLayer]; v.tx=me.x; v.tz=me.z; v.ts=std::max(v.ts,.42f); } ImGui::EndDisabled();
  ImGui::SameLine(); if (ImGui::Button("Zoom out",ImVec2(100,36)) && C.ok) { V.tx=C.x0+C.size/2; V.tz=C.z1-C.size/2; V.ts=std::min(z.x,z.y)/C.size*1.04f; }
  if (go>=0) warpTo(kGraces[go]);
}

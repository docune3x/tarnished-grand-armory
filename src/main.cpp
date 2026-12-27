// Tarnished Menu, Armory edition: overlay window, tabs and hotkeys. Game logic lives in engine.h.
#include "engine.h"
#include "items.h"
#include "world.h"
#include "fonts.h"
#include "imgui/imgui.h"
#include "imgui/imgui_impl_win32.h"
#include "imgui/imgui_impl_opengl3.h"
#include <GL/gl.h>
#include <commdlg.h>
#include <filesystem>
#include <fstream>
#include <functional>
namespace fs = std::filesystem;
extern IMGUI_IMPL_API LRESULT ImGui_ImplWin32_WndProcHandler(HWND, UINT, WPARAM, LPARAM);

static Engine E; static HWND W; static bool shown=true, quit=false, gDlc=false, gPack=false, gFilter=true;
static const int WW=1010, WH=770;
static std::string toast; static DWORD toastAt; static bool toastBad;
static void say(const std::string& s, bool bad=false) { toast=s; toastBad=bad; toastAt=GetTickCount(); }

static void toggleShow();
static LRESULT CALLBACK proc(HWND h, UINT m, WPARAM w, LPARAM l) {
  if ((m==WM_SYSKEYDOWN||m==WM_SYSKEYUP) && w==VK_F10) return 0;   // F10 is one of our hotkeys
  if (ImGui_ImplWin32_WndProcHandler(h,m,w,l)) return 1;
  if (m==WM_APP) { if (!shown) toggleShow(); return 0; }   // opened a second time: show the first one
  if (m==WM_CLOSE || m==WM_DESTROY) { quit=true; return 0; }
  return DefWindowProcW(h,m,w,l);
}
static HWND gameWindow() {
  struct D { DWORD pid; HWND w; } d{E.pid,nullptr}; if (!d.pid) return nullptr;
  EnumWindows([](HWND h, LPARAM p)->BOOL { auto d=(D*)p; DWORD id; GetWindowThreadProcessId(h,&id);
    if (id==d->pid && IsWindowVisible(h)) { d->w=h; return FALSE; } return TRUE; }, (LPARAM)&d);
  return d.w;
}
// Keeps the whole menu on the monitor it's mostly on (or the one the game uses).
static void onScreen() {
  RECT r; GetWindowRect(W,&r); MONITORINFO mi{}; mi.cbSize=sizeof mi; GetMonitorInfoW(MonitorFromWindow(W,MONITOR_DEFAULTTONEAREST),&mi); auto& a=mi.rcMonitor;
  int x=std::max((int)a.left,std::min((int)r.left,(int)a.right-WW)), y=std::max((int)a.top,std::min((int)r.top,(int)a.bottom-WH));
  SetWindowPos(W,HWND_TOPMOST,x,y,0,0,SWP_NOSIZE|SWP_NOACTIVATE);
}
static void toggleShow() {
  shown=!shown; ShowWindow(W, shown?SW_SHOW:SW_HIDE);
  if (shown) { onScreen(); SetForegroundWindow(W); }
  else if (HWND g=gameWindow()) SetForegroundWindow(g);
}

// ---- saves and launching ----
// Plain Windows calls: std::filesystem::copy silently fails with this compiler. Checks every size too.
static bool copyTree(const fs::path& from, const fs::path& to, int& files) {
  if (!CreateDirectoryW(to.c_str(),nullptr) && GetLastError()!=ERROR_ALREADY_EXISTS) return false;
  WIN32_FIND_DATAW f; HANDLE h=FindFirstFileW((from/L"*").c_str(),&f); if (h==INVALID_HANDLE_VALUE) return false; bool ok=true;
  do { std::wstring n=f.cFileName; if (n==L"."||n==L"..") continue;
    if (f.dwFileAttributes&FILE_ATTRIBUTE_DIRECTORY) ok=copyTree(from/n,to/n,files);
    else { WIN32_FILE_ATTRIBUTE_DATA d; ok=CopyFileW((from/n).c_str(),(to/n).c_str(),TRUE) && GetFileAttributesExW((to/n).c_str(),GetFileExInfoStandard,&d) && d.nFileSizeLow==f.nFileSizeLow; files++; }
  } while (ok && FindNextFileW(h,&f));
  FindClose(h); return ok;
}
static bool backup() {
  wchar_t a[MAX_PATH]; if (!GetEnvironmentVariableW(L"APPDATA",a,MAX_PATH)) return false;
  fs::path src=fs::path(a)/L"EldenRing"; std::error_code ec; if (!fs::exists(src,ec)) return false;
  SYSTEMTIME t; GetLocalTime(&t); wchar_t nm[64]; swprintf(nm,64,L"%04d-%02d-%02d_%02d-%02d-%02d",t.wYear,t.wMonth,t.wDay,t.wHour,t.wMinute,t.wSecond);
  fs::path dst=fs::path(a)/L"EldenRing_Backups"/nm; fs::create_directories(dst,ec); if (ec) return false;
  int n=0; return copyTree(src,dst,n) && n>0;
}
static std::wstring findGame() {
  wchar_t p[MAX_PATH]; DWORD n=sizeof p; std::error_code ec;
  if (RegGetValueW(HKEY_CURRENT_USER,L"Software\\Valve\\Steam",L"SteamPath",RRF_RT_REG_SZ,nullptr,p,&n)) return L"";
  std::ifstream f(fs::path(p)/"steamapps"/"libraryfolders.vdf"); std::string s;
  auto test=[&](fs::path r){ r=r/"steamapps"/"common"/"ELDEN RING"/"Game"/"eldenring.exe"; return fs::exists(r,ec)?r.wstring():std::wstring(); };
  auto r=test(p); if (!r.empty()) return r;
  while (std::getline(f,s)) { auto k=s.find("\"path\""); if (k==s.npos) continue; auto a=s.find('"',k+6), b=s.rfind('"'); if (a==s.npos||b<=a) continue;
    s=s.substr(a+1,b-a-1); for (size_t i; (i=s.find("\\\\"))!=s.npos;) s.erase(i,1);
    r=test(fs::u8path(s)); if (!r.empty()) return r; }
  return L"";
}
static void launch() {
  if (E.state!=NoGame) { say("Elden Ring is already running. Close it first.",true); return; }
  std::wstring g=findGame();
  if (g.empty()) { wchar_t b[MAX_PATH]=L"eldenring.exe"; OPENFILENAMEW o{}; o.lStructSize=sizeof o; o.hwndOwner=W; o.lpstrFilter=L"eldenring.exe\0eldenring.exe\0";
    o.lpstrFile=b; o.nMaxFile=MAX_PATH; o.lpstrTitle=L"Find eldenring.exe (in ELDEN RING\\Game)"; o.Flags=OFN_FILEMUSTEXIST|OFN_NOCHANGEDIR; if (!GetOpenFileNameW(&o)) return; g=b; }
  bool saved=backup();
  // Starting eldenring.exe directly means no anti-cheat, and so no online play.
  SetEnvironmentVariableW(L"SteamAppId",L"1245620"); SetEnvironmentVariableW(L"SteamGameId",L"1245620");
  STARTUPINFOW si{}; si.cb=sizeof si; PROCESS_INFORMATION pi{}; std::wstring dir=fs::path(g).parent_path().wstring();
  if (CreateProcessW(g.c_str(),nullptr,nullptr,nullptr,FALSE,0,nullptr,dir.c_str(),&si,&pi)) { CloseHandle(pi.hThread); CloseHandle(pi.hProcess);
    say(saved?"Save backed up. Starting Elden Ring offline...":"Starting Elden Ring. No save was found to back up.",!saved); }
  else say("Couldn't start the game. Is Steam open?",true);
}

// ---- hotkeys ----
// With the menu hidden you can't see the switch move, so beep: high = on, low = off.
static DWORD WINAPI beep(void* on) { Beep(on?880:440,90); return 0; }
static void flip(bool& b, const char* n) { b=!b; say(std::string(n)+(b?" on":" off")); if (!shown) if (HANDLE t=CreateThread(nullptr,0,beep,(void*)(intptr_t)b,0,nullptr)) CloseHandle(t); }
static void doSave() { E.savePos()?say("Spot saved"):say("Load into the game first",true); }
static void doLoad() { E.loadPos()?say("Teleported"):say(E.hasPos?"Too far: only works near where you saved":"Save a spot first",true); }
static void doKill() { int n=E.killNearby(); say(n?std::to_string(n)+(n==1?" enemy":" enemies")+" killed":"No ordinary enemies within 60 m",!n); }
static void doHeal() { E.heal()?say("Healed"):say("Load into the game first",true); }
static void hotkeys() {
  if (E.dropsFailed) { E.dropsFailed=false; say("Couldn't read the drop table, so nothing was changed",true); }
  if (E.runesKept) { E.runesKept=false; say("You died, but your runes stayed with you"); }
  if (E.rescued) { say(E.rescued==1?"Long drop, so you're back where you took off.":"No safe ground there. Walk through walls is back on: fly up now.",true); E.rescued=0; if (!shown) MessageBeep(MB_ICONWARNING); }
  static bool was[256]; auto hit=[&](int k){ bool d=GetAsyncKeyState(k)&0x8000, r=d&&!was[k]; was[k]=d; return r; };
  DWORD id=0; GetWindowThreadProcessId(GetForegroundWindow(),&id);
  bool ours = id==GetCurrentProcessId() || (E.pid && id==E.pid);
  bool ins=hit(VK_INSERT), k[11]; for (int i=0;i<11;i++) k[i]=hit(VK_F1+i);
  if (ins && !shown && E.state==NoGame) { toggleShow(); return; }   // never leave the menu stranded
  if (!ours || (GetAsyncKeyState(VK_MENU)&0x8000)) return;   // ignore Alt+F4 and other apps
  if (ins) toggleShow();
  if (k[0]) flip(E.c.god,"God mode");      if (k[1]) flip(E.c.stamina,"Infinite stamina");
  if (k[2]) flip(E.c.fp,"Infinite FP");    if (k[3]) flip(E.c.oneShot,"One-hit kills");
  if (k[4]) flip(E.c.speedOn,"Speed");     if (k[5]) flip(E.c.freeze,"Frozen enemies");
  if (k[6]) doSave();                      if (k[7]) doLoad();
  if (k[8]) doKill();  if (k[9]) doHeal();  if (k[10]) flip(E.c.noClip,"Walk through walls");
  if (E.c.noClip||E.c.noGravity) { static DWORD t=0; DWORD now=GetTickCount(); float up=((GetAsyncKeyState(VK_PRIOR)&0x8000)?1.f:0.f)-((GetAsyncKeyState(VK_NEXT)&0x8000)?1.f:0.f); if (up!=0 && now-t>=15) { E.nudgeY(up*0.012f*std::min<DWORD>(now-t,50)); t=now; } else if (up==0) t=now; }
}

// ---- widgets ----
static const ImVec4 GOLD(0.89f,0.73f,0.40f,1), DIM(0.62f,0.59f,0.53f,1), RED(0.90f,0.42f,0.36f,1), GREEN(0.55f,0.78f,0.48f,1);
static ImFont *big, *title;
static ImU32 gold(float a) { return ImGui::GetColorU32(ImVec4(GOLD.x,GOLD.y,GOLD.z,a)); }
static void gem(ImDrawList* d, float x, float y, float r, ImU32 c, bool fill=true) { ImVec2 p[]={{x,y-r},{x+r,y},{x,y+r},{x-r,y}}; fill?d->AddConvexPolyFilled(p,4,c):d->AddPolyline(p,4,c,ImDrawFlags_Closed,1.2f); }
static void toggle(const char* name, const char* desc, bool* v, const char* key=nullptr) {
  ImGui::PushID(name); auto d=ImGui::GetWindowDrawList(); ImVec2 p=ImGui::GetCursorScreenPos(); float w=ImGui::GetContentRegionAvail().x, h=50;
  if (ImGui::InvisibleButton("##t",ImVec2(w,h))) *v=!*v;
  bool hv=ImGui::IsItemHovered()||ImGui::IsItemFocused();
  d->AddRectFilledMultiColor(p,ImVec2(p.x+w,p.y+h),gold(*v?.17f:hv?.10f:.05f),gold(.01f),gold(.01f),gold(*v?.17f:hv?.10f:.05f));
  d->AddLine(ImVec2(p.x,p.y+h),ImVec2(p.x+w,p.y+h),gold(.13f)); if (*v) d->AddRectFilled(p,ImVec2(p.x+2,p.y+h),gold(1));
  d->AddText(ImVec2(p.x+14,p.y+4),ImGui::GetColorU32(ImGuiCol_Text),name);
  d->AddText(ImVec2(p.x+14,p.y+25),ImGui::GetColorU32(DIM),desc);
  float x=p.x+w-54, y=p.y+15;
  if (key) { ImVec2 s=ImGui::CalcTextSize(key); d->AddText(ImVec2(x-16-s.x,p.y+17),ImGui::GetColorU32(DIM),key); }
  d->AddRect(ImVec2(x,y+3),ImVec2(x+40,y+17),*v?gold(1):gold(.35f)); if (*v) d->AddRectFilled(ImVec2(x+2,y+5),ImVec2(x+38,y+15),gold(.35f));
  float kx=x+(*v?31:9); gem(d,kx,y+10,9,IM_COL32(16,14,11,255)); gem(d,kx,y+10,8,*v?gold(1):IM_COL32(140,132,116,255));
  ImGui::PopID();
}
static void head(const char* s) {
  ImGui::Dummy(ImVec2(0,5)); ImGui::PushFont(title); ImVec2 p=ImGui::GetCursorScreenPos(), z=ImGui::CalcTextSize(s); float w=ImGui::GetContentRegionAvail().x, y=p.y+z.y*.55f, x=p.x+z.x+14;
  ImGui::TextColored(GOLD,"%s",s); ImGui::PopFont(); auto d=ImGui::GetWindowDrawList(); gem(d,x,y,3,gold(.9f));
  d->AddRectFilledMultiColor(ImVec2(x+8,y-.5f),ImVec2(p.x+w,y+.8f),gold(.55f),gold(0),gold(0),gold(.55f));
}
static void bar(const char* n, int v, int m, ImVec4 c) {
  char b[64]; snprintf(b,64,"%s  %d / %d",n,v,m); ImGui::PushStyleColor(ImGuiCol_PlotHistogram,c);
  ImGui::ProgressBar(m>0?std::clamp((float)v/m,0.f,1.f):0,ImVec2((ImGui::GetContentRegionAvail().x),20),b); ImGui::PopStyleColor();
}

static void note(const char* t) { ImGui::PushTextWrapPos(0); ImGui::TextColored(DIM,"%s",t); ImGui::PopTextWrapPos(); }

static void tabPlayer() {
  toggle("God mode","Hits do no damage and can't kill you",&E.c.god,"F1");
  toggle("Can't die","You still take damage, but stop at 1 HP",&E.c.noDead);
  toggle("Infinite stamina","Sprint, roll and swing forever",&E.c.stamina,"F2");
  toggle("Infinite FP","Free spells and weapon skills",&E.c.fp,"F3");
  toggle("Infinite items","Flasks, pots and consumables don't run out",&E.c.items);
  toggle("Infinite arrows","Arrows and bolts don't run out",&E.c.arrows);
  toggle("Immortal Torrent","Your horse can't die",&E.c.torrent);
  toggle("Auto heal","Refills HP, FP and stamina when you drop below half health",&E.c.autoHeal);
  bool arc=E.info.runeArc; ImGui::BeginDisabled(!E.info.loaded); toggle("Rune Arc effect","Turns on your equipped Great Rune",&arc); if (arc!=E.info.runeArc) E.setRuneArc(arc);
  if (ImGui::Button("Heal now  (F10)",ImVec2(160,34))) doHeal(); ImGui::EndDisabled();
}
static void tabCombat() {
  toggle("One-hit kills","Everything you hit takes 9,999,999 damage",&E.c.oneShot,"F4");
  toggle("Freeze enemies","Enemies stop thinking and just stand there",&E.c.freeze,"F6");
  toggle("100% drop rate","Enemies drop an item every time, if they have one to drop",&E.c.drops);
  head("Clear the area"); note("Kills ordinary base game enemies within 60 metres. Bosses, DLC enemies and friendly characters are left alone.");
  ImGui::BeginDisabled(!E.info.loaded); if (ImGui::Button("Kill nearby enemies  (F9)",ImVec2(220,36))) doKill(); ImGui::EndDisabled();
}
static void tabRunes() {
  bool on=E.info.loaded; ImGui::BeginDisabled(!on);
  head("Give runes"); ImGui::Dummy(ImVec2(0,0)); int amt[]={10000,100000,1000000,10000000}; const char* nm[]={"+10,000","+100,000","+1 million","+10 million"};
  for (int i=0;i<4;i++) { if(i) ImGui::SameLine(); if (ImGui::Button(nm[i],ImVec2(150,34))) E.addRunes(amt[i])?say(std::string(nm[i])+" runes"):say("Couldn't change runes",true); }
  ImGui::EndDisabled();
  toggle("Keep runes when you die","Your runes stay with you instead of dropping on the ground",&E.c.keepRunes);
  head("Rune multiplier"); note("Boosts every rune gain, including selling and picking up dropped runes.");
  int ms[]={1,2,5,10,50}; const char* mn[]={"Off","2x","5x","10x","50x"};
  for (int i=0;i<5;i++) { if(i) ImGui::SameLine(); ImGui::RadioButton(mn[i],&E.c.runeMult,ms[i]); }
  // stats
  static int s[8], b[2]; static bool init=false; if (!on) init=false; else if (!init) { std::copy(E.info.stats,E.info.stats+8,s); b[0]=E.info.scadu; b[1]=E.info.ash; init=true; }
  ImGui::BeginDisabled(!on);
  head("Stats"); const char* sn[]={"Vigor","Mind","Endurance","Strength","Dexterity","Intelligence","Faith","Arcane"};
  if (ImGui::BeginTable("st",2)) { for (int i=0;i<8;i++) { ImGui::TableNextColumn(); ImGui::SetNextItemWidth(190); ImGui::SliderInt(sn[i],&s[i],1,99,"%d",ImGuiSliderFlags_AlwaysClamp); } ImGui::EndTable(); }
  int sum=0; for (int x:s) sum+=x;
  if (ImGui::Button("Apply stats",ImVec2(130,32))) ImGui::OpenPopup("Change stats?");
  ImGui::SameLine(); if (ImGui::Button("Max all",ImVec2(90,32))) for (int&x:s) x=99;
  ImGui::SameLine(); if (ImGui::Button("Reset",ImVec2(90,32))) init=false;
  ImGui::SameLine(); if (on) ImGui::TextColored(DIM,"Level %d  >  %d",E.info.level,std::max(1,sum-79));
  if (ImGui::BeginPopupModal("Change stats?",nullptr,ImGuiWindowFlags_AlwaysAutoResize|ImGuiWindowFlags_NoMove)) {
    ImGui::Text("This is permanent once the game saves.\nYour save gets backed up first."); ImGui::Dummy(ImVec2(0,4));
    if (ImGui::Button("Back up and apply",ImVec2(170,32))) { if (!backup()) say("Backup failed, so stats weren't changed",true); else if (E.setStats(s)) say("Stats applied. Rest at a grace to refresh."); else say("Couldn't change stats",true); ImGui::CloseCurrentPopup(); }
    ImGui::SameLine(); if (ImGui::Button("Cancel",ImVec2(90,32))) ImGui::CloseCurrentPopup(); ImGui::EndPopup(); }
  head("DLC blessings"); ImGui::SetNextItemWidth(130); ImGui::SliderInt("Scadutree",&b[0],0,20); ImGui::SameLine(0,30); ImGui::SetNextItemWidth(130); ImGui::SliderInt("Spirit Ash",&b[1],0,10);
  if (ImGui::Button("Apply blessings",ImVec2(150,32))) E.setBlessings(b[0],b[1])?say("Blessings applied. Rest at a grace to refresh."):say("Couldn't change blessings",true);
  ImGui::EndDisabled();
}
static void tabMove() {
  toggle("Change speed","Speeds up or slows down your character",&E.c.speedOn,"F5");
  ImGui::SetNextItemWidth(-1); ImGui::SliderFloat("##sp",&E.c.speed,0.25f,5.f,"%.2fx",ImGuiSliderFlags_AlwaysClamp);
  toggle("No gravity","Float in place. Hold Page Up or Page Down to rise and sink.",&E.c.noGravity);
  toggle("Walk through walls","Turns gravity off too. Land close above solid ground. A long drop puts you back where you took off.",&E.c.noClip,"F11");
  ImGui::BeginDisabled(!E.info.loaded);
  if (ImGui::Button("Up",ImVec2(100,34))) E.nudgeY(3); ImGui::SameLine(); if (ImGui::Button("Down",ImVec2(100,34))) E.nudgeY(-3);
  head("Teleport"); note("Save a spot and jump back to it. Works nearby only. Get off Torrent first.");
  if (ImGui::Button("Save spot  (F7)",ImVec2(150,34))) doSave(); ImGui::SameLine();
  ImGui::BeginDisabled(!E.canLoadPos()); if (ImGui::Button("Teleport back  (F8)",ImVec2(170,34))) doLoad(); ImGui::EndDisabled(); ImGui::EndDisabled();
}
// ---- items ----
static bool has(const char* s, const char* q) { // ignores case; treats e and é alike; every word must match
  auto norm=[](const char* t){ std::string o; for (; *t; t++) { if ((unsigned char)*t==0xC3 && t[1]) { unsigned char c=*++t; o+= c==0x89||c==0xA9?'e':'?'; } else if (*t!='\'') o+=(char)tolower((unsigned char)*t); } return o; };
  std::string a=norm(s), b=norm(q); size_t i=0; while (i<b.size()) { size_t j=b.find(' ',i); if (j==b.npos) j=b.size(); if (j>i && a.find(b.substr(i,j-i))==a.npos) return false; i=j+1; } return true;
}
static bool backedUp=false;   // one backup per session before the first item
static bool guard() { if (!backedUp) backedUp=backup(); if (!backedUp) say("Couldn't back up your save, so nothing was given",true); return backedUp; }
static const char* kAff[]={"Standard","Heavy","Keen","Quality","Fire","Flame Art","Lightning","Sacred","Magic","Cold","Poison","Blood","Occult"};
static void giveNews() {   // runs every frame, whichever tab is open
  static GiveState was=Idle; if (was==E.giveState) return;
  if (was==Giving && E.giveState==GiveOk) say(std::to_string(E.giveDone)+(E.giveDone==1?" item":" items")+" sent to your inventory");
  else if (E.giveState==GiveStuck) say("The game isn't answering. Restart it before trying more.",true); else if (E.giveState==GiveCancelled) say("Stopped: your character wasn't loaded",true);
  was=E.giveState;
}
static void tabItems() {
  static char q[64]=""; static int cat=-1, sel=-1, level=0, aff=0, qty=1; static bool dirty=true, seenReady=false; static int seenDlc=-1; bool &dlc1=gDlc, &dlc2=gPack; static std::vector<int> list;
  if (seenDlc!=(dlc1?1:0)+(dlc2?2:0)) { seenDlc=(dlc1?1:0)+(dlc2?2:0); dirty=true; }
  if (seenReady!=E.itemsReady) { seenReady=E.itemsReady; dirty=true; }
  ImGui::SetNextItemWidth(330); if (ImGui::InputTextWithHint("##q","Search every item...",q,sizeof q)) dirty=true;
  ImGui::SameLine(); if (ImGui::Checkbox("Erdtree DLC",&dlc1)) dirty=true; ImGui::SameLine(); if (ImGui::Checkbox("Tarnished Pack",&dlc2)) dirty=true;
  if (ImGui::IsItemHovered()||(ImGui::IsMouseHoveringRect(ImGui::GetItemRectMin(),ImGui::GetItemRectMax()))) ImGui::SetTooltip("Only turn on DLC you own");
  if (dirty) { dirty=false; list.clear(); for (int i=0;i<(int)IM_ARRAYSIZE(kItems);i++) { auto& t=kItems[i];
      if ((!*q && cat>=0 && t.cat!=cat) || (t.dlc==1&&!dlc1) || (t.dlc==2&&!dlc2) || (E.itemsReady&&!E.limits(t.id)) || (*q&&!has(t.name,q))) continue; list.push_back(i); }
    if (std::find(list.begin(),list.end(),sel)==list.end()) { sel=-1; } }
  const float foot=150; float h=ImGui::GetContentRegionAvail().y-foot;
  ImGui::BeginChild("cats",ImVec2(205,h)); for (int i=-1;i<(int)IM_ARRAYSIZE(kCats);i++) if (ImGui::Selectable(i<0?"Everything":kCats[i],!*q&&cat==i)) { cat=i; q[0]=0; dirty=true; } ImGui::EndChild(); ImGui::SameLine();
  static int lastCat=-9; static std::string lastQ; bool fresh=lastCat!=cat||lastQ!=q; lastCat=cat; lastQ=q;
  ImGui::PushStyleColor(ImGuiCol_ChildBg,ImVec4(0,0,0,.28f)); ImGui::BeginChild("list",ImVec2(0,h),ImGuiChildFlags_Borders); if (fresh) ImGui::SetScrollY(0);
  bool quick=false; ImGuiListClipper c; c.Begin((int)list.size()); while (c.Step()) for (int k=c.DisplayStart;k<c.DisplayEnd;k++) { int i=list[k]; ImGui::PushID(i);
    if (ImGui::Selectable("##i",sel==i,ImGuiSelectableFlags_AllowDoubleClick)) { if (sel!=i) { sel=i; level=aff=0; qty=1; } if (ImGui::IsMouseDoubleClicked(0)) quick=true; }
    ImGui::SameLine(22); ImGui::TextUnformatted(kItems[i].name); const char* tag=kItems[i].dlc==1?"DLC":kItems[i].dlc==2?"Tarnished Pack":cat<0||*q?kCats[kItems[i].cat]:""; ImGui::SameLine(ImGui::GetContentRegionMax().x-ImGui::CalcTextSize(tag).x-8); ImGui::TextColored(DIM,"%s",tag); ImGui::PopID(); }
  if (list.empty()) ImGui::TextColored(DIM,"Nothing matches."); ImGui::EndChild(); ImGui::PopStyleColor();
  // chosen item
  ImGui::BeginChild("foot",ImVec2(0,0)); const Limits* base=sel>=0?E.limits(kItems[sel].id):nullptr;
  if (sel<0) { head("Pick an item"); note("Click something in the list, or double-click to grab one right away."); }
  else { auto& t=kItems[sel]; head(t.name); uint32_t id=t.id; bool spirit=t.cat==7;
    if (base) {
      if (t.cat==0) { if (!E.limits(t.id+100*aff)) aff=0; bool any=false; for (int a=1;a<13;a++) any|=E.limits(t.id+100*a)!=nullptr;
        if (any) { ImGui::SetNextItemWidth(170); if (ImGui::BeginCombo("Affinity",kAff[aff])) { for (int a=0;a<13;a++) if (E.limits(t.id+100*a) && ImGui::Selectable(kAff[a],aff==a)) aff=a; ImGui::EndCombo(); } ImGui::SameLine(0,24); id+=100*aff; } }
      int ml=0; if (spirit) { while (ml<10 && E.limits(t.id+ml+1)) ml++; } else ml=E.limits(id)->maxLevel;
      int mq=base->maxQty; level=std::min(level,ml); qty=std::clamp(qty,1,mq);
      if (ml>0) { ImGui::SetNextItemWidth(220); ImGui::SliderInt("Level",&level,0,ml,"+%d",ImGuiSliderFlags_AlwaysClamp); ImGui::SameLine(); if (ImGui::Button("Max")) level=ml; }
      else if (mq>1) { ImGui::SetNextItemWidth(220); ImGui::SliderInt("Amount",&qty,1,mq,"%d",ImGuiSliderFlags_AlwaysClamp); ImGui::SameLine(); if (ImGui::Button("Max")) qty=mq; }
      else note(t.cat==14?"Story items can skip or break quests. Only take what you need.":"You'll get one of these.");
    } else note("Attach to the game to choose level and amount.");
    ImGui::BeginDisabled(!E.canGive()||!base); if ((ImGui::Button("Give item",ImVec2(150,36)) || (quick&&E.canGive()&&base)) && guard()) { bool ok=spirit?E.give(id+level,0,1):E.give(id,level,qty); if (!ok) say("That item isn't in your game",true); } ImGui::EndDisabled(); ImGui::SameLine(); }
  if (cat>=0 && !*q && cat!=14) { char b[64]; snprintf(b,64,"Give all %d",(int)list.size()); ImGui::BeginDisabled(!E.canGive()||list.empty()||list.size()>200); if (ImGui::Button(b,ImVec2(150,36))) ImGui::OpenPopup("Give everything here?"); ImGui::EndDisabled();
    if (list.size()>200 && ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled)) ImGui::SetTooltip("Too many at once. 200 is the limit."); ImGui::SameLine(); }
  if (ImGui::BeginPopupModal("Give everything here?",nullptr,ImGuiWindowFlags_AlwaysAutoResize|ImGuiWindowFlags_NoMove)) { ImGui::Text("One of each: %d items from %s.\nYour save gets backed up first.",(int)list.size(),cat>=0?kCats[cat]:""); 
    if (ImGui::Button("Give all",ImVec2(130,34))) { if (guard()) { std::vector<uint32_t> ids; for (int i:list) ids.push_back(kItems[i].id); if (!E.giveAll(ids)) say("Couldn't give items",true); } ImGui::CloseCurrentPopup(); }
    ImGui::SameLine(); if (ImGui::Button("Cancel",ImVec2(100,34))) ImGui::CloseCurrentPopup(); ImGui::EndPopup(); }
  ImGui::AlignTextToFramePadding(); if (E.giveState==Giving) ImGui::TextColored(GOLD,"Giving %d of %d...",(int)E.giveDone,(int)E.giveTotal); else if (E.state==Attached && !E.itemsWhy.empty()) { ImGui::NewLine(); ImGui::PushTextWrapPos(0); ImGui::TextColored(DIM,"%s",E.itemsWhy.c_str()); ImGui::PopTextWrapPos(); }
  ImGui::EndChild();
}

// ---- packs ----
struct PackItem { const char* name; int qty, level; };
struct Pack { const char *name, *desc; uint8_t dlc; std::vector<PackItem> items; };
static std::vector<Pack> makePacks() {
  auto set=[](const char* fmt, int a, int b, int q, std::vector<PackItem> more={}) { static std::vector<std::string*> keep; std::vector<PackItem> v; for (int i=a;i<=b;i++) { char t[64]; snprintf(t,64,fmt,i); keep.push_back(new std::string(t)); v.push_back({keep.back()->c_str(),q,0}); } for (auto& m:more) v.push_back(m); return v; };
  return {
    {"World keys","Lift medallions, the Academy key and other locked-area keys. Can skip quest steps.",0,{{"Dectus Medallion (Left)",1,0},{"Dectus Medallion (Right)",1,0},{"Rold Medallion",1,0},{"Haligtree Secret Medallion (Left)",1,0},{"Haligtree Secret Medallion (Right)",1,0},{"Academy Glintstone Key",1,0},{"Carian Inverted Statue",1,0},{"Discarded Palace Key",1,0},{"Drawing-Room Key",1,0},{"Rusty Key",1,0},{"Sewer-Gaol Key",1,0},{"Imbued Sword Key",3,0}}},
    {"DLC keys","Keys for the gaols, Shadow Keep and the depths. Can skip quest steps.",1,{{"Well Depths Key",1,0},{"Gaol Upper Level Key",1,0},{"Gaol Lower Level Key",1,0},{"Storeroom Key",1,0},{"Prayer Room Key",1,0},{"Keep Wall Key",1,0}}},
    {"Dungeon opener","50 Stonesword Keys for every imp statue.",0,{{"Stonesword Key",50,0}}},
    {"All Great Runes","Every demigod's Great Rune, plus 20 Rune Arcs.",0,{{"Godrick's Great Rune",1,0},{"Radahn's Great Rune",1,0},{"Morgott's Great Rune",1,0},{"Rykard's Great Rune",1,0},{"Mohg's Great Rune",1,0},{"Malenia's Great Rune",1,0},{"Great Rune of the Unborn",1,0},{"Rune Arc",20,0}}},
    {"Boss-killer weapons","Seven famous weapons, all at +10.",0,{{"Rivers of Blood",1,10},{"Moonveil",1,10},{"Blasphemous Blade",1,10},{"Dark Moon Greatsword",1,10},{"Sword of Night and Flame",1,10},{"Hand of Malenia",1,10},{"Bloodhound's Fang",1,10}}},
    {"Smithing Stones","99 of each regular stone, plus 20 Ancient Dragon stones.",0,set("Smithing Stone [%d]",1,8,99,{{"Ancient Dragon Smithing Stone",20,0}})},
    {"Somber Smithing Stones","20 of every somber stone.",0,set("Somber Smithing Stone [%d]",1,9,20,{{"Somber Ancient Dragon Smithing Stone",20,0}})},
    {"Spirit Ash upgrades","20 of every Glovewort.",0,[&]{ auto v=set("Grave Glovewort [%d]",1,9,20,{{"Great Grave Glovewort",10,0},{"Great Ghost Glovewort",10,0}}); auto w=set("Ghost Glovewort [%d]",1,9,20); v.insert(v.end(),w.begin(),w.end()); return v; }()},
    {"Max flasks","30 Golden Seeds and 12 Sacred Tears. Use them at a grace.",0,{{"Golden Seed",30,0},{"Sacred Tear",12,0}}},
    {"More slots","Talisman Pouches and Memory Stones.",0,{{"Talisman Pouch",3,0},{"Memory Stone",8,0}}},
    {"Max DLC blessings","50 Scadutree Fragments and 25 Revered Spirit Ashes.",1,{{"Scadutree Fragment",50,0},{"Revered Spirit Ash",25,0}}},
    {"Respecs","20 Larval Tears.",0,{{"Larval Tear",20,0}}},
    {"Battle snacks","Meat, crab, prawns and other buffs, 10 each.",0,{{"Exalted Flesh",10,0},{"Boiled Crab",10,0},{"Boiled Prawn",10,0},{"Invigorating Cured Meat",10,0},{"Bloodboil Aromatic",10,0},{"Uplifting Aromatic",10,0},{"Ironjar Aromatic",10,0},{"Gold-Pickled Fowl Foot",10,0}}},
    {"Ending runes","All three Mending Runes. They unlock endings, so save them for the end.",0,{{"Mending Rune of Perfect Order",1,0},{"Mending Rune of the Death-Prince",1,0},{"Mending Rune of the Fell Curse",1,0}}},
  };
}
static uint32_t itemId(const char* n) { for (auto& i:kItems) if (!strcmp(i.name,n)) return i.id; return 0; }
static bool givePack(const Pack& p) {
  std::vector<Give> g; for (auto& i:p.items) { uint32_t id=itemId(i.name); auto l=E.limits(id); if (!l) continue; g.push_back({id,i.qty}); if (i.level) g.back().qty=1; }
  // Weapon levels are part of the item number, so add them after checking the base weapon exists.
  return E.giveLeveled(g,[&](uint32_t id){ for (auto& i:p.items) if (i.level && itemId(i.name)==id) return i.level; return 0; });
}
static void tabPacks() {
  static auto packs=makePacks(); ImGui::Checkbox("Show DLC packs",&gDlc); ImGui::SameLine(); ImGui::TextColored(DIM,"Only turn on DLC you own"); ImGui::BeginChild("pk");
  float half=(ImGui::GetContentRegionAvail().x-10)/2; int n=0;
  for (auto& p:packs) { if (p.dlc && !gDlc) continue; if (n++%2) ImGui::SameLine(0,10); ImGui::PushID(p.name); ImGui::PushStyleColor(ImGuiCol_ChildBg,ImVec4(0,0,0,.28f)); ImGui::BeginChild("c",ImVec2(half,132),ImGuiChildFlags_Borders,ImGuiWindowFlags_NoScrollbar|ImGuiWindowFlags_NoScrollWithMouse);
    ImGui::PushFont(title); ImGui::TextColored(GOLD,"%s",p.name); ImGui::PopFont(); note(p.desc); ImGui::SetCursorPosY(90); ImGui::BeginDisabled(!E.canGive()); if (ImGui::Button("Give",ImVec2(90,30)) && guard()) if (!givePack(p)) say("Couldn't give that pack",true); ImGui::EndDisabled(); ImGui::EndChild(); ImGui::PopStyleColor(); ImGui::PopID(); }
  ImGui::EndChild();
}

// ---- warp ----
static void warpTo(const Grace& g) { if (E.warp(g.id)) { say(std::string("Warping to ")+g.name); } else say("Couldn't warp right now. Load in and stand still first.",true); }
static Engine::Spot spotOf(uint32_t id, const Engine::Spot* known) {
  if (known) return *known;
  Engine::Spot s; if (id>=1000000000u) { s.area=id>=2000000000u?61:60; s.x=(id/1000000%100)*256.f+128; s.z=(id/10000%100)*256.f+128; } else { s.area=id/1000000; s.block=id/10000%100; } return s;
}
// Best approach for the big bosses: {boss number, grace}. Everyone else uses the closest one.
static const struct { int boss; uint32_t grace; } kApproach[]={{20,1033472950u},{19,10002957u},{178,2051452950u},{163,12022956u},{153,12022954u},{154,12012958u},{84,1051362951u},{140,11052954u},{141,11052954u},{137,13002960u},{139,13002960u},{138,13002957u},{152,15002954u},{115,11002957u},{125,16002960u},{162,12052953u},{58,14002951u},{206,20012956u},{201,28002953u},{173,2047442951u},{183,21002952u},{199,22002954u},{169,20002953u},{205,2044462950u},{184,21012954u},{151,15002958u},{129,1051572952u},{186,2049482951u}};
// Closest grace outside the arena: warping straight into a living boss's room can glitch the fight.
static const Grace* nearest(const Boss& b) {
  for (auto& k:kApproach) if (&kBosses[k.boss]==&b) for (auto& g:kGraces) if (g.id==k.grace) return &g;
  uint32_t id=kBossFlags[b.first].id; auto p=spotOf(id,E.bossSpot(id)); const Grace* best=nullptr; float bd=1e18f;
  for (int pass=0; pass<2 && !best; pass++) for (auto& g:kGraces) { if (g.cat==0) continue; auto q=spotOf(g.id,E.graceSpot(g.id)); if (q.area!=p.area || (!pass && q.block!=p.block)) continue;
    float dy=p.area<60?q.y-p.y:0, d=(q.x-p.x)*(q.x-p.x)+(q.z-p.z)*(q.z-p.z)+dy*dy; if (d<bd) { bd=d; best=&g; } }
  return best;
}
static void tabWarp() {
  static char q[64]=""; static int cat=0, sel=-1; ImGui::SetNextItemWidth(330); ImGui::InputTextWithHint("##w","Search every place...",q,sizeof q); ImGui::SameLine(); ImGui::Checkbox("Erdtree DLC",&gDlc);
  float h=ImGui::GetContentRegionAvail().y-112; ImGui::BeginChild("wc",ImVec2(205,h)); for (int i=0;i<(int)IM_ARRAYSIZE(kGraceCats);i++) if (ImGui::Selectable(kGraceCats[i],!*q&&cat==i)) { cat=i; q[0]=0; } ImGui::EndChild(); ImGui::SameLine();
  static std::vector<int> list; static std::string lq="?"; static int lc=-1; static bool ld=false; bool fresh=lq!=q||lc!=cat||ld!=gDlc;
  if (fresh) { lq=q; lc=cat; ld=gDlc; list.clear(); bool keep=false; for (int i=0;i<(int)IM_ARRAYSIZE(kGraces);i++) { auto& g=kGraces[i]; if ((g.dlc&&!gDlc)||(*q?!(has(g.name,q)||has(g.region,q)):g.cat!=cat)) continue; list.push_back(i); keep|=i==sel; } if (!keep) sel=-1; }
  ImGui::PushStyleColor(ImGuiCol_ChildBg,ImVec4(0,0,0,.28f)); ImGui::BeginChild("wl",ImVec2(0,h),ImGuiChildFlags_Borders); if (fresh) ImGui::SetScrollY(0); int go=-1;
  ImGuiListClipper c; c.Begin((int)list.size()); while (c.Step()) for (int k=c.DisplayStart;k<c.DisplayEnd;k++) { int i=list[k]; ImGui::PushID(i); if (ImGui::Selectable("##g",sel==i,ImGuiSelectableFlags_AllowDoubleClick)) { sel=i; if (ImGui::IsMouseDoubleClicked(0)) go=i; }
    ImGui::SameLine(22); ImGui::TextUnformatted(kGraces[i].name); const char* t=kGraces[i].region; ImGui::SameLine(ImGui::GetContentRegionMax().x-ImGui::CalcTextSize(t).x-8); ImGui::TextColored(DIM,"%s",t); ImGui::PopID(); }
  if (list.empty()) ImGui::TextColored(DIM,"Nothing matches."); ImGui::EndChild(); ImGui::PopStyleColor();
  head(sel<0?"Pick a place":kGraces[sel].name); ImGui::BeginDisabled(!E.canWarp()); if ((ImGui::Button("Warp there",ImVec2(150,36))&&sel>=0)) go=sel; ImGui::SameLine(); if (ImGui::Button("Roundtable Hold",ImVec2(160,36))) for (int i=0;i<(int)IM_ARRAYSIZE(kGraces);i++) if (kGraces[i].id==11102950) go=i; ImGui::EndDisabled(); if (go>=0) warpTo(kGraces[go]);
  ImGui::SameLine(); ImGui::BeginGroup(); note(sel>=0&&kGraces[sel].cat==0?"This is the boss's own room. If the boss is still alive the fight may glitch, so use the Bosses tab instead.":"Works even for places you haven't found. Skipping ahead can jump past story steps."); ImGui::EndGroup();
}

// ---- bosses ----
static bool setBoss(const Boss& b, bool dead) { std::vector<FlagSet> f; for (int i=0;i<b.count;i++) { auto& x=kBossFlags[b.first+i]; f.push_back({x.id, x.kind==1 || (x.kind==0 && dead)}); } return E.getFlag(kBossFlags[b.first].id)==dead ? true : E.setFlags(f)==0 && E.getFlag(kBossFlags[b.first].id)==dead; }
static void tabBosses() {
  static char q[64]=""; static int sel=-1, show=0; static bool dead[IM_ARRAYSIZE(kBosses)]; static DWORD at=0; static std::vector<int> list;
  if (GetTickCount()-at>1000 || !at) { at=GetTickCount()|1; E.forgetFlagCache(); for (int i=0;i<(int)IM_ARRAYSIZE(kBosses);i++) dead[i]=E.info.loaded&&E.getFlag(kBossFlags[kBosses[i].first].id); }
  ImGui::SetNextItemWidth(260); ImGui::InputTextWithHint("##b","Search bosses or areas...",q,sizeof q); ImGui::SameLine(); ImGui::RadioButton("All",&show,0); ImGui::SameLine(); ImGui::RadioButton("Beaten",&show,1); ImGui::SameLine(); ImGui::RadioButton("Alive",&show,2); ImGui::SameLine(); ImGui::Checkbox("Erdtree DLC",&gDlc);
  list.clear(); int beat=0,all=0; for (int i=0;i<(int)IM_ARRAYSIZE(kBosses);i++) { auto& b=kBosses[i]; if (b.dlc&&!gDlc) continue; all++; beat+=dead[i]; if ((*q&&!has(b.name,q)&&!has(b.region,q))||(show==1&&!dead[i])||(show==2&&dead[i])) continue; list.push_back(i); }
  float h=ImGui::GetContentRegionAvail().y-124; ImGui::PushStyleColor(ImGuiCol_ChildBg,ImVec4(0,0,0,.28f)); ImGui::BeginChild("bl",ImVec2(0,h),ImGuiChildFlags_Borders);
  ImGuiListClipper c; c.Begin((int)list.size()); while (c.Step()) for (int k=c.DisplayStart;k<c.DisplayEnd;k++) { int i=list[k]; ImGui::PushID(i); if (ImGui::Selectable("##b",sel==i)) sel=i; ImGui::SameLine(22); ImGui::TextUnformatted(kBosses[i].name); ImGui::SameLine(330); ImGui::TextColored(DIM,"%s",kBosses[i].region);
    if (E.info.loaded) { const char* t=dead[i]?"Beaten":"Alive"; ImGui::SameLine(ImGui::GetContentRegionMax().x-ImGui::CalcTextSize(t).x-8); ImGui::TextColored(dead[i]?DIM:RED,"%s",t); } ImGui::PopID(); }
  if (list.empty()) ImGui::TextColored(DIM,"Nothing matches."); ImGui::EndChild(); ImGui::PopStyleColor();
  if (sel<0) { head("Pick a boss"); if (E.info.loaded) ImGui::Text("%d of %d beaten",beat,all); return; }
  auto& b=kBosses[sel]; static int ns=-1; static const Grace* near_=nullptr; static bool nr=false; if (ns!=sel||nr!=E.itemsReady) { ns=sel; nr=E.itemsReady; near_=nearest(b); }
  head(b.name); ImGui::BeginDisabled(!E.canWarp()||!near_);
  if (ImGui::Button(dead[sel]?"Fight again":"Go fight",ImVec2(150,36))) { if (!dead[sel]) warpTo(*near_); else if (guard()) { if (setBoss(b,false)) { at=0; if (E.warp(near_->id)) say(std::string(b.name)+" is back. Warping to "+near_->name); else say("Boss is back. Rest or warp to load it."); } else say("Couldn't bring that boss back",true); } }
  ImGui::EndDisabled(); ImGui::SameLine(); ImGui::BeginDisabled(!E.info.loaded||dead[sel]); if (ImGui::Button("Mark as beaten",ImVec2(150,36)) && guard()) { setBoss(b,true)?say("Marked as beaten. Rest or warp to update the world."):say("Couldn't change that boss",true); at=0; } ImGui::EndDisabled();
  ImGui::SameLine(); ImGui::BeginGroup(); if (near_) ImGui::Text("Nearest grace: %s",near_->name); else ImGui::TextColored(DIM,"No grace nearby."); ImGui::TextColored(DIM,"%s",dead[sel]?"Brings the boss back and takes you close.":"Takes you to the closest grace. Marking gives no runes or loot."); ImGui::EndGroup();
}

// ---- world ----
static void unlockRow(const char* name, const char* desc, const uint32_t* a, size_t n, const uint32_t* d, size_t m) {
  ImGui::PushID(name); float y=ImGui::GetCursorPosY(); ImGui::BeginDisabled(!E.info.loaded); if (ImGui::Button("Unlock",ImVec2(90,32))) ImGui::OpenPopup("Unlock for good?"); ImGui::EndDisabled(); ImGui::SameLine(); ImGui::SetCursorPosY(y-3); ImGui::BeginGroup(); ImGui::TextUnformatted(name); ImGui::SetCursorPosY(ImGui::GetCursorPosY()-7); ImGui::TextColored(DIM,"%s",desc); ImGui::EndGroup();
  if (ImGui::BeginPopupModal("Unlock for good?",nullptr,ImGuiWindowFlags_AlwaysAutoResize|ImGuiWindowFlags_NoMove)) { ImGui::Text("%s: this stays in your save.\nYour save gets backed up first.",name);
    if (ImGui::Button("Unlock",ImVec2(120,34))) { if (guard()) { std::vector<FlagSet> f; for (size_t i=0;i<n;i++) if (a[i]) f.push_back({a[i],true}); if (gDlc) for (size_t i=0;i<m;i++) if (d[i]) f.push_back({d[i],true}); int bad=E.setFlags(f); if (bad) say(std::to_string(f.size()-bad)+" of "+std::to_string(f.size())+" unlocked",true); else say(std::string(name)+" unlocked"); } ImGui::CloseCurrentPopup(); }
    ImGui::SameLine(); if (ImGui::Button("Cancel",ImVec2(100,34))) ImGui::CloseCurrentPopup(); ImGui::EndPopup(); }
  ImGui::PopID();
}
#define SETS(x) kAll##x, IM_ARRAYSIZE(kAll##x), kAll##x##Dlc, IM_ARRAYSIZE(kAll##x##Dlc)
static void tabWorld() {
  toggle("Show every grace on the map","Fast travel anywhere from the map while this is on. Nothing is saved.",&E.c.showGraces);
  toggle("Show the whole map","Reveals the map while this is on. Nothing is saved.",&E.c.showMap);
  head("Unlock for good"); ImGui::Checkbox("Include Erdtree DLC (only if you own it)",&gDlc); ImGui::Dummy(ImVec2(0,2));
  unlockRow("All graces","Every Site of Grace, ready for fast travel",SETS(Graces)); unlockRow("All maps","Every map fragment, underground too",SETS(Maps)); unlockRow("All cookbooks","Every crafting recipe",SETS(Cookbooks));
  unlockRow("All whetblades","Every weapon affinity at the smithing table",SETS(Whetblades)); unlockRow("All summoning pools","Every Martyr Effigy",SETS(SummoningPools)); unlockRow("All colosseums","Opens the three arenas",SETS(Colosseums));
  head("Journey"); static int ng=0; static bool seen=false; if (!E.info.loaded) seen=false; else if (!seen) { ng=std::clamp(E.info.ng,0,7); seen=true; }
  ImGui::BeginDisabled(!E.info.loaded); ImGui::SetNextItemWidth(200); ImGui::SliderInt("##ng",&ng,0,7,ng?"New Game +%d":"New Game",ImGuiSliderFlags_AlwaysClamp); ImGui::SameLine(); if (ImGui::Button("Set difficulty",ImVec2(130,30)) && guard()) E.setNg(ng)?say("Set. Rest or warp and enemies will match it."):say("Couldn't change that",true);
  ImGui::SameLine(0,24); ImGui::Text("Deaths: %d",E.info.deaths); ImGui::SameLine(); if (ImGui::Button("Reset deaths",ImVec2(120,30)) && guard()) E.setDeaths(0)?say("Deaths set to 0. We saw nothing."):say("Couldn't change that",true); ImGui::EndDisabled();
}

// ---- menus ----
static void tabMenus() {
  note(E.menuState==Found||E.state!=Attached?"Opens these anywhere, no travel needed. This menu hides so you can use them. Press Insert to bring it back. Shops still cost runes.":E.menuState==Missing?"Locked: this copy of the game looks different, so I can't open its menus safely.":"Getting ready. Load your character first.");
  ImGui::BeginChild("mn"); ImGui::BeginDisabled(!E.canMenu()); float w=(ImGui::GetContentRegionAvail().x-20)/3;
  for (int g=0;g<(int)IM_ARRAYSIZE(kMenuGroups);g++) { head(kMenuGroups[g]); int n=0; for (auto& m:kMenus) { if (m.group!=g || (!gDlc && strstr(m.name,"(DLC)")) || (!gDlc && g==3 && (strstr(m.name,"Bayle")||strstr(m.name,"Grand Altar")))) continue; if (n++%3) ImGui::SameLine(0,10); ImGui::PushID(&m);
      if (ImGui::Button("##m",ImVec2(w,34))) { if (E.menu(m.event,std::vector<int>(m.args,m.args+m.argc),m.asPlayer)) { say(std::string("Opened: ")+m.name); if (shown) toggleShow(); } else say("Couldn't open that",true); }
      ImVec2 a=ImGui::GetItemRectMin(), b=ImGui::GetItemRectMax(); ImVec4 clip(a.x+8,a.y,b.x-8,b.y); std::string t=m.name; while (t.size()>4 && ImGui::CalcTextSize(t.c_str()).x>w-16) { t.resize(t.size()-(t.size()>=3&&t.compare(t.size()-3,3,"...")==0?4:1)); t+="..."; } ImVec2 z=ImGui::CalcTextSize(t.c_str());
      ImGui::GetWindowDrawList()->AddText(ImVec2((a.x+b.x-z.x)/2,(a.y+b.y-z.y)/2),ImGui::GetColorU32(ImGuiCol_Text),t.c_str()); if (t!=m.name && ImGui::IsItemHovered()) ImGui::SetTooltip("%s",m.name); ImGui::PopID(); } }
  ImGui::EndDisabled(); ImGui::EndChild();
}

static void tabSetup() {
  head("Start the game"); ImGui::PushTextWrapPos(0); ImGui::TextColored(DIM,"Backs up your save, then starts Elden Ring without anti-cheat. Steam has to be open. In the game's network settings, choose to play offline."); ImGui::PopTextWrapPos();
  if (ImGui::Button("Launch offline",ImVec2(160,38))) launch(); ImGui::SameLine();
  if (ImGui::Button("Back up save now",ImVec2(170,38))) backup()?say("Save backed up"):say("No save found to back up",true);
  ImGui::SameLine(); if (ImGui::Button("Open backups",ImVec2(140,38))) { wchar_t a[MAX_PATH]; if (GetEnvironmentVariableW(L"APPDATA",a,MAX_PATH)) { fs::path d=fs::path(a)/L"EldenRing_Backups"; std::error_code ec; fs::create_directories(d,ec); ShellExecuteW(W,L"open",d.c_str(),nullptr,nullptr,SW_SHOW); } }
  head("Hotkeys"); const char* k[][2]={{"Insert","Show / hide menu"},{"F1","God mode"},{"F2","Infinite stamina"},{"F3","Infinite FP"},{"F4","One-hit kills"},{"F5","Speed"},{"F6","Freeze enemies"},{"F7","Save spot"},{"F8","Teleport back"},{"F9","Kill nearby enemies"},{"F10","Heal now"},{"F11","Walk through walls"},{"PgUp / Dn","Fly up / down"}};
  if (ImGui::BeginTable("hk",2)) { for (auto& r:k) { ImGui::TableNextColumn(); ImGui::TextColored(GOLD,"%s",r[0]); ImGui::SameLine(95); ImGui::TextUnformatted(r[1]); } ImGui::EndTable(); }
  head("Can't see the menu in game?"); ImGui::PushTextWrapPos(0); ImGui::TextColored(DIM,"Set the game to Borderless Windowed in its graphics settings."); ImGui::PopTextWrapPos();
}

// Original ornament: gilded frame, corner flourishes and drifting embers.
static void decor() {
  auto d=ImGui::GetWindowDrawList(); const float w=WW, h=WH; float t=GetTickCount()/1000.f;
  ImU32 a=IM_COL32(30,25,17,255), b=IM_COL32(12,11,10,255); d->AddRectFilledMultiColor(ImVec2(0,0),ImVec2(w,h),a,b,b,IM_COL32(18,15,11,255));
  d->AddRectFilledMultiColor(ImVec2(0,h-170),ImVec2(w,h),gold(0),gold(0),gold(.07f),gold(.10f));
  for (int i=0;i<22;i++) { float s=9+(i*37%11), u=fmodf(t/s+i*.137f,1.f), x=fmodf(i*173.3f,w)+sinf(t*.6f+i)*14; d->AddCircleFilled(ImVec2(x,h-u*h*.6f),.9f+(i%3)*.5f,gold(.30f*sinf(u*3.1416f)),6); }
  d->AddRect(ImVec2(6,6),ImVec2(w-6,h-6),gold(.55f)); d->AddRect(ImVec2(10,10),ImVec2(w-10,h-10),gold(.18f));
  for (int c=0;c<4;c++) { float sx=c&1?-1:1, sy=c&2?-1:1, x=c&1?w-6:6, y=c&2?h-6:6; auto P=[&](float px,float py){ return ImVec2(x+sx*px,y+sy*py); };
    d->AddBezierCubic(P(0,46),P(2,18),P(18,2),P(46,0),gold(.8f),1.4f); d->AddBezierCubic(P(4,30),P(20,26),P(26,20),P(30,4),gold(.5f),1.1f); gem(d,x+sx*9,y+sy*9,4,gold(1)); }
}
static void crest(float x, float y) { // a small sunburst over the title
  auto d=ImGui::GetWindowDrawList(); for (int i=-4;i<=4;i++) { float a=i*.33f-1.5708f, r=i%2?20.f:30.f; d->AddLine(ImVec2(x+cosf(a)*9,y+sinf(a)*9),ImVec2(x+cosf(a)*r,y+sinf(a)*r),gold(i%2?.5f:.9f),1.4f); }
  gem(d,x,y,5,gold(1)); d->AddRectFilledMultiColor(ImVec2(x-74,y+5),ImVec2(x-8,y+6),gold(0),gold(.8f),gold(.8f),gold(0)); d->AddRectFilledMultiColor(ImVec2(x+8,y+5),ImVec2(x+74,y+6),gold(.8f),gold(0),gold(0),gold(.8f));
}
static void centered(ImFont* f, const char* s) { ImGui::PushFont(f); ImGui::SetCursorPosX((200-ImGui::CalcTextSize(s).x)/2); ImGui::TextColored(GOLD,"%s",s); ImGui::PopFont(); }

static void draw(int& tab) {
  ImGui::SetNextWindowPos(ImVec2(0,0)); ImGui::SetNextWindowSize(ImVec2(WW,WH));
  ImGui::Begin("m",nullptr,ImGuiWindowFlags_NoDecoration|ImGuiWindowFlags_NoMove|ImGuiWindowFlags_NoSavedSettings);
  decor(); giveNews();
  ImGui::BeginChild("side",ImVec2(200,0),ImGuiChildFlags_AlwaysUseWindowPadding,ImGuiWindowFlags_NoScrollbar|ImGuiWindowFlags_NoScrollWithMouse);
  { ImVec2 o=ImGui::GetWindowPos(); crest(o.x+100,o.y+46); } ImGui::Dummy(ImVec2(0,38)); centered(big,"Tarnished"); centered(title,"Grand Armory"); ImGui::Dummy(ImVec2(0,8));
  const char* t[]={"     Player","     Combat","     Items","     Packs","     Warp","     Bosses","     World","     Menus","     Runes & Stats","     Movement","     Setup"};
  for (int i=0;i<11;i++) { ImGui::PushStyleColor(ImGuiCol_Text,tab==i?GOLD:ImGui::GetStyleColorVec4(ImGuiCol_Text)); ImGui::PushFont(title); if (ImGui::Selectable(t[i],tab==i,0,ImVec2(0,29))) tab=i; if (tab==i) { ImVec2 m=ImGui::GetItemRectMin(), n=ImGui::GetItemRectMax(); gem(ImGui::GetWindowDrawList(),m.x+10,(m.y+n.y)/2,4,gold(1)); } ImGui::PopFont(); ImGui::PopStyleColor(); }
  auto& I=E.info; ImGui::SetCursorPosY(WH-196.f);
  if (I.loaded) { ImGui::Text("Level %d",I.level); ImGui::TextColored(DIM,"%d runes",I.runes); bar("HP",I.hp,I.maxHp,ImVec4(.55f,.18f,.16f,1)); bar("FP",I.fp,I.maxFp,ImVec4(.20f,.32f,.55f,1)); bar("ST",I.st,I.maxSt,ImVec4(.26f,.43f,.22f,1)); }
  ImGui::EndChild(); ImGui::SameLine(0,0);
  ImGui::BeginChild("main",ImVec2(0,0),ImGuiChildFlags_AlwaysUseWindowPadding);
  // status line and window buttons
  ImVec4 c=RED; std::string s;
  switch (E.state) {
    case NoGame: s="Elden Ring isn't running. Start it from Setup."; c=DIM; break;
    case AntiCheat: s="Anti-cheat is on, so cheats are locked. Launch from Setup."; break;
    case NoAccess: s="Can't reach the game. Run this as administrator."; break;
    case BadVersion: s="Game version "+E.ver+" isn't supported yet."; break;
    case Attached: s=I.loaded?"Attached to Elden Ring "+E.ver:"Attached. Load your character."; c=I.loaded?GREEN:GOLD; }
  if (toast.size() && GetTickCount()-toastAt<3500) { s=toast; c=toastBad?RED:GOLD; }
  ImGui::AlignTextToFramePadding(); ImGui::TextColored(c,"%s",s.c_str());
  ImGui::SameLine(ImGui::GetWindowWidth()-136); if (ImGui::Button("Hide")) toggleShow(); ImGui::SameLine(); if (ImGui::Button("Quit")) quit=true;
  ImGui::Separator(); ImGui::BeginChild("body");
  void(*f[])()={tabPlayer,tabCombat,tabItems,tabPacks,tabWarp,tabBosses,tabWorld,tabMenus,tabRunes,tabMove,tabSetup}; f[tab](); ImGui::EndChild(); ImGui::EndChild();
  // drag the window from any empty space
  static bool drag=false; static POINT g; if (ImGui::IsMouseClicked(0) && !ImGui::IsAnyItemHovered() && !ImGui::IsPopupOpen("",ImGuiPopupFlags_AnyPopup)) { drag=true; GetCursorPos(&g); }
  if (!ImGui::IsMouseDown(0)) drag=false; else if (drag) { POINT p; GetCursorPos(&p); RECT r; GetWindowRect(W,&r); SetWindowPos(W,nullptr,r.left+p.x-g.x,r.top+p.y-g.y,0,0,SWP_NOSIZE|SWP_NOZORDER|SWP_NOACTIVATE); g=p; }
  ImGui::End();
}

static void style() {
  auto& s=ImGui::GetStyle(); s.WindowRounding=0; s.WindowBorderSize=0; s.WindowPadding=ImVec2(16,14); s.FrameRounding=2; s.FramePadding=ImVec2(10,5); s.ItemSpacing=ImVec2(8,7); s.ScrollbarSize=10; s.PopupRounding=3; s.GrabRounding=2; s.FrameBorderSize=1; s.SelectableTextAlign=ImVec2(0,0.5f);
  auto* c=s.Colors; auto set=[&](int i,float r,float g,float b,float a=1){ c[i]=ImVec4(r,g,b,a); };
  set(ImGuiCol_Text,.92f,.89f,.83f); set(ImGuiCol_WindowBg,.075f,.07f,.063f); set(ImGuiCol_Border,.89f,.73f,.40f,.28f); set(ImGuiCol_ModalWindowDimBg,0,0,0,.6f); set(ImGuiCol_PopupBg,.12f,.11f,.10f); set(ImGuiCol_FrameBg,.16f,.15f,.135f); set(ImGuiCol_FrameBgHovered,.21f,.20f,.18f); set(ImGuiCol_FrameBgActive,.24f,.22f,.19f);
  set(ImGuiCol_Button,.20f,.18f,.15f); set(ImGuiCol_ButtonHovered,.30f,.26f,.19f); set(ImGuiCol_ButtonActive,.40f,.33f,.21f); set(ImGuiCol_Header,.20f,.18f,.14f); set(ImGuiCol_HeaderHovered,.18f,.16f,.13f); set(ImGuiCol_HeaderActive,.26f,.22f,.16f);
  c[ImGuiCol_SliderGrab]=c[ImGuiCol_SliderGrabActive]=c[ImGuiCol_CheckMark]=GOLD; set(ImGuiCol_Separator,.25f,.22f,.17f); set(ImGuiCol_TitleBgActive,.16f,.14f,.11f); set(ImGuiCol_ScrollbarBg,0,0,0,0);
}

int WINAPI wWinMain(HINSTANCE hi, HINSTANCE, LPWSTR cmd, int) {
  HANDLE once=CreateMutexW(nullptr,TRUE,L"TarnishedMenuOnce"); if (GetLastError()==ERROR_ALREADY_EXISTS) { if (HWND o=FindWindowW(L"TarnishedMenu",nullptr)) PostMessageW(o,WM_APP,0,0); return 0; }
  WNDCLASSEXW wc{sizeof wc,CS_OWNDC,proc,0,0,hi,LoadIcon(nullptr,IDI_APPLICATION),LoadCursor(nullptr,IDC_ARROW),nullptr,nullptr,L"TarnishedMenu",nullptr}; RegisterClassExW(&wc);
  W=CreateWindowExW(WS_EX_TOPMOST,wc.lpszClassName,L"Tarnished Menu",WS_POPUP,std::max(0,(GetSystemMetrics(SM_CXSCREEN)-WW)/2),std::max(0,(GetSystemMetrics(SM_CYSCREEN)-WH)/2),WW,WH,nullptr,nullptr,hi,nullptr);
  HDC dc=GetDC(W); PIXELFORMATDESCRIPTOR pf{sizeof pf,1,PFD_DRAW_TO_WINDOW|PFD_SUPPORT_OPENGL|PFD_DOUBLEBUFFER,PFD_TYPE_RGBA,32}; int fmt=ChoosePixelFormat(dc,&pf); SetPixelFormat(dc,fmt,&pf);
  HGLRC gl=wglCreateContext(dc); if (!gl || !wglMakeCurrent(dc,gl)) { MessageBoxW(W,L"Couldn't start graphics. Update your graphics driver.",L"Tarnished Menu",MB_ICONERROR); return 1; }
  ImGui::CreateContext(); auto& io=ImGui::GetIO(); io.IniFilename=nullptr; style();
  ImFontConfig fc; fc.FontDataOwnedByAtlas=false; fc.OversampleH=fc.OversampleV=2;
  io.Fonts->AddFontFromMemoryTTF((void*)f_garamond,sizeof f_garamond,20,&fc); big=io.Fonts->AddFontFromMemoryTTF((void*)f_cinzel,sizeof f_cinzel,27,&fc); title=io.Fonts->AddFontFromMemoryTTF((void*)f_cinzel,sizeof f_cinzel,17,&fc);
  ImGui_ImplWin32_InitForOpenGL(W); ImGui_ImplOpenGL3_Init();
  ShowWindow(W,SW_SHOW); SetForegroundWindow(W); int tab=10; if (cmd && *cmd) tab=std::clamp(_wtoi(cmd),0,10);
  while (!quit) {
    MSG m; while (PeekMessageW(&m,nullptr,0,0,PM_REMOVE)) { TranslateMessage(&m); DispatchMessageW(&m); if (m.message==WM_QUIT) quit=true; }
    E.tick(); hotkeys();
    if (shown) { ImGui_ImplOpenGL3_NewFrame(); ImGui_ImplWin32_NewFrame(); ImGui::NewFrame(); draw(tab); ImGui::Render();
      glViewport(0,0,WW,WH); glClear(GL_COLOR_BUFFER_BIT); ImGui_ImplOpenGL3_RenderDrawData(ImGui::GetDrawData()); SwapBuffers(dc); }
    Sleep(!shown || GetForegroundWindow()!=W ? 25 : 12);   // ease off while you are playing
  }
  E.detach();   // switch every cheat off in the game before leaving
  ImGui_ImplOpenGL3_Shutdown(); ImGui_ImplWin32_Shutdown(); ImGui::DestroyContext(); return 0;
}

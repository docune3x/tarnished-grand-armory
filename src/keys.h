// Hotkeys, pins and settings. Everything that can be switched or pressed is in kActs.
#pragma once
static void toggleShow(); static void doSave(); static void doLoad(); static void doKill(); static void doHeal(); static void doNoon(); static void doNight(); static void doRushSkip();
struct Act { const char *id,*name,*desc; bool* v; void(*fn)(); int key; bool pin=false; int def=0, was=0; };   // v: a switch. fn: a button.
static const int PAD=0x10000;   // keys from here up are controller buttons, one bit each
static Act kActs[]={
  {"menu","Show / hide menu","",nullptr,toggleShow,VK_INSERT},
  {"god","God mode","Hits do no damage and can't kill you",&E.c.god,nullptr,VK_F1},
  {"nodead","Can't die","You still take damage, but stop at 1 HP",&E.c.noDead,nullptr,0},
  {"stamina","Infinite stamina","Sprint, roll and swing forever",&E.c.stamina,nullptr,VK_F2},
  {"fp","Infinite FP","Free spells and weapon skills",&E.c.fp,nullptr,VK_F3},
  {"items","Infinite items","Flasks, pots and consumables don't run out",&E.c.items,nullptr,0},
  {"arrows","Infinite arrows","Arrows and bolts don't run out",&E.c.arrows,nullptr,0},
  {"torrent","Immortal Torrent","Your horse can't die",&E.c.torrent,nullptr,0},
  {"autoheal","Auto heal","Refills HP, FP and stamina when you drop below half health",&E.c.autoHeal,nullptr,0},
  {"heal","Heal now","Refills HP, FP and stamina",nullptr,doHeal,VK_F10},
  {"oneshot","One-hit kills","Everything you hit takes 9,999,999 damage",&E.c.oneShot,nullptr,VK_F4},
  {"freeze","Freeze enemies","Enemies stop thinking and just stand there",&E.c.freeze,nullptr,VK_F6},
  {"unseen","Invisible to enemies","Enemies don't see or hear you, so you can walk right past",&E.c.unseen,nullptr,0},
  {"drops","100% drop rate","Enemies drop an item every time, if they have one to drop",&E.c.drops,nullptr,0},
  {"kill","Kill nearby enemies","Ordinary base game enemies within 60 metres",nullptr,doKill,VK_F9},
  {"keeprunes","Keep runes when you die","Your runes stay with you instead of dropping on the ground",&E.c.keepRunes,nullptr,0},
  {"speed","Change speed","Speeds up or slows down your character",&E.c.speedOn,nullptr,VK_F5},
  {"nogravity","No gravity","Float in place. Hold the fly keys to rise and sink.",&E.c.noGravity,nullptr,0},
  {"noclip","Walk through walls","Turns gravity off too. Land close above solid ground. A long drop puts you back where you took off.",&E.c.noClip,nullptr,VK_F11},
  {"flyup","Fly up (hold)","",nullptr,nullptr,VK_PRIOR},
  {"flydown","Fly down (hold)","",nullptr,nullptr,VK_NEXT},
  {"savespot","Save spot","Remembers where you are standing",nullptr,doSave,VK_F7},
  {"loadspot","Teleport back","Jumps to the saved spot, if it's nearby",nullptr,doLoad,VK_F8},
  {"noon","Make it noon","",nullptr,doNoon,0},
  {"night","Make it midnight","",nullptr,doNight,0},
  {"stopclock","Stop the clock","The time of day stays where it is",&E.c.stopClock,nullptr,0},
  {"graces","Show every grace on the map","Fast travel anywhere from the game's map while this is on. Nothing is saved.",&E.c.showGraces,nullptr,0},
  {"map","Show the whole map","Reveals the game's map while this is on. Nothing is saved.",&E.c.showMap,nullptr,0},
  {"rushskip","Boss rush: skip this boss","",nullptr,doRushSkip,0},
};
static Act& act(const char* id) { for (auto& a:kActs) if (!strcmp(a.id,id)) return a; return kActs[0]; }

struct PinItem { uint32_t id; int level, qty; };
static std::vector<uint32_t> pinPlaces; static std::vector<PinItem> pinItems; static std::vector<int> rushList; static bool gDlc=false, gPack=false;

static fs::path dataDir() { wchar_t a[MAX_PATH]; if (!GetEnvironmentVariableW(L"APPDATA",a,MAX_PATH)) return {}; fs::path d=fs::path(a)/L"TarnishedGrandArmory"; CreateDirectoryW(d.c_str(),nullptr); return d; }
static void saveSettings() {   // written next door first, then swapped in, so a crash can't leave half a file
  fs::path d=dataDir(); if (d.empty()) return; { std::ofstream f(d/L"settings.new",std::ios::trunc); f<<"version 1\n";
    for (auto& a:kActs) { if (a.key!=a.def) f<<"key "<<a.id<<" "<<a.key<<"\n"; if (a.pin) f<<"pin "<<a.id<<"\n"; }
    for (auto p:pinPlaces) f<<"place "<<p<<"\n"; for (auto& p:pinItems) f<<"item "<<p.id<<" "<<p.level<<" "<<p.qty<<"\n"; for (int b:rushList) f<<"rush "<<kBossFlags[kBosses[b].first].id<<"\n";
    if (gDlc) f<<"dlc\n"; if (gPack) f<<"pack\n"; f.flush(); if (!f) return; }
  MoveFileExW((d/L"settings.new").c_str(),(d/L"settings.txt").c_str(),MOVEFILE_REPLACE_EXISTING);
}
static void loadSettings() {
  for (auto& a:kActs) a.def=a.key;
  std::ifstream f(dataDir()/L"settings.txt"); std::string line;
  while (std::getline(f,line)) { std::istringstream s(line); std::string k,id; s>>k;
    if (k=="key") { int v=0; s>>id>>v; for (auto& a:kActs) if (id==a.id && s && v>=0) a.key=v; }
    else if (k=="pin") { s>>id; for (auto& a:kActs) if (id==a.id) a.pin=true; }
    else if (k=="place") { uint32_t v; if (s>>v) for (auto& g:kGraces) if (g.id==v) { pinPlaces.push_back(v); break; } }
    else if (k=="item") { PinItem p; if (s>>p.id>>p.level>>p.qty) pinItems.push_back(p); }
    else if (k=="rush") { uint32_t v; if (s>>v) for (int b=0;b<(int)IM_ARRAYSIZE(kBosses);b++) if (kBossFlags[kBosses[b].first].id==v) { rushList.push_back(b); break; } }
    else if (k=="dlc") gDlc=true; else if (k=="pack") gPack=true; }
}

// ---- controller ----
struct PadState { DWORD packet; WORD buttons; BYTE lt, rt; SHORT a[4]; };
static int padNow() {   // Xbox-style controllers. Triggers use two bits the buttons leave free.
  typedef DWORD(WINAPI*Get)(DWORD,PadState*); static Get get=nullptr; static bool tried=false; static DWORD again=0;
  if (!tried) { tried=true; for (auto n:{L"xinput1_4.dll",L"xinput9_1_0.dll",L"xinput1_3.dll"}) if (HMODULE m=LoadLibraryExW(n,nullptr,LOAD_LIBRARY_SEARCH_SYSTEM32)) { get=(Get)(void*)GetProcAddress(m,"XInputGetState"); if (get) break; } }
  if (!get || (again && (int)(again-GetTickCount())>0)) return 0; int all=0; bool any=false;
  for (DWORD i=0;i<4;i++) { PadState s{}; if (get(i,&s)) continue; any=true; all|=s.buttons&0xF3FF; if (s.lt>60) all|=0x400; if (s.rt>60) all|=0x800; }
  again=any?0:GetTickCount()+3000;   // looking for a missing controller is slow, so don't do it constantly
  return all;
}
static std::string keyName(int k) {
  if (!k) return "None";
  if (k>=PAD) { static const char* n[]={"Up","Down","Left","Right","Start","Back","L3","R3","LB","RB","LT","RT","A","B","X","Y"}; std::string s; for (int i=0;i<16;i++) if (k&(1<<i)) s+=(s.empty()?"":" + ")+std::string(n[i]); return s; }
  static const struct { int k; const char* n; } t[]={{VK_INSERT,"Insert"},{VK_DELETE,"Delete"},{VK_HOME,"Home"},{VK_END,"End"},{VK_PRIOR,"PgUp"},{VK_NEXT,"PgDn"},{VK_LEFT,"Left"},{VK_RIGHT,"Right"},{VK_UP,"Up"},{VK_DOWN,"Down"},{VK_XBUTTON1,"Mouse 4"},{VK_XBUTTON2,"Mouse 5"},{VK_MBUTTON,"Middle mouse"},{VK_LSHIFT,"Left Shift"},{VK_RSHIFT,"Right Shift"},{VK_LCONTROL,"Left Ctrl"},{VK_RCONTROL,"Right Ctrl"},{VK_PAUSE,"Pause"},{VK_SNAPSHOT,"Print Screen"},{VK_DIVIDE,"Num /"}};
  for (auto& x:t) if (x.k==k) return x.n; if (k>=VK_F1&&k<=VK_F24) return "F"+std::to_string(k-VK_F1+1);
  wchar_t b[64]; int n=GetKeyNameTextW(MapVirtualKeyW(k,MAPVK_VK_TO_VSC)<<16,b,64); char u[128]; int m=n?WideCharToMultiByte(CP_UTF8,0,b,n,u,sizeof u,nullptr,nullptr):0; return m?std::string(u,m):"Key "+std::to_string(k);
}
static int padDown=0;
static bool isDown(int k) { return k>=PAD ? (padDown&(k-PAD))==(k-PAD) && k!=PAD : k && (GetAsyncKeyState(k)&0x8000); }

// Waiting for you to press the new key. Controller combos are taken when you let go.
static Act* asking=nullptr; static bool held[256]; static int combo=0;
static void askKey(Act& a) { asking=&a; combo=0; for (int i=0;i<256;i++) held[i]=GetAsyncKeyState(i)&0x8000; }
static void setKey(Act& a, int k) {
  std::string note_; if (k) for (auto& o:kActs) if (&o!=&a && o.key==k) { o.key=0; note_=std::string(". ")+o.name+" has no key now"; }
  a.key=k; a.was=1; for (auto& o:kActs) o.was=1; asking=nullptr; saveSettings(); say(std::string(a.name)+(k?": "+keyName(k):" has no key")+note_);
}
static void pumpAsking() {
  if (padDown) { combo|=padDown; return; } if (combo) { setKey(*asking,PAD|combo); return; }
  for (int i=3;i<255;i++) { bool d=GetAsyncKeyState(i)&0x8000, fresh=d&&!held[i]; held[i]=d; if (!fresh) continue;
    if (i==VK_SHIFT||i==VK_CONTROL||i==VK_MENU||i==VK_LMENU||i==VK_RMENU||i==VK_LWIN||i==VK_RWIN) continue;   // the left and right versions are reported too
    if (i==VK_ESCAPE) { asking=nullptr; for (auto& o:kActs) o.was=1; } else if (i==VK_BACK) { if (!strcmp(asking->id,"menu")) { asking=nullptr; say("The menu needs a key, or you couldn't get back in",true); } else setKey(*asking,0); } else setKey(*asking,i);
    return; }
}

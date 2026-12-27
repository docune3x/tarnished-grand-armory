// Talks to eldenring.exe: finding it, checking it is safe to touch, reading/writing cheats.
// Offsets cross-checked against The Grand Archives table, veeenu's practice tool and fromsoftware-rs.
#pragma once
#include <windows.h>
#include <tlhelp32.h>
#include <cstdint>
#include <cmath>
#include <string>
#include <algorithm>
#include <vector>
#include <unordered_map>
#include <future>
#include <functional>
#include <chrono>

struct GameVer { int a, b, c; uint32_t flags, wcm, gdm, items, give, params, worldFlags, lua, warp, mapView; };
static const GameVer kVers[] = {
  {2,2,0,0x3d6619f,0x3d65f88,0x3d5df38,0x3d67a50,0x5604e0,0x3d86c58,0x3d68448,0x3d67e48,0x599b1e,0x3d6cfc0},
  {2,2,3,0x3d661bf,0x3d65fa8,0x3d5df58,0x3d67a70,0x5604e0,0x3d86c78,0x3d68468,0x3d67e68,0x599b1e,0x3d6cfe0},
  {2,3,0,0x3d661bf,0x3d65fa8,0x3d5df58,0x3d67a70,0x560660,0x3d86c78,0x3d68468,0x3d67e68,0x599c9e,0x3d6cfe0},
  {2,4,0,0x3d6619f,0x3d65f88,0x3d5df38,0x3d67a50,0x5606a0,0x3d86c58,0x3d68448,0x3d67e48,0x599cfe,0x3d6cfc0},
  {2,5,0,0x3d6619f,0x3d65f88,0x3d5df38,0x3d67a50,0x5606a0,0x3d86c58,0x3d68448,0x3d67e48,0x599cfe,0x3d6cfc0},
  {2,6,0,0x3d6619f,0x3d65f88,0x3d5df38,0x3d67a50,0x560670,0x3d86c58,0x3d68448,0x3d67e48,0x599cce,0x3d6cfc0},
  {2,6,1,0x3d6619f,0x3d65f88,0x3d5df38,0x3d67a50,0x560670,0x3d86c58,0x3d68448,0x3d67e48,0x599cce,0x3d6cfc0},
  {2,6,2,0x3d6619f,0x3d65f88,0x3d5df38,0x3d67a50,0x5605b0,0x3d86c58,0x3d68448,0x3d67e48,0x599c0e,0x3d6cfc0},
  {2,7,0,0x3d6a20f,0x3d69ff8,0x3d61f98,0x3d6bac0,0x561400,0x3d8acd8,0x3d6c4b8,0x3d6beb8,0x59aa5e,0x3d71030},
  {2,7,1,0x3d6a20f,0x3d69ff8,0x3d61f98,0x3d6bac0,0x561400,0x3d8acd8,0x3d6c4b8,0x3d6beb8,0x59aa5e,0x3d71030},
  {2,7,2,0x3d6d22f,0x3d6d018,0x3d64fb8,0x3d6eae0,0x5618b0,0x3d8dcf8,0x3d6f4d8,0x3d6eed8,0x59af0e,0x3d74050},
};

enum { BOSS_MAP=0x54, BOSS_POS=0x48, GRACE_ID=0x8, GRACE_MAP=0x20, GRACE_POS=0x24 };   // positions inside GameAreaParam / BonfireWarpParam rows
static const int kMaxRunes = 999999999;
enum State { NoGame, AntiCheat, NoAccess, BadVersion, Attached };

struct Cheats {
  bool god=false, noDead=false, stamina=false, fp=false, items=false, arrows=false, torrent=false;
  bool oneShot=false, freeze=false, noGravity=false, speedOn=false, noClip=false, showGraces=false, showMap=false, autoHeal=false, keepRunes=false, drops=false, unseen=false, stopClock=false;
  float speed=1.5f; int runeMult=1, weather=-1;   // weather: -1 leaves it to the game
};
struct Info { bool loaded=false; int hp=0,maxHp=0,fp=0,maxFp=0,st=0,maxSt=0,runes=0,level=0,stats[8]={},scadu=0,ash=0,ng=0,deaths=0; bool runeArc=false; float x=0,y=0,z=0; uint32_t map=0; int hour=-1,minute=0,weather=-1; };

struct FlagSet { uint32_t id; bool on; };
enum ScanState { NotScanned, Scanning, Found, Missing };
struct Give { uint32_t id; int qty; };
struct Limits { int maxQty=1, maxLevel=0; };           // read from the running game
enum GiveState { Idle, Giving, GiveOk, GiveCancelled, GiveStuck };

class Engine {
public:
  State state = NoGame; Cheats c; Info info; std::string ver; DWORD pid = 0;
  bool hasPos = false;
  bool itemsReady = false; std::string itemsWhy = "Load your character first.";
  GiveState giveState = Idle; size_t giveDone = 0, giveTotal = 0;

  ~Engine() { detach(); }

  // Call often. Rescans processes about once a second, applies cheats every call.
  void tick() {
    DWORD now = GetTickCount();
    if (!lastScan || now - lastScan > 1000) { lastScan = now ? now : 1; scan(); }
    if (state == Attached) { apply(); prepareItems(); pumpGive(); }
  }

  // Puts everything back to normal in the game, then lets go of it.
  size_t dropRowCount() const { return dropRows.size(); }
  void detach() {
    dropGive();
    if (h) { Cheats keep = c; c = Cheats(); c.runeMult = 1; closing = true; if (!exited()) apply(); closing = false; calmUntil = 0; c = keep; CloseHandle(h); }
    if (scanJob.valid()) scanJob.wait();
    scanJob = {}; menuState = NotScanned; dispatch = 0; warpOk = false; blocks.clear(); bossAt.clear(); graceAt.clear(); conv.clear(); land.clear(); timeSlot=weatherSlot=0; hideOk=false; clockWas=1; weatherAt=0;
    itemsReady = false; itemsWhy = "Load your character first."; rowsById.clear(); lastTry = 0; dropRows.clear(); dropsOn = false; dropTry = 0;
    h = nullptr; pid = 0; info = Info(); hasPos = false; lastPgd = 0; prev = Cheats();
  }

  bool addRunes(int n) { return setRunes((int)std::min<int64_t>(kMaxRunes, (int64_t)info.runes + n)); }
  bool setRunes(int v) {
    if (!info.loaded || !pgd) return false;
    v = std::clamp(v, 0, kMaxRunes);
    if (!wr(pgd + 0x6C, v)) return false;
    lastRunes = info.runes = v; return true;
  }
  bool setStats(const int* s) {
    if (!info.loaded || !pgd) return false;
    int v[8], sum = 0; for (int i = 0; i < 8; i++) sum += v[i] = std::clamp(s[i], 1, 99);
    return WriteProcessMemory(h, (void*)(pgd + 0x3C), v, sizeof v, nullptr) && wr(pgd + 0x68, std::max(1, sum - 79));
  }
  bool setBlessings(int scadu, int ash) {
    if (!info.loaded || !pgd) return false;
    return wr(pgd + 0xFC, (uint8_t)std::clamp(scadu, 0, 20)) && wr(pgd + 0xFD, (uint8_t)std::clamp(ash, 0, 10));
  }
  static constexpr float kMaxDrop = 25.f;  // metres. Fall damage is off while landing, so this only has to catch the void
  bool dropsFailed = false;                // set when the drop table could not be read
  bool runesKept = false;                  // set when runes were saved from a death
  int rescued = 0;                         // a landing was undone: 1 back at takeoff, 2 floating again
  bool savePos() { if (!info.loaded) return false; sx=info.x; sy=info.y; sz=info.z; sm=info.map; return hasPos = true; }
  // Same map tile only: the game stores positions relative to loaded map chunks.
  bool canLoadPos() const { return hasPos && info.loaded && info.map == sm; }
  bool loadPos() { return canLoadPos() && move(sx - info.x, sy - info.y, sz - info.z); }
  bool nudgeY(float d) { return move(0, d, 0); }

  // ---- world flags: plain memory, no code is run in the game ----
  bool getFlag(uint32_t id) { uintptr_t a = flagAddr(id); uint8_t b = 0; return a && rd(a,b) && (b & bitOf(id)); }
  // Returns how many could not be set (0 is a clean success).
  int setFlags(const std::vector<FlagSet>& f) {
    if (!info.loaded) return (int)f.size();
    int bad = 0; blocks.clear();
    for (auto& x : f) { uintptr_t a = flagAddr(x.id); uint8_t b = 0; if (!a || !rd(a,b)) { bad++; continue; }
      uint8_t n = x.on ? b | bitOf(x.id) : b & ~bitOf(x.id); if (n != b && !wr(a,n)) bad++; }
    return bad;
  }
  void forgetFlagCache() { blocks.clear(); }

  // ---- warping ----
  bool canWarp() const { return warpOk && info.loaded && info.hp > 0 && !thread && giveState != Giving && giveState != GiveStuck; }
  bool warp(uint32_t grace) {
    if (!canWarp()) return false;
    uintptr_t man = ptr(base+v->lua), a = man ? ptr(man+0x18) : 0, b = man ? ptr(man+0x08) : 0; if (!a || !b) return false;
    Code c; c.start(); c.rcx(a); c.rdx(b); c.r8(grace-1000); c.r9zero(); c.call(base+v->warp+2);
    return run(c, nullptr, 0, 0);
  }

  // ---- shops and grace menus anywhere ----
  ScanState menuState = NotScanned;
  bool canMenu() const { return menuState == Found && info.loaded && info.hp > 0 && !thread && giveState != Giving && giveState != GiveStuck; }
  bool menu(int event, const std::vector<int>& args, bool asPlayer) {
    if (!canMenu() || args.size() > 6) return false;
    if (!ensureRemote()) return false;
    uint64_t who = ~0ull; if (asPlayer && !rd(player+8, who)) return false;
    // A stand-in for the NPC conversation the game expects. Layout: see offsets below.
    const uintptr_t D = remote+0x1000; uint8_t d[0x400] = {}; auto q=[&](int o, uint64_t x){ memcpy(d+o,&x,8); }; auto i4=[&](int o, int x){ memcpy(d+o,&x,4); };
    const int U=0x40, N=0x100, J=0x200, V=0x240, X=0x280, A=0x300; const uintptr_t stubs = remote+0x800;
    q(0x08,D+U); q(0x10,D+N); q(U+0x30,who); q(N+0x40,who); q(N+0x98,D+J); q(J+0x18,D+N);
    q(V,stubs); q(V+8,stubs); q(V+0x10,stubs+0x10); q(V+0x18,stubs+0x20); q(V+0x20,stubs+0x30);
    q(X,D+V); q(X+8,D+A); i4(X+0x10,1+(int)args.size());
    i4(A,event); i4(A+8,2); for (size_t k=0;k<args.size();k++) { i4(A+0x10*(k+1),args[k]); i4(A+0x10*(k+1)+8,2); }
    Code c; c.start(); c.rcx(D); c.rdx(D+X); c.call(dispatch);
    return run(c, d, sizeof d, 0);
  }

  // ---- one-off actions ----
  bool heal() { if (!info.loaded || info.hp <= 0) return false; return wr(data+0x138,info.maxHp) && wr(data+0x148,info.maxFp) && wr(data+0x154,info.maxSt); }
  bool setRuneArc(bool on) { uint8_t b=0; return info.loaded && rd(pgd+0xFF,b) && wr(pgd+0xFF,(uint8_t)(on?b|1:b&~1)); }
  bool setNg(int n) { uintptr_t g = info.loaded ? ptr(base+v->gdm) : 0; return g && wr(g+0x120, std::clamp(n,0,7)); }
  bool setDeaths(int n) { uintptr_t g = info.loaded ? ptr(base+v->gdm) : 0; return g && wr(g+0x94, std::max(0,n)); }
  // Ordinary enemies only: friendly characters and bosses aren't on the list. Returns how many.
  static constexpr float kKillRange = 60.f;  // metres
  static bool isFriendly(uint8_t t) { return t<=5 || t==8 || t==12 || t==16 || t==17 || t==26 || t==28 || t==47; } // you, co-op, friendly characters, spirit ashes
  int killNearby() {
    if (!info.loaded) return 0;
    static const char* list = "2041 2270 2271 2272 2273 2274 2275 2276 2277 3000 3010 3020 3061 3070 3080 3170 3171 3180 3300 3320 3330 3350 3360 3361 3370 3371 3450 3451 3460 3470 3471 3500 3510 3550 3610 3620 3630 3650 3660 3661 3662 3670 3700 3702 3703 3704 3730 3750 3800 3810 3850 3860 3900 3901 3910 3950 3970 4000 4020 4040 4050 4070 4071 4080 4090 4100 4101 4110 4120 4140 4150 4160 4161 4162 4163 4164 4165 4166 4167 4170 4171 4180 4190 4191 4192 4200 4201 4210 4220 4230 4240 4241 4250 4280 4290 4300 4310 4311 4312 4313 4314 4315 4316 4320 4321 4340 4350 4351 4352 4353 4354 4355 4356 4360 4361 4362 4363 4364 4365 4366 4370 4371 4372 4373 4374 4375 4376 4377 4380 4381 4382 4383 4384 4385 4400 4420 4421 4430 4440 4441 4442 4460 4470 4480 4481 4482 4483 4490 4491 4492 4550 4560 4561 4570 4580 4600 4601 4602 4603 4604 4630 4660 4770 4960 6030 6031 6050 6060 6080 6081 6082 8100 8101 8110 8120";
    uintptr_t mp = ptr(mods+0x68); float me[3]; if (!mp || !rd(mp+0x70,me)) return 0;   // same coordinates the enemies use
    int killed = 0; uintptr_t w = ptr(base+v->wcm);
    for (uint32_t off : {0x1CC60u, 0x1E270u}) {
      uintptr_t set = w ? ptr(w+off) : 0, arr = set ? ptr(set+0x18) : 0; int n = 0; if (!arr || !rd(set+0x10,n) || n <= 0 || n > 4096) continue;
      for (int i = 0; i < n; i++) {
        uintptr_t chr = ptr(arr+i*0x10); if (!chr || chr == player) continue;
        uintptr_t m = ptr(chr+0x190), d = m ? ptr(m) : 0; wchar_t id[4]; int hp[2]; if (!d || !rd(d+0x1A2,id) || !rd(d+0x138,hp)) continue;
        char t[5] = {}; bool ok = true; for (int k=0;k<4;k++) { ok &= id[k] >= L'0' && id[k] <= L'9'; t[k] = (char)id[k]; }
        if (!ok || !strstr(list,t) || hp[0] <= 0 || hp[1] <= 0) continue;
        // Only things on a hostile side, and only close by. Without this it wiped out everything loaded on the map.
        uint8_t team=0; if (!rd(chr+0x6C,team) || isFriendly(team)) continue;
        uintptr_t ph = ptr(m+0x68); float q[3]; if (!ph || !rd(ph+0x70,q)) continue;
        float dx=q[0]-me[0], dy=q[1]-me[1], dz=q[2]-me[2]; if (!(dx*dx+dy*dy+dz*dz <= kKillRange*kKillRange)) continue;
        if (wr(d+0x138,0)) killed++;
      }
    }
    return killed;
  }

  // Finds the closest grace to a boss from the game's own coordinates. -1 if unknown.
  struct Spot { int area=-1, block=0; float x=0, y=0, z=0; uint32_t flag=0; int gx=0, gz=0; };   // x,z count from the corner of the whole map in the open world
  const Spot* bossSpot(uint32_t id) const { auto i=bossAt.find(id); return i==bossAt.end()?nullptr:&i->second; }
  const Spot* graceSpot(uint32_t id) const { auto i=graceAt.find(id); if (i==graceAt.end()) i=graceAt.find(id+1000); return i==graceAt.end()?nullptr:&i->second; }

  // Where something sits on the world map: layer 0 is the surface, 1 underground, 2 the DLC. Dungeons have their
  // own coordinates, and the game keeps a table of where each one belongs on the surface.
  struct MapPos { int layer=-1; float x=0, y=0, z=0; };
  MapPos place(int area, int gx, int gz, float x, float y, float z) const {
    MapPos m; int layer = area==12 ? 1 : -1;
    for (int hop=0; hop<4; hop++) {
      if (area==60||area==61) { m.layer = layer>=0?layer:area==61?2:0; m.x=gx*256.f+x; m.y=y; m.z=gz*256.f+z; return m; }
      const Conv* best=nullptr; int score=0;
      for (auto& c : conv) { if (c.sa!=area) continue; int k=1+(c.sx==gx?4:0)+(c.sx==gx&&c.sz==gz?2:0)+(c.main?1:0); if (k>score) { score=k; best=&c; } }
      if (!best) break;
      x+=best->d[0]-best->s[0]; y+=best->d[1]-best->s[1]; z+=best->d[2]-best->s[2]; area=best->da; gx=best->dx; gz=best->dz;
    }
    return m;
  }
  MapPos place(const Spot& s) const { return s.area<0 ? MapPos() : place(s.area,s.gx,s.gz,s.x-(s.area==60||s.area==61?s.gx*256.f:0),s.y,s.z-(s.area==60||s.area==61?s.gz*256.f:0)); }
  MapPos you() const { return info.loaded ? place(info.map>>24,info.map>>16&0xFF,info.map>>8&0xFF,info.x,info.y,info.z) : MapPos(); }
  std::vector<MapPos> land;                // every known place, for drawing the shape of the world

  // ---- time and weather ----
  bool canTime() const { return timeSlot && info.loaded && info.hour>=0; }
  bool canWeather() const { return weatherSlot && info.loaded; }
  bool canHide() const { return hideOk; }
  bool scanned() const { return menuState==Found || menuState==Missing; }
  bool setTime(int hour, int minute) {     // the same request an event script makes
    uintptr_t t = canTime() ? ptr(timeSlot) : 0; uint32_t v3[3] = {(uint32_t)std::clamp(hour,0,23),(uint32_t)std::clamp(minute,0,59),0};
    return t && wr(t+0x28,v3);
  }

  // Does this exact item (including affinity and ash level) exist in the running game?
  const Limits* limits(uint32_t id) const { auto i = rowsById.find(id); return i == rowsById.end() ? nullptr : &i->second; }

  // Queues items; the game's own "receive item" function hands them out ten at a time.
  // baseId is what gets checked against the game's data, since weapon levels aren't separate rows.
  bool give(uint32_t baseId, int level, int qty) {
    const Limits* l = limits(baseId); if (!l || !canGive()) return false;
    startGive({{baseId + (uint32_t)std::clamp(level,0,l->maxLevel), std::clamp(qty,1,l->maxQty)}}); return true;
  }
  size_t giveAll(const std::vector<uint32_t>& ids) {
    if (!canGive()) return 0;
    std::vector<Give> g; for (auto id : ids) if (limits(id)) g.push_back({id,1});
    size_t n = g.size(); if (n) startGive(g); return n;
  }
  // A mix of items with amounts. Anything the running game doesn't have is skipped.
  size_t giveMany(const std::vector<Give>& want) {
    if (!canGive()) return 0;
    std::vector<Give> g; for (auto& w : want) if (auto l = limits(w.id)) g.push_back({w.id, std::clamp(w.qty,1,l->maxQty)});
    size_t n = g.size(); if (n) startGive(g); return n;
  }
  bool giveLeveled(std::vector<Give> g, const std::function<int(uint32_t)>& level) {
    if (!canGive()) return false;
    std::vector<Give> out; for (auto& w : g) if (auto l = limits(w.id)) out.push_back({w.id+(uint32_t)std::clamp(level(w.id),0,l->maxLevel), std::clamp(w.qty,1,l->maxQty)});
    if (out.empty()) return false; startGive(out); return true;
  }
  bool canGive() const { return itemsReady && info.loaded && info.hp > 0 && giveState != Giving && giveState != GiveStuck; }

private:
  struct Code { // tiny helper that writes one function call
    uint8_t b[128]; int n=0;
    void put(std::initializer_list<uint8_t> x) { for (auto y:x) b[n++]=y; }  void q(uint64_t x) { memcpy(b+n,&x,8); n+=8; }
    void start() { put({0x48,0x83,0xEC,0x28}); }
    void rcx(uint64_t x) { put({0x48,0xB9}); q(x); }  void rdx(uint64_t x) { put({0x48,0xBA}); q(x); }  void r8(uint64_t x) { put({0x49,0xB8}); q(x); }
    void r9zero() { put({0x45,0x31,0xC9}); }
    void call(uint64_t f) { put({0x48,0xB8}); q(f); put({0xFF,0xD0,0x31,0xC0,0x48,0x83,0xC4,0x28,0xC3}); }
  };
  std::unordered_map<uint32_t,uintptr_t> blocks; std::unordered_map<uint32_t,Spot> bossAt, graceAt; bool warpOk = false; uintptr_t dispatch = 0;
  struct Found_ { uintptr_t menus=0, time=0, weather=0, hide=0, silence=0; }; std::future<Found_> scanJob;
  uintptr_t timeSlot=0, weatherSlot=0; bool hideOk=false; float clockWas=1; DWORD weatherAt=0;
  struct Conv { int sa,sx,sz,da,dx,dz; float s[3],d[3]; bool main; }; std::vector<Conv> conv;

  static uint8_t bitOf(uint32_t id) { return (uint8_t)(1 << (7 - id%1000%8)); }
  uintptr_t flagAddr(uint32_t id) {
    uint32_t group = id/1000; auto hit = blocks.find(group); uintptr_t block = 0;
    if (hit != blocks.end()) block = hit->second;
    else {
      uintptr_t m = ptr(base+v->worldFlags); uint32_t div=0, size=0; if (!m || !rd(m+0x1C,div) || !rd(m+0x20,size) || div != 1000 || size < 125 || size > 4096) return 0;
      uintptr_t head = ptr(m+0x38), node = head ? ptr(head+8) : 0;
      struct { uintptr_t left, parent, right; uint8_t color, nil, pad[6]; uint32_t key, pad2; uint32_t mode, pad3; uint64_t where; } k;
      for (int step = 0; node && step < 64; step++) {
        if (!block_(node,&k,sizeof k) || k.nil) break;
        if (k.key == group) { if (k.mode == 1) { uintptr_t all = ptr(m+0x28); if (all) block = all + (uint64_t)(uint32_t)k.where*size; } else if (k.mode == 2) block = k.where; break; }
        node = k.key < group ? k.right : k.left;
      }
      blocks[group] = block;
    }
    return block ? block + id%1000/8 : 0;
  }
  bool block_(uintptr_t a, void* o, size_t n) { return block(a,o,n); }

  bool ensureRemote() { if (!remote) remote = (uintptr_t)VirtualAllocEx(h,nullptr,0x2000,MEM_COMMIT|MEM_RESERVE,PAGE_READWRITE); return remote; }
  bool run(const Code& c, const void* list, size_t size, size_t items) {
    if (thread || !ensureRemote()) return false; DWORD old;
    // Small callbacks the menu call needs: do nothing, event number, argument count, argument N.
    static const uint8_t stubs[0x40] = { 0xC3,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0, 0x48,0x8B,0x41,0x08,0x8B,0x00,0xC3,0,0,0,0,0,0,0,0,0,
      0x8B,0x41,0x10,0xC3,0,0,0,0,0,0,0,0,0,0,0,0, 0x48,0x63,0xD2,0x48,0xC1,0xE2,0x04,0x48,0x8B,0x41,0x08,0x48,0x01,0xD0,0xC3,0 };
    if (!VirtualProtectEx(h,(void*)remote,0x1000,PAGE_READWRITE,&old) || !WriteProcessMemory(h,(void*)remote,c.b,c.n,nullptr) || !WriteProcessMemory(h,(void*)(remote+0x800),stubs,sizeof stubs,nullptr)
        || (size && !WriteProcessMemory(h,(void*)(remote+0x1000),list,size,nullptr)) || !VirtualProtectEx(h,(void*)remote,0x1000,PAGE_EXECUTE_READ,&old)) return false;
    FlushInstructionCache(h,(void*)remote,0x1000);
    thread = CreateRemoteThread(h,nullptr,0,(LPTHREAD_START_ROUTINE)remote,nullptr,0,nullptr); if (!thread) return false;
    inFlight = items; giveAt = GetTickCount(); return true;
  }

  // Looks through the game's code once, on another thread. Every pattern must match exactly one place, and the
  // offsets we rely on are part of the patterns, so a changed game just switches the feature off.
  static Found_ findCode(HANDLE p, uintptr_t base) {
    Found_ out; auto get=[&](uintptr_t a, void* o, size_t n){ SIZE_T g=0; return ReadProcessMemory(p,(void*)a,o,n,&g) && g==n; };
    IMAGE_DOS_HEADER dh; IMAGE_NT_HEADERS64 nt; if (!get(base,&dh,sizeof dh) || !get(base+dh.e_lfanew,&nt,sizeof nt)) return out;
    std::vector<IMAGE_SECTION_HEADER> s(nt.FileHeader.NumberOfSections); if (!get(base+dh.e_lfanew+offsetof(IMAGE_NT_HEADERS64,OptionalHeader)+nt.FileHeader.SizeOfOptionalHeader,s.data(),s.size()*sizeof s[0])) return out;
    enum { Menu, TimeAt, TimeUse, WeatherAt, WeatherUse, Silence, Hide, N };
    struct Pat { std::vector<int> b; int key; uint32_t k; std::vector<uintptr_t> hits; } P[N];   // -1 is "anything"; key is where four fixed bytes start
    auto def=[&](int i, int key, std::vector<int> b){ P[i].b=b; P[i].key=key; uint8_t t[4]; for (int j=0;j<4;j++) t[j]=(uint8_t)b[key+j]; memcpy(&P[i].k,t,4); };
    const int _=-1;
    def(Menu,0,{0x48,0x8B,0xDA,0x4C,0x8B,0xF1,0x33,0xFF,0x89,0x7D});
    def(TimeAt,7,{0x48,0x8B,0x0D,_,_,_,_,0x45,0x33,0xC0,0xF3,0x0F,0x10,0x4D,_,0xE8});
    def(TimeUse,0,{0x83,0x7B,0x28,0x17,0x0F,0x87,_,_,_,_,0x83,0x7B,0x2C,0x3B,0x0F,0x87,_,_,_,_,0x83,0x7B,0x30,0x3B});
    def(WeatherAt,7,{0x48,0x8B,0x0D,_,_,_,_,0xF3,0x0F,0x10,0x4D,_,0xE8});
    def(WeatherUse,0,{0x44,0x38,0xB9,0x91,0,0,0,0x0F,0x84,_,_,_,_,0x66,0x44,0x39,0xA1,0x88,0,0,0});
    def(Silence,6,{0x80,0x3D,_,_,_,_,0,0x74,0x05,0x0F,0xB6,0xC3,0xEB,0x02});
    def(Hide,7,{0x0F,0xB6,0x05,_,_,_,_,0x88,0x87,0xA1,0,0,0});
    const size_t over=32; std::vector<uint8_t> buf(1<<20);
    for (auto& x : s) if (!memcmp(x.Name,".text",6)) for (size_t o=0; o<x.Misc.VirtualSize; o+=buf.size()-over) {
      size_t n = std::min(buf.size(), (size_t)x.Misc.VirtualSize-o); if (n<over || !get(base+x.VirtualAddress+o,buf.data(),n)) continue;
      const uint8_t* c = buf.data();
      for (size_t i=0; i+4<=n; i++) { uint32_t w; memcpy(&w,c+i,4);
        if (w!=P[0].k && w!=P[1].k && w!=P[2].k && w!=P[3].k && w!=P[4].k && w!=P[5].k && w!=P[6].k) continue;
        for (auto& q : P) { if (w!=q.k || i<(size_t)q.key || i-q.key+q.b.size()>n) continue; const uint8_t* z=c+i-q.key; bool ok=true; for (size_t j=0;j<q.b.size()&&ok;j++) ok=q.b[j]<0||z[j]==q.b[j];
          uintptr_t a=base+x.VirtualAddress+o+(z-c); if (ok && std::find(q.hits.begin(),q.hits.end(),a)==q.hits.end()) q.hits.push_back(a); } }
    }
    auto one=[&](int i){ return P[i].hits.size()==1 ? P[i].hits[0] : 0; };
    auto target=[&](uintptr_t a, int at, int len)->uintptr_t { int32_t d=0; return a && get(a+at,&d,4) ? a+len+d : 0; };   // address a rip-relative instruction points to
    if (one(Menu) && (one(Menu)-0x47)%16==0) out.menus=one(Menu)-0x47;
    if (one(TimeUse)) out.time=target(one(TimeAt),3,7);
    if (one(WeatherUse) && one(TimeAt)) { uintptr_t best=0; for (auto a : P[WeatherAt].hits) if (a>one(TimeAt) && a<one(TimeAt)+0x200 && (!best||a<best)) best=a; out.weather=target(best,3,7); }   // the weather is updated right after the clock
    out.silence=target(one(Silence),2,7); out.hide=target(one(Hide),3,7);
    return out;
  }

  std::unordered_map<uint32_t,Limits> rowsById; DWORD lastTry = 0;
  std::vector<Give> queue; HANDLE thread = nullptr; uintptr_t remote = 0; DWORD giveAt = 0; size_t inFlight = 0;

  void startGive(std::vector<Give> g) { queue = std::move(g); giveDone = 0; giveTotal = queue.size(); giveState = Giving; }

  void prepareItems() {
    if (info.loaded && menuState == NotScanned) { menuState = Scanning; HANDLE p = h; uintptr_t b = base; scanJob = std::async(std::launch::async,[p,b]{ return findCode(p,b); });
      uint8_t w[16]; warpOk = rd(base+v->warp,w) && w[0]==0xC3 && w[7]==0x57 && w[8]==0x48 && w[9]==0x83 && w[10]==0xEC && w[12]==0x48 && w[13]==0x8B && w[14]==0xFA && w[15]==0x44; }
    if (menuState == Scanning && scanJob.wait_for(std::chrono::seconds(0)) == std::future_status::ready) { Found_ f = scanJob.get(); dispatch = f.menus; menuState = dispatch ? Found : Missing;
      timeSlot = f.time; weatherSlot = f.weather; const uintptr_t F = base+v->flags+1; hideOk = f.hide==F+8 && f.silence==F+9; }
    if (!info.loaded || itemsReady || (lastTry && GetTickCount()-lastTry < 1000)) return;
    lastTry = GetTickCount()|1;
    // The function we're about to rely on must look exactly as expected, or items stay locked.
    uint8_t c[0x80]; static const uint8_t head[] = {0x40,0x55,0x56,0x57,0x41,0x54,0x41,0x55,0x41,0x56,0x41,0x57,0x48,0x8D}, mark[] = {0x8B,0x02,0x83,0xF8,0x0A};
    if (!rd(base+v->give, c) || memcmp(c,head,sizeof head) || std::search(c,c+sizeof c,mark,mark+5) == c+sizeof c) {
      itemsWhy = "Item spawning is locked: this copy of the game looks different (a mod or new patch?)."; return; }
    itemsWhy = "Reading the game's item data...";
    if (readRows()) { itemsReady = true; itemsWhy.clear(); }
  }

  bool readRows() {
    uintptr_t reg = ptr(base+v->params); if (!reg) return false;
    uintptr_t a = ptr(reg+0x18), z = ptr(reg+0x20); if (!a || z <= a || (z-a)/8 < 5 || (z-a)/8 > 1000) return false;
    std::vector<uintptr_t> e((z-a)/8); if (!block(a, e.data(), e.size()*8)) return false;
    static const struct { const wchar_t* n; uint32_t kind; } want[] = {{L"EquipParamWeapon",0},{L"EquipParamProtector",0x10000000},{L"EquipParamAccessory",0x20000000},{L"EquipParamGoods",0x40000000},{L"EquipParamGem",0x80000000}};
    std::unordered_map<uint32_t,Limits> out; int found = 0;
    std::unordered_map<uint32_t,Spot> bs, gs, pts; conv.clear();
    for (auto p : e) {
      uint64_t len = 0; if (!rd(p+0x28,len) || len < 13 || len > 23) continue;   // only names as long as ours
      wchar_t n[24] = {}; uintptr_t s = ptr(p+0x18); if (!s || !block(s, n, len*2)) continue;
      if (!wcscmp(n,L"GameAreaParam")) readSpots(ptr(ptr(p+0x80)+0x80), true, bs);
      if (!wcscmp(n,L"BonfireWarpParam")) readSpots(ptr(ptr(p+0x80)+0x80), false, gs);
      if (!wcscmp(n,L"WorldMapPointParam")) readPoints(ptr(ptr(p+0x80)+0x80), pts);
      if (!wcscmp(n,L"WorldMapLegacyConvParam")) readConv(ptr(ptr(p+0x80)+0x80));
      for (auto& w : want) if (!wcscmp(n,w.n)) { if (!readTable(ptr(ptr(p+0x80)+0x80), w.kind, out)) return false; found++; }
    }
    if (found != 5) return false;
    rowsById.swap(out); bossAt.swap(bs); graceAt.swap(gs);
    land.clear(); for (auto* m : {&bossAt,&graceAt,&pts}) for (auto& k : *m) { MapPos q=place(k.second); if (q.layer>=0) land.push_back(q); }
    return true;
  }

  // 100% drops. Each enemy drop is a weighted roll over up to 8 slots, and an empty slot means "nothing".
  // Taking the weight off the empty slots leaves only real items. The originals are kept and put back.
  struct DropRow { uintptr_t at; uint16_t was[8], now[8]; };
  std::vector<DropRow> dropRows; bool dropsOn = false; DWORD dropTry = 0;
  uintptr_t findTable(const wchar_t* want) {
    uintptr_t reg = ptr(base+v->params), a = reg?ptr(reg+0x18):0, z = reg?ptr(reg+0x20):0;
    if (!a || z <= a || (z-a)/8 > 1000) return 0;
    std::vector<uintptr_t> e((z-a)/8); if (!block(a, e.data(), e.size()*8)) return 0;
    const uint64_t L = wcslen(want);
    for (auto p : e) { uint64_t len=0; wchar_t n[32]={}; if (!rd(p+0x28,len) || len != L || L > 31) continue;
      uintptr_t s = ptr(p+0x18); if (s && block(s,n,L*2) && !wcscmp(n,want)) return ptr(ptr(p+0x80)+0x80); }
    return 0;
  }
  bool dropsStart() {
    uintptr_t t = findTable(L"ItemLotParam_enemy"); uint16_t n=0; if (!t || !rd(t+0x0A,n) || !n) return false;
    struct Row { uint64_t id; int64_t off, pad; }; std::vector<Row> rows(n); if (!block(t+0x40,rows.data(),n*sizeof(Row))) return false;
    int64_t lo=INT64_MAX, hi=0; for (auto& r : rows) { lo=std::min(lo,r.off); hi=std::max(hi,r.off); }
    if (lo <= 0 || hi-lo > 16<<20) return false;
    std::vector<uint8_t> buf(hi-lo+0x50); if (!block(t+lo,buf.data(),buf.size())) return false;
    dropRows.clear();
    for (auto& r : rows) {
      const uint8_t* d=&buf[r.off-lo]; int32_t id[8], cat[8]; DropRow x; memcpy(id,d,32); memcpy(cat,d+0x20,32); memcpy(x.was,d+0x40,16); memcpy(x.now,x.was,16);
      bool sane=true, item=false, empty=false;
      for (int i=0;i<8;i++) { if (id[i] < 0 || cat[i] < 0 || cat[i] > 6) sane=false; if (!x.was[i]) continue; if (id[i]) item=true; else { empty=true; x.now[i]=0; } }
      if (!sane) { dropRows.clear(); return false; }   // not the layout we know: leave the game alone
      if (item && empty) { x.at=t+r.off+0x40; dropRows.push_back(x); }
    }
    if (dropRows.empty()) return false;
    for (auto& x : dropRows) wr(x.at,x.now);
    return true;
  }
  void dropsStop() { for (auto& x : dropRows) { uint16_t cur[8]; if (rd(x.at,cur) && !memcmp(cur,x.now,16)) wr(x.at,x.was); } dropRows.clear(); }
  void pumpDrops() {
    if (c.drops == dropsOn) return;
    if (!c.drops) { dropsStop(); dropsOn=false; dropTry=0; return; }
    if (dropTry && GetTickCount()-dropTry < 1000) return;
    dropTry=GetTickCount(); if (!dropTry) dropTry=1;
    if (dropsStart()) dropsOn=true; else if (info.loaded) { c.drops=false; dropsFailed=true; }
  }

  void pumpSky() {
    uintptr_t t=timeSlot?ptr(timeSlot):0, w=weatherSlot?ptr(weatherSlot):0;
    if (t && (c.stopClock || prev.stopClock)) { float m=0; if (rd(t+0x38,m) && std::isfinite(m)) { if (c.stopClock) { if (m!=0) { clockWas=m; wr(t+0x38,0.f); } } else if (m==0) wr(t+0x38,clockWas); } }
    if (!w || !info.loaded) return;
    // Same mailbox the event scripts use: what, for how long (below zero is forever), right away, then "please look".
    auto ask=[&](int kind){ uint8_t busy=1; if (!rd(w+0x91,busy) || (busy && kind>=0)) return false; return wr(w+0x88,(int16_t)kind) && wr(w+0x8C,-1.f) && wr(w+0x90,(uint8_t)1) && wr(w+0x91,(uint8_t)1); };
    if (c.weather<0) { if (prev.weather>=0) ask(-1); weatherAt=0; return; }
    if (c.weather==info.weather && c.weather==prev.weather) return;
    if (c.weather!=prev.weather || !weatherAt || GetTickCount()-weatherAt>3000) { if (ask(c.weather)) { weatherAt=GetTickCount(); if (!weatherAt) weatherAt=1; } }   // ask again if the game changed it back
  }

  void readSpots(uintptr_t t, bool boss, std::unordered_map<uint32_t,Spot>& out) {
    uint16_t n=0; if (!t || !rd(t+0x0A,n)) return; struct Row { uint64_t id; int64_t off, pad; }; std::vector<Row> rows(n); if (!n || !block(t+0x40,rows.data(),n*sizeof(Row))) return;
    for (auto& r : rows) { uint8_t d[0x58]; if (!rd(t+r.off,d)) continue; float p[3]; const uint8_t* m = d+(boss?BOSS_MAP:GRACE_MAP); memcpy(p,d+(boss?BOSS_POS:GRACE_POS),12); uint32_t id=(uint32_t)r.id; if (!boss) { memcpy(&id,d+GRACE_ID,4); id+=1000; }   // the row names the grace itself; the place you arrive at is 1000 higher
      Spot s; s.area=m[0]; s.block=s.gx=m[1]; s.gz=m[2]; if (!boss) memcpy(&s.flag,d+4,4); s.x=p[0]; s.y=p[1]; s.z=p[2]; if (s.area==60||s.area==61) { s.x+=m[1]*256.f; s.z+=m[2]*256.f; s.block=0; }
      if (std::isfinite(s.x)&&std::isfinite(s.z)) out[id]=s; }
  }

  void readPoints(uintptr_t t, std::unordered_map<uint32_t,Spot>& out) {   // every icon on the world map
    uint16_t n=0; if (!t || !rd(t+0x0A,n) || !n) return; struct Row { uint64_t id; int64_t off, pad; }; std::vector<Row> rows(n); if (!block(t+0x40,rows.data(),n*sizeof(Row))) return;
    for (auto& r : rows) { uint8_t d[0x30]; if (!rd(t+r.off,d)) continue; Spot s; float p[3]; s.area=d[0x20]; s.block=s.gx=d[0x21]; s.gz=d[0x22]; memcpy(p,d+0x24,12);
      if (!std::isfinite(p[0])||!std::isfinite(p[2])||(!p[0]&&!p[2])) continue; const bool big=s.area==60||s.area==61; s.x=p[0]+(big?s.gx*256.f:0); s.y=p[1]; s.z=p[2]+(big?s.gz*256.f:0); out[(uint32_t)r.id]=s; }
  }
  void readConv(uintptr_t t) {
    uint16_t n=0; if (!t || !rd(t+0x0A,n) || !n) return; struct Row { uint64_t id; int64_t off, pad; }; std::vector<Row> rows(n); if (!block(t+0x40,rows.data(),n*sizeof(Row))) return;
    for (auto& r : rows) { uint8_t d[0x28]; if (!rd(t+r.off,d)) continue; Conv c{d[4],d[5],d[6],d[0x14],d[0x15],d[0x16],{},{},(d[0x24]&1)!=0}; memcpy(c.s,d+8,12); memcpy(c.d,d+0x18,12);
      bool ok=c.sa!=c.da; for (float f:c.s) ok&=std::isfinite(f); for (float f:c.d) ok&=std::isfinite(f); if (ok) conv.push_back(c); }
  }

  bool readTable(uintptr_t t, uint32_t kind, std::unordered_map<uint32_t,Limits>& out) {
    uint16_t n = 0; if (!t || !rd(t+0x0A,n) || !n) return false;
    struct Row { uint64_t id; int64_t off, pad; }; std::vector<Row> rows(n); if (!block(t+0x40, rows.data(), n*sizeof(Row))) return false;
    const int need = kind==0 ? 0x254 : kind==0x40000000 ? 0x72 : 0; std::vector<uint8_t> buf; int64_t lo = 0;
    if (need) {   // one big read instead of thousands of small ones
      int64_t hi = 0; lo = INT64_MAX; for (auto& r : rows) { lo = std::min(lo,r.off); hi = std::max(hi,r.off); }
      if (lo <= 0 || hi-lo > 64<<20) return false;
      buf.resize(hi-lo+need); if (!block(t+lo, buf.data(), buf.size())) return false;
    }
    for (auto& r : rows) {
      if (r.id >= 0x10000000) continue;
      Limits l; const uint8_t* d = need ? &buf[r.off-lo] : nullptr;
      if (kind == 0) {
        int32_t up1, up16; memcpy(&up1,d+0x64,4); memcpy(&up16,d+0x250,4);
        l.maxLevel = up1 == -1 ? 0 : up16 == -1 ? 10 : 25;
        uint8_t cat = d[0xE6]; if (cat == 13 || cat == 14) { l.maxQty = 99; l.maxLevel = 0; }   // arrows and bolts
      } else if (kind == 0x40000000) {
        int16_t hold, box; memcpy(&hold,d+0x3A,2); memcpy(&box,d+0x70,2); int8_t pot = (int8_t)d[0x2E];
        l.maxQty = pot > 0 ? 10 : std::clamp((int)hold+std::max<int>(box,0), 1, 999);
      }
      out[kind|(uint32_t)r.id] = l;
    }
    return true;
  }

  void pumpGive() {
    if (thread) {
      if (WaitForSingleObject(thread,0) == WAIT_OBJECT_0) { CloseHandle(thread); thread = nullptr; giveDone += inFlight; giveAt = GetTickCount(); }
      else { if (giveState != GiveStuck && GetTickCount()-giveAt > 15000) { giveState = GiveStuck; queue.clear(); } return; }
      if (giveState == GiveStuck) giveState = Idle;   // it was only slow
    }
    if (giveState != Giving) return;
    if (queue.empty()) { giveState = GiveOk; return; }
    if (!info.loaded || info.hp <= 0) { queue.clear(); giveState = GiveCancelled; return; }
    if (giveDone && GetTickCount()-giveAt < 120) return;   // let the game breathe between batches
    if (!sendBatch()) { queue.clear(); giveState = GiveCancelled; }
  }

  bool sendBatch() {
    uintptr_t man = ptr(base+v->items); if (!man) return false;
    if (!ensureRemote()) return false;
    Code c; c.start(); c.rcx(man); c.rdx(remote+0x1000); c.r8(remote+0x1800); c.r9zero(); c.call(base+v->give);
    #pragma pack(push,1)
    struct { uint32_t count; struct { uint32_t id, qty; int32_t durability, gem; } it[10]; } r{};
    #pragma pack(pop)
    r.count = (uint32_t)std::min<size_t>(10,queue.size());
    for (uint32_t i=0;i<r.count;i++) r.it[i] = {queue[i].id,(uint32_t)queue[i].qty,-1,-1};
    if (!run(c,&r,sizeof r,r.count)) return false;
    queue.erase(queue.begin(),queue.begin()+r.count); return true;
  }

  void dropGive() {
    bool busy = thread && WaitForSingleObject(thread,2000) != WAIT_OBJECT_0;
    if (thread) CloseHandle(thread);
    if (h && remote && !busy) VirtualFreeEx(h,(void*)remote,0,MEM_RELEASE);   // never free code that's still running
    thread = nullptr; remote = 0; queue.clear(); giveState = Idle; giveDone = giveTotal = 0;
  }
  bool block(uintptr_t a, void* o, size_t n) { SIZE_T g=0; return a > 0x10000 && ReadProcessMemory(h,(void*)a,o,n,&g) && g==n; }

  HANDLE h = nullptr; uintptr_t base = 0; const GameVer* v = nullptr; DWORD lastScan = 0;
  uintptr_t player = 0, data = 0, mods = 0, pgd = 0, lastPgd = 0; int lastRunes = -1; DWORD loadedAt = 0;
  float sx=0, sy=0, sz=0; uint32_t sm=0; Cheats prev; float landY=0, maxDrop=kMaxDrop, tx=0, ty=0, tz=0; uint32_t tm=0; DWORD landAt=0; bool hasTakeoff=false;
  int carry=0, stainBefore=0; DWORD deadAt=0, calmUntil=0; bool wasCalm=false, closing=false;

  template<class T> bool rd(uintptr_t a, T& o) { SIZE_T n=0; return a > 0x10000 && ReadProcessMemory(h,(void*)a,&o,sizeof o,&n) && n==sizeof o; }
  template<class T> bool wr(uintptr_t a, const T& x) { SIZE_T n=0; return a > 0x10000 && WriteProcessMemory(h,(void*)a,&x,sizeof x,&n) && n==sizeof x; }
  uintptr_t ptr(uintptr_t a) { uintptr_t p=0; return rd(a,p) ? p : 0; }
  bool exited() { DWORD code=0; return !GetExitCodeProcess(h,&code) || code != STILL_ACTIVE; }

  // Flat distance back to the takeoff spot. The open world is a grid of 256 m tiles, each with its own coordinates.
  bool mapDelta(float& dx, float& dz) {
    dx=tx-info.x; dz=tz-info.z; if (info.map==tm) return true;
    const int area=info.map>>24; if ((area!=60 && area!=61) || (tm>>24)!=(uint32_t)area || (info.map&0xFF) || (tm&0xFF)) return false;
    dx+=256.f*((int)(tm>>16&0xFF)-(int)(info.map>>16&0xFF)); dz+=256.f*((int)(tm>>8&0xFF)-(int)(info.map>>8&0xFF)); return true;
  }

  bool move(float dx, float dy, float dz) {
    uintptr_t phys = info.loaded ? ptr(mods + 0x68) : 0; float p[3];
    if (!phys || !rd(phys + 0x70, p)) return false;
    for (float f : p) if (!std::isfinite(f)) return false;
    p[0]+=dx; p[1]+=dy; p[2]+=dz; return wr(phys + 0x70, p);
  }

  void scan() {
    DWORD game = 0; bool eac = false;
    HANDLE s = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0); PROCESSENTRY32W e; e.dwSize = sizeof e;
    if (s != INVALID_HANDLE_VALUE) {
      if (Process32FirstW(s,&e)) do {
        if (!_wcsicmp(e.szExeFile, L"eldenring.exe")) game = e.th32ProcessID;
        for (auto n : {L"start_protected_game.exe", L"EasyAntiCheat_EOS.exe", L"EasyAntiCheat.exe"})
          if (!_wcsicmp(e.szExeFile, n)) eac = true;
      } while (Process32NextW(s,&e));
      CloseHandle(s);
    }
    if (h && (game != pid || exited())) detach();
    if (!game) { state = NoGame; return; }
    if (eac) { detach(); state = AntiCheat; return; }   // never touch a protected session
    if (h) return;
    attach(game);
  }

  void attach(DWORD id) {
    state = NoAccess;
    HANDLE p = OpenProcess(PROCESS_QUERY_INFORMATION|PROCESS_VM_READ|PROCESS_VM_WRITE|PROCESS_VM_OPERATION|PROCESS_CREATE_THREAD, FALSE, id);
    if (!p) return;
    HANDLE m = CreateToolhelp32Snapshot(TH32CS_SNAPMODULE, id); MODULEENTRY32W e; e.dwSize = sizeof e;
    base = 0; std::wstring path;
    if (m != INVALID_HANDLE_VALUE) { if (Module32FirstW(m,&e)) { base=(uintptr_t)e.modBaseAddr; path=e.szExePath; } CloseHandle(m); }
    if (!base) { CloseHandle(p); return; }
    DWORD z=0, n=GetFileVersionInfoSizeW(path.c_str(),&z); std::string buf(n,0); VS_FIXEDFILEINFO* f=nullptr; UINT l=0;
    v = nullptr; ver = "unknown";
    if (n && GetFileVersionInfoW(path.c_str(),0,n,&buf[0]) && VerQueryValueW(&buf[0],L"\\",(void**)&f,&l) && f) {
      int a=HIWORD(f->dwFileVersionMS), b=LOWORD(f->dwFileVersionMS), d=HIWORD(f->dwFileVersionLS);
      // The exe says 2.7.2 where the title screen says 1.17.2; show the one players know.
      ver = a==2 ? "1."+std::to_string(b+10)+"."+std::to_string(d) : std::to_string(a)+"."+std::to_string(b)+"."+std::to_string(d);
      for (auto& k : kVers) if (k.a==a && k.b==b && k.c==d) v=&k;
    }
    if (!v) { CloseHandle(p); state = BadVersion; return; }
    h = p; pid = id; state = Attached; prev = Cheats();
  }

  void readInfo() {
    info = Info();
    uintptr_t w = ptr(base + v->wcm), g = ptr(base + v->gdm);
    player = w ? ptr(w + 0x1E508) : 0; mods = player ? ptr(player + 0x190) : 0;
    data = mods ? ptr(mods) : 0; pgd = g ? ptr(g + 8) : 0;
    int p[10], s[14]; float q[3]; uint8_t b[2] = {};
    if (!data || !pgd || !rd(data+0x138,p) || !rd(pgd+0x3C,s) || !rd(player+0x6C0,q)) return;
    if (p[1] <= 0 || p[1] > 1000000) return;
    for (int i=0;i<8;i++) if (s[i] < 1 || s[i] > 99) return;   // sanity: these must look like stats
    if (s[12] < 0 || s[12] > kMaxRunes) return;
    rd(pgd+0xFC,b); rd(player+0x6D0,info.map);
    info.hp=p[0]; info.maxHp=p[1]; info.fp=p[4]; info.maxFp=p[5]; info.st=p[7]; info.maxSt=p[8];
    uint8_t arc=0; rd(pgd+0xFF,arc); info.runeArc=arc&1; rd(g+0x120,info.ng); rd(g+0x94,info.deaths);
    std::copy(s,s+8,info.stats); info.level=s[11]; info.runes=s[12]; info.scadu=b[0]; info.ash=b[1];
    info.x=q[0]; info.y=q[1]; info.z=q[2]; info.loaded=true;
    uint64_t clock=0; int16_t sky=-1; uintptr_t t=timeSlot?ptr(timeSlot):0, sk=weatherSlot?ptr(weatherSlot):0;
    if (t && rd(t+8,clock)) { int hr=clock>>34&0x1F, mi=clock>>39&0x3F; if (hr<24 && mi<60) { info.hour=hr; info.minute=mi; } }
    if (sk && rd(sk+0x2A,sky)) info.weather=sky;
  }

  // Keeps a flag on while enabled; clears it once when switched off, otherwise leaves it alone.
  void flag(uintptr_t a, bool on, bool was) { uint8_t want = on; if (on || was) wr(a, want); }

  void apply() {
    readInfo();
    uintptr_t F = base + v->flags + 1;
    flag(F+1, c.torrent, prev.torrent);  flag(F+2, c.oneShot, prev.oneShot);
    flag(F+3, c.items, prev.items);      flag(F+6, c.arrows, prev.arrows);
    if (hideOk) { flag(F+8, c.unseen, prev.unseen); flag(F+9, c.unseen, prev.unseen); }   // the game's own "enemies can't see / hear the player" switches
    pumpDrops(); pumpSky();
    flag(F+0xF, c.freeze, prev.freeze);  flag(F+0x11, c.fp, prev.fp);
    flag(base+v->mapView, c.showMap, prev.showMap); flag(base+v->mapView+1, c.showGraces, prev.showGraces);
    if (info.loaded) {
      uint8_t f = 0;
      if (rd(data+0x19B, f)) {
        uint8_t n = f; auto bit=[&](int i,bool on,bool was){ if(on) n|=1<<i; else if(was) n&=~(1<<i); };
        // Landing after flying counts as falling the whole way down, so nothing may hurt you until you have landed.
        const bool calm = !closing && calmUntil && (int)(calmUntil-GetTickCount()) > 0; if (!calm) calmUntil=0;
        bit(0, c.noDead||c.god||calm, prev.noDead||prev.god||wasCalm); bit(1, c.god||calm, prev.god||wasCalm); wasCalm=calm;
        bit(2, c.fp, prev.fp); bit(3, c.stamina, prev.stamina);
        if (n != f) wr(data+0x19B, n);
      }
      if (c.speedOn || prev.speedOn) {
        uintptr_t a = ptr(mods+0x28); float cur=0;
        if (a && rd(a+0x17C8,cur) && std::isfinite(cur)) wr(a+0x17C8, c.speedOn ? std::clamp(c.speed,0.1f,5.f) : 1.f);
      }
      // Landing after walking through walls. A small lift frees feet that sank into a slope. If the drop is too
      // long, go back to the ground you took off from: the game kills anyone who keeps falling, even in god mode.
      // Heights here are map heights. The physics ones jump whenever the game re-centers itself, even mid-fall.
      { const float py=info.y; const bool ok = std::isfinite(py); const DWORD now=GetTickCount();
        const bool fly=c.noClip||c.noGravity, was=prev.noClip||prev.noGravity;
        if (fly || was) calmUntil=now+6000;   // no fall damage while flying and landing, see above
        if (fly && !was && !landAt) { tx=info.x; ty=info.y; tz=info.z; tm=info.map; hasTakeoff=true; }
        if (was && !fly && ok) { nudgeY(1.2f); landY=py+1.2f; landAt=now?now:1;
          // Lower than where you took off often means under the map, where a kill zone is waiting. Catch that sooner.
          float dx,dz; maxDrop = hasTakeoff && mapDelta(dx,dz) && info.y < ty-1.5f ? 5.f : kMaxDrop; }
        else if (fly || now-landAt > 6000) landAt=0;
        else if (landAt && ok && landY-py > maxDrop) {
          const float drop=landY-py; float dx,dz; landAt=0; calmUntil=now+4000;
          if (drop < 200) {
            if (hasTakeoff && mapDelta(dx,dz) && dx*dx+dz*dz < 250.f*250.f) { move(dx, ty-info.y+1.2f, dz); rescued=1; }
            else { nudgeY(drop); c.noClip=true; rescued=2; }   // too far away for that ground to be loaded
          } } }
      const bool float_ = c.noGravity || c.noClip;   // no walls also means no floor, so gravity goes too
      if (c.noClip || prev.noClip) { uintptr_t a = ptr(player+0x58); uint8_t b=0; if (a && rd(a+0xF0,b)) wr(a+0xF0,(uint8_t)(c.noClip ? b|8 : b&~8)); }
      if (c.autoHeal && info.hp > 0 && info.hp*2 < info.maxHp) heal();
      if (float_ || prev.noGravity || prev.noClip) {
        uintptr_t a = ptr(mods+0x68); uint8_t g=0;
        if (a && rd(a+0x1D3,g)) wr(a+0x1D3, (uint8_t)(float_ ? g|1 : g&~1));
      }
      // Keep runes: on death the game moves your runes into a bloodstain. Move them straight back, and leave
      // the stain holding whatever was already lost from an earlier death. Nothing is ever duplicated.
      { uintptr_t g=ptr(base+v->gdm), st=g?ptr(g+0x48):0; int stain=0; const DWORD now=GetTickCount();
        if (st && rd(st+0x34,stain)) {
          if (info.hp <= 0) deadAt=now?now:1;
          if (c.keepRunes && carry > 0 && info.runes == 0 && stain == carry && (deadAt || stainBefore != carry)) {
            if (wr(st+0x34,stainBefore) && setRunes(carry)) runesKept=true; }
          if (deadAt && info.hp > 0 && now-deadAt > 3000 && loadedAt) deadAt=0;
          if (!deadAt || (info.hp > 0 && info.runes > 0)) { carry=info.runes; stainBefore=stain; }
        } }
      // Rune multiplier: top up any gain. Waits 3s after loading so switching character isn't a "gain".
      if (pgd != lastPgd || !loadedAt) { lastPgd=pgd; loadedAt=GetTickCount(); if (!loadedAt) loadedAt=1; lastRunes=-1; }
      if (GetTickCount()-loadedAt > 3000) {
        int d = info.runes-lastRunes;
        if (lastRunes >= 0 && d > 0 && c.runeMult > 1)
          setRunes((int)std::min<int64_t>(kMaxRunes, lastRunes+(int64_t)d*c.runeMult));
        lastRunes = info.runes;
      }
      prev = c;
    } else { landAt=0; // between loads: only the global flags were handled, remember those
      loadedAt = 0; lastRunes = -1; Cheats k = prev; prev = c;
      prev.god|=k.god; prev.noDead|=k.noDead; prev.fp|=k.fp; prev.stamina|=k.stamina; prev.speedOn|=k.speedOn; prev.noGravity|=k.noGravity; prev.noClip|=k.noClip;
    }
  }
};

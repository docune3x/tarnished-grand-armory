// Named saves. A save is a plain copy of the game's save folder, so it can always be put back by hand too.
#pragma once
struct SaveSet { fs::path dir; std::string name, who, when; bool mine=false; FILETIME t{}; };
static std::wstring wide(const std::string& s) { std::wstring w(s.size()+1,0); int n=MultiByteToWideChar(CP_UTF8,0,s.data(),(int)s.size(),&w[0],(int)w.size()); w.resize(n); return w; }
static std::string utf8(const std::wstring& w) { std::string s(w.size()*3+1,0); int n=WideCharToMultiByte(CP_UTF8,0,w.data(),(int)w.size(),&s[0],(int)s.size(),nullptr,nullptr); s.resize(n); return s; }
static fs::path appData(const wchar_t* sub) { wchar_t a[MAX_PATH]; if (!GetEnvironmentVariableW(L"APPDATA",a,MAX_PATH)) return {}; return fs::path(a)/sub; }
static std::vector<fs::path> listDir(const fs::path& d, bool folders) { std::vector<fs::path> v; WIN32_FIND_DATAW f; HANDLE h=FindFirstFileW((d/L"*").c_str(),&f); if (h==INVALID_HANDLE_VALUE) return v;
  do { std::wstring n=f.cFileName; if (n!=L"." && n!=L".." && !!(f.dwFileAttributes&FILE_ATTRIBUTE_DIRECTORY)==folders) v.push_back(d/n); } while (FindNextFileW(h,&f)); FindClose(h); return v; }
static bool isAccount(const fs::path& p) { auto n=p.filename().wstring(); return n.size()>10 && std::all_of(n.begin(),n.end(),[](wchar_t c){ return c>=L'0'&&c<=L'9'; }); }
// Character names and levels from the save's summary block. Anything that looks odd is left out.
static std::string whoIsIn(const fs::path& dir) {
  std::string out; for (auto& acc:listDir(dir,true)) { if (!isAccount(acc)) continue; std::ifstream f(acc/L"ER0000.sl2",std::ios::binary); char m[4]={}; if (!f.read(m,4) || memcmp(m,"BND4",4)) continue;
    std::vector<uint8_t> b(0x1800); f.seekg(0x1901D04); if (!f.read((char*)b.data(),b.size())) continue;
    for (int i=0;i<10;i++) { if (b[i]!=1) continue; const uint8_t* p=&b[0xA+i*0x24C]; wchar_t n[17]={}; memcpy(n,p,32); int lv=0; memcpy(&lv,p+0x22,4); if (!n[0]||lv<1||lv>713) continue; bool ok=true; for (wchar_t* c=n;*c;c++) ok&=*c>=32; if (!ok) continue; out+=(out.empty()?"":", ")+utf8(n)+" (level "+std::to_string(lv)+")"; } }
  return out;
}
static std::vector<SaveSet> findSaves() {
  std::vector<SaveSet> v; const fs::path root=appData(L"EldenRing_Backups"); if (root.empty()) return v;
  auto add=[&](const fs::path& d, bool mine){ SaveSet s; s.dir=d; s.mine=mine; s.name=utf8(d.filename().wstring()); bool any=false; for (auto& a:listDir(d,true)) if (isAccount(a)) { WIN32_FILE_ATTRIBUTE_DATA i; if (GetFileAttributesExW((a/L"ER0000.sl2").c_str(),GetFileExInfoStandard,&i)) { any=true; if (CompareFileTime(&i.ftLastWriteTime,&s.t)>0) s.t=i.ftLastWriteTime; } }
    if (!any) return; FILETIME l; SYSTEMTIME t; FileTimeToLocalFileTime(&s.t,&l); FileTimeToSystemTime(&l,&t); wchar_t dt[64]=L"", tm[64]=L""; GetDateFormatW(LOCALE_USER_DEFAULT,DATE_SHORTDATE,&t,nullptr,dt,64); GetTimeFormatW(LOCALE_USER_DEFAULT,TIME_NOSECONDS,&t,nullptr,tm,64); s.when=utf8(std::wstring(dt)+L" "+tm); v.push_back(s); };
  for (auto& d:listDir(root/L"Named",true)) if (d.extension()!=L".new") add(d,true);
  std::vector<fs::path> a; for (auto& d:listDir(root,true)) if (d.filename()!=L"Named") a.push_back(d); std::sort(a.rbegin(),a.rend()); if (a.size()>30) a.resize(30); for (auto& d:a) add(d,false);
  std::stable_sort(v.begin(),v.end(),[](const SaveSet& x,const SaveSet& y){ return x.mine!=y.mine?x.mine:CompareFileTime(&x.t,&y.t)>0; });
  for (auto& s:v) if (s.mine) s.who=whoIsIn(s.dir); return v;
}
static std::string cleanName(std::string s) { std::string o; for (unsigned char c:s) if (c>=32 && !strchr("<>:\"/\\|?*",c)) o+=(char)c; while (o.size() && (o.back()=='.'||o.back()==' ')) o.pop_back(); while (o.size() && o[0]==' ') o.erase(0,1);
  std::string u=o; for (auto& c:u) c=(char)toupper((unsigned char)c); static const char* no[]={"CON","PRN","AUX","NUL","COM1","COM2","COM3","COM4","LPT1","LPT2","LPT3"}; for (auto n:no) if (u==n || !u.compare(0,strlen(n)+1,std::string(n)+".")) o="_"+o; return o; }
static bool toBin(const fs::path& p) { std::wstring s=p.wstring(); s.push_back(0); SHFILEOPSTRUCTW o{}; o.wFunc=FO_DELETE; o.pFrom=s.c_str(); o.fFlags=FOF_ALLOWUNDO|FOF_NOCONFIRMATION|FOF_SILENT|FOF_NOERRORUI; return !SHFileOperationW(&o) && !o.fAnyOperationsAborted && GetFileAttributesW(p.c_str())==INVALID_FILE_ATTRIBUTES; }
static bool gameRunning() { bool r=false; HANDLE s=CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS,0); PROCESSENTRY32W e; e.dwSize=sizeof e; if (s==INVALID_HANDLE_VALUE) return true;
  if (Process32FirstW(s,&e)) do for (auto n:{L"eldenring.exe",L"start_protected_game.exe",L"ersc_launcher.exe"}) if (!_wcsicmp(e.szExeFile,n)) r=true; while (Process32NextW(s,&e)); CloseHandle(s); return r; }
// Copies the current save folder under a name. Returns what went wrong, or nothing.
static std::string keepAs(const std::string& name, bool replace) {
  const fs::path src=appData(L"EldenRing"), root=appData(L"EldenRing_Backups"); if (src.empty() || whoIsIn(src).empty()&&listDir(src,true).empty()) return "No save found";
  CreateDirectoryW(root.c_str(),nullptr); CreateDirectoryW((root/L"Named").c_str(),nullptr); const fs::path to=root/L"Named"/wide(name), tmp=fs::path(to.wstring()+L".new"); const bool there=GetFileAttributesW(to.c_str())!=INVALID_FILE_ATTRIBUTES;
  if (there && !replace) return "You already have a save with that name"; if (GetFileAttributesW(tmp.c_str())!=INVALID_FILE_ATTRIBUTES && !toBin(tmp)) return "Couldn't clear an old half-finished copy";
  int n=0; if (!copyTree(src,tmp,n) || !n) return "Couldn't copy the save"; if (there && !toBin(to)) return "Couldn't replace the old copy";
  return MoveFileExW(tmp.c_str(),to.c_str(),0) ? "" : "Couldn't finish the copy";
}
// Puts a kept save back. The game must be closed, and whatever is there now is backed up first.
static std::string putBack(const fs::path& from) {
  if (gameRunning()) return "Close Elden Ring first"; const fs::path live=appData(L"EldenRing"); std::vector<fs::path> acc; for (auto& a:listDir(from,true)) if (isAccount(a) && GetFileAttributesW((live/a.filename()).c_str())!=INVALID_FILE_ATTRIBUTES) acc.push_back(a);
  if (acc.empty()) return "That save belongs to a different Steam account"; if (!backup()) return "Couldn't back up your current save, so nothing was changed";
  std::vector<std::pair<fs::path,fs::path>> done;   // copy everything first, then swap, so a full disk can't leave you with half a save
  for (auto& a:acc) for (auto& f:listDir(a,false)) { fs::path to=live/a.filename()/f.filename(), tmp=fs::path(to.wstring()+L".new"); WIN32_FILE_ATTRIBUTE_DATA x,y;
      if (!CopyFileW(f.c_str(),tmp.c_str(),FALSE) || !GetFileAttributesExW(f.c_str(),GetFileExInfoStandard,&x) || !GetFileAttributesExW(tmp.c_str(),GetFileExInfoStandard,&y) || x.nFileSizeLow!=y.nFileSizeLow) { DeleteFileW(tmp.c_str()); for (auto& d:done) DeleteFileW(d.first.c_str()); return "Couldn't copy the save, so nothing was changed"; } done.push_back({tmp,to}); }
  SYSTEMTIME st; FILETIME ft; GetSystemTime(&st); SystemTimeToFileTime(&st,&ft);   // fresh date, so Steam sees this as the newest copy
  for (auto& d:done) { HANDLE h=CreateFileW(d.first.c_str(),FILE_WRITE_ATTRIBUTES,0,nullptr,OPEN_EXISTING,0,nullptr); if (h!=INVALID_HANDLE_VALUE) { SetFileTime(h,nullptr,nullptr,&ft); CloseHandle(h); } }
  for (auto& d:done) if (!MoveFileExW(d.first.c_str(),d.second.c_str(),MOVEFILE_REPLACE_EXISTING)) return "Swap failed partway. Load the newest automatic backup to undo it.";
  return "";
}

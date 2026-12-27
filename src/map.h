// Draws our own map of the world. No game artwork is used: the shape of the land is worked out from where the game
// says its places are, then shaded like an old engraved chart.
#pragma once
#include "engine.h"
#include <GL/gl.h>
#include <thread>

struct Chart { bool ok=false; float x0=0, z1=0, size=1; std::vector<uint8_t> px; GLuint tex=0; };   // covers x0..x0+size, z1-size..z1 (north is up)

namespace chart {
static const int G=288, T=1536;
inline float hash(int x, int y) { uint32_t h=x*374761393u+y*668265263u; h=(h^(h>>13))*1274126177u; return ((h^(h>>16))&0xFFFF)/65535.f; }
inline float noise(float x, float y) { int i=(int)floorf(x), j=(int)floorf(y); float u=x-i, v=y-j; u=u*u*(3-2*u); v=v*v*(3-2*v);
  float a=hash(i,j), b=hash(i+1,j), c=hash(i,j+1), d=hash(i+1,j+1); return a+(b-a)*u+(c-a)*v+(a-b-c+d)*u*v; }
inline float fbm(float x, float y, int oct) { float s=0, a=.5f; for (int k=0;k<oct;k++) { s+=a*noise(x,y); x=x*2.03f+17.1f; y=y*2.03f+9.7f; a*=.5f; } return s; }
inline float at(const std::vector<float>& f, float x, float y) {   // smooth lookup in the coarse grid
  x=std::clamp(x,1.f,G-3.01f); y=std::clamp(y,1.f,G-3.01f); int i=(int)x, j=(int)y; float u=x-i, v=y-j;
  auto w=[](float t, float* o){ float s=1-t; o[0]=s*s*s/6; o[1]=(3*t*t*t-6*t*t+4)/6; o[2]=(3*s*s*s-6*s*s+4)/6; o[3]=t*t*t/6; }; float a[4], b[4]; w(u,a); w(v,b);
  float r=0; for (int m=0;m<4;m++) { const float* p=&f[(j+m-1)*G+i-1]; r+=b[m]*(p[0]*a[0]+p[1]*a[1]+p[2]*a[2]+p[3]*a[3]); } return r; }

inline Chart make(const std::vector<Engine::MapPos>& all, int layer) {
  Chart c; std::vector<Engine::MapPos> p; for (auto& q : all) if (q.layer==layer) p.push_back(q);
  if (p.size() < 3) return c;
  // The middle 99% decides the frame, so one stray point can't shrink everything.
  std::vector<float> xs, zs, ys; for (auto& q : p) { xs.push_back(q.x); zs.push_back(q.z); ys.push_back(q.y); } for (auto* v : {&xs,&zs,&ys}) std::sort(v->begin(),v->end());
  auto pick=[](const std::vector<float>& v, float f){ return v[(size_t)((v.size()-1)*f)]; };
  const float e=p.size()>300?.004f:0, x0=pick(xs,e), x1=pick(xs,1-e), z0=pick(zs,e), z1=pick(zs,1-e), margin=layer==1?420.f:560.f;
  c.size=std::max(x1-x0,z1-z0)+2*margin; c.x0=(x0+x1-c.size)/2; c.z1=(z0+z1+c.size)/2;
  const float cell=c.size/(G-1), y0=pick(ys,.04f), yr=std::max(40.f,pick(ys,.96f)-y0);
  std::vector<float> f(G*G,0), hs(G*G,0), hw(G*G,1e-6f);
  const float sl=layer==1?120.f:175.f, sh=300.f;                     // how far one place spreads land and height, in metres
  for (auto& q : p) { const float gx=(q.x-c.x0)/cell, gy=(c.z1-q.z)/cell; const int r=(int)(3*sh/cell)+1; const float y=std::clamp((q.y-y0)/yr,-.1f,1.15f);
    for (int j=std::max(0,(int)gy-r); j<=std::min(G-1,(int)gy+r); j++) for (int i=std::max(0,(int)gx-r); i<=std::min(G-1,(int)gx+r); i++) {
      const float d=((i-gx)*(i-gx)+(j-gy)*(j-gy))*cell*cell, a=expf(-d/(2*sl*sl)), b=expf(-d/(2*sh*sh))+1e-7f; f[j*G+i]+=a; hs[j*G+i]+=b*y; hw[j*G+i]+=b; } }
  for (int k=0;k<G*G;k++) { f[k]=1-expf(-1.35f*f[k]); hs[k]/=hw[k]; }   // squash, so crowded places don't bulge out over the sea
  c.px.resize((size_t)T*T*3); std::vector<float> F((size_t)T*T), H((size_t)T*T);
  auto rows=[&](auto fn){ std::vector<std::thread> t; const int n=std::clamp((int)std::thread::hardware_concurrency()/2,1,6); for (int k=0;k<n;k++) t.emplace_back([=]{ for (int y=k;y<T;y+=n) fn(y); }); for (auto& x:t) x.join(); };
  const float m=c.size/T, s=(float)(G-1)/T; float *PF=F.data(), *PH=H.data(); uint8_t* out=c.px.data(); const float ox=c.x0, oz=c.z1;
  const float warp=(layer==1?300.f:440.f)/cell;
  rows([&f,&hs,PF,PH,m,s,ox,oz,warp](int y){ for (int x=0;x<T;x++) { const float wx=ox+x*m, wz=oz-y*m;
    const float n=fbm(wx/260,wz/260,5)-.48f, k=430, bx=x*s+(fbm(wx/k+31,wz/k,5)-.48f)*warp, by=y*s+(fbm(wx/k,wz/k+57,5)-.48f)*warp;
    const float l=at(f,bx,by); PF[y*T+x]=l+n*.55f*std::min(1.f,l*5); PH[y*T+x]=at(hs,bx,by)+(fbm(wx/160+9,wz/160+4,5)-.48f)*.42f; } });
  const bool deep=layer==1, dlc=layer==2;
  rows([=](int y){ for (int x=0;x<T;x++) {
    const int i=y*T+x, xa=std::max(0,x-1), xb=std::min(T-1,x+1), ya=std::max(0,y-1), yb=std::min(T-1,y+1); const float v=PF[i], h=PH[i];
    const float gx=(PF[y*T+xb]-PF[y*T+xa])*.5f, gy=(PF[yb*T+x]-PF[ya*T+x])*.5f, g=sqrtf(gx*gx+gy*gy)+1e-5f;
    const float hx=(PH[y*T+xb]-PH[y*T+xa])*.5f, hy=(PH[yb*T+x]-PH[ya*T+x])*.5f, hg=sqrtf(hx*hx+hy*hy)+1e-5f;
    auto line=[&](float d, float w){ return std::clamp(1.f-(d-w),0.f,1.f); };   // d in pixels
    const float shore=.36f, grain=(hash(x,y)-.5f)*5; float r,gg,b;
    if (v < shore) {   // water: near black, with fading ripple lines along the coast like an engraving
      r=deep?13:dlc?17:14; gg=deep?15:dlc?14:15; b=deep?20:dlc?17:16; float q=0; const float lv[]={.305f,.245f,.18f,.11f}, op[]={.34f,.22f,.14f,.08f};
      for (int k=0;k<4;k++) q=std::max(q,op[k]*line(fabsf(v-lv[k])/g,.35f));
      r+=150*q; gg+=122*q; b+=76*q; r+=grain*.35f; gg+=grain*.35f; b+=grain*.35f;
    } else {
      const float t=std::clamp(h,0.f,1.f), lit=std::clamp((hx+hy)*34.f,-1.f,1.f);   // light from the top left
      const float lo[3]={deep?26.f:dlc?40.f:42.f,deep?31.f:dlc?33.f:36.f,deep?38.f:dlc?31.f:24.f}, hi[3]={deep?72.f:dlc?104.f:112.f,deep?80.f:dlc?88.f:94.f,deep?92.f:dlc?70.f:60.f};
      const float sh_=1+.46f*lit; r=(lo[0]+(hi[0]-lo[0])*t)*sh_; gg=(lo[1]+(hi[1]-lo[1])*t)*sh_; b=(lo[2]+(hi[2]-lo[2])*t)*sh_;
      const float k=h*13, near_=fabsf(k-roundf(k))/(13*hg), con=.24f*line(near_,.25f)*std::min(1.f,.9f/(13*hg*2.2f)); r*=1-con; gg*=1-con; b*=1-con;   // height lines
      const float inner=std::clamp((v-shore)/.10f,0.f,1.f), dim=.72f+.28f*inner; r=r*dim+grain; gg=gg*dim+grain; b=b*dim+grain;
    }
    const float coast=line(fabsf(v-shore)/g,.7f)*.85f; r+=(196-r)*coast; gg+=(160-gg)*coast; b+=(92-b)*coast;
    const float ex=(x-T/2.f)/(T/2.f), ey=(y-T/2.f)/(T/2.f), vig=1-.35f*std::clamp(std::max(fabsf(ex),fabsf(ey))*4-3,0.f,1.f);
    out[i*3]=(uint8_t)std::clamp(r*vig,0.f,255.f); out[i*3+1]=(uint8_t)std::clamp(gg*vig,0.f,255.f); out[i*3+2]=(uint8_t)std::clamp(b*vig,0.f,255.f); } });
  c.ok=true; return c;
}
inline void upload(Chart& c) {
  if (c.px.empty()) return; glGenTextures(1,&c.tex); glBindTexture(GL_TEXTURE_2D,c.tex); glPixelStorei(GL_UNPACK_ALIGNMENT,1);
  glTexParameteri(GL_TEXTURE_2D,0x8191 /*GL_GENERATE_MIPMAP*/,1); glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,GL_LINEAR_MIPMAP_LINEAR); glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MAG_FILTER,GL_LINEAR);
  glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_S,0x812F); glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_T,0x812F);
  glTexImage2D(GL_TEXTURE_2D,0,GL_RGB,T,T,0,GL_RGB,GL_UNSIGNED_BYTE,c.px.data()); std::vector<uint8_t>().swap(c.px);
}
}

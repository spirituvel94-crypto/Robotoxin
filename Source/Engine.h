#pragma once
#include <cmath>
#include <algorithm>
#include <vector>
#include <cstdint>

enum RxP { rEngine,rRhythm,rPitch,rMorph,rCut,rReso,rChaos,rRate,rLen,rCrush,rDown,rRing,rComb,rSpace,rSmooth,rVol,rNum };

struct RxCore {
    float p[rNum]={}, sr=48000; double beat=0;
    std::vector<int> held;
    float ph=0,ph2=0,ph3=0,gain=0,lp=0,bp=0,a1=0,a2=0,b1=0,b2=0,hold=0,holdCount=0,smooth=0,ks=0;
    long last=-999999; unsigned seed=7; int note=45;
    std::vector<float> str,comb,rev1,rev2; size_t si=0,ci=0,v1=0,v2=0; int slen=200;

    static int pick(float x,int n){ return (int)std::lround(x*(n-1)); }
    static float hash(long n,int k){ uint32_t x=(uint32_t)n*374761393u+(uint32_t)k*668265263u; x=(x^(x>>13))*1274126177u; return (float)((x^(x>>16))&0xFFFFFF)/16777216.f; }
    static float frac(float x){ return x-std::floor(x); }
    static float sn(float x){ return std::sin(6.2831853f*x); }
    float noise(){ seed=seed*1664525u+1013904223u; return (seed>>8)/8388608.f-1; }
    void prepare(double r){ sr=(float)r; reset(); }
    void reset(){ held.clear(); held.reserve(128); beat=0; last=-999999; ph=ph2=ph3=gain=lp=bp=a1=a2=b1=b2=hold=holdCount=smooth=ks=0;
        str.assign(4096,0.f); comb.assign((size_t)(sr*0.05f),0.f); rev1.assign((size_t)(sr*0.137f),0.f); rev2.assign((size_t)(sr*0.191f),0.f); si=ci=v1=v2=0; }
    void noteOn(int n){ if(held.empty()) last=-999999; noteOff(n); held.push_back(n); }
    void noteOff(int n){ held.erase(std::remove(held.begin(),held.end(),n),held.end()); }

    // eight different rhythm generators: event id, position inside the event, on/off
    void rhythm(double pos,long& id,float& t,bool& on) const {
        double u=pos*4; on=true; int r=pick(p[rRhythm],8);
        if(r==0) u=pos/4;
        else if(r==2){ long b=(long)std::floor(pos); int d=1<<(int)(hash(b,9)*4); double w=(pos-b)*d; id=b*16+(long)w; t=(float)(w-std::floor(w)); return; }
        else if(r==4){ long b=(long)std::floor(pos/2); double w=std::sqrt(pos/2-b)*9; id=b*16+(long)w; t=(float)(w-std::floor(w)); return; }
        else if(r==6) u=pos*6; else if(r==7) u=pos*2;
        id=(long)std::floor(u); t=(float)(u-id);
        int i=(int)(((id%16)+16)%16);
        if(r==3) on=(i*5)%16<5;
        if(r==5) on=hash(id%32,3)>0.4f;
        if(r==6) on=(id%6)<3;
        if(r==7) on=(id&1)!=0;
    }
    float process(float bpm){
        static const float mul[]={0.25f,0.5f,1,1.5f,2,4};
        float target=0, raw=0;
        long id=0; float t=0; bool on=false;
        rhythm(beat*mul[pick(p[rRate],6)],id,t,on);
        beat+=bpm/(60.0*sr);
        if(!held.empty()) note=held.back();
        long k=((id%64)+64)%64;
        float c=p[rChaos], m=p[rMorph], h1=hash(k,1), h2=hash(k,2);
        float semi=note-69+(p[rPitch]-0.5f)*48+std::floor((h1-0.5f)*c*36);
        float hz=std::min(440*std::pow(2.f,semi/12),sr*0.2f), inc=hz/sr;
        bool gate=!held.empty()&&on&&t<0.08f+p[rLen]*0.92f;
        if(gate) target=std::exp(-t*(1-p[rLen])*4);
        if(id!=last){ last=id; slen=std::max(8,std::min(4000,(int)(sr/std::max(20.f,hz))));
            for(int i=0;i<slen;++i) str[i]=noise(); si=0; ph=ph2=ph3=0; }
        float mm=std::min(1.f,std::max(0.f,m+(h2-0.5f)*c));
        ph=frac(ph+inc);
        switch(pick(p[rEngine],8)){
            case 0: { float drop=std::exp(-t*14); ph2=frac(ph2+inc*(1+drop*12*(0.2f+mm))); raw=sn(ph2+mm*sn(ph*2)*(drop+0.2f)); } break;
            case 1: { static const float f1[]={300,700,500,350,600}, f2[]={900,1200,1900,2400,800};
                      int vw=(int)(frac(mm*0.8f+t*0.4f+h2*c)*5);
                      float in=(2*ph-1)*0.5f;
                      float g1=2*std::sin(3.14159f*f1[vw]/sr), g2=2*std::sin(3.14159f*f2[vw]/sr);
                      a2+=g1*a1; a1+=g1*(in-a2-0.12f*a1); b2+=g2*b1; b1+=g2*(in-b2-0.1f*b1); raw=(a1+b1)*0.4f; } break;
            case 2: { ph2=frac(ph2+inc*(1.41f+mm*5.3f)); raw=(ph<0.5f?1.f:-1.f)*sn(ph2+sn(ph*0.5f)*mm); } break;
            case 3: { ph3+=hz*32/sr; if(ph3>65536) ph3-=65536; uint32_t x=(uint32_t)ph3+(uint32_t)(k*97);
                      uint32_t y=(x*(1+(x>>(5+(int)(mm*6))&7)))^(x>>(3+(int)(mm*4))); raw=((y&255)/127.5f-1)*0.7f; } break;
            case 4: { float q=std::floor(t*(2+mm*14)); float f=inc*std::pow(2.f,std::floor(hash(k*31+(long)q,4)*5*(0.3f+c))/3.f+mm);
                      ph2=frac(ph2+std::min(f*2,0.4f)); raw=mm>0.5f?(ph2<0.5f?0.6f:-0.6f):sn(ph2); } break;
            case 5: { float x=str[si], nx=str[(si+1)%slen]; str[si]=(x*(1-mm*0.5f)+nx*mm*0.5f)*0.996f-(mm>0.7f?x*x*x*0.05f:0.f); si=(si+1)%slen; raw=x; } break;
            case 6: { ph2=frac(ph2+(1+mm*14)/sr*(bpm/60)); raw=std::sin(sn(ph)*(1.5f+mm*7+3*sn(ph2))); } break;
            default:{ ph2+=inc*(1.3f+mm*4+(1-t)*5); if(ph<inc) ph2=0; raw=2*frac(ph2)-1; } break;
        }
        float coef=std::min(1.f,1.f/(sr*(0.0005f+p[rSmooth]*0.03f)));
        gain+=(target-gain)*coef;
        float x=raw*gain;
        ph3=pick(p[rEngine],8)==3?ph3:0;
        static_cast<void>(ph3);
        ks+=(30+p[rRing]*1800)/sr; ks=frac(ks);
        x*=1-p[rRing]+p[rRing]*sn(ks)*1.4f;
        if(++holdCount>=1+p[rDown]*p[rDown]*40){ holdCount=0; float q=std::pow(2.f,11-p[rCrush]*9); hold=std::round(x*q)/q; }
        x=hold;
        float fc=std::min(sr*0.16f,60*std::pow(200.f,p[rCut])*(1+c*(h2-0.3f)));
        float g=2*std::sin(3.14159f*fc/sr), q=1.6f-p[rReso]*1.5f;
        lp+=g*bp; bp+=g*(x-lp-q*bp); x=lp+bp*p[rReso]*0.5f;
        size_t n=comb.size(), d=(size_t)(sr*(0.0008f+0.008f*(0.5f+0.5f*h1)));
        float y=comb[(ci+n-d)%n]; comb[ci]=std::tanh(x+y*0.75f*p[rComb]); ci=(ci+1)%n; x+=y*p[rComb];
        smooth+=(x-smooth)*(1-p[rSmooth]*0.75f); x=std::tanh(smooth*1.3f);
        float w1=rev1[v1], w2=rev2[v2]; rev1[v1]=x+w2*0.6f; rev2[v2]=x*0.7f+w1*0.6f; v1=(v1+1)%rev1.size(); v2=(v2+1)%rev2.size();
        return std::tanh(x+(w1+w2)*0.45f*p[rSpace])*p[rVol];
    }
};

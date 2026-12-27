// Anginotron OUT: every instrument, both modes, both orders, block sizes; changes while playing; two threads
#include "mpc_plugin.h"
#include <dlfcn.h>
#include <time.h>
#include <unistd.h>
#include <cstdio>
#include <cstdlib>
#include <thread>
typedef AEffect*(*Main)(audioMasterCallback);
static thread_local VstTimeInfo ti; static bool play=true,rec=false,cnt=getenv("COUNT")!=0; static double ppq=0; static std::atomic<long> cb{0};
static VstIntPtr host(AEffect*,VstInt32 op,VstInt32,VstIntPtr,void*,float){if(op==audioMasterVersion)return 2400;if(op==0)cb++;if(op==audioMasterGetTime){ti.sampleRate=44100;ti.tempo=120;ti.ppqPos=ppq;ti.timeSigNumerator=ti.timeSigDenominator=4;ti.flags=kVstPpqPosValid|kVstTempoValid|kVstTimeSigValid|(play?kVstTransportPlaying:0)|(rec?kVstTransportRecording:0);return (VstIntPtr)&ti;}return 0;}
static Main MB,MO;static Main L(const char*p){void*h=dlopen(p,RTLD_NOW|RTLD_LOCAL);if(!h){puts(dlerror());exit(1);}return(Main)dlsym(h,"VSTPluginMain");}
static AEffect* mk(Main m,int N){AEffect*e=m(host);auto d=e->dispatcher;d(e,effOpen,0,0,0,0);d(e,effSetSampleRate,0,0,0,44100);d(e,effSetBlockSize,0,N,0,0);d(e,effMainsChanged,0,1,0,0);return e;}
static void rm(AEffect*e){e->dispatcher(e,effMainsChanged,0,0,0,0);e->dispatcher(e,effClose,0,0,0,0);}
static int idx(AEffect*e,const char*n){char b[256];for(int i=0;i<e->numParams;i++){b[0]=0;e->dispatcher(e,effGetParamName,i,0,b,0);if(!strcmp(b,n))return i;}printf("no %s\n",n);exit(1);}
static void S(AEffect*e,const char*n,float v){e->setParameter(e,idx(e,n),v);}
static std::string G(AEffect*e,const char*n){char s[256]="";e->dispatcher(e,effGetParamDisplay,idx(e,n),0,s,0);return s;}
static int fails=0;
#define CK(x) do{if(!(x)){fails++;printf("FAIL %d %s\n",__LINE__,#x);}}while(0)
struct B{AEffect*e;std::vector<float>l,r,il,ir;B(AEffect*a,int N):e(a),l(N),r(N),il(N),ir(N){}void go(int n){float*i[2]={il.data(),ir.data()},*o[2]={l.data(),r.data()};e->processReplacing(e,i,o,n);}
 void note(int k,int v){VstMidiEvent m{};m.type=1;m.byteSize=sizeof m;m.midiData[0]=(char)0x90;m.midiData[1]=k;m.midiData[2]=v;VstEvents ev{};ev.numEvents=1;ev.events[0]=(VstEvent*)&m;e->dispatcher(e,effProcessEvents,0,0,&ev,0);}};
static void band(B&b){S(b.e,"Humanize",0);S(b.e,"Volume",.55f);S(b.e,"Run",1/3.f);S(b.e,"Tri Plays",.4f);S(b.e,"Room",0);S(b.e,"Delay",0);}
static double rms(const std::vector<float>&x,size_t a=0){double s=0;for(size_t i=a;i<x.size();i++)s+=x[i]*x[i];return 10*log10(s/(x.size()-a)+1e-13);}
int main(int c,char**v){MB=L(v[1]);MO=L(v[2]);
 const char*nm[5]={"Lead","Guitars","Bass","Drums","Triangle"};
 for(int N:c>3?std::vector<int>{128}:getenv("BS")?std::vector<int>{atoi(getenv("BS"))}:std::vector<int>{32,96,192,256,512}){ int blocks=44100*6/N; std::vector<float> ref;
  for(int cs=-1;cs<20;cs++){int part=cs/4,copy=cs&1,first=(cs>>1)&1;B b(mk(MB,N),N);band(b);AEffect*o=0;std::vector<float>sum,pt;if(cs>=0){o=mk(MO,N);S(o,"Instrument",part/4.f);S(o,"Mode",copy);}B f(o,N);
   ppq=0;const int go=20,on=go+(int)(3.993/(N/22050.));float early=0;for(int i=0;i<blocks;i++){play=true;if(cnt){play=rec=i>=go;if(i<go)ppq=0;if(i==go)ppq=12.2042;if(i==on)ppq=0;}if(i%(blocks/6)==blocks/12&&!cnt){b.note(80,100);b.note(50,100);}if(o&&first)f.go(N);b.go(N);if(o&&!first)f.go(N);for(int k=0;k<N;k++){sum.push_back(b.l[k]+(o&&!copy?f.l[k]:0));if(cnt&&i<on)early=std::max(early,fabsf(sum.back())+(o?fabsf(f.l[k]):0));if(o)pt.push_back(f.l[k]);}ppq+=N/44100.*2;}
   if(cnt&&(early>1e-6f||rms(sum,sum.size()/2)<-50)){fails++;printf("FAIL count-in: early %g\n",early);}if(cs<0){ref=sum;}else{double er=0,en=0;for(size_t k=4*N;k+N<sum.size();k++){double z=sum[k+N]-ref[k];er+=z*z;en+=ref[k]*ref[k];}double q=10*log10(er/en+1e-14);if(q>-90||rms(pt)<(cnt&&part==0?-999:-75)){fails++;printf("FAIL block %d %s copy %d first %d residue %.1f part %.1f\n",N,nm[part],copy,first,q,rms(pt));}rm(o);}
   rm(b.e);} printf("block %d: 20 cases%s\n",N,cnt?" with a count-in":"");}
 if(cnt){printf("%d failures\n",fails);return fails;}
 { int N=128;B b(mk(MB,N),N),f(mk(MO,N),N);band(b);auto run=[&](int n,bool withB=true,bool withF=true){std::vector<float>x;for(int i=0;i<n;i++){if(withB)b.go(N);if(withF){f.go(N);x.insert(x.end(),f.l.begin(),f.l.begin()+N);}ppq+=N/22050.;}return x;};
  // own signal of the track passes untouched
  run(50);for(int k=0;k<N;k++){f.il[k]=.1f*sinf(k*.1f);f.ir[k]=-f.il[k];}S(b.e,"Run",0);S(b.e,"Drums",0);run(2500);f.go(N);double er=0;for(int k=0;k<N;k++)er+=fabs(f.l[k]-f.il[k])+fabs(f.r[k]-f.ir[k]);CK(er<1e-3);
  {float*io[2]={f.il.data(),f.ir.data()};auto w=f.il;f.e->processReplacing(f.e,io,io,N);double z=0;for(int k=0;k<N;k++)z+=fabs(f.il[k]-w[k]);CK(z<1e-3);} // same buffers in and out
  std::fill(f.il.begin(),f.il.end(),0);std::fill(f.ir.begin(),f.ir.end(),0);
  S(b.e,"Run",1/3.f);S(b.e,"Drums",.8f);auto x=run(700);CK(rms(x)>-40);usleep(250000);CK(G(f.e,"Lamp")=="Playing");
  S(f.e,"Level",0);x=run(700);CK(rms(x,44100)<-55);S(f.e,"Level",.8f);run(100);
  // track muted by the host: the part comes back to the main mix, and leaves again
  double solo=0;S(b.e,"Bass",0);S(b.e,"Guitars",0);S(b.e,"Lead",0);S(b.e,"Tri Level",0);run(300);auto mainRms=[&](int n,bool wf){std::vector<float>y;for(int i=0;i<n;i++){b.go(N);if(wf)f.go(N);y.insert(y.end(),b.l.begin(),b.l.begin()+N);ppq+=N/22050.;}return rms(y,y.size()/2);};
  CK(mainRms(700,true)<-70);CK(mainRms(700,false)>-45);CK(mainRms(700,true)<-70);
  // the band is removed: silence and lamp off; a new one connects by itself
  rm(b.e);x=run(400,false);CK(rms(x,256)<-100);usleep(250000);CK(G(f.e,"Lamp")=="No Anginotron");cb=0;run(400,false);usleep(300000);CK(cb==0);
  b.e=mk(MB,N);band(b);x=run(900);CK(rms(x,x.size()/2)>-40);
  // a second Anginotron leaves the first one's parts alone and keeps its own sound
  B b2(mk(MB,N),N);band(b2);std::vector<float>y;for(int i=0;i<900;i++){b.go(N);b2.go(N);f.go(N);for(int k=0;k<N;k++)y.push_back(b2.l[k]);ppq+=N/22050.;}{std::vector<float>q;for(int i=0;i<900;i++){b.go(N);f.go(N);for(int k=0;k<N;k++)q.push_back(b.l[k]+f.l[k]);ppq+=N/22050.;}printf("second band %.1f dB, first %.1f dB\n",rms(y,y.size()/2),rms(q,q.size()/2));CK(fabs(rms(y,y.size()/2)-rms(q,q.size()/2))<3);}rm(b2.e);
  // saved and loaded settings
  S(f.e,"Instrument",.5f);S(f.e,"Mode",1);S(f.e,"Level",.6f);void*ch;VstIntPtr z=f.e->dispatcher(f.e,effGetChunk,0,0,&ch,0);std::vector<char>st((char*)ch,(char*)ch+z);AEffect*g=mk(MO,N);g->dispatcher(g,effSetChunk,0,z,st.data(),0);CK(G(g,"Instrument")=="Bass"&&G(g,"Mode")=="Copy"&&G(g,"Level")==G(f.e,"Level"));rm(g);
  // everything at once: settings change on every block, order too
  bool bad=false;float pk=0;srand(4);for(int i=0;i<6000;i++){if(rand()%5==0)S(f.e,"Instrument",(rand()%5)/4.f);if(rand()%9==0)S(f.e,"Mode",rand()%2);if(rand()%2){f.go(N);b.go(N);}else{b.go(N);f.go(N);}for(int k=0;k<N;k++){if(!std::isfinite(f.l[k])||!std::isfinite(b.l[k]))bad=true;pk=std::max(pk,fabsf(f.l[k]));}ppq+=N/22050.;}CK(!bad);CK(pk<1.8f);
  // band and four outs on their own threads, as an MPC with several cores may do
  std::vector<AEffect*>o;for(int k=0;k<4;k++){o.push_back(mk(MO,N));S(o[k],"Instrument",k/4.f);S(o[k],"Mode",0);}
  std::atomic<int>gate{0},done{0};std::atomic<bool>nan{false};int R=3000;std::vector<std::thread>th;for(int k=0;k<4;k++)th.emplace_back([&,k]{B q(o[k],N);for(int i=1;i<=R;i++){while(gate<i)sched_yield();q.go(N);for(float s:q.l)if(!std::isfinite(s))nan=true;done++;}});
  for(int i=1;i<=R;i++){ppq+=N/22050.;gate=i;b.go(N);while(done<4*i)sched_yield();}for(auto&t:th)t.join();CK(!nan);for(auto e:o)rm(e);
  rm(b.e);rm(f.e); }
 printf("%d failures\n",fails);return fails!=0;}

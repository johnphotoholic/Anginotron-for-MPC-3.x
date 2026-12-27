// MPC's count-in, replayed: nothing may sound before the real start, and the first step sounds with it.
#define private public
#include "Anginotron.cpp"
#undef private
#include <cstdio>
static VstIntPtr H(AEffect*,VstInt32,VstInt32,VstIntPtr,void*,float){return 0;}
static int bad=0,runs=0;
struct R{ AEffect fx{}; Anginotron p; std::vector<float>L,R_; int bs; double bpm; int num=4,den=4; double ppq=0,bar=0; long long t=0; std::vector<long long> kicks; long long first=-1; int lk=1<<30; bool cyc=false; double ls=0,le=0; std::vector<mpc::MidiEvent> ev;
 R(int b,double bp):L(1024),R_(1024),bs(b),bpm(bp){p.effect_=&fx;p.host_=H;p.prepare(44100,1024);p.set(kHuman,0);p.set(kRoom,0);p.set(kDelay,0);p.set(kMeter,0);}
 double d(){return bs/44100.0*bpm/60;}
 void block(int mode){ // 0 stop 1 play 2 rec
  float*o[2]={L.data(),R_.data()};mpc::ProcessContext x;x.outputs=o;x.numOutputs=2;x.numFrames=bs;x.midi=ev.data();x.numMidiEvents=ev.size();auto&T=x.transport;T.valid=T.tempoValid=T.ppqValid=true;T.playing=mode>0;T.recording=mode==2;T.bpm=bpm;T.ppqPos=ppq;T.barStartPpq=bar;T.timeSigNumerator=num;T.timeSigDenominator=den;T.cycling=cyc;T.cycleStartPpq=ls;T.cycleEndPpq=le;
  p.process(x);ev.clear();
  for(int i=0;i<bs&&first<0;i++)if(std::fabs(L[i])>1e-5f)first=t+i;
  auto&v=p.kit_.v_[0]; if(v.on&&v.n<lk)kicks.push_back(t+bs-v.n); lk=v.on?v.n:1<<30; t+=bs;}
 double barLen(){return 4.0*num/den;}
 void stopped(double at){double s=ppq;(void)s;ppq=0;bar=std::floor(at/barLen())*barLen();for(int i=0;i<60;i++)block(0);}
 void run(double beats,int mode,bool barStill){double e=0;while(e<beats-1e-9){if(!barStill)bar=std::floor((ppq+1e-6)/barLen())*barLen();block(mode);ppq+=d();e+=d();if(cyc&&ppq>=le&&!barStill)ppq-=le-ls;}}
};
static void seq(Anginotron&p){p.set(kDSeq,1);p.set(kDLen,0);for(int s=0;s<16;s+=4)p.drumSteps_.put(0,s,2);}
// what: which count-in; at: where the song starts; expect: beats after Play at which the band comes in
static void test(const char*name,int bs,double bpm,int num,int den,bool gen,int set,int on,int what,double at,double cnt,double expect,int mode){
 R r(bs,bpm);r.num=num;r.den=den; if(gen){r.p.set(kRun,1);}else seq(r.p); r.p.set(kCountIn,set);r.p.set(kCountOn,on);
 if(what==7){r.cyc=true;r.ls=0;r.le=4;}
 r.stopped(at); long long t0=r.t; r.first=-1; r.kicks.clear(); double b=r.barLen()*cnt;
 switch(what){
  case 0: r.ppq=1.43; r.run(b,mode,true); break;                    // recording, as measured
  case 1: r.ppq=14.18; r.run(1.82,mode,true); r.ppq=.0041; r.run(b-1.82,mode,true); break;   // plain Play, as measured
  case 2: break;                                                    // no count-in
  case 3: r.ppq=at-b; r.run(b,mode,true); r.ppq=at; break;          // runs straight into the start / negative
  case 4: r.ppq=at; {double e=0;while(e<b){r.block(mode);e+=r.d();}} break;  // stands still
  case 5: r.ppq=0; r.run(b,mode,true); break;                       // from 0
  case 6: r.ppq=1.43; r.run(2,mode,true); r.stopped(at); t0=r.t; r.first=-1;r.kicks.clear(); r.ppq=1.43; r.run(b,mode,true); break; // stopped half-way, again
  case 7: break;
  case 8: r.ppq=12.2042; r.run(1.788*134/60,mode,true); break;
 }
 r.ppq=at; long long t1=r.t; r.run(6,mode,false); runs++;
 double q=60/bpm*44100; double want=t0+expect*q; if(what!=2&&what!=7)want=t1;   // the real start
 double e=(r.first-want)/44.1; bool ok=r.first>=0&&e>-bs/44.1&&e<bs/44.1+6;
 if(!gen&&(what!=2&&what!=7)){ // kicks on every quarter from the start, none twice
  int n=0;for(size_t i=0;i<r.kicks.size();i++){double w=t1+(std::ceil(at-1e-6)-at+(double)i)*q;if(std::fabs(r.kicks[i]-w)>bs+80){ok=false;}n++;} if(n<5)ok=false;}
 if(!ok){bad++;printf("FAIL %s bs %d bpm %g %d/%d gen %d set %d on %d at %g cnt %g: first %.1f ms off, %zu kicks\n",name,bs,bpm,num,den,gen,set,on,at,cnt,e,r.kicks.size());}
}
int main(int c,char**v){
 if(c>2)for(int bs:{atoi(v[1])})for(double bpm:{atof(v[2])})for(int g=0;g<2;g++){
  for(auto sig:{std::pair<int,int>{4,4},{3,4},{7,8}}){int n=sig.first,d=sig.second;double B=4.0*n/d;
   for(double at:{0.0,2*B}){ if(d==8&&at==2*B&&!g)continue;
    for(int set:{1,2})for(int c:{1,2}){
     test("record",bs,bpm,n,d,g,set,0,0,at,c,0,2); test("record from 0",bs,bpm,n,d,g,set,0,5,at==0?0:at,c,0,2);
     test("frozen",bs,bpm,n,d,g,set,0,4,at,c,0,2);
     if(at==0)test("negative",bs,bpm,n,d,g,set,0,3,at,c,0,2);
     test("stop, again",bs,bpm,n,d,g,set,0,6,at,c,0,2);}
    for(int c:{1,2})if(c*B>2.5)for(int set:{c})test("plain play",bs,bpm,n,d,g,set,1,1,at,c,0,1);
    if(at>0)test("straight in",bs,bpm,n,d,g,1,0,3,at,1,0,2);
    for(int set:{0,1,2})test("no count, play",bs,bpm,n,d,g,set,0,2,at,0,0,1);
    test("no count, record, off",bs,bpm,n,d,g,0,1,2,at,0,0,2);
    test("negative, off",bs,bpm,n,d,g,0,0,3,0,1,0,1);
   }
   test("no count, record, 1 bar set",bs,bpm,4,4,g,1,0,2,0,0,4,2);
   if(n==4){test("MPC XL log",bs,bpm,4,4,g,1,0,8,0,1,0,2);test("MPC XL log",bs,bpm,4,4,g,2,0,8,0,1,0,2);}
   test("loop, no count, record",bs,bpm,4,4,g,1,0,7,0,0,4,2);
  }}
 printf("%d count-ins, %d failures\n",runs,bad);
 if(c>2)return bad>0;
 {R r(128,120);seq(r.p);r.run(7.9,1,false);printf("%s inserted into a running song: %zu kicks (8)\n",r.kicks.size()==8?"ok":"FAIL",r.kicks.size());
  r.kicks.clear();r.run(8,2,false);printf("%s punch-in while playing: %zu kicks (8)\n",r.kicks.size()==8?"ok":"FAIL",r.kicks.size());}
 {R r(128,120);r.p.set(kDRec,1);r.p.set(kBRec,1);usleep(150000);r.p.set(kPads,0);r.stopped(0);r.ppq=1.43;r.run(2,2,true);r.ev={mpc::MidiEvent::noteOn(0,38,100,0)};r.run(1.93,2,true);
  r.ev={mpc::MidiEvent::noteOn(0,36,120,0),mpc::MidiEvent::noteOn(0,52,100,0)};r.run(.07,2,true);r.ppq=0;r.lk=0;int k0=r.kicks.size();r.run(.5,2,false);r.ev={mpc::MidiEvent::noteOff(0,52,0)};r.run(1,2,false);
  int hits=0,at=-1,pad=-1;for(int d=0;d<16;d++)for(int s=0;s<160;s++)if(r.p.drumSteps_.at(d,s)){hits++;at=s;pad=d;}int bl=r.p.bassSteps_.at(0).len;
  printf("%s early kick kept: %d hit(s), pad %d step %d; sounded again %d; bass on step 0 level %d len %d\n",hits==1&&at==0&&pad==0&&bl==2&&r.p.bassSteps_.at(0).level&&(int)r.kicks.size()==k0?"ok":"FAIL",hits,pad,at,(int)r.kicks.size()-k0,r.p.bassSteps_.at(0).level,bl);}
 {R r(128,120);r.p.set(kCountIn,2);r.p.set(kCountOn,1);for(int i=0;i<r.p.numPrograms();i++)r.p.setProgram(i);printf("%s presets leave the count-in alone\n",r.p.getInt(kCountIn)==2&&r.p.getInt(kCountOn)==1?"ok":"FAIL");
  auto s=r.p.internalSaveState();R u(128,120);u.p.internalLoadState(s.data(),s.size());printf("%s project keeps it\n",u.p.getInt(kCountIn)==2&&u.p.getInt(kCountOn)==1?"ok":"FAIL");}
 for(int m:{2,3}){R r(128,120);r.p.set(kRun,m);r.stopped(0);if(m==2)r.ev={mpc::MidiEvent::noteOn(0,70,100,0)};r.kicks.clear();r.ppq=1.43;r.run(4,2,true);printf("%s Start = %s goes on through a count-in\n",r.kicks.size()?"ok":"FAIL",kRunNames[m]);}
}

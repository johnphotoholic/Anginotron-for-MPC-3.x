// every control on its own, the Generate switch, copy and paste in every meter, notes, old projects
#define private public
#define protected public
#include "Anginotron.cpp"
#undef private
#undef protected
#include <cstdio>
#include <map>
static std::atomic<long> calls{0}; static VstIntPtr H(AEffect*,VstInt32 op,VstInt32,VstIntPtr,void*,float){if(op==0)calls++;return 0;}
static int fails=0;
#define CK(x) do{ if(!(x)){fails++;printf("FAIL %d %s\n",__LINE__,#x);} }while(0)
struct T{AEffect fx{};Anginotron p;std::vector<float>L,R;double ppq=0;float pk=0;bool bad=false;
 T():L(512),R(512){p.effect_=&fx;p.host_=H;p.prepare(44100,128);w();}
 static void w(int ms=100){usleep(ms*1000);}
 void block(bool play=false,std::vector<mpc::MidiEvent>e={}){float*o[2]={L.data(),R.data()};mpc::ProcessContext c;c.outputs=o;c.numOutputs=2;c.numFrames=128;c.midi=e.data();c.numMidiEvents=e.size();auto&t=c.transport;t.valid=t.tempoValid=t.ppqValid=true;t.playing=play;t.bpm=120;t.ppqPos=ppq;p.process(c);for(int i=0;i<128;i++){pk=std::max(pk,std::fabs(L[i]));if(!std::isfinite(L[i])||!std::isfinite(R[i]))bad=true;}if(play)ppq+=256/44100.0;}
 void run(double s,bool play){pk=0;for(int i=0;i<s*44100/128;i++)block(play);}
 void tap(int i){p.setNormalised(i,1);block();w(90);}
 std::vector<uint8_t> pat(){std::vector<uint8_t>v;p.saveExtraState(v);return v;} };
static bool own(int i){return i>=kDSeq&&i<kRelease;}
int main(){
 { // 1: no ordinary control touches a pattern, or any other control
  T t;auto&p=t.p;p.drumSteps_.put(0,3,2);BassNote n;n.level=2;n.q=5;p.bassSteps_.put(7,n);T::w();
  for(int i=0;i<kNumParams;i++){ if(own(i)||i==kDPaste||i==kBPaste||i==kDClip||i==kBClip||(i>=kShowGtr&&i<=kShowDrm))continue;
   auto a=t.pat();std::vector<float>b(kNumParams);for(int k=0;k<kNumParams;k++)b[k]=p.getInt(k);float was=p.getNormalised(i);
   for(float v:{1.f,0.f,.5f}){p.setNormalised(i,v);t.block();T::w(45);if(t.pat()!=a){printf("FAIL control %s changes a pattern\n",p.param(i).name.c_str());fails++;}
    for(int k=0;k<kNumParams;k++)if(k!=i&&p.getInt(k)!=(int)b[k]&&!(k>=kDCol0&&k<kRelease)&&!(k>=kShowGtr&&k<=kShowDrm)){ bool ok=(i==kRun&&(k==kGenerate||k==kStart))||(i==kGenerate&&k==kRun)||(i==kStart&&k==kRun)||(i==kMeter&&(k==kDPages||k==kBPages));if(!ok){printf("FAIL %s moves %s\n",p.param(i).name.c_str(),p.param(k).name.c_str());fails++;}}}
   p.setNormalised(i,was);T::w(45);p.set(kRun,0);T::w(45);} puts("1 controls done"); }
 { // 2: Generate
  T t;auto&p=t.p;CK(!p.getBool(kGenerate));t.run(2,true);CK(t.pk==0);p.setNormalised(kGenerate,1);CK(p.getInt(kRun)==1);T::w();CK(p.getBool(kGenerate));t.run(2,true);CK(t.pk>.1);
  T::w(200);p.setNormalised(kGenerate,0);T::w(200);p.setNormalised(kGenerate,1);T::w(60);p.setNormalised(kGenerate,0);T::w();CK(p.getInt(kRun)==1&&p.getBool(kGenerate)); // double press ignored
  T::w(200);p.setNormalised(kGenerate,0);T::w();CK(p.getInt(kRun)==0&&!p.getBool(kGenerate));t.run(6,false);t.run(1,true);CK(t.pk<1e-3);
  p.setNormalised(kStart,1);CK(p.getInt(kRun)==0);T::w(200);p.setNormalised(kGenerate,1);CK(p.getInt(kRun)==3);T::w(200);p.setNormalised(kStart,.5);CK(p.getInt(kRun)==2);
  p.setProgram(3);T::w();CK(p.getBool(kGenerate)&&p.getInt(kStart)==0&&p.getInt(kRun)==1);p.setProgram(0);T::w();CK(!p.getBool(kGenerate)&&p.getInt(kRun)==0);
  T::w(200);for(float v=0;v<=1.001;v+=.05){p.setNormalised(kGenerate,std::min(v,1.f));usleep(5000);}T::w();CK(p.getInt(kRun)!=0&&p.getBool(kGenerate)); // Q-Link turned slowly
  T::w(200);for(float v=1;v>=-.001;v-=.05){p.setNormalised(kGenerate,std::max(v,0.f));usleep(5000);}T::w();CK(p.getInt(kRun)==0&&!p.getBool(kGenerate));
  T::w(200);p.setNormalised(kGenerate,1);T::w();auto st=p.internalSaveState();T u;u.p.internalLoadState(st.data(),st.size());T::w();CK(u.p.getBool(kGenerate)&&u.p.getInt(kRun)==p.getInt(kRun)); puts("2 generate done"); }
 for(int m=0;m<kNumMeters;m++)for(int len:{2,5}){ // 3: copy and paste
  static T*tp=new T;T&t=*tp;auto&p=t.p;p.set(kMeter,m);p.set(kDLen,len);p.set(kBLen,len);p.drumSteps_.clear();p.bassSteps_.clear();SeqShape s(m,len);
  for(int k=0;k<s.steps;k++){p.drumSteps_.put(k%16,k,1+k%3);BassNote n;n.level=1+k%3;n.q=k%30;n.len=1+k%4;p.bassSteps_.put(k,n);}
  auto D=[&](int q,int k){return p.drumSteps_.at(q,k);}; std::vector<int>o,b;for(int q=0;q<16;q++)for(int k=0;k<160;k++)o.push_back(D(q,k));for(int k=0;k<160;k++)b.push_back(p.bassSteps_.note[k]);
  int from=0,to=s.pages-1,F=s.first(from)/s.bar*s.bar,G=s.first(to)/s.bar*s.bar;
  p.set(kDPage,from);p.set(kBPage,from);usleep(260000);t.tap(kDCopy);t.tap(kBCopy);{int c=0;for(int q=0;q<16;q++)for(int k=0;k<160;k++)CK(D(q,k)==o[c++]);} CK(p.getBool(kDClip)&&p.getBool(kBClip)&&!p.getInt(kDCopy));
  p.set(kDPage,to);p.set(kBPage,to);t.tap(kDPaste);t.tap(kBPaste);CK(!p.getInt(kDPaste)&&!p.getInt(kBPaste));
  for(int q=0;q<16;q++)for(int k=0;k<160;k++)CK(D(q,k)==((k>=G&&k<G+s.bar)?o[q*160+F+k-G]:o[q*160+k]));
  for(int k=0;k<160;k++)CK(p.bassSteps_.note[k]==(unsigned)((k>=G&&k<G+s.bar)?b[F+k-G]:b[k]));
  t.tap(kDUndo);t.tap(kBUndo);{int c=0;for(int q=0;q<16;q++)for(int k=0;k<160;k++)CK(D(q,k)==o[c++]);for(int k=0;k<160;k++)CK(p.bassSteps_.note[k]==(unsigned)b[k]);} }
 puts("3 copy and paste done");
 { T t;auto&p=t.p;p.drumSteps_.put(0,0,2);auto a=t.pat();t.tap(kDPaste);t.tap(kBPaste);CK(t.pat()==a);CK(!p.getBool(kDClip)); // nothing copied
   p.set(kMeter,5);t.tap(kDCopy);p.set(kMeter,1);p.set(kDPage,1);t.tap(kDPaste);CK(p.drumSteps_.at(0,10)==2); }
 { // 4: many bass and lead notes, long releases: always ends in silence, no stuck voice
  T t;auto&p=t.p;p.set(kRelease,5);p.set(kBassRelease,5);Xorshift32 r(3);for(int i=0;i<4000;i++){std::vector<mpc::MidiEvent>e;int n=52+r.next()%76;if(i<3500&&r.nextFloat()<.3)e.push_back(mpc::MidiEvent::noteOn(0,n,1+r.next()%127,0));if(r.nextFloat()<.4)e.push_back(mpc::MidiEvent::noteOff(0,52+r.next()%76,1));t.block(false,e);}
  for(int n=0;n<128;n++)t.block(false,{mpc::MidiEvent::noteOff(0,n,0)});CK(p.numKeys_==0);t.run(25,false);t.run(.2,false);CK(!t.bad);printf("4 left after 25 s: %.6f\n",t.pk);CK(t.pk<1e-3);
  t.block(false,{mpc::MidiEvent::noteOn(0,54,110,0)});t.run(.3,false);t.block(false,{mpc::MidiEvent::noteOff(0,54,0)});t.run(.2,false);t.block(false,{mpc::MidiEvent::noteOn(0,59,110,0)});int cut=0;for(auto&v:p.bass_)cut+=v.active&&v.cut;CK(cut==1); }
 { // 5: loading a project is not tapping: every value comes back as saved, whatever the order
  Xorshift32 r(11);for(int k=0;k<40;k++){T t;auto&p=t.p;p.drumSteps_.put(0,0,2);BassNote n;n.level=2;n.q=0;p.bassSteps_.put(0,n);T::w(60);
   for(int i:{(int)kRun,(int)kGenerate,(int)kStart,(int)kDSeq,(int)kBSeq,(int)kMeter,(int)kDLen,(int)kBLen})p.values_[i]->store(r.nextFloat());
   std::vector<int>v;for(int i=0;i<kNumParams;i++)v.push_back(p.getInt(i));auto a=t.pat();auto st=p.internalSaveState();
   T u;if(k&1){u.p.setNormalised(kGenerate,1);u.p.setNormalised(kDCell0+9,1);u.p.setNormalised(kDClear,1);}u.p.internalLoadState(st.data(),st.size());u.block();T::w(60);u.block();
   for(int i:{(int)kRun,(int)kDSeq,(int)kBSeq,(int)kMeter,(int)kDLen,(int)kBLen})if(u.p.getInt(i)!=v[i]){printf("FAIL load %s\n",p.param(i).name.c_str());fails++;}
   CK(u.pat()==a);CK(u.p.getBool(kGenerate)==(u.p.getInt(kRun)!=0));}
  puts("5 loading done"); }
 printf("%d failures\n",fails);return fails!=0;}

#define private public
#include "Anginotron.cpp"
#undef private
#include <cstdio>
#include <cassert>
static long calls=0; static VstIntPtr H(AEffect*,VstInt32 op,VstInt32,VstIntPtr,void*,float){ if(op==0)__atomic_fetch_add(&calls,1,__ATOMIC_RELAXED); return 0;}
struct T{ AEffect fx{}; Anginotron p; std::vector<float>L,R; double ppq=0; std::vector<long long> hits; float pk=0;
 T():L(512),R(512){p.effect_=&fx;p.host_=H;p.prepare(44100,128);}
 void block(bool play,std::vector<mpc::MidiEvent>e={},double loop=0){float*o[2]={L.data(),R.data()};mpc::ProcessContext c;c.outputs=o;c.numOutputs=2;c.numFrames=128;c.midi=e.data();c.numMidiEvents=e.size();auto&t=c.transport;t.valid=t.tempoValid=t.ppqValid=true;t.playing=play;t.bpm=120;t.ppqPos=ppq;if(loop>0){t.cycling=true;t.cycleEndPpq=loop;}p.process(c);for(int i=0;i<128;i++)pk=std::max(pk,std::fabs(L[i]));if(play){ppq+=128/44100.0*2;if(loop>0&&ppq>=loop)ppq-=loop;}}
 void run(double s,bool play=true){for(int i=0;i<s*44100/128;i++)block(play);} };
static void w(int ms=120){usleep(ms*1000);}
#define CK(x) printf("%s  %s\n",(x)?"ok  ":"FAIL",#x)
int cell(int r,int c){return r*16+c;}
int main(int argc,char**argv){
 T t; auto&p=t.p; w(); printf("callbacks at rest after start: %ld\n",calls);
 t.run(2); CK(t.pk==0);
 // tap: kick on 1, snare on 5 in the first bar
 p.setNormalised(kDCell0+cell(0,0),1); w(); CK(p.getBool(kDSeq)); CK(p.drumSteps_.at(0,0)==sNormal); CK(p.getInt(kDCell0)==cNormal);
 p.set(kDDraw,2); p.setNormalised(kDCell0+cell(1,4),1); w(); CK(p.getInt(kDCell0+cell(1,4))==cAccent);
 p.setNormalised(kDCell0+cell(1,15),1); w(); CK(p.getInt(kDCell0+cell(1,15))==0);   // 7/8 has 14 steps
 p.setNormalised(kDCell0+cell(1,4),0); w(20); p.setNormalised(kDCell0+cell(1,4),1); w(); // double press inside 120 ms: first wins
 CK(p.drumSteps_.at(1,4)==0); w(150); p.setNormalised(kDCell0+cell(1,4),1); w(); CK(p.drumSteps_.at(1,4)==sAccent);
 // copy bar 1 -> bar 2
 p.setNormalised(kDCopy,1); t.block(false); w(); CK(p.drumSteps_.at(0,14)==0&&p.getInt(kDCopy)==0); p.set(kDPage,1); p.setNormalised(kDPaste,1); t.block(false); w(); p.set(kDPage,0); w(); CK(p.drumSteps_.at(0,14)==sNormal);
 w(260);p.setNormalised(kDUndo,1); t.block(false); w(); CK(p.drumSteps_.at(0,14)==0); w(260); p.setNormalised(kDUndo,1); t.block(false); w(); CK(p.drumSteps_.at(0,14)==sNormal);
 // plays with Run = Off, following Play
 t.ppq=0;t.pk=0; int kicks=0; int last=-1; for(int i=0;i<7*44100/128*1;i++){ t.block(true); int n=p.kit_.v_[0].n; if(p.kit_.v_[0].on&&(n<=128)&&n!=last)kicks++; last=n; } printf("7 s at 120 = 56 steps = 4 bars of 7/8: kicks %d (4 expected), peak %.2f\n",kicks,t.pk);
 t.block(false);
 // meter
 int before=p.getInt(kDCol0+15); p.set(kMeter,0); w(); printf("cols 7/8 last %d, 4/4:",before); for(int c=0;c<16;c++)printf(" %d",p.getInt(kDCol0+c)); puts("");
 for(int m=0;m<kNumMeters;m++){printf("%-12s",kMeters[m].name);for(int l=0;l<7;l++){SeqShape s(m,l);printf(" %3d/%-2d",s.steps,s.pages);int n=0;for(int q=0;q<s.pages;q++){assert(s.first(q)==n);n+=s.count(q);}assert(n==s.steps&&n<=160&&s.pages<=10);}puts("");}
 // bass
 p.set(kMeter,3); w(); printf("rows:"); for(int r=0;r<8;r++){std::string o;p.formatValue(kBRow0+r,p.get(kBRow0+r),o);printf(" %s",o.c_str());}puts("");
 p.set(kBNote,3); p.setNormalised(kBCell0+cell(5,0),1); w(); CK(p.getBool(kBSeq)); printf("row 5 cells:");for(int c=0;c<8;c++)printf(" %d",p.getInt(kBCell0+cell(5,c)));puts("");
 p.setNormalised(kBCell0+cell(2,2),1); w(); printf("cut by next:");for(int c=0;c<8;c++)printf(" %d",p.getInt(kBCell0+cell(5,c)));puts("");
 p.setNormalised(kBUp,1); t.block(false); w(); printf("up: low %d first %d\n",p.getInt(kBLow),p.getInt(kBCell0+cell(5,0)));p.setNormalised(kBDown,1);t.block(false);w();
 // save / load
 std::vector<uint8_t> st=p.internalSaveState(); T u; u.p.internalLoadState(st.data(),st.size()); w(); bool same=true;for(int i=0;i<kNumParams;i++)if(u.p.getInt(i)!=p.getInt(i)&&i!=kDClip&&i!=kBClip){same=false;puts(p.param(i).name.c_str());} CK(same); CK(u.p.drumSteps_.at(1,4)==sAccent); CK(u.p.bassSteps_.at(2).q==p.bassSteps_.at(2).q&&u.p.bassSteps_.at(2).level);
 // program change leaves the patterns
 p.setProgram(3); w(); CK(p.drumSteps_.at(1,4)==sAccent);
 // record
 {T q; auto&s=q.p; s.set(kDRec,1); s.set(kBRec,1); w(); CK(s.getBool(kDSeq)&&s.getBool(kBSeq)); q.ppq=0;
  for(int i=0;i<44100*3.5/128;i++){double st=q.ppq*4; std::vector<mpc::MidiEvent>e; static int k=0; if(k==0&&st>3.7){e.push_back(mpc::MidiEvent::noteOn(0,37,120,0));k++;} if(k==1&&st>8.2){e.push_back(mpc::MidiEvent::noteOn(0,57,90,0));k++;} if(k==2&&st>12.1){e.push_back(mpc::MidiEvent::noteOff(0,57,0));k++;} q.block(true,e);} w();
  printf("rec: snare step 4 level %d; bass step 8 q %d len %d level %d\n",s.drumSteps_.at(1,4),s.bassSteps_.at(8).q,s.bassSteps_.at(8).len,s.bassSteps_.at(8).level); }
 // from riff
 {T q;auto&s=q.p; q.block(false); s.setNormalised(kDRiff,1);s.set(kBRiff,1);q.block(false);w();int n=0;for(int d=0;d<16;d++)for(int k=0;k<160;k++)n+=!!s.drumSteps_.at(d,k); printf("from riff: %d hits, len %d, seq %d %d\n",n,s.getInt(kDLen),s.getBool(kDSeq),s.getBool(kBSeq));
  if(argc>1){FILE*f=fopen(argv[1],"w");for(int i=kDSeq;i<kNumParams;i++){fprintf(f,"%s=%g\n",s.param(i).name.c_str(),s.param(i).choices.empty()?(double)s.getNormalised(i):(double)s.getNormalised(i));}fclose(f);} }
 // fuzz taps, MIDI and settings from two threads
 {T q;auto&s=q.p; std::atomic<bool> go{true}; pthread_t th; struct A{T*q;std::atomic<bool>*g;}a{&q,&go}; pthread_create(&th,0,[](void*v)->void*{A&a=*(A*)v;Xorshift32 r(9);while(*a.g){int i=kDSeq+r.next()%(kNumParams-kDSeq);a.q->p.setNormalised(i,r.nextFloat()<.5?0:1);if(r.nextFloat()<.02)a.q->p.set(kMeter,r.next()%13);if(r.nextFloat()<.02)a.q->p.set(kScale,r.next()%9);if(r.nextFloat()<.01){auto s=a.q->p.internalSaveState();a.q->p.internalLoadState(s.data(),s.size());}usleep(200);}return 0;},&a);
  Xorshift32 r(5);bool bad=false; for(int i=0;i<6000;i++){std::vector<mpc::MidiEvent>e;if(r.nextFloat()<.2)e.push_back(mpc::MidiEvent::noteOn(0,30+r.next()%70,1+r.next()%127,r.next()%128));if(r.nextFloat()<.2)e.push_back(mpc::MidiEvent::noteOff(0,30+r.next()%70,5));q.block(i%500>20,e,i%1500<700?7:0);for(float x:q.L)if(!std::isfinite(x))bad=true;} go=false;pthread_join(th,0);w(300);long c0=calls;w(300);printf("fuzz finite %d peak %.2f, callbacks when quiet %ld\n",!bad,q.pk,calls-c0);}
}

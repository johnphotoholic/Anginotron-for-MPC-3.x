#define private public
#include "Anginotron.cpp"
#undef private
#include <cstdio>
static VstIntPtr H(AEffect*,VstInt32,VstInt32,VstIntPtr,void*,float){return 0;}
int main(){ // 24 bars 7/8 looped twice; drum steps + bass steps; the lead is "recorded in the MPC"
 for(int bs:{128,512,37}){ static AEffect fx; Anginotron p;p.effect_=&fx;p.host_=H;p.prepare(44100,512);p.set(kHuman,0);usleep(100000);
 p.setNormalised(kDCell0,1);usleep(150000);p.setNormalised(kDCell0+16+4,1);usleep(150000);p.setNormalised(kBCell0+7*16,1);usleep(150000);
 std::vector<float>L(512),R(512);double ppq=0,len=24*3.5;double done=0;int k=0,s=0,b=0,lk=99999999,ls=lk;double worst=0;int last=0;
 long long smp=0;std::vector<double> at; bool on=false;double prev=0;
 while(done<2*len-1e-6){float*o[2]={L.data(),R.data()};std::vector<mpc::MidiEvent>e;static int c=0;if(c++%200==0)e.push_back(mpc::MidiEvent::noteOn(0,78,90,3));mpc::ProcessContext x;x.outputs=o;x.numOutputs=2;x.numFrames=bs;x.midi=e.data();x.numMidiEvents=e.size();auto&t=x.transport;t.valid=t.tempoValid=t.ppqValid=true;t.playing=true;t.bpm=137;t.ppqPos=ppq;t.cycling=true;t.cycleEndPpq=len;
  p.process(x);int n=p.kit_.v_[0].n;if(p.kit_.v_[0].on&&n<lk)k++;lk=p.kit_.v_[0].on?n:99999999;n=p.kit_.v_[1].n;if(p.kit_.v_[1].on&&n<ls)s++;ls=p.kit_.v_[1].on?n:99999999;
  double d=bs/44100.0*137/60;ppq+=d;if(ppq>=len)ppq-=len;done+=d;}
 printf("block %d: 48 bars, kicks %d snares %d (2-bar pattern: 24 each)\n",bs,k,s);}
}

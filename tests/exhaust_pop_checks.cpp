// The exhaust's pops: their ADPCM through the mixer, and when they come. argv[1] = optional folder for a WAV.
#include "game/audio/computed_engine.h"
#include "game/audio/exhaust_pops.h"
#include "game/audio/mixer.h"
#include "game/audio/turbo_sounds.h"
#include "game/sim/drivetrain.h"
#include <map>
#include <algorithm>
#include <cstring>
#include <cmath>
#include <cstdio>
#include <fstream>
#include <iostream>
using namespace gt2;
using namespace gt2::audio;
static void Check(bool ok,const std::string& w){if(!ok)throw std::runtime_error(w);}
int main(int argc,char** argv){try{
    std::vector<float> all;
    for(int k=0;k<kPopShots;k++){const auto wave=PopWave(k);const auto data=PopData(k);Check(data.size()%16==0&&data.size()<8192&&data[data.size()-15]==1,"blocks");
        Mixer m;Check(m.Upload(0x1000,data),"upload");const auto s=PopSample(0x1000);VoiceRequest q;q.volumeLeft=q.volumeRight=0x3FFF;q.pitch=0xB50;q.address=s.address;q.adsr1=s.adsr1;q.adsr2=s.adsr2;m.Play(nullptr,q);
        std::vector<float> out(44100*2,0.f);m.Mix(out.data(),44100);double peak=0,late=0,at=0,error=0,power=0;
        for(size_t i=0;i<44100;i++){const double v=std::abs(out[i*2]);if(v>peak)peak=v,at=double(i)/44100;if(i>size_t(wave.size()*1.42)+400)late=std::max(late,v);}
        double best=1e9;for(int shift=0;shift<=12;shift++){error=power=0;for(size_t i=0;i+16<wave.size()*1.414;i++){const double at=i*0xB50/4096.;const size_t n=size_t(at);const double want=wave[n]+(wave[n+1]-wave[n])*(at-n),got=out[(i+size_t(shift))*2]*32768;error+=(want-got)*(want-got);power+=want*want;}best=std::min(best,error/power);}
        double centre=0,weight=0;for(size_t i=1;i<wave.size();i++){const double d=wave[i]-wave[i-1];centre+=d*d,weight+=double(wave[i])*wave[i];}
        std::printf("sample %d: %zu bytes, %.0f ms, peak %.2f at %.0f ms, coding error %.4f, mean pitch %.0f Hz\n",k,data.size(),wave.size()/31.183,peak,at*1000,best,std::sqrt(centre/weight)*31183/6.2832);
        Check(peak>.2&&(at<.06||k>=kExhaustShots)&&late<.001,"the voice");Check(best<.02,"coding");all.insert(all.end(),out.begin(),out.end());}
    if(argc>1){std::ofstream f(std::string(argv[1])+"/pops.f32",std::ios::binary);f.write(reinterpret_cast<const char*>(all.data()),std::streamsize(all.size()*4));}
    auto run=[](int flags,bool limiter){ExhaustPops p;int lift=0,cut=0,shift=0,idle=0;for(int i=0;i<30;i++)if(p.Step({uint8_t(flags),6500,0x1000,limiter&&i%6<2,i==20}).sample>=0)(i>=20&&!limiter?shift:cut)++;
        for(int i=0;i<150;i++)if(p.Step({uint8_t(flags),6500-i*30,0,false,false}).sample>=0)lift++;for(int i=0;i<90;i++)if(p.Step({uint8_t(flags),900,0,false,false}).sample>=0)idle++;return std::array<int,4>{lift,cut,shift,idle};};
    const char* names[]={"off","light","strong","hard cut","light ALS","rally ALS"};const int flags[]={0,1<<1,2<<1,1,1<<3,2<<3};std::array<int,4> r[6];
    for(int i=0;i<6;i++){r[i]=run(flags[i],i==3);std::printf("%-10s lift %d, cuts %d, shift %d, idle %d\n",names[i],r[i][0],r[i][1],r[i][2],r[i][3]);Check(r[i][3]==0,"pops at idle");}
    Check(r[0]==std::array<int,4>{}&&run(0,true)==std::array<int,4>{},"a factory car pops");
    Check(r[1][0]>=2&&r[2][0]>r[1][0]&&r[1][2]==1&&r[3][1]>=3&&r[3][1]<=9&&r[5][0]>r[4][0]&&r[4][0]>r[1][0],"how many");
    for(int f=0;f<6;f++){ExhaustPops p;for(int i=0;i<400;i++){const Pop q=p.Step({uint8_t(flags[f]),6000,i%80<20?0x1000:0,f==3&&i%7<3,i%80==10});if(q.sample>=0)Check(q.sample<kPopShots&&(q.sample>=kExhaustShots)==(f>=4),"antilag and pops have their own recordings");}}
    // A diesel's: thumps of its own, lower than the petrol shots, and they come at its lower revs.
    const auto pitch=[](const std::vector<int16_t>& w){double d=0,e=0;for(size_t i=1;i<w.size();i++){const double x=w[i]-w[i-1];d+=x*x,e+=double(w[i])*w[i];}return std::sqrt(d/e)*31183/6.2832;};
    double petrol=0,diesel=0;for(int k=0;k<kExhaustShots;k++)petrol+=pitch(PopWave(k))/kExhaustShots;for(int k=0;k<kDieselShots;k++){const auto w=PopWave(k,true);diesel+=pitch(w)/kDieselShots;std::printf("diesel shot %d: %.0f ms, mean pitch %.0f Hz\n",k,w.size()/31.183,pitch(w));Check(w.size()>1500&&w.size()<7000&&std::abs(w.back())<300&&PopData(k,true).size()%16==0,"a diesel's shot");}
    Check(diesel<petrol*.8,"a diesel's shots are not duller");
    // The turbo off the throttle: every sound ends on its own, and each car gets the one for its turbo.
    for(int k=0;k<kTurboSounds;k++){const auto data=TurboData(k);Check(data.size()%16==0&&data[data.size()-15]==1,"turbo blocks");Mixer m;Check(m.Upload(0x1000,data),"turbo upload");const auto s=PopSample(0x1000);VoiceRequest q;q.volumeLeft=q.volumeRight=0x3FFF;q.pitch=0xB50;q.address=s.address;q.adsr1=s.adsr1;q.adsr2=s.adsr2;m.Play(nullptr,q);
        std::vector<float> out(88200*2,0.f);m.Mix(out.data(),88200);double peak=0;for(const float v:out)peak=std::max(peak,double(std::abs(v)));std::printf("turbo %d: %zu bytes, peak %.2f\n",k,data.size(),peak);Check(peak>.2&&m.ActiveVoices()==0,"the turbo's voice");}
    {dyno::Parts p;dyno::Map m;Check(TurboFitOf(p,m).sound<0,"no turbo");p.factoryTurbo=true,p.boostCap10=7;Check(TurboFitOf(p,m).sound==kValveStock&&TurboFitOf(p,m).bar==.7,"factory turbo");p.antilagStage=0;Check(TurboFitOf(p,m).sound==kValveRacingCar,"racing car");p.antilagStage=3;
     for(int s=1;s<=4;s++){p.turboStage=s;Check(TurboFitOf(p,m).sound==kValveStock+s,"by stage");}p.diesel=true;Check(TurboFitOf(p,m).sound==kSurgeBig,"a big diesel turbo");p.turboStage=2;Check(TurboFitOf(p,m).sound==kSurgeMedium,"a medium one");p.turboStage=0;Check(TurboFitOf(p,m).sound==kSurgeSmall,"a factory one");
     m.boost10={5,9,12,14,13};const auto fit=TurboFitOf(p,m);Check(fit.bar==1.4&&TurboShotOf(fit,1).volume>TurboShotOf(fit,.5).volume&&TurboShotOf(fit,.05).volume==0&&TurboShotOf(TurboFit{},1).volume==0&&TurboShotOf(fit,1).volume<=0x4000,"by pressure");}
    if(argc>1)for(int k=0;k<kDieselShots;k++){const auto w=PopWave(k,true);std::ofstream f(std::string(argv[1])+"/diesel-"+std::to_string(k)+".s16",std::ios::binary);f.write(reinterpret_cast<const char*>(w.data()),std::streamsize(w.size()*2));}
    {int count[3][2]{};for(int level=0;level<3;level++)for(int d=0;d<2;d++){ExhaustPops p;for(int i=0;i<600;i++){PopInputs in{uint8_t(level<<1),i%120<30?3800:3800-(i%120-30)*25,i%120<30?0x1000:0,false,i%120==15};in.diesel=d;const Pop q=p.Step(in);if(q.sample>=0){count[level][d]++;Check(q.sample<kExhaustShots,"an antilag shot");}}}
     std::printf("from 3800 rpm: light %d, strong %d; a diesel light %d, strong %d\n",count[1][0],count[2][0],count[1][1],count[2][1]);Check(count[0][1]==0&&count[1][1]>=5&&count[2][1]>count[1][1]&&count[1][1]>count[1][0],"a diesel's pops");}
    { // the overrun in degrees: 10 and 25 are the old light and strong, more is more of everything; a diesel's five levels of post-injection lie on the same line
        double last=0;int bangs=0;
        for(int degrees=0;degrees<=dyno::kMostOverrun;degrees+=dyno::kOverrunStep){
            ExhaustPops p,old;double loud=0;int n=0,big=0;const int pops=dyno::PopsOf(degrees);
            for(int i=0;i<6000;i++){PopInputs in{uint8_t(pops<<1),i%150<40?6000:6000-(i%150-40)*40,i%150<40?0x1000:0,false,i%150==20};PopInputs as=in;in.overrun=degrees;const Pop q=p.Step(in),o=old.Step(as);
                if(degrees==10||degrees==25)Check(q.sample==o.sample&&q.volume==o.volume&&q.kind==o.kind,"the old settings sound as they did");
                if(q.sample>=0)n++,loud+=double(q.volume)*q.volume,big+=q.kind==2,Check(q.volume<=0x4000&&q.sample<kExhaustShots,"a shot's size");}
            std::printf("overrun %d: %d shots, %d bangs, loudness %.0f\n",degrees,n,big,std::sqrt(loud/6000));Check(degrees?loud>last*1.1:!n,"more degrees are not louder");Check(big>=bangs,"fewer bangs");last=loud,bangs=big;}
        double before=0;for(int level=0;level<=5;level++){const int degrees=dyno::kPostInjection[size_t(level)],pops=dyno::PopsOf(degrees);Check(dyno::PostLevel(degrees)==level&&dyno::OverrunStep(degrees,1,true)==dyno::kPostInjection[size_t(std::min(level+1,5))],"the levels");ExhaustPops p,old;double loud=0;
            for(int i=0;i<6000;i++){PopInputs in{uint8_t(pops<<1),i%150<40?3800:3800-(i%150-40)*25,i%150<40?0x1000:0,false,i%150==20};in.diesel=true;PopInputs as=in;in.overrun=degrees;const Pop q=p.Step(in),o=old.Step(as);if(level==2||level==4)Check(q.sample==o.sample&&q.volume==o.volume,"a diesel's old settings sound as they did");if(q.sample>=0)loud+=double(q.volume)*q.volume;}
            std::printf("post-injection %d: loudness %.0f\n",level,std::sqrt(loud/6000));Check(level?loud>before*1.1:loud==0,"more late fuel is not louder");before=loud;}}
    // One turbo sound at a time, and a diesel's shots wait until it is over.
    {TurboTurn t;Check(t.Free()&&!t.Heard(),"a quiet turbo");t.Start(TurboSteps(kSurgeBig));Check(TurboSteps(kSurgeBig)>40&&TurboSteps(kSurgeBig)<60&&!t.Free()&&t.Heard(),"its length");for(int i=0;i<29;i++)t.Step();Check(!t.Free(),"no second one on top");t.Step();Check(t.Free()&&t.Heard(),"the end may be cut into");for(int i=0;i<30;i++)t.Step();Check(!t.Heard(),"over");}
    {ExhaustPops p;PopInputs in;in.flags=2<<sim::kEcuPopsShift;in.rpm=4200;in.diesel=true;in.throttle=0x1000;p.Step(in);in.throttle=0;in.surging=true;int during=0,after=0;for(int i=0;i<40;i++)during+=p.Step(in).sample>=0;in.surging=false;for(int i=0;i<50;i++)after+=p.Step(in).sample>=0;Check(during==0&&after>2,"the shots after the turbo");
     in.surging=true,in.flags|=sim::kEcuHardCut,in.throttle=0x1000,in.cutting=true;Check(p.Step(in).sample>=0,"the limiter does not wait");}
    // Carburettors pop by themselves, without a flag of an ECU: how often and how loud is the kit's, the exhaust's and the jets'.
    {ExhaustPops p;std::map<int,int> gaps;int n=0,last=0;for(int i=0;i<3000;i++)if(p.Step({uint8_t(sim::kEcuHardCut|2<<sim::kEcuPopsShift),7400,0x1000,i%6<3,false}).sample>=0){if(n++)gaps[i-last]++;last=i;}
     int most=0;for(const auto& [gap,count]:gaps)most=std::max(most,count);std::printf("on the limiter: %d shots in 100 s, %zu different gaps, the commonest %d times\n",n,gaps.size(),most);Check(n>200&&gaps.size()>=6&&most*2<n,"a drum on the limiter");}
    {dyno::Parts small;small.carburettor=small.original=small.computer=true;auto big=small;big.cams=true;const auto set=[](const dyno::Parts& p,int main,int turn){auto m=dyno::BaseMap(p,5);m.mainJet=main,m.distributor=turn;dyno::SetJets(m,p);return m;};
     const auto strength=[&](const dyno::Parts& p,int kit,int exhaust,int redLine,const dyno::Map& m,bool injected=false){return CarburettorPopsOf(CarburettorFitOf(p,injected,false,kit,exhaust,redLine),p,m);};
     const auto fiat=strength(small,0,0,4800,dyno::BaseMap(small,5)),twin=strength(small,0,0,7800,dyno::BaseMap(small,5)),weber=strength(big,2,1,7800,dyno::BaseMap(big,5)),race=strength(big,3,3,8500,dyno::BaseMap(big,5));
     std::printf("carburettors: small %d, one a cylinder %d, big ones %d, with race cams and exhaust %d\n",fiat.strength,twin.strength,weber.strength,race.strength);
     Check(fiat.strength>0&&fiat.strength<=8&&twin.strength>2*fiat.strength&&weber.strength>twin.strength&&race.strength>weber.strength,"by the parts");
     const auto clean=strength(big,2,1,7800,dyno::BestCleanMap(big,5)),rich=strength(big,2,1,7800,set(big,8,-2)),lean=strength(big,2,1,7800,set(big,-6,0)),late=strength(big,2,1,7800,set(big,2,-10));
     std::printf("the jets: tuned %d, rich %d, lean %d (%d), late spark %d\n",clean.strength,rich.strength,lean.strength,int(lean.lean),late.strength);Check(rich.strength>clean.strength&&lean.strength>clean.strength&&lean.lean&&!rich.lean&&!clean.lean&&late.strength>weber.strength,"by the jets");
     dyno::Parts ecu=big;ecu.carburettor=false;Check(!strength(ecu,3,3,8000,{}).strength&&!strength(small,0,3,6500,dyno::BaseMap(small,5),true).strength,"an injected engine");dyno::Parts golf=big;golf.original=false;Check(strength(golf,1,0,7000,dyno::BaseMap(golf,5),true).strength>0&&!strength([&]{auto p=golf;p.cams=false;return p;}(),0,0,6700,{},true).strength,"the Golf's Webers");
     struct Count{double lifts=0,full=0,slow=0,coughs=0,bangs=0,mutters=0;};
     const auto drive=[&](const CarburettorPops& c){Count n;ExhaustPops p;constexpr int kLaps=300;for(int l=0;l<kLaps;l++){for(int i=0;i<60;i++){const Pop q=p.Step({0,c.limit*9/10,0x1000,false,false,false,false,c});if(q.sample>=0&&i)n.full++;}
         for(int i=0;i<90;i++){const Pop q=p.Step({0,c.limit*(90-i/2)/100,0,false,false,false,false,c});if(q.sample<0)continue;n.lifts++;Check(q.fuel&&q.sample<=computed::kMutters+computed::kThuds&&q.volume>0&&q.volume<=0x4000&&q.fire==(q.sample==computed::kMutters+computed::kThuds),"its shot");n.bangs+=q.fire,n.mutters+=q.sample<computed::kMutters;}
         for(int i=0;i<60;i++)n.slow+=p.Step({0,c.limit/6,0,false,false,false,false,c}).sample>=0;for(int i=0;i<40;i++){const Pop q=p.Step({0,c.limit*3/10,0x1000,false,false,false,false,c});if(q.sample>computed::kMutters+computed::kThuds){n.coughs++;Check(!q.fire,"fire from a cough");}}}
         n.lifts/=kLaps,n.bangs/=kLaps,n.mutters/=kLaps,n.coughs/=kLaps;return n;};
     for(const auto& [name,c]:{std::pair{"small",fiat},{"one a cylinder",twin},{"big, tuned",clean},{"big",weber},{"big, rich",rich},{"big, lean",lean},{"race",race}}){const auto n=drive(c);std::printf("%-15s %2d: %.2f a lift (3 s), %.2f of them mutter, %.2f bang; coughs %.2f a time\n",name,c.strength,n.lifts,n.mutters,n.bangs,n.coughs);Check(n.full==0&&n.slow==0&&n.lifts>0&&n.bangs<.5&&n.mutters>n.lifts*.6,std::string(name)+": when they come");}
     Check(drive(fiat).lifts<1&&drive(race).lifts>drive(clean).lifts&&drive(rich).lifts>drive(clean).lifts&&drive(lean).coughs>2*drive(clean).coughs&&drive(clean).coughs>drive(fiat).coughs&&drive(clean).coughs<.4,"how many");
     {const auto shots=computed::FuelShots(computed::FourInLine());Check(int(shots.size())==computed::kFuelShots,"all the shots");size_t bytes=0;for(const auto& x:shots){const auto d=FuelShotData(x);bytes+=d.size();Check(d.size()%16==0&&d[d.size()-15]==1&&std::all_of(x.begin(),x.end(),[](float v){return std::isfinite(v)&&std::abs(v)<=1;})&&std::abs(x.back())<.01,"a shot");}std::printf("%zu shots, %zu bytes\n",shots.size(),bytes);Check(bytes<90000,"too big for the sound memory");}
     PopInputs quick;quick.flags=2<<1,quick.rpm=6000,quick.throttle=0x1000;ExhaustPops a,b;for(int i=0;i<200;i++){quick.throttle=i%60<20?0x1000:0;const Pop x=a.Step(quick);PopInputs same=quick;same.carburettors={};const Pop y=b.Step(same);Check(x.sample==y.sample&&x.volume==y.volume,"an ECU's pops");}}
    // The simulation: the turbo off the throttle, engine braking, and the two rev limiters.
    int kept[3],lag[3],brake[3];
    for(int a=0;a<3;a++){sim::CarBody b;std::memset(static_cast<void*>(&b),0,sizeof b);b.ecuFlags=uint8_t(a<<3);b.boostCap=0x1600;b.turboBoost[0]=0x1600;b.turboSpoolRpm[0]=4300;b.turboCoefficient[0]=(0x1600<<12)/(4300*4300>>12);b.turboSpoolRate[0]=0x1800;b.revLimitRpm=7300;b.engineTorque=2000;b.engineBrakeTorque=300;
        const int32_t dt=0x10000/60;auto run=[&](int throttle,int frames){int32_t q=0;for(int i=0;i<frames;i++)q=sim::EngineTorqueStep(b,throttle,dt);return q;};
        b.engineRpm=5500;run(0x1000,300);const int full=int16_t(b.turboSpool[0]);b.engineRpm=5000;brake[a]=run(0,60);kept[a]=100*int16_t(b.turboSpool[0])/full;lag[a]=0;while(int16_t(b.turboSpool[0])<full*8/10&&lag[a]<600)run(0x1000,1),lag[a]++;
        std::printf("antilag %d: spool after 1 s off the throttle %d %%, back at 80 %% after %d ms, braking %d\n",a,kept[a],lag[a]*1000/60,brake[a]);}
    Check(kept[0]<kept[1]&&kept[1]<kept[2]&&lag[0]>lag[1]&&lag[1]>lag[2]&&brake[0]==-300&&brake[1]>brake[0]&&brake[2]>brake[1]&&brake[2]<0,"antilag");
    for(int hard=0;hard<2;hard++){sim::CarBody b;std::memset(static_cast<void*>(&b),0,sizeof b);b.ecuFlags=uint8_t(hard);b.revLimitRpm=7300;b.engineTorque=2000;b.engineBrakeTorque=300;b.engineRpm=7300;Check(sim::EngineTorqueStep(b,0x1000,1092)<0,"cut");b.engineRpm=7100;const bool on=sim::EngineTorqueStep(b,0x1000,1092)>0;Check(on==(hard==1),"the hard cut comes back at 150 rpm");b.engineRpm=6799;Check(sim::EngineTorqueStep(b,0x1000,1092)>0,"the soft one at 500");}
    std::cout<<"exhaust pop checks passed\n";return 0;
}catch(const std::exception& e){std::cerr<<"FAIL "<<e.what()<<"\n";return 1;}}

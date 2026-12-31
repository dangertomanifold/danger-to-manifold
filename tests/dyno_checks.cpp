// The dyno model on the 330Ci tables: argv[1] = the pack's assets folder.
#include <string>
#include <sstream>
#include "gt2formats/car_wear.h"
#include "game/career/garage.h"
#include "gt2formats/car_info.h"
#include "gt2formats/dyno_tune.h"
#include "game/sim/car_body.h"
#include <chrono>
#include <cstdio>
#include <fstream>
#include <iostream>
#include <iterator>
using namespace gt2;
using namespace gt2::career;
static void Check(bool ok,const std::string& w){if(!ok)throw std::runtime_error(w);}
int main(int argc,char** argv){try{
    Check(argc>1,"assets folder");std::ifstream f(std::string(argv[1])+"/carparam/usa_gtmode_data.dat.gz",std::ios::binary);
    CarParamTables t(std::vector<uint8_t>{std::istreambuf_iterator<char>(f),{}});
    const auto car=PackCarId("zbc3n");Check(dyno::Tunable(car)&&!dyno::Tunable(PackCarId("gbc8n"))&&!dyno::Tunable(PackCarId("z0001")),"which cars are tunable");
    auto row=[&](int kind){return uint16_t(PartRow(t,kind,car));};
    auto ps=[&](CarConfig c,int* nm=nullptr){sim::CarParams r{};BuildMenuRecord(t,c,r);uint8_t o[0x200]{};CarPowerFigures(r,o);if(nm)*nm=int((o[4]|o[5]<<8)*.980665);return o[0]|o[1]<<8;};
    const auto stock=*CatalogueCarConfig(t,car);
    Check(std::abs(ps(stock)-230)<=1,"stock power changed: "+std::to_string(ps(stock)));
    struct Set{const char* n;int turbo,na;bool ex,port,bal,ecu;};
    std::printf("%-22s %6s %6s %6s %6s %6s %6s\n","set","tables","none","base","best","cold","maxNm");
    for(const Set s:{Set{"computer",0,0,0,0,0,1},{"exhaust",0,0,1,0,0,0},{"full NA",0,3,1,1,1,1},{"turbo 1 only",1,0,0,0,0,0},{"turbo 1",1,0,1,1,0,1},{"turbo 2",2,0,1,1,0,1},{"turbo 3",3,0,1,1,0,1},{"turbo 4",4,0,1,1,1,1},{"turbo 4 + NA",4,3,1,1,1,1}}){
        CarConfig c=stock;dyno::Parts p;
        if(s.ecu){c.computer=row(6);p.computer=true;}if(s.ex){c.muffler=row(0x1C);p.exhaust=true;}if(s.port){c.portPolish=row(0x20);p.ports=true;}
        if(s.bal){c.engineBalance=row(9);p.forged=true;}if(s.na){c.naTune=row(0x1C+s.na);p.cams=true;}
        if(s.turbo){c.turboKit=row(0x2D+s.turbo);const auto r=t.Row(kTableTurboKit,c.turboKit);c.turboBoost10=r[10];c.turboSpoolRpm100=r[11];c.turboSpoolRate10=r[12];p.turboStage=s.turbo;p.boostCap10=r[9];p.fuel=s.turbo>=2;p.intercooler=1;c.intercooler=row(0x10);}
        int tables,none=ps(c),base,best,cold,nm;
        {dyno::Preview v(nullptr,1);tables=ps(c);}
        const auto b=dyno::BaseMap(p,77);{dyno::Preview v(&b,1);base=ps(c);}
        const auto o=dyno::BestMap(p,77);{dyno::Preview v(&o,1);best=ps(c,&nm);}{dyno::Preview v(&o,0);cold=ps(c);}
        std::printf("%-22s %6d %6d %6d %6d %6d %6d  gain none %.0f%% base %.0f%%  best b/ign/fuel",s.n,tables,none,base,best,cold,nm,100.*(none-230)/(best-230),100.*(base-230)/(best-230));
        for(int i=0;i<5;i++)std::printf(" %d/%d/%d",o.boost10[size_t(i)],o.ignition[size_t(i)],o.fuel[size_t(i)]);std::puts("");
        for(double r:{2500.,4500.,6500.}){const auto x=dyno::Read(p,dyno::FactoryMap(p),r,1);const auto y=dyno::Read(p,b,r,1);std::printf("   %4.0f none afr %.1f knock %.1f egt %.0f duty %.2f | base afr %.1f knock %.1f egt %.0f duty %.2f\n",r,x.afr,x.knock,x.exhaustTemp,x.injectorDuty,y.afr,y.knock,y.exhaustTemp,y.injectorDuty);}
        Check(best>=base&&best>=none,"the best map is not the best");
    }
    // Charge cooling: none loses power and knocks earlier, a race core gains a little; the base map stays safe.
    for(int turbo=1;turbo<=4;turbo++){int best[3],base[3];double knock[3],worst=0;
        for(int k=0;k<3;k++){CarConfig c=stock;c.computer=row(6),c.muffler=row(0x1C),c.portPolish=row(0x20);if(turbo==4)c.engineBalance=row(9);c.turboKit=row(0x2D+turbo);const auto r=t.Row(kTableTurboKit,c.turboKit);c.turboBoost10=r[10];c.turboSpoolRpm100=r[11];c.turboSpoolRate10=r[12];if(k)c.intercooler=row(0x0F+k);
            dyno::Parts p;p.computer=p.exhaust=p.ports=true;p.forged=turbo==4;p.turboStage=turbo;p.boostCap10=r[9];p.intercooler=k;dyno::Parts cooled=p;cooled.intercooler=1;
            const auto o=dyno::BestMap(p,77),b=dyno::BaseMap(p,77);const auto usual=dyno::BestMap(cooled,77);{dyno::Preview v(&o,1);best[k]=ps(c);}{dyno::Preview v(&b,1);base[k]=ps(c);}
            knock[k]=dyno::Read(p,usual,5500,1).knock;worst=std::max(worst,dyno::Read(p,b,5500,1).knock);}
        std::printf("cooling, turbo %d: best %d / %d / %d PS, base %d / %d / %d, knock on the cooled map %.1f / %.1f / %.1f\n",turbo,best[0],best[1],best[2],base[0],base[1],base[2],knock[0],knock[1],knock[2]);
        Check(best[0]<best[1]&&best[1]<=best[2]&&base[0]<=base[1]&&knock[0]>knock[1]&&worst<4,"charge cooling");}
    const auto file=std::filesystem::temp_directory_path()/"dyno-check"/"maps.txt";std::filesystem::remove(file);
    dyno::SetStore(file);auto m=dyno::BaseMap({},9);m.revLimit100=3;m.tunerPercent=81;const auto id=dyno::Save(m);dyno::Save({});dyno::SetStore(file);
    Check(dyno::Find(id)==m&&!dyno::Find(0)&&dyno::Save(m)==3,"the store does not read back");
    {dyno::Parts w;w.computer=w.carburettor=w.cams=true;auto j=dyno::BestMap(w,9);Check(j.jets,"jets");const auto no=dyno::Save(j);dyno::SetStore(file);Check(dyno::Find(no)==j&&!dyno::Find(id)->jets,"the jets do not read back");auto k=j;dyno::FitJets(k,w);Check(k==j,"the fit of its own jets");}
    auto c=stock;c.pad82=id;Check(ps(c)!=0,"stored map");
    // The automatic starting map: base with a computer, factory without; a new turbo kit starts on its base map again.
    dyno::Parts na,small,big;na.computer=small.computer=big.computer=true;small.turboStage=1,small.boostCap10=6;big.turboStage=3,big.boostCap10=14;
    auto same=[](const dyno::Map& a,const dyno::Map& b){return a.boost10==b.boost10&&a.ignition==b.ignition&&a.fuel==b.fuel;};
    dyno::Parts locked=big;locked.computer=false;
    Check(same(dyno::CurrentMap(0,big),dyno::BaseMap(big,0))&&same(dyno::CurrentMap(0,locked),dyno::FactoryMap(locked)),"starting maps");
    auto mine=dyno::BestMap(small,5);mine.parts=small.Key();mine.tunerPercent=88;const auto mineId=dyno::Save(mine);
    auto old=dyno::BaseMap(na,5);const auto oldId=dyno::Save(old);
    {std::ofstream o(file,std::ios::app);o<<"\n900 1 1 1 1 1 20 20 20 20 20 3 3 3 3 3 0 7 81 9\n";}dyno::SetStore(file);
    Check(dyno::Find(900)&&dyno::Find(900)->seed==7&&dyno::Find(900)->parts==0,"a map of the first versions");
    Check(dyno::CurrentMap(mineId,small)==mine,"the saved map");auto tuned=small;tuned.exhaust=true;Check(same(dyno::CurrentMap(mineId,tuned),dyno::BaseMap(tuned,5)),"an exhaust brings the base map");Check(dyno::CurrentMap(900,tuned)==*dyno::Find(900),"an old map stays");
    const auto fresh=dyno::CurrentMap(mineId,big);Check(same(fresh,dyno::BaseMap(big,5))&&fresh.seed==5&&fresh.tunerPercent==0,"a new turbo starts on its base map");
    Check(same(dyno::CurrentMap(oldId,small),dyno::BaseMap(small,5)),"a turbo on an old map without boost");
    // The ECU settings: what fits, the file, the record, the price of antilag.
    { // the overrun: the old settings mean 10 and 25 degrees and cost what they did, the store keeps the rest, and what older versions read of it stays
        auto o=dyno::BestMap(big,5);o.parts=big.Key();o.pops=1;Check(dyno::Overrun(o)==10,"light");o.pops=2;Check(dyno::Overrun(o)==25,"strong");auto same=o;dyno::Clamp(same,big);Check(same==o,"an old map changes");
        const auto worn=[&](const dyno::Map& m){return gt2::wear::After({},big,&m,{100,0});};auto quiet=o;quiet.pops=0;Check(worn(o).turbo==worn(quiet).turbo,"an old map wears faster");
        o.overrun=35;Check(worn(o).turbo>worn(quiet).turbo*1.1&&worn(o).engine>worn(quiet).engine,"35 degrees wear nothing");for(int d=5;d<=35;d+=5){auto m=o;m.overrun=d,m.pops=0;m=dyno::WithPops(m,dyno::PopsOf(d),d);dyno::Clamp(m,big);Check(dyno::Overrun(m)==d&&dyno::EcuFlags(m)==(d<=15?1<<1:2<<1),"the degrees");}
        o.camOff=true,o.camOn100=17,o.camOff100=52,o.camSet=true,o.camAngle={1,22,33,4,5},o.vtec100=55,o.modes=true,o.mode=1;const auto id=dyno::Save(o);dyno::SetStore(file);Check(dyno::Find(id)==o,"the store loses the overrun or the cams");
        std::ifstream in(file);std::string line,text;while(std::getline(in,line))if(!line.empty())text=line;std::istringstream s(text);int v=0;for(int k=0;k<16+4;k++)s>>v;s>>v>>v;Check(v==1||v==2||v==0,"the old field");
        Check(dyno::WithPops(o,-1)==o&&dyno::Overrun(dyno::WithPops(o,2))==35&&dyno::Overrun(dyno::WithPops(o,1))==10&&!dyno::Overrun(dyno::WithPops(o,0)),"the wheel's two bits over the map's degrees");
        dyno::Clamp(o,big);Check(!o.camOff&&!o.camOn100&&!o.camOff100&&!o.camSet&&!o.vtec100,"cam settings in a car without them");
        const auto t=dyno::Trimmed(quiet,big,{.pops=2,.overrun=30});Check(dyno::Overrun(t)==30&&dyno::Overrun(dyno::Trimmed(quiet,big,{}))==0,"at the wheel");
        Check(dyno::FuelComputer(PackCarId("zbc3n"))&&dyno::FuelComputer(PackCarId("zbddn"))&&!dyno::FuelComputer(PackCarId("zhc3n"))&&!dyno::FuelComputer(PackCarId("z0948"))&&!dyno::FuelComputer(PackCarId("zct5n")),"who knows what it burns");}
    {auto e=dyno::BestMap(big,5);e.hardCut=1,e.pops=2,e.antilag=2;dyno::Clamp(e,big);Check(e.antilag==2&&dyno::EcuFlags(e)==(1|2<<1|2<<3),"flags");
     auto s=e;dyno::Clamp(s,small);Check(s.antilag==0&&s.pops==2&&s.hardCut==1,"antilag below stage 3");auto n=e;dyno::Clamp(n,locked);Check(!n.antilag&&!n.pops&&!n.hardCut,"ECU settings without a computer");
     e.parts=big.Key();const auto no=dyno::Save(e);dyno::SetStore(file);Check(dyno::Find(no)==e,"ECU settings do not read back");Check(dyno::Find(900)&&dyno::Find(900)->pops==0,"old line");
     Check(dyno::CurrentMap(no,small).antilag==0&&dyno::CurrentMap(no,small).pops==0,"new parts bring the base map");
     auto b3=stock;b3.computer=row(6);b3.turboKit=row(0x30);const auto r=t.Row(kTableTurboKit,b3.turboKit);b3.turboBoost10=r[10];b3.turboSpoolRpm100=r[11];b3.turboSpoolRate10=r[12];
     auto calm=e;calm.antilag=0;int hot,cold;{dyno::Preview v(&e,1);hot=ps(b3);sim::CarParams q{};BuildMenuRecord(t,b3,q);Check(q.reserved15E[0]==dyno::EcuFlags(e)&&q.reserved15E[1]==sim::kEcuMark,"the record");}{dyno::Preview v(&calm,1);cold=ps(b3);}
     std::printf("rally antilag, hot engine: %d -> %d PS\n",cold,hot);Check(hot<cold,"antilag is free");}
    // The smoke map: on top of the player's map, on any diesel, out of the way of the maps' file and of the tuner.
    {for(const bool turbo:{false,true}){dyno::Parts d;d.diesel=d.computer=true;d.revScale100=78;d.exhaust=true;if(turbo)d.turboStage=2,d.fuel=1,d.boostCap10=16,d.intercooler=1;
      auto m=dyno::BaseMap(d,9);m.parts=d.Key();dyno::Reading r[3];
      for(int s=0;s<3;s++){auto k=m;k.smoke=s;dyno::Clamp(k,d);Check(k.smoke==s&&dyno::WithoutSmoke(k)==m,"the smoke map changes the player's map");Check(dyno::EcuFlags(k)==s<<5&&sim::EcuSmoke(dyno::EcuFlags(k))==s,"its flags");
        r[s]=dyno::Read(d,k,d.ZoneRpm(2),1);Check(dyno::Warnings(d,k)==dyno::Warnings(d,m),"the smoke map counts as a warning");
        std::printf("smoke map %d%s: power %.3f, AFR %.1f, EGT %.0f, injectors %.0f %%\n",s,turbo?", turbo":"",r[s].multiplier/r[0].multiplier,r[s].afr,r[s].exhaustTemp,r[s].injectorDuty*100);
        const auto no=dyno::Save(k);dyno::SetStore(file);Check(dyno::Find(no)==k,"the smoke map does not read back");}
      Check(r[1].multiplier<=r[0].multiplier&&r[2].multiplier<r[0].multiplier&&r[2].multiplier>.95*r[0].multiplier,"its power");Check(r[1].afr<dyno::kRichDiesel&&r[2].afr<15.4&&r[2].exhaustTemp>r[0].exhaustTemp+150&&r[1].exhaustTemp>r[0].exhaustTemp+40&&r[2].injectorDuty>r[0].injectorDuty*1.2,"its cost");
      auto pops=m;pops.pops=2,pops.hardCut=1,pops.antilag=2;dyno::Clamp(pops,d);Check(pops.pops==2&&pops.hardCut==1&&!pops.antilag,"what a diesel's ECU can do");}
     auto petrol=dyno::BaseMap(big,5);petrol.smoke=2;dyno::Clamp(petrol,big);Check(petrol.smoke==0,"a smoke map on a petrol engine");
     // Lines of older versions, and what they make of a new one: the three jets fail to read, the rest is the same.
     Check(dyno::Find(900)&&dyno::Find(900)->smoke==0,"an old line");}
    // Antilag on the cars of the disc and of GT4: every racing car with a turbo has it, the others from the biggest kit up to stage 3.
    {int racing=0,small=0,stage3=0;for(uint32_t i=0;i<t.RowCount(30);i++){const auto r=CarCatalogueAt(t,i);const uint32_t id=r.spec.carId;auto c=CatalogueCarConfig(t,id);if(!c)continue;auto p=DynoPartsOf(t,*c);if(p.diesel||p.carburettor)continue;
      if(r.raceCar&&p.factoryTurbo){racing++;Check(dyno::AntilagFits(p),"a racing car without antilag");auto m=dyno::CurrentMap(0xFFFF,p);m.antilag=2;dyno::Clamp(m,p);Check(m.antilag==2,"it does not stay on");continue;}
      if(!r.raceCar&&PartRow(t,6,id)>=0){int most=0;for(int s=1;s<=4;s++)if(PartRow(t,0x2D+s,id)>=0)most=s;c->computer=uint16_t(PartRow(t,6,id));p=DynoPartsOf(t,*c);if(!p.Turbo()&&!most)continue;Check(p.antilagStage==std::min(3,most),"the stage it starts at");
        if(most)Check(!dyno::AntilagFits(p),"antilag with the stock turbo");if(most){int s=std::min(3,most);if(PartRow(t,0x2D+s,id)<0)s=most;c->turboKit=uint16_t(PartRow(t,0x2D+s,id));p=DynoPartsOf(t,*c);}Check(dyno::AntilagFits(p),"antilag with the biggest kit");(most<3?small:stage3)++;}}
     std::printf("antilag: %d racing cars as they come, %d cars from stage 3, %d from a smaller turbo\n",racing,stage3,small);Check(racing>100,"racing cars");}
    std::cout<<"dyno checks passed\n";return 0;
}catch(const std::exception& e){std::cerr<<"FAIL "<<e.what()<<"\n";return 1;}}

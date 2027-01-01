#include "gt2formats/part_prices.h"
// The dyno visit and its page: argv[1] = the pack's assets folder, argv[2] = a folder for the pictures.
#include "../tools/gt2game/dyno_page.h"
#include "../tools/gt2game/dyno_history.h"
#include "../tools/gt2game/dyno_smoke.h"
#include "gt2formats/car_wear.h"
#include "game/career/garage.h"
#include "game/career/tuning.h"
#include "gt2export/car_mesh.h"
#include "gt2export/png_writer.h"
#include "gt2formats/car_model.h"
#include "gt2formats/car_texture.h"
#include "gt2formats/car_info.h"
#include "gt2formats/car_wear.h"
#include "gt2formats/fuel_parts.h"
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstring>
#include <fstream>
#include <iostream>
#include <iterator>
#include <random>
using namespace gt2;
using gt2game::DynoVisit;
static void Check(bool ok,const std::string& w){if(!ok)throw std::runtime_error(w);}
static std::vector<uint8_t> Bytes(const std::string& p){std::ifstream f(p,std::ios::binary);return {std::istreambuf_iterator<char>(f),{}};}
// The game draws the car with the GPU; the pictures get a plain copy through the same camera.
static void PaintCar(std::vector<uint32_t>& px,const std::string& base){
    const auto model=ParseCarModel(Bytes(base+".cdo"));const auto texture=ParseCarTexture(Bytes(base+".cdp"));
    std::vector<std::vector<uint8_t>> tiles;for(size_t c=0;c<CarTexture::kClutCount;c++)tiles.push_back(texture.DecodeRgba(0,c));
    const auto view=menu::MenuCarLinear(gt2game::DynoView(1,1));const float lift=menu::MenuCarLift(model.wheelRadiusFront,model.wheels[0].y)/65536.f;
    const auto mesh=BuildCarMesh(model,CarMeshOptions{});std::vector<double> depth(px.size(),1e9);
    struct P{double x,y,w;};
    for(size_t i=0;i+2<mesh.size();i+=3){P p[3];for(size_t k=0;k<3;k++){const auto& v=mesh[i+k];double a[3];for(int r=0;r<3;r++)a[r]=view.rows[r][0]*v.pos[0]+view.rows[r][1]*(v.pos[1]+lift)+view.rows[r][2]*v.pos[2]+view.rows[r][3];
            p[k]={(view.originX+view.H*a[0]/a[2])*15/8+160,(view.originY+view.H*a[1]/a[2])*1.5,a[2]};}
        const double area=(p[1].x-p[0].x)*(p[2].y-p[0].y)-(p[1].y-p[0].y)*(p[2].x-p[0].x);if(std::abs(area)<1e-9||(mesh[i].cullBack&&area>0))continue;
        const int y0=std::max(int(DynoVisit::kCarY),int(std::min({p[0].y,p[1].y,p[2].y}))),y1=std::min(DynoVisit::kCarY+DynoVisit::kCarH-1,int(std::max({p[0].y,p[1].y,p[2].y}))+1);
        const int x0=std::max(int(DynoVisit::kCarX),int(std::min({p[0].x,p[1].x,p[2].x}))),x1=std::min(DynoVisit::kCarX+DynoVisit::kCarW-1,int(std::max({p[0].x,p[1].x,p[2].x}))+1);
        for(int y=y0;y<=y1;y++)for(int x=x0;x<=x1;x++){const double X=x+.5,Y=y+.5,w0=((p[1].x-X)*(p[2].y-Y)-(p[1].y-Y)*(p[2].x-X))/area,w1=((p[2].x-X)*(p[0].y-Y)-(p[2].y-Y)*(p[0].x-X))/area,w2=1-w0-w1;
            if(w0<0||w1<0||w2<0)continue;const double z=w0*p[0].w+w1*p[1].w+w2*p[2].w;const size_t at=size_t(y)*1280+size_t(x);if(z>=depth[at])continue;
            double c[3]={mesh[i].color[0],mesh[i].color[1],mesh[i].color[2]};
            if(mesh[i].textured){const auto& t=tiles[mesh[i].palette];const int u=std::clamp(int(w0*mesh[i].texel[0]+w1*mesh[i+1].texel[0]+w2*mesh[i+2].texel[0]),0,255),v=std::clamp(int(w0*mesh[i].texel[1]+w1*mesh[i+1].texel[1]+w2*mesh[i+2].texel[1]),0,223);
                const uint8_t* q=&t[(size_t(v)*256+size_t(u))*4];if(!q[3])continue;for(int k=0;k<3;k++)c[k]=q[k]/255.*(mesh[i].rawTexture?1:2*c[k]);}
            depth[at]=z;px[at]=0xFF000000u;for(int k=0;k<3;k++)px[at]|=uint32_t(std::clamp(c[k],0.,1.)*255)<<(8*k);}
    }}
int main(int argc,char** argv){try{
    Check(argc>2,"assets folder, picture folder");const int half=argc>3?std::atoi(argv[3]):0; // 1 or 2: only that half, to run both at once; 3: the second without its long loops
    std::ifstream f(std::string(argv[1])+"/carparam/usa_gtmode_data.dat.gz",std::ios::binary);
    CarParamTables t(std::vector<uint8_t>{std::istreambuf_iterator<char>(f),{}});const auto car=PackCarId("zbc3n");
    std::mt19937 rng(5);auto random=[&]{return std::uniform_real_distribution<double>(0,1)(rng);};
    auto picture=[&](const DynoVisit& v,const char* n,double reveal=1){gt2game::DynoFrame frame;frame.reveal=reveal;frame.rpm=v.PullRpm(reveal);frame.turn=reveal<1?1.3:0;auto px=v.Draw(943000,frame);PaintCar(px,std::string(argv[1])+"/carobj/zbc3n");std::vector<uint8_t> b(px.size()*4);std::memcpy(b.data(),px.data(),b.size());WritePngRgba(std::string(argv[2])+"/"+n,1280,720,b);};
    auto stock=*CatalogueCarConfig(t,car);
    {   // Stock coils under the biggest turbo: the page names them, the tuner's map has no misfires, strong coils are quiet.
        std::mt19937 own_{3};const std::function<double()> dice=[&]{return std::uniform_real_distribution<double>(0,1)(own_);};
        auto own=*CatalogueCarConfig(t,PackCarId("zbc3n"));own.pad82=dyno::kNoMap;own.computer=uint16_t(gt2::career::PartRow(t,6,PackCarId("zbc3n")));own.turboKit=uint16_t(gt2::career::PartRow(t,0x31,PackCarId("zbc3n")));own.intercooler=uint16_t(gt2::career::PartRow(t,0x10,PackCarId("zbc3n")));
        for(const bool coils:{false,true}){auto c=own;if(coils)fuel::Fit(c,fuel::kIgnition,2);auto m=dyno::SafeMap(DynoPartsOf(t,c),0,0);m.boost10.fill(15);for(auto& i:m.ignition)i-=4;m.parts=DynoPartsOf(t,c).Key();c.pad82=dyno::Save(m);DynoVisit v(t,PackCarId("zbc3n"),c,"BMW 330Ci",dice);v.Pull();picture(v,coils?"coils-strong.png":"coils-weak.png");
            double worst=0;for(const auto& z:v.Last().zones)worst=std::max(worst,z.misfire);Check((worst>.05)==!coils,"the coils");int n=0;while(v.HireTuner(99999))Check(++n<40,"the tuner never ends");for(const auto& z:v.Last().zones)Check(z.misfire<1e-6,"the tuner leaves misfires");std::printf("coils %d: tuner %.0f hp, %s\n",coils,v.Last().peakPower,v.Message().c_str());
            auto dry=v.Map();dry.fuel.fill(80);dry.boost10.fill(12);c.pad82=dyno::Save(dry);DynoVisit w(t,PackCarId("zbc3n"),c,"BMW 330Ci",dice);w.Pull();picture(w,coils?"coils-dry.png":"coils-dry-weak.png");}
    }
    for(const char* id:{"n234n","ulcun","h2ssn","gmd2r"}){const auto other=PackCarId(id);auto own=*CatalogueCarConfig(t,other);own.pad82=dyno::kNoMap;DynoVisit v(t,other,own,id,random);picture(v,(std::string("all-")+id+".png").c_str());Check(!v.Map().antilag,"flags");
        if(const int ecu=career::PartRow(t,6,other);ecu>=0)own.computer=uint16_t(ecu);DynoVisit w(t,other,own,id,random);const double first=w.Last().peakPower;int n=0;while(w.HireTuner(99999)&&n<40)n++;Check((n>0||w.Percent(w.Map())>=78)&&n<40&&w.Last().peakPower>first*.995,std::string(id)+": the tuner "+std::to_string(w.Percent(w.Map()))+" % "+std::to_string(n)+" visits, "+std::to_string(first)+" -> "+std::to_string(w.Last().peakPower)+", "+w.Message());w.Move(0,-1);w.Move(2,0);w.Change(1);Check(w.Map().pops==(dyno::Carburettor(other)?0:1),"pops of a carburettor car");}
    if(const auto other=PackCarId("z0921");CatalogueCarConfig(t,other))for(const bool strong:{false,true}){double deepest=0; // a turbo on the stock clutch: he says why the revs will hang
        auto own=*CatalogueCarConfig(t,other);own.pad82=dyno::kNoMap;own.computer=uint16_t(career::PartRow(t,6,other));own.muffler=uint16_t(career::PartRow(t,0x1C,other));own.intercooler=uint16_t(career::PartRow(t,0x10,other));own.turboKit=uint16_t(career::PartRow(t,0x2E,other));
        if(strong)own.clutch=uint16_t(career::PartRow(t,3,other));DynoVisit v(t,other,own,"Nissan Silvia Q's",[d=std::minstd_rand{7}]()mutable{return std::uniform_real_distribution<double>(0,1)(d);});Check(v.HireTuner(99999)&&(v.Next().find("clutch slips")!=std::string::npos)==!strong,"the tuner and the clutch: "+v.Next());if(!strong)picture(v,"tuner-clutch.png");
        for(uint32_t k=1;k<25;k++){DynoVisit w(t,other,own,"x",[d=std::minstd_rand{k}]()mutable{return std::uniform_real_distribution<double>(0,1)(d);});while(w.HireTuner(99999)){const auto& p=w.Parts();const auto best=dyno::SafeMap(p,w.Map().seed,0);double share[5];for(int z=0;z<5;z++)share[z]=dyno::Read(p,w.Map(),p.ZoneRpm(z),1).multiplier/dyno::Read(p,best,p.ZoneRpm(z),1).multiplier;for(int z=1;z<4;z++)deepest=std::max(deepest,std::min(share[z-1],share[z+1])-share[z]);}}
        std::printf("the deepest hole the tuner leaves: %.1f %%\n",deepest*100);Check(deepest<.04,"a hole in the tuner's power");}
    // A worn car: its potential is the map's, not the engine's, so the tuner works on it as on a fresh one. (The Escort Rally Car,
    // worn to 3/4 of its power, was at "100 %" on a hot factory map, and his free correction left 114 hp.)
    if(half<2)for(const char* id:{"efesr","fcr8r","t2mmr","z0757"})for(int k=0;k<12;k++){const auto other=PackCarId(id);auto own=*CatalogueCarConfig(t,other);own.pad82=dyno::kNoMap;
        const auto p=DynoPartsOf(t,own);auto hot=dyno::FactoryMap(p,uint32_t(684+k));hot.parts=p.Key();const auto number=dyno::Save(hot);
        {DynoVisit first(t,other,own,id,random);Check(p.computer&&!first.Dirty()&&dyno::Warnings(p,first.Map())<.05,std::string(id)+": the first map is not safe");first.LoadBaseMap();for(const auto& z:first.Last().zones)Check(z.exhaustTemp<=dyno::kWarmExhaust&&z.knock<=dyno::kKnockShown,"a hot base map");}
        auto worn=own;worn.pad82=own.pad82=number;wear::Put(worn,{.9,.76,.4,.35});DynoVisit a(t,other,own,id,random),b(t,other,worn,id,random);
        Check(std::abs(a.Last().percent-b.Last().percent)<.01&&b.Last().peakPower<a.Last().peakPower*.85&&b.Message().find("Worn parts")!=std::string::npos,std::string(id)+": wear changes the potential "+std::to_string(a.Last().percent)+" "+std::to_string(b.Last().percent)+b.Message());
        // He refuses it until every part has 70 % left: no map changed, nothing to pay, and he says what to repair.
        std::cout<<id<<": the tuner $"<<b.TunerPrice()<<"\n";Check(b.TunerPrice()>=199&&b.TunerPrice()<=499&&(!p.Turbo()||b.TunerPrice()>=299),std::string(id)+": the tuner's price");if(!k){Check(gt2::prices::Tuner(3000,false)==199&&gt2::prices::Tuner(57000,false)<gt2::prices::Tuner(150000,false)&&gt2::prices::Tuner(900000,true)==499&&!DynoVisit(t,other,own,id,random).HireTuner(b.TunerPrice()-1),"the tuner's prices");}
        const auto was=b.Map();const bool took=b.HireTuner(99999);Check(!took&&b.Map()==was&&b.Message().find("engine, turbo, clutch too worn")!=std::string::npos,"the tuner takes a worn car: "+b.Message());Check(!b.Quote().empty(),"he says why not");if(!k)picture(b,(std::string("worn-")+id+".png").c_str());b.Move(-1,0);Check(b.Quote().empty(),"the note goes away");
        for(int part=0;part<3;part++)for(double w:{.3,.304}){auto c=own;wear::Wear one;(part==0?one.engine:part==1?one.turbo:one.clutch)=w;one.oil=.9;wear::Put(c,one);DynoVisit d(t,other,c,id,random);const bool took=d.HireTuner(99999);Check(took==(w<=.3)&&(took||d.Message().find("too worn")!=std::string::npos),std::string(id)+": the 70 % rule, part "+std::to_string(part)+": "+d.Message());}
        auto tired=worn;wear::Put(tired,{.9,.3,.3,.3});DynoVisit e(t,other,tired,id,random);int n=0;while(e.HireTuner(99999))Check(++n<40,"the tuner never ends");Check(n>0&&e.Last().percent<=80.5&&(e.Last().percent>=74||(e.Last().percent>=62&&e.Message().find("past my 80%")!=std::string::npos))&&dyno::Warnings(p,e.Map())==0,std::string(id)+": the tuner on a used car, "+e.Message());for(const auto& z:e.Last().zones)Check(z.knock<=dyno::kKnockShown&&z.exhaustTemp<=950&&z.afr<=13.4&&z.injectorDuty<=1&&z.misfire<1e-6,std::string(id)+": not green at 70 %");}
    if(const auto other=PackCarId("zvg1n");CatalogueCarConfig(t,other)){ // our Golf I: mechanical injection as sold, then Webers
        auto own=*CatalogueCarConfig(t,other);DynoVisit s(t,other,own,"Volkswagen Golf I GTI",random);picture(s,"golf-stock.png");Check(dyno::StockFuelling(s.Parts())&&s.Message().find("mixture screw")!=std::string::npos,"the stock Golf: "+s.Message());s.Move(0,-2);s.Move(4,0);s.Change(1);Check(s.Map().mainJet==1&&!s.Map().airJet,"one mixture screw");
        own.naTune=uint16_t(career::PartRow(t,0x1E,other));own.muffler=uint16_t(career::PartRow(t,0x1B,other));own.portPolish=uint16_t(career::PartRow(t,0x20,other));
        DynoVisit v(t,other,own,"Volkswagen Golf I GTI",random);Check(v.Message().find("safe, rich jets")!=std::string::npos,"the Webers: "+v.Message());const double first=v.Last().peakPower;picture(v,"golf-webers.png");
        v.Move(0,-2);const auto before=v.Map();v.Change(-4);Check(!(v.Map()==before),"the jets are locked");v.Pull();int n=0;while(v.HireTuner(99999)&&n<40)n++;Check(n>0&&v.Last().peakPower>first+(v.Last().percent>=77?1:4),"the tuner on Webers: "+std::to_string(first)+" to "+std::to_string(v.Last().peakPower)+" "+std::to_string(v.Last().percent)+" "+v.Message());picture(v,"golf-tuned.png");Check(v.Store()!=0,"storing the jets");
        // One setting moves every zone; the air jet works at the top.
        {DynoVisit j(t,other,own,"x",random);j.Move(0,-2);auto a=j.Map();j.Change(1);auto b=j.Map();Check(b.mainJet==a.mainJet+1&&b.airJet==a.airJet&&b.ignition==a.ignition,"the main jet");for(size_t k=0;k<5;k++)Check(b.fuel[k]>a.fuel[k],"the main jet serves the whole range");
         j.Move(9,0);j.Change(3);const auto d=j.Map();Check(d.airJet==b.airJet+3&&d.fuel[0]==b.fuel[0]&&d.fuel[4]<=b.fuel[4]-3&&d.fuel[4]-b.fuel[4]<d.fuel[2]-b.fuel[2],"the air jet");
         j.Move(0,-1);j.Move(3,0);j.Change(2);const auto e=j.Map();for(size_t k=0;k<5;k++)Check(e.ignition[k]==d.ignition[k]+2,"the distributor turns the whole curve");picture(j,"golf-distributor.png");}
        // A map of the version with five jets: it drives as saved, and the dyno turns it into three settings close to it.
        {auto five=v.Map();five.jets=false;five.mainJet=five.airJet=five.distributor=0;for(size_t k=0;k<5;k++)five.fuel[k]+=k%2?1:-1,five.ignition[k]+=k%2?1:-1;auto old=own;old.pad82=dyno::Save(five);Check(dyno::CurrentMap(old.pad82,v.Parts())==five,"an old map changed by itself");
         DynoVisit q(t,other,old,"x",random);Check(q.Map().jets&&q.Dirty()&&q.Message().find("old settings")!=std::string::npos&&std::abs(q.Map().mainJet-v.Map().mainJet)<=1&&std::abs(q.Map().distributor-v.Map().distributor)<=1&&std::abs(q.Last().peakPower-v.Last().peakPower)<4,"an old map: "+std::to_string(q.Last().peakPower)+" for "+std::to_string(v.Last().peakPower));
         old.pad82=q.Store();DynoVisit z(t,other,old,"x",random);Check(!z.Dirty()&&z.Map()==q.Map(),"the converted map comes back");}}
    // Carburettors have few, coarse steps: the tuner must still get close to the best, without knock, and Potential must be within reach.
    if(half<2)for(const char* id:{"zhc3n","zvg1n"})if(const auto other=PackCarId(id);CatalogueCarConfig(t,other))for(int kind:{0,0x1A,0x1C,0x1D,0x1F}){
        auto own=*CatalogueCarConfig(t,other);if(kind)(kind>=0x1D?own.naTune:own.muffler)=uint16_t(career::PartRow(t,kind,other));
        for(int k=0;k<40;k++){DynoVisit v(t,other,own,id,random);const double first=v.Percent(v.Map());int n=0;while(v.HireTuner(99999)){Check(++n<20,"the tuner never ends");Check(dyno::Warnings(v.Parts(),v.Map())==0,"the tuner's jets leave a warning");}
            const bool coarse=v.Message().find("past my 80%")!=std::string::npos;Check((!n||v.Last().percent<=80.5)&&(coarse||v.Last().percent>=70||v.Message().find("safe now")!=std::string::npos)&&(n||coarse||first>=70)&&v.Message().find("nothing left")==std::string::npos,std::string(id)+" part "+std::to_string(kind)+": the tuner gives up at "+std::to_string(v.Last().percent)+", "+v.Message());}}
    if(const auto other=PackCarId("zhc3n");CatalogueCarConfig(t,other)){ // the Civic 1.3: a factory limiter that can go up to 11000
        const auto own=*CatalogueCarConfig(t,other);DynoVisit v(t,other,own,"Honda Civic EG 1.3",random);Check(v.RevLimit()==7200,"the Civic's limiter "+std::to_string(v.RevLimit()));v.Move(0,-1);v.Move(-9,0);for(int k=0;k<60;k++)v.Change(1);
        Check(v.RevLimit()==11000&&v.Message().find("11000 rpm")!=std::string::npos,"the Civic's limiter goes to "+std::to_string(v.RevLimit())+" "+v.Message());picture(v,"civic-11000-set.png");v.Pull();picture(v,"civic-11000.png");auto saved=own;saved.pad82=v.Store();Check(DynoVisit(t,other,saved,"x",random).RevLimit()==11000,"the saved limiter");}
    {Check(DynoVisit(t,car,stock,"x",random).Drives(1)&&!DynoVisit(t,car,stock,"x",random).Drives(0),"330Ci drives its rear wheels");
     for(const auto& [id,front,rear]:{std::tuple{"zsu1n",true,true},{"h2ssn",false,true},{"zbd6n",false,true}}){const auto other=PackCarId(id);const auto config=CatalogueCarConfig(t,other);if(!config)continue;DynoVisit v(t,other,*config,id,random);Check(v.Drives(0)==front&&v.Drives(1)==rear,std::string(id)+": driven wheels");v.SetAxles(-1.25,1.25);picture(v,(std::string("drive-")+id+".png").c_str(),.5);}
     int kinds[3]{};for(int n=1;n<720;n++){char id[24];std::snprintf(id,sizeof id,"z%04d",n);const auto other=PackCarId(id);const auto config=CatalogueCarConfig(t,other);if(!config)continue;DynoVisit v(t,other,*config,id,random);const int kind=v.Drives(0)?v.Drives(1)?2:0:1;Check(v.Drives(0)||v.Drives(1),"a car without driven wheels");if(!kinds[kind]++&&!kind)picture(v,"drive-ff.png",.5);n+=6;}
     std::printf("driven wheels: %d front, %d rear, %d all\n",kinds[0],kinds[1],kinds[2]);Check(kinds[0]>5&&kinds[1]>5&&kinds[2]>5,"driven wheels of the GT4 cars");}
    // The Alfa Romeo 147 and 156: their own ECU can be tuned. It starts from the factory map, whatever was fitted since; one from the shop still replaces it.
    if(half!=1)for(const char* id:{"z0022","z0087","ia56n","z0805","zia6n","zia4n"}){const auto alfa=PackCarId(id);auto own=*CatalogueCarConfig(t,alfa);own.pad82=dyno::kNoMap;const auto parts=DynoPartsOf(t,own);
        Check(parts.factoryEcu&&parts.computer&&!parts.openEcu&&!parts.BoughtEcu(),std::string(id)+": its ECU is locked");auto shop=own;shop.computer=uint16_t(career::PartRow(t,6,alfa));Check(!DynoPartsOf(t,shop).factoryEcu&&DynoPartsOf(t,shop).BoughtEcu(),std::string(id)+": the ECU from the shop");
        auto piped=own;piped.muffler=uint16_t(career::PartRow(t,0x1C,alfa));for(const auto& c:{own,piped}){const auto q=DynoPartsOf(t,c);const auto fresh=dyno::Fresh(q,1),made=dyno::FactoryMap(q,1);Check(fresh.boost10==made.boost10&&fresh.ignition==made.ignition&&fresh.fuel==made.fuel,std::string(id)+": not on the factory map");}
        DynoVisit v(t,alfa,own,id,random);const double before=v.Last().peakPower;Check(v.PotentialText()=="Factory map"&&!v.Dirty()&&v.Message().find("can be remapped")!=std::string::npos,std::string(id)+": "+v.Message());int n=0;while(v.HireTuner(99999))Check(++n<40,"the tuner never ends");
        const double gain=v.Last().peakPower/before;std::printf("%s factory ECU %.0f > %.0f, %.0f %%\n",id,before,v.Last().peakPower,v.Last().percent);Check(n>0&&v.Last().percent<=80.5&&gain>=1&&gain<(parts.diesel?1.2:1.06),std::string(id)+": the gain of its own ECU "+std::to_string(gain));}
    // The flash button says what it waits for: blue with changes, FLASHED without.
    if(half!=1){const auto bmw=PackCarId("zbc3n");auto own=*CatalogueCarConfig(t,bmw);own.pad82=dyno::kNoMap;const int ecu=career::PartRow(t,6,bmw);if(ecu>=0)own.computer=uint16_t(ecu);DynoVisit v(t,bmw,own,"BMW 330Ci",[]{return .5;});
        v.LoadBaseMap();v.Move(0,-2);v.Change(-1);Check(v.Dirty()&&!v.Kept(),"a change waits for the flash");picture(v,"flash-due.png");Check(v.Store()!=0&&v.Kept(),"flashed");picture(v,"flash-kept.png");}
    // A turbo on carburettors: the spring holds the boost until a boost controller is fitted. 100 % counts from what the turbo can do, so the safe jets are
    // not most of it (they said 84 %), a controller takes nothing off the number, and the screen says what is missing.
    if(half!=1)for(const char* id:{"z0682","um67n","zvg1n"})for(const int kind:{0x2E,0x2F}){const auto carb=PackCarId(id);auto own=*CatalogueCarConfig(t,carb);own.pad82=dyno::kNoMap;const int row=career::PartRow(t,kind,carb);if(row<0)continue;
        own.turboKit=uint16_t(row);own.clutch=uint16_t(career::PartRow(t,5,carb)>=0?career::PartRow(t,5,carb):career::PartRow(t,4,carb));fuel::Fit(own,fuel::kFuel,1);auto free=own;fuel::FitController(free,true);
        auto same=[]{return .5;};DynoVisit v(t,carb,own,id,same),w(t,carb,free,id,same);v.LoadBaseMap();w.LoadBaseMap();std::printf("%s turbo %d: safe %.0f %%, with a controller %.0f %%: %s\n",id,kind-0x2D,v.Last().percent,w.Last().percent,v.Message().c_str());
        Check(DynoPartsOf(t,own).springOnly&&!DynoPartsOf(t,free).springOnly,std::string(id)+": the controller");Check(v.Last().percent<80&&std::abs(v.Last().percent-w.Last().percent)<6&&v.Last().peakPower==w.Last().peakPower,std::string(id)+": the safe jets of a turbo");
        Check(v.Message().find("Manual Boost Controller")!=std::string::npos||v.Message().find("clutch")!=std::string::npos,std::string(id)+": "+v.Message());if(std::string(id)=="um67n"||id[2]=='6')picture(v,kind==0x2E?"spring-1.png":"spring-2.png");int n=0;while(v.HireTuner(99999))Check(++n<40,"the tuner never ends");
        std::printf("  the tuner: %.0f %%: %s\n",v.Last().percent,v.Message().c_str());Check(v.Last().percent<=80.5,"past the tuner's limit");}
    // Race cars and the cars of the tuning houses can be tuned as they are sold, the cars they are made of can't.
    for(const char* id:{"n-00n","buc1n","h2ssn","k234n","t2x3n","z0148","z0491","z0581","zto2n"}){
        const auto special=PackCarId(id);auto own=*CatalogueCarConfig(t,special);own.pad82=dyno::kNoMap;const auto parts=DynoPartsOf(t,own);
        DynoVisit v(t,special,own,id,random);Check(parts.openEcu&&parts.computer&&!t.RowAs<PowerPartRow>(kTableComputer,own.computer).byte08,std::string(id)+": no ECU as sold");
        const double before=v.Last().peakPower,share=v.Percent(v.Map());v.Change(1);bool hired=false;while(v.HireTuner(99999))hired=true;std::printf("%s %.0f > %.0f, %.0f %%\n",id,before,v.Last().peakPower,v.Last().percent);Check((hired?v.Store()!=0:share>=74)&&v.Last().peakPower>=before*.98,std::string(id)+": the tuner "+v.Message());
        std::printf("%s as sold %.0f, tuned %.0f\n",id,before,v.Last().peakPower);}
    for(const char* id:{"nr34n","h2s2n","ttr1n","z0810","zbc3n"}){const auto usual=PackCarId(id);const auto parts=DynoPartsOf(t,*CatalogueCarConfig(t,usual));Check(!parts.openEcu&&!parts.computer,std::string(id)+": an open ECU in a usual car");}
    {DynoVisit v(t,car,stock,"BMW 330Ci",random);Check(!v.Store()&&!v.HireTuner(99999),"tuning without a computer");v.Change(1);Check(!v.Dirty(),"a locked map changed");picture(v,"stock.png");}
    auto row=[&](int k){return uint16_t(career::PartRow(t,k,car));};auto c=stock;
    c.computer=row(6);c.muffler=row(0x1C);c.portPolish=row(0x20);c.engineBalance=row(9);c.turboKit=row(0x31);const auto r=t.Row(kTableTurboKit,c.turboKit);c.turboBoost10=r[10];c.turboSpoolRpm100=r[11];c.turboSpoolRate10=r[12];
    DynoVisit v(t,car,c,"BMW 330Ci",random);picture(v,"parts.png");const double none=v.Last().peakPower;
    Check(!v.Dirty()&&v.Map().boost10[2]>5,"the visit does not start on the base map");v.LoadBaseMap();Check(v.Dirty()&&v.Last().percent<60&&dyno::Warnings(v.Parts(),v.Map())<.05,"the base map is safe and weak");{DynoVisit h=v;h.LoadBaseMap();Check(h.Store()&&h.Kept(),"the base map is flashed");Check(h.HireTuner(99999)&&h.Dirty()&&!h.Kept(),"the tuner's map counts as flashed");picture(h,"tuner-due.png");const double his=h.Last().percent;Check(h.Store()&&h.Kept()&&h.Last().percent==his,"his map goes into the ECU");}picture(v,"base.png");const double base=v.Last().peakPower;v.Move(0,-2);v.Move(-1,0);v.Change(5);picture(v,"edited.png");picture(v,"running.png",.6);
    std::printf("no map %.0f, base %.0f\n",none,base);
    { // the way through a visit: a plain pull asks for nothing, the tuner starts from a base map, changes are not left behind by accident, and nobody is locked in
        const auto on=[](DynoVisit& d,DynoVisit::Button b){d.Move(0,9);d.Move(-9,0);d.Move(b,0);};
        auto own=c;{DynoVisit d(t,car,c,"x",random);d.LoadBaseMap();own.pad82=d.Store();}
        DynoVisit d(t,car,own,"BMW 330Ci",random);d.Pull();Check(d.MayLeave()&&!d.Dirty(),"a pull locks the door");
        Check(!d.TunerReady()&&d.Message().find("load a base map first")!=std::string::npos,"the tuner without a base map");on(d,DynoVisit::kTuner);d.TunerReady();picture(d,"rule-base.png");
        d.LoadBaseMap();Check(d.TunerReady()&&d.HireTuner(99999)&&d.TunerReady(),"the tuner after a base map");picture(d,"rule-done.png");Check(d.Pulled()==dyno::Raced(d.Map(),d.Parts()),"his work is measured already");
        {DynoVisit e=d;e.AskMode();Check(!e.MayLeave()&&e.Page()==DynoVisit::kClassic&&e.Selected()==DynoVisit::kLeave&&e.MayLeave(),"the door of the chooser");}
        Check(!d.MayLeave()&&d.Selected()==DynoVisit::kLeave&&d.OnButtons()&&d.Message().find("Always flash your ECU")==0,"the tuner's map is left behind");picture(d,"rule-exit.png");
        {DynoVisit e=d;Check(e.MayLeave()&&e.Dirty(),"the second try does not open the door");}
        {DynoVisit e=d;e.Move(0,-1);e.Change(-1);Check(!e.MayLeave()&&e.MayLeave(),"a new change asks again");}
        Check(d.Store()&&d.MayLeave(),"the door stays shut");
        d.AskMode();d.ChooseMode(1);d.EnterMode();d.Store();d.AutoAfr();Check(!d.Dirty()||(!d.MayLeave()&&d.OnButtons()&&d.Page()==DynoVisit::kList&&d.MayLeave()),"the door of Advanced");
        DynoVisit next(t,car,own,"x",random);Check(!next.TunerReady(),"the next visit asks again");auto worn=own;
        for(const auto& w:{wear::Wear{.9,.76,.4,.3},wear::Wear{.9,1,1,1}}){ // a broken engine: the tuner refuses, and a base map that was only tried stays out of the ECU
            wear::Put(worn,w);DynoVisit tired(t,car,worn,"x",random);Check(tired.TunerReady()&&!tired.HireTuner(99999),"worn parts: his own refusal comes first");
            tired.Move(0,-1);tired.Change(1);const auto had=own.pad82;Check(tired.Dirty()&&!tired.MayLeave()&&tired.MayLeave()&&dyno::Find(had).has_value(),"locked in with a broken engine");
            DynoVisit after(t,car,worn,"x",random);Check(!after.Dirty()&&!(after.Map()==tired.Map()),"the dropped map is in the car");tired.LoadBaseMap();Check(!tired.Dirty()||(!tired.MayLeave()&&tired.MayLeave()),"locked in with a base map");
        }
    }
    if(half==1){std::cout<<"dyno page checks passed, first half\n";return 0;}
    int low=100,high=0,most=0;
    // Every reading green is his rule; without an intercooler that is a little less than 95 %.
    const auto green=[](const DynoVisit& v){return dyno::Warnings(v.Parts(),v.Map())==0;};
    for(int k=0;k<(half==3?20:200);k++){DynoVisit w(t,car,c,"x",random);int visits=0,last=0;while(w.HireTuner(99999)){const int p=w.Map().tunerPercent;if(!visits){low=std::min(low,p);high=std::max(high,p);}Check(green(w),"the tuner leaves a warning");Check(p>=last&&p<=80,"tuner percent "+std::to_string(p));last=p;visits++;Check(visits<40,"tuner never ends");}most=std::max(most,visits);Check(last>=74||(last>=68&&w.Message().find("past my 80%")!=std::string::npos),"tuner stops at "+std::to_string(last)+" "+w.Message());}
    std::printf("tuner: first visit %d..%d %%, at most %d visits\n",low,high,most);
    DynoVisit w=[&]{for(int k=0;;k++){ // an engine whose top end he left room in: on some his 80 % has nearly all of the peak
        DynoVisit x(t,car,c,"BMW 330Ci",random);while(x.HireTuner(99999)){}DynoVisit q=x;q.NextMode();q.NextMode();if(q.Map().mode==dyno::kAggressive&&x.Last().hotPower<q.Last().hotPower*.93)return x;Check(k<60,"the tuner always gets the whole peak");}}();
    picture(w,"tuner.png");
    { // the three maps
        std::printf("w: %d %.0f / %.0f HP, base %.0f; %s\n",w.Map().mode,w.Last().hotPower,w.Last().peakPower,base,w.Message().c_str());w.Pull();Check(w.Map().mode==dyno::kNormal&&w.Map().sets&&w.Map().modes&&!w.Map().hold&&dyno::Raced(w.Map(),w.Parts())==w.Pulled(),"the car gets all of the tuner's map");
        const double normal=w.Last().hotPower;Check(!w.Flashed()&&!w.MapCards()[0].ready&&!w.MapCards()[3].ready,"maps before the first flash");
        Check(w.Map().mode==dyno::kNormal&&w.Last().hotPower==normal,"unlocking changes the map");picture(w,"maps.png");{DynoVisit q=w;q.AskMode();picture(q,"maps-new.png");}
        w.NextMode();const double eco=w.Last().hotPower;picture(w,"maps-eco.png");Check(w.Map().mode==dyno::kEco&&eco<normal*.95&&eco>normal*.7,"Eco");w.NextMode();const double hot=w.Last().hotPower;picture(w,"maps-aggressive.png");std::printf("aggressive: %.1f %%, %.0f HP, %s\n",w.Last().percent,hot,w.Message().c_str());Check(w.Map().mode==dyno::kAggressive&&hot>normal*1.05&&w.Last().percent>96,"Aggressive");w.NextMode();Check(w.Map().mode==dyno::kNormal&&w.Last().hotPower==normal,"back on Normal");
        // Pushed by hand to the best map there is: Simple holds it at 90 %, and Eco follows.
        const auto best=dyno::BestCleanMap(w.Parts(),w.Map().seed);DynoVisit pushed=w;
        const auto push=[&](DynoVisit& v){for(int z=0;z<5;z++)for(int row=0;row<3;row++){const auto& m=v.Map();const int by=row==0?best.boost10[size_t(z)]-m.boost10[size_t(z)]:row==1?best.ignition[size_t(z)]-m.ignition[size_t(z)]:best.fuel[size_t(z)]-m.fuel[size_t(z)];v.Move(0,-9);v.Move(-9,0);v.Move(z,row);for(int k=0;k<std::abs(by);k++)v.Change(by>0?1:-1);}v.Pull();};
        push(pushed);const double held=pushed.Last().hotPower;std::printf("held: %.2f %%, %.0f HP, hold %d, %s\n",pushed.Last().percent,held,pushed.Map().hold,pushed.Message().c_str());picture(pushed,"maps-held.png");
        Check(held>normal*1.01&&pushed.Last().percent<=90.01&&pushed.Last().percent>89.3&&pushed.Map().hold>0&&pushed.Map().hold>0,"Simple does not end at 90 %");
        {DynoVisit n=pushed;for(int z=0;z<5;z++){n.Move(0,-9);n.Move(-9,0);n.Move(z,1);n.Change(-1);n.Change(-1);n.Change(-1);n.Move(0,1);n.Change(3);}n.Pull();std::printf("safer: %.2f %%, hold %d, %s\n",n.Last().percent,n.Map().hold,n.Message().c_str());Check(!n.Map().hold||n.Message().find("90%")!=std::string::npos||n.Message().find("nock")!=std::string::npos,"the limit is not explained");if(n.Map().hold)picture(n,"maps-held.png");}
        {DynoVisit n=pushed;n.NextMode();const double follows=n.Last().hotPower;Check(follows>eco&&follows<held*.95,"Eco does not follow Normal: "+std::to_string(follows)+" of "+std::to_string(held));n.Move(0,-9);n.Move(0,1);n.Change(-1);Check(n.Map().mode==dyno::kNormal&&n.Map().ignition[size_t(n.Map().ignition.size()-1)]>=0,"changing Eco changes Normal");}
        // Advanced starts from Simple and goes all the way.
        DynoVisit full=pushed;full.AskMode();full.Move(1,0);full.EnterMode();const double all=full.Last().hotPower;std::printf("advanced: %.1f %%, hard %.2f\n",full.Last().percent,dyno::Hardness(full.Map()));
        Check(full.Advanced()&&full.Map().mode==dyno::kAdvanced&&!full.Map().hold&&all>held*.98&&full.Last().percent>96,"Advanced is held back: "+std::to_string(full.Last().percent));picture(full,"maps-advanced.png");
        {DynoVisit look=pushed;const std::string store=std::string(argv[2])+"/three-looks.txt";std::remove(store.c_str());dyno::SetStore(store);look.Store();look.AskMode();look.Move(1,0);look.EnterMode();look.AskMode();look.Move(-1,0);look.EnterMode();Check(!look.Dirty()&&!dyno::HasMode(look.Map(),dyno::kAdvanced),"a look at Advanced makes a map");}
        const std::string store=std::string(argv[2])+"/three-maps.txt";std::remove(store.c_str());dyno::SetStore(store);
        auto own=c;own.pad82=full.Store();Check(own.pad82&&!full.Dirty(),"storing three maps");const auto kept=full.Map();full.AskMode();Check(full.MapCards()[3].ready&&full.MapCards()[3].on&&full.MapCards()[0].ready,"the maps after the flash");picture(full,"maps-ready.png");full.EnterMode();Check(kept.sets&&dyno::Hardness(kept)==0,"a clean Advanced map has no price: "+std::to_string(dyno::Hardness(kept)));
        full.AskMode();full.Move(-1,0);full.EnterMode();Check(!full.Advanced()&&full.Last().hotPower==held&&full.Dirty()&&dyno::Hardness(full.Map())==0,"Simple after Advanced");
        dyno::SetStore(store);const auto p=DynoPartsOf(t,own);const auto read=dyno::CurrentMap(own.pad82,p);Check([&]{for(size_t k=0;k<4;k++){const auto &a=read.sets->at[k],&b=kept.sets->at[k];if(a.rows!=b.rows||a.hold!=b.hold||a.smoke!=b.smoke||a.percent!=b.percent||bool(a.tables)!=bool(b.tables)||(a.tables&&!a.tables->SameCells(*b.tables)))return false;}return read.mode==kept.mode&&read.hold==kept.hold&&read.boost10==kept.boost10;}(),"three maps from the file");
        for(int k=0;k<4;k++){dyno::Trim q;q.mode=k;const auto now=dyno::Trimmed(dyno::Raced(read,p),p,q);Check(now.mode==k&&now.ignition[2]==kept.sets->at[size_t(k)].rows[7]&&now.hold==kept.sets->at[size_t(k)].hold&&bool(now.tables)==(k==dyno::kAdvanced),"the D-pad finds another map");}
        {DynoVisit n(t,car,own,"x",random);Check(!n.Dirty()&&n.Advanced()&&std::abs(n.Last().hotPower-all)<1e-6,"the next visit");}
        // The tuner goes to Normal and leaves Advanced alone.
        {DynoVisit n(t,car,own,"x",random);n.EnterMode();n.AskMode();n.Move(-1,0);n.EnterMode();n.LoadBaseMap();const double weak=n.Last().hotPower,low=n.Percent(n.Map());const bool worked=n.HireTuner(99999);Check(worked&&n.Map().mode==dyno::kNormal&&n.Last().hotPower>=weak*.996&&n.Last().percent>low+3&&n.Last().percent<=80.5&&n.Map().sets->at[0].tables->SameCells(*kept.sets->at[0].tables),"the tuner does Normal: "+n.Message()+" "+std::to_string(weak)+" -> "+std::to_string(n.Last().hotPower)+", "+std::to_string(n.Last().percent)+" %, mode "+std::to_string(n.Map().mode));}
        // Cars from before, with one map: up to 90 % it is Normal, and one that goes further is kept whole as Advanced.
        for(const bool hard:{false,true}){auto old=hard?dyno::SetMode(kept,dyno::kNormal):dyno::SetMode(w.Map(),dyno::kNormal);old.sets.reset(),old.hold=0,old.modes=false,old.mode=dyno::kWhole;dyno::TakeOutKnock(old,p,false);auto o=c;o.pad82=dyno::Save(old);DynoVisit v2(t,car,o,"x",random);const double was=dyno::Read(p,old,5000,1).multiplier;
            std::printf("old map: %.1f %%, mode %d, %s\n",v2.Last().percent,v2.Map().mode,v2.Message().c_str());
            Check(v2.Map().sets&&v2.Dirty()==hard&&v2.Map().mode==(hard?dyno::kAdvanced:dyno::kNormal)&&v2.Map().boost10==old.boost10&&std::abs(dyno::Read(p,v2.Map(),5000,1).multiplier/was-1)<.02,"an old car's map");
            if(hard){Check(v2.Message().find("Advanced map now")!=std::string::npos&&v2.Map().sets->at[1].hold>0,"an old map above 90 %");picture(v2,"maps-old.png");}}
        dyno::SetStore({});
        std::printf("maps: eco %.0f, normal %.0f, held %.0f, advanced %.0f\n",eco,normal,held,all);
        DynoVisit fresh(t,car,c,"x",random);Check(fresh.Map().modes,"maps without the tuner");
        w.LoadBaseMap();Check(w.Map().modes,"the base map locks the maps again");
    }
    // Back to the base map (or a spoiled one) after the tuner's best: he must be able to work again.
    for(int k=0;k<(half==3?2:40);k++){DynoVisit b(t,car,c,"x",random);DynoVisit start=b;start.LoadBaseMap();while(b.HireTuner(99999)){}b.Move(0,-1);b.Change(3);Check(b.Map().revLimit100==3,"rev limit");b.LoadBaseMap();const auto m=b.Map();Check(m.boost10==start.Map().boost10&&m.ignition==start.Map().ignition&&m.fuel==start.Map().fuel&&m.revLimit100==0&&m.tunerPercent==0,"the base map is not the starting point");b.Move(0,1);if(k%2)b.Store();const double before=b.Percent(b.Map());Check(b.HireTuner(99999),"the tuner refuses after the base map: "+b.Message());
        Check(b.Percent(b.Map())>before+3&&b.Percent(b.Map())>=54,"the tuner's second go is weak: "+std::to_string(before)+" -> "+std::to_string(b.Percent(b.Map()))+" "+b.Message());
        while(b.HireTuner(99999)){}Check((b.Percent(b.Map())>=74||(b.Percent(b.Map())>=70&&b.Message().find("past my 80%")!=std::string::npos))&&green(b),"the tuner stops early: "+std::to_string(b.Percent(b.Map()))+" "+b.Message());b.Move(0,-2);const double good=b.Percent(b.Map());b.Change(-12);Check(b.Percent(b.Map())<good,"spoiling the map");}
    {DynoVisit b(t,car,c,"x",random);while(b.HireTuner(99999)){}b.LoadBaseMap();b.Move(0,-2);const auto m=b.Map();b.Change(1);Check(!(b.Map()==m),"hand tuning after the base map");}
    {DynoVisit b(t,car,c,"BMW 330Ci",random);while(b.HireTuner(99999)){}const double best=b.Percent(b.Map());b.Move(0,-1);b.Move(1,0);b.Change(1);b.Move(1,0);for(int k=1;k<=9;k++){b.Change(1);Check(dyno::Overrun(b.Map())==std::min(5*k,35)&&b.Message().find("Overrun")==0,"the overrun's steps");}b.Change(-1);b.Change(-1);b.Move(1,0);b.Change(1);b.Change(1);
     const auto m=b.Map();Check(m.hardCut==1&&m.pops==2&&m.overrun==25&&m.antilag==2,"ECU cells");Check(std::abs(b.Percent(m)-best)<.01,"antilag changed the potential");picture(b,"ecu.png");b.Pull();int cuts=0;bool was=false;for(int k=0;k<=300;k++){const bool q=b.Cutting(k/300.);cuts+=q&&!was;was=q;}Check(cuts>=4,"limiter cuts");picture(b,"limiter.png",.875);
     b.LoadBaseMap();Check(!b.Map().hardCut&&!b.Map().pops&&!b.Map().antilag,"base map keeps ECU settings");}
    // The tuner's maps do not knock on the hot engine of a race, with antilag too, and the page shows what the race will do.
    {const auto worst=[](const dyno::Parts& p,const dyno::Map& m){double k=0;for(int rpm=2500;rpm<=7000;rpm+=50)k=std::max(k,dyno::Read(p,m,rpm,dyno::RaceHeat(m)).knock);return k;};
     int corrected=0;double gained=0;
     for(int k=0;k<60;k++){DynoVisit b(t,car,c,"x",random);Check(worst(b.Parts(),b.Map())<=.5,"the first map knocks");while(b.HireTuner(99999)){Check(worst(b.Parts(),b.Map())<=.5,"the tuner's map knocks in the race");}
        Check((b.Last().percent>=74||(b.Last().percent>=70&&b.Message().find("past my 80%")!=std::string::npos))&&green(b),"a safe map is weak: "+std::to_string(b.Last().percent)+" "+b.Message());b.Move(0,-1);b.Move(3,0);b.Change(2);b.Pull();Check(b.Map().antilag==2,"antilag");double shown=0;for(const auto& z:b.Last().zones)shown=std::max(shown,z.knock);
        Check((shown>.5)==(worst(b.Parts(),dyno::Raced(b.Map(),b.Parts()))>.5),"the page hides the knock of the race");Check(!b.HireTuner(99999)&&green(b)&&b.Message().find("No charge")!=std::string::npos,"the tuner leaves the antilag's warnings: "+b.Message());
        // A tuner's map of the versions before: clean on a cold pull, knocking in the race. It is corrected, but only saved by the player.
        const auto p=b.Parts();const auto seed=uint32_t(k+1);auto old=dyno::Between(p,dyno::FactoryMap(p,seed),dyno::BestMap(p,seed),{.93,.93,.93,.93,.93});old.parts=p.Key();double cold=0;for(int i=0;i<5;i++)cold=std::max(cold,dyno::Read(p,old,p.ZoneRpm(i),0).knock);
        if(cold>1||worst(p,old)<=.6)continue;auto own=c;own.pad82=dyno::Save(old);DynoVisit q(t,car,own,"x",random);corrected++;Check(q.Dirty()&&worst(p,q.Map())<=.5&&(q.Message().find("knocked")!=std::string::npos||q.Message().find("Advanced map now")!=std::string::npos),"an old map still knocks: "+q.Message()+" "+std::to_string(worst(p,q.Map())));
        Check(*dyno::Find(own.pad82)==old,"the stored map changed by itself");Check(q.Percent(q.Map())>=q.Percent(old)-4,"the correction costs power: "+std::to_string(q.Percent(q.Map())-q.Percent(old)));gained+=q.Percent(q.Map())-q.Percent(old);if(corrected==1)picture(q,"old-map-knock.png");
        // Heavy knock was on the page all along: the player's own choice.
        auto wild=old;for(auto& i:wild.ignition)i+=6;own.pad82=dyno::Save(wild);DynoVisit r(t,car,own,"x",random);Check(!r.Dirty()||(r.Advanced()&&std::abs(r.Map().ignition[2]-wild.ignition[2])<=1),"a map tuned by hand was changed");}
     std::printf("old maps corrected: %d, %+.1f %% on average\n",corrected,corrected?gained/corrected:0);Check(corrected>5&&gained/corrected>-.5,"no old map to correct, or at a price");}
    const auto id=w.Store();Check(id&&!w.Dirty(),"store");c.pad82=id;DynoVisit again(t,car,c,"x",random);Check(again.Map()==w.Map()&&again.Last().peakPower==w.Last().peakPower,"the stored map comes back");
    {const auto from=std::chrono::steady_clock::now();for(int k=0;k<20;k++){gt2game::DynoFrame q;q.reveal=.05*k;q.rpm=w.PullRpm(q.reveal);(void)w.Draw(1,q);}
     std::printf("a page takes %.1f ms\n",std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-from).count()/20);}
    // The car's history: a number in the car, a file, and two runs in one graph.
    {namespace H=career::history;using gt2game::DynoHistory;using gt2game::RunEntry;using gt2game::FittedParts;
     const std::string file=std::string(argv[2])+"/car-history.txt";std::remove(file.c_str());H::SetStore(file);
     auto cars=std::make_unique<std::array<career::GarageCar,2>>();career::GarageCar& own=(*cars)[0];own=career::GarageCar{};own.carId=own.modelId=car;own.config=stock;
     Check(stock.word7E==0&&H::Of(own).empty(),"a new car has a history");
     H::Entry arrived;arrived.kind=H::Entry::kArrived;arrived.day=3;arrived.value=36900;H::Add(own,arrived);Check(own.config.word7E==1,"no number");
     auto sheet=std::make_unique<career::TuneSheet>();std::vector<uint8_t> scratch(0x400);career::LoadCarSheet(*sheet,own,t);career::StoreSettings(own,*sheet,t,career::BuildScratch{scratch.data()});Check(own.config.word7E==1,"the settings lose the number");
     DynoVisit first(t,car,own.config,"BMW 330Ci",random);H::Add(own,RunEntry(H::Entry::kRun,4,first.Last(),FittedParts(t,car,own.config)));
     H::Entry race;race.kind=H::Entry::kRace;race.day=5;race.position=1;race.laps=5;race.text="Trial Mountain Circuit";H::Add(own,race);
     const uint16_t number=own.config.word7E;own.config=c;own.config.pad82=0;own.config.word7E=number;Check(FittedParts(t,car,own.config)==std::vector<int>({6,9,0x1C,0x20,0x31}),"fitted parts");
     DynoVisit second(t,car,own.config,"BMW 330Ci",random);second.ShowBefore(first.Last(),"Grey: last visit, 231 HP");picture(second,"history-visit.png");H::Add(own,RunEntry(H::Entry::kParts,6,second.Last(),FittedParts(t,car,own.config)));
     while(second.HireTuner(99999)){}H::Add(own,RunEntry(H::Entry::kTuner,6,second.Last(),FittedParts(t,car,own.config)));race.position=3;race.day=7;race.text="Grand Valley Speedway";H::Add(own,race);
     auto& other=(*cars)[1];other=career::GarageCar{};other.carId=PackCarId("zbd6n");H::Add(other,arrived);Check(other.config.word7E==2&&H::Of(other).size()==1,"the second car's number");
     const auto all=H::Of(own);Check(all.size()==6,"entries");{std::ofstream cut(file,std::ios::app);cut<<"1\tzbc3n\tR\t9";}H::SetStore(file);Check(H::Of(own)==all,"the file reads back differently");
     auto swapped=own;swapped.carId=other.carId;Check(H::Of(swapped).empty(),"another car's history");
     const auto name=[&](int k){return "Part "+std::to_string(k);};DynoHistory page("BMW 330Ci",RunEntry(H::Entry::kRun,0,first.FactoryRun(),{}),all,name);
     Check(page.Entries().size()==7&&page.Selected()==6&&page.After()==5&&page.Before()==0&&page.NewParts().size()==5&&page.Removed().empty(),"the page opens on the last run");Check(page.Title(6)=="3rd, Grand Valley Speedway"&&page.Title(3)=="1st, Trial Mountain Circuit"&&page.Title(4)=="Part 49 +4"&&page.Title(2)=="First dyno run",page.Title(4)+page.Title(2));
     auto show=[&](const DynoHistory& p,const char* n){const auto px=p.Draw(943000);std::vector<uint8_t> b(px.size()*4);std::memcpy(b.data(),px.data(),b.size());WritePngRgba(std::string(argv[2])+"/"+n,1280,720,b);};show(page,"history.png");
     Check(page.MoveBefore(1)&&page.Before()==2&&page.MoveBefore(1)&&page.Before()==4&&page.MoveBefore(-1),"runs to compare with");while(page.Move(-1)){}show(page,"history-first.png");
     std::vector<H::Entry> many;for(int k=0;k<9;k++)many.insert(many.end(),all.begin(),all.end());DynoHistory longer("BMW 330Ci",all[1],many,name);show(longer,"history-long.png");H::SetStore({});}
    // Rally cars as they come: antilag without a part from the shop, and the tuner leaves it on and everything in the green.
    for(const char* id:{"efesr","z0757"})for(int level=1;level<=2;level++){
        const auto other=PackCarId(id);const auto own=*CatalogueCarConfig(t,other);DynoVisit v(t,other,own,id,random);
        v.Move(0,-9);v.Move(0,3);v.Move(-9,0);v.Move(3,0);for(int k=0;k<level;k++)v.Change(1);Check(v.Map().antilag==level,std::string(id)+": antilag "+v.Message());
        int n=0;while(v.HireTuner(99999))Check(++n<40,"the tuner never ends");
        Check(v.Map().antilag==level&&dyno::Warnings(v.Parts(),v.Map())==0,std::string(id)+": the tuner with antilag, "+v.Message());std::cout<<id<<" antilag "<<level<<": "<<int(v.Last().percent)<<" %, "<<int(v.Last().peakPower)<<" HP\n";
    }
    // With the limiter raised past the end of the disc's curve the power goes on falling: it used to turn up again there.
    for(const char* id:{"zbcdn","zbddn","zse1n","zbd0n","zbn4n"})for(int stage=0;stage<=4;stage++)for(int parts=0;parts<2;parts++){
        const auto other=PackCarId(id);auto own=*CatalogueCarConfig(t,other);const auto row=[&](int part){return career::PartRow(t,part,other);};own.computer=uint16_t(row(6));own.muffler=uint16_t(row(0x1C));
        if(stage){if(row(0x2D+stage)<=0)continue;own.turboKit=uint16_t(row(0x2D+stage));const auto r=t.Row(kTableTurboKit,own.turboKit);own.turboBoost10=r[10];own.turboSpoolRpm100=r[11];own.turboSpoolRate10=r[12];}
        if(parts)for(uint32_t i=0;i<t.RowCount(kTableEngineBalance);i++){const auto& r=t.RowAs<EngineTuneRow>(kTableEngineBalance,i);if(r.carId==other&&r.stage)own.engineBalance=uint16_t(i);}
        DynoVisit v(t,other,own,id,random);while(v.HireTuner(99999)){}v.Move(0,-9);v.Move(0,3);v.Move(-9,0);for(int k=0;k<8;k++)v.Change(1);v.Pull();
        double least=v.Last().peakPower,again=0;for(const auto& p:v.Last().cold)if(p.rpm>v.Last().powerRpm)least=std::min(least,p.power),again=std::max(again,p.power-least);
        Check(v.Last().cold.back().rpm>=v.RevLimit()-100&&again<v.Last().peakPower*.01,std::string(id)+" stage "+std::to_string(stage)+": the power climbs again by "+std::to_string(again));
        v.Change(-1);v.Change(1);const auto said=v.Message();Check(said.find("At "+std::to_string(v.RevLimit())+" rpm: ")==0&&said.find("% of the peak")!=std::string::npos,"the limiter's hint: "+said);std::cout<<id<<" stage "<<stage<<" parts "<<parts<<": "<<said<<"\n";
        if(std::string(id)=="zbcdn"&&stage==4&&parts){picture(v,"330cd-limiter.png");Check(v.Store()!=0&&!v.Dirty()&&v.Message().rfind("In the ECU. In a race: D-pad to MAP",0)==0,"flashing: "+v.Message());for(const double at:{.05,.2,.5,.85,.97}){gt2game::DynoFrame f;f.flash=at;const auto px=v.Draw(943000,f);std::vector<uint8_t> b(px.size()*4);std::memcpy(b.data(),px.data(),b.size());WritePngRgba(std::string(argv[2])+"/flash-"+std::to_string(int(at*100))+".png",1280,720,b);}}
    }
    // No ECU: no tables, no Advanced, one screw for the whole range; a map of the ECU it once had goes on as Normal.
    for(const auto& [id,stage]:{std::pair{"zpa6n",0},{"zpa6n",3},{"zct5n",0},{"zpd3n",0},{"zmc2n",0},{"zcx2n",0}})for(int calibrated=0;calibrated<2;calibrated++){
        const auto other=PackCarId(id);auto own=*CatalogueCarConfig(t,other);const std::string who=std::string(id)+" "+std::to_string(stage)+(calibrated?" calibrated":"");
        if(calibrated)own.computer=uint16_t(career::PartRow(t,6,other));
        if(stage){own.turboKit=uint16_t(career::PartRow(t,0x2D+stage,other));const auto r=t.Row(kTableTurboKit,own.turboKit);own.turboBoost10=r[10];own.turboSpoolRpm100=r[11];own.turboSpoolRate10=r[12];}
        DynoVisit v(t,other,own,id,random);const auto& p=v.Parts();Check(p.pump&&p.Mechanical()&&!v.Map().sets&&!dyno::TablesFit(p)&&!dyno::ModesFit(p),who+": it has an ECU");
        v.AskMode();Check(v.Page()==DynoVisit::kChooser,who+": no page about it");v.ChooseMode(1);if(!calibrated)picture(v,("screws-door-"+std::string(id)+std::to_string(stage)+".png").c_str());v.EnterMode();Check(v.Page()==DynoVisit::kClassic&&!v.Advanced(),who+": Advanced opens");
        for(int row:{1,2}){v.Move(0,-9);v.Move(0,row);v.Move(9,0);const auto was=v.Map();v.Change(2);const auto now=v.Map();const auto &a=row==1?was.ignition:was.fuel,&b=row==1?now.ignition:now.fuel;for(size_t z=0;z<5;z++)Check(b[z]==a[z]+2,who+": the screw bends the curve");for(int k=0;k<90;k++)v.Change(1);const auto end=v.Map();for(size_t z=1;z<5;z++)Check((row==1?end.ignition:end.fuel)[z]-(row==1?end.ignition:end.fuel)[0]==a[z]-a[0],who+": the end of the thread bends it");for(int k=0;k<200&&!(v.Map()==was);k++)v.Change(-1);}
        v.LoadBaseMap();const double safe=v.Last().peakPower;int n=0;while(v.HireTuner(99999))Check(++n<40,"the tuner never ends");std::printf("%s: safe %.0f HP, tuner %.0f HP, %.0f %%, warnings %.2f, spring %d\n",who.c_str(),safe,v.Last().peakPower,v.Last().percent,dyno::Warnings(p,v.Map()),p.springOnly);Check(n>0&&v.Last().peakPower>=safe,who+": the tuner: "+v.Message());
        for(const auto& z:v.Last().zones)Check(z.afr>=15.4&&z.exhaustTemp<=950&&z.injectorDuty<=1,who+": not green");if(!calibrated)picture(v,("screws-"+std::string(id)+std::to_string(stage)+".png").c_str());
        const auto kept=v.Map();auto drive=own;drive.pad82=v.Store();Check(drive.pad82&&!v.Dirty()&&v.Message()=="Setup saved to the car.",who+": storing");const auto run=dyno::RunningMap(drive,p);Check(run.fuel==kept.fuel&&run.ignition==kept.ignition&&run.boost10==kept.boost10,who+": it drives on something else");
        auto more=p;more.exhaust=!more.exhaust;bool saved=false;Check(dyno::CurrentMap(drive.pad82,more,1,&saved).fuel==kept.fuel&&saved,who+": new parts turned the screws");
        if(calibrated){auto ecu=p;ecu.pump=false;auto four=dyno::Together(kept,ecu,kept,nullptr,dyno::kNormal);four=dyno::SetMode(four,dyno::kEco);auto old=own;old.pad82=dyno::Save(four);const auto now=dyno::RunningMap(old,p);Check(now.fuel==kept.fuel&&now.boost10==kept.boost10&&!now.sets&&!now.tables,who+": an old map is lost");DynoVisit again(t,other,old,id,random);Check(!again.Dirty()&&again.Map().fuel==kept.fuel,who+": an old map changes on the dyno");}}
    {const auto other=PackCarId("zvg1n");DynoVisit v(t,other,*CatalogueCarConfig(t,other),"Volkswagen Golf I GTI",random);v.AskMode();v.ChooseMode(1);picture(v,"screws-door-golf.png");v.EnterMode();Check(v.Page()==DynoVisit::kClassic&&!v.Advanced(),"a carburettor opens Advanced");}
    // Diesels: the smoke map in antilag's place, pops, and the advice. With a turbo and without one.
    for(const auto& [id,name,turbo]:{std::tuple{"zpa6n","Peugeot 106 1.5 D",0},{"zpa6n","Peugeot 106 1.5 D",3},{"zct5n","Citroen C15 D",0},{"zct5n","Citroen C15 D",3},{"zbdbn","BMW diesel",0}}){
        const auto other=PackCarId(id);auto own=*CatalogueCarConfig(t,other);own.computer=uint16_t(career::PartRow(t,6,other));own.muffler=uint16_t(career::PartRow(t,0x1C,other));
        if(turbo){own.turboKit=uint16_t(career::PartRow(t,0x2D+turbo,other));const auto r=t.Row(kTableTurboKit,own.turboKit);own.turboBoost10=r[10];own.turboSpoolRpm100=r[11];own.turboSpoolRate10=r[12];}
        DynoVisit v(t,other,own,name,random);Check(v.Parts().diesel&&v.Parts().computer,"a diesel with a computer");while(v.HireTuner(99999)){}
        const bool slips=v.Parts().clutchNm>0&&v.Last().peakTorque>v.Parts().clutchNm;const auto tuned=v.Map();const double percent=v.Percent(tuned),power=v.Last().peakPower;const double warnings=dyno::Warnings(v.Parts(),tuned);
        v.Move(0,-9);v.Move(0,3);v.Move(-9,0);v.Move(1,0);v.Change(1);if(v.Parts().pump)Check(!v.Map().hardCut&&v.Message().find("governor")!=std::string::npos,"a pump has no hard cut");else Check(v.Message().find("injection chops")!=std::string::npos&&v.Map().hardCut==1&&(dyno::EcuFlags(v.Map())&1),"a diesel's hard cut: "+v.Message());
        v.Move(1,0);if(v.Parts().pump){v.Change(1);Check(!v.Map().pops&&v.Message().find("mechanical")!=std::string::npos,"a pump injects twice: "+v.Message());}
        else{for(int level=1;level<=6;level++){v.Change(1);Check(dyno::PostLevel(dyno::Overrun(v.Map()))==std::min(level,5)&&v.Message().find("Post-injection "+std::to_string(std::min(level,5)))==0,"post-injection: "+v.Message());}v.Change(-1);Check(v.Map().pops==2&&dyno::Overrun(v.Map())==25,"the old strong");}
        Check(v.Parts().pump==(std::string(id)!="zbdbn"),"which diesels have a pump");
        v.Move(1,0);
        for(int level=1;level<=2;level++){v.Change(1);Check(v.Map().smoke==level&&v.Map().antilag==0&&v.Message().find(level==1?"Light smoke map":"Strong smoke map")!=std::string::npos,"the smoke map: "+v.Message());
            v.Pull();Check((slips||v.Message().find("on purpose")!=std::string::npos)&&v.Message().find("Take some out")==std::string::npos,"the advice: "+v.Message());
            Check(v.Map().fuel==tuned.fuel&&v.Map().ignition==tuned.ignition&&v.Map().boost10==tuned.boost10,"the player's map changed");Check(std::abs(v.Last().percent-percent)<.01&&dyno::Warnings(v.Parts(),v.Map())==warnings,"Potential");
            Check(v.Last().peakPower<=power&&v.Last().peakPower>=power*.955,"its power");Check(std::any_of(v.Last().zones.begin(),v.Last().zones.end(),[](const auto& z){return z.afr<dyno::kRichDiesel;}),"the page hides the rich mixture");
            std::printf("%s turbo %d, smoke map %d: %.0f -> %.0f HP, AFR %.1f, EGT %.0f\n",id,turbo,level,power,v.Last().peakPower,v.Last().zones[2].afr,v.Last().zones[2].exhaustTemp);
            // The car on the rollers for one pull, as the dyno's screen runs it.
            gt2game::DynoSmoke smoke;double load=0,most=0;gt2game::DynoFrame frame;frame.smoke=&smoke;int step=0;
            for(double field=0;field<300;field+=2,step++){const double reveal=field/300;load+=std::clamp((reveal<.12?.25:1)-load,-.6,.3);frame.reveal=reveal;frame.rpm=v.PullRpm(reveal);smoke.Step(v.Parts(),v.Map(),{},frame.rpm,v.RevLimit(),load);most=std::max(most,double(smoke.Soot()));
                if(step==28||step==90){const auto start=std::chrono::steady_clock::now();auto px=v.Draw(943000,frame);const double ms=std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-start).count();
                    PaintCar(px,std::string(argv[1])+"/carobj/zbc3n");std::vector<uint8_t> b(px.size()*4);std::memcpy(b.data(),px.data(),b.size());WritePngRgba(std::string(argv[2])+"/smoke-"+id+std::to_string(turbo)+"-"+std::to_string(level)+"-"+std::to_string(step)+".png",1280,720,b);std::printf("  page with smoke: %.1f ms\n",ms);}}
            Check(most>(level==2?1.:.6),"no smoke on the dyno");for(int i=0;i<200;i++)smoke.Step(v.Parts(),v.Map(),{},800,v.RevLimit(),0);Check(!smoke.Any(),"the cell clears");
            // What it wears, against the same map without it.
            wear::Causes why;const auto with=wear::After({},v.Parts(),&v.Map(),{100,0},&why),without=wear::After({},v.Parts(),&tuned,{100,0});std::printf("  100 km: engine %.1f %% (%.1f), turbo %.1f %% (%.1f)\n",with.engine*100,without.engine*100,with.turbo*100,without.turbo*100);
            Check(why.smoke&&!why.lean&&with.engine>without.engine*1.5&&(!v.Parts().Turbo()||with.turbo>without.turbo*1.3),"its wear");}
        const auto kept=v.Map();v.Change(1);Check(v.Map()==kept,"beyond strong");const auto id2=v.Store();own.pad82=id2;DynoVisit again(t,other,own,name,random);Check(again.Map()==v.Map()&&again.Map().smoke==kept.smoke&&!again.Dirty(),"the saved smoke map");
        // The tuner leaves it alone.
        again.HireTuner(99999);Check(again.Map().smoke==2&&again.Map().pops==(v.Parts().pump?0:2),"the tuner took the smoke map out");}
    std::cout<<"dyno page checks passed\n";return 0;
}catch(const std::exception& e){std::cerr<<"FAIL "<<e.what()<<"\n";return 1;}}

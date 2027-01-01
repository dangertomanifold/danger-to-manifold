// The parts shop of our cars: argv[1] = the pack's assets folder, argv[2] = a folder for the pictures.
#include "../tools/gt2game/parts_page.h"
#include "game/career/tuning.h"
#include "game/sim/car_setup.h"
#include "game/sim/drivetrain.h"
#include "game/sim/race_sim.h"
#include "gt2formats/manual_swap.h"
#include "gt2formats/shift_lockout.h"
#include "gt2formats/engine_extra_art.h"
#include "gt2formats/abs_parts.h"
#include "gt2formats/vtec.h"
#include "gt2formats/pit_work.h"
#include "gt2export/png_writer.h"
#include "gt2formats/backyard_art.h"
#include "gt2formats/backyard_mods.h"
#include "gt2formats/car_info.h"
#include "gt2formats/car_wear.h"
#include "gt2formats/fuel_parts.h"
#include "gt2formats/drift_parts.h"
#include "gt2formats/gauge_parts.h"
#include "gt2formats/dyno_tune.h"
#include "gt2formats/gtmode_tables.h"
#include "gt2formats/json.h"
#include "gt2formats/png_reader.h"
#include "gt2formats/translate.h"
#include "page_canvas.h"
#include "parts_page.h"
#include <cmath>
#include <cstddef>
#include <cstring>
#include <fstream>
#include <iostream>
#include <iterator>
#include <set>
using namespace gt2;
using namespace gt2::career;
using gt2game::PartsShop;
static void Check(bool ok,const std::string& w){if(!ok)throw std::runtime_error(w);}
static std::vector<uint8_t> Bytes(const std::string& p){std::ifstream f(p,std::ios::binary);return {std::istreambuf_iterator<char>(f),{}};}
static std::vector<uint8_t> Gtdt(const std::vector<size_t>& sizes) {
    std::vector<uint8_t> file(8 + sizes.size() * 8, 0);
    std::memcpy(file.data(), "GTDT", 4);
    const auto put = [&](size_t at, uint32_t v, size_t n) { std::memcpy(file.data() + at, &v, n); };
    put(6, uint32_t(sizes.size()), 2);
    for (size_t i = 0; i < sizes.size(); i++) {
        put(8 + i * 8, uint32_t(file.size()), 4);
        put(12 + i * 8, uint32_t(sizes[i]), 4);
        file.resize(file.size() + sizes[i], 0);
    }
    return file;
}
// Every car parameter table with three zeroed rows, except NA tune row 1 (+20 %), turbo row 1 (upgrade, +50 %)
// and turbo row 2 (a stock turbo: stage 0, +50 %).
int main(int argc,char** argv){try{
    Check(argc>2,"assets folder, picture folder");const std::string dir=argv[1];const auto car=PackCarId("zbc3n");
    CareerData d{CarParamTables(Bytes(dir+"/carparam/usa_gtmode_data.dat.gz")),CarInfoDirectory({'C','A','R',0,0,0,0,0}),GtModeRaceData(Gtdt({0,0,0,2,2,2}))};d.strict=false;
    // The executable's mapping tables: empty, but for the turbo's own settings.
    d.exe.base=0x80092000u;d.exe.bytes.assign(0x1000,0);for(int i=0;i<3;i++){const uint32_t e=0x04000000u|uint32_t(10+i)<<10|uint32_t(offsetof(CarConfig,turboBoost10)+size_t(i));std::memcpy(&d.exe.bytes[0x8E4+size_t(i)*4],&e,4);}
    MenuPages names;const auto text=Bytes(dir+"/carparam/gt4_expansion.json");const auto doc=json::Parse(std::string_view(reinterpret_cast<const char*>(text.data()),text.size()));const auto& parts=doc.Require("parts");
    std::set<int> kinds;std::set<std::string> missing;
    for(size_t i=0;i<parts.Size();i++){const auto& p=parts.At(i);if(p.Require("car").AsString()!="zbc3n")continue;const int k=int(p.IntAt("kind"));if(k<0x40)kinds.insert(k);const auto pic=p.StringOr("picture","");names.SetPartText(car,k,{p.Require("name").AsString(),p.StringOr("text",""),pic});if(!std::ifstream(dir+"/carparam/parts/"+pic+".png"))missing.insert(pic);}
    for(const auto& m:missing)std::printf("no picture yet: %s\n",m.c_str());
    auto garage=std::make_unique<GarageBlock>();garage->money=1000000;
    {const std::array<uint8_t,7> fitted{};std::vector<uint8_t> scratch(0x400);Check(AppendGarageCar(*garage,car,0,*CatalogueCarConfig(d.tables,car),0,false,false,fitted.data(),d.tables,BuildScratch{scratch.data()}),"no car");}garage->currentCar=0;
    const auto pictures=[&](const std::string& n){gt2game::PartPicture o;auto raw=Bytes(dir+"/carparam/parts/"+n+".png");if(const auto built=engine_extra_art::Find(n);!built.empty())raw.assign(built.begin(),built.end());if(raw.empty())return o;const auto p=DecodePng(raw);o.width=p.width;o.height=p.height;o.px.resize(p.rgba.size()/4);std::memcpy(o.px.data(),p.rgba.data(),p.rgba.size());return o;};
    const auto open=[&](int kind){return PartsShop(*garage,0,kind,d,names,"BMW 330Ci",pictures);};
    const auto save=[&](PartsShop& s,const std::string& n){const auto px=s.Draw();std::vector<uint8_t> b(px.size()*4);std::memcpy(b.data(),px.data(),b.size());WritePngRgba(std::string(argv[2])+"/"+n,1280,720,b);};
    const auto buy=[&](PartsShop& s){const int32_t money=garage->money;const auto p=s.Parts()[size_t(s.Selected())];Check(!s.Accept()&&garage->money==money&&!s.Refused(),"bought without asking: "+s.Message());Check(s.Accept(),"not bought: "+s.Message());Check(garage->money==money-p.price&&s.Parts()[size_t(s.Selected())].fitted,"price or fitting");};
    // Every part opens a shop that lists it, with all the stages of its kind.
    const auto atIntake=[&](int k){if(k<0x1D||k>0x20)return false;const PartsShop s(*garage,0,0x78,d,names,"BMW 330Ci",{});return std::any_of(s.Parts().begin(),s.Parts().end(),[&](const auto& p){return p.kind==k;});}; // stands with the intake (engine_extras_checks.cpp)
    std::erase_if(kinds,atIntake);
    for(int k:kinds){auto s=open(k);Check(!s.Parts().empty()&&s.Parts()[size_t(s.Selected())].kind==k,"not selected: "+std::to_string(k));size_t same=0;for(int o:kinds){const auto slick=[](int t){return t>=0x28&&t<=0x2B;};same+=k>=0x25&&k<=0x2D&&k!=0x26?o==k||(slick(o)&&slick(k)):o!=0x25&&PartTuneStage(o).kind==PartTuneStage(k).kind;}const auto f=PartTuneStage(k).kind;const bool tyres=f==kTuneTyresFront||f==kTuneTyresRear;same+=f==kTuneLsd||k==0x25||k==1||f==kTuneGearbox; /* + a drift part or the hydraulic handbrake or the lockout */ if(tyres)same+=2; /* + the two widths */ Check(s.Parts().size()==same&&same<=6,"stages of "+std::to_string(k));for(const auto& p:s.Parts())Check(p.price>0||p.kind==0x68||p.kind==0x69,"price");}
    {auto s=open(0x2E);Check(s.Parts().size()==4,"four turbo kits");save(s,"shop-turbo.png");Check(!s.Move(-1)&&s.Move(1)&&s.Move(1)&&s.Move(1)&&!s.Move(1),"moving");Check(!s.Accept()&&s.Refused(),"stage 4 on stock rods");save(s,"shop-turbo-refused.png");}
    {auto s=open(9);buy(s);}
    {auto s=open(0x31);const int before=s.PowerNow();buy(s);Check(s.PowerNow()>before,"turbo without power");save(s,"shop-turbo-fitted.png");s.Move(-3);buy(s);s.Move(3);Check(!s.Parts()[3].fitted&&s.Parts()[3].owned,"owned");const int32_t money=garage->money;Check(s.Accept()&&garage->money==money&&s.Parts()[3].fitted&&!s.Parts()[0].fitted,"owned part costs again");}
    {auto s=open(0x13);Check(!s.Accept()&&s.Refused(),"weight reduction out of order");}
    {auto s=open(0x1C);Check(s.Parts().size()==3&&s.Parts()[0].stage==1&&s.Parts()[2].stage==3&&s.StageTag(s.Parts()[2])=="Stage 3","exhausts without their stage");save(s,"shop-exhaust.png");}
    {auto s=open(0x2E);Check(s.Parts()[3].stage==4,"turbo stage");}{auto s=open(6);for(const auto& p:s.Parts())Check(!p.stage,"a stage on a part that is fitted with the others: "+p.text->name);}{auto s=open(0x15);for(const auto& p:s.Parts())Check(!p.stage,"a differential is no stage");}
    {   // Every car with its own part names: one number for each stage, and the line fits in both languages.
        std::map<std::string,std::map<int,std::array<std::string,3>>> cars;for(size_t i=0;i<parts.Size();i++){const auto& p=parts.At(i);cars[p.Require("car").AsString()][int(p.IntAt("kind"))]={p.Require("name").AsString(),p.StringOr("text",""),p.StringOr("picture","")};}
        int seen=0,marked=0,wide=0;const auto& f=gt2game::page::font::kSmall;
        for(const auto& [id,own]:cars){
            const auto pid=PackCarId(id);const auto config=CatalogueCarConfig(d.tables,pid);if(!config)continue;auto one=std::make_unique<GarageBlock>();one->money=1000000;const std::array<uint8_t,7> fitted{};std::vector<uint8_t> scratch(0x400);
            if(!AppendGarageCar(*one,pid,0,*config,0,false,false,fitted.data(),d.tables,BuildScratch{scratch.data()}))continue;one->currentCar=0;seen++;
            MenuPages mine;for(const auto& [k,t]:own)mine.SetPartText(pid,k,{t[0],t[1],t[2]});const PartsShop shop(*one,0,PartsShop::kAll,d,mine,id,{});
            for(const auto& g:shop.Groups())for(auto p:g.parts){
                if(!p.stage)continue;marked++;
                for(const auto language:{lang::Language::kEnglish,lang::Language::kPolish}){
                    lang::Use(language);const std::string tag=shop.StageTag(p),name=shop.ShownName(p);size_t stages=0;for(size_t at=0;(at=(tag+" "+name).find("Stage ",at))!=std::string::npos;at++)stages++;
                    Check(stages==1,id+": two stages in "+tag+" "+name);if(gt2game::page::Canvas::Width(f,tag.empty()?name:tag+"  "+name)>450-32)wide++;Check(gt2game::page::Canvas::Width(f,name)<=450-16,id+": the name alone is too wide: "+name);
                }
                lang::Use(lang::Language::kEnglish);
            }
            if(id=="zvgdn"||id=="zsu1n"){PartsShop one2(*one,0,0x70,d,mine,id,pictures);save(one2,"shop-fuel-"+id+".png");for(const auto l:{lang::Language::kPolish,lang::Language::kEnglish}){lang::Use(l);PartsShop all(*one,0,PartsShop::kAll,d,mine,id,pictures);while(all.Groups()[size_t(all.CurrentGroup())].name!="Fuel"&&all.MoveGroup(1));save(all,"all-fuel-"+id+(l==lang::Language::kPolish?"-pl":"")+".png");}}
        }
        std::printf("stages: %d cars, %d parts, %d with the stage below the name\n",seen,marked,wide);Check(seen>100&&marked>500&&wide<marked/6,"stages of the cars");
    }
    {auto s=open(0x10);Check(s.Parts().size()==2,"two intercoolers");const int before=s.PowerNow();buy(s);Check(s.PowerNow()>before,"an intercooler without power");save(s,"shop-intercooler.png");}
    {auto s=open(0x24);save(s,"shop-suspension.png");}
    {auto s=open(1);buy(s);save(s,"shop-brakes.png");}{auto s=open(0x1D);save(s,"shop-intake.png");}
    {const auto id=PackCarId("n234n");const std::array<uint8_t,7> fitted{};std::vector<uint8_t> scratch(0x400);Check(AppendGarageCar(*garage,id,0,*CatalogueCarConfig(d.tables,id),0,false,false,fitted.data(),d.tables,BuildScratch{scratch.data()}),"no second car");
        const gt2::career::GarageCar before=gt2::career::GarageCarAt(*garage,1),ours=gt2::career::GarageCarAt(*garage,0);MarkGarageForDyno(*garage,d.tables);gt2::career::GarageCar after=gt2::career::GarageCarAt(*garage,1);Check(after.config.pad82==dyno::kNoMap,"not marked");after.config.pad82=0;after.config.torqueMultiplier100&=uint16_t(~(fuel::kSharpCams|fuel::kFuelApart));after.config.flags&=uint8_t(~vtec::kMark);/* its intake cam turns */Check(std::memcmp(&before,&after,sizeof after)==0,"marking changed a stock car");Check(std::memcmp(&ours,&gt2::career::GarageCarAt(*garage,0),sizeof ours)==0,"marking changed the 330Ci");MarkGarageForDyno(*garage,d.tables);}
    garage->money=10;{auto s=open(0x1C);Check(!s.Accept()&&s.Refused()&&garage->money==10,"no money");}
    {   // The Tuning Shop: every part of a car on one page, also of a car without its own part names.
        garage->money=1000000;garage->count=1;
        const auto all=[&](int slot,const std::string& n){return PartsShop(*garage,slot,PartsShop::kAll,d,names,n,pictures);};
        const auto count=[&](const PartsShop& s,uint32_t id){std::set<int> on;for(const auto& g:s.Groups())for(const auto& p:g.parts){Check((p.price>0||p.kind==0x40||p.kind==0x68||p.kind==0x69)&&!p.text->name.empty()&&on.insert(p.kind).second,"part "+std::to_string(p.kind));Check(!Bytes(dir+"/carparam/parts/"+p.text->picture+".png").empty()||p.text->picture.starts_with("tyre")||!backyard_art::Find(p.text->picture).empty()||!engine_extra_art::Find(p.text->picture).empty(),"no picture "+p.text->picture);}
            for(int k=0;k<0x32;k++)Check(k==0x22||on.count(k)==size_t(PartRow(d.tables,k,id)>=0&&!(k==6&&DynoPartsOf(d.tables,*CatalogueCarConfig(d.tables,id)).openEcu)),"a part is missing: "+std::to_string(k));return on.size();};
        {   // The body kits: one purchase, two bodies, and back to the stock one with the same paint.
            auto s=all(0,"BMW 330Ci");while(s.Groups()[size_t(s.CurrentGroup())].name!="Body kits")s.MoveGroup(1);const auto& car0=GarageCarAt(*garage,0);const auto paint=car0.paint;const int32_t money=garage->money;
            Check(s.Parts().size()==3&&s.Parts()[0].fitted&&!s.Parts()[1].owned,"the stock body first");s.Move(2);Check(!s.Accept()&&s.Accept(),"kit not bought");Check(garage->money==money-4500&&car0.modelId==PackCarId("zbc3s")&&s.Parts()[2].fitted,"Maxton");save(s,"tuning-kits.png");
            s.Move(-1);Check(s.Accept()&&car0.modelId==PackCarId("zbc3r")&&garage->money==money-4500,"M-Tech");s.Move(-1);Check(s.Accept()&&car0.modelId==car&&car0.paint==paint&&s.Parts()[0].fitted&&s.Parts()[1].owned,"back to stock");}
        auto s=all(0,"BMW 330Ci");count(s,car);save(s,"tuning-330.png");
        const auto to=[&](PartsShop& s,const std::string& g){for(size_t i=0;i<s.Groups().size();i++,s.MoveGroup(1))if(s.Groups()[size_t(s.CurrentGroup())].name==g)return;throw std::runtime_error("no group "+g);};
        const auto fit=[&](PartsShop& s){s.Accept();Check(s.Accept()&&s.Parts()[size_t(s.Selected())].fitted,"not fitted: "+s.Message());};
        to(s,"Tyres");s.Move(3);fit(s);save(s,"tuning-tyres.png");Check(!s.Parts()[0].fitted,"two sets of tyres");
        to(s,"Suspension");Check(!s.Parts()[0].fitted||s.Parts()[0].owned,"tyres taken for a suspension");to(s,"Tyres");Check(s.Parts()[3].fitted,"tyres forgotten");
        {   // The gauges: bought once, on and off for free, and the other parts leave them alone.
            {auto none=all(0,"BMW 330Ci");to(none,"Electronics");for(const auto& p:none.Parts())Check(p.kind!=0x62,"the boost controller is still sold");}fuel::FitController(GarageCarAt(*garage,0).config,true);fuel::FitController(GarageCarAt(*garage,0).config,false);auto s=all(0,"BMW 330Ci");to(s,"Electronics");Check(s.Parts()[0].kind==6&&s.Parts()[1].kind==0x62&&s.Parts()[1].owned,"who has bought one keeps it");s.Move(2);auto& c=GarageCarAt(*garage,0);const auto config=c.config;const int32_t money=garage->money;Check(config.byte7B==0&&s.Parts().size()>=4&&s.Parts()[2].kind==0x60&&s.Parts()[3].kind==0x61&&DynoPartsOf(d.tables,config).Turbo(),"two gauges");save(s,"tuning-gauges.png");
            fit(s);Check(gauges::Fitted(c.config.byte7B,gauges::kBoost)&&!gauges::Owned(c.config.byte7B,gauges::kMixture)&&garage->money==money-250,"boost gauge");s.Move(1);fit(s);Check(garage->money==money-550&&s.Parts()[2].fitted,"mixture gauge");save(s,"tuning-gauges-fitted.png");
            Check(s.Accept()&&!s.Parts()[3].fitted&&s.Parts()[3].owned&&s.Accept()&&s.Parts()[3].fitted&&garage->money==money-550,"off and on again");
            auto same=c.config;same.byte7B=0;Check(std::memcmp(&same,&config,sizeof same)==0,"a gauge changed the car");
            const auto kept=c.config.byte7B;to(s,"Brakes");s.Move(1);fit(s);auto w=wear::Of(c.config);w.oil=.5;wear::Put(c.config,w);Check(c.config.byte7B==kept,"a part took the gauges off");
            for(const uint8_t low:{0,3,15})for(const uint8_t g:{gauges::kBoost,gauges::kMixture}){const auto on=gauges::With(low,g,true),off=gauges::With(on,g,false);Check((on&15)==low&&(off&15)==low&&gauges::Fitted(on,g)&&!gauges::Fitted(off,g)&&gauges::Owned(off,g)&&!gauges::Owned(on,g==gauges::kBoost?gauges::kMixture:gauges::kBoost),"gauge bits");}
            {   // The boost controller.
                const auto was=c.config;const int32_t cash=garage->money;to(s,"Electronics");s.Move(1);Check(s.Parts()[1].kind==0x62&&s.Parts()[1].owned,"no boost controller");Check(s.Accept(),"refit");Check(fuel::ControllerFitted(c.config)&&garage->money==cash&&s.Parts()[1].fitted,"boost controller");save(s,"tuning-ebc.png");
                Check(s.Accept()&&!fuel::ControllerFitted(c.config)&&fuel::ControllerOwned(c.config)&&s.Accept()&&fuel::ControllerFitted(c.config)&&garage->money==cash,"off and on again");auto same=c.config;same.torqueMultiplier100=was.torqueMultiplier100;Check(std::memcmp(&same,&was,sizeof same)==0&&fuel::Fitted(c.config,0)==fuel::Fitted(was,0),"the controller changed the car");to(s,"Brakes");}
            garage->money=10;c.config.byte7B=0;auto poor=all(0,"BMW 330Ci");to(poor,"Electronics");poor.Move(2);Check(!poor.Accept()&&poor.Refused()&&c.config.byte7B==0&&garage->money==10,"a gauge on credit");garage->money=1000000;}
        {   // The drift parts: in their departments, bought once, on and off for free, for rear-driven cars only.
            auto& c=GarageCarAt(*garage,0);const auto config=c.config;const int32_t money=garage->money;c.config.byte7B=0;
            auto diff=open(0x15),legs=open(0x25);Check(diff.Parts().back().text->name=="Welded Differential"&&legs.Parts().back().text->name=="Steering Angle Kit","no drift parts behind the tiles");
            while(diff.Move(1));while(legs.Move(1));const int32_t price=diff.Parts().back().price,kit=legs.Parts().back().price;std::printf("welded differential Cr %d, steering angle kit Cr %d\n",int(price),int(kit));Check(price>=250&&kit>=1900,"prices");save(diff,"shop-welded.png");
            fit(diff);Check(drift::Fitted(c.config.byte7B,drift::kWelded)&&!drift::Owned(c.config.byte7B,drift::kAngleKit)&&garage->money==money-price,"not welded");fit(legs);Check(garage->money==money-price-kit,"no kit");save(legs,"shop-steering-kit.png");
            const auto kept=c.config.byte7B;auto g=all(0,"BMW 330Ci");to(g,"Electronics");g.Move(2);fit(g);Check((c.config.byte7B&15)==kept,"a gauge took the drift parts off");count(g,car);to(g,"Suspension");save(g,"tuning-drift.png");
            Check(diff.Accept()&&!drift::Fitted(c.config.byte7B,drift::kWelded)&&drift::Owned(c.config.byte7B,drift::kWelded)&&diff.Accept()&&drift::Fitted(c.config.byte7B,drift::kWelded),"on and off");
            // Only one differential is on the car: another one sends the welded one to the garage, and back for free.
            const auto on=[&]{int n=0;for(const auto& p:diff.Parts())n+=p.fitted;return n;};Check(on()==1,"two differentials on the car");while(diff.Move(-1));fit(diff);
            Check(on()==1&&diff.Parts()[0].fitted&&!drift::Fitted(c.config.byte7B,drift::kWelded)&&drift::Owned(c.config.byte7B,drift::kWelded)&&drift::Fitted(c.config.byte7B,drift::kAngleKit),"the welded differential stayed");
            while(diff.Move(1));Check(diff.Accept()&&on()==1&&drift::Fitted(c.config.byte7B,drift::kWelded),"not welded again");while(diff.Move(-1));Check(diff.Accept()&&on()==1&&diff.Parts()[0].fitted,"the owned differential did not come back");
            c.config=config;garage->money=money;}
        {   // The hydraulic handbrake: with the brakes, for every car, bought once, on and off, and nothing else of the car changes.
            auto& c=GarageCarAt(*garage,0);const auto config=c.config;const int32_t money=garage->money;
            {auto s=open(1);Check(s.Parts().back().text->name=="Milwood Hydraulic Handbrake"&&s.Parts().back().price==200&&!s.Parts().back().owned,"no hydraulic handbrake with the brakes");}
            auto s=open(1);while(s.Move(1));save(s,"shop-hydro.png");fit(s);Check(drift::HydroFitted(c.config)&&garage->money==money-200,"not fitted");save(s,"shop-hydro-fitted.png");
            auto same=c.config;same.flags=config.flags;Check(!std::memcmp(&same,&config,sizeof same),"the lever changed the car");
            const auto flags=c.config.flags;auto g=all(0,"BMW 330Ci");to(g,"Brakes");Check(g.Parts().back().fitted,"not in the list");for(int k:{1,2,6}){auto o=open(k);while(o.Move(-1));if(!o.Parts()[0].fitted&&!o.Parts()[0].owned)fit(o);}MarkGarageForDyno(*garage,d.tables);Check(drift::HydroFitted(c.config)&&(c.config.flags&12)==(flags&12),"another part took the lever off");
            Check(s.Accept()&&!drift::HydroFitted(c.config)&&drift::HydroOwned(c.config)&&s.Accept()&&drift::HydroFitted(c.config),"on and off");
            c.config=config;garage->money=money;}
        const auto fuelCar=[&](const char* n){ // a fresh car in the first place
            const auto id=PackCarId(n);const std::array<uint8_t,7> none{};std::vector<uint8_t> scratch(0x400);garage->count=0;garage->money=1000000;Check(AppendGarageCar(*garage,id,0,*CatalogueCarConfig(d.tables,id),0,false,false,none.data(),d.tables,BuildScratch{scratch.data()}),"no car");MarkGarageForDyno(*garage,d.tables);};
        {   // The ABS kit: only for a car made without, bought once, on and off, and nothing else of the car changes.
            const auto kept=std::make_unique<GarageBlock>(*garage);
            const auto has=[&](PartsShop& s){for(const auto& p:s.Parts())if(p.kind==0x67)return true;return false;};
            fuelCar("gb28n");{PartsShop s(*garage,0,1,d,names,"BMW 328i",pictures);Check(!has(s),"an ABS kit for a car with ABS");}
            fuelCar("tlvon");auto& c=GarageCarAt(*garage,0);const auto config=c.config;const int32_t money=garage->money;
            {PartsShop s(*garage,0,1,d,names,"Corolla Levin",pictures);Check(has(s)&&!gt2::abs::Has(d.tables,c.config),"no ABS kit with the brakes");while(s.Parts()[size_t(s.Selected())].kind!=0x67&&s.Move(1));const int32_t price=s.Parts()[size_t(s.Selected())].price;std::printf("ABS kit $%d\n",int(price));save(s,"shop-abs.png");fit(s);
             Check(gt2::abs::KitFitted(c.config)&&gt2::abs::Has(d.tables,c.config)&&garage->money==money-price,"no ABS after buying it");save(s,"shop-abs-fitted.png");
             auto same=c.config;same.tcsLevel=config.tcsLevel;Check(!std::memcmp(&same,&config,sizeof same),"the kit changed the car");
             for(int k:{1,2,0}){PartsShop o(*garage,0,k,d,names,"Corolla Levin",pictures);if(!o.Parts().empty()&&!o.Parts()[0].fitted)fit(o);}Check(gt2::abs::KitFitted(c.config),"another part took the ABS off");
             Check(s.Accept()&&!gt2::abs::KitFitted(c.config)&&gt2::abs::KitOwned(c.config)&&s.Accept()&&gt2::abs::KitFitted(c.config),"on and off");}
            auto g=all(0,"Corolla Levin");to(g,"Brakes");save(g,"tuning-abs.png");*garage=*kept;}
        {   // The downshift lockout: for cars with a clutch pedal, bought once, on and off, and nothing else of the car changes, nor do the parts that share its word.
            const auto kept=std::make_unique<GarageBlock>(*garage);namespace lockout=gt2::lockout;
            const auto has=[&](PartsShop& s){for(const auto& p:s.Parts())if(p.kind==0x6C)return true;return false;};
            for(const char* id:{"z0812","z0798"}){bool there=true;try{fuelCar(id);}catch(const std::exception&){there=false;}if(there&&garage->count){PartsShop s(*garage,0,13,d,names,"with a computer",pictures);Check(!has(s),std::string("a lockout for ")+id);std::printf("no lockout for %s\n",id);}}
            fuelCar("tlvon");auto& c=GarageCarAt(*garage,0);gt2::extras::Fit(c.config,gt2::extras::kPump,true);const auto config=c.config;const int32_t money=garage->money;
            {PartsShop s(*garage,0,13,d,names,"Corolla Levin",pictures);Check(has(s)&&!lockout::Owned(c.config),"no lockout with the gearboxes");while(s.Parts()[size_t(s.Selected())].kind!=0x6C&&s.Move(1));const int32_t price=s.Parts()[size_t(s.Selected())].price;std::printf("lockout $%d\n",int(price));save(s,"shop-lockout.png");fit(s);
             Check(lockout::Fitted(c.config)&&garage->money==money-price,"not fitted");save(s,"shop-lockout-fitted.png");
             auto same=c.config;same.engineWord=config.engineWord;Check(!std::memcmp(&same,&config,sizeof same),"the lockout changed the car");
             Check(gt2::extras::Fitted(c.config,gt2::extras::kPump)&&gt2::extras::AllFitted(c.config)==gt2::extras::AllFitted(config)&&gt2::extras::SoundIdOf(d.tables,c.config)==gt2::extras::SoundIdOf(d.tables,config),"the pump or the sound changed");
             for(int k:{13,7,3}){PartsShop o(*garage,0,k,d,names,"Corolla Levin",pictures);if(!o.Parts().empty()&&!o.Parts()[0].fitted)fit(o);}MarkGarageForDyno(*garage,d.tables);Check(lockout::Fitted(c.config),"another part took the lockout off");
             Check(s.Accept()&&!lockout::Fitted(c.config)&&lockout::Owned(c.config)&&s.Accept()&&lockout::Fitted(c.config)&&gt2::extras::Fitted(c.config,gt2::extras::kPump),"on and off");}
            auto g=all(0,"Corolla Levin");to(g,"Gearbox");save(g,"tuning-lockout.png");*garage=*kept;}
        {   // The manual conversion: first in the gearboxes of an automatic, and nothing else there goes on before it. It comes off again, and another gearbox with it.
            const auto kept=std::make_unique<GarageBlock>(*garage);namespace manual=gt2::manual;int sold=0,without=0;std::string plain;
            const auto at=[&](PartsShop& s,int kind){while(s.Move(-1));while(s.Parts()[size_t(s.Selected())].kind!=kind)if(!s.Move(1))return false;return true;};
            for(const char* id:{"tlvon","z0812"}){bool there=true;try{fuelCar(id);}catch(const std::exception&){there=false;}if(there&&garage->count){PartsShop s(*garage,0,13,d,names,"a manual",pictures);Check(!at(s,0x6D),std::string("a conversion for ")+id);}}
            for(const char* id:{"ssv4n","acosn","n284n","t2lgn","z0079","z0319","z1031","zbq7n"}){bool there=true;try{fuelCar(id);}catch(const std::exception&){there=false;}if(!there||!garage->count)continue;
                auto& c=GarageCarAt(*garage,0);garage->money=900000;const auto gears=d.tables.RowAs<gt2::GearboxRow>(gt2::kTableGearbox,c.config.gearbox).gearCount;
                PartsShop s(*garage,0,14,d,names,id,pictures);if(gears<3){Check(!at(s,0x6D),"a CVT");without++;continue;}
                Check(!s.Parts().empty()&&s.Parts()[0].kind==0x6D&&s.Selected()==0&&!manual::Owned(c.config)&&!manual::Converted(d.tables,c.config),std::string("no conversion first: ")+id);sold++;
                int other=0;for(int k:{15,14,13})if(at(s,k))other=k;if(!other){std::printf("%s: no other gearbox\n",id);continue;}
                const auto config=c.config;const int32_t money=garage->money;Check(at(s,other)&&!s.Accept()&&!s.Accept()&&garage->money==money&&!std::memcmp(&config,&c.config,sizeof config),"a gearbox without the conversion");if(sold==1)save(s,"shop-manual-first.png");
                if(at(s,0x6C))Check(!s.Accept()&&!s.Accept()&&garage->money==money,"a lockout without the conversion");
                Check(at(s,0x6D),"where");const int32_t price=s.Parts()[0].price;if(sold==1){save(s,"shop-manual.png");lang::Use(lang::Language::kPolish);save(s,"shop-manual-pl.png");lang::Use(lang::Language::kEnglish);}std::printf("%s: %d gears, conversion $%d\n",id,gears,int(price));fit(s);
                Check(manual::Fitted(c.config)&&garage->money==money-price,"not converted");if(sold==1)save(s,"shop-manual-fitted.png");auto same=c.config;same.engineWord=config.engineWord;gt2::wear::Put(same,gt2::wear::Of(config));Check(d.tables.RowAs<gt2::GearboxRow>(gt2::kTableGearbox,same.gearbox).stage==0,"the gears changed");
                Check(at(s,other),"where");fit(s);Check(manual::OtherGearbox(d.tables,c.config)&&manual::Fitted(c.config),"another gearbox");
                Check(at(s,0x6D)&&s.Accept()&&!manual::Converted(d.tables,c.config)&&manual::Owned(c.config)&&c.config.gearbox==config.gearbox,"back to the automatic");
                Check(at(s,other)&&!s.Accept(),"bought, but for a manual");Check(at(s,0x6D)&&s.Accept()&&manual::Fitted(c.config)&&at(s,other)&&s.Accept()&&manual::OtherGearbox(d.tables,c.config),"on again, for free");
                c.config.engineWord=config.engineWord;Check(manual::Converted(d.tables,c.config)&&!manual::Owned(c.config),"a car from before");MarkGarageForDyno(*garage,d.tables);Check(manual::Fitted(c.config),"a gearbox from before the conversion");}
            std::printf("conversions: %d cars, %d without\n",sold,without);Check(sold>0,"no automatic");*garage=*kept;}
        {   // Carburettors: the shop says that they pop.
            const auto kept=std::make_unique<GarageBlock>(*garage);
            for(size_t i=0;i<parts.Size();i++)if(const auto& p=parts.At(i);p.Require("car").AsString()=="zvg1n")names.SetPartText(PackCarId("zvg1n"),int(p.IntAt("kind")),{p.Require("name").AsString(),p.StringOr("text",""),p.StringOr("picture","")});
            fuelCar("zvg1n");PartsShop webers(*garage,0,0x1F,d,names,"Golf I GTI",pictures);save(webers,"shop-webers.png");
            fuelCar("z0279");PartsShop mikuni(*garage,0,0x1D,d,names,"240ZG",pictures);save(mikuni,"shop-carburettors.png");
            *garage=*kept;}
        {   // Fuel and ignition: what they give on a perfect map, on and off, and nothing else of the car changes.
            const auto kept=std::make_unique<GarageBlock>(*garage);
            const auto shop=[&](int kind){return PartsShop(*garage,0,kind,d,names,"car",pictures);};
            const auto tuned=[&](const PartsShop::Part& p){Check(p.gain.has_value(),"no gain counted");return double(p.gain->tuned.ps)/p.gain->nowTuned.ps;};
            fuelCar("zbc3n");auto& c=GarageCarAt(*garage,0);
            {auto s=shop(0x70);Check(s.Parts().size()==2&&std::abs(tuned(s.Parts()[0])-1)<.002&&s.Parts()[0].gain->fitted==s.Parts()[0].gain->now,"injectors give a stock engine power");save(s,"fuel-stock.png");}
            {auto s=shop(0x74);const double g=tuned(s.Parts()[0]);std::printf("plugs, stock 330Ci: %+.1f%%\n",g*100-100);Check(g>1&&g<1.03,"plugs, stock");save(s,"ignition-stock.png");Check(s.Parts().size()==2&&std::abs(tuned(s.Parts()[1])-g)<.004,"coils help an engine without a turbo");}
            {auto t=shop(0x2E);fit(t);auto e=shop(6);fit(e);}
            const auto config=c.config;const int32_t money=garage->money;const int power=shop(0x70).PowerNow();
            auto s=shop(0x70);const double g=tuned(s.Parts()[0]);std::printf("injectors, 330Ci turbo 1: %+.1f%%\n",g*100-100);Check(g>1.03&&g<1.3,"injectors, turbo 1");save(s,"fuel-turbo1.png");
            {const auto part=*s.Parts()[0].gain;auto m=dyno::BestMap(DynoPartsOf(d.tables,c.config),0);m.parts=DynoPartsOf(d.tables,c.config).Key();c.config.pad82=dyno::Save(m);
                fit(s);Check(garage->money==money-1200&&fuel::Fitted(c.config,fuel::kFuel)==1&&!fuel::Fitted(c.config,fuel::kIgnition)&&DynoPartsOf(d.tables,c.config).fuel==1,"bought");
                bool saved=true;const auto parts=DynoPartsOf(d.tables,c.config);(void)dyno::CurrentMap(c.config.pad82,parts,0,&saved);Check(!saved,"the old map still runs");
                m=dyno::BestMap(parts,0);m.parts=parts.Key();c.config.pad82=dyno::Save(m);Check(std::abs(shop(0x70).PowerNow()-part.tuned.ps)<=1,"not the promised power: "+std::to_string(shop(0x70).PowerNow())+" of "+std::to_string(part.tuned.ps));save(s,"fuel-fitted.png");}
            auto i=shop(0x74);std::printf("plugs, 330Ci turbo 1: %+.1f%%\n",tuned(i.Parts()[0])*100-100);fit(i);Check(fuel::Fitted(c.config,fuel::kIgnition)==1&&fuel::Fitted(c.config,fuel::kFuel)==1&&garage->money==money-1500,"both groups");
            {auto e=shop(0x1C);fit(e);auto y=shop(0x2A);fit(y);std::vector<uint8_t> scratch(0x400);MarkGarageForDyno(*garage,d.tables);Check(fuel::Fitted(c.config,fuel::kIgnition)==1&&fuel::Fitted(c.config,fuel::kFuel)==1,"another part took them off");}
            {auto o=shop(0x70);o.Move(1);o.Move(-1);Check(o.Accept()&&!o.Parts()[0].fitted&&o.Parts()[0].owned&&garage->money>0&&fuel::Fitted(c.config,fuel::kFuel)==0,"off");const int32_t paid=garage->money;Check(o.Accept()&&o.Parts()[0].fitted&&garage->money==paid,"on again for free");o.Move(1);fit(o);Check(garage->money==paid-2200&&!o.Parts()[0].fitted&&o.Parts()[0].owned,"stage 2");}
            for(int f=0;f<3;f++)for(int p=0;p<3;p++){CarConfig x=config;x.pad82=dyno::kNoMap;if(f)fuel::Fit(x,fuel::kFuel,f);if(p)fuel::Fit(x,fuel::kIgnition,p);Check(fuel::Fitted(x,fuel::kFuel)==f&&fuel::Fitted(x,fuel::kIgnition)==p,"bits");auto y=x;fuel::Fit(y,fuel::kFuel,0),fuel::Fit(y,fuel::kIgnition,0);Check(DynoPartsOf(d.tables,y)==DynoPartsOf(d.tables,config),"stock parts back");
                sim::CarParams a{},b{};auto xx=x,cc=config;cc.pad82=dyno::kNoMap;BuildMenuRecord(d.tables,xx,a),BuildMenuRecord(d.tables,cc,b);Check(a.torqueMultiplier1000==b.torqueMultiplier1000,"the original reads the parts as a multiplier");}
            {CarConfig rival=config;rival.flags|=1,rival.torqueMultiplier100=250;Check(!DynoPartsOf(d.tables,rival).fuel&&!DynoPartsOf(d.tables,rival).plugs,"a rival's multiplier taken for parts");}
            {   // The stock coils of the biggest turbo misfire above 1.2 bar: the page says so, the tuner stays below, strong coils bring it back.
                fuelCar("zbc3n");{auto e=shop(6);fit(e);for(int k:{7,8,9}){auto r=shop(k);while(!r.Parts().empty()&&r.Parts()[size_t(r.Selected())].kind!=k)r.Move(1);if(!r.Parts().empty())fit(r);}auto t=shop(0x31);while(t.Parts()[size_t(t.Selected())].kind!=0x31)t.Move(1);fit(t);auto x=shop(0x10);fit(x);auto i=shop(0x70);fit(i);}
                auto& big=GarageCarAt(*garage,0).config;const auto weak=DynoPartsOf(d.tables,big);auto fixed=big;fuel::Fit(fixed,fuel::kIgnition,2);const auto strong=DynoPartsOf(d.tables,fixed);
                Check(weak.WeakSpark()&&!strong.WeakSpark(),"which coils are weak");const auto old=dyno::BestMap(strong,0);
                const auto sparks=[&](const dyno::Parts& p,const dyno::Map& m){double worst=0;for(int z=0;z<dyno::kZones;z++)worst=std::max(worst,dyno::Read(p,m,p.ZoneRpm(z),1).misfire);return worst;};
                Check(sparks(weak,old)>.03&&dyno::Warnings(weak,old)>0&&sparks(strong,old)==0,"no misfires at full boost");const auto safe=dyno::SafeMap(weak,0,0);Check(sparks(weak,safe)<1e-6&&dyno::Warnings(weak,safe)==0&&dyno::Warnings(strong,dyno::SafeMap(strong,0,0))==0&&sparks(weak,dyno::BaseMap(weak,0))<1e-6,"the tuner's map misfires: "+std::to_string(sparks(weak,safe))+" "+std::to_string(dyno::Warnings(weak,safe))+" "+std::to_string(dyno::Warnings(strong,dyno::SafeMap(strong,0,0)))+" "+std::to_string(sparks(weak,dyno::BaseMap(weak,0))));
                auto i=shop(0x74);const double g=tuned(i.Parts()[1]);std::printf("coils, 330Ci turbo 4: %+.1f%%\n",g*100-100);Check(g>1.05&&g<1.2,"coils, turbo 4");i.Move(1);save(i,"ignition-turbo4.png");const int32_t paid=garage->money;fit(i);Check(garage->money==paid-1800&&fuel::Fitted(big,fuel::kIgnition)==2,"coils bought");}
            (void)power;
            fuelCar("zhc3n");{auto e=shop(0x70);Check(e.Parts().size()==1&&e.Parts()[0].text->name.starts_with("Faucet"),"a pump for small carburettors");save(e,"fuel-carburettor.png");auto p=shop(0x74);Check(p.Parts().size()==2&&p.Parts()[1].text->name.starts_with("MSG")&&p.Parts()[0].text->name.starts_with("Lumenation")&&tuned(p.Parts()[0])>=1,"Lumenition");save(p,"ignition-carburettor.png");fit(p);}
            fuelCar("z0948");{auto t=shop(0x2E);if(!t.Parts().empty()){fit(t);auto p=shop(0x74);Check(p.Parts().size()==2&&p.Parts()[1].text->name.starts_with("MSG"),"a coil for a carburettor turbo");p.Move(1);save(p,"ignition-msd.png");}}
            fuelCar("zpa6n");{auto e=shop(0x74);Check(e.Parts().size()==1&&e.Parts()[0].text->name.starts_with("Borshch Glow"),"glow plugs");save(e,"ignition-diesel.png");auto t=shop(0x2E);fit(t);for(int k:{0x1D,0x1E,0x1F,0x1C}){auto more=shop(k);if(PartRow(d.tables,k,PackCarId("zpa6n"))>=0)fit(more);}backyard::FitScrew(GarageCarAt(*garage,0).config,true);auto p=shop(0x70);const double x=tuned(p.Parts()[0]);std::printf("nozzles, Peugeot 106 turbo 1: %+.1f%%\n",x*100-100);Check(x>1.02&&x<1.4,"nozzles");save(p,"fuel-diesel.png");}
            fuelCar("n234n");{auto t=shop(0x2E);if(!t.Parts().empty()){fit(t);auto p=shop(0x70);std::printf("injectors, a car of the disc, turbo 1: %+.1f%%, plugs %+.1f%%\n",tuned(p.Parts()[0])*100-100,tuned(shop(0x74).Parts()[0])*100-100);Check(tuned(p.Parts()[0])>=.999,"injectors take power");}}
            fuelCar("zbc3n");{auto a=all(0,"BMW 330Ci");to(a,"Fuel");save(a,"tuning-fuel.png");}
            *garage=*kept;
        }
        const auto add=[&](const char* n){const auto id=PackCarId(n);const std::array<uint8_t,7> none{};std::vector<uint8_t> scratch(0x400);Check(AppendGarageCar(*garage,id,0,*CatalogueCarConfig(d.tables,id),0,false,false,none.data(),d.tables,BuildScratch{scratch.data()}),"no car");MarkGarageForDyno(*garage,d.tables);return id;};
        const auto disc=add("n234n");auto t=all(1,"Nissan Skyline GT-R");Check(count(t,disc)>30,"few parts for a car of the disc");to(t,"Turbo");save(t,"tuning-disc.png");const int before=t.PowerNow();fit(t);Check(t.PowerNow()>before,"turbo without power");to(t,"Weight");t.Move(1);Check(!t.Accept()&&t.Refused()&&t.Message().find("Stage 1")!=std::string::npos,"order of the weight stages: "+t.Message());
        size_t without=0,cars=0;for(size_t i=0;i<d.tables.RowCount(kCarCatalogueTable);i++){uint32_t id=0;std::memcpy(&id,d.tables.Row(kCarCatalogueTable,i).data(),4);if(!id||!CatalogueCarConfig(d.tables,id))continue;Check(CatalogueCarConfig(d.tables,id)->byte7B==0,"byte7B is not free");Check(CatalogueCarConfig(d.tables,id)->torqueMultiplier100==0&&!(CatalogueCarConfig(d.tables,id)->flags&1),"the fuel parts' byte is not free");garage->count=1;add(UnpackCarId(id).c_str());auto u=all(1,"car");cars++;if(!count(u,id))without++;u.Draw();}
        std::printf("tuning shop: %zu cars, %zu without parts\n",cars,without);
    }
    {   // A worn turbo in the race's engine: less and less boost, none from a dead one, and the pits bring all of it back.
        int cars=0,twins=0;double worst=0,over=0;
        const auto check=[&](const std::string& name,CarConfig fresh,bool print){
            const auto parts=DynoPartsOf(d.tables,fresh);const auto map=dyno::RunningMap(fresh,parts);
            struct Engine{sim::CarBody body{};sim::CarParams params{};};
            const auto build=[&](double turbo){auto e=std::make_unique<Engine>();auto c=fresh;wear::Put(c,{0,0,turbo,0});e->params=BuildCarParams(d.tables,c,CarBodyDimensions{});sim::SetupEngine(e->body,e->params,0);return e;};
            // At the engine speed where it blows most: a small turbo that comes late also fades later.
            const auto gauge=[&](const Engine& e){int most=0;for(int k=0;k<e.params.torquePointCount;k++){const auto r=int16_t(e.params.torqueRpm100[k]*100);most=std::max(most,int(sim::BoostMultiplier(e.body,r,r)));}return most/4096.0-1;};
            const auto good=build(0);const int count=good->params.torquePointCount;const int rpm=good->params.torqueRpm100[count-2]*100;const double full=gauge(*good);
            if(good->body.boostCap==0){if(print)std::printf("  %s: no turbo, boost10 %d cap %d stage %d\n",name.c_str(),int(good->params.turboBoost10),int(good->params.turboBoostCap10),parts.turboStage);return;}cars++;twins+=good->body.turboBoost[1]!=0;if(print)std::printf("  %s: turbo wear, highest boost, torque at %d rpm:",name.c_str(),rpm);
            double before=1e9;
            for(const double w:{0.,.2,.4,.6,.8,1.}){
                const auto e=build(w);const double boost=gauge(*e),share=e->body.engineTorqueYs[count-2]/double(good->body.engineTorqueYs[count-2]);
                Check(e->body.boostCap==good->body.boostCap,"the gauge is gone");if(w<=.2)Check(share==1&&boost==full,"20 % of wear is felt: "+name);else Check(boost<before,"no less boost: "+name);if(w==1)Check(std::abs(boost)<.002,"a dead turbo blows: "+name);
                before=boost;if(print)std::printf("  %.0f%% %.2f %.0f%%",w*100,boost,share*100);
                wear::PitCar pit{{0,0,w,0},parts,map,300,20000,1000000};const wear::PitCrew crew(pit);const auto gain=crew.Gains(4);
                sim::RaceSim::PitWork work;work.clutch=int(std::lround(gain.clutch*4096));work.spoolRpm=gain.spoolRpm,work.boost=int(std::lround(gain.boost*4096));
                for(size_t i=0;i<16;i++)work.torque[i]=int(std::lround(crew.PowerGain(4,e->body.engineTorqueXs[i]*60/4096.0)*4096));
                std::array<int,16> worn{};std::copy_n(e->body.engineTorqueYs,16,worn.begin());
                sim::RaceSim::Refit(e->body,e->params,work);
                Check(e->body.turboBoost[0]==good->body.turboBoost[0]&&e->body.turboBoost[1]==good->body.turboBoost[1]&&std::abs(e->body.turboSpoolRpm[0]-good->body.turboSpoolRpm[0])<=0&&e->body.turboCoefficient[0]==good->body.turboCoefficient[0],"the boost after the pits: "+name);
                // The torque comes back but for the rounding of the worn car's figures, which are whole numbers.
                // Past the peak the fall was stretched from the worn car's own peak, which stands elsewhere: a little more room there.
                const auto peak=[&](const auto& ys){int at=0;for(int i=1;i<count;i++)if(double(ys[i])*good->body.engineTorqueXs[i]>double(ys[at])*good->body.engineTorqueXs[at])at=i;return at;};
                const auto top=good->params.reserved15E[15]?good->body.engineTorqueXs[std::min(peak(worn),peak(good->body.engineTorqueYs))]:INT32_MAX;
                for(int i=0;i<count;i++){const double off=std::abs(e->body.engineTorqueYs[i]/double(std::max(1,good->body.engineTorqueYs[i]))-1);worst=std::max(worst,off);if(e->body.engineTorqueXs[i]*60./4096>e->params.torqueRpm100[count-1]*100+1||e->body.engineTorqueXs[i]>=top){Check(off<.05,"the torque past the peak after the pits: "+name);continue;}const double step=.5/std::max(1,worn[size_t(i)])+.5/std::max(1,good->body.engineTorqueYs[i])+.5/std::max<int>(1,e->params.torque[i]);over=std::max(over,off-step);}
            }
            if(print)std::puts("");
        };
        const auto owned=[&](uint32_t id,int kit){auto c=*CatalogueCarConfig(d.tables,id);c.pad82=dyno::kNoMap;if(kit>=0){c.turboKit=uint16_t(kit);const auto& r=d.tables.RowAs<TurboKitRow>(kTableTurboKit,size_t(kit));c.turboBoost10=r.turboBoost10,c.turboSpoolRpm100=r.turboSpoolRpm100,c.turboSpoolRate10=r.turboSpoolRate10;c.turboBoost10Second=r.turboBoost10Second,c.turboSpoolRpm100Second=r.turboSpoolRpm100Second,c.turboSpoolRate10Second=r.turboSpoolRate10Second;}return c;};
        auto tuned=owned(car,PartRow(d.tables,0x31,car));{auto m=dyno::BestMap(DynoPartsOf(d.tables,tuned),0);m.parts=DynoPartsOf(d.tables,tuned).Key();tuned.pad82=dyno::Save(m);}
        check("330Ci",tuned,true);
        for(size_t i=0;i<CarCatalogueCount(d.tables);i++){const uint32_t id=d.tables.RowAs<CarCatalogueRow>(kCarCatalogueTable,i).spec.carId;if(!id||!CatalogueCarConfig(d.tables,id))continue;
            check(UnpackCarId(id),owned(id,-1),cars<4);if(const int kit=PartRow(d.tables,0x2F,id);kit>=0)check(UnpackCarId(id)+" with a kit",owned(id,kit),false);}
        std::printf("worn turbos: %d cars, %d with two, torque after the pits within %.2f%% of it %.2f%% not from rounding\n",cars,twins,worst*100,over*100);Check(over<.004,"the torque after the pits");Check(cars>1000,"few cars with a turbo");
    }
    {   // What a part gives: exactly what the car makes once it is fitted, and once the dyno's perfect map is on it.
        const auto before=std::make_unique<GarageBlock>(*garage);
        const auto figures=[&](CarConfig c){sim::CarParams r{};BuildMenuRecord(d.tables,c,r);uint8_t f[0x200]{};CarPowerFigures(r,f);const auto at=[&](int o){return f[o]|f[o+1]<<8;};int k=0;while(k+1<at(10)&&at(12+2*k)<PartGain::kLowRpm)k++;
            const double a=at(12+2*std::max(0,k-1)),b=at(12+2*k),y=at(76+2*std::max(0,k-1)),z=at(76+2*k);return PartGain::Figures{at(0),int(std::lround(at(4)*.980665)),int(std::lround((b>a?y+(z-y)*std::min(1.,(PartGain::kLowRpm-a)/(b-a)):z)*.980665))};};
        const auto best=[&](const CarConfig& c){const dyno::Preview v(&dyno::BestMap(DynoPartsOf(d.tables,c),0),1);return figures(c);};
        const auto add=[&](const char* n){garage->count=0;garage->money=10000000;const auto id=PackCarId(n);const std::array<uint8_t,7> none{};std::vector<uint8_t> scratch(0x400);Check(AppendGarageCar(*garage,id,0,*CatalogueCarConfig(d.tables,id),0,false,false,none.data(),d.tables,BuildScratch{scratch.data()}),"no car");MarkGarageForDyno(*garage,d.tables);};
        const auto to=[&](PartsShop& s,const std::string& g){for(size_t i=0;i<s.Groups().size();i++,s.MoveGroup(1))if(s.Groups()[size_t(s.CurrentGroup())].name==g)return true;return false;};
        for(const char* n:{"zbc3n","n234n","zvg1n","zhc3n","zpa6n","zbcdn","z0948"}){
            add(n);auto s=PartsShop(*garage,0,PartsShop::kAll,d,names,n,pictures);const auto& c=GarageCarAt(*garage,0).config;
            for(const char* group:{"Electronics","Engine","Turbo","Intercooler","Intake","Cams, NA tune","Exhaust"}){
                if(!to(s,group))continue;
                for(size_t i=0;i<s.Parts().size();i++){
                    const auto p=s.Parts()[i];if(p.fitted||(std::string(group)=="Electronics"&&p.kind!=6)||p.kind==0x7A||p.kind==0x7B)continue; /* of the electronics only the ECU makes power */ Check(p.gain.has_value(),"no gain worked out");const auto g=*p.gain;const auto now=figures(c);Check(g.now==now&&s.PowerNow()==now.ps,"the car as it is");
                    if(DynoPartsOf(d.tables,c).computer)Check(g.tunable&&!g.needsComputer&&g.nowTuned==best(c),"the car on a perfect map");
                    if(PartPurchaseCheck(*garage,0,p.kind,d.tables)!=1)continue;
                    while(s.Move(-1)){}for(size_t k=0;k<i;k++)s.Move(1);
                    s.Accept();Check(s.Accept(),"not fitted: "+s.Message());CarConfig fed=c;if(p.dryPower)fuel::Fit(fed,fuel::kFuel,1); /* the figures of a big turbo count its fuel in */ const auto fitted=figures(fed),tuned=best(fed);
                    Check(g.fitted==fitted,std::string(n)+": the car makes something else with "+p.text->name);
                    if(g.tunable&&!g.needsComputer)Check(g.tuned==tuned,std::string(n)+": the dyno finds something else with "+p.text->name);
                    if(i==0||std::string(group)=="Turbo")std::printf("  %s %-34s %3d -> %3d PS, tuned %3d -> %3d PS, %3d -> %3d Nm, tuned %3d -> %3d Nm\n",n,p.text->name.c_str(),g.now.ps,g.fitted.ps,g.nowTuned.ps,g.tuned.ps,g.now.nm,g.fitted.nm,g.nowTuned.nm,g.tuned.nm);
                }
            }
            s.Move(-9);for(const auto& p:s.Parts())if(p.fitted)Check(!p.gain,"a gain of a part on the car");
        }
        // A car of a tuning house comes with its ECU: none for sale, and the parts count on a map of the dyno at once. One bought earlier stays.
        add("n-00n");{auto r=PartsShop(*garage,0,6,d,names,"Nismo 400R",pictures);Check(r.Parts().empty(),"a second ECU for sale");save(r,"shop-own-ecu.png");auto turbo=open(0x31);const auto& g=turbo.Parts().back().gain;Check(g&&g->tunable&&!g->needsComputer,"the ECU it comes with");
            Check(BuyPart(*garage,0,6,d.tables)==1&&PartsShop(*garage,0,6,d,names,"Nismo 400R",pictures).Parts().size()==1,"the ECU bought before");}
        // Without the Computer part both tuned figures are those of the car with it.
        add("zbc3n");auto s=PartsShop(*garage,0,PartsShop::kAll,d,names,"BMW 330Ci",pictures);Check(to(s,"Turbo")&&s.Parts()[1].gain&&s.Parts()[1].gain->needsComputer,"a locked ECU");s.Move(1);save(s,"gain-330-turbo.png");const auto promised=*s.Parts()[1].gain;Check(s.Parts()[1].dryPower>0&&s.Parts()[1].dryPower<promised.tuned.ps,"a big turbo on the stock injectors");s.Accept();Check(s.Accept()&&s.Message().find("Fuel")!=std::string::npos,"turbo");save(s,"turbo-short-of-fuel.png");to(s,"Fuel");s.Accept();Check(s.Accept(),"fuel for the turbo");to(s,"Electronics");s.Accept();Check(s.Accept()&&best(GarageCarAt(*garage,0).config)==promised.tuned,"the promised power needs more than an ECU");
        to(s,"Exhaust");s.Move(2);save(s,"gain-330-exhaust.png");to(s,"Brakes");save(s,"gain-brakes.png");{auto one=open(0x1D);save(one,"gain-intake.png");}
        // A car on its own map loses it with a new part: less than now until it is mapped again.
        {auto& c=GarageCarAt(*garage,0).config;auto m=dyno::BestMap(DynoPartsOf(d.tables,c),0);m.parts=DynoPartsOf(d.tables,c).Key();c.pad82=dyno::Save(m);auto t=PartsShop(*garage,0,PartsShop::kAll,d,names,"BMW 330Ci",pictures);to(t,"Exhaust");const auto& g=*t.Parts()[2].gain;Check(g.now==g.nowTuned&&g.fitted.ps<g.now.ps&&g.tuned.ps>g.now.ps,"a mapped car");t.Move(2);save(t,"gain-330-mapped.png");}
        add("zvg1n");auto golf=PartsShop(*garage,0,PartsShop::kAll,d,names,"VW Golf I GTI",pictures);to(golf,"Cams, NA tune");save(golf,"gain-golf.png");
        add("n234n");auto nissan=PartsShop(*garage,0,PartsShop::kAll,d,names,"Nissan Skyline GT-R",pictures);to(nissan,"Turbo");nissan.Move(2);save(nissan,"gain-disc.png");
        // The pages behind the tiles of the Tuning Shop show the same figures, for our cars and for those of the disc.
        for(const char* n:{"zbc3n","n234n","zvg1n","z0948"}){add(n);auto a=PartsShop(*garage,0,PartsShop::kAll,d,names,n,pictures);int same=0;
            for(size_t i=0;i<a.Groups().size();i++,a.MoveGroup(1))for(const auto& p:a.Parts()){if(!p.gain)continue;const bool fuelPart=p.kind>=0x70&&p.kind<0x78;const bool intake=atIntake(p.kind)||p.kind==0x79;auto page=open(intake?0x78:fuelPart?p.kind&~3:p.kind);if(fuelPart)page.Move((p.kind&3)-1);if(intake)while(page.Parts()[size_t(page.Selected())].kind!=p.kind&&page.Move(1)){}const auto& q=page.Parts()[size_t(page.Selected())];Check(q.kind==p.kind&&q.gain&&q.gain->now==p.gain->now&&q.gain->fitted==p.gain->fitted&&q.gain->nowTuned==p.gain->nowTuned&&q.gain->tuned==p.gain->tuned&&q.gain->needsComputer==p.gain->needsComputer,"a tile shows other figures: "+p.text->name);same++;}
            Check(same>=8,"engine parts without a gain");}
        add("zbc3n");{auto t=open(0x2F);save(t,"tile-turbo.png");auto& c=GarageCarAt(*garage,0).config;t.Accept();t.Accept();auto e=open(6);e.Accept();e.Accept();auto m=dyno::BestMap(DynoPartsOf(d.tables,c),0);m.parts=DynoPartsOf(d.tables,c).Key();c.pad82=dyno::Save(m);auto x=open(0x1C);save(x,"tile-exhaust.png");}
        *garage=*before;
    }
    {   // The service: what races wear out comes back for money, and only that.
        garage->count=1;garage->money=1000000;auto& c=GarageCarAt(*garage,0);c.config.word7E=1;const auto parts=DynoPartsOf(d.tables,c.config);
        const auto race=[&](const dyno::Map& m,double km,int races,const dyno::Parts& p,double nm){wear::Wear w;wear::Causes why;for(int i=0;i<races;i++)w=wear::After(w,p,&m,{km,nm},&why);std::printf("  %d x %.0f km: oil %.0f%%, engine %.0f%%, turbo %.0f%%, clutch %.0f%%%s%s%s%s\n",races,km,w.oil*100,w.engine*100,w.turbo*100,w.clutch*100,why.knock?" knock":"",why.lean?" lean":"",why.rods?" rods":"",why.clutch?" slip":"");return w;};
        dyno::Parts plain;plain.computer=true;plain.clutchNm=390;const auto stock=race(dyno::FactoryMap(plain),12,10,plain,300);Check(stock.engine<.1&&stock.oil>.3&&stock.oil<.7&&stock.clutch<.15,"a stock car wears wrongly");
        dyno::Parts built=plain;built.turboStage=4,built.boostCap10=15,built.intercooler=1,built.forged=built.exhaust=true,built.clutchNm=900;
        const auto good=race(dyno::BestMap(built,5),12,10,built,680);Check(good.engine<.25&&good.turbo<.35,"a good map wears the engine out");
        auto hot=dyno::BestMap(built,5);for(auto& i:hot.ignition)i+=6;Check(race(hot,12,10,built,680).engine>good.engine+.2,"knock costs nothing");auto lean=dyno::BestMap(built,5);for(auto& f:lean.fuel)f-=18;Check(race(lean,12,10,built,680).engine>good.engine+.15,"a lean mixture costs nothing");
        auto rally=dyno::BestMap(built,5);rally.antilag=2;Check(race(rally,12,10,built,680).turbo>good.turbo+.2,"antilag costs nothing");built.clutchNm=500;Check(race(dyno::BestMap(built,5),12,10,built,680).clutch>.6,"the clutch slips for nothing");
        wear::Put(c.config,{.9,.6,.5,.7});const auto back=wear::Of(c.config);Check(std::abs(back.oil-.9)<.003&&std::abs(back.engine-.6)<.003&&std::abs(back.turbo-.5)<.003&&std::abs(back.clutch-.7)<.003&&c.config.word7E==1,"wear in the configuration");
        const auto worn=DynoPartsOf(d.tables,c.config);Check(worn==parts,"wear changes the parts");
        wear::Put(GarageCarAt(*garage,0).config,{0,0,.5,.5});wear::FreshPart(GarageCarAt(*garage,0).config,4);Check(wear::Of(GarageCarAt(*garage,0).config).clutch==0&&wear::Of(GarageCarAt(*garage,0).config).turbo>.4,"a new clutch is a fresh one");}
    std::cout<<"parts shop checks passed\n";return 0;
}catch(const std::exception& e){std::cerr<<"FAIL "<<e.what()<<"\n";return 1;}}

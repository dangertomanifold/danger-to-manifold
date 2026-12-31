// The dyno's model for the original cars: argv[1] = the pack's assets folder.
#include "game/career/garage.h"
#include "game/career/tuning.h"
#include "gt2formats/backyard_mods.h"
#include "gt2formats/car_info.h"
#include "gt2formats/dyno_tune.h"
#include "gt2formats/fuel_parts.h"
#include "gt2formats/gtmode_tables.h"
#include <algorithm>
#include <cstring>
#include <fstream>
#include <iostream>
#include <iterator>
#include <map>
using namespace gt2;
static void Check(bool ok,const std::string& w){if(!ok)throw std::runtime_error(w);}
int main(int argc,char** argv){try{
    Check(argc>1,"assets folder");std::ifstream f(std::string(argv[1])+"/carparam/usa_gtmode_data.dat.gz",std::ios::binary);const CarParamTables t(std::vector<uint8_t>{std::istreambuf_iterator<char>(f),{}});
    auto record=[&](CarConfig c){sim::CarParams r{};career::BuildMenuRecord(t,c,r);return r;};
    auto power=[&](const CarConfig& c){auto r=record(c);uint8_t out[0x200]{};return career::CarPowerFigures(r,out);};
    double full_=0;int weak=0,cars=0,kits=0,carb=0,turbo=0;double low[3]={9,9,9},high[3]={};
    for(size_t i=0;i<CarCatalogueCount(t);i++){const uint32_t id=t.RowAs<CarCatalogueRow>(kCarCatalogueTable,i).spec.carId;if(dyno::Tunable(id))continue;const auto name=UnpackCarId(id);
        auto rival=*CatalogueCarConfig(t,id);Check(rival.pad82==0&&!dyno::Active(id,rival),name+": a rival on the dyno");auto own=rival;own.pad82=dyno::kNoMap;
        auto a=record(rival),b=record(own);Check(b.reserved15E[4]==sim::kClutchMark&&(b.reserved15E[2]|b.reserved15E[3]<<8)>=int(DynoPartsOf(t,own).clutchNm*4)-1,name+": the clutch");for(int k=2;k<5;k++)b.reserved15E[k]=0; // what the clutch holds is all that differs
        Check(std::memcmp(&a,&b,sizeof a)==0,name+": a stock car changed in the garage");cars++;
        const auto stock=DynoPartsOf(t,own);carb+=stock.carburettor;turbo+=stock.factoryTurbo;Check(stock.original&&stock.Stock(),name+": parts");
        const double before=power(rival);
        for(int kind:{0x2E,0x2F,0x30,0x31,0x1E,0x1C}){const int row=career::PartRow(t,kind,id);if(row<0)continue;auto fit=[&](CarConfig c){if(kind>=0x2E)c.turboKit=uint16_t(row);else if(kind==0x1E)c.naTune=uint16_t(row);else c.muffler=uint16_t(row);const int ecu=career::PartRow(t,6,id);if(ecu>=0)c.computer=uint16_t(ecu);if(DynoPartsOf(t,c).springOnly)backyard::FitScrew(c,true);return c;}; // a boost controller where the spring holds the boost
            auto locked=fit(own);locked.computer=own.computer;const auto parts=DynoPartsOf(t,fit(own));const double full=power(fit(rival)),gain=full-before;if(gain<before*.12)continue;
            auto on=[&](const dyno::Map& m){const dyno::Preview p(&m,1);return power(fit(own));};
            const double v[3]={parts.computer==DynoPartsOf(t,locked).computer?.4:(power(locked)-before)/gain,(power(fit(own))-before)/gain,(on(dyno::BestMap(parts,0))-before)/gain};
            full_=std::max(full_,(before+v[2]*gain)/full);const bool small=gain<std::max(before*.3,25.); // a whole step is a big share of a small gain
            Check(v[0]>=0&&v[1]>=v[0]-.05&&v[2]>(parts.WeakSpark()?.75:.95),name+": shares "+std::to_string(v[0])+" "+std::to_string(v[1])+" "+std::to_string(v[2]));
            if(parts.WeakSpark()){auto c=fit(own);fuel::Fit(c,fuel::kIgnition,2);const auto strong=DynoPartsOf(t,c);const auto best=dyno::BestMap(strong,0);const dyno::Preview p(&best,1);const double share=(power(c)-before)/gain;weak++;Check(share>.95&&share>v[2],name+": the power with strong coils "+std::to_string(share));}
            if(!small)for(int k=0;k<3;k++)low[k]=std::min(low[k],k==2&&parts.WeakSpark()?1:v[k]),high[k]=std::max(high[k],v[k]);
            if(!parts.WeakSpark()&&!small&&(v[0]<.05||v[1]<v[0]||v[1]>.8||v[2]<.95||v[2]>1.35))std::printf("  %s kind %02X stage %d turbo %d: %.0f -> %.0f, factory %.2f base %.2f best %.2f\n",name.c_str(),kind,parts.turboStage,parts.factoryTurbo,before,full,v[0],v[1],v[2]);
            kits++;}
    }
    std::printf("%d tunings the stock coils hold back\n",weak);
    std::printf("%d cars, %d with a factory turbo, %d on carburettors, %d tunings\nbest map against the tables: up to x%.2f\nshare of the gain: factory %.2f..%.2f, base %.2f..%.2f, best %.2f..%.2f\n",cars,turbo,carb,kits,full_,low[0],high[0],low[1],high[1],low[2],high[2]);
    Check(full_<1.25&&cars>600&&(cars>1000?carb==105:carb==30),"cars");Check(low[0]>.05&&low[1]>.4&&high[0]<.7&&high[1]<.92&&low[2]>.95,"a share is out of its range");
    std::cout<<"dyno checks of all cars passed\n";return 0;
}catch(const std::exception& e){std::cerr<<"FAIL "<<e.what()<<"\n";return 1;}}

// The coolant in a race: how fast it rises and where it ends. Laps of 8 s on the throttle and 4 s off it.
#include "gt2formats/engine_heat.h"
#include <cstdio>
#include <iostream>
#include <stdexcept>
#include <string>
using namespace gt2;
static void Check(bool ok,const std::string& w){if(!ok)throw std::runtime_error(w);}
struct Run{double at5=0,at10=0,most=0,orange=-1;};
static Run Race(const dyno::Parts* p,const dyno::Map* m,double boost,double afr=12.2,bool knock=false,double minutes=30){
    EngineHeat h;Run r;for(int s=0;s<minutes*60*30;s++){const bool on=s%360<240;h.Step(1/30.,{on?1.:0.,on?.85:.6,on?170.:110.,on?boost:0,on?afr:16.5,on&&knock},p,m);
        if(r.orange<0&&h.coolant>=106)r.orange=s/1800.;if(s==5*1800)r.at5=h.coolant;if(s==10*1800)r.at10=h.coolant;r.most=std::max(r.most,h.coolant);}
    return r;}
int main(){try{
    dyno::Parts big;big.computer=big.exhaust=big.ports=big.forged=true;big.turboStage=4,big.boostCap10=18,big.intercooler=1;auto bare=big,core=big;bare.intercooler=0,core.intercooler=2;
    const auto show=[](const char* n,const Run& r){std::printf("%-34s 5 min %.0f, 10 min %.0f, 30 min %.0f, orange %s\n",n,r.at5,r.at10,r.most,r.orange<0?"never":(std::to_string(r.orange).substr(0,4)+" min").c_str());return r;};
    dyno::Map none,light,rally;light.antilag=1,rally.antilag=2;const dyno::Parts na;
    const auto stock=show("stock",Race(nullptr,nullptr,0)),tuned=show("turbo 1.3 bar, front mount",Race(&big,&none,1.3)),b=show("turbo 1.3 bar, no intercooler",Race(&bare,&none,1.3)),c=show("turbo 1.3 bar, race core",Race(&core,&none,1.3));
    const auto l=show("the same, light antilag",Race(&big,&light,1.3)),r=show("the same, rally antilag",Race(&big,&rally,1.3)),k=show("the same, knock, rally antilag",Race(&big,&rally,1.3,12.2,true));show("knock only",Race(&big,&none,1.3,12.2,true));
    Check(stock.orange<0&&stock.most<96,"a stock engine overheats");Check(tuned.orange<0&&tuned.most>stock.most+3,"a healthy turbo engine");Check(b.most>tuned.most+2&&c.most<tuned.most-1,"the intercooler does nothing for the coolant");
    Check(l.most>tuned.most+5&&r.orange>4&&r.most>l.most+5&&k.orange<r.orange&&k.orange>2.5,"antilag and knock");
    {const auto manifold=[&](int degrees){dyno::Map m;m.pops=dyno::PopsOf(degrees),m.overrun=degrees;EngineHeat h;h.manifold=850;for(int s=0;s<60*30;s++)h.Step(1/30.,{0,.7,150},&big,&m);return h.manifold;};
     std::printf("manifold after a minute off the throttle: %.0f, with 10 degrees %.0f, with 35 %.0f\n",manifold(0),manifold(10),manifold(35));Check(manifold(35)>manifold(10)+20&&manifold(10)>manifold(0)+5&&manifold(35)<EngineHeat::kHotManifold,"the overrun's heat");}
    EngineHeat pause;pause.coolant=95;pause.Step(0,{1,1,200,1.3},&big,&rally);Check(pause.coolant==95,"the pause heats the engine");
    std::cout<<"engine heat passed\n";return 0;
}catch(const std::exception& e){std::cerr<<"FAIL "<<e.what()<<"\n";return 1;}}

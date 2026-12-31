// The clutch of the garage cars (dyno_tune.h kClutchHolds): how long a shift takes, when it slips. argv[1] = the pack's assets.
#include "../src/game/sim/physics_core.cpp" // its clutch and engine passes are internal
#include "game/career/garage.h"
#include "game/career/tuning.h"
#include "gt2formats/car_info.h"
#include "gt2formats/dyno_tune.h"
#include <fstream>
#include <iostream>
#include <iterator>
#include <memory>
using namespace gt2;
static void Check(bool ok,const std::string& w){if(!ok)throw std::runtime_error(w);}
struct Bench{ // one rear-driven car on a straight road that never spins its wheels
    std::unique_ptr<sim::CarBody> body=std::make_unique<sim::CarBody>();std::unique_ptr<sim::DriveStepWork> work=std::make_unique<sim::DriveStepWork>();
    sim::PhysicsContext context{};sim::DrivetrainGlobals globals{};double axle=0;static constexpr int kStep=0x10000/60;
    explicit Bench(sim::CarParams p){std::memset(static_cast<void*>(body.get()),0,sizeof *body);std::memset(static_cast<void*>(work.get()),0,sizeof *work);
        sim::SetupEngine(*body,p,0);static const uint8_t table[48]={};sim::SetupConstants constants;constants.gearAutoTable=table,constants.diffTypeCodes=reinterpret_cast<const int8_t*>(table);sim::SetupDrivetrain(*body,p,false,constants);body->driveType=0;body->stepTime=kStep;body->clutchRequest=0x1000;body->clutchState=1;context.move.globals.rate=60;}
    int WheelRpm()const{return int(int64_t(sim::EngineSpeedFromWheels(*body))*60>>12);}
    void Speed(int gear,int rpm){body->gear=uint8_t(gear);body->axleSpeed[1]=4096;axle=4096.*rpm/WheelRpm();body->axleSpeed[1]=int32_t(axle);body->engineSpeed=sim::EngineSpeedFromWheels(*body);sim::UpdateEngineRpm(*body);}
    double Step(int throttle,double kg){body->effectiveThrottle=int16_t(throttle);auto& block=work->cars[0];const auto& e=*reinterpret_cast<const sim::EngineBlock*>(reinterpret_cast<const uint8_t*>(body.get())+sim::kEngineBlockOffset);
        body->engineTorque=sim::Interpolate(e.xs,e.ys,e.count,body->engineSpeed);body->engineBrakeTorque=sim::Mul12Floor(body->engineBrakeCoefficient,body->engineSpeed);
        for(auto& w:block.wheels)w.torque=0;sim::ClutchAndBrakes(*body,block);sim::UpdateDriveShafts(*body,*work,0,globals);
        const double torque=block.axleTorque[1]/4.;axle+=torque/(kg*.31*.31)*4096/60;body->axleSpeed[1]=int32_t(axle);
        sim::EngineStep(context,*body,block,kStep,false);sim::UpdateEngineRpm(*body);return torque;}
};
int main(int argc,char** argv){try{
    Check(argc>1,"assets folder");std::ifstream f(std::string(argv[1])+"/carparam/usa_gtmode_data.dat.gz",std::ios::binary);const CarParamTables t(std::vector<uint8_t>{std::istreambuf_iterator<char>(f),{}});
    const char* ids[]={"zbc3n","n234n","h2ssn"};
    for(const char* id:ids){const uint32_t car=PackCarId(id);auto fit=[&](int turbo,int clutch,bool rest){auto c=*CatalogueCarConfig(t,car);c.pad82=dyno::kNoMap;auto part=[&](int kind,uint16_t& to){const int row=career::PartRow(t,kind,car);if(row>=0)to=uint16_t(row);return row>=0;};
            if(clutch)Check(part(2+clutch,c.clutch),"clutch row");if(turbo)part(0x2D+turbo,c.turboKit);if(rest)part(6,c.computer),part(0x1E,c.naTune);return c;};
        auto record=[&](CarConfig c,bool best){sim::CarParams r{};const auto parts=DynoPartsOf(t,c);if(best){const dyno::Preview p(&dyno::BestMap(parts,0),0);career::BuildMenuRecord(t,c,r);}else career::BuildMenuRecord(t,c,r);return r;};
        const auto stock=DynoPartsOf(t,fit(0,0,false));std::printf("%s: stock clutch holds %.0f Nm\n",id,stock.clutchNm);Check(stock.clutchNm>150&&stock.clutchNm<1200,"stock clutch");
        double before=1;for(int k=0;k<4;k++){const auto parts=DynoPartsOf(t,fit(0,k,false));Check(parts.clutchStage==k,"stage");Bench b(record(fit(0,k,false),false));Check(b.body->clutchHolds>0,"holds");
            const int red=b.body->revLimitRpm-300;b.Speed(3,red);b.body->clutchState=3;b.body->gear=4;int steps=0;while(b.body->clutchState==3&&steps<200)b.Step(0x1000,1400),steps++;
            // the same downwards
            Bench d(record(fit(0,k,false),false));d.Speed(4,4000);d.body->clutchState=3;d.body->gear=3;int down=0;while(d.body->clutchState==3&&down<200)d.Step(0x1000,1400),down++;
            std::printf("  clutch %d: shift up %.3f s (to %d rpm), down %.3f s\n",k,steps/60.,b.body->engineRpm,down/60.);Check(steps/60.<before&&steps<30&&down<30,"a stronger clutch shifts faster");before=steps/60.;}
        for(int turbo=0;turbo<=4;turbo++)for(int k=0;k<4;k++){const auto c=fit(turbo,k,turbo>0);const auto parts=DynoPartsOf(t,c);if(parts.turboStage!=turbo)continue;Bench b(record(c,true));int peak=0;
            {const auto& e=*reinterpret_cast<const sim::EngineBlock*>(reinterpret_cast<const uint8_t*>(b.body.get())+sim::kEngineBlockOffset);for(int i=0;i<e.count;i++)peak=std::max(peak,e.ys[i]);}
            b.Speed(4,2500);int slipping=0,ahead=0,all=0,again=0;bool was=false;while(b.WheelRpm()<b.body->revLimitRpm-400&&all<6000){b.Step(0x1000,1400);const bool s=b.body->ecuFlags&sim::kClutchSlips;slipping+=s;again+=s&&!was;was=s;ahead=std::max(ahead,int(b.body->engineRpm)-b.WheelRpm());all++;Check(b.body->engineRpm<=b.body->revLimitRpm+20&&(s||b.body->engineRpm+60>=b.WheelRpm()),"the engine left the wheels");}
            std::printf("  turbo %d clutch %d: %4d Nm, holds %4.0f: slips %4.1f of %4.1f s, up to %4d rpm ahead, %d times\n",turbo,k,peak/4,parts.clutchNm,slipping/60.,all/60.,ahead,again);
            Check(all<2400,"stuck below the limiter");Check((slipping>0)==(peak>b.body->clutchHolds),"slip");if(!turbo||k==3)Check(!slipping,"must hold");
            if(slipping){int n=0;while(b.body->ecuFlags&sim::kClutchSlips&&n<300)b.Step(0,1400),n++;Check(n<60,"off the throttle it closes again");}}
        auto rival=fit(4,0,true);rival.pad82=0;sim::CarParams r{};career::BuildMenuRecord(t,rival,r);if(id[0]!='z')Check(r.reserved15E[4]==0&&r.clutchCode==0,"a rival's clutch");
    }
    std::cout<<"clutch checks passed\n";return 0;
}catch(const std::exception& e){std::cerr<<"FAIL "<<e.what()<<"\n";return 1;}}

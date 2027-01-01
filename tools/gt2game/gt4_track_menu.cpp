#include "gt4_track_menu.h"
#include "game/shell/gt4_grid.h"
#include "game_window.h"
#include "mods.h"
#include "page_canvas.h"
#include "loading.h"
#include "career_race.h"
#include "game/career/bspec.h"
#include "arcade_race.h"
#include "pc_overlay.h"
#include "game/shell/race_field.h"
#include "panel.h"
#include "race_view.h"
#include "game/career/garage.h"
#include "game/career/results.h"
#include "game/career/tuning.h"
#include "gt2formats/json.h"
#include "gt2formats/model_set.h"
#include "gt2formats/car_info.h"
#include "gt2formats/gtmode_tables.h"
#include "gt2formats/png_reader.h"
#include "gt2view/movie_view.h"
#include "platform/os/keys.h"
#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <cmath>
#include <cstring>
#include <stdexcept>

namespace gt2game {
namespace {
struct Variant {std::string id,name;int cars=6;};
struct Group {std::string id,name;int category=0;std::vector<Variant> variants;};
struct Selection {std::string group="tsukuba";int variant=0;bool time=false;};
Selection remembered;
struct Restore {
 GameWindow& w;bool native;float clear[3];
 explicit Restore(GameWindow& window):w(window),native(w.NativeMenuEnabled()) {std::copy_n(w.Renderer().clearColor,3,clear);w.EnableNativeMenu(false);w.SetDrivingActive(false);w.BlockMenuInputUntilRelease();}
 ~Restore(){w.CancelStereoScene();w.SetDrivingActive(false);w.EnableNativeMenu(native);w.BlockMenuInputUntilRelease();std::copy_n(clear,3,w.Renderer().clearColor);w.ResetPacing();}
};
// Courses taken out of the game: their files, times and records stay where they are, no list offers them.
constexpr std::string_view kWithdrawnCourses[]={"poznan"};
// The courses of one catalog file; `optional` files (menu/more) may be broken or half installed without harm.
void ReadCatalog(const std::filesystem::path& pack,const std::filesystem::path& file,bool optional,std::vector<Group>& groups) {
 const auto catalog=gt2::json::ReadFile(file.string());
 const auto& entries=catalog.Require("groups");
 for(size_t i=0;i<entries.Size();++i){const auto& e=entries.At(i);Group g;g.id=e.Require("id").AsString();g.name=e.Require("name").AsString();g.category=int(e.IntAt("category"));const auto& variants=e.Require("variants");
  if(optional && (g.category<0 || g.category>3 || std::any_of(groups.begin(),groups.end(),[&](const Group& other){return other.id==g.id;})))continue;
  if(std::ranges::find(kWithdrawnCourses,g.id)!=std::end(kWithdrawnCourses))continue;
  for(size_t j=0;j<variants.Size();++j){const auto& v=variants.At(j);Variant a{v.Require("id").AsString(),v.Require("name").AsString(),int(v.IntAt("cars"))};if(a.id.find_first_not_of("abcdefghijklmnopqrstuvwxyz0123456789_")!=std::string::npos || a.cars<1 || a.cars>6)throw std::runtime_error("invalid GT4 catalog entry");
   if(std::filesystem::is_regular_file(pack/"tracks"/("gt4_"+a.id+".json")) && (!optional || std::filesystem::is_regular_file(pack/"menu"/(a.id+"-race.png"))))g.variants.push_back(a);}
  if(!g.variants.empty())groups.push_back(std::move(g));}
}
// The pages carry a painted course list that knows the GT4 courses only; ours goes over it.
void DrawCourseList(page::Canvas& c,const std::vector<Group>& groups,size_t selected) {
 std::vector<size_t> peers;for(size_t i=0;i<groups.size();++i)if(groups[i].category==groups[selected].category)peers.push_back(i);
 const int index=int(std::find(peers.begin(),peers.end(),selected)-peers.begin()),count=int(peers.size()),start=std::max(0,std::min(index-2,count-7));
 c.Box(20,160,320,460,page::kPanel);
 for(int j=0;j<7 && start+j<count;++j){
  const size_t item=peers[size_t(start+j)];const bool on=item==selected;const int y=167+j*58;
  c.Box(30,y,302,52,on?page::kMain:page::kPanel);
  char number[16];std::snprintf(number,sizeof number,"%02d",start+j+1);
  c.Text(page::font::kSmall,40,y+13,number,on?page::kWhite:page::kMain);
  std::string name=groups[item].name;while(name.size()>4 && page::Canvas::Width(page::font::kSmall,name)>248)name.resize(name.size()-1);
  c.Text(page::font::kSmall,76,y+13,name,on?page::kWhite:page::kText);
 }
 c.Text(page::font::kSmall,32,586,std::to_string(index+1)+" / "+std::to_string(count)+" courses",page::kDim);
}
void UploadPage(gt2view::SceneRenderer& r,const std::filesystem::path& path,const std::filesystem::path& gridPage,const std::vector<Group>* list,size_t selected,bool drift) {
 const auto image=gt2::ReadPngFile(path.string());
 if(image.width!=1280 || image.height!=720)throw std::runtime_error("GT4 catalog page must be 1280 x 720");
 std::vector<uint32_t> pixels(size_t(image.width)*size_t(image.height));std::memcpy(pixels.data(),image.rgba.data(),image.rgba.size());
 // Older packs baked the original two-car limit into every grid page.
 if(!gridPage.empty()){
  const auto label=gt2::ReadPngFile(gridPage.string());
  if(label.width==image.width && label.height==image.height)
   for(size_t y=530;y<566;++y)std::memcpy(&pixels[y*1280+970],label.rgba.data()+4*(y*1280+970),140*4);
 }
 if(list){page::Canvas c;c.px=std::move(pixels);DrawCourseList(c,*list,selected);pixels=std::move(c.px);}
 if(drift){ // the page is the time attack's
  page::Canvas c;c.px=std::move(pixels);c.Box(950,611,301,36,page::kMain);c.Text(page::font::kSmall,968,617,"DRIFT CONTEST",page::kWhite);pixels=std::move(c.px);
 }
 if(VrMode())std::fill(pixels.begin()+1280*670,pixels.end(),0xff1d1810u); // replace baked PlayStation hints with VR panel below
 else { // the baked hints name PlayStation buttons only and another way out
  page::Canvas c;c.px=std::move(pixels);c.Box(0,670,1280,50,0xff1d1810u);
  c.Text(page::font::kSmall,30,681,drift?"{U}course     {S}variant     {LB}{RB} category     {A}start     {X}back":"{U}course     {S}variant     {LB}{RB} category     {RT} grid     {View} mode     {A}race     {X}back to GT2",page::Raw(190));
  pixels=std::move(c.px);
 }
 r.UploadExternalTexture(gt2view::MovieView::kTexelBase,uint32_t(pixels.size()),pixels.data());
}
std::vector<gt2view::DrawItem> Page(gt2view::SceneRenderer& r,float fade) {
 const float aspect=r.AspectRatio(),kx=std::min(1.f,(16.f/9.f)/aspect),ky=std::min(1.f,aspect/(16.f/9.f));
 const float corners[4][4]={{-kx,-ky,0,0},{kx,-ky,1280,0},{kx,ky,1280,720},{-kx,ky,0,720}};
 std::vector<gt2view::SceneVertex> vertices;
 for(int i:{0,1,2,0,2,3}){gt2view::SceneVertex v{};v.pos[0]=corners[i][0];v.pos[1]=corners[i][1];v.pos[2]=1;v.texel[0]=corners[i][2];v.texel[1]=corners[i][3];v.color[0]=v.color[1]=v.color[2]=fade;v.flags=gt2view::kTextured|gt2view::kExternalTexture;v.page=gt2view::MovieView::kTexelBase;v.clut=1280u|(720u<<16);vertices.push_back(v);}
 r.SetVertices(gt2view::MovieView::kVertexBase,vertices);gt2view::DrawItem item;item.firstVertex=gt2view::MovieView::kVertexBase;item.vertexCount=6;item.mvp[0]=item.mvp[5]=item.mvp[10]=item.mvp[15]=1;return {item};
}
bool Press(GameWindow& w,int key,uint16_t button){return w.Pressed(key)||w.PadPressed(button);}
}
namespace {
// `count - 1` cars of the catalogue nearest to the player's power per weight, drawn from the closest ones.
void AppendGarageOpponents(const gt2::GtfsVolume& vol, RaceData& data, size_t count, const Gt4GarageCar& player, uint32_t seed, int source) {
    data.originalCatalogueOpponents = true;
    if (count < 2) return;
    const auto cars = gt2::CarInfoDirectory::Load(vol);
    gt2::ModelSet models(gt2::gt4ModelSetRoot);
    struct Candidate { double distance; uint32_t id; gt2::CarConfig config; };
    std::vector<Candidate> pool;
    const double own = double(std::max(1, player.power)) / std::max(1, player.weight);
    for (size_t i = 0; i < gt2::CarCatalogueCount(player.tables); i++) {
        const uint32_t id = gt2::CarCatalogueAt(player.tables, i).spec.carId;
        const std::string name = gt2::UnpackCarId(id);
        const auto* info = cars.Find(id);
        const bool imported = vol.IsImportedGt4Car(name);
        if (gt2::WithdrawnCar(id) || id == player.modelId || (source == 1 && imported) || (source == 2 && !imported) || !info || !info->AvailableIn(gt2::kLanguageUsa)) continue;
        if (imported && (!gt2::Gt4ModelSetInstalled() || !models.Has(name))) continue;
        auto config = gt2::CatalogueCarConfig(player.tables, id);
        if (!config) continue;
        gt2::sim::CarParams record{};
        uint8_t figures[0x200]{};
        gt2::CarConfig built = *config;
        gt2::career::BuildMenuRecord(player.tables, built, record);
        const int weight = record.weightKg, power = gt2::career::CarPowerFigures(record, figures);
        if (power < 1 || weight < 1) continue;
        pool.push_back({std::abs(std::log(double(power) / weight / own)), id, *config});
    }
    if (pool.empty()) throw std::runtime_error("No opponents available");
    std::sort(pool.begin(), pool.end(), [](const Candidate& a, const Candidate& b) { return a.distance != b.distance ? a.distance < b.distance : a.id < b.id; });
    pool.resize(std::min(pool.size(), std::max<size_t>(30, count * 2)));
    while (data.params.size() < count) {
        const size_t pick = gt2::career::NextRandom(seed) % pool.size();
        const Candidate c = pool[pick];
        const auto* info = cars.Find(c.id);
        AddCarRecord(vol, player.tables, c.id, c.config, info && info->PaintCount() ? gt2::career::NextRandom(seed) % uint32_t(info->PaintCount()) : 0, data);
        pool.erase(pool.begin() + ptrdiff_t(pick));
        std::printf("GT4 circuits: opponent %s\n", data.carIds.back().c_str());
    }
}
} // namespace
bool HasGt4Course(const std::string& pack,const std::string& track){return std::filesystem::is_regular_file(std::filesystem::path(pack)/"tracks"/("gt4_"+track+".json"));}
bool HasGt4TrackMenu(const std::string& pack){return !pack.empty() && std::filesystem::is_regular_file(std::filesystem::path(pack)/"menu/catalog.json");}
void RunGt4TrackMenu(GameWindow& window,const gt2::DiscImage& disc,const gt2::GtfsVolume& vol,const ArcadeModeOptions& options,const std::string& car,int paint,int level,char carClass,const Gt4GarageCar* garage) {
 const std::filesystem::path pack=options.gt4Tracks;std::vector<Group> groups;
 ReadCatalog(pack,pack/"menu/catalog.json",false,groups);
 const size_t imported=groups.size(); // menu/more/*.json: courses that did not come from GT4
 if(std::error_code missing;std::filesystem::is_directory(pack/"menu/more",missing)){
  std::vector<std::filesystem::path> files;
  for(const auto& entry:std::filesystem::directory_iterator(pack/"menu/more",missing))if(entry.path().extension()==".json")files.push_back(entry.path());
  std::sort(files.begin(),files.end());
  for(const auto& file:files)try{ReadCatalog(pack,file,true,groups);}catch(const std::exception& e){std::fprintf(stderr,"GT4 catalog: %s: %s\n",file.string().c_str(),e.what());}
 }
 if(groups.empty())return;
 std::string gridTemplate;
 for(const auto& group:groups)for(const auto& v:group.variants)
  if(v.cars==6 && gridTemplate.empty())gridTemplate=v.id;
 if(std::getenv("GT2_GT4_MENU_TEST"))if(const char* track=std::getenv("GT2_GT4_MENU_TEST_TRACK"))remembered.group=track;
 size_t selected=0;for(size_t i=0;i<groups.size();++i)if(groups[i].id==remembered.group)selected=i;
 int variant=std::clamp(remembered.variant,0,int(groups[selected].variants.size())-1);const bool drift=garage&&garage->drift;bool time=drift||remembered.time;std::string raceError;bool dirty=true;int changedAt=window.Field(),navHold=0,navPrevious=0,lastGrid=-1;Restore restore(window);
 Panels vrHints(window.Renderer(),disc,vol);
 auto& renderer=window.Renderer();renderer.clearColor[0]=renderer.clearColor[1]=renderer.clearColor[2]=0;window.SetTitle("Gran Turismo 4 - Arcade course selection");
 std::printf("GT4 catalog: enter %zu groups, selected car %s paint %d\n",groups.size(),car.c_str(),paint);
 namespace ps=gt2::input::ps1;
 for(;;){
  if(!window.BeginFrame())break;
  if(options.quitAfter>0 && window.Field()>=options.quitAfter)break;
  if((VrMode() && window.PadPressed(ps::kTriangle)) || Press(window,gt2::keys::kEscape,ps::kCircle)||window.Pressed(gt2::keys::kBack)||Press(window,gt2::keys::kDelete,ps::kSquare))break;
  int direction=int(Press(window,gt2::keys::kDown,ps::kDown))-int(Press(window,gt2::keys::kUp,ps::kUp));
  const int held=int(window.Held(gt2::keys::kDown)||(window.Pad().buttons&ps::kDown)!=0)-int(window.Held(gt2::keys::kUp)||(window.Pad().buttons&ps::kUp)!=0);
  if(held && held==navPrevious){if(++navHold>=20 && (navHold-20)%5==0)direction=held;}else navHold=0;navPrevious=held;
  const int category=int(Press(window,'W',ps::kR1))-int(Press(window,'Q',ps::kL1));
  if(direction || category){const int cat=(groups[selected].category+category+4)%4;std::vector<size_t> candidates;for(size_t i=0;i<groups.size();++i)if(groups[i].category==cat)candidates.push_back(i);
   if(!candidates.empty()){auto it=std::find(candidates.begin(),candidates.end(),selected);size_t index=it==candidates.end()?0:size_t(it-candidates.begin());if(direction)index=size_t((int(index)+direction+int(candidates.size()))%int(candidates.size()));selected=candidates[index];variant=0;dirty=true;}}
  const int delta=int(Press(window,gt2::keys::kRight,ps::kRight))-int(Press(window,gt2::keys::kLeft,ps::kLeft));
  if(delta){variant=(variant+delta+int(groups[selected].variants.size()))%int(groups[selected].variants.size());dirty=true;}
  if(!drift && Press(window,'T',ps::kSelect)){time=!time;dirty=true;}
  if(!drift && Press(window,'E',ps::kR2)){SetRaceOpponentCount(gt2::shell::StepOpponentCount(RaceOpponentCount(),1),true);dirty=true;}
  const auto& track=groups[selected].variants[size_t(variant)];
  const int grid = gt2::shell::Gt4GridSize(time,RaceOpponentCount());
  if(grid!=lastGrid){dirty=true;lastGrid=grid;}
  const std::string pageMode=time?"time":grid<=6?"race":"race"+std::to_string(grid);
  remembered={groups[selected].id,variant,drift?remembered.time:time};
  if(dirty){
   const auto page=[&](const std::string& id){return pack/"menu"/(id+"-"+pageMode+".png");};
   std::filesystem::path label;
   if(!time && track.cars==2 && !gridTemplate.empty() && std::filesystem::is_regular_file(page(gridTemplate)))label=page(gridTemplate);
   UploadPage(renderer,page(track.id),label,groups.size()>imported?&groups:nullptr,selected,drift);
   changedAt=window.Field();dirty=false;std::printf("GT4 catalog: selected %s mode=%s category=%d\n",track.id.c_str(),time?"time":"race",groups[selected].category);}
  if(Press(window,gt2::keys::kReturn,ps::kCross)){
   // Present the selected card before loading; use the same window and arcade disc.
   window.EndFrame(Page(renderer,1));
   if(drift){
    window.EnableNativeMenu(true);
    try{garage->drift("gt4_"+track.id,track.name);raceError.clear();}
    catch(const std::exception& e){raceError=e.what();std::fprintf(stderr,"drift contest: %s\n",raceError.c_str());}
    if(window.Closed())break;vrHints.Upload();window.EnableNativeMenu(false);window.SetDrivingActive(false);window.BlockMenuInputUntilRelease();window.ResetPacing();dirty=true;continue;
   }
   ShowLoading(window,track.name);
   RaceData data;DataOptions source;LoadModRaceTrack(disc,vol,(pack/"tracks"/("gt4_"+track.id+".json")).string(),"gt4_"+track.id,source,data);
   const size_t count=size_t(grid);
   if(garage)AddCarRecord(vol,garage->tables,garage->modelId,garage->own?*garage->own:garage->config,uint32_t(paint),data);
   else BuildCarRecords(vol,car,1,pack.string(),data);
   if(!data.paints.empty())data.paints[0]=uint32_t(paint);
   // One advancing stream per process; a new Start draws a new field, unlike a replay/restart.
   static uint32_t fieldSeed=uint32_t(std::chrono::high_resolution_clock::now().time_since_epoch().count());
   fieldSeed=fieldSeed*1664525u+1013904223u;
   if(garage)AppendGarageOpponents(vol,data,count,*garage,fieldSeed,RaceOpponentSource());
   else AppendArcadeOpponents(vol,data,count,level,carClass,fieldSeed,RaceOpponentSource());
   data.gridSlots=gt2::shell::Gt4GridSlots(grid);
   RaceOptions race=options.race;race.laps=time?99:2;race.countdown=!time;RaceViewConfig view=options.view;view.hudMode=2;
   SetOwnGearbox(data,race);
   if(garage)view.fuel=garage->fuel;
   if(garage&&time)view.fuelLaps=3; // nobody drives the 99
   if(garage&&!time)view.bspec=OwnDriver(track.name,garage->modelId,fieldSeed);
   if(const char* frames=std::getenv("GT2_GT4_MENU_RACE_FRAMES")){view.shotFrames=std::max(1,std::atoi(frames));if(const char* shot=std::getenv("GT2_GT4_MENU_RACE_SHOT"))view.shotPath=shot;}
   Panels panels(renderer,disc,vol);RaceFlow flow;flow.title=track.name+(time?" - Time Attack":garage?" - GT4 Circuits":" - GT4 Arcade");flow.pauseExitEnds=true;flow.raceEndMode=4;flow.callerHandlesResults=true;flow.replayBeforeExit=!time;
   const auto names=gt2::CarInfoDirectory::Load(vol);
   for(const auto& id:data.carIds){
    const auto* info=names.Find(gt2::PackCarId(id));
    flow.carNames.push_back(info && !info->rawName.empty()?info->ShownRaw():id);
   }
   std::printf("GT4 catalog: race %s cars=%zu selectedCar=%s mode=%s\n",track.id.c_str(),count,car.c_str(),time?"time":"race");
   window.AddScript(std::to_string(window.Field()+1)+":enter");
   window.EnableNativeMenu(true);
   try {
    const auto result=RunRaceView(window,&panels,disc,vol,data,count,race,view,&flow);
    std::printf("GT4 catalog: return %s exit=%d; arcade career untouched\n",track.id.c_str(),int(result.exit));raceError.clear();
    if(garage&&garage->own)result.drive.Keep(*garage->own);
    if(garage&&result.steps>0&&result.drivenSteps>0){ // the driver learns the course and the car here too
     const double km=race.laps*(data.extras.courseLength/65536.0)/1000*std::min(1.0,double(result.drivenSteps)/result.steps);
     if(result.finished)gt2::career::bspec::Learn(track.name,garage->modelId,km,result.drivenSteps*2>result.steps?result.position:0);
    }
   } catch(const std::exception& e) {raceError=e.what();std::fprintf(stderr,"GT4 race: %s\n",raceError.c_str());}
   if(window.Closed())break;vrHints.Upload();window.EnableNativeMenu(false);window.SetDrivingActive(false);window.BlockMenuInputUntilRelease();window.ResetPacing();dirty=true;continue;
  }
  const float fade=std::min(1.f,.70f+float(window.Field()-changedAt)*.06f);
  auto items=Page(renderer,fade);
  if(VrMode()) {
   vrHints.Clear();vrHints.Box(0,424,512,56,0x10181d);
   vrHints.Text(8,428,"Left stick: course / variant   Y: category");
   vrHints.Text(8,444,"Right trigger: grid   Left stick click: mode");
   vrHints.Text(8,460,"A: race   B: back to GT2   Cars: "+std::to_string(grid));vrHints.Append(renderer.AspectRatio(),items);
  }
  if(!raceError.empty()){
   vrHints.Clear();vrHints.Box(0,360,512,64,0x10181d);
   vrHints.Text(8,368,"Race could not start:");
   for(size_t i=0;i<raceError.size() && i<150;i+=50)vrHints.Text(8,384+int(i/50)*14,raceError.substr(i,50));
   vrHints.Append(renderer.AspectRatio(),items);
  }
  window.EndFrame(items);
 }
 std::printf("GT4 catalog: leave; selection preserved %s\n",remembered.group.c_str());
}
}

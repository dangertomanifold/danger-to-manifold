#pragma once
#include "gt2formats/gltf_reader.h"
#include "gt2formats/json.h"
#include "gt2formats/sha1.h"
#include <fstream>
#include <cstdlib>
#include <cmath>
#include <filesystem>
#include <map>
#include <memory>
#include <mutex>
#include <optional>
#include <stdexcept>

namespace gt2 {
inline std::filesystem::path gt4ModelSetRoot;
inline bool gt4ModelSetEnabled = false;
inline bool modernCarReflections = false;
inline bool restoredCars = true; // ours: disc cars with files in carparam/gt2up/ are drawn rounder and finer (SceneAssets::Restored)
inline bool carReflections = true; // false: skip every car reflection pass (Off)
inline void SetGt4ModelSetRoot(const std::string& disc, const std::filesystem::path& fallback) {
    if (const char* path = std::getenv("GT2_GT4_MODEL_SET")) { gt4ModelSetRoot = path; return; }
    auto path = std::filesystem::path(disc);
    if (!std::filesystem::is_directory(path)) path = path.parent_path();
    for (const auto& root : {path / "modelsets" / "gt4", path.parent_path() / "modelsets" / "gt4", fallback / "modelsets" / "gt4"})
        if (std::filesystem::is_regular_file(root / "manifest.json")) { gt4ModelSetRoot = root; return; }
    gt4ModelSetRoot = fallback / "modelsets" / "gt4";
}
inline bool Gt4ModelSetInstalled() { return std::filesystem::is_regular_file(gt4ModelSetRoot / "manifest.json"); }

inline std::filesystem::path ModelSetAsset(const std::filesystem::path& root, const std::string& name) {
    const auto relative = std::filesystem::path(name);
    if (name.empty() || relative.is_absolute() || relative.has_root_name() || relative.has_root_directory() || name.find(':') != std::string::npos)
        throw std::runtime_error("model set: invalid asset path");
    for (const auto& part : relative) if (part == "..") throw std::runtime_error("model set: asset escapes pack");
    return root / relative;
}

// Our own cars on a body of the GT4 import: GT2_OWN_CARS/own.json names the imported car (cabin, wheel wells, engine
// sound) and the changed body, stored like the native overlay of the import; without a "mesh" the imported body is used
// unchanged. The import itself stays as it is.
// Optional: another imported car's engine sound, wheels further in and narrower (a road car made from a racing one).
// "wheels": [[half track, axle, tyre radius, tyre width] front, rear] in metres, for a body that is not the base car's at all.
struct OwnCarBody {
    std::string base; std::filesystem::path root; std::string mesh, sound; float wheelInset = 0, wheelWidth = 0;
    std::optional<std::array<std::array<float,4>,2>> wheels = std::nullopt;
};
inline const std::map<std::string, OwnCarBody>& OwnCarBodies() {
    static const auto cars = [] {
        std::map<std::string, OwnCarBody> r;
        const char* path = std::getenv("GT2_OWN_CARS");
        if (!path) return r;
        const std::filesystem::path root(path);
        if (!std::filesystem::is_regular_file(root / "own.json")) return r;
        const auto doc = json::ReadFile((root / "own.json").string());
        if (const auto format = doc.StringOr("format", ""); (format != "gt2-own-cars" && !format.ends_with("-own-cars")) || doc.IntOr("version", 0) != 1) throw std::runtime_error("own cars: unsupported list");
        for (const auto& [id, car] : doc.Require("cars").Members()) {
            r[id] = {car.Require("base").AsString(), root, car.StringOr("mesh", ""), car.StringOr("sound", ""),
                                                                               car.Get("wheelInset") ? float(car.Require("wheelInset").AsDouble()) : 0.f, car.Get("wheelWidth") ? float(car.Require("wheelWidth").AsDouble()) : 0.f};
            if (const auto* wheels = car.Get("wheels")) {
                auto& to = r[id].wheels.emplace();
                if (wheels->Size() != 2) throw std::runtime_error("own cars: wheels");
                for (size_t axle = 0; axle < 2; ++axle) {
                    if (wheels->At(axle).Size() != 4) throw std::runtime_error("own cars: wheels");
                    for (size_t k = 0; k < 4; ++k) to[axle][k] = float(wheels->At(axle).At(k).AsDouble());
                }
            }
        }
        return r;
    }();
    return cars;
}
// The import's list of pairs (scripts/gt4_profiles.json) was matched by the European names, and in places it dresses a car of
// the disc in another generation or body type: the del Sol, called "CRX" there, in the old CR-X. All 388 pairs were compared
// by shape; these are the wrong ones, with the car whose imported body is right. "" = GT4 has no such body, the disc's stays.
// Read at run time, so an installation that is already converted needs nothing new.
inline const std::string* CorrectedBody(const std::string& id) {
    static const std::map<std::string, std::string> cars = {
        {"hdegn", "hdeln"}, {"hdesn", "hdeln"}, // del Sol, were the CR-X of 1990
        {"tsgtn", "tspon"},                     // Supra Turbo '93 is the A70, was the A80
        {"hcvnn", "hcvrn"},                     // Civic 3 door '95 is the EK, was the EG
        {"dcc1n", "z0679"},                     // the Charger of 1971, was that of 1970
        {"nprin", ""},                          // Primera P11, was the P10
        {"x2a8n", ""},                          // Alto Works of 1998, was the one before
        {"q2trn", ""}, {"q2txn", ""},           // Mira of 1998, was the one before
        {"n2gur", ""},                          // an R33 racing car, was an R34
        {"effgn", ""}, {"effzn", ""}, {"fcx8n", ""}, // five doors, were three
        {"ios4n", ""},                          // Elan coupe, was the roadster
    };
    const auto found = cars.find(id);
    return found == cars.end() ? nullptr : &found->second;
}
inline std::string ImportedCarId(const std::string& id) { // the imported car behind one of ours or a corrected one, else the car itself
    const auto found = OwnCarBodies().find(id);
    if (found != OwnCarBodies().end()) return found->second.base;
    const auto* corrected = CorrectedBody(id);
    return corrected && !corrected->empty() ? *corrected : id;
}

inline const std::map<std::string, std::string>& OwnCarSounds() { // our cars on GT2 bodies with an imported car's engine sound
    static const auto sounds = [] {
        std::map<std::string, std::string> r;
        const char* path = std::getenv("GT2_OWN_CARS");
        if (!path || !std::filesystem::is_regular_file(std::filesystem::path(path) / "own.json")) return r;
        const auto doc = json::ReadFile((std::filesystem::path(path) / "own.json").string());
        if (const auto* list = doc.Get("sounds")) for (const auto& [id, base] : list->Members()) r[id] = base.AsString();
        return r;
    }();
    return sounds;
}
inline std::string EngineSoundCarId(const std::string& id) { // whose GT4 engine sound it has
    if (const auto sound = OwnCarSounds().find(id); sound != OwnCarSounds().end()) return sound->second;
    const auto found = OwnCarBodies().find(id);
    return found != OwnCarBodies().end() && !found->second.sound.empty() ? found->second.sound : ImportedCarId(id);
}

struct ModelSetCar {
    GltfMesh exterior, cockpit, lamps, reflections, attachments;
    std::array<std::vector<std::string>,2> imageNames;
    std::vector<std::map<std::string,std::filesystem::path>> paints;
    std::vector<uint32_t> paintChips; // the sample colour of each paint, red lowest
    std::vector<std::vector<std::array<float,17>>> nativePaintMaterials;
    std::vector<GltfMaterial> nativeMaterials;
    bool nativeInterior = false;
    bool openTop = false;
    float cabinHeightOffset = 0; // reviewed correction for a closed LOD's misleading roof profile
    bool nativeWheels = false;
    float nativeGround = 0;
    std::array<std::array<float,5>,4> wheelWells{};
    bool nativeWheelPose = false;
    float nativeBodyHeight = 0, nativeBodyPitchDegrees = 0;
    // +Y-up asset space. Apply the column-major rotation about nativeBodyPivot;
    // the existing nativeGround anchor supplies the static height translation.
    std::array<float,9> nativeBodyRotation{1,0,0,0,1,0,0,0,1};
    std::array<float,3> nativeBodyPivot{};
    std::array<std::array<float,3>,4> nativeWheelAngles{}; // spin, toe, camber degrees
    // Native body rotation * toe * signed camber * spin. Excludes the native
    // odd-wheel 180-degree rim flip: GT2 donor rims already face outwards.
    std::array<std::array<float,9>,4> nativeWheelBasis{};
    std::array<uint32_t,4> nativeSourceWheel{0,1,2,3};
    std::array<float,3> eye{}, mirror{};
    std::array<float,4> speedometer{}; // centre in source metres, display width
};
class ModelSet {
public:
    explicit ModelSet(std::filesystem::path root) : root_(std::move(root)) {}
    bool Has(const std::string& id) {
        ReadManifest();
        return entries_.contains(id);
    }
    // Catalogue metadata only: drawing a shop badge must not load a 3D model.
    bool HasNativeInterior(const std::string& id) {
        ReadManifest();
        const auto found=entries_.find(id);
        return found!=entries_.end() && found->second.BoolOr("nativeInterior",false);
    }
    ModelSetCar Read(const std::string& id,bool cockpit=true) {
        ReadManifest();
        const auto& entry = entries_.at(id);
        ModelSetCar car;
        const auto nativeRoot=std::getenv("GT2_GT4_NATIVE")?std::filesystem::path(std::getenv("GT2_GT4_NATIVE")):root_/"native-v16";
        const auto wheelFile=nativeRoot/"wheels.json";
        if(std::filesystem::is_regular_file(wheelFile)) {
            const auto wheelDoc=WheelGeometry(wheelFile);const auto& wheels=*wheelDoc;
            const int wheelVersion=int(wheels.IntOr("version",0));
            if(wheels.StringOr("format","")!="gt4-wheel-geometry" || (wheelVersion!=1 && wheelVersion!=2))
                throw std::runtime_error("model set: unsupported wheel geometry");
            if(const auto* row=wheels.Require("cars").Get(ImportedCarId(id).c_str())) {
                car.nativeGround=float(row->Require("ground").AsDouble());
                const auto& wells=row->Require("wheels");
                if(wells.Size()!=4 || !std::isfinite(car.nativeGround))throw std::runtime_error("invalid wheel geometry");
                for(size_t w=0;w<4;++w) {
                    if(wells.At(w).Size()!=5)throw std::runtime_error("invalid wheel record");
                    for(size_t k=0;k<5;++k) {
                        const float value=float(wells.At(w).At(k).AsDouble());
                        if(!std::isfinite(value) || std::abs(value)>5.f)throw std::runtime_error("invalid wheel coordinate");
                        car.wheelWells[w][k]=value;
                    }
                    if(const auto own=OwnCarBodies().find(id);own!=OwnCarBodies().end()) {
                        auto& well=car.wheelWells[w];
                        well[0]-=std::copysign(own->second.wheelInset,well[0]);
                        if(own->second.wheelWidth>0)well[4]=own->second.wheelWidth;
                        if(own->second.wheels) {
                            const auto& [track,axle,radius,width]=(*own->second.wheels)[w>>1];
                            well={std::copysign(track,well[0]),car.nativeGround+radius,std::copysign(axle,well[2]),radius,width};
                        }
                    }
                    if(car.wheelWells[w][3]<.05f || car.wheelWells[w][4]<.005f)throw std::runtime_error("invalid wheel size");
                }
                if(wheelVersion==2) {
                    const auto readVector=[](const auto& value,auto& target) {
                        if(value.Size()!=target.size())throw std::runtime_error("invalid native wheel pose size");
                        for(size_t i=0;i<target.size();++i) {
                            target[i]=float(value.At(i).AsDouble());
                            if(!std::isfinite(target[i]) || std::abs(target[i])>360.f)
                                throw std::runtime_error("invalid native wheel pose value");
                        }
                    };
                    car.nativeBodyHeight=float(row->Require("bodyHeight").AsDouble());
                    car.nativeBodyPitchDegrees=float(row->Require("bodyPitchDegrees").AsDouble());
                    if(!std::isfinite(car.nativeBodyHeight) || std::abs(car.nativeBodyHeight)>5.f ||
                       !std::isfinite(car.nativeBodyPitchDegrees) || std::abs(car.nativeBodyPitchDegrees)>45.f)
                        throw std::runtime_error("invalid native body pose");
                    readVector(row->Require("bodyRotation"),car.nativeBodyRotation);
                    readVector(row->Require("bodyPivot"),car.nativeBodyPivot);
                    for(size_t c=0;c<3;++c)for(size_t d=0;d<3;++d) {
                        float dot=0;for(size_t r=0;r<3;++r)dot+=car.nativeBodyRotation[3*c+r]*car.nativeBodyRotation[3*d+r];
                        if(std::abs(dot-float(c==d))>2e-5f)throw std::runtime_error("invalid native body rotation");
                    }
                    if(std::abs(car.nativeGround+car.nativeBodyHeight-car.nativeBodyPivot[1])>1e-5f)
                        throw std::runtime_error("inconsistent native body ground");
                    const auto& angles=row->Require("wheelAngles");const auto& source=row->Require("sourceWheel");
                    const auto& basis=row->Require("wheelBasis");
                    if(angles.Size()!=4 || source.Size()!=4 || basis.Size()!=4)throw std::runtime_error("invalid native wheel pose count");
                    for(size_t w=0;w<4;++w) {
                        readVector(angles.At(w),car.nativeWheelAngles[w]);
                        readVector(basis.At(w),car.nativeWheelBasis[w]);
                        const auto index=source.At(w).AsInt();
                        if(index<0 || index>3)throw std::runtime_error("invalid native source wheel");
                        car.nativeSourceWheel[w]=uint32_t(index);
                    }
                    car.nativeWheelPose=true;
                }
                car.nativeWheels=true;
            }
        }
        bool native=false;
        if(std::filesystem::is_regular_file(nativeRoot/"manifest.json")) {
            if(!nativeRead_) {
                const auto doc=json::ReadFile((nativeRoot/"manifest.json").string());
                if(doc.StringOr("format","")!="gt4-native-overlay" || doc.IntOr("version",0)!=1)
                    throw std::runtime_error("model set: unsupported native overlay");
                for(const auto& [key,value]:doc.Require("cars").Members())nativeEntries_.emplace(key,value.AsString());
                nativeRead_=true;
            }
            const auto own=OwnCarBodies().find(id);const bool ours=own!=OwnCarBodies().end() && !own->second.mesh.empty();
            const auto bodyRoot=ours?own->second.root:nativeRoot;
            if(const auto it=nativeEntries_.find(ImportedCarId(id));it!=nativeEntries_.end()) {
                native=true;const auto path=ModelSetAsset(bodyRoot,ours?own->second.mesh:it->second);
                auto source=ReadGltf(path.string());car.nativeMaterials=source.materials;
                car.exterior=source;car.exterior.primitives.clear();car.lamps=car.exterior;car.reflections=car.exterior;car.attachments=car.exterior;
                if(cockpit)car.cockpit=car.exterior;
                for(auto& p:source.primitives) {
                    const auto& m=source.materials.at(size_t(p.material));
                    if(m.nativeGt4Type<0)throw std::runtime_error("model set: missing native material");
                    if(cockpit && !m.exteriorOnly && m.wheelAttachment<0 && !m.lampStates && !m.reflection)car.cockpit.primitives.push_back(p);
                    if(m.interiorOnly)continue;
                    if(m.wheelAttachment>=0)car.attachments.primitives.push_back(std::move(p));
                    else if(m.lampStates)car.lamps.primitives.push_back(std::move(p));
                    else if(m.reflection)car.reflections.primitives.push_back(std::move(p));
                    else car.exterior.primitives.push_back(std::move(p));
                }
                const auto mesh=json::ReadFile(path.string());
                if(const auto* images=mesh.Get("images"))for(size_t i=0;i<images->Size();++i) {
                    const auto& image=images->At(i);const auto* extras=image.Get("extras");
                    const auto name=extras?extras->StringOr("paintKey",""):image.StringOr("uri","");
                    car.imageNames[0].push_back(name);if(cockpit)car.imageNames[1].push_back(name);
                }
                const auto palette=json::ReadFile((path.parent_path()/"paints.json.gz").string());
                if(palette.StringOr("format","")!="gt4-native-paints")throw std::runtime_error("model set: invalid native palette");
                const auto& colors=palette.Require("colors");
                for(size_t i=0;i<colors.Size();++i) {
                    std::map<std::string,std::filesystem::path> images;
                    for(const auto& [name,file]:colors.At(i).Require("images").Members())images.emplace(name,ModelSetAsset(bodyRoot,file.AsString()));
                    car.paints.push_back(std::move(images));car.paintChips.push_back(uint32_t(colors.At(i).IntOr("chip",0)));
                    const auto& values=colors.At(i).Require("materials");
                    if(values.Size()!=car.nativeMaterials.size())throw std::runtime_error("model set: native paint material count");
                    std::vector<std::array<float,17>> rows;
                    for(size_t m=0;m<values.Size();++m) {
                        if(values.At(m).Size()!=17)throw std::runtime_error("model set: native paint row");
                        std::array<float,17> row{};for(size_t k=0;k<17;++k)row[k]=float(values.At(m).At(k).AsDouble());rows.push_back(row);
                    }car.nativePaintMaterials.push_back(std::move(rows));
                }
            } else throw std::runtime_error("model set: native overlay missing car "+id);
        }
        if(!native) {
        car.exterior = ReadGltf(ModelSetAsset(root_, entry.Require("mesh").AsString()).string());
        if(cockpit)car.cockpit = ReadGltf(ModelSetAsset(root_, entry.Require("cockpitMesh").AsString()).string());
        const auto materialsRoot=std::getenv("GT2_GT4_MATERIALS")?std::filesystem::path(std::getenv("GT2_GT4_MATERIALS")):root_/"materials";
        if(std::filesystem::is_regular_file(materialsRoot/"manifest.json")) {
            if(!materialsRead_) {
                const auto doc=json::ReadFile((materialsRoot/"manifest.json").string());
                if(doc.StringOr("format","")!="gt4-material-overlay" || doc.IntOr("version",0)!=1)
                    throw std::runtime_error("model set: unsupported material overlay");
                for(const auto& [key,value]:doc.Require("cars").Members())materialEntries_.emplace(key,value.AsString());
                materialsRead_=true;
            }
            if(const auto it=materialEntries_.find(ImportedCarId(id));it!=materialEntries_.end()) {
                const auto doc=json::ReadFile(ModelSetAsset(materialsRoot,it->second).string());
                if(doc.StringOr("format","")!="gt4-materials" || doc.IntOr("version",0)!=1)
                    throw std::runtime_error("model set: unsupported materials");
                for(size_t i=0;i<(cockpit?2u:1u);++i) {
                    const char* name=i?"cockpitMesh":"mesh";const auto& overlay=doc.Require("meshes").Require(name);
                    const auto meshPath=ModelSetAsset(root_,entry.Require(name).AsString());
                    std::ifstream file(meshPath,std::ios::binary);std::vector<uint8_t> bytes((std::istreambuf_iterator<char>(file)),{});
                    if(Sha1Hex(bytes)!=overlay.Require("sha1").AsString())throw std::runtime_error("model set: stale material overlay");
                    auto& mesh=i?car.cockpit:car.exterior;
                    for(size_t ci=0;ci<overlay.Require("primitives").Size();++ci) {
                        const auto& change=overlay.Require("primitives").At(ci);
                        const auto index=change.Require("index").AsInt();
                        if(index<0 || size_t(index)>=mesh.primitives.size())throw std::runtime_error("model set: invalid material primitive");
                        auto& p=mesh.primitives[size_t(index)];
                        if(p.material<0 || size_t(p.material)>=mesh.materials.size())throw std::runtime_error("model set: missing material");
                        auto material=mesh.materials[size_t(p.material)];material.alphaBlend=change.BoolOr("alphaBlend",false);
                        if(material.alphaBlend)material.explicitOpaque=false;
                        p.material=int(mesh.materials.size());mesh.materials.push_back(std::move(material));
                    }
                }
                if(const auto* lamp=doc.Get("lampMesh"))car.lamps=ReadGltf(ModelSetAsset(materialsRoot,lamp->AsString()).string());
                if(!car.lamps.warnings.empty())throw std::runtime_error("model set: incomplete lamp geometry");
            }
        }
        const auto paintRoot=root_/"paints";
        if (std::filesystem::is_regular_file(paintRoot/"manifest.json")) {
            if (!paintsRead_) {
                const auto doc=json::ReadFile((paintRoot/"manifest.json").string());
                if(doc.StringOr("format","")!="gt4-paint-overlay" || doc.IntOr("version",0)!=1)
                    throw std::runtime_error("model set: unsupported paint overlay");
                for(const auto& [key,value]:doc.Require("cars").Members()) paintEntries_.emplace(key,value.AsString());
                paintsRead_=true;
            }
            if (const auto it=paintEntries_.find(ImportedCarId(id));it!=paintEntries_.end()) {
                const auto doc=json::ReadFile(ModelSetAsset(paintRoot,it->second).string());
                if(doc.StringOr("format","")!="gt4-paints" || doc.IntOr("version",0)!=1)
                    throw std::runtime_error("model set: unsupported paint palette");
                const auto& colors=doc.Require("colors");
                if (!colors.Size() || colors.Size()>256) throw std::runtime_error("model set: invalid paint count");
                for(size_t i=0;i<colors.Size();++i) {
                    std::map<std::string,std::filesystem::path> images;
                    for(const auto& [name,file]:colors.At(i).Require("images").Members())
                        images.emplace(name,ModelSetAsset(paintRoot,file.AsString()));
                    car.paints.push_back(std::move(images));car.paintChips.push_back(uint32_t(colors.At(i).IntOr("chip",0)));
                }
                for(size_t m=0;m<(cockpit?2u:1u);++m) {
                    const auto mesh=json::ReadFile(ModelSetAsset(root_,entry.Require(m?"cockpitMesh":"mesh").AsString()).string());
                    if(const auto* images=mesh.Get("images")) for(size_t i=0;i<images->Size();++i)
                        car.imageNames[m].push_back(images->At(i).StringOr("uri",""));
                }
            }
        }
        }
        car.nativeInterior = entry.BoolOr("nativeInterior", false);
        car.openTop = entry.BoolOr("openTop", car.nativeInterior);
        if(const auto* height=entry.Get("cabinHeightOffset")) {
            car.cabinHeightOffset=float(height->AsDouble());
            if(!std::isfinite(car.cabinHeightOffset) || std::abs(car.cabinHeightOffset)>1.f)
                throw std::runtime_error("model set: invalid cabin height correction");
        }
        if (car.nativeInterior) {
            const auto vector = [&](const char* key) {
                const auto& values = entry.Require(key);
                if (!values.IsArray() || values.Size()!=3) throw std::runtime_error("model set: invalid cabin position");
                std::array<float,3> result{};
                for (size_t i=0;i<3;++i) {
                    result[i]=float(values.At(i).AsDouble());
                    if (!std::isfinite(result[i]) || std::abs(result[i])>3.f) throw std::runtime_error("model set: invalid cabin coordinate");
                }
                return result;
            };
            car.eye=vector("eye"); car.mirror=vector("mirror");
            if (const auto* panel=entry.Get("speedometer")) {
                if (!panel->IsArray() || panel->Size()!=4) throw std::runtime_error("model set: invalid speedometer");
                for (size_t i=0;i<4;++i) {
                    car.speedometer[i]=float(panel->At(i).AsDouble());
                    if (!std::isfinite(car.speedometer[i]) || std::abs(car.speedometer[i])>3.f)
                        throw std::runtime_error("model set: invalid speedometer coordinate");
                }
                if (car.speedometer[3]<.04f || car.speedometer[3]>.3f) throw std::runtime_error("model set: invalid speedometer size");
            }
        }
        if (!car.exterior.TriangleCount() || (cockpit && !car.cockpit.TriangleCount())) throw std::runtime_error("model set: empty car");
        if (!car.exterior.warnings.empty() || !car.cockpit.warnings.empty())
            throw std::runtime_error("model set: incomplete mesh or texture: " +
                (!car.exterior.warnings.empty() ? car.exterior.warnings.front() : car.cockpit.warnings.front()));
        return car;
    }
private:
    // Ours: 1.4 MB of JSON, read once and shared: every car of a race parsed it again.
    static std::shared_ptr<const json::Value> WheelGeometry(const std::filesystem::path& file) {
        static std::mutex mutex;static std::filesystem::path path;static std::filesystem::file_time_type time;static std::shared_ptr<const json::Value> doc;
        const auto now=std::filesystem::last_write_time(file);
        std::lock_guard lock(mutex);
        if(!doc || path!=file || time!=now) {doc=std::make_shared<const json::Value>(json::ReadFile(file.string()));path=file;time=now;}
        return doc;
    }
    void ReadManifest() {
        if (read_) return;
        read_ = true;
        if (!std::filesystem::is_regular_file(root_ / "manifest.json")) return;
        const auto doc = json::ReadFile((root_ / "manifest.json").string());
        if (doc.StringOr("format", "") != "gt2-model-set" || doc.IntOr("version", 0) != 1 || doc.StringOr("id", "") != "gt4")
            throw std::runtime_error("model set: unsupported manifest");
        if (!doc.Require("cars").IsObject()) throw std::runtime_error("model set: cars must be an object");
        std::map<std::string,json::Value> entries;
        for (const auto& [id, entry] : doc.Require("cars").Members()) {
            if (id.empty() || id.size() > 16 || id.find_first_not_of("abcdefghijklmnopqrstuvwxyz0123456789-_") != std::string::npos)
                throw std::runtime_error("model set: invalid GT2 id");
            entries.emplace(id, entry);
        }
        // Cabin metadata travels with the selected native geometry. An older
        // OBJ-only pack must not advertise an interior it does not contain.
        const auto nativeRoot=std::getenv("GT2_GT4_NATIVE")?std::filesystem::path(std::getenv("GT2_GT4_NATIVE")):root_/"native-v16";
        const auto cabins=nativeRoot/"interiors.json";
        if(std::filesystem::is_regular_file(cabins)) {
            const auto metadata=json::ReadFile(cabins.string());
            if(metadata.StringOr("format","")!="gt4-native-interiors" || metadata.IntOr("version",0)!=1)
                throw std::runtime_error("model set: unsupported cabin metadata");
            const auto sources=json::ReadFile((nativeRoot/"manifest.json").string());
            for(const auto& [id,cabin]:metadata.Require("cars").Members()) {
                auto it=entries.find(id);if(it==entries.end())throw std::runtime_error("model set: unknown cabin car");
                const auto mesh=cabin.Require("mesh").AsString();
                const auto* selected=sources.Require("cars").Get(id.c_str());
                if(!selected || selected->AsString()!=mesh || !std::filesystem::is_regular_file(ModelSetAsset(nativeRoot,mesh)))
                    throw std::runtime_error("model set: cabin metadata does not match native geometry");
                if(!cabin.Require("nativeInterior").IsBool() || !cabin.Require("openTop").IsBool())
                    throw std::runtime_error("model set: invalid cabin classification");
                for(const auto* field:{"nativeInterior","openTop","eye","mirror","speedometer"})
                    if(const auto* value=cabin.Get(field))it->second.Set(field,*value);
            }
        }
        for(const auto& [id,own]:OwnCarBodies())
            if(const auto base=entries.find(own.base);base!=entries.end()) { const auto copy=base->second;entries.insert_or_assign(id,copy); }
        for(auto it=entries.begin();it!=entries.end();) { // the import's wrong pairs
            const auto* right=CorrectedBody(it->first);
            const auto donor=right && !right->empty()?entries.find(*right):entries.end();
            if(!right) { ++it;continue; }
            if(donor==entries.end()) { it=entries.erase(it);continue; } // better the disc's own body than a wrong one
            const auto copy=donor->second;it->second=copy;++it;
        }
        entries_=std::move(entries);
    }
    std::filesystem::path root_;
    bool read_ = false;
    std::map<std::string, json::Value> entries_;
    bool materialsRead_=false;
    std::map<std::string,std::string> materialEntries_;
    bool paintsRead_=false;
    std::map<std::string,std::string> paintEntries_;
    bool nativeRead_=false;
    std::map<std::string,std::string> nativeEntries_;
};
}

#pragma once
// Ours: the television camera of the replays. The original's trackside cameras stand where they always stood, but an
// operator holds them: the car is followed smoothly and framed to a steady size. Between them come shots from beside the
// car, and a course without trackside cameras (the GT4 imports) gets its own, placed where the car can be seen.
// Display only, like LookAround: it turns the finished projection of a frame. The camera object, the simulation and the
// saved replay never see it. Its clock is the race's, so a paused replay stands still and the same replay gives the same film.
#include "game/camera/race_camera.h"
#include "gt2formats/gltf_reader.h"
#include "gt2formats/track.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <span>
#include <vector>

namespace gt2game {

namespace tv {

using Vec = std::array<float, 3>;
inline Vec Add(const Vec& a, const Vec& b, float s = 1) { return {a[0] + b[0] * s, a[1] + b[1] * s, a[2] + b[2] * s}; }
inline Vec Sub(const Vec& a, const Vec& b) { return Add(a, b, -1); }
inline float Dot(const Vec& a, const Vec& b) { return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]; }
inline Vec Cross(const Vec& a, const Vec& b) { return {a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0]}; }
inline float Length(const Vec& a) { return std::sqrt(Dot(a, a)); }
inline Vec Unit(const Vec& a) { return Add({}, a, 1 / std::max(1e-6f, Length(a))); }
inline Vec Metres(const int32_t v[3]) { return {float(v[0] / 65536.0), float(v[1] / 65536.0), float(v[2] / 65536.0)}; }

// The course as something that hides a car: its triangles in 8 m squares over the ground.
class Course {
public:
    bool Empty() const { return triangles_.empty(); }
    size_t Triangles() const { return triangles_.size(); }

    void Build(const gt2::Track& track, const gt2::GltfMesh* mesh) {
        triangles_.clear();
        if (mesh) {
            for (const auto& part : mesh->primitives) {
                if (part.material >= 0 && size_t(part.material) < mesh->materials.size() && mesh->materials[size_t(part.material)].alphaBlend) continue;
                for (size_t i = 0; i + 2 < part.indices.size(); i += 3)
                    Triangle(part.vertices[part.indices[i]].position, part.vertices[part.indices[i + 1]].position, part.vertices[part.indices[i + 2]].position);
            }
        } else {
            for (const auto& chunk : track.chunks) {
                const auto& v = chunk.road.vertices;
                for (const auto& p : chunk.road.polygons) {
                    if (p.primCode & 2) continue; // see-through
                    auto at = [&](int k) { return gt2::TrackVertexToWorld(chunk, v.at(p.vertex[size_t(k)])); };
                    Triangle(at(0), at(1), at(2));
                    if (p.IsQuad()) Triangle(at(1), at(3), at(2));
                }
                for (const auto& b : chunk.billboards) { // a tree turns to every camera: two crossed cards
                    const Vec foot = gt2::TrackVertexToWorld(chunk, {int16_t(b.position[0]), int16_t(b.position[1]), int16_t(b.position[2])});
                    const float half = std::abs(float(b.width)) / 64 * .35f, top = float(b.height) / 64;
                    for (const Vec& side : {Vec{half, 0, 0}, Vec{0, 0, half}}) {
                        const Vec a = Add(foot, side, -1), c = Add(foot, side), up{0, top, 0};
                        Triangle(a, c, Add(a, up));
                        Triangle(c, Add(c, up), Add(a, up));
                    }
                }
            }
            for (const auto& instance : track.sceneryInstances) {
                if (instance.lodList >= track.sceneryLods.size() || track.sceneryLods[instance.lodList].empty()) continue;
                const size_t index = track.sceneryLods[instance.lodList].front().model;
                if (index >= track.sceneryModels.size()) continue;
                const auto& model = track.sceneryModels[index];
                const auto m = gt2::SceneryInstanceMatrix(instance, model);
                auto at = [&](uint16_t k) {
                    const auto& v = model.vertices.at(k);
                    Vec out;
                    for (size_t r = 0; r < 3; ++r) out[r] = m[r] * float(v.x) + m[4 + r] * float(v.y) + m[8 + r] * float(v.z) + m[12 + r];
                    return out;
                };
                for (const auto& p : model.polygons) {
                    if (p.primCode & 2) continue;
                    Triangle(at(p.vertex[0]), at(p.vertex[1]), at(p.vertex[2]));
                    if (p.IsQuad()) Triangle(at(p.vertex[1]), at(p.vertex[3]), at(p.vertex[2]));
                }
            }
        }
        Index();
    }

    // How far along from -> to (0..1) the first surface stands; 1 = nothing in between.
    float Hit(const Vec& from, const Vec& to) const {
        if (cells_.empty()) return 1;
        const Vec way = Sub(to, from);
        float best = 1;
        // The squares under the ray, one after the other.
        const float x0 = (from[0] - low_[0]) / kCell, z0 = (from[2] - low_[1]) / kCell, dx = way[0] / kCell, dz = way[2] / kCell;
        int x = int(std::floor(x0)), z = int(std::floor(z0));
        const int stepX = dx > 0 ? 1 : -1, stepZ = dz > 0 ? 1 : -1;
        const float never = 1e30f, addX = dx != 0 ? std::abs(1 / dx) : never, addZ = dz != 0 ? std::abs(1 / dz) : never;
        float nextX = dx != 0 ? (float(x + (dx > 0)) - x0) / dx : never, nextZ = dz != 0 ? (float(z + (dz > 0)) - z0) / dz : never;
        for (float entered = 0; entered < best;) {
            if (x >= 0 && z >= 0 && x < nx_ && z < nz_) {
                const size_t c = size_t(z) * size_t(nx_) + size_t(x);
                for (uint32_t i = cells_[c]; i < cells_[c + 1]; ++i) Cut(triangles_[items_[i]], from, way, best);
            }
            entered = std::min(nextX, nextZ);
            if (nextX < nextZ) x += stepX, nextX += addX;
            else z += stepZ, nextZ += addZ;
        }
        return best;
    }
    bool Clear(const Vec& from, const Vec& to) const { return Hit(from, to) >= .985f; }
    // The height of the first surface below `from`, at most `depth` metres down.
    bool Ground(const Vec& from, float depth, float& height) const {
        const float t = Hit(from, {from[0], from[1] - depth, from[2]});
        height = from[1] - depth * t;
        return t < 1;
    }

private:
    struct Tri { Vec a, u, v; };
    static constexpr float kCell = 8;
    std::vector<Tri> triangles_;
    std::vector<uint32_t> cells_, items_;
    std::array<float, 2> low_{};
    int nx_ = 0, nz_ = 0;

    void Triangle(const Vec& a, const Vec& b, const Vec& c) {
        const Tri t{a, Sub(b, a), Sub(c, a)};
        for (float f : a) if (!std::isfinite(f)) return;
        if (Dot(Cross(t.u, t.v), Cross(t.u, t.v)) > 1e-8f) triangles_.push_back(t);
    }
    template<class F> void Squares(const Tri& t, F each) const {
        auto range = [&](size_t axis, float low, int count) {
            const float p = t.a[axis], q = p + t.u[axis], r = p + t.v[axis];
            return std::pair{std::clamp(int((std::min({p, q, r}) - low) / kCell), 0, count - 1), std::clamp(int((std::max({p, q, r}) - low) / kCell), 0, count - 1)};
        };
        const auto [x0, x1] = range(0, low_[0], nx_);
        const auto [z0, z1] = range(2, low_[1], nz_);
        for (int z = z0; z <= z1; ++z)
            for (int x = x0; x <= x1; ++x) each(size_t(z) * size_t(nx_) + size_t(x));
    }
    void Index() {
        cells_.clear(), items_.clear();
        // Backdrops stand kilometres away and hide nothing: they would only make the net coarse and slow.
        std::erase_if(triangles_, [](const Tri& t) { return std::max(Length(t.u), Length(t.v)) > 400; });
        if (triangles_.empty()) return;
        std::array<float, 2> high{-1e30f, -1e30f};
        low_ = {1e30f, 1e30f};
        for (const Tri& t : triangles_)
            for (size_t k = 0; k < 2; ++k) low_[k] = std::min(low_[k], t.a[k * 2]), high[k] = std::max(high[k], t.a[k * 2]);
        nx_ = std::clamp(int((high[0] - low_[0]) / kCell) + 1, 1, 2048), nz_ = std::clamp(int((high[1] - low_[1]) / kCell) + 1, 1, 2048);
        cells_.assign(size_t(nx_) * size_t(nz_) + 1, 0);
        for (const Tri& t : triangles_) Squares(t, [&](size_t c) { ++cells_[c + 1]; });
        for (size_t c = 1; c < cells_.size(); ++c) cells_[c] += cells_[c - 1];
        items_.resize(cells_.back());
        auto next = cells_;
        for (uint32_t i = 0; i < triangles_.size(); ++i) Squares(triangles_[i], [&](size_t c) { items_[next[c]++] = i; });
    }
    static void Cut(const Tri& t, const Vec& from, const Vec& way, float& best) {
        const Vec p = Cross(way, t.v);
        const float det = Dot(t.u, p);
        if (std::abs(det) < 1e-9f) return;
        const Vec s = Sub(from, t.a);
        const float u = Dot(s, p) / det;
        if (u < 0 || u > 1) return;
        const Vec q = Cross(s, t.u);
        const float v = Dot(way, q) / det;
        if (v < 0 || u + v > 1) return;
        const float at = Dot(t.v, q) / det;
        if (at > 0 && at < best) best = at;
    }
};

} // namespace tv

class TvCamera {
public:
    using Vec = tv::Vec;
    struct Car {
        Vec position{};           // on the road, metres
        Vec facing{0, 0, 1};
    };
    struct Frame {
        double seconds = 0;       // the race's clock
        std::span<const Car> cars;
        size_t target = 0;
        int chunk = 0;            // of the followed car
        int32_t distance = 0;     // course distance of the followed car, 16.16 m
        int32_t lap = 0;
    };
    enum class Shot { kNone, kTrackside, kFixed, kPlaced, kLowChase, kLead, kSide, kWheel, kCrane };

    void Setup(const gt2::Track& track, const gt2::GltfMesh* mesh, const gt2::camera::ReplayCameraData& records) {
        track_ = &track, mesh_ = mesh, records_ = records;
        built_ = false;
        Reset();
    }
    // The course as it stands around the car, also for the photo mode; read when first asked for.
    const tv::Course& Course() {
        if (!built_) { course_.Build(*track_, mesh_); built_ = true; }
        return course_;
    }
    void Reset() { shot_ = Shot::kNone; record_ = 0; count_ = 0; known_ = false; lastSide_ = 0; }

    // Chooses the shot of this frame and moves the camera; call Apply on the frame's projection next.
    // `original`: the eye of the original's camera, which the trackside shots keep.
    void Update(const Frame& f, const Vec& original) {
        Course();
        cars_ = f.cars;
        const Car& car = f.cars[f.target];
        // A pause and a stopped picture may step back by part of a simulation step: that is no rewind, time just stands.
        double dt = f.seconds - seconds_;
        const double now = known_ && dt < 0 && dt > -.1 ? seconds_ : f.seconds;
        dt = now - seconds_;
        const bool jump = !known_ || f.target != target_ || dt < 0 || dt > .5 || tv::Length(tv::Sub(car.position, position_)) > 20;
        if (jump) {
            if (dt < 0 || !known_) count_ = 0; // wound back: the same film again
            dt = 0, speed_ = {}, heading_ = Level(car.facing), shot_ = Shot::kNone, record_ = 0;
        } else if (dt > 0) {
            speed_ = tv::Add(speed_, tv::Sub(tv::Add({}, tv::Sub(car.position, position_), float(1 / dt)), speed_), Ease(float(dt), .07f));
            const Vec way = Pace() > 3 ? Level(speed_) : Level(car.facing);
            heading_ = Level(tv::Add(heading_, tv::Sub(way, heading_), Ease(float(dt), .28f)));
        }
        known_ = true, seconds_ = now, target_ = f.target, chunk_ = size_t(f.chunk), position_ = car.position, facing_ = Level(car.facing);
        cut_ = false;
        Direct(f, original);
        Move(float(dt), original);
    }
    void Apply(gt2::camera::CameraProjection& p) const {
        const Vec right = tv::Unit(tv::Cross(forward_, {0, 1, 0})), up = tv::Cross(right, forward_);
        for (auto& row : p.rows) {
            const Vec old{row[0], row[1], row[2]};
            const float r = tv::Dot(old, {p.right[0], p.right[1], p.right[2]}), u = tv::Dot(old, {p.up[0], p.up[1], p.up[2]}),
                        d = tv::Dot(old, {p.forward[0], p.forward[1], p.forward[2]});
            for (size_t k = 0; k < 3; ++k) row[k] = r * right[k] + u * up[k] + d * forward_[k];
            row[3] = -(row[0] * eye_[0] + row[1] * eye_[1] + row[2] * eye_[2]);
        }
        for (size_t k = 0; k < 3; ++k) p.eye[k] = eye_[k], p.right[k] = right[k], p.up[k] = up[k], p.forward[k] = forward_[k];
        p.H = std::exp(zoom_);
    }

    Shot Current() const { return shot_; }
    // A fixed camera of the original (a view that does not follow the car) is shown exactly as it is.
    bool Shown() const { return shot_ != Shot::kNone && shot_ != Shot::kFixed; }
    bool Trackside() const { return shot_ == Shot::kTrackside || shot_ == Shot::kFixed; }
    bool Cut() const { return cut_; }
    const Vec& Eye() const { return eye_; }
    const Vec& Forward() const { return forward_; }
    const tv::Course& Surroundings() const { return course_; }
    // The chunk of a camera placed by the course (-1: the car's own is near enough).
    int Chunk() const { return shot_ == Shot::kPlaced ? placedChunk_ : -1; }

private:
    static constexpr float kPi = 3.14159265f;
    const gt2::Track* track_ = nullptr;
    const gt2::GltfMesh* mesh_ = nullptr;
    gt2::camera::ReplayCameraData records_;
    tv::Course course_;
    bool built_ = false, known_ = false, cut_ = false;
    std::span<const Car> cars_;
    double seconds_ = 0, started_ = 0, seen_ = 0; // seen_: when the car was last in the clear
    size_t target_ = 0, chunk_ = 0;
    Vec position_{}, speed_{}, heading_{0, 0, 1}, facing_{0, 0, 1};
    Shot shot_ = Shot::kNone, lastRide_ = Shot::kNone;
    uint32_t record_ = 0, count_ = 0;
    Vec eye_{}, forward_{0, 0, 1};
    float yaw_ = 0, pitch_ = 0, yawRate_ = 0, pitchRate_ = 0, zoom_ = 5, hands_ = 0, size_ = .3f, arm_ = 1, floor_ = 0, side_ = 1, length_ = 6;
    // A placed camera: where it stands and the course distance (metres) at which its part ends.
    Vec placed_{};
    int placedChunk_ = 0, lastSide_ = 0;
    float placedFrom_ = 0, placedSpan_ = 0;

    static float Ease(float dt, float time) { return 1 - std::exp(-dt / time); }
    static Vec Level(const Vec& v) { return tv::Unit({v[0], 0, v[2]}); }
    float Pace() const { return tv::Length(speed_); }
    // The same number for the same shot of the same replay: 0..1.
    float Chance(uint32_t salt) const {
        uint32_t h = (count_ + 1) * 2654435761u ^ salt * 40503u;
        h ^= h >> 15, h *= 2246822519u, h ^= h >> 13, h *= 3266489917u, h ^= h >> 16;
        return float(h & 0xFFFF) / 65535;
    }
    float CourseLength() const { return float(track_->courseLength / 65536.0); }
    float Ahead(float from, float to) const { const float l = CourseLength(); return l > 0 ? std::fmod(std::fmod(to - from, l) + l, l) : to - from; }

    // ------------------------------------------------ the director
    void Direct(const Frame& f, const Vec& original) {
        const float here = float(f.distance / 65536.0);
        const double age = seconds_ - started_;
        const float gone = Ahead(placedFrom_, here);
        const uint32_t record = records_.Valid() ? gt2::camera::FindReplayCamera(records_, f.lap, f.distance, track_->courseLength) : 0;
        const bool newRecord = record != record_;
        bool over = shot_ == Shot::kNone;
        if (Riding()) over = age > length_ || (age > 3.5 && newRecord) || (age > 1 && Crowded(eye_, 2.2f));
        else if (shot_ == Shot::kPlaced) over = (gone > placedSpan_ && gone < CourseLength() / 2) || // not a car rolling back on the grid
                      age > 14 || Crowded(eye_, 1.8f) || tv::Length(tv::Sub(position_, eye_)) < 2.2f;
        else if (shot_ != Shot::kNone) over = newRecord || record == 0 || age > 25;
        // Nobody watches a wall: a car hidden for longer than a moment ends the shot, whoever placed it.
        if (!Trackside() && shot_ != Shot::kPlaced) seen_ = seconds_;
        else if (Visible(eye_, position_)) seen_ = seconds_;
        const bool blind = seconds_ - seen_ > .8;
        over = over || blind;
        if (!Riding() || over) record_ = record;
        if (!over) return;

        const bool rode = Riding();
        cut_ = true, started_ = seen_ = seconds_, ++count_, arm_ = 1;
        size_ = .34f + .18f * Chance(1);
        bool good = record != 0;
        if (record) {
            const int type = records_.U16(record) & 15;
            const float span = Ahead(float(records_.S32(record + 8) / 65536.0), float(records_.S32(record + 12) / 65536.0));
            const float left = Ahead(here, float(records_.S32(record + 12) / 65536.0));
            const bool brief = Pace() > 5 && left / Pace() < (rode ? .9f : 1.7f); // no string of car shots
            good = type != 2 && !blind && !brief && Sees(record, type, here, left > span ? 0 : left);
            if (good && (count_ % 7 != 5 || rode)) {
                shot_ = type == 1 ? Shot::kFixed : Shot::kTrackside;
                Settle(original);
                return;
            }
        }
        const bool ride = record != 0 || count_ % 4 == 3;
        if (ride && Ride()) return;
        if (!good && Place(here)) return;
        if (record && good) { shot_ = (records_.U16(record) & 15) == 1 ? Shot::kFixed : Shot::kTrackside; Settle(original); return; }
        if (Ride()) return;
        shot_ = Shot::kLowChase, side_ = 1, length_ = 4; // always possible: the arm shortens at a wall
        Settle(original);
    }
    bool Riding() const { return shot_ >= Shot::kLowChase; }
    bool Crowded(const Vec& eye, float room) const {
        for (size_t i = 0; i < cars_.size(); ++i)
            if (i != target_ && tv::Length(tv::Sub(tv::Add(cars_[i].position, {0, .6f, 0}), eye)) < room) return true;
        return false;
    }
    // The point of the road `metres` ahead of the followed car and the direction of the road there. The chunks are walked
    // by their links: their numbers and distances start anywhere on the lap.
    struct Spot { Vec at{}, way{0, 0, 1}; size_t chunk = 0; };
    Spot Along(float metres) const {
        // The course line of an import runs metres below its road: the car tells by how much, the ground says the rest.
        Spot s = Line(metres);
        s.at[1] += position_[1] - Line(0).at[1];
        float ground = 0;
        if (course_.Ground({s.at[0], s.at[1] + 3, s.at[2]}, 9, ground)) s.at[1] = ground;
        return s;
    }
    Spot Line(float metres) const {
        const auto& chunks = track_->chunks;
        Spot s{position_, heading_, chunk_};
        if (chunk_ >= chunks.size()) return s;
        for (size_t walked = 0; walked <= chunks.size(); ++walked) {
            const size_t next = chunks[s.chunk].next;
            if (next >= chunks.size() || next == s.chunk) return s;
            const Vec from = Origin(chunks[s.chunk]), leg = tv::Sub(Origin(chunks[next]), from);
            const float length = std::hypot(leg[0], leg[2]);
            if (length > .01f) s.way = Level(leg);
            if (walked == 0) metres += std::clamp(tv::Dot(tv::Sub(position_, from), s.way), 0.f, length);
            if (metres <= length) { s.at = tv::Add(from, leg, length > .01f ? metres / length : 0); return s; }
            metres -= length, s.at = tv::Add(from, leg), s.chunk = next;
        }
        return s;
    }
    static Vec Origin(const gt2::TrackChunk& c) {
        if (c.hasRouteEdges) return tv::Add({}, tv::Add(tv::Metres(c.routeLeft.data()), tv::Metres(c.routeRight.data())), .5f);
        return tv::Metres(c.origin.data());
    }
    // Would the original's camera see the car on the rest of its part?
    bool Sees(uint32_t record, int type, float here, float left) const {
        if (type == 1) return true;
        const uint32_t path = record + (type == 3 ? 0x1C : 0x18);
        const float from = float(records_.S32(record + 8) / 65536.0), span = Ahead(from, float(records_.S32(record + 12) / 65536.0));
        int seen = 0, looks = 0;
        for (int i = 0; i < 8; ++i) {
            const float at = left * (float(i) + .5f) / 8;
            int32_t eye[3]{};
            gt2::camera::PathPosition(records_, path, int32_t(4096 * std::clamp(Ahead(from, here + at) / std::max(1.f, span), 0.f, 1.f)), eye);
            ++looks, seen += Visible(tv::Metres(eye), Along(at).at);
        }
        return seen * 100 >= looks * 60;
    }
    bool Visible(const Vec& eye, const Vec& road, float height = .9f) const {
        const Vec car = tv::Add(road, {0, height, 0});
        // Seen from the lens, but not through whatever the camera itself is fixed to.
        const Vec way = tv::Sub(eye, car);
        const float d = tv::Length(way);
        return d < 1.5f || course_.Clear(car, tv::Add(car, way, std::max(.1f, (d - .6f) / d)));
    }

    // A camera beside the road ahead, for a course that has none (or none that sees the car).
    bool Place(float here) {
        const float span = std::clamp(Pace() * (5 + 2 * Chance(2)), 110.f, 420.f);
        struct { float score = 0; Vec eye{}; float along = 0; size_t chunk = 0; int side = 0; } best;
        constexpr int kLooks = 9;
        std::array<Vec, kLooks> road;
        for (int i = 0; i < kLooks; ++i) road[size_t(i)] = i == 0 ? position_ : Along(span * float(i) / (kLooks - 1)).at;
        constexpr float heights[] = {.8f, 1.7f, 3.4f, 6.5f};
        for (float along : {.35f, .5f, .65f, .8f}) {
            const Spot spot = Along(span * along);
            const Vec right = tv::Unit(tv::Cross(spot.way, {0, 1, 0}));
            for (int side : {-1, 1}) {
                const Vec out = tv::Add({}, right, float(side)), chest = tv::Add(spot.at, {0, 1.2f, 0});
                const float wall = 40 * course_.Hit(chest, tv::Add(chest, out, 40)); // a barrier, a house, a slope
                for (int beyond = 0; beyond < 2; ++beyond) {
                    // Before the barrier, or behind it on something to stand on.
                    const float away = beyond ? wall + 1.5f : std::min(8.5f + 5 * Chance(3), wall - .5f);
                    if (away < 4.5f || away > 24 || (beyond && wall > 20)) continue;
                    const Vec foot = tv::Add(spot.at, out, away);
                    float ground = 0;
                    if (!course_.Ground({foot[0], spot.at[1] + 7, foot[2]}, 14, ground)) {
                        if (beyond) continue;
                        ground = spot.at[1];
                    }
                    for (int h = 0; h < 4; ++h) {
                        const Vec eye{foot[0], ground + heights[h], foot[2]};
                        if (away < 6.5f && heights[h] < 3) continue; // not on the racing line
                        float score = 0;
                        for (int i = 0; i < kLooks; ++i) score += Visible(eye, road[size_t(i)], .35f) ? /* down to the wheels */ (i > 0 && i < kLooks - 1 ? 1.f : .7f) : 0;
                        if (score < 5.2f) continue;
                        // Low and close is livelier; a change of side and of height keeps the film from repeating itself.
                        score += (side != lastSide_ ? .8f : 0) + (h == int(Chance(4) * 3.99f) ? 1.1f : 0) + .5f * Chance(uint32_t(10 + h * 7 + side * 3 + int(along * 20)));
                        if (Crowded(eye, 4)) score -= 3;
                        if (score > best.score) best = {score, eye, along, spot.chunk, side};
                    }
                }
            }
        }
        if (best.score <= 0) return false;
        shot_ = Shot::kPlaced, placed_ = best.eye, placedChunk_ = int(best.chunk), lastSide_ = best.side, placedFrom_ = here, placedSpan_ = span;
        Settle(placed_);
        return true;
    }

    // ------------------------------------------------ the shots beside the car
    // Right, up and ahead of the car, `t` = 0..1 through the shot.
    Vec Mount(Shot shot, float t) const {
        switch (shot) {
        case Shot::kLowChase: return {side_ * (1.5f - .5f * t), .75f, -5.4f + .5f * t};
        case Shot::kLead: return {side_ * (1.9f - 2.6f * t), .85f, 6.4f - .8f * t};
        case Shot::kSide: return {side_ * 4.3f, 1.f, -3.f + 5.2f * t};
        case Shot::kWheel: return {side_ * 1.6f, .8f, -3.1f};
        case Shot::kCrane: return {side_ * (3.f - 2 * t), 5.6f - 3.4f * t, -9.5f + 1.5f * t};
        default: return {};
        }
    }
    static float Lens(Shot shot) { return shot == Shot::kSide ? 185.f : shot == Shot::kWheel ? 165.f : shot == Shot::kLead ? 225.f : 215.f; }
    // The wheel camera is bolted to the car; the others float with the way it travels, so a slide shows.
    const Vec& Frame3(Shot shot) const { return shot == Shot::kWheel ? facing_ : heading_; }
    Vec Hang(Shot shot, float t) const {
        const Vec m = Mount(shot, t), &ahead = Frame3(shot), right = tv::Unit(tv::Cross(ahead, {0, 1, 0}));
        return tv::Add(tv::Add(tv::Add(position_, right, m[0]), ahead, m[2]), {0, 1, 0}, m[1]);
    }
    float Room(const Vec& eye) const {
        const Vec car = tv::Add(position_, {0, 1.1f, 0});
        const Vec way = tv::Sub(eye, car);
        const float d = std::max(.1f, tv::Length(way)), t = course_.Hit(car, tv::Add(car, way, (d + .4f) / d));
        return t >= 1 ? 1 : std::max(.35f, t * (d + .4f) / d - .4f / d);
    }
    bool Ride() {
        constexpr std::array<Shot, 5> all{Shot::kSide, Shot::kLowChase, Shot::kLead, Shot::kWheel, Shot::kCrane};
        const uint32_t first = uint32_t(Chance(5) * 4.99f);
        const float nearer = Chance(6) < .5f ? -1.f : 1.f;
        for (uint32_t i = 0; i < all.size(); ++i) {
            const Shot shot = all[(first + i) % all.size()];
            if (shot == lastRide_) continue;
            for (float side : {nearer, -nearer}) {
                side_ = side;
                bool fits = true;
                for (float t : {0.f, .5f, 1.f}) {
                    const Vec eye = Hang(shot, t);
                    fits = fits && Room(eye) > .97f && !Crowded(eye, shot == Shot::kSide || shot == Shot::kLead ? 4.f : 3.f);
                }
                if (!fits) continue;
                shot_ = lastRide_ = shot;
                length_ = 5 + 2 * Chance(7);
                Settle(eye_);
                return true;
            }
        }
        side_ = 1;
        return false;
    }

    // ------------------------------------------------ the operator
    struct Aim { float yaw, pitch, distance; };
    static Aim Look(const Vec& eye, const Vec& at) {
        const Vec d = tv::Sub(at, eye);
        return {std::atan2(d[0], d[2]), std::atan2(d[1], std::hypot(d[0], d[2])), tv::Length(d)};
    }
    // What the picture is about: the car, a little ahead of it, and a little towards a rival it is fighting.
    Vec Subject() const {
        const float pace = Pace();
        Vec at = tv::Add(tv::Add(position_, {0, .55f, 0}), heading_, std::min(1.1f, pace * .03f));
        float weight = 0;
        Vec rival{};
        for (size_t i = 0; i < cars_.size(); ++i) {
            if (i == target_) continue;
            const Vec d = tv::Sub(cars_[i].position, position_);
            const float w = std::clamp((14 - tv::Length(d)) / 9, 0.f, 1.f);
            if (w > 0) rival = tv::Add(rival, d, w), weight += w;
        }
        return weight > 0 ? tv::Add(at, rival, .22f / std::max(1.f, weight)) : at;
    }
    float Rivalry() const {
        float most = 0;
        for (size_t i = 0; i < cars_.size(); ++i)
            if (i != target_) most = std::max(most, std::clamp((14 - tv::Length(tv::Sub(cars_[i].position, position_))) / 9, 0.f, 1.f));
        return most;
    }
    float Framing(float distance) const { // the car (4.4 m) fills size_ of a 4:3 picture's width
        const float h = size_ * (1 - .25f * Rivalry()) * 320 * distance / 4.4f;
        return std::log(std::clamp(h, 170.f, 2100.f));
    }
    Vec RideEye(float dt) {
        const float t = std::clamp(float(seconds_ - started_) / std::max(1.f, length_), 0.f, 1.f);
        const Vec wanted = Hang(shot_, t);
        const float room = Room(wanted);
        arm_ = cut_ || room < arm_ ? room : arm_ + (room - arm_) * Ease(dt, .5f);
        const Vec car = tv::Add(position_, {0, 1.1f, 0});
        Vec eye = arm_ < 1 ? tv::Add(car, tv::Sub(wanted, car), arm_) : wanted;
        float ground = 0;
        if (course_.Ground({eye[0], std::max(eye[1], position_[1]) + 1.2f, eye[2]}, 6, ground)) {
            const float lift = std::max(0.f, ground + .4f - eye[1]);
            floor_ = cut_ || lift > floor_ ? lift : floor_ + (lift - floor_) * Ease(dt, .4f);
        } else floor_ = cut_ ? 0 : floor_ * (1 - Ease(dt, .4f));
        eye[1] += floor_;
        return eye;
    }
    Vec RideSubject() const {
        const Vec& ahead = Frame3(shot_);
        const float reach = shot_ == Shot::kLowChase ? 5.f : shot_ == Shot::kWheel ? 9.f : shot_ == Shot::kCrane ? 3.f : 0;
        return tv::Add(tv::Add(position_, {0, shot_ == Shot::kWheel ? .5f : .65f, 0}), ahead, reach);
    }
    // A cut: the new camera already looks at the car and is already turning with it.
    void Settle(const Vec& eye) {
        eye_ = eye;
        if (Riding()) { zoom_ = std::log(Lens(shot_)); return; }
        const Vec at = Subject();
        const Aim now = Look(eye, at), then = Look(eye, tv::Add(at, speed_, .05f));
        yaw_ = now.yaw, pitch_ = now.pitch;
        yawRate_ = Limit(std::remainder(then.yaw - now.yaw, 2 * kPi) / .05f), pitchRate_ = Limit((then.pitch - now.pitch) / .05f);
        zoom_ = Framing(now.distance);
    }
    static float Limit(float rate) { constexpr float most = 230 * kPi / 180; return std::clamp(rate, -most, most); }
    void Move(float dt, const Vec& original) {
        if (shot_ == Shot::kFixed) { eye_ = original; return; }
        float yaw, pitch, shake = 0;
        if (Riding()) {
            eye_ = RideEye(dt);
            const Aim a = Look(eye_, RideSubject());
            yaw = a.yaw, pitch = a.pitch;
            shake = shot_ == Shot::kCrane ? 1 : 2;
        } else {
            const Vec before = eye_;
            eye_ = shot_ == Shot::kPlaced ? placed_ : original;
            const Vec at = Subject();
            const Aim now = Look(eye_, at);
            // The operator turns with the car's own angular speed and closes what is left of the error.
            const Vec glide = dt > 0 && !cut_ ? tv::Add({}, tv::Sub(eye_, before), 1 / dt) : Vec{};
            const Aim then = Look(eye_, tv::Add(at, tv::Sub(speed_, glide), .03f));
            float left = dt;
            while (left > 0) { // small steps: the same picture at 30 and at 144 frames a second
                const float s = std::min(left, 1.f / 240);
                left -= s;
                const float missYaw = std::remainder(now.yaw - left * std::remainder(then.yaw - now.yaw, 2 * kPi) / .03f - yaw_, 2 * kPi);
                const float missPitch = now.pitch - left * (then.pitch - now.pitch) / .03f - pitch_;
                const float wantYaw = Limit(std::remainder(then.yaw - now.yaw, 2 * kPi) / .03f + 7 * missYaw);
                const float wantPitch = Limit((then.pitch - now.pitch) / .03f + 7 * missPitch);
                yawRate_ += (wantYaw - yawRate_) * Ease(s, .045f), pitchRate_ += (wantPitch - pitchRate_) * Ease(s, .045f);
                yaw_ += yawRate_ * s, pitch_ = std::clamp(pitch_ + pitchRate_ * s, -1.4f, 1.4f);
            }
            // The lens follows where the car will be, wide in time for the pass and slowly close again.
            const float goal = std::min(Framing(now.distance), Framing(Look(eye_, tv::Add(at, speed_, .35f)).distance));
            zoom_ += (goal - zoom_) * Ease(dt, goal < zoom_ ? .22f : .42f);
            yaw = yaw_, pitch = pitch_;
            // The air of a car passing close by.
            shake = 1.6f + 5 * std::clamp((9 - now.distance) / 6, 0.f, 1.f) * std::clamp(Pace() / 45, 0.f, 1.f);
        }
        const float pixel = 1 / (4.5f * std::exp(zoom_)), t = float(std::fmod(seconds_, 3600)); // of a 1080 line picture
        // Hands that follow a car are never quite still. A car that stands needs no following: on the grid, where the
        // replay waits for seconds, the same tremble reads as a shaking screen, so there the camera is on its tripod.
        const float moving = std::clamp((Pace() - 1) / 14, 0.f, 1.f);
        hands_ = cut_ ? moving : hands_ + (moving - hands_) * Ease(dt, .6f);
        const float sway = Riding() ? 0.f : 3.2f * hands_;
        shake *= hands_;
        yaw += pixel * (sway * (std::sin(t * 1.1f) + .6f * std::sin(t * 2.3f + 1)) + shake * std::sin(t * 31) * .5f * std::sin(t * 7.3f));
        pitch += pixel * (sway * (.7f * std::sin(t * .9f + 2) + .5f * std::sin(t * 1.9f)) + shake * std::sin(t * 37 + 1) * .5f * std::sin(t * 5.9f + 2));
        forward_ = {std::sin(yaw) * std::cos(pitch), std::sin(pitch), std::cos(yaw) * std::cos(pitch)};
    }
};

} // namespace gt2game

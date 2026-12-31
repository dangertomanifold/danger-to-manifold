// The replays' television camera (tools/gt2game/tv_camera.h) on a small made-up course: a ring of road with a wall.
#include "../tools/gt2game/tv_camera.h"
#include <cstdio>
#include <cstring>

using gt2game::TvCamera;
namespace tv = gt2game::tv;
namespace {
int failures = 0;
void Check(bool ok, const char* what) {
    if (!ok) { std::printf("FAIL  %s\n", what); ++failures; }
}
constexpr float kPi = 3.14159265f, kRadius = 200;
constexpr int kChunks = 64;
tv::Vec Ring(float turn, float radius, float y = 0) { return {radius * std::cos(turn), y, radius * std::sin(turn)}; }

gt2::Track Course() {
    gt2::Track t;
    t.courseLength = int32_t(2 * kPi * kRadius * 65536);
    for (int i = 0; i < kChunks; ++i) {
        gt2::TrackChunk c;
        const auto p = Ring(2 * kPi * float(i) / kChunks, kRadius, -10); // the line of an import lies below its road
        for (size_t k = 0; k < 3; ++k) c.origin[k] = int32_t(p[k] * 65536);
        c.next = uint16_t((i + 1) % kChunks), c.prev = uint16_t((i + kChunks - 1) % kChunks);
        t.chunks.push_back(c);
    }
    return t;
}
// The ground, and a wall 12 m outside the line.
gt2::GltfMesh Mesh() {
    gt2::GltfMesh m;
    m.primitives.emplace_back();
    auto& part = m.primitives.back();
    auto quad = [&](const tv::Vec& a, const tv::Vec& b, const tv::Vec& c, const tv::Vec& d) {
        const auto first = uint32_t(part.vertices.size());
        for (const auto& v : {a, b, c, d}) { gt2::GltfVertex g; g.position = v; part.vertices.push_back(g); }
        for (uint32_t i : {0u, 1u, 2u, 0u, 2u, 3u}) part.indices.push_back(first + i);
    };
    for (int i = 0; i < 180; ++i) {
        const float a = 2 * kPi * float(i) / 180, b = 2 * kPi * float(i + 1) / 180;
        quad(Ring(a, 160), Ring(b, 160), Ring(b, 240), Ring(a, 240));
        quad(Ring(a, 212), Ring(b, 212), Ring(b, 212, 2.5f), Ring(a, 212, 2.5f));
    }
    return m;
}
gt2::camera::CameraProjection Original() {
    gt2::camera::CameraProjection p;
    p.rows[0][0] = p.rows[2][2] = 1, p.rows[1][1] = -1;
    p.right[0] = p.up[1] = p.forward[2] = 1;
    return p;
}
struct Film { std::vector<tv::Vec> eyes; std::vector<int> shots; double inFrame = 0, longest = 0, most = 0; bool sane = true; };
Film Run(const gt2::Track& track, const gt2::GltfMesh& mesh, float perSecond, float seconds) {
    TvCamera camera;
    camera.Setup(track, &mesh, {});
    Film film;
    double cut = 0;
    const float speed = 45;
    tv::Vec lastForward{};
    for (int i = 0; float(i) < seconds * perSecond; ++i) {
        const double time = i / double(perSecond);
        const float along = float(speed * time), turn = along / kRadius;
        const TvCamera::Car cars[] = {{Ring(turn, kRadius), {-std::sin(turn), 0, std::cos(turn)}}, {Ring(turn - .05f, kRadius + 3), {-std::sin(turn), 0, std::cos(turn)}}};
        const float lap = 2 * kPi * kRadius;
        camera.Update({time, cars, 0, int(std::fmod(turn, 2 * kPi) / (2 * kPi) * kChunks) % kChunks, int32_t(std::fmod(along, lap) * 65536), 0}, {});
        auto p = Original();
        camera.Apply(p);
        if (camera.Cut()) cut = time, film.shots.push_back(int(camera.Current()));
        else film.most = std::max(film.most, double(std::acos(std::clamp(tv::Dot(lastForward, camera.Forward()), -1.f, 1.f))) * perSecond);
        lastForward = camera.Forward();
        film.longest = std::max(film.longest, time - cut);
        film.eyes.push_back(camera.Eye());
        float at[3];
        for (int r = 0; r < 3; ++r) at[r] = p.rows[r][0] * cars[0].position[0] + p.rows[r][1] * .7f + p.rows[r][2] * cars[0].position[2] + p.rows[r][3];
        film.inFrame += at[2] > 0 && std::abs(at[0] / at[2] * p.H) < 213 && std::abs(at[1] / at[2] * p.H) < 120;
        film.sane = film.sane && std::isfinite(p.rows[0][3]) && p.H >= 160 && p.H <= 2101 && camera.Eye()[1] > .3f &&
                    std::abs(std::hypot(std::hypot(p.right[0], p.right[1]), p.right[2]) - 1) < .001f;
    }
    film.inFrame /= double(film.eyes.size());
    return film;
}
} // namespace

int main() {
    const auto track = Course();
    const auto mesh = Mesh();
    tv::Course course;
    course.Build(track, &mesh);
    Check(course.Triangles() == 720, "every triangle of the mesh");
    Check(std::abs(course.Hit({200, 1, 0}, {224, 1, 0}) - .5f) < .01f, "a wall is met where it stands");
    Check(course.Clear({200, 4, 0}, {224, 4, 0}) && course.Clear({200, 1, 0}, {190, 1, 40}), "nothing above it or beside it");
    float ground = 5;
    Check(course.Ground({200, 3, 1}, 9, ground) && std::abs(ground) < .01f, "the ground below");
    Check(!course.Ground({100, 3, 0}, 9, ground), "no ground beside the course");
    const Film film = Run(track, mesh, 60, 60), again = Run(track, mesh, 60, 60), slow = Run(track, mesh, 30, 60);
    std::printf("%zu shots, car in frame %.1f %%, longest %.1f s, fastest turn %.0f deg/s\n", film.shots.size(), film.inFrame * 100, film.longest, film.most * 180 / kPi);
    Check(film.sane && slow.sane, "a proper picture in every frame");
    Check(film.inFrame > .97 && slow.inFrame > .97, "the car stays in the frame");
    Check(film.shots.size() >= 8 && film.shots.size() <= 20 && film.longest < 14.1, "it cuts now and then, not all the time");
    Check(film.most < 300 * kPi / 180, "no whipping round");
    int placed = 0, riding = 0;
    for (int s : film.shots) (s == int(TvCamera::Shot::kPlaced) ? placed : riding)++;
    Check(placed > riding && riding > 1, "cameras beside the road, and some beside the car");
    Check(film.eyes == again.eyes, "the same replay gives the same film");
    Check(slow.shots == film.shots, "the same shots at 30 and 60 frames");
    // A pause: time stands still and so does the picture.
    TvCamera camera;
    camera.Setup(track, &mesh, {});
    const TvCamera::Car car[] = {{Ring(0, kRadius), {0, 0, 1}}};
    for (int i = 0; i < 40; ++i) camera.Update({1.0, car, 0, 0, 0, 0}, {});
    const auto eye = camera.Eye(), look = camera.Forward();
    camera.Update({1.0, car, 0, 0, 0, 0}, {});
    Check(eye == camera.Eye() && look == camera.Forward(), "a paused replay stands still");
    camera.Update({1.0 - 1. / 30, car, 0, 0, 0, 0}, {});
    Check(!camera.Cut() && eye == camera.Eye(), "a pause that steps back by part of a step does not cut");
    std::printf(failures ? "%d replay camera checks failed\n" : "replay camera checks passed\n", failures);
    return failures != 0;
}

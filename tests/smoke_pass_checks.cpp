// Our smoke in its own small target (RenderOptions::smokeDivisor) against the plain way, every puff blended into the scene: the same
// picture within a few levels, nothing over what stands in front of the smoke, and the scene pass goes on after it with its depth.
#include "offscreen_car_audit.h"
#include "gt2view/hud.h"
#include "gt2view/smoke.h"
#include "gt2view/vk_scene_renderer.h"
#include <array>
#include <cstdio>
#include <memory>

using namespace gt2view;
namespace {
constexpr int kSide = 192;
void Require(bool value, const char* message) { if (!value) throw std::runtime_error(message); }
// A camera at the origin that looks along -Z, near plane 0.1, reversed Z.
constexpr float kLens = 1.5f;
constexpr std::array<float, 16> kCamera{kLens, 0, 0, 0, 0, -kLens, 0, 0, 0, 0, 0, -1, 0, 0, .1f, 0};
void Wall(std::vector<SceneVertex>& out, float x0, float x1, float y0, float y1, float distance, std::array<float, 3> colour) {
    const float at[6][2] = {{x0, y0}, {x1, y0}, {x1, y1}, {x0, y0}, {x1, y1}, {x0, y1}};
    for (const auto& p : at) {
        SceneVertex v{};
        v.pos[0] = p[0], v.pos[1] = p[1], v.pos[2] = -distance;
        std::copy(colour.begin(), colour.end(), v.color);
        out.push_back(v);
    }
}
} // namespace

int main() {
    std::unique_ptr<Device> device;
    try { device = std::make_unique<Device>(); }
    catch (const std::exception& e) { std::fprintf(stderr, "smoke_pass_checks skipped: %s\n", e.what()); return 0; }
    try {
        VkContext context(device->existing);
        VkSceneRenderer renderer(context, VkExtent2D{kSide, kSide}, VK_FORMAT_R8G8B8A8_UNORM);
        renderer.EnableDecodedTextures(false);
        const auto pictures = SmokeCloud::Textures();
        renderer.UploadExternalTexture(Hud::kSmokeTexelBase, uint32_t(pictures.size()), pictures.data());

        const float eye[3] = {}, right[3] = {1, 0, 0}, up[3] = {0, 1, 0}, forward[3] = {0, 0, -1};
        SmokeCloud cloud;
        for (int i = 0; i < 60; i++) {
            cloud.Step();
            for (size_t w = 0; w < 4; w++) cloud.Tyre(w, {-1.2f + .7f * float(w) + .02f * float(i), -1.4f, -8.f - .05f * float(i)}, 1, 0);
        }
        const auto puffs = cloud.Geometry(eye, right, up, forward, 1, {.9f, .9f, .9f}, Hud::kSmokeTexelBase);
        Require(puffs.size() > 300, "the cloud has puffs");
        const auto area = SmokeCloud::Area(puffs, kCamera.data());
        Require(area[0] < area[2] && area[1] < area[3] && area[2] - area[0] < 1, "the smoke's area of the picture");

        std::vector<SceneVertex> walls;
        Wall(walls, -40, 40, -40, 40, 30, {.2f, .3f, .5f});        // behind the smoke
        Wall(walls, -.1f, 1.5f, -.6f, .05f, 3, {.7f, .1f, .1f});  // a car in front of it
        Wall(walls, -1.5f, -.6f, -.9f, .1f, 4, {.1f, .8f, .1f});  // drawn after the smoke, in front of it
        Wall(walls, -.1f, 1.5f, -.7f, .2f, 5, {.9f, .9f, .1f});   // drawn after the smoke, behind the car
        renderer.SetVertices(0, walls);
        renderer.SetVertices(100, puffs);
        std::vector<DrawItem> items(5);
        for (size_t i = 0; i < 5; i++) {
            std::copy(kCamera.begin(), kCamera.end(), items[i].mvp);
            items[i].space = kSpaceWorld;
            items[i].firstVertex = uint32_t(i < 2 ? i : i - 1) * 6, items[i].vertexCount = 6;
        }
        items[2].firstVertex = 100, items[2].vertexCount = uint32_t(puffs.size()), items[2].blend = kBlendAlpha, items[2].softParticle = 3;
        std::copy(area.begin(), area.end(), items[2].scissor);

        const auto render = [&](uint32_t divisor, uint32_t msaa, bool effects) {
            RenderOptions options;
            options.msaa = msaa, options.smokeDivisor = divisor, options.edgeSmoothing = options.bloom = effects;
            renderer.SetOptions(options);
            renderer.Draw(items, {}, items.size());
            const auto picture = renderer.SceneForAudit();
            Require(renderer.SmokePassForAudit() == (divisor > 1 || (divisor == 1 && (msaa > 1 || effects))), "which way the smoke is drawn");
            return picture;
        };
        const auto at = [&](const std::vector<uint8_t>& p, float x, float y, float distance) { // the pixel of a point
            const int px = int((x * kLens / distance * .5f + .5f) * kSide), py = int((-y * kLens / distance * .5f + .5f) * kSide);
            return &p[(size_t(py) * kSide + size_t(px)) * 4];
        };
        for (const uint32_t msaa : {1u, 4u})
            for (const bool effects : {false, true}) {
                items[2].vertexCount = 0;
                const auto clear = render(0, msaa, effects);
                items[2].vertexCount = uint32_t(puffs.size());
                const auto plain = render(0, msaa, effects);
                for (const uint32_t divisor : {1u, 2u, 4u}) {
                    const auto fast = render(divisor, msaa, effects);
                    double sum = 0, smoke = 0;
                    int most = 0;
                    for (size_t i = 0; i < plain.size(); i++) {
                        if (i % 4 == 3) continue;
                        const int apart = std::abs(int(plain[i]) - int(fast[i]));
                        sum += apart, smoke += std::abs(int(plain[i]) - int(clear[i])), most = std::max(most, apart);
                    }
                    std::printf("msaa %u effects %d divisor %u: differs %.2f %% of what the smoke changes, at most %d\n", msaa, int(effects), divisor, 100 * sum / smoke, most);
                    Require(smoke > 1e5 && sum < smoke * .08, "the fast smoke looks like the plain one");
                    if (!effects)
                        for (const auto& point : std::array<std::array<float, 3>, 3>{{{.1f, -.5f, 3}, {1.f, -.3f, 3}, {-1.f, -.4f, 4}}})
                            Require(std::equal(at(clear, point[0], point[1], point[2]), at(clear, point[0], point[1], point[2]) + 3, at(fast, point[0], point[1], point[2])),
                                    "what stands before the smoke stays as it was");
                }
            }
        std::printf("smoke pass checks passed\n");
        return 0;
    } catch (const std::exception& e) { std::printf("FAIL: %s\n", e.what()); return 1; }
}

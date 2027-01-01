// The iconic colours (gt2formats/special_paint.h) on real bodies: argv = disc, model set or "-", output folder under work/, ids...
// One sheet a car: its first factory paints, then iconic colours, each with its swatch under it.
#include "offscreen_car_audit.h"
#include "gt2formats/car_info.h"
#include "gt2formats/gtmode_tables.h"
#include "gt2formats/model_set.h"
#include "gt2formats/png_reader.h"
#include "gt2formats/special_paint.h"
#include "gt2export/png_writer.h"
#include "gt2view/menu_view.h"
#include "gt2vfs/gtfs.h"
#include "../tools/gt2game/showroom_page.h"
#include <cstring>
#include <iostream>

int main(int argc, char** argv) {
    try {
        if (argc < 5) throw std::runtime_error("special_paint_audit disc pack output ids ...");
        namespace special = gt2::special;
        const std::filesystem::path output = argv[3];
        std::filesystem::create_directories(output);
        gt2::DiscImage disc(argv[1]);
        gt2::GtfsVolume vol(disc);
        if (std::string(argv[2]) != "-") gt2::gt4ModelSetRoot = argv[2], gt2::gt4ModelSetEnabled = true;
        gt2::modernCarReflections = gt2::carReflections = true;
        constexpr int kW = 400, kH = 260, kColumns = 5;
        Device device;
        gt2view::VkContext context(device.existing);
        gt2view::VkSceneRenderer renderer(context, {uint32_t(kW), uint32_t(kH)}, VK_FORMAT_R8G8B8A8_UNORM);
        gt2view::RenderOptions options;
        options.msaa = 2, options.smoothTextures = true;
        renderer.SetOptions(options);
        renderer.EnableDecodedTextures(true);
        std::fill_n(renderer.clearColor, 3, .22f);
        gt2view::MenuCarView car(renderer, vol);
        car.LoadMenuReflection();
        int failures = 0;
        for (int i = 4; i < argc; i++) try {
            const std::string id = argv[i];
            if (!car.Use(gt2::PackCarId(id))) throw std::runtime_error("did not load");
            std::cout << id << (car.TakesSpecial() ? " takes" : " takes no") << " iconic colours\n";
            std::vector<uint32_t> paints{0, 1, 2, 3, 4};
            for (const uint32_t n : special::kShelf) paints.push_back(special::Index(0, n));
            const int rows = int(paints.size() + kColumns - 1) / kColumns;
            std::vector<uint8_t> sheet(size_t(kW * kColumns) * size_t(kH * rows) * 4, 255);
            for (size_t k = 0; k < paints.size(); k++) {
                std::vector<gt2view::DrawItem> items;
                car.Append(items, gt2game::ShowroomView(double(kW) / kH, 2500, {80, 60, 1120, 600}), int(paints[k]), float(kW) / kH, false);
                const auto file = output / "one.png";
                renderer.Draw(items, file.string(), items.size()), renderer.WaitFrame();
                const auto picture = gt2::ReadPngFile(file.string());
                const uint32_t number = special::IndexNumber(paints[k]);
                for (int y = 0; y < kH; y++) for (int x = 0; x < kW; x++) {
                    uint8_t* to = &sheet[(size_t(int(k) / kColumns * kH + y) * size_t(kW * kColumns) + size_t(int(k) % kColumns * kW + x)) * 4];
                    std::memcpy(to, &picture.rgba[(size_t(y) * kW + size_t(x)) * 4], 3);
                    if (number && y >= kH - 24 && x < 90) for (int c = 0; c < 3; c++) to[c] = uint8_t(special::Of(number).rgb >> c * 8);
                }
            }
            gt2::WritePngRgba((output / (id + ".png")).string(), kW * kColumns, kH * rows, sheet);
        } catch (const std::exception& e) { failures++; std::cerr << argv[i] << ": " << e.what() << "\n"; }
        return failures ? 1 : 0;
    } catch (const std::exception& e) { std::cerr << "special paint audit: " << e.what() << "\n"; return 1; }
}

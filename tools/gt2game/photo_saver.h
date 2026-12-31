#pragma once
// Ours: the photo mode's files (photo_mode.h).
#include "gt2export/png_deflate.h"
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <ctime>
#include <exception>
#include <filesystem>
#include <future>
#include <stdexcept>
#include <string>
#include <system_error>
#include <utility>
#include <vector>

namespace gt2game {

// Writes the pictures in the background: GT2 in the user's Pictures folder, one file each.
class PhotoSaver {
public:
    explicit PhotoSaver(std::filesystem::path folder) : folder_(std::move(folder)) {}
    bool Busy() const { return job_.valid(); }
    void Save(std::vector<uint8_t> rgba, int width, int height) {
        job_ = std::async(std::launch::async, [folder = folder_, rgba = std::move(rgba), width, height] {
            namespace fs = std::filesystem;
            if (folder.empty()) throw std::runtime_error("no Pictures folder");
            fs::create_directories(folder);
            const std::time_t now = std::time(nullptr);
            char name[48];
            std::strftime(name, sizeof name, "GT2 %Y-%m-%d %H-%M-%S", std::localtime(&now));
            fs::path file = folder / (std::string(name) + ".png");
            for (int i = 2; fs::exists(file); i++) file = folder / (std::string(name) + " " + std::to_string(i) + ".png");
            // Under a passing name first: a half-written picture is never left as a finished one. The folder's own name may hold any letter.
            const fs::path part = folder / "photo.part";
            const std::vector<uint8_t> png = gt2::PngRgbaCompressed(width, height, rgba);
            std::FILE* f =
#ifdef _WIN32
                _wfopen(part.c_str(), L"wb");
#else
                std::fopen(part.c_str(), "wb");
#endif
            const bool written = f && std::fwrite(png.data(), 1, png.size(), f) == png.size();
            if ((f && std::fclose(f) != 0) || !written) {
                std::error_code ignored;
                fs::remove(part, ignored);
                throw std::runtime_error("cannot write the picture");
            }
            fs::rename(part, file);
            return file.filename().string();
        });
    }
    // True once, when a picture is done: its name, or what went wrong.
    bool Done(std::string& name, std::string& error) {
        if (!job_.valid() || job_.wait_for(std::chrono::seconds(0)) != std::future_status::ready) return false;
        name.clear(), error.clear();
        try { name = job_.get(); } catch (const std::exception& e) { error = e.what(); }
        return true;
    }

private:
    std::filesystem::path folder_;
    std::future<std::string> job_; // a race left meanwhile waits for it
};

} // namespace gt2game

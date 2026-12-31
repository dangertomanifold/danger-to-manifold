#include "game/audio/sound_files.h"

#include <filesystem>
#include <fstream>
#include <iterator>
#include <map>
#include <mutex>
#include <vector>

#include "game/audio/recorded_engine.h"

namespace gt2::audio {
std::span<const uint8_t> SoundFile(const std::string& name) {
    static std::mutex lock;
    static std::map<std::string, std::vector<uint8_t>> files;
    const std::lock_guard guard(lock);
    const auto [at, fresh] = files.try_emplace(name);
    if (fresh) {
        std::error_code none;
        const auto path = RecordedEngineFolder() / name;
        if (std::filesystem::is_regular_file(path, none)) {
            std::ifstream in(path, std::ios::binary);
            at->second.assign(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
        }
    }
    return at->second;
}
}

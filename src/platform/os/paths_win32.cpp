// The Windows implementation of the OS services of paths.h.
#include "platform/os/paths.h"

#include <windows.h>
#include <objbase.h>
#include <shlobj.h>
#include <cstdlib>

namespace gt2::os {

std::filesystem::path ExecutableDir() {
    char path[MAX_PATH] = {};
    GetModuleFileNameA(nullptr, path, MAX_PATH);
    return std::filesystem::path(path).parent_path();
}

std::filesystem::path DataRoot() {
    // RecompLauncher: everything the game writes stays in its managed data folder.
    if (const char* path = std::getenv("RECOMPLAUNCHER_DATA"); path && *path) return std::filesystem::absolute(path);
    return ExecutableDir();
}

std::filesystem::path SavesDir() { return DataRoot() / "saves"; }

std::filesystem::path LogPath() { return DataRoot() / "gt2game.log"; }

std::filesystem::path PicturesDir() {
    static constexpr GUID kPictures = {0x33E28130, 0x4E1E, 0x4676, {0x83, 0x5A, 0x98, 0x39, 0x5C, 0x3B, 0xC3, 0xBB}}; // FOLDERID_Pictures
    PWSTR path = nullptr;
    std::filesystem::path out;
    if (SUCCEEDED(SHGetKnownFolderPath(kPictures, KF_FLAG_CREATE, nullptr, &path)) && path) out = path;
    CoTaskMemFree(path);
    return out;
}

uint32_t TickCountMs() { return uint32_t(GetTickCount()); }

} // namespace gt2::os

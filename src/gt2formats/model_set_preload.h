#pragma once
#include "gt2formats/model_set.h"
#include <memory>

namespace gt2 {
// CPU-only preparation: no renderer/device calls from the worker. Up to three workers,
// up to 96 queued cars and 256 MiB of retained geometry/textures.
void StartModelSetPreload(const std::filesystem::path& root, const std::filesystem::path& history,
                          const std::vector<std::string>& priority = {});
std::unique_ptr<ModelSetCar> CopyPreloadedModel(const std::filesystem::path& root, const std::string& id);
std::unique_ptr<GltfMesh> CopyPreloadedAuthoredMesh(const std::filesystem::path& root, const std::string& id);
void RememberModelSetCar(const std::filesystem::path& root, const std::string& id);
// Ours: the field of the race that is about to load, before everything else in the queue. The scene then finds the cars
// ready, waits for the ones being read and reads the rest itself.
void PreloadRaceCars(const std::filesystem::path& root, const std::vector<std::string>& ids);
void StopModelSetPreload();
}

#pragma once

#include <array>
#include <filesystem>
#include <set>
#include <string>
#include <vector>

#include "panel_layout.h"

namespace viewport {

struct CameraChoice {
    std::string name;
    int index = -1;

    bool operator==(const CameraChoice&) const = default;
};

struct Settings {
    std::vector<PanelPlacement> panels;
    std::set<std::string> disabledWindows;
    std::array<CameraChoice, 2> cameras;
    bool showTitleBars = true;
    int videoWidth = 1280;
    int videoHeight = 720;
    std::string saveDirectory;  // Empty means the default video folder.

    bool operator==(const Settings&) const = default;
};

// Video encoders need even dimensions; values outside 160-3840 are clamped.
int normalizeVideoDimension(int value);

// A missing file yields default settings. An unreadable or malformed file throws std::runtime_error.
Settings loadSettings(const std::filesystem::path& path);
void saveSettings(const std::filesystem::path& path, const Settings& settings);

// Returns the position of the saved camera in names/indices, or -1 if it is not connected.
int findCamera(
        const CameraChoice& choice, const std::vector<std::string>& names, const std::vector<int>& indices,
        int excludedPosition);

}  // namespace viewport

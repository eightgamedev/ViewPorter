#include "settings.h"

#include <algorithm>
#include <cstddef>
#include <fstream>
#include <stdexcept>

#include <nlohmann/json.hpp>

namespace viewport {

int normalizeVideoDimension(int value) { return std::clamp(value, 160, 3840) & ~1; }

Settings loadSettings(const std::filesystem::path& path) {
    Settings settings;
    if (!std::filesystem::exists(path)) return settings;

    std::ifstream file(path);
    if (!file) throw std::runtime_error("ファイルを開けません: " + path.string());
    try {
        const nlohmann::json json = nlohmann::json::parse(file);
        for (const auto& panel : json.at("panels")) {
            settings.panels.push_back(
                    {panel.at("key").get<std::string>(), panel.at("x").get<double>(), panel.at("y").get<double>(),
                     panel.at("width").get<double>(), panel.at("aspect").get<double>()});
        }
        settings.disabledWindows = json.at("disabled_windows").get<std::set<std::string>>();
        const auto& cameras = json.at("cameras");
        for (std::size_t i = 0; i < settings.cameras.size(); ++i) {
            settings.cameras[i] = {cameras.at(i).at("name").get<std::string>(), cameras.at(i).at("index").get<int>()};
        }
        // These keys are optional so that older settings files still load.
        settings.showTitleBars = json.value("show_title_bars", settings.showTitleBars);
        settings.saveDirectory = json.value("save_directory", settings.saveDirectory);
        if (json.contains("video_size")) {
            const auto& size = json.at("video_size");
            settings.videoWidth = normalizeVideoDimension(size.at("width").get<int>());
            settings.videoHeight = normalizeVideoDimension(size.at("height").get<int>());
        }
    } catch (const nlohmann::json::exception& error) {
        throw std::runtime_error(error.what());
    }
    return settings;
}

void saveSettings(const std::filesystem::path& path, const Settings& settings) {
    nlohmann::json json;
    json["panels"] = nlohmann::json::array();
    for (const PanelPlacement& panel : settings.panels) {
        json["panels"].push_back(
                {{"key", panel.key}, {"x", panel.x}, {"y", panel.y}, {"width", panel.width}, {"aspect", panel.aspect}});
    }
    json["disabled_windows"] = settings.disabledWindows;
    json["show_title_bars"] = settings.showTitleBars;
    json["video_size"] = {{"width", settings.videoWidth}, {"height", settings.videoHeight}};
    json["save_directory"] = settings.saveDirectory;
    json["cameras"] = nlohmann::json::array();
    for (const CameraChoice& camera : settings.cameras) {
        json["cameras"].push_back({{"name", camera.name}, {"index", camera.index}});
    }

    std::filesystem::create_directories(path.parent_path());
    // Replace the file in one step so that an interrupted write cannot corrupt it.
    std::filesystem::path temporary = path;
    temporary += ".tmp";
    std::ofstream file(temporary);
    file << json.dump(2);
    file.close();
    if (!file) throw std::runtime_error("ファイルに書き込めません: " + temporary.string());
    std::filesystem::rename(temporary, path);
}

int findCamera(
        const CameraChoice& choice, const std::vector<std::string>& names, const std::vector<int>& indices,
        int excludedPosition) {
    int sameName = -1;
    for (int position = 0; position < static_cast<int>(names.size()); ++position) {
        if (position == excludedPosition || names[position] != choice.name) continue;
        if (indices[position] == choice.index) return position;
        if (sameName < 0) sameName = position;
    }
    return sameName;
}

}  // namespace viewport

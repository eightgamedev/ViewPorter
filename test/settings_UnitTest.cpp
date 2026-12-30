#include "settings.h"

#include <gtest/gtest.h>

#include <filesystem>
#include <fstream>
#include <stdexcept>

#include <unistd.h>

namespace viewport_test {

TEST(Settings, RoundTripsAndRejectsMalformedFiles) {
    const std::filesystem::path directory =
            std::filesystem::temp_directory_path() / ("viewporter-settings-" + std::to_string(getpid()));
    const std::filesystem::path path = directory / "nested" / "settings.json";
    EXPECT_EQ(viewport::loadSettings(path), viewport::Settings{});

    viewport::Settings settings;
    settings.panels = {{"window:画像", 1, 2, 300, 1.5}, {"camera:0", 3, 4, 200, 1.25}};
    settings.disabledWindows = {"mask"};
    settings.cameras[1] = {"USB Camera", 2};
    settings.showTitleBars = false;
    settings.videoWidth = 1080;
    settings.videoHeight = 1920;
    settings.saveDirectory = "/tmp/録画";
    viewport::saveSettings(path, settings);
    EXPECT_EQ(viewport::loadSettings(path), settings);

    // A file from an older version lacks the new keys; a hand-edited size is made encodable.
    std::ofstream(path) << R"({"panels":[],"disabled_windows":[],
            "cameras":[{"name":"","index":-1},{"name":"","index":-1}]})";
    EXPECT_EQ(viewport::loadSettings(path), viewport::Settings{});
    std::ofstream(path) << R"({"panels":[],"disabled_windows":[],
            "cameras":[{"name":"","index":-1},{"name":"","index":-1}],
            "video_size":{"width":1281,"height":99999}})";
    EXPECT_EQ(viewport::loadSettings(path).videoWidth, 1280);
    EXPECT_EQ(viewport::loadSettings(path).videoHeight, 3840);

    std::ofstream(path) << "{\"panels\":";
    EXPECT_THROW(viewport::loadSettings(path), std::runtime_error);
    std::filesystem::remove_all(directory);
}

TEST(Settings, FindsSavedCameraAfterItsIndexChanges) {
    const std::vector<std::string> names{"A", "B", "A"};
    const std::vector<int> indices{0, 2, 4};
    EXPECT_EQ(viewport::findCamera({"A", 4}, names, indices, -1), 2);
    EXPECT_EQ(viewport::findCamera({"B", 9}, names, indices, -1), 1);
    EXPECT_EQ(viewport::findCamera({"A", 0}, names, indices, 0), 2);
    EXPECT_EQ(viewport::findCamera({"C", 0}, names, indices, -1), -1);
}

}  // namespace viewport_test

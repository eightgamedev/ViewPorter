#include <Siv3D.hpp>

#include <algorithm>
#include <array>
#include <chrono>
#include <exception>
#include <filesystem>
#include <map>
#include <memory>
#include <set>
#include <string>
#include <vector>

#include "image_client.h"
#include "panel_layout.h"
#include "settings.h"

namespace viewport {

struct Camera {
    s3d::Webcam webcam;
    s3d::DynamicTexture texture;
    int selected = -1;
    s3d::String status = U"未選択";
    std::chrono::steady_clock::time_point lastFrame;
};

struct RemoteView {
    s3d::DynamicTexture texture;
    std::size_t generation = 0;
};

void openCamera(Camera& camera, const s3d::Array<s3d::WebcamInfo>& devices) {
    if (!camera.webcam.open(devices[camera.selected].cameraIndex) || !camera.webcam.start()) {
        camera.webcam.close();
        camera.status = U"カメラを開けません";
    } else {
        camera.status = devices[camera.selected].name;
        camera.lastFrame = std::chrono::steady_clock::now();
    }
}

void selectCamera(Camera& camera, const Camera& other, const s3d::Array<s3d::WebcamInfo>& devices, int direction) {
    camera.webcam.close();
    camera.texture = s3d::DynamicTexture{};
    if (devices.isEmpty()) {
        camera.selected = -1;
        camera.status = U"カメラが見つかりません";
        return;
    }

    const int count = static_cast<int>(devices.size());
    camera.selected = (camera.selected + direction + count + 1) % (count + 1);
    if (camera.selected == count) {
        camera.selected = -1;
        camera.status = U"未選択";
    } else if (other.webcam && camera.selected == other.selected) {
        camera.status = U"使用中です";
    } else {
        openCamera(camera, devices);
    }
}

void restoreCameras(
        std::array<Camera, 2>& cameras,
        const std::array<CameraChoice, 2>& choices,
        const s3d::Array<s3d::WebcamInfo>& devices) {
    std::vector<std::string> names;
    std::vector<int> indices;
    for (const s3d::WebcamInfo& device : devices) {
        names.push_back(device.name.toUTF8());
        indices.push_back(static_cast<int>(device.cameraIndex));
    }
    for (std::size_t i = 0; i < cameras.size(); ++i) {
        if (choices[i].index < 0) continue;
        const int excluded = cameras[1 - i].webcam ? cameras[1 - i].selected : -1;
        cameras[i].selected = findCamera(choices[i], names, indices, excluded);
        if (cameras[i].selected < 0) {
            cameras[i].status = U"保存したカメラがありません";
        } else {
            openCamera(cameras[i], devices);
        }
    }
}

struct PanelContent {
    s3d::String title;
    const s3d::DynamicTexture* texture;
};

double aspectOf(const s3d::DynamicTexture& texture, double fallback) {
    return texture ? static_cast<double>(texture.width()) / texture.height() : fallback;
}

void drawPanel(const s3d::Font& font, const PanelContent& content, const PanelBounds& bounds, double titleHeight) {
    const s3d::RectF frame{bounds.x, bounds.y, bounds.width, bounds.height};
    const s3d::RectF body{bounds.x, bounds.y + titleHeight, bounds.width, bounds.height - titleHeight};
    if (titleHeight > 0) {
        s3d::RectF{bounds.x, bounds.y, bounds.width, titleHeight}.draw(s3d::ColorF{0.25});
        font(content.title).draw(s3d::RectF{bounds.x + 6, bounds.y - 2, bounds.width - 12, 30});
    }
    body.draw(s3d::ColorF{0.06});
    if (*content.texture) content.texture->resized(body.w, body.h).draw(body.pos);
    frame.drawFrame(1, 0, s3d::ColorF{0.6});
}

// The layout canvas: the largest area with the video's aspect ratio that fits on screen.
PanelBounds canvasFor(const Settings& settings) {
    const double scale = std::min(920.0 / settings.videoWidth, 750.0 / settings.videoHeight);
    return {340, 165, settings.videoWidth * scale, settings.videoHeight * scale};
}

const std::array<s3d::Size, 4> videoSizes{
        s3d::Size{1280, 720}, s3d::Size{1920, 1080}, s3d::Size{1080, 1920}, s3d::Size{1280, 960}};

enum MenuIndex : std::size_t { viewMenu, videoSizeMenu, saveFolderMenu, settingsMenu };

s3d::FilePath recordingDirectoryFor(const Settings& settings) {
    if (settings.saveDirectory.empty()) {
        return s3d::FileSystem::GetFolderPath(s3d::SpecialFolder::Videos) + U"ViewPorter/";
    }
    s3d::String directory = s3d::Unicode::FromUTF8(settings.saveDirectory);
    if (directory.starts_with(U"~/")) {
        directory = s3d::FileSystem::GetFolderPath(s3d::SpecialFolder::UserProfile) + directory.substr(2);
    }
    if (!directory.ends_with(U"/")) directory += U'/';
    return directory;
}

}  // namespace viewport

void Main() {
    s3d::Window::SetTitle(U"ViewPorter");
    if (!s3d::Window::Resize(1280, 930)) {
        throw s3d::Error{U"ウィンドウのサイズを変更できません"};
    }
    s3d::Scene::SetBackground(s3d::ColorF{0.12});
    const s3d::Font font{18};
    // Stays sharp when the composition is scaled up to the video size.
    const s3d::Font titleFont{s3d::FontMethod::MSDF, 18};
    s3d::SimpleMenuBar menuBar{{
            {U"表示", {U"名前バーを表示"}},
            {U"動画サイズ", {U"1280 x 720 (16:9)", U"1920 x 1080 (16:9)", U"1080 x 1920 (9:16)", U"1280 x 960 (4:3)"}},
            {U"保存先", {U"フォルダーを選択...", U"初期の保存先に戻す"}},
            {U"設定", {U"設定ファイルを再読み込み"}},
    }};
    s3d::TextEditState host{U"127.0.0.1"};
    s3d::TextEditState port{U"31063"};
    std::unique_ptr<viewport::ImageClient> client;
    std::map<std::string, viewport::RemoteView> views;
    auto devices = s3d::System::EnumerateWebcams();
    std::array<viewport::Camera, 2> cameras;
    viewport::PanelLayout layout{{}};
    std::size_t windowPage = 0;
    s3d::String message;
    s3d::VideoWriter writer;
    bool recording = false;
    s3d::RenderTexture composition;
    s3d::Image videoFrame;
    s3d::FilePath recordingPath;
    std::chrono::steady_clock::time_point recordingStart;
    std::int64_t writtenFrames = 0;

    const std::filesystem::path settingsPath =
            (s3d::FileSystem::GetFolderPath(s3d::SpecialFolder::UserProfile) + U".config/ViewPorter/settings.json")
                    .toUTF8();
    viewport::Settings settings;
    viewport::Settings savedSettings;
    // False while the file is broken, so that a typo made by hand is not overwritten.
    bool settingsWritable = true;
    const auto closeCameras = [&] {
        for (auto& camera : cameras) {
            camera.webcam.close();
            camera.texture = s3d::DynamicTexture{};
            camera.selected = -1;
            camera.status = U"未選択";
        }
    };
    const auto reloadSettings = [&] {
        try {
            settings = viewport::loadSettings(settingsPath);
        } catch (const std::exception& error) {
            settingsWritable = false;
            message = U"設定を読み込めません: " + s3d::Unicode::FromUTF8(error.what());
            return;
        }
        settingsWritable = true;
        savedSettings = settings;
        layout.restore(settings.panels);
        closeCameras();
        viewport::restoreCameras(cameras, settings.cameras, devices);
    };
    reloadSettings();
    std::chrono::steady_clock::time_point lastSave;
    const auto saveChangedSettings = [&] {
        settings.panels = layout.placements();
        const viewport::Settings current = settings;
        if (!settingsWritable || current == savedSettings) return;
        try {
            viewport::saveSettings(settingsPath, current);
        } catch (const std::exception& error) {
            message = U"設定を保存できません: " + s3d::Unicode::FromUTF8(error.what());
        }
        savedSettings = current;
        lastSave = std::chrono::steady_clock::now();
    };

    client = std::make_unique<viewport::ImageClient>("127.0.0.1", "31063");
    while (s3d::System::Update()) {
        for (std::size_t i = 0; i < viewport::videoSizes.size(); ++i) {
            menuBar.setItemChecked(
                    viewport::videoSizeMenu,
                    i,
                    viewport::videoSizes[i] == s3d::Size{settings.videoWidth, settings.videoHeight});
            menuBar.setItemEnabled(viewport::videoSizeMenu, i, !recording);
        }
        menuBar.setItemChecked(viewport::viewMenu, 0, settings.showTitleBars);
        menuBar.setItemEnabled(viewport::saveFolderMenu, 0, !recording);
        menuBar.setItemEnabled(viewport::saveFolderMenu, 1, !recording);
        menuBar.setItemEnabled(viewport::settingsMenu, 0, !recording);
        // Updated before the other widgets so that clicks on an open menu do not reach them.
        if (const auto item = menuBar.update()) {
            if (item->menuIndex == viewport::viewMenu) {
                settings.showTitleBars = !settings.showTitleBars;
            } else if (item->menuIndex == viewport::videoSizeMenu) {
                settings.videoWidth = viewport::videoSizes[item->itemIndex].x;
                settings.videoHeight = viewport::videoSizes[item->itemIndex].y;
            } else if (item->menuIndex == viewport::settingsMenu) {
                message.clear();
                reloadSettings();
                if (settingsWritable) message = U"設定を再読み込みしました";
            } else if (item->itemIndex == 1) {
                settings.saveDirectory.clear();
                message.clear();
            } else if (
                    const auto folder =
                            s3d::Dialog::SelectFolder(viewport::recordingDirectoryFor(settings), U"保存先の選択")) {
                settings.saveDirectory = folder->toUTF8();
                message.clear();
            }
        }
        const viewport::PanelBounds canvas = viewport::canvasFor(settings);
        const s3d::Size videoSize{settings.videoWidth, settings.videoHeight};
        const double titleHeight = settings.showTitleBars ? viewport::PanelLayout::defaultTitleHeight : 0.0;
        // Panel coordinates are relative to the canvas.
        layout.setArea({0, 0, canvas.width, canvas.height});
        layout.setTitleHeight(titleHeight);
        const s3d::FilePath recordingDirectory = viewport::recordingDirectoryFor(settings);

        font(U"サーバー").draw(14, 45);
        s3d::SimpleGUI::TextBox(host, s3d::Vec2{90, 40}, 200, 255);
        s3d::SimpleGUI::TextBox(port, s3d::Vec2{300, 40}, 90, 5);
        if (s3d::SimpleGUI::Button(U"接続", s3d::Vec2{400, 40}, 105)) {
            client.reset();
            views.clear();
            const auto portNumber = s3d::ParseOpt<int>(port.text);
            if (host.text.isEmpty() || !portNumber || *portNumber < 1 || *portNumber > 65535) {
                message = U"ホスト名と 1〜65535 のポート番号を入力してください";
            } else {
                client = std::make_unique<viewport::ImageClient>(host.text.toUTF8(), port.text.toUTF8());
                message.clear();
            }
        }
        if (s3d::SimpleGUI::Button(U"配置をリセット", s3d::Vec2{840, 40}, 170)) layout.reset();
        if (s3d::SimpleGUI::Button(recording ? U"録画停止" : U"録画開始", s3d::Vec2{1030, 40}, 220)) {
            if (recording) {
                recording = false;
                writer.close();
                message = U"保存しました: " + recordingPath;
            } else if (
                    !s3d::FileSystem::CreateDirectories(recordingDirectory) &&
                    !s3d::FileSystem::IsDirectory(recordingDirectory)) {
                message = U"フォルダーを作成できません: " + recordingDirectory;
            } else {
                // H.264: the VP9 (.webm) encoder is far too slow for 30 fps.
                recordingPath = recordingDirectory + s3d::DateTime::Now().format(U"yyyyMMdd-HHmmss-SSS") + U".mp4";
                if (s3d::FileSystem::Exists(recordingPath)) {
                    message = U"同じ名前の録画ファイルがあります";
                } else if (!writer.open(recordingPath, videoSize, 30.0)) {
                    message = U"動画ファイルを開けません: " + recordingPath;
                } else {
                    recording = true;
                    recordingStart = std::chrono::steady_clock::now();
                    writtenFrames = 0;
                    message = U"録画中: " + recordingPath;
                }
            }
        }

        viewport::ImageSnapshot snapshot;
        if (client) {
            snapshot = client->takeSnapshot();
            for (auto it = views.begin(); it != views.end();) {
                if (!snapshot.images.contains(it->first))
                    it = views.erase(it);
                else
                    ++it;
            }
            for (const auto& [name, image] : snapshot.images) {
                auto& view = views[name];
                if (view.generation != image.generation) {
                    view.texture = s3d::DynamicTexture{};
                    view.generation = image.generation;
                }
                if (image.data.empty()) continue;
                constexpr std::string_view prefix = "data:image/jpeg;base64,";
                constexpr std::string_view alternatePrefix = "data:image/jpg;base64,";
                constexpr std::string_view pngPrefix = "data:image/png;base64,";
                const auto comma = image.data.find(',');
                if (!image.data.starts_with(prefix) && !image.data.starts_with(alternatePrefix) &&
                    !image.data.starts_with(pngPrefix)) {
                    message = U"サーバーから未対応の画像データを受信しました";
                    continue;
                }
                try {
                    s3d::Blob blob = s3d::Base64::Decode(std::string_view{image.data}.substr(comma + 1));
                    s3d::Image decoded{s3d::MemoryReader{std::move(blob)}};
                    if (!decoded) {
                        message = U"サーバーの画像を展開できません";
                    } else {
                        if (view.texture && view.texture.size() != decoded.size()) {
                            view.texture = s3d::DynamicTexture{};
                        }
                        if (!view.texture.fill(decoded)) message = U"サーバーの画像を更新できません";
                    }
                } catch (const s3d::Error& error) {
                    message = U"サーバーの画像が不正です: " + error.what();
                }
            }
        }
        font(client ? s3d::Unicode::FromUTF8(snapshot.status) : U"未接続").draw(s3d::RectF{520, 45, 310, 30});
        const s3d::String information =
                s3d::Fmt(U"動画サイズ: {} x {}   保存先: {}")(videoSize.x, videoSize.y, recordingDirectory);
        font(message.isEmpty() ? information : message).draw(s3d::RectF{20, 86, 1230, 30});

        if (s3d::SimpleGUI::Button(U"カメラを再検索", s3d::Vec2{20, 120}, 170)) {
            closeCameras();
            devices = s3d::System::EnumerateWebcams();
            viewport::restoreCameras(cameras, settings.cameras, devices);
        }
        for (std::size_t i = 0; i < cameras.size(); ++i) {
            auto& camera = cameras[i];
            const double x = 20 + i * 625;
            int direction = 0;
            if (s3d::SimpleGUI::Button(U"<", s3d::Vec2{x + 200, 120}, 45)) direction = -1;
            if (s3d::SimpleGUI::Button(U">", s3d::Vec2{x + 250, 120}, 45)) direction = 1;
            if (direction != 0) {
                viewport::selectCamera(camera, cameras[1 - i], devices, direction);
                if (camera.webcam) {
                    settings.cameras[i] = {
                            devices[camera.selected].name.toUTF8(),
                            static_cast<int>(devices[camera.selected].cameraIndex)};
                } else if (camera.selected < 0) {
                    settings.cameras[i] = {};
                }
            }
            font(s3d::Fmt(U"カメラ{}: {}")(i + 1, camera.status)).draw(s3d::RectF{x + 305, 126, 290, 30});
            if (camera.webcam && camera.webcam.hasNewFrame()) {
                s3d::Image image;
                if (camera.webcam.getFrame(image)) {
                    camera.lastFrame = std::chrono::steady_clock::now();
                    camera.status = devices[camera.selected].name;
                    if (camera.texture && camera.texture.size() != image.size()) {
                        camera.texture = s3d::DynamicTexture{};
                    }
                    if (!camera.texture.fill(image)) camera.status = U"カメラ映像を更新できません";
                } else {
                    camera.status = U"カメラを読み取れません";
                }
            } else if (camera.webcam && std::chrono::steady_clock::now() - camera.lastFrame > std::chrono::seconds(5)) {
                camera.texture = s3d::DynamicTexture{};
                camera.status = U"カメラの映像が途絶えました";
            }
        }

        std::vector<std::pair<std::size_t, std::string>> windows;
        for (const auto& [name, image] : snapshot.images) {
            if (!image.hidden) windows.emplace_back(image.number, name);
        }
        std::sort(windows.begin(), windows.end());

        constexpr std::size_t windowsPerPage = 17;
        const std::size_t windowPages =
                std::max<std::size_t>(1, (windows.size() + windowsPerPage - 1) / windowsPerPage);
        windowPage = std::min(windowPage, windowPages - 1);
        font(s3d::Fmt(U"画像 {} / {}")(windowPage + 1, windowPages)).draw(20, 170);
        if (s3d::SimpleGUI::Button(U"<", s3d::Vec2{180, 165}, 45, windowPage > 0)) --windowPage;
        if (s3d::SimpleGUI::Button(U">", s3d::Vec2{230, 165}, 45, windowPage + 1 < windowPages)) ++windowPage;
        for (std::size_t i = 0; i < windowsPerPage && windowPage * windowsPerPage + i < windows.size(); ++i) {
            const auto& name = windows[windowPage * windowsPerPage + i].second;
            const double y = 208 + i * 40.0;
            bool enabled = !settings.disabledWindows.contains(name);
            if (s3d::SimpleGUI::CheckBox(enabled, U"", s3d::Vec2{20, y})) {
                if (enabled)
                    settings.disabledWindows.erase(name);
                else
                    settings.disabledWindows.insert(name);
            }
            font(s3d::Unicode::FromUTF8(name)).draw(s3d::RectF{75, y + 6, 245, 26});
        }

        std::erase_if(windows, [&](const auto& window) { return settings.disabledWindows.contains(window.second); });
        std::map<std::string, viewport::PanelContent> panels;
        for (std::size_t i = 0; i < cameras.size(); ++i) {
            const auto& camera = cameras[i];
            if (!camera.webcam) continue;
            const std::string key = "camera:" + std::to_string(i);
            panels[key] = {s3d::Fmt(U"カメラ{}: {}")(i + 1, camera.status), &camera.texture};
            layout.place(
                    key,
                    viewport::aspectOf(camera.texture, layout.aspectOr(key, 4.0 / 3.0)),
                    i * canvas.width / 2,
                    0,
                    canvas.width / 2 - 5);
        }
        for (std::size_t i = 0; i < windows.size(); ++i) {
            const auto& [number, name] = windows[i];
            const std::string key = "window:" + name;
            const s3d::DynamicTexture& texture = views.at(name).texture;
            panels[key] = {s3d::Unicode::FromUTF8(name), &texture};
            const double cascade = (number / 6) * 30.0;
            layout.place(
                    key,
                    viewport::aspectOf(texture, layout.aspectOr(key, 16.0 / 9.0)),
                    (number % 3) * canvas.width / 3 + cascade,
                    canvas.height / 2 + ((number / 3) % 2) * canvas.height / 4 + cascade,
                    canvas.width / 3 - 10);
        }

        std::set<std::string> visiblePanels;
        for (const auto& [key, content] : panels) visiblePanels.insert(key);
        const s3d::Vec2 cursor = s3d::Cursor::PosF() - s3d::Vec2{canvas.x, canvas.y};
        const bool cursorInArea = canvas.contains(cursor.x + canvas.x, cursor.y + canvas.y);
        if (s3d::MouseL.down() && cursorInArea) layout.press(cursor.x, cursor.y, visiblePanels);
        if (s3d::MouseL.pressed())
            layout.drag(cursor.x, cursor.y);
        else
            layout.release();

        viewport::PanelAction action = layout.activeAction();
        if (action == viewport::PanelAction::None && cursorInArea) {
            action = layout.actionAt(cursor.x, cursor.y, visiblePanels);
        }
        if (action == viewport::PanelAction::Move) s3d::Cursor::RequestStyle(s3d::CursorStyle::Hand);
        if (action == viewport::PanelAction::Resize) s3d::Cursor::RequestStyle(s3d::CursorStyle::ResizeNWSE);

        // The layout is composed at the video size, then shown scaled down on the canvas.
        if (composition.size() != videoSize) composition = s3d::RenderTexture{videoSize};
        {
            const s3d::ScopedRenderTarget2D target{composition.clear(s3d::ColorF{0.09})};
            const s3d::ScopedRenderStates2D sampler{s3d::SamplerState::ClampLinear};
            const s3d::Transformer2D transform{
                    s3d::Mat3x2::Scale(videoSize.x / canvas.width, videoSize.y / canvas.height)};
            for (const std::string& key : layout.backToFront(visiblePanels)) {
                viewport::drawPanel(titleFont, panels.at(key), layout.bounds(key), titleHeight);
            }
        }
        s3d::Graphics2D::Flush();
        composition.resized(canvas.width, canvas.height).draw(canvas.x, canvas.y);
        if (!recording) {
            for (const std::string& key : layout.backToFront(visiblePanels)) {
                const viewport::PanelBounds bounds = layout.bounds(key);
                const s3d::Vec2 corner{canvas.x + bounds.x + bounds.width, canvas.y + bounds.y + bounds.height};
                s3d::Triangle{corner.movedBy(-14, 0), corner, corner.movedBy(0, -14)}.draw(s3d::ColorF{0.9, 0.8});
            }
        }

        if (recording) {
            const auto elapsed =
                    std::chrono::duration<double>(std::chrono::steady_clock::now() - recordingStart).count();
            const auto target = static_cast<std::int64_t>(elapsed * 30.0) + 1;
            if (target - writtenFrames > 60) {
                message = U"録画を停止しました: エンコードが追いつきません";
                recording = false;
                writer.close();
            } else if (writtenFrames < target) {
                composition.readAsImage(videoFrame);
                while (writtenFrames < target) {
                    if (!writer.writeFrame(videoFrame)) {
                        message = U"動画のフレームを書き込めません";
                        recording = false;
                        writer.close();
                        break;
                    }
                    ++writtenFrames;
                }
            }
        }
        menuBar.draw();
        if (!s3d::MouseL.pressed() && std::chrono::steady_clock::now() - lastSave > std::chrono::seconds(1)) {
            saveChangedSettings();
        }
    }
    saveChangedSettings();
    if (writer) writer.close();
}

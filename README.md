# Ubuntu 用 Siv3D アプリケーションテンプレート

このプロジェクトでは、OpenSiv3D を Git サブモジュールとして管理します。
再利用する部品や、単体では実行しない関数は `src/` に置きます。
実際に起動して動作を確認するプログラムは `functional_test/` に置きます。
SDK は `external/OpenSiv3D` の Git サブモジュールから共有します。

## src と functional_test の使い分け

- `src/`: 他のプログラムから呼び出す関数、クラス、共通処理を置きます。
    ここに置くファイルは、通常は単体で実行しません。
    例外として、アプリ本体の `src/main.cpp`（`viewporter` ターゲット）もここに置きます。
- `functional_test/`: `src/` の部品を組み合わせ、実際に起動して動作を確認する
    プログラムを置きます。画面表示、手動確認、機能の組み合わせテストなどが対象です。
- `build/`: CMake が生成するビルドファイルと実行ファイルを置きます。直接編集しません。

## セットアップ

```bash
git submodule update --init --recursive
cmake -S . -B build -DCMAKE_BUILD_TYPE=Debug
cmake --build build -j
```

Siv3D が `resources` ディレクトリを見つけられるように、ビルド後の実行ファイルを
起動します。

```bash
./build/bin/viewporter
```

## ViewPorter

`pj_robot_app_template` の `chitose::gui::imshow()` の画像と USB カメラ2台を
自由に配置して録画できます。撮影の時点で映像の配置を整えることで、録画後に
動画編集ソフトで同期や配置の調整をしなくて済むようにするためのアプリです。
Boost と nlohmann-json の開発用パッケージも
必要です。本体のソースは `src/main.cpp` です。次のコマンドでビルド・起動します。

```bash
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --target viewporter -j
./build/bin/viewporter
```

1. 画像を送るプログラムを起動し、サーバーのアドレスと WebSocket ポートを入力して
   **接続** を押します。既定値は `127.0.0.1:31063` です。サーバー側の
   接続元 IP 制限にも注意してください。
2. **カメラを再検索** でカメラ一覧を更新し、各カメラの `<` / `>` ボタンで
   デバイスを選択します。同じデバイスを2画面では使えません。
3. **画像** 一覧のチェックボックスで、`imshow` の `window_name` ごとに表示の
   オン/オフを切り替えます（初期状態はオン）。
   JPEG と PNG の画像を表示し、送信側で非表示の画像は表示しません。
4. 右側の配置エリアでは、選択したカメラ映像と `imshow` の画像を自由に配置できます。
   ドラッグで移動、右下の角のドラッグでサイズ変更（縦横比は維持）、クリックで
   最前面に移動します。**配置をリセット** で初期配置に戻ります。
   配置・カメラ選択・表示のオン/オフと下記の設定は `~/.config/ViewPorter/settings.json` に
   保存し、次回起動時に復元します。
5. **録画開始** で録画を始め、**録画停止** で保存します。保存先に音声なしの
   MP4（H.264、30 fps）として保存します。録画されるのは配置エリアだけで、操作ボタン、
   `window_name` の一覧、サイズ変更のマーク、マウスカーソルは映りません。
   録画中も配置は変更できます。H.264 エンコーダーを使える OpenCV が必要です。

### 設定

上部のメニューバーで変更します。

| メニュー | 内容 |
| --- | --- |
| 表示 | パネル上部の名前バーの表示/非表示 |
| 動画サイズ | 動画サイズ。配置エリアの縦横比もこれに合わせます |
| 保存先 | 録画の保存先（初期値は `~/Videos/ViewPorter/`） |
| 設定 | 設定ファイルの再読み込み |

設定ファイルを直接編集することもできます。以下のキーを省略すると初期値になります。

```json
"show_title_bars": true,
"video_size": { "width": 1280, "height": 720 },
"save_directory": "~/Videos/ViewPorter"
```

`video_size` は 160〜3840 の偶数に丸めます。`save_directory` が `""` なら初期値を使います。
アプリの終了中に編集するか、編集後すぐに **設定ファイルを再読み込み** を選んでください
（その前にアプリで配置などを変えると上書きされます）。ファイルが壊れている間は上書きしません。

接続や録画のエラーは画面上部に表示します。トラックバー・マウス・キー操作の
サーバーへの送信には対応していません。

## src に部品を追加する

実行しない関数やクラスは `src/` に追加します。例えば `src/hello.cpp` と
`src/hello.h` のように、実装とヘッダーファイルを配置します。
`.cpp` ファイルは `src/CMakeLists.txt` の `app_components` に1行追加します。
ライブラリのリンク設定や include 設定をファイルごとに書く必要はありません。

```cmake
add_library(app_components STATIC
    hello/hello.cpp
    camera/camera.cpp
)
```

実行するプログラムからはヘッダーファイルを `#include` して利用します。
`app_components` は、このアプリで複数の実行プログラムから再利用する部品をまとめる
ライブラリです。機能テストでは `add_default_build()` が自動的にリンクします。

`src/` のファイル自体を直接実行するのではなく、呼び出し側の実行ファイルを
ビルドして動作を確認します。

実行ファイルは `build/bin/` に生成されます。

## functional_test に実行用プログラムを追加する

実際に起動するプログラムは `functional_test/` のサブフォルダに追加します。
テストごとに `CMakeLists.txt` と実行用ソースファイルを作成し、
`functional_test/CMakeLists.txt` に `add_subdirectory()` を追加します。

```text
functional_test/hello/
├── CMakeLists.txt
└── hello_test.cpp
```

`functional_test/CMakeLists.txt`:

```cmake
add_subdirectory(hello)
```

`functional_test/hello/CMakeLists.txt`:

```cmake
add_default_build(hello_test)
```

`hello_test.cpp` の例:

```cpp
#include "hello.h"

#include <iostream>
#include <string>

int main()
{
    const std::string result = hello::hello();
    std::cout << result << '\\n';

    return 0;
}
```

実行ファイルは `build/bin/hello_test` に生成されます。
変更後は、セットアップのビルド手順を実行し、最後に
`ctest --test-dir build --output-on-failure` でテストを実行します。

OpenSiv3D に必要な Ubuntu パッケージは別途インストールしてください。
詳しくは OpenSiv3D 公式の Linux ビルド手順を確認してください。

## GoogleTest の単体テストを追加する

単体テストは `test/` に置きます。GoogleTest は
`external/googletest/` の Git サブモジュールとして管理します。
初回取得時は次のコマンドを実行してください。

```bash
git submodule update --init --recursive
```

テストのソースファイルと同名のターゲットを `test/CMakeLists.txt` に追加します。

```text
test/
├── CMakeLists.txt
└── hello_UnitTest.cpp
```

`test/CMakeLists.txt`:

```cmake
include(${CMAKE_SOURCE_DIR}/cmake/add_gtest_executable.cmake)
add_gtest_executable(hello_UnitTest)
```

テストは次のコマンドでビルド・実行できます。

```bash
cmake --build build -j
ctest --test-dir build --output-on-failure
```

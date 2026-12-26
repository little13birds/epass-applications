# epass-applications（ArkEPass-Rev 改版）

基于官方 [rhodesepass/epass-applications](https://github.com/rhodesepass/epass-applications) 的 ArkEPass v0.6 内置应用仓库（`360×640` 默认目标，适配 `Rev1` / `Rev2` 硬件的 `TAC5242` 音频与 `LSM6DS3TR-C` 六轴 IMU）。

> **分支约定**：本仓默认分支为 **`arkepass-rev`**（改版主线）；作者原版无修改代码完整保留在 **`master`** 分支（`b81e529`）。配套主控与启动器见 [little13birds/ArkEPass-Rev](https://github.com/little13birds/ArkEPass-Rev) 与 [little13birds/drm_app_neo](https://github.com/little13birds/drm_app_neo)。

## 9 个内置应用（`arkepass-rev`）

| 应用 | 目录 / 可执行文件 | 版本 | 主要特性 |
| --- | --- | --- | --- |
| 音乐播放器 | `sonix_music-v23` | `v23` | 48 kHz TinyALSA 输出、SQLite 曲库、拼音/罗马音搜索、CUE 分轨、封面歌词、AB 循环、后台播放；构建已设为 `FAAD_BUILD_CLI=OFF` 支持干净 Git 克隆直编 |
| 视频播放器 | `video_player-v13` | `v13` | Cedrus 硬解、外挂 SRT 字幕、透明旋转 `ARGB8888` 覆盖层、不暂停双栏控制台/进度编辑/快捷菜单/音量浮层、沉浸态 `2 px` 底部进度条 |
| 录音机 | `recorder-v19` | `v19` | 实时波形、预录、定时分段、时间标记、WAV 试听、重命名与文件管理 |
| 电子书阅读器 | `ebook_reader-v2` | `v2` | crengine-ng 排版、缓存续读（EBP2）、Navigator v4、原图查看与 Swing-Twist IMU 光标、异步版式、沉浸态 `2 px` 底部进度条 |
| 图片查看器 | `image_viewer-v2` | `v2` | 独立目录浏览、libjpeg/libpng/BMP 降采样与 EXIF 旋正、GIF 保护、Swing-Twist IMU 十字光标与四象限手势 |
| 复古模拟器 | `emulator-v3` | `v3` | Gambatte（GB/GBC）、QuickNES（NES）、gpSP（GBA 实验）、固定 48 kHz 音频、默认 `60%` 持久化音量、`.sav` 与 3 槽 `.state` 存档、UTF-8 中文文件名、体感方向模式 |
| 姿态工具 | `imu_cube-v11` | `v11` | 姿态立方体、水平仪、倾角仪、六轴数据与全局陀螺零偏校准 |
| 壁纸管理 | `wallpaper_3d-v7` | `v7` | 视差/视频壁纸统一管理、预览、设桌面、灵敏度/回正设置 |
| 快速上手 | `quick_start-v2` | `v2` | 11 专题分层手册与 `77` 张实机截图（仓库仅追踪 `assets/shots/360/`，构建/打包阶段自动派生 `180/` 缩略图） |

此外还保留了上游 `epniccc`、`flappy_bird`、`game_2048`、`snake`、`tetris`、`system_maintenance`、`music_player` 等目录供参考。

## 公共组件（`applications/common/`）

- `epass_font`：统一双路径字体解析器（`/sd/resources/fonts/` 含 `fonts.ini` 可选覆盖 → `/usr/share/fonts/epass/` 系统默认保底；已移除旧版 `sonix_music/font.otf` `3.49 MB` 重复拷贝）
- `epass_nav`：统一主题、四键按键指示器、时间轴游标、目录标签与对话框
- `epass_motion`：全局陀螺零偏校准持久化与 Swing-Twist IMU 光标
- `epass_storage` / `epass_catalog`：稳定排序目录扫描、CUE 解析与公共音频设备查找
- `epass_guide`：各应用「使用帮助」直达 `quick_start-v2` 对应专题的轻量跳转接口
- `epass_game`：RGB565 双缓冲/翻页与 evdev 四键底座

## 构建与测试

推荐通过主控仓 [ArkEPass-Rev](https://github.com/little13birds/ArkEPass-Rev) 的 `python scripts/passport.py build --rev rev1 --pull` 执行统一构建与门禁校验。

单独交叉编译应用（需 Buildroot `a3.0-rc2` 工具链与 C++ sysroot）：

```bash
cmake -S . -B build-apps-arm \
  -DCMAKE_TOOLCHAIN_FILE="$HOST/share/buildroot/toolchainfile.cmake" \
  -DCMAKE_BUILD_TYPE=Release -DBUILD_TESTING=OFF
cmake --build build-apps-arm --target imu_cube wallpaper_3d sonix_music video_player \
  recorder ebook_reader image_viewer emulator quick_start -j
```

独立跑模拟器主机测试（无需 DRM）：

```bash
cmake -S applications/emulator -B build-emu-host \
  -DCMAKE_BUILD_TYPE=Release -DEMULATOR_HOST_TESTS_ONLY=ON -DBUILD_TESTING=ON
cmake --build build-emu-host -j && ctest --test-dir build-emu-host --output-on-failure
```

## 已知说明

- `video_player-v13` 播放中 `90° / 270°` 动态旋转的 UI 方向需结合真板 `cedrus-rotate` 进一步核对（QEMU 无硬旋模块）。
- 模拟器第三方核心（Gambatte、QuickNES、gpSP）与电子书引擎（crengine-ng）许可证见各子目录 `LICENSES.md` / `LICENSE` 及主控仓 `NOTICE.md`。

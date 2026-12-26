# `sonix_music` 状态说明（v23）

> 全局进度、构建命令、NAND 镜像哈希与交接统一维护于：[handoff/README.md](../../../../handoff/README.md) 与 [PROJECT.md](../../../../PROJECT.md)。

## 当前应用摘要

- **程序入口**：`sonix_music-v23`（`app_ver: 23`，源码分模块位于 `src/app/`、`src/audio/`、`src/library/`、`src/media/`）。
- **音频解码与输出**：TinyALSA `Passport-TAC5242` 固定 `48000 Hz`（24/16 位），经公共 `epass_codec_card()` 查找声卡与 `epass_audio_focus.h` 管理音频焦点。支持 `.wav`、`.aiff`、`.mp3`（libmad）、`.flac`、`.ogg`（Tremor）、`.opus`（libopus）、`.aac`/`.m4a`/`.mp4`（FAAD2 定点），以及 ReplayGain、CUE 分轨、AB 循环、5 种播放模式、播放队列（含另存/重命名）、定时停止与后台播放。
- **媒体与可视化**：异步 JPEG/PNG 封面解码与模糊底图；LRC / 内嵌歌词 / TXT 解析（GBK/Shift-JIS/UTF-16/UTF-8 自动识别）；5 种可视化模式。
- **曲库与状态单库**：全部数据统一存入单一 FAT32 安全 SQLite 数据库（`/sd/config/sonix_music/sonix_music.sqlite`，`journal_mode=DELETE`、`synchronous=FULL`），包含 `tracks`、`search_cache`、`settings`、`favorites`、`play_counts`、`queue` 六张表；强制重扫仅更新曲库表，保留全部用户状态。词典位于 `/sd/resources/dicts/`。
- **四键交互与公共组件**：复用 `applications/common/epass_nav/`（主题、按键指示器、时间轴游标、目录标签）、`epass_storage/` 与 `epass_catalog/`；支持 `KEY3` 长按上下文卡片菜单（含封面大图）、`KEY4` 两段全局控制（音量 → 快捷跳转）以及主页退出弹窗（取消 / 确认退出 / 后台播放）。

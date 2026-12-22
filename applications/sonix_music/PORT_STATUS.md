# `sonix_music` 状态说明（v7）

> 实时版本交接、构建命令、NAND 镜像哈希与待验收清单统一维护于：[handoff/sonixos-player-port.md](../../../../handoff/sonixos-player-port.md)。

## 当前应用摘要

- **程序入口**：`sonix_music-v7`（`app_ver: 7`，源码分模块位于 `src/app/`、`src/audio/`、`src/library/`、`src/media/`）。
- **音频解码与输出**：TinyALSA TAC5242 固定 `48000 Hz`（24/16 位），支持 `.wav`、`.aiff`、`.mp3`（libmad）、`.flac`、`.ogg`（Tremor）、`.opus`（libopus）及 `.aac`/`.m4a`/`.mp4`（FAAD2 定点），支持 ReplayGain、5 种播放模式、独立队列与会话睡眠定时。
- **媒体与可视化**：异步 JPEG/PNG 封面解码与模糊底图；LRC / 内嵌歌词 / TXT 解析（GBK/Shift-JIS/UTF-16/UTF-8 自动识别）；5 种可视化模式并在 `vis.c` 中以 `5×7` 点阵字直接绘制右下角 `FPS` 与 `ms SYNC`。
- **曲库缓存**：SQLite（`/sd/music/.sonix_music/library.sqlite`）按路径、大小与纳秒 mtime 增量缓存标签，具备 `music_db_purge()` 只读/损坏自愈重建及早退 `ROLLBACK` 保护；配置、收藏、续播与队列状态持久化至 `/sd/music/.sonix_music/`。
- **四键交互与指示器**：依托 `applications/common/epass_nav/` 的统一光标控制器、视图历史栈、`KEY3` 上下文/三点长按菜单、`KEY4` 两段全局控制（`380 ms` 音量 → `760 ms` 快捷跳转）以及主页退出二次确认窗。

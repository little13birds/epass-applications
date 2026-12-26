#include "topic_defs.h"

static const guide_page_t kSonixIntro[] = {
    {
        "首页与迷你播放条", GUIDE_KIND_SHOT, "sonix_music", NULL,
        ">|管理 /sd/music 曲库，含 9 种音频扩展名与 .cue 分轨。\n"
        "C|支持格式|FLAC/WAV/MP3/OGG/OPUS/M4A/AAC/AIFF\n"
        "C|首页入口|全部/分类/收藏/常听/队列/文件/搜索/设置\n"
        "C|底部播条|显示当前播放或「继续上次」曲目\n"
        "W|长按 KEY_4|400 ms 调音量；1050 ms 弹全局快捷菜单",
        "1/2 切换 · 3 进入 · 4 退出（可选后台）"
    },
    {
        "播放页、频谱与歌词", GUIDE_KIND_SHOT, "sonix_playing", NULL,
        ">|焦点 6 项：进度条 / 播放模式 / 上一曲 / 播放 / 下一曲 / 更多。\n"
        "N|短按 KEY_1/2|移动控件焦点；长按 450 ms 切曲或 CUE 分轨\n"
        "N|进度条调节|点 3 进入（1/2 按时长 2-45s 步进，3/4 提交）\n"
        "W|长按 KEY_3|弹出「更多操作」（400 ms）\n"
        "C|频谱与歌词|5 种可视化 + 5 行同步 LRC/内嵌/TXT 歌词",
        "普通曲 >3s 长按 1 先回到本曲开头"
    },
};

static const guide_page_t kSonixAdv[] = {
    {
        "11 种列表与 6 类分类", GUIDE_KIND_SHOT, "sonix_list", NULL,
        ">|长按 KEY_1/2（400 ms）每 140 ms 逐级 1/2/4/8 行加速。\n"
        "C|6 大分类|专辑 / 艺人 / 专辑艺人 / 流派 / 年份 / 本地歌单\n"
        "C|其他列表|全部 / 收藏 / 常听 / 队列 / 搜索 / 文件 / 设置 / 指引\n"
        "C|CUE 目录|显示 [分轨] 标签与「全轨播放」行\n"
        "W|长按 KEY_3|卡片上下文菜单（分类/设置/指引/录音态除外）",
        "文件浏览记住上次目录 · 曲库上限 8192 首"
    },
    {
        "上下文卡片菜单（6 种）", GUIDE_KIND_SHOT, "sonix_context", NULL,
        ">|列表长按 KEY_3（含封面缩略图），随页面呈现 6 种菜单。\n"
        "C|普通曲目|详情 / 收藏 / 下一首 / 入队 / 加歌单 / 返回\n"
        "C|歌单/队列|支持上移/下移/移除/清空队列/存新歌单\n"
        "R|常听历史|含「删除此条记录」与「清空全部历史」\n"
        "C|目录/CUE|播放全部/随机/入队；歌单可新建改名删",
        "歌单选择器最多显示 6 个已有歌单"
    },
    {
        "更多操作菜单（8 项）", GUIDE_KIND_SHOT, "sonix_menu", NULL,
        ">|播放页长按 KEY_3（400 ms）弹出完整菜单。\n"
        "C|画面层|封面开关 / 6 态画面(频谱/波形/扇面/星云/李萨如)\n"
        "C|歌词与队列|歌词开关 / 查看当前播放队列\n"
        "N|收藏与专辑|收藏或取消收藏 / 跳转当前专辑\n"
        "N|详情与工具|歌曲详情 / 进入「播放工具」子菜单",
        "1/2 选（长按连滚）· 3 执行 · 4 返回"
    },
    {
        "播放工具与 CUE 分轨", GUIDE_KIND_SHOT, "sonix_play_tools", NULL,
        ">|播放菜单末项进入，含 AB、定位、信息与 CUE 工具。\n"
        "N|AB 区间编辑|精调 A/B 点并循环试听（至少 1 秒）\n"
        "N|清除标记|一键清除当前 AB 循环区间\n"
        "N|定位当前歌曲|在文件浏览器高亮所在文件（4 回播放页）\n"
        "N|系统信息|每 500 ms 刷新硬件输出/缓冲/CPU/内存\n"
        "C|CUE 专属|跳转到分轨（6 项/页）· 单曲/全轨视图切换",
        "全轨下长按 1/2 直接跳上/下分轨"
    },
    {
        "AB 区间编辑与录音交接", GUIDE_KIND_SHOT, "sonix_ab_edit", NULL,
        ">|打开即暂停；「移动游标」按 0.1/0.5/2/5s 四档加速。\n"
        "C|AB 菜单|移动游标 / 设 A / 设 B / 试听 / 移到播放 / 清除 / 应用\n"
        "C|取消恢复|未选「应用并返回」时恢复原 A/B 与播放位置\n"
        "C|录音交接|录音机试听进入独立态（不写播放次数/历史）\n"
        "C|录音菜单|跳标记 / 编标记(.cue <=98) / AB / 队列 / 返回录音机",
        "游标编辑：3 确认游标 · 4 取消游标"
    },
    {
        "拼音/罗马音搜索与键盘", GUIDE_KIND_SHOT, "sonix_search", NULL,
        ">|支持中文拼音/首字母、日语假名/罗马音、英文与混合检索。\n"
        "C|4 种模式|搜歌 / 存队列为歌单 / 重命名歌单 / 新建歌单\n"
        "N|KEY_1 / 2|短按移 1 格；长按 400ms 后每 500ms 跳 1 行(10格)\n"
        "W|长按 KEY_3|搜歌弹 MENU_SEARCH；命名模式直接保存\n"
        "C|搜索菜单|清空 / 退格 / 范围(全部/歌/艺人/专辑/流派) / 关",
        "搜歌结果按 4 直接清空栈回到首页"
    },
    {
        "全局两段快捷菜单", GUIDE_KIND_SHOT, "sonix_quick", NULL,
        ">|全局任意页面长按 KEY_4 启用两段式快捷键。\n"
        "W|400-1049 ms|音量浮层（1/2 按 1%/2%/4% 加速，3/4 关）\n"
        "W|>=1050 ms|MENU_QUICK 8 项：播放/队列/搜索/专辑/艺人等\n"
        "C|后台播放|首页按 4 选「后台」可熄 UI 保音频\n"
        "N|命令行控制|sonix_music-v23 --stop-background 停播",
        "录音交接态长按 4 改为录音工具菜单"
    },
    {
        "音乐设置（12 项）", GUIDE_KIND_SHOT, "sonix_settings", NULL,
        ">|单库存 /sd/config/sonix_music/sonix_music.sqlite（定时不落盘）。\n"
        "C|续播/模式|开机续播(3档) · 播放方式(5档) · 定时停止\n"
        "C|音频/增益|24位优先/强制16位 · 回放增益(音轨 RG)\n"
        "C|音量/画面|开机音量上限 · 帧率 15/22/30 · 延迟 0-280ms\n"
        "N|维护/指引|重扫曲库 / 解码压测 / 系统信息 / 操作指引",
        "扫描弹窗按 3/4 会弹二次取消确认"
    },
    {
        "系统信息与性能监控", GUIDE_KIND_SHOT, "sonix_sysinfo", NULL,
        ">|设置页进入，每 500 ms 实时刷新音频与系统负载。\n"
        "C|音频管线|TinyALSA 位深/采样率 · 缓冲 % · 欠载/恢复\n"
        "C|解码开销|解码块数 / 耗时与峰值 ms\n"
        "C|系统负载|CPU 占用 % · 内存 MB · UI 帧率峰值\n"
        "N|KEY_3 / 4|1/2 滚动；3 或 4 均可返回设置页",
        "排查爆音/掉帧时先看欠载与解码峰值"
    },
};

static const guide_entry_t kSonixChildren[] = {
    {
        "sonix_music:intro", "基础入门", "首页 · 播放页 · 频谱与歌词",
        GUIDE_ENTRY_DECK, NULL, kSonixIntro,
        sizeof(kSonixIntro) / sizeof(kSonixIntro[0])
    },
    {
        "sonix_music:adv", "进阶拓扑与快捷键", "11 列表 · 6 菜单 · CUE · 录音 · 搜索 · 设置",
        GUIDE_ENTRY_DECK, NULL, kSonixAdv,
        sizeof(kSonixAdv) / sizeof(kSonixAdv[0])
    },
};

static const guide_dir_t kSonixDir = {
    "sonix_music", "音乐播放器", "基础入门 + 7 页进阶拓扑手册",
    kSonixChildren, sizeof(kSonixChildren) / sizeof(kSonixChildren[0])
};

const guide_entry_t g_entry_sonix = {
    "sonix_music", "音乐播放器", "SQLite 曲库 · CUE · AB · 罗马音搜索",
    GUIDE_ENTRY_DIR, &kSonixDir, NULL, 0
};

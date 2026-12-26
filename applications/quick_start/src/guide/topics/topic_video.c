#include "topic_defs.h"

static const guide_page_t kVidIntro[] = {
    {
        "沉浸播放与字幕/方向", GUIDE_KIND_SHOT, "video_player", NULL,
        ">|底边常驻 2 px 进度条；字幕与菜单随视频方向自动旋转。\n"
        "N|全屏 KEY_1/2|短按音量 -1%/+1%（悬浮角标 900 ms）\n"
        "W|长按 KEY_1/2|400 ms 起关键帧快退/快进（1×/2×/4×）\n"
        "N|短按 KEY_3|呼出半透明上下双栏（不暂停播放）\n"
        "W|长按 KEY_3|弹出悬浮快捷菜单（不暂停播放）\n"
        "N|短按 KEY_4|停播保存书签返回（直开则退出）",
        "全局长按 KEY_4（400 ms）调悬浮音量条"
    },
    {
        "主页入口与视频列表", GUIDE_KIND_SHOT, "video_home", NULL,
        ">|四宫格：文件浏览、最近播放、上次播放、设置（竖屏）。\n"
        "C|文件浏览|扫描 /sd/video 子目录（示 [目录] 标签）\n"
        "C|最近播放|保留 16 条记录（按磁盘大小/时间校验）\n"
        "C|上次播放|按历史首条进入；空记录时提示暂无记录\n"
        "C|单文件直开|外部传入路径跳过主页且不写历史/书签",
        "1/2 切换 · 3 进入 · 短按 4 退出"
    },
};

static const guide_page_t kVidAdv[] = {
    {
        "双栏控制台（不暂停）", GUIDE_KIND_SHOT, "video_bar", NULL,
        ">|半透明顶栏与 5 按钮底栏覆盖在播放画面上，默认不暂停。\n"
        "N|暂停 / 播放|仅点击本项才暂停或继续播放\n"
        "N|进度|进入游标预览编辑（白标实时调点）\n"
        "N|字幕开 / 关|播放中实时切换外挂 SRT 字幕显示\n"
        "N|旋转 / 详情|热切 0/90/180/270°（UI 同步）· 详情",
        "1/2 切按钮 · 3 执行 · 4 收起双栏"
    },
    {
        "进度条游标跳页", GUIDE_KIND_SHOT, "video_progress", NULL,
        ">|双栏控制台选「进度」，白标闪烁预览目标时间，视频继续播。\n"
        "N|KEY_1 / 2|调目标时间（长按 1.1s 2×、2.2s 4×）\n"
        "C|松开即跳|松开 KEY_1/2 立即提交关键帧跳转\n"
        "N|KEY_3 / 4|两者均退出编辑态返回双栏控制台\n"
        "C|蓝条语义|蓝条保持当前实播位置，白标示目标点",
        "全屏长按 1/2 亦可直接加速 seek"
    },
    {
        "悬浮快捷菜单（5 项）", GUIDE_KIND_SHOT, "video_menu", NULL,
        ">|沉浸态长按 KEY_3（400 ms）叠加于视频上方，不暂停。\n"
        "N|暂停 / 继续|直接控制视频播放状态\n"
        "N|开启/关闭字幕|实时显隐外挂 .srt 字幕胶囊\n"
        "N|旋转 +90°|视频、字幕与菜单同步热切方向\n"
        "N|使用帮助/返回|直达本手册目录 / 关闭菜单",
        "1/2 选（长按连滚）· 3 执行 · 4 关闭"
    },
    {
        "悬浮音量浮层", GUIDE_KIND_SHOT, "video_volume", NULL,
        ">|任意主页面或播放态长按 KEY_4（400 ms）唤出。\n"
        "N|KEY_1 / 2|短按 ±1%；长按 1%/2%/4% 三档加速\n"
        "N|KEY_3 / 4|立即应用并关闭（视频不暂停）\n"
        "C|全屏快捷|沉浸态短按 1/2 直接 ±1%（900ms 胶囊）\n"
        "C|音频要求|仅支持 48 kHz AAC（其他采样率静音）",
        "1.2s 起 2% · 2.4s 起 4% 加速调节"
    },
    {
        "视频目录浏览", GUIDE_KIND_SHOT, "video_list", NULL,
        ">|扫描 /sd/video 多级子目录，显示 [目录] 与上次进度。\n"
        "N|KEY_1 / 2|上下选择（连按一次跳 3 行，边界夹紧）\n"
        "N|短按 KEY_3|打开子目录或播放视频（受续播模式影响）\n"
        "W|长按 KEY_3|弹出列表操作菜单（400 ms）\n"
        "N|KEY_4|返回上级目录（根层回主页）",
        "仅识别 .mp4（H.264 逐行单片 <=512KB）"
    },
    {
        "列表长按菜单与历史", GUIDE_KIND_SHOT, "video_list_menu", NULL,
        ">|列表长按 3 弹 4 项；历史长按 3 弹 5 项（含危险红）。\n"
        "N|列表菜单|播放(打开) / 视频详情 / 使用帮助 / 返回\n"
        "R|历史菜单|播放 / 详情 / 单删(无确认) / 清空(确认)\n"
        "C|历史与书签|config/video_player/recent 留 16 条；>=5s 且余 >=3s\n"
        "C|字幕规范|同名 .srt/.SRT UTF-8 最多 2 行 <=4096 条",
        "清空确认框默认聚焦「取消」防误删"
    },
    {
        "视频详情（8 字段）", GUIDE_KIND_SHOT, "video_details", NULL,
        ">|播放控制台或列表/历史菜单均可打开（随播放方向旋转）。\n"
        "C|基础字段|文件名 / 大小（KB 与 MB）/ 完整路径\n"
        "C|播放元数据|时长 / 分辨率 / 帧率 / 当前旋转角 / 字幕\n"
        "C|硬解约束|H.264 Baseline/Main/High，48kHz AAC\n"
        "N|KEY_1 / 2|滚动详情（72/144/240px）；3/4 返回",
        "列表未播文件元数据项示「播放后可见」"
    },
    {
        "5 项视频设置与弹窗", GUIDE_KIND_SHOT, "video_settings", NULL,
        ">|存 /sd/config/video_player/settings（全项默认第 1 项）。\n"
        "C|播放结束|开头暂停 / 回列表 / 顺序 / 目录循环 / 单片\n"
        "C|断点续播|每次询问 / 自动续播 / 关闭（即删书签）\n"
        "C|快进步长|5 / 10 / 15 / 30 秒\n"
        "C|画面旋转|自动 / 原始方向 / 90 / 180 / 270 度\n"
        "C|外挂字幕|自动（.srt/.SRT）/ 关闭",
        "编辑弹窗：1/2 切换 · 3 保存 · 4 取消"
    },
};

static const guide_entry_t kVidChildren[] = {
    {
        "video_player:intro", "基础入门", "沉浸播放 · 主页与目录",
        GUIDE_ENTRY_DECK, NULL, kVidIntro,
        sizeof(kVidIntro) / sizeof(kVidIntro[0])
    },
    {
        "video_player:adv", "进阶拓扑与快捷键", "双栏 · 游标 · 菜单 · 音量 · 历史 · 设置",
        GUIDE_ENTRY_DECK, NULL, kVidAdv,
        sizeof(kVidAdv) / sizeof(kVidAdv[0])
    },
};

static const guide_dir_t kVidDir = {
    "video_player", "视频播放器", "透明旋转叠加 · 双栏不暂停 · 字幕",
    kVidChildren, sizeof(kVidChildren) / sizeof(kVidChildren[0])
};

const guide_entry_t g_entry_video = {
    "video_player", "视频播放器", "透明双栏 · 旋转绑定 · 字幕 · 历史",
    GUIDE_ENTRY_DIR, &kVidDir, NULL, 0
};

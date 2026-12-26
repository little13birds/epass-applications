#include "topic_defs.h"

static const guide_page_t kRecIntro[] = {
    {
        "录音机首页与快速录音", GUIDE_KIND_SHOT, "recorder", NULL,
        ">|三格入口：开始录音、设置、录音列表（存 /sd/recording）。\n"
        "N|短按 KEY_3|开始录音进预览；列表进试听；设置改参数\n"
        "W|长按 KEY_3|仅「开始录音」直录（跳过预览/延时/预录）\n"
        "W|长按 KEY_4|临时调回放音量（默认值见设置，初始 40%）\n"
        "C|崩溃恢复|检测到 .part 残留时首页提示已恢复段数",
        "1/2 切换 · 3 进入 · 短按 4 退出"
    },
    {
        "录音列表与常用入口", GUIDE_KIND_SHOT, "recorder_library", NULL,
        ">|编号文件 REC_xxxx.wav 按新到旧置顶；改名文件排在后面。\n"
        "N|短按 KEY_3|试听录音（优先调用音乐播放器，可回退内置）\n"
        "W|长按 KEY_3|打开文件操作菜单（400 ms）\n"
        "C|列表信息|示时长、大小（MB）及时间标记数量\n"
        "C|试听返回|从列表打开时返回列表并定位原条目",
        "1/2 浏览 · 3 试听 · 4 回首页"
    },
};

static const guide_page_t kRecAdv[] = {
    {
        "录音前预览（电平检查）", GUIDE_KIND_SHOT, "recorder_monitor", NULL,
        ">|核对电平与模式/采样率；左键「暂停」在此态禁用跳过。\n"
        "N|KEY_1 / 2|仅在「录制」与「设置」两个按钮间切换\n"
        "N|短按 KEY_3|进录制（有延时先倒计时）；或打开设置\n"
        "W|长按 KEY_3|手动增益态（AGC 关）直接调增益\n"
        "C|预录徽章|预录开启且无延时时显示「预录 X 秒」",
        "4 回首页 · 电平过高或无声会黄字提示"
    },
    {
        "录音中（波形与自动保护）", GUIDE_KIND_SHOT, "recorder_live", NULL,
        ">|默认「人声」预设开启 AGC，隐藏第 3 个「增益」按钮。\n"
        "N|KEY_1 / 2|在暂停 / 停止并保存（及手动增益）间切换\n"
        "N|短按 KEY_3|暂停继续 / 停止并保存 / 调增益（关 AGC）\n"
        "W|长按 KEY_3|停止按钮上总打标记；其余关 AGC 调增益\n"
        "C|自动保护|电量 <=3% 或余量 <=3s 自动保存停录",
        "息屏后首键仅唤醒 · 4 停止并保存"
    },
    {
        "实时打标与保存结果", GUIDE_KIND_SHOT, "recorder_marked", NULL,
        ">|录音中打标实时异步写入同名 .cue（上限 98 个，75 fps）。\n"
        "C|时间线|白线为当前位置；竖线与数字为已打标记\n"
        "C|定时/分段|按设定时间自动停录或切分连续 WAV 文件\n"
        "N|状态反馈|顶部短暂提示「标记已保存」或警告\n"
        "C|WAV 规格|16 bit 单声道 PCM，5s 刷盘，预留 4 MB",
        "打标：聚焦「停止并保存」长按 KEY_3"
    },
    {
        "录音完成与试听交接", GUIDE_KIND_SHOT, "recorder_done", NULL,
        ">|保存完成后可立即试听、返回继续录音或回首页。\n"
        "N|立即试听|优先交接音乐播放器（退出回列表）\n"
        "N|内置试听|无音乐播放器时启用（退出回结果页）\n"
        "C|试听控制|1/2 快退/进 5s · 3 暂停 · 长按 3 选标记\n"
        "N|标记编辑|标记菜单长按 3 增/移/删（写回 .cue）",
        "1/2 切按钮 · 3 执行 · 4 返回录音"
    },
    {
        "列表操作菜单与详情/删除", GUIDE_KIND_SHOT, "recorder_lib_menu", NULL,
        ">|列表长按 KEY_3 弹出 5 项菜单（同步处理 .wav 与 .cue）。\n"
        "N|试听录音|播放并支持跳转/编辑时间标记\n"
        "N|文件详情|7 字段：文件名/时长/采样率/格式/大小/标记/路径\n"
        "N|重命名|打开虚拟键盘（改名后排在编号文件之后）\n"
        "R|删除录音|二次确认（1 取消 / 2 确认删除，默认取消）\n"
        "N|返回|末尾第 5 项为「返回」· 4 关闭菜单",
        "1/2 选 · 3 执行 · 4 关闭菜单"
    },
    {
        "录音详情（7 字段）", GUIDE_KIND_SHOT, "recorder_details", NULL,
        ">|列表操作菜单选「文件详情」打开全屏滚动详情页。\n"
        "C|文件参数|文件名 / 时长 / 采样率 / 16bit 单声道 PCM\n"
        "C|体积与标记|精确字节与 MB 大小 / 时间标记数量\n"
        "C|存储路径|/sd/recording/ 下实际文件名\n"
        "N|KEY_1 / 2|滚动详情（加速 72/144/240px）；3/4 返回",
        "返回至列表操作菜单（非列表根页）"
    },
    {
        "虚拟键盘重命名", GUIDE_KIND_SHOT, "recorder_rename_kbd", NULL,
        ">|42 键：大写 A-Z、0-9、-、_ 及底部取消/保存（上限 47 字符）。\n"
        "N|KEY_1 / 2|一维循环移格（长按 400 ms 连跳）\n"
        "N|退 / 清|退格删除 1 字 / 清空当前输入\n"
        "N|取消 / 保存|返回列表 / 检查重名并同步改 .cue\n"
        "W|长按 KEY_3|在字符/退/清/保存键上直接保存（「取消」除外）",
        "原名含非支持字符时输入框从空开始"
    },
    {
        "录音设置与 3 套预设", GUIDE_KIND_SHOT, "recorder_settings", NULL,
        ">|默认「人声」预设（AGC 轻度开）；存 .settings。\n"
        "C|主菜单项|模式 / 采样率(48..16k) / 增益(-12..+24dB)\n"
        "C|定时与息屏|定时(关/5..60分) · 息屏(关/15/30/60秒)\n"
        "C|子菜单入口|音频处理(4项) / 更多设置(4项)\n"
        "R|恢复默认设置|弹出二次确认重置「人声」预设与 40% 音量",
        "1/2 浏览 · 3 修改/进入 · 4 保存返回"
    },
    {
        "参数与增益编辑弹窗", GUIDE_KIND_SHOT, "recorder_edit_dialog", NULL,
        ">|所有可调设置及预览/录音态增益均复用居中弹窗。\n"
        "N|KEY_1 / 2|减小 / 增大（增益长按 1.2s 起步进 2 dB）\n"
        "N|KEY_3|确认并保存（录音态切为「自定义」模式）\n"
        "N|KEY_4|取消修改并关闭弹窗\n"
        "C|锁定提示|开启 AGC 时增益自动托管，不可手动编辑",
        "3 套预设：原声 / 人声(默认) / 会议"
    },
    {
        "音频处理子页（4 项）", GUIDE_KIND_SHOT, "recorder_processing", NULL,
        ">|设置页第 4 项进入，针对麦克风信号实时预处理。\n"
        "C|输入声道|左路(默认) / 右路 / 双路平均\n"
        "C|高通滤波|关闭 / 80 Hz(人声) / 120 Hz / 180 Hz\n"
        "C|自动增益|关闭 / 轻度(+6dB 默认) / 标准(+12dB)\n"
        "C|峰值限制|关闭 / 开启（>28000 软限幅防爆音）",
        "4 返回设置页第 4 行"
    },
    {
        "更多设置子页（4 项）", GUIDE_KIND_SHOT, "recorder_more", NULL,
        ">|设置页第 8 项进入，控制分段、延时、预录与试听方式。\n"
        "C|录音分段|关闭 / 10 / 30 / 60 分钟（无缝切分）\n"
        "C|启动延时|关闭 / 3 / 5 / 10 秒倒计时（可按 4 取消）\n"
        "C|预录时长|关闭 / 1 / 3 / 5 秒（仅预览且无延时）\n"
        "C|试听方式|移交音乐(默认) / 内置试听(支持标记编辑)",
        "4 返回设置页第 8 行"
    },
};

static const guide_entry_t kRecChildren[] = {
    {
        "recorder:intro", "基础入门", "首页 · 录音列表",
        GUIDE_ENTRY_DECK, NULL, kRecIntro,
        sizeof(kRecIntro) / sizeof(kRecIntro[0])
    },
    {
        "recorder:adv", "进阶拓扑与快捷键", "预览 · 录音 · 打标 · 菜单 · 键盘 · 13 设置",
        GUIDE_ENTRY_DECK, NULL, kRecAdv,
        sizeof(kRecAdv) / sizeof(kRecAdv[0])
    },
};

static const guide_dir_t kRecDir = {
    "recorder", "录音机", "基础入门 + 7 页图文进阶手册",
    kRecChildren, sizeof(kRecChildren) / sizeof(kRecChildren[0])
};

const guide_entry_t g_entry_recorder = {
    "recorder", "录音机", "快速录音 · 打标 · 试听 · 音频处理",
    GUIDE_ENTRY_DIR, &kRecDir, NULL, 0
};

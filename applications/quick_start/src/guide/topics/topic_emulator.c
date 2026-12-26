#include "topic_defs.h"

static const guide_page_t kEmuIntro[] = {
    {
        "ROM 列表与中文文件名", GUIDE_KIND_SHOT, "emulator_roms", NULL,
        ">|按 /sd/rom/{gb,nes,gba} 读取，仅支持常规文件（<=32 MiB）。\n"
        "C|支持扩展名|GB: .gb/.gbc/.dmg · NES: .nes · GBA: .gba\n"
        "C|列表与字体|12 行/页，ASCII 排序；FreeType 仅渲染 ROM 名\n"
        "N|KEY_1 / 2|切换 ROM（长按 400 ms 连滚）\n"
        "N|KEY_3 / 4|3 加载启动 · 4 返回机种选择",
        "支持 --rom-root 与 --core-dir 参数"
    },
    {
        "虚拟手柄与姿态方向", GUIDE_KIND_SHOT, "emulator_play", NULL,
        ">|GB/NES 共 8 键；GBA 共 10 键（多出 L/R 肩键），初始聚焦 A。\n"
        "N|KEY_1 / 2|切换焦点键（按住 KEY_3 时锁定 1/2）\n"
        "N|按住 KEY_3|电平触发按下当前虚拟键（短按即生效）\n"
        "C|倾斜方向盘|开启后禁用方向键聚焦，支持斜向与方向+动作\n"
        "N|KEY_4|自动存脏 .sav，暂停音频并打开暂停菜单",
        "无 Turbo/快进/重映射 · 512x512 帧上限"
    },
};

static const guide_page_t kEmuAdv[] = {
    {
        "机种选择与实验核心", GUIDE_KIND_SHOT, "emulator_systems", NULL,
        ">|3 套 libretro 内置核心 + 独立 SETTINGS 入口（无退出确认）。\n"
        "C|GB / GBC|gambatte（免 BIOS，整数 2× 缩放）\n"
        "C|NES|quicknes（免 BIOS，直出 48 kHz）\n"
        "C|GBA（实验）|gpsp（内置开源 BIOS，1× 居中）\n"
        "N|KEY_4|保存 config.ini 并直接退出模拟器",
        "加载失败跳 ERROR 页（3/4 回 ROM 列表）"
    },
    {
        "暂停菜单（7 项）", GUIDE_KIND_SHOT, "emulator_menu", NULL,
        ">|游戏中按 KEY_4 打开，顶部显示 SRAM SAVED 等状态。\n"
        "N|CONTINUE|恢复游戏（需先松开一次 KEY_3 防误触）\n"
        "N|SAVE / LOAD|进入 3 槽位即时存档读取界面\n"
        "W|RESTART|琥珀色警告：立即重启当前 ROM\n"
        "N|SETTINGS|打开设置浮层（音量 / 倾斜方向盘 / 灵敏度）\n"
        "R|退出项|EXIT TO ROM LIST / EXIT EMULATOR(红，释放音频)",
        "1/2 循环选 · 3 执行 · 4 恢复游戏"
    },
    {
        "3 槽位即时存档与 .sav", GUIDE_KIND_SHOT, "emulator_slots", NULL,
        ">|所有数据存 /sd/config/emulator/{config.ini,saves,states}。\n"
        "C|即时存档|3 槽位 .slot1..3.state（EPSS 头，上限 4 MiB）\n"
        "C|覆盖与读档|槽位显示保存时间；读档成功直回游戏\n"
        "C|电池存档|.sav 仅在暂停/切列表/退出且 CRC 变化时写入\n"
        "C|错误提示|EMPTY / CORRUPT STATE / STATE MISMATCH",
        "游戏进行中不做周期性自动写 .sav"
    },
    {
        "GBA 10 键与倾斜方向", GUIDE_KIND_SHOT, "emulator_gba", NULL,
        ">|GBA 多出 L/R 肩键（1× 居中）；开启倾斜后方向区变圆盘。\n"
        "C|倾斜方向盘|方向区禁用焦点遍历，中心圆点随倾角移动\n"
        "C|并发按键|支持斜向（UL/DR）及方向+1 动作键同按\n"
        "N|KEY_1 / 2|仅切换 B/A/L/R/SELECT/START 动作键\n"
        "N|按住 KEY_3|按下当前动作键；KEY_4 存 .sav 并暂停",
        "顶栏示 FOCUS/PRESS 与 TILT 方向状态"
    },
    {
        "设置总览与 AUDIO 状态", GUIDE_KIND_SHOT, "emulator_settings", NULL,
        ">|机种页与暂停菜单均可进入（底栏示实时音频状态）。\n"
        "N|KEY_1 / 2|在 5 行设置项间循环移动（长按连滚）\n"
        "N|VOLUME|按 3 进两步编辑（默认 60%，±5%）\n"
        "N|TILT / SENS|开关直切；关闭体感时 SENS 禁用\n"
        "N|GBA SKIP|跳帧 OFF(默认) / 1 / 2 / AUTO 实时生效\n"
        "N|SAVE & BACK|保存 config.ini 并返回上层页面",
        "1/2 移动 · 3 编辑/切换 · 4 保存返回"
    },
    {
        "音量两步编辑与状态", GUIDE_KIND_SHOT, "emulator_vol_edit", NULL,
        ">|选中 VOLUME 按 KEY_3 进入两步编辑，底栏示 AUDIO 状态。\n"
        "N|KEY_1 / 2|音量 -5% / +5%（范围 0-100%，默认 60%）\n"
        "N|KEY_3 / 4|完成编辑并保存 config.ini\n"
        "C|AUDIO 状态|OK C<card> [U<欠载>] · 离线静音不报错\n"
        "C|PCM 策略|48 kHz / 2ch / S16_LE 跨 ROM 全局复用",
        "欠载计数 U 在暂停时汇总、切 ROM 清零"
    },
    {
        "倾斜开关与灵敏度", GUIDE_KIND_SHOT, "emulator_tilt_set", NULL,
        ">|TILT D-PAD 按 3 直切开关；SENS 按 3 循环 5 档并即存。\n"
        "C|5 档角度|LOW 18° / MED-LO 14° / STD 11° / HIGH 8° / MAX 6°\n"
        "C|自动归零|进出游戏与开关切换时自动归零（无提示弹窗）\n"
        "C|离线检测|无传感器时提示 NO IMU DETECTED\n"
        "N|SAVE & BACK|保存 config.ini 并返回上层页面",
        "1/2 切行 · 3 编辑/切换 · 4 保存返回"
    },
};

static const guide_entry_t kEmuChildren[] = {
    {
        "emulator:intro", "基础入门", "ROM 列表 · 虚拟手柄与姿态",
        GUIDE_ENTRY_DECK, NULL, kEmuIntro,
        sizeof(kEmuIntro) / sizeof(kEmuIntro[0])
    },
    {
        "emulator:adv", "进阶拓扑与快捷键", "机种 · 7 项菜单 · 存档 · 设置音量",
        GUIDE_ENTRY_DECK, NULL, kEmuAdv,
        sizeof(kEmuAdv) / sizeof(kEmuAdv[0])
    },
};

static const guide_dir_t kEmuDir = {
    "emulator", "复古模拟器", "基础入门 + 进阶拓扑与快捷键",
    kEmuChildren, sizeof(kEmuChildren) / sizeof(kEmuChildren[0])
};

const guide_entry_t g_entry_emulator = {
    "emulator", "复古模拟器", "GB/NES/GBA · 存档槽位 · 姿态方向",
    GUIDE_ENTRY_DIR, &kEmuDir, NULL, 0
};

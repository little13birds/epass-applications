#include "topic_defs.h"

static const guide_page_t kSystemIntro[] = {
    {
        "干员列表与拖拽排序", GUIDE_KIND_SHOT, "oplist", NULL,
        ">|待机按 KEY_1/2 进入；角标示「数据」(SD) 与分辨率档。\n"
        "N|短按 KEY_3|切换为当前桌面壁纸（存在 /root/epass_oporder.txt）\n"
        "W|长按 KEY_3|进入排序（选中变橙，1/2 移位，3 或 4 保存）\n"
        "C|底部按钮|刷新列表 / 主菜单 / 壁纸管理（装有应用时）",
        "排序无取消不保存键 · 1/2 选 · 4 回待机"
    },
    {
        "设备参数定值（系统设置）", GUIDE_KIND_SHOT, "settings", NULL,
        ">|下拉项按 3 展开，1/2 选值，再按 3 确认（4 先退编辑）。\n"
        "C|3 个开关|低电关机(开) / 跳过入场(关) / 不显信息层(关)\n"
        "C|轮播设置|顺序·随机·手动 / 间隔 1·3·5·10·30 分钟\n"
        "C|6 套主题|深色/浅色/Nord/Gruvbox/Solarized · 壁纸音量\n"
        "N|功能入口|光标设置 / 管理壁纸 / 重置USB模式",
        "重置USB直接唤起连接选择 · 4 回主菜单"
    },
    {
        "设备信息与容量", GUIDE_KIND_SHOT, "sysinfo", NULL,
        ">|展示系统盘(NAND)与数据盘(SD)占用、版本校验与内存。\n"
        "C|按钮焦点|KEY_1/2 在「返回」与「格式化数据盘」间切换\n"
        "N|文本区域|信息标签本身不支持按键滚动\n"
        "R|格式化|弹出二次确认清空数据盘，操作前请先备份",
        "1/2 切按钮 · 3 执行 · 4 回主菜单"
    },
};

static const guide_page_t kSystemAdv[] = {
    {
        "桌面跳转与系统弹窗", GUIDE_KIND_SHOT, "mainmenu", NULL,
        "@核心界面与模态层\n"
        "C|待机 ↔ 扩展|1/2 干员 · 3 扩列 · 4 主菜单 · 切屏静音按键\n"
        "C|姿态归零|仅姿态工具做全局校准；桌面以当前姿态为相对零点\n"
        "C|二次确认|关机 / 格式化 / FIDO 身份验证（默认取消）\n"
        "R|常见告警|低电 / 干员失败 / SD 失败 / 后台运行中 / 解码失败",
        "过渡期间按键会自动丢弃防误触"
    },
    {
        "文件管理器说明", GUIDE_KIND_CARD, NULL,
        "主菜单「文件」入口（lv_file_explorer）",
        "@实机行为\n"
        "C|起始目录|A:/root/（记住 /root/epass_fm_lastdir.txt）\n"
        "N|浏览与启动|点击媒体可按扩展名派发给对应已装应用\n"
        "N|退出按键|进入即为编辑态，按 KEY_4 直接回主菜单\n"
        "-\n"
        "@使用建议\n"
        "N|大文件传输|优先走 USB MTP 或 Web 管理端\n"
        "N|媒体浏览|建议直接打开音乐/视频/图片/电子书应用",
        "1/2 移动 · 3 打开 · 4 回主菜单"
    },
    {
        "IMU 光标设置与校准", GUIDE_KIND_SHOT, "cursor_settings", NULL,
        ">|四元数相对姿态解算，默认哪边低往哪边（整体反转）。\n"
        "C|5 档速率|慢速(28°)/标准(18°)/较快(13°)/快速/极快\n"
        "N|操作方式|1/2 切控件，3 进下拉；聚焦「居中归零」按 3\n"
        "C|共享与落盘|图片与电子书共用；存 /data/passport-imu.cal\n"
        "N|返回键修复|非编辑态按 KEY_4 返回系统设置页",
        "EIMU V2 · 优先 /data，回退 /etc 与 /sd/config/imu/cal.ini"
    },
};

static const guide_entry_t kSystemChildren[] = {
    {
        "system:intro", "基础入门", "干员 · 设备参数定值 · 设备信息",
        GUIDE_ENTRY_DECK, NULL, kSystemIntro,
        sizeof(kSystemIntro) / sizeof(kSystemIntro[0])
    },
    {
        "system:adv", "进阶拓扑与文件管理", "弹窗 · 文件管理 · 光标与校准",
        GUIDE_ENTRY_DECK, NULL, kSystemAdv,
        sizeof(kSystemAdv) / sizeof(kSystemAdv[0])
    },
};

static const guide_dir_t kSystemDir = {
    "system", "系统设置与光标体验", "基础入门 + 进阶拓扑与文件管理",
    kSystemChildren, sizeof(kSystemChildren) / sizeof(kSystemChildren[0])
};

const guide_entry_t g_entry_system = {
    "system", "2. 系统设置与光标体验", "干员 · 6 主题 · 文件 · IMU 光标",
    GUIDE_ENTRY_DIR, &kSystemDir, NULL, 0
};

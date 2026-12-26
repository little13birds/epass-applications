#include "topic_defs.h"

static const guide_page_t kBasicsPages[] = {
    { "按键位置与手势", GUIDE_KIND_KEYMAP, NULL, NULL, NULL, NULL },
    { "设备自检", GUIDE_KIND_SELFTEST, NULL, NULL, NULL, NULL },
    {
        "待机播放与电源键", GUIDE_KIND_SHOT, "playback", NULL,
        ">|开机默认停留在本页，循环展示当前壁纸。\n"
        "N|KEY_1 / 2|打开干员列表切换桌面立绘/动态壁纸\n"
        "N|KEY_3|打开扩列信息页\n"
        "N|KEY_4|进入系统主菜单\n"
        "W|电源键 KEY_0|短按(<600ms)息屏；亮屏长按弹关机确认",
        "电量<=5% 持续30s报警、60s 自动关机"
    },
    {
        "主菜单与亮度/关机", GUIDE_KIND_SHOT, "mainmenu", NULL,
        ">|六宫格：干员 / 扩列图 / 应用 / 文件 / 设置 / 设备。\n"
        "C|亮度滑条|1..9(默认 5)，编辑时 1 加 / 2 减(反向)\n"
        "N|重启程序|直接重启桌面程序（无二次确认）\n"
        "R|关机按钮|弹「=PRTS二次确认=」，安全停机防只读\n"
        "C|底部版本|ArkEPass-Rev 版本号与作者信息",
        "1/2 切换 · 3 进入 · 4 返回待机"
    },
    {
        "扩列信息展示", GUIDE_KIND_SHOT, "dispimg", NULL,
        ">|读取 NAND 内 /dispimg 图片（不扫 SD），等比居中。\n"
        "C|支持格式|.jpg / .jpeg / .png / .bmp / .gif\n"
        "N|KEY_1 / 2|切换上/下一张（边界不回绕，最多 128 张）\n"
        "N|KEY_3 / 4|两者均可关闭并返回待机播放页\n"
        "C|推荐尺寸|360x640 或 720x1280（Web 端 9:16 裁剪）",
        "空目录显示 Prts Warning 提示复制到 /dispimg"
    },
    {
        "USB 四种工作模式", GUIDE_KIND_SHOT, "usbselect", NULL,
        ">|每次连接电脑枚举时弹出（提示「检测到USB连接」）。\n"
        "C|管理 APP|网页 / 安卓管理端传图与装应用\n"
        "C|FIDO 密钥|硬件通行密钥身份验证模式\n"
        "C|文件 / MTP|直拷媒体文件到 /sd 存储卡\n"
        "N|仅充电|屏蔽数据功能，仅进行供电充电",
        "1/2 选 · 3 确认（设置页可重新唤起选择）"
    },
    {
        "SD 目录与手册入口", GUIDE_KIND_SHOT, "quick_start_home", NULL,
        ">|媒体资源按目录分类放入 SD 卡根目录（FAT32）。\n"
        "C|常用媒体|/sd/{assets,music,video,ebook,pictures}\n"
        "C|其他目录|/sd/{roms,recordings,app}\n"
        "N|手册层级|根目录 > 应用 > 基础入门 / 进阶目录\n"
        "N|应用内帮助|菜单选「使用帮助」直达对应应用目录",
        "1/2 选目录 · 3 打开 · 4 返回"
    },
};

const guide_entry_t g_entry_basics = {
    "basics", "1. 首次开机与基础操作", "按键图 · 自检 · 主菜单 · USB · SD",
    GUIDE_ENTRY_DECK, NULL, kBasicsPages,
    sizeof(kBasicsPages) / sizeof(kBasicsPages[0])
};

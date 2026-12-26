#include "topic_defs.h"

static const guide_page_t kWpIntro[] = {
    {
        "壁纸管理与列表角标", GUIDE_KIND_SHOT, "wallpaper_3d", NULL,
        ">|统一管理 H.264 MP4 视频与 3D 视差壁纸（无静态图片格式）。\n"
        "C|扫描目录|/assets、/sd/assets 及旧版 /sd/wallpaper*\n"
        "C|常用角标|当前 / 3D / 3D·音 / 动态3D / 视频 / 视频·音\n"
        "C|异常角标|当前·缺音 / 3D·缺音 / 视频·缺音 / 仅预览\n"
        "N|短按 KEY_3|3D 进入预览；纯视频直接弹「设为桌面」\n"
        "W|长按 KEY_3|打开壁纸操作菜单（400 ms）",
        "1/2 选（长按连滚）· 3 动作 · 4 退出"
    },
    {
        "壁纸操作菜单", GUIDE_KIND_SHOT, "wallpaper_menu", NULL,
        ">|列表长按 KEY_3 弹出，内容随类型与空库状态变化。\n"
        "C|预览视差|非纯视频包支持进入 3D 视差预览\n"
        "C|设为桌面|从桌面启动且带有效 UUID 的包可应用\n"
        "N|刷新素材|重新扫描所有壁纸目录（忽略无效包）\n"
        "N|使用帮助|进入本手册目录（返回保留列表会话）\n"
        "N|返回|关闭菜单；空库仅保留刷新/帮助/返回",
        "1/2 选（长按连滚）· 3 执行 · 4 关闭"
    },
};

static const guide_page_t kWpAdv[] = {
    {
        "预览按键（短按与长按）", GUIDE_KIND_SHOT, "wallpaper_preview", NULL,
        ">|倾斜体验 3D 视差；底栏 HUD 4 秒自动隐藏。\n"
        "N|短按 KEY_1/2|在线调回正 0..5 档；离线手动左右切帧\n"
        "W|长按 KEY_1/2|切换上/下一个非纯视频壁纸（400 ms）\n"
        "N|短按 KEY_3|姿态回正并显隐底部 HUD（无菜单）\n"
        "W|长按 KEY_3|画面旋转 +90°（0/90/180/270°）\n"
        "W|长按 KEY_4|循环灵敏度 S1/S2/S3（1.2s 防抖保存）",
        "短按 4 先关 HUD，再按才退回列表"
    },
    {
        "设为桌面确认弹窗", GUIDE_KIND_SHOT, "wallpaper_confirm", NULL,
        ">|纯视频短按 3 或菜单选「设为桌面」弹出（默认确认应用）。\n"
        "N|KEY_1 / 2|1 切「取消」/ 2 切「确认应用」\n"
        "N|KEY_3 / 4|3 应用并退出回桌面；4 取消返回列表\n"
        "C|校准弹窗|首次无校准时预览弹 0..32 进度（3/4 跳过）\n"
        "C|回正与灵敏|回正 0..5(默认 1) · 灵敏度 S1/S2(默认)/S3",
        "直开模式 <mp4> 关 HUD 后按 4 退出"
    },
    {
        "素材包规范与限制", GUIDE_KIND_CARD, NULL, NULL,
        "@epconfig.json 清单\n"
        "C|必填字段|version(1/2)、uuid(36位)、loop.file\n"
        "C|loop.audio|view_grid 下禁内嵌，需外置 .m4a/.mp4\n"
        "C|view_grid|columns/rows>=2、center、tilt_deg(3..75)\n"
        "C|动态 3D|time_frames>=2、timeline_fps、view_major\n"
        "@视频限制与偏好保存\n"
        "C|解码限制|H.264 逐行含 IDR，单帧上限 512 KiB\n"
        "C|预览无声|管理页仅示角标，不播音轨（缺音只在列表）\n"
        "C|偏好路径|/sd/config/wallpaper/wp-<uuid>.cfg（最多 256 包）",
        "41x41 仅为推荐尺寸；任意 >=2x2 均支持"
    },
};

static const guide_entry_t kWpChildren[] = {
    {
        "wallpaper_3d:intro", "基础入门", "列表角标 · 操作菜单",
        GUIDE_ENTRY_DECK, NULL, kWpIntro,
        sizeof(kWpIntro) / sizeof(kWpIntro[0])
    },
    {
        "wallpaper_3d:adv", "进阶拓扑与快捷键", "预览键位 · 弹窗档位 · 素材规范",
        GUIDE_ENTRY_DECK, NULL, kWpAdv,
        sizeof(kWpAdv) / sizeof(kWpAdv[0])
    },
};

static const guide_dir_t kWpDir = {
    "wallpaper_3d", "壁纸管理", "基础入门 + 进阶拓扑与快捷键",
    kWpChildren, sizeof(kWpChildren) / sizeof(kWpChildren[0])
};

const guide_entry_t g_entry_wallpaper = {
    "wallpaper_3d", "壁纸管理", "视频/视差壁纸 · 键位 · epconfig 规范",
    GUIDE_ENTRY_DIR, &kWpDir, NULL, 0
};

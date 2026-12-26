#include "topic_defs.h"

static const guide_page_t kEbookIntro[] = {
    {
        "纯净阅读界面与翻页", GUIDE_KIND_SHOT, "ebook_reader", NULL,
        ">|正文全屏无遮挡，仅底边保留 2 px 蓝色进度条（支持 .epub/.txt）。\n"
        "N|KEY_1 / 2|上/下翻页（长按 400ms 后每 300ms 连翻）\n"
        "N|短按 KEY_3|同时弹出上下双栏控制台\n"
        "W|长按 KEY_3|400 ms 弹快捷菜单（添加书签 / 使用帮助）\n"
        "N|KEY_4|按进入来源返回书架/最近/首页，直开则退出",
        "打开大书时依次显示解析/缓存/渲染进度"
    },
    {
        "阅读器双栏控制台", GUIDE_KIND_SHOT, "ebook_bars", NULL,
        ">|顶部显示书名/章节与右上 X/Y 页码；底栏示页数与百分比。\n"
        "N|KEY_1 / 2|左右循环切换 6 个功能按钮\n"
        "N|6 个按钮|进度 / 目录 / 书签 / 图片 / 设置 / 详情\n"
        "N|短按 KEY_3|进入当前按钮对应功能\n"
        "N|KEY_4|收起双栏，恢复纯净阅读",
        "进度实时自动保存（1500 ms 防抖，EBP2 格式）"
    },
};

static const guide_page_t kEbookAdv[] = {
    {
        "阅读器四宫格首页", GUIDE_KIND_SHOT, "ebook_home", NULL,
        ">|四宫格入口：书架 / 最近记录 / 上次阅读 / 设置。\n"
        "C|书架与最近|浏览 /sd/ebook；最近记录最多保留 16 条\n"
        "C|上次阅读|快速继续最近打开的书籍（空库有提示）\n"
        "C|直开模式|外部传入文件路径跳过首页，4 退出应用\n"
        "N|KEY_1 / 2|切换四宫格焦点；3 进入；4 退出",
        "1/2 切换 · 3 进入 · 4 退出"
    },
    {
        "书架与多级子目录", GUIDE_KIND_SHOT, "ebook_library", NULL,
        ">|浏览 /sd/ebook 子目录（无搜索功能），示已读进度。\n"
        "N|KEY_1 / 2|上下选择（连按一次跳 3 行）\n"
        "W|书架长按 3|文件 3 项（阅读/从头/返回）；文件夹示详情\n"
        "R|最近长按 3|5 项：阅读/从头/单删(无确认)/清空(确认)\n"
        "N|KEY_4|返回上级目录（根层回首页）",
        "书架副标题示格式 · 大小(MB) · 已读 %"
    },
    {
        "续读弹窗与快捷菜单", GUIDE_KIND_SHOT, "ebook_resume", NULL,
        ">|续读设为「打开时询问」且有有效进度时弹出。\n"
        "N|KEY_1 / 2|在「继续阅读」与「从头开始」间切换\n"
        "N|KEY_3 / 4|3 确认进入；4 取消回到列表\n"
        "C|最近记录|最多保留 16 条（改大小/时间自动移除）\n"
        "C|打开阶段|大书依次示解析/加载缓存/创建缓存/渲染",
        "在阅读设置中可改为自动续读或从头"
    },
    {
        "阅读快捷操作弹窗", GUIDE_KIND_SHOT, "ebook_quick", NULL,
        ">|纯净阅读态长按 KEY_3（400 ms）弹出快捷菜单。\n"
        "N|添加书签|保存当前 XPointer 锚点（上限 16 条）\n"
        "N|使用帮助|保存进度并直达本手册电子书目录\n"
        "C|书签管理|双栏控制台 > 书签，长按 3 删除二次确认\n"
        "N|KEY_4|关闭快捷弹窗继续阅读",
        "1/2 切换 · 3 执行 · 4 关闭"
    },
    {
        "进度条游标跳页", GUIDE_KIND_SHOT, "ebook_progress", NULL,
        ">|双栏控制台选「进度」进入编辑，游标闪烁示预览页。\n"
        "N|KEY_1 / 2|调整目标页（按总页数 3 档阶梯加速）\n"
        "C|松开即跳|松开 KEY_1/2 立刻提交页面渲染跳转\n"
        "N|KEY_3 / 4|两者均退出编辑态回到双栏控制台\n"
        "C|蓝条语义|底部蓝条保持当前实页，白标示预览页",
        "单页书不绘制游标把手"
    },
    {
        "书籍详情（10 字段）", GUIDE_KIND_SHOT, "ebook_details", NULL,
        ">|双栏控制台选「详情」打开全屏滚动详情页。\n"
        "C|书籍信息|书名 / 作者 / 格式 / 语言 / 文件大小\n"
        "C|阅读状态|当前页数 / 进度 % / 目录项 / 书签数 / 路径\n"
        "C|格式限制|.epub/.txt；内嵌图仅 PNG/JPEG <=1024px\n"
        "N|KEY_1 / 2|滚动（72/144/240px）；3/4 返回阅读",
        "禁用 GIF/SVG/WebP；缓存仅存 dom"
    },
    {
        "阅读设置与 128 MiB 缓存", GUIDE_KIND_SHOT, "ebook_settings", NULL,
        ">|阅读中进设置改字号/主题可保留锚点实时异步重排。\n"
        "C|字号(640p)|18 / 20(默认) / 22 / 26 px\n"
        "C|主题(3 套)|白昼 / 夜间 / 护眼（菜单保持深色）\n"
        "C|亮度 / 续读|1..9(默认 5) · 打开询问/自动续读/从头\n"
        "C|清空阅读缓存|crengine 排版缓存(128MiB)，须先关书清理",
        "偏好存 .ebook-prefs；进度书签存 .ebook_state/"
    },
    {
        "书内看图菜单与光标手势", GUIDE_KIND_CARD, NULL, NULL,
        "@图片列表与查看菜单（列表上限前 8 张）\n"
        "C|查看菜单|光标模式 / 适应 / 1:1 / 旋转 90° / 显隐栏 / 返回\n"
        "N|普通看图|1/2 上/下一张 · 短 3 光标 · 长 3 菜单 · 4 返回\n"
        "@IMU 光标手势（22px 方形死区；平移 4px）\n"
        "W|按住 1+倾|SE 框选放大 · NW 复原 · NE ×1.5 · SW ÷1.5\n"
        "W|按住 2+倾|左/右切图 · 上旋 90° · 下 1:1/Fit 切换\n"
        "W|按住 3+倾|拖动平移（松手提交）；轻点切状态栏与小地图",
        "4 退出光标 · 切图退出光标并复位 Fit"
    },
};

static const guide_entry_t kEbookChildren[] = {
    {
        "ebook_reader:intro", "基础入门", "纯净阅读 · 双栏控制台",
        GUIDE_ENTRY_DECK, NULL, kEbookIntro,
        sizeof(kEbookIntro) / sizeof(kEbookIntro[0])
    },
    {
        "ebook_reader:adv", "进阶拓扑与快捷键", "书架 · 设置缓存 · 跳页 · 书内看图",
        GUIDE_ENTRY_DECK, NULL, kEbookAdv,
        sizeof(kEbookAdv) / sizeof(kEbookAdv[0])
    },
};

static const guide_dir_t kEbookDir = {
    "ebook_reader", "电子书阅读器", "基础入门 + 进阶拓扑与快捷键",
    kEbookChildren, sizeof(kEbookChildren) / sizeof(kEbookChildren[0])
};

const guide_entry_t g_entry_ebook = {
    "ebook_reader", "电子书阅读器", "EPUB/TXT · 护眼主题 · 缓存 · 书内看图",
    GUIDE_ENTRY_DIR, &kEbookDir, NULL, 0
};

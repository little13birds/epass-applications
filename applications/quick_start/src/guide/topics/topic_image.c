#include "topic_defs.h"

static const guide_page_t kImgIntro[] = {
    {
        "图片浏览、静图与 GIF", GUIDE_KIND_SHOT, "image_viewer", NULL,
        ">|默认打开 /sd/pictures（不可读回退 /sd），跳过点文件。\n"
        "C|支持格式|JPG(EXIF)/PNG/BMP(24·32位)/GIF(<=1024px)\n"
        "N|KEY_1 / 2|上/下一张（看图不回绕；目录回绕且连跳 3 行）\n"
        "N|短按 KEY_3|静图进 IMU 光标模式；GIF 切换暂停/继续\n"
        "W|长按 KEY_3|打开动态操作菜单（400 ms）\n"
        "N|KEY_4|返回目录（外部直开路径时直接退出应用）",
        "状态栏示原图尺寸与预览缓冲比例（<=1024px）"
    },
    {
        "IMU 十字光标与缩放", GUIDE_KIND_SHOT, "image_cursor", NULL,
        ">|按住按键倾斜控制，默认哪边低往哪边（系统设置调速/反转）。\n"
        "N|按住 KEY_3|拖动平移（死区 4px）；轻点切底栏与小地图\n"
        "C|小地图显示|仅放大 >1.05x 且可平移时出现于右上角\n"
        "C|状态指示|[等待 IMU] 每 1.5s 重连；静止 4s 自动隐藏\n"
        "N|KEY_4|退出光标模式回到普通看图",
        "Fit 态下轻按/拖动 KEY_3 均切换状态栏"
    },
};

static const guide_page_t kImgAdv[] = {
    {
        "目录浏览器与焦点记忆", GUIDE_KIND_SHOT, "image_browser", NULL,
        ">|每页 11 行；文件夹置顶并标 [目录]，跳过点文件。\n"
        "N|KEY_1 / 2|循环选择（长按连跳 3 行）\n"
        "N|短按 KEY_3|打开子目录或进入看图\n"
        "W|长按 KEY_3|打开 6 项动态目录操作菜单（400 ms）\n"
        "N|KEY_4|返回上级并恢复焦点（根目录则退出）",
        "默认 /sd/pictures（不可读回退 /sd）"
    },
    {
        "目录长按菜单（6 项）", GUIDE_KIND_SHOT, "image_browser_menu", NULL,
        ">|目录页长按 KEY_3（400 ms）弹出，随条件动态增减。\n"
        "N|打开 / 详情|打开目录或看图；详情分「文件夹/图片详情」\n"
        "N|刷新目录|重新扫描当前目录（索引夹紧保持在范围）\n"
        "N|浏览 /sd|仅不在 /sd 且 /sd 可读时出现\n"
        "N|帮助 / 返回|末两项固定为「使用帮助」与「返回」",
        "1/2 选（长按连滚）· 3 执行 · 4 关闭"
    },
    {
        "图片详情（9 字段）", GUIDE_KIND_SHOT, "image_details", NULL,
        ">|查看或目录菜单选「详情」打开全屏滚动页。\n"
        "C|静图信息|格式 / 原始尺寸 / 预览缓冲(MB) / EXIF / 大小\n"
        "C|视图状态|当前缩放 % / 旋转角度 / 完整路径\n"
        "C|GIF/目录|GIF 示帧数与播放态；目录示直属项目数\n"
        "N|KEY_1 / 2|滚动（72/144/240px）；3/4 返回",
        "仅 JPEG 解析 EXIF 方向；BMP 限 24/32位"
    },
    {
        "查看菜单（静图/GIF）", GUIDE_KIND_SHOT, "image_menu", NULL,
        ">|看图态长按 KEY_3（400 ms）；光标模式内无菜单。\n"
        "C|静图专有|光标模式 / 适应屏幕 / 1:1·Fit(屏中) / 旋转 90°\n"
        "C|GIF 专有|暂停·继续 GIF / 重新播放 GIF（禁缩放旋图）\n"
        "N|显隐状态栏|同步显示或隐藏底栏与右上角小地图\n"
        "N|详情/帮助/返回|全屏滚动详情页 · 使用帮助 · 返回",
        "静图载入失败时仅留状态栏/详情/帮助/返回"
    },
    {
        "光标手势阈值与格式限制", GUIDE_KIND_CARD, NULL, NULL,
        "@斜向与四向手势（22 px 方形死区）\n"
        "W|按住 1+倾|SE 框选(>=8px, >=1.05x) · NW Fit · NE×1.5 · SW÷1.5\n"
        "W|按住 2+倾|左/右切图(退出光标) · 上旋 90°(Fit) · 下 1:1/Fit\n"
        "W|按住 3+倾|4px 外平移（松手提交）；4 退出光标\n"
        "@详情页与解码限制\n"
        "C|详情滚动|1/2 按 72/144/240px 加速；3/4 返回\n"
        "C|格式约束|EXIF 仅 JPEG；BMP 24/32位；交错 PNG <=12MiB\n"
        "C|预览降采样|最长边 1024px；原图上限 16384px",
        "1/2 锚点缩放；菜单 1:1 围绕屏幕中心"
    },
};

static const guide_entry_t kImgChildren[] = {
    {
        "image_viewer:intro", "基础入门", "浏览与 GIF · 光标模式",
        GUIDE_ENTRY_DECK, NULL, kImgIntro,
        sizeof(kImgIntro) / sizeof(kImgIntro[0])
    },
    {
        "image_viewer:adv", "进阶拓扑与快捷键", "目录菜单 · 查看菜单 · 手势与限制",
        GUIDE_ENTRY_DECK, NULL, kImgAdv,
        sizeof(kImgAdv) / sizeof(kImgAdv[0])
    },
};

static const guide_dir_t kImgDir = {
    "image_viewer", "图片查看器", "基础入门 + 进阶拓扑与快捷键",
    kImgChildren, sizeof(kImgChildren) / sizeof(kImgChildren[0])
};

const guide_entry_t g_entry_image = {
    "image_viewer", "图片查看器", "目录浏览 · GIF · 光标手势 · 降采样",
    GUIDE_ENTRY_DIR, &kImgDir, NULL, 0
};

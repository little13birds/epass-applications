#include "topic_defs.h"

static const guide_page_t kMaintPages[] = {
    {
        "应用列表与后台控制", GUIDE_KIND_SHOT, "applist", NULL,
        ">|优先排列 8 个内置应用；其余扫描 /app 与 /sd/app。\n"
        "C|应用角标|「数据」(SD) / 「前台」 / 「后台」(绿=运行 灰=停)\n"
        "N|后台应用|按 3 切换启动/停止（发 SIGTERM，1s 后强杀）\n"
        "C|扩展启动|仅关联文件的应用提示不支持直接启动\n"
        "R|空/异常态|显示扫描错误与 /overlay 可写区剩余 KiB",
        "1/2 选择 · 3 启动/切换 · 4 回主菜单"
    },
    {
        "系统维护菜单（10 项）", GUIDE_KIND_CARD, NULL, NULL,
        "@硬件与启动配置（保存后需重启生效）\n"
        "C|接口 Overlay|adc/i2c0/i2s0/spi1/uart1·2/usbhost·hs 共 10 项\n"
        "C|扩展 Overlay|CardKB / CVBS / LSM6DS3 / ES8311 共 4 项\n"
        "C|配置与保存|查看启动配置 / 保存并应用（写 bootenv 或 env.txt）\n"
        "@密钥、数据与复位\n"
        "C|FIDO 令牌|查看删除密钥 / 导进导出未加密 /sd/fido_keys.tar\n"
        "R|格式化/出厂|格式化数据盘(无无损修复) · 恢复出厂(/.factory_reset)\n"
        "N|重启/退出|重启系统 · 退出维护应用（KEY_4 弹退出确认）",
        "SD 无损检查仅在开机 sdmount 自动运行"
    },
    {
        "常见排错与帮助入口", GUIDE_KIND_SHOT, "quick_start_apps", NULL,
        "C|没声音|查音量/静音；确认视频音频为 48 kHz AAC\n"
        "R|SD 只读|开机 fsck 失败会只读挂载；先备份再格式化\n"
        "W|光标漂移|平放进「姿态工具」DEBUG 页按 3 重校准\n"
        "N|空间不足|清电子书 128MiB 缓存、历史与旧视频\n"
        "N|应用帮助|7 个核心应用菜单内置「使用帮助」直达目录",
        "1/2 翻页 · 4 返回目录"
    },
    { "关于 ArkEPass-Rev", GUIDE_KIND_COMMUNITY, NULL, NULL, NULL, NULL },
};

const guide_entry_t g_entry_maintenance = {
    "maintenance", "4. 维护、排错与关于", "应用列表 · 系统维护 · 排错 · 关于",
    GUIDE_ENTRY_DECK, NULL, kMaintPages,
    sizeof(kMaintPages) / sizeof(kMaintPages[0])
};

#include "topic_defs.h"

static const guide_page_t kImuIntro[] = {
    {
        "3D 立方体姿态视图", GUIDE_KIND_SHOT, "imu_cube", NULL,
        ">|实时验证 LSM6DS3TR-C 六轴方向与姿态融合。\n"
        "N|短按 KEY_1/2|循环切换工具（立方体/水平仪/倾角尺）\n"
        "W|长按 KEY_1/2|调自动回正速度（1 加快 / 2 减慢）\n"
        "N|短按 KEY_3|开关自动回正（AUTO REC ON/OFF）\n"
        "W|长按 KEY_3|切换 OBSERVER / CUBE SELF（450 ms）\n"
        "W|长按 KEY_4|进入 6 轴调试页（500 ms）",
        "短按 4 保存并退出 · 校准中 3/4 跳过"
    },
};

static const guide_page_t kImuAdv[] = {
    {
        "LEVEL 双轴水平仪", GUIDE_KIND_SHOT, "imu_level", NULL,
        ">|核对 X/Y 轴正反；夹角 <0.5° 高亮绿色。\n"
        "N|短按 KEY_1/2|1 切回立方体 / 2 进倾角尺\n"
        "N|短按 KEY_3|锁定 / 恢复读数（HOLD / RESUME）\n"
        "W|长按 KEY_3|清锁定并设零点 / 复位（450 ms）\n"
        "R|FACE DOWN|翻面（>90°）时红字提示；长按 1/2 无效",
        "短按 4 退出 · 长按 4（500 ms）进调试"
    },
    {
        "INCLINE 倾角尺", GUIDE_KIND_SHOT, "imu_incline", NULL,
        ">|显示 0-180° 总倾角与 37 刻度水平标尺。\n"
        "N|短按 KEY_1/2|1 回水平仪 / 2 回立方体\n"
        "N|短按 KEY_3|锁定 / 恢复读数（HOLD / RESUME）\n"
        "W|长按 KEY_3|设相对零点 / 复位（ZERO / RESET）\n"
        "C|状态优先级|HOLD > RELATIVE > LIVE（示 X/Y 分量）",
        "离线/校准态暂退回立方体视图显示提示"
    },
    {
        "6 轴调试页与校准存储", GUIDE_KIND_SHOT, "imu_debug", NULL,
        ">|任意工具长按 KEY_4（500 ms）进入，200 ms 刷新。\n"
        "C|实时读数|源(IIO MOTION)/样本/加速度/陀螺/零偏/漂移\n"
        "N|KEY_3 RECAL|仅传感器在线时有效，重启 32 样本校准\n"
        "N|短按 KEY_4|关闭调试页返回当前工具\n"
        "C|存储区分|偏好 config/imu/prefs.ini · 零偏优先 /data/passport-imu.cal",
        "校准要求 ±0.7m/s² 且陀螺 <0.12rad/s"
    },
};

static const guide_entry_t kImuChildren[] = {
    {
        "imu_cube:intro", "基础入门", "3D 立方体与主操作",
        GUIDE_ENTRY_DECK, NULL, kImuIntro,
        sizeof(kImuIntro) / sizeof(kImuIntro[0])
    },
    {
        "imu_cube:adv", "进阶拓扑与快捷键", "水平仪 · 倾角尺 · 6 轴调试页",
        GUIDE_ENTRY_DECK, NULL, kImuAdv,
        sizeof(kImuAdv) / sizeof(kImuAdv[0])
    },
};

static const guide_dir_t kImuDir = {
    "imu_cube", "姿态工具", "基础入门 + 进阶拓扑与快捷键",
    kImuChildren, sizeof(kImuChildren) / sizeof(kImuChildren[0])
};

const guide_entry_t g_entry_imu_cube = {
    "imu_cube", "姿态工具", "立方体 · 水平仪 · 倾角尺 · 调试页",
    GUIDE_ENTRY_DIR, &kImuDir, NULL, 0
};

#include "guide_catalog.h"
#include "storage.h"
#include "sysinfo.h"
#include "ve_check.h"

#include <assert.h>
#include <stdio.h>
#include <string.h>

static void test_memory_reg_parse(void)
{
    /* F1C200s: base 0x80000000, size 0x04000000 (64MB) */
    const uint8_t reg64[] = { 0x80, 0x00, 0x00, 0x00, 0x04, 0x00, 0x00, 0x00 };
    unsigned mb = 0;
    assert(sysinfo_parse_memory_reg(reg64, sizeof(reg64), &mb));
    assert(mb == 64);
    assert(sysinfo_mem_is_expected(mb));

    /* F1C100s: 32MB, 应触发 WARNING */
    const uint8_t reg32[] = { 0x80, 0x00, 0x00, 0x00, 0x02, 0x00, 0x00, 0x00 };
    assert(sysinfo_parse_memory_reg(reg32, sizeof(reg32), &mb));
    assert(mb == 32);
    assert(!sysinfo_mem_is_expected(mb));

    /* 多 bank 求和: 32MB + 32MB */
    const uint8_t reg2bank[] = { 0x80, 0x00, 0x00, 0x00, 0x02, 0x00, 0x00, 0x00,
                                 0x82, 0x00, 0x00, 0x00, 0x02, 0x00, 0x00, 0x00 };
    assert(sysinfo_parse_memory_reg(reg2bank, sizeof(reg2bank), &mb));
    assert(mb == 64);

    /* 畸形输入 */
    assert(!sysinfo_parse_memory_reg(NULL, 8, &mb));
    assert(!sysinfo_parse_memory_reg(reg64, 0, &mb));
    assert(!sysinfo_parse_memory_reg(reg64, 7, &mb));
    const uint8_t zeros[8] = { 0 };
    assert(!sysinfo_parse_memory_reg(zeros, sizeof(zeros), &mb));
}

static void test_meminfo_round(void)
{
    /* 64MB 板 MemTotal 常见 ~55-60MB (内核保留后), 向上取整回 8MB 档 */
    assert(sysinfo_round_meminfo_mb(57340) == 56);  /* 55.99MB -> 56 */
    assert(sysinfo_round_meminfo_mb(65536) == 64);
    assert(sysinfo_round_meminfo_mb(63488) == 64);  /* 62MB -> 64 */
    assert(sysinfo_round_meminfo_mb(29000) == 32);  /* 32MB 板 ~28.3MB -> 32 */
}

static void test_cma_parse(void)
{
    const char *meminfo =
        "MemTotal:          57344 kB\n"
        "MemFree:           30000 kB\n"
        "CmaTotal:          32768 kB\n"
        "CmaFree:           32000 kB\n";
    unsigned mb = 0;
    assert(sysinfo_parse_cma_mb(meminfo, &mb));
    assert(mb == 32);
    assert(sysinfo_cma_is_expected(mb));

    /* 只有 16MB CMA: 显示层 + 视频不够用, 应触发 WARNING */
    assert(sysinfo_parse_cma_mb("CmaTotal:          16384 kB\n", &mb));
    assert(mb == 16);
    assert(!sysinfo_cma_is_expected(mb));

    /* CmaFree 不能被误当成 CmaTotal */
    assert(!sysinfo_parse_cma_mb("CmaFree:           32000 kB\n", &mb));
    /* 内核未开 CMA: /proc/meminfo 里根本没这两行 */
    assert(!sysinfo_parse_cma_mb("MemTotal:          57344 kB\n", &mb));
    assert(!sysinfo_parse_cma_mb("", &mb));
    assert(!sysinfo_parse_cma_mb(NULL, &mb));
}

static void test_ve_verdict(void)
{
    unsigned pct = 0;

    /* A 型: 绝对频率 <50MHz, 不论 enc/f2 */
    assert(ve_check_verdict(200, 200, VE_ENC_OLD, &pct) == VE_CHECK_DEFECTIVE);
    assert(ve_check_verdict(27000, 27500, VE_ENC_NONE, NULL) == VE_CHECK_DEFECTIVE);
    assert(ve_check_verdict(49999, 0, VE_ENC_NEW, NULL) == VE_CHECK_DEFECTIVE);
    /* f1=0 不除零, 仍按 A 型判 DEFECTIVE */
    assert(ve_check_verdict(0, 0, VE_ENC_OLD, &pct) == VE_CHECK_DEFECTIVE);

    /* B 型: PLL 看似正常但引擎窗口死 */
    assert(ve_check_verdict(297000, 0, VE_ENC_NONE, NULL) == VE_CHECK_DEFECTIVE);

    /* 新版 die: 窗口 sel=9 可写, 跳过整数跟随 → OK */
    assert(ve_check_verdict(297000, 0, VE_ENC_NEW, &pct) == VE_CHECK_OK);

    /* 老编码好片: 297→144 跟随 ~48% */
    assert(ve_check_verdict(297000, 144000, VE_ENC_OLD, &pct) == VE_CHECK_OK);
    assert(pct == 48);
    assert(ve_check_verdict(100000, 48000, VE_ENC_OLD, NULL) == VE_CHECK_OK);
    assert(ve_check_verdict(100000, 50000, VE_ENC_OLD, NULL) == VE_CHECK_OK); /* ~49% */
    /* 跟随比窗外 → UNKNOWN (分母 f1+1 的整数除法) */
    assert(ve_check_verdict(100000, 39000, VE_ENC_OLD, NULL) == VE_CHECK_UNKNOWN); /* 38% */
    assert(ve_check_verdict(100000, 62000, VE_ENC_OLD, NULL) == VE_CHECK_UNKNOWN); /* 61% */

    /* B 型: 整数模式杀死 VCO (f2=0) */
    assert(ve_check_verdict(297000, 0, VE_ENC_OLD, NULL) == VE_CHECK_DEFECTIVE);

    /* 非典型跟随比 → UNKNOWN (v1 只看绝对频率会误报 GOOD) */
    assert(ve_check_verdict(297000, 297000, VE_ENC_OLD, &pct) == VE_CHECK_UNKNOWN);
    assert(pct == 99);
    assert(ve_check_verdict(60000, 30000, VE_ENC_OLD, NULL) == VE_CHECK_OK); /* 50% */
}

static void test_boot_source(void)
{
    assert(sysinfo_parse_boot_source(
        "console=ttyS0,115200 root=/dev/mmcblk0p2 rootwait") == SYSINFO_BOOT_SD);
    assert(sysinfo_parse_boot_source(
        "console=ttyS0 ubi.mtd=3 root=ubi0:rootfs rootfstype=ubifs") == SYSINFO_BOOT_NAND);
    assert(sysinfo_parse_boot_source("root=/dev/mtdblock3") == SYSINFO_BOOT_NAND);
    assert(sysinfo_parse_boot_source("console=ttyS0") == SYSINFO_BOOT_UNKNOWN);
    assert(sysinfo_parse_boot_source(NULL) == SYSINFO_BOOT_UNKNOWN);
}

static void test_storage_parse(void)
{
    const char *mtd =
        "dev:    size   erasesize  name\n"
        "mtd0: 000e0000 00020000 \"u-boot\"\n"
        "mtd1: 00020000 00020000 \"bootenv\"\n"
        "mtd2: 00600000 00020000 \"boot\"\n"
        "mtd3: 01c00000 00020000 \"rootfs\"\n"
        "mtd4: 05d00000 00020000 \"data\"\n";
    int index = -1;
    assert(storage_parse_mtd_label(mtd, "rootfs", &index) && index == 3);
    assert(storage_parse_mtd_label(mtd, "data", &index) && index == 4);
    assert(storage_parse_mtd_label(mtd, "u-boot", &index) && index == 0);
    assert(storage_parse_mtd_label(mtd, "boot", &index) && index == 2);
    assert(storage_parse_mtd_label(mtd, "rootfs", NULL)); /* index_out 可为 NULL */
    assert(!storage_parse_mtd_label(mtd, "share", NULL));
    /* label 要整个匹配, 不能被前缀命中 */
    assert(!storage_parse_mtd_label(mtd, "root", NULL));
    assert(!storage_parse_mtd_label(mtd, "", NULL));
    assert(!storage_parse_mtd_label(NULL, "rootfs", NULL));
    assert(!storage_parse_mtd_label(mtd, NULL, NULL));

    unsigned long long bytes = 0;
    assert(storage_parse_block_sectors("31116288\n", &bytes));
    assert(bytes == 31116288ULL * 512);
    assert(!storage_parse_block_sectors("0\n", &bytes));
    assert(!storage_parse_block_sectors("", &bytes));
    assert(!storage_parse_block_sectors(NULL, &bytes));

    char buf[32];
    storage_format_size(31116288ULL * 512, buf, sizeof(buf)); /* ~15.9 GB */
    assert(strcmp(buf, "15.9 GB") == 0);
    storage_format_size(512ULL * 1000 * 1000, buf, sizeof(buf));
    assert(strcmp(buf, "512 MB") == 0);
    storage_format_size(2ULL * 1000 * 1000 * 1000, buf, sizeof(buf));
    assert(strcmp(buf, "2.0 GB") == 0);

    const char *dmesg =
        "[    0.221945] spi-nand spi0.0: Winbond SPI NAND was found.\n"
        "[    0.221978] spi-nand spi0.0: 128 MiB, block size: 128 KiB, "
        "page size: 2048, OOB size: 64\n";
    assert(storage_parse_nand_dmesg(dmesg, buf, sizeof(buf)));
    assert(strcmp(buf, "Winbond/128MB") == 0);
    assert(!storage_parse_nand_dmesg("no nand here", buf, sizeof(buf)));
    assert(!storage_parse_nand_dmesg(NULL, buf, sizeof(buf)));
}

static void check_dir_tree(const guide_dir_t *dir)
{
    assert(dir && dir->slug && dir->slug[0] && dir->title && dir->entry_count > 0);
    for (size_t i = 0; i < dir->entry_count; ++i) {
        const guide_entry_t *e = &dir->entries[i];
        assert(e->slug && e->slug[0] && e->title && e->title[0]);
        const guide_dir_t *rd = NULL;
        const guide_entry_t *rk = NULL;
        assert(guide_resolve_slug(e->slug, &rd, &rk, NULL));
        if (e->kind == GUIDE_ENTRY_DIR) {
            assert(e->dir && rd == e->dir);
            check_dir_tree(e->dir);
        } else {
            assert(e->pages && e->page_count > 0 && rk == e);
            for (size_t j = 0; j < e->page_count; ++j) {
                const guide_page_t *p = &e->pages[j];
                assert(p->title && p->title[0]);
                if (p->kind == GUIDE_KIND_SHOT)
                    assert(p->shot_name && p->shot_name[0]);
            }
        }
    }
}

static void test_guide_catalog(void)
{
    const guide_dir_t *root = guide_root_dir();
    const guide_dir_t *apps = guide_apps_dir();
    assert(root && root->entry_count == 4);
    assert(apps && apps->entry_count == 8);
    check_dir_tree(root);

    /* Every app folder must expose both :intro and :adv sub-decks */
    const char *app_slugs[] = {
        "sonix_music", "video_player", "recorder", "ebook_reader",
        "image_viewer", "emulator", "imu_cube", "wallpaper_3d"
    };
    for (size_t i = 0; i < sizeof(app_slugs) / sizeof(app_slugs[0]); ++i) {
        const guide_dir_t *d = NULL;
        const guide_entry_t *k = NULL;
        char buf[64];
        assert(guide_resolve_slug(app_slugs[i], &d, &k, NULL) && d && d->entry_count == 2);
        snprintf(buf, sizeof(buf), "%s:intro", app_slugs[i]);
        assert(guide_resolve_slug(buf, &d, &k, NULL) && k && k->page_count >= 1);
        snprintf(buf, sizeof(buf), "%s:adv", app_slugs[i]);
        assert(guide_resolve_slug(buf, &d, &k, NULL) && k && k->page_count >= 2);
    }

    /* Alias "cursor" lands directly on system:adv page 2 */
    const guide_dir_t *cd = NULL;
    const guide_entry_t *ck = NULL;
    int cpg = -1;
    assert(guide_resolve_slug("cursor", &cd, &ck, &cpg));
    assert(!cd && ck && strcmp(ck->slug, "system:adv") == 0 && cpg == 2);
    assert(!guide_resolve_slug("nonexistent_topic", NULL, NULL, NULL));

    /* First-boot flow: starts in basics page 0, finishes marking done */
    guide_nav_t nav;
    guide_nav_init(&nav, true, NULL, false);
    assert(nav.in_deck && nav.active_deck && strcmp(nav.active_deck->slug, "basics") == 0 && nav.page_index == 0);
    assert(guide_nav_apply(&nav, GUIDE_INPUT_ENTER) && nav.page_index == 1);
    assert(guide_nav_apply(&nav, GUIDE_INPUT_BACK));
    assert(nav.should_exit && nav.mark_done);

    /* Manual directory flow: root -> apps -> emulator dir -> adv deck -> back preserves sel */
    guide_nav_init(&nav, false, NULL, false);
    assert(!nav.in_deck && nav.depth == 0);
    assert(guide_nav_apply(&nav, GUIDE_INPUT_NEXT) && guide_nav_current_sel(&nav) == 1);
    assert(guide_nav_apply(&nav, GUIDE_INPUT_NEXT) && guide_nav_current_sel(&nav) == 2);
    assert(guide_nav_apply(&nav, GUIDE_INPUT_ENTER) && nav.depth == 1 && !nav.in_deck);
    for (int i = 0; i < 5; ++i)
        assert(guide_nav_apply(&nav, GUIDE_INPUT_NEXT));
    assert(guide_nav_current_sel(&nav) == 5);
    assert(guide_nav_apply(&nav, GUIDE_INPUT_ENTER) && nav.depth == 2 && !nav.in_deck);
    assert(strcmp(guide_nav_current_dir(&nav)->slug, "emulator") == 0);
    assert(guide_nav_apply(&nav, GUIDE_INPUT_NEXT) && guide_nav_current_sel(&nav) == 1);
    assert(guide_nav_apply(&nav, GUIDE_INPUT_ENTER) && nav.in_deck);
    assert(strcmp(nav.active_deck->slug, "emulator:adv") == 0);
    assert(guide_nav_apply(&nav, GUIDE_INPUT_BACK) && !nav.in_deck && nav.depth == 2);
    assert(guide_nav_current_sel(&nav) == 1);
    assert(guide_nav_apply(&nav, GUIDE_INPUT_BACK) && !nav.in_deck && nav.depth == 1);
    assert(guide_nav_current_sel(&nav) == 5);

    /* Return mode (--topic image_viewer --return): enters image_viewer dir, BACK from intro returns to dir, BACK again exits */
    guide_nav_init(&nav, false, "image_viewer", true);
    assert(!nav.in_deck && nav.depth == 2 && nav.entry_depth == 2);
    assert(guide_nav_apply(&nav, GUIDE_INPUT_ENTER) && nav.in_deck);
    assert(guide_nav_apply(&nav, GUIDE_INPUT_BACK) && !nav.in_deck && !nav.should_exit);
    assert(guide_nav_apply(&nav, GUIDE_INPUT_BACK) && nav.should_exit && !nav.mark_done);

    /* Direct adv jump (--topic sonix_music:adv --return) */
    guide_nav_init(&nav, false, "sonix_music:adv", true);
    assert(nav.in_deck && strcmp(nav.active_deck->slug, "sonix_music:adv") == 0);
    assert(guide_nav_apply(&nav, GUIDE_INPUT_BACK) && nav.should_exit && !nav.mark_done);
}

int main(void)
{
    test_memory_reg_parse();
    test_meminfo_round();
    test_cma_parse();
    test_ve_verdict();
    test_boot_source();
    test_storage_parse();
    test_guide_catalog();
    printf("quick_start logic tests passed\n");
    return 0;
}

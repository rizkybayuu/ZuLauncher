#define _POSIX_C_SOURCE 200809L
#include "zl_extras.h"
#include "zl_archive.h"
#include "zl_featured.h"
#include "zl_fs.h"
#include "zl_migrator.h"
#include "zl_mod_installer.h"
#include "zl_repo_auth.h"
#include "zl_res_merge.h"
#include "zl_stage_win.h"
#include "zl_updater.h"
#include "zl_validator.h"
#include "zl_version.h"
#include "zl_zc_installer.h"
#include "zl_zip.h"
#include "zc_vfs.h"

#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <zlib.h>

static void log_cb(const char *msg, void *ctx) {
    (void)ctx;
    printf("  [LOG] %s\n", msg);
}

/* Minimal valid PE32 stub generator for synthetic tests */
static bool write_synthetic_exe(const char *path, bool patched) {
    uint8_t buf[4096];
    memset(buf, 0, sizeof(buf));
    /* Stretch to >= 220KB so validator treats it as game-sized executable */
    size_t sz = 240u * 1024u;
    uint8_t *big = (uint8_t *)calloc(1, sz);
    assert(big != NULL);
    memcpy(big, buf, sizeof(buf));
    big[0] = 'M'; big[1] = 'Z';
    big[0x3C] = 0x80;
    uint32_t pe = 0x80;
    memcpy(big + pe, "PE\0\0", 4);
    big[pe + 4] = 0x4C; big[pe + 5] = 0x01; /* i386 */
    big[pe + 6] = patched ? 2 : 1;         /* NumberOfSections */
    big[pe + 20] = 0xE0;                   /* SizeOfOptionalHeader */
    big[pe + 24] = 0x0B; big[pe + 25] = 0x01; /* PE32 */
    big[pe + 26] = 7;                      /* LinkerMajor 7 */
    size_t sec = pe + 24 + 0xE0;
    memcpy(big + sec, ".text\0\0\0", 8);
    if (patched) memcpy(big + sec + 40, ".zdata\0\0", 8);
    bool ok = zl_write_bytes(path, big, sz);
    free(big);
    return ok;
}

static bool write_synthetic_zip(const char *zip_path, const char *const *names, const char *const *bodies, int n) {
    uint8_t *out = (uint8_t *)malloc(256u * 1024u);
    assert(out != NULL);
    size_t pos = 0;

    uint32_t *lfh_offs = (uint32_t *)calloc((size_t)n, sizeof(uint32_t));
    uint32_t *crcs = (uint32_t *)calloc((size_t)n, sizeof(uint32_t));
    uint32_t *sizes = (uint32_t *)calloc((size_t)n, sizeof(uint32_t));

    for (int i = 0; i < n; ++i) {
        lfh_offs[i] = (uint32_t)pos;
        uint16_t nl = (uint16_t)strlen(names[i]);
        uint32_t sz = (uint32_t)strlen(bodies[i]);
        uint32_t crc = sz ? (uint32_t)crc32(0L, (const Bytef *)bodies[i], sz) : 0;
        crcs[i] = crc;
        sizes[i] = sz;

        uint8_t *p = out + pos;
        memset(p, 0, 30);
        p[0] = 0x50; p[1] = 0x4B; p[2] = 0x03; p[3] = 0x04;
        p[4] = 20; p[5] = 0;
        p[14] = (uint8_t)(crc); p[15] = (uint8_t)(crc >> 8); p[16] = (uint8_t)(crc >> 16); p[17] = (uint8_t)(crc >> 24);
        p[18] = (uint8_t)(sz); p[19] = (uint8_t)(sz >> 8); p[20] = (uint8_t)(sz >> 16); p[21] = (uint8_t)(sz >> 24);
        p[22] = (uint8_t)(sz); p[23] = (uint8_t)(sz >> 8); p[24] = (uint8_t)(sz >> 16); p[25] = (uint8_t)(sz >> 24);
        p[26] = (uint8_t)(nl); p[27] = (uint8_t)(nl >> 8);
        memcpy(p + 30, names[i], nl);
        memcpy(p + 30 + nl, bodies[i], sz);
        pos += 30u + nl + sz;
    }

    uint32_t cd_off = (uint32_t)pos;
    for (int i = 0; i < n; ++i) {
        uint16_t nl = (uint16_t)strlen(names[i]);
        uint32_t crc = crcs[i], sz = sizes[i], lo = lfh_offs[i];
        uint8_t *p = out + pos;
        memset(p, 0, 46);
        p[0] = 0x50; p[1] = 0x4B; p[2] = 0x01; p[3] = 0x02;
        p[4] = 20; p[6] = 20;
        p[16] = (uint8_t)(crc); p[17] = (uint8_t)(crc >> 8); p[18] = (uint8_t)(crc >> 16); p[19] = (uint8_t)(crc >> 24);
        p[20] = (uint8_t)(sz); p[21] = (uint8_t)(sz >> 8); p[22] = (uint8_t)(sz >> 16); p[23] = (uint8_t)(sz >> 24);
        p[24] = (uint8_t)(sz); p[25] = (uint8_t)(sz >> 8); p[26] = (uint8_t)(sz >> 16); p[27] = (uint8_t)(sz >> 24);
        p[28] = (uint8_t)(nl); p[29] = (uint8_t)(nl >> 8);
        p[42] = (uint8_t)(lo); p[43] = (uint8_t)(lo >> 8); p[44] = (uint8_t)(lo >> 16); p[45] = (uint8_t)(lo >> 24);
        memcpy(p + 46, names[i], nl);
        pos += 46u + nl;
    }
    uint32_t cd_sz = (uint32_t)pos - cd_off;
    uint8_t *e = out + pos;
    memset(e, 0, 22);
    e[0] = 0x50; e[1] = 0x4B; e[2] = 0x05; e[3] = 0x06;
    e[8] = (uint8_t)n; e[10] = (uint8_t)n;
    e[12] = (uint8_t)(cd_sz); e[13] = (uint8_t)(cd_sz >> 8); e[14] = (uint8_t)(cd_sz >> 16); e[15] = (uint8_t)(cd_sz >> 24);
    e[16] = (uint8_t)(cd_off); e[17] = (uint8_t)(cd_off >> 8); e[18] = (uint8_t)(cd_off >> 16); e[19] = (uint8_t)(cd_off >> 24);
    pos += 22;

    bool ok = zl_write_bytes(zip_path, out, pos);
    free(lfh_offs); free(crcs); free(sizes); free(out);
    return ok;
}

static void create_minimal_vanilla_copy(const char *dst) {
    zl_rm_tree(dst);
    zl_mkdir_p(dst);
    char p[ZL_PATH_MAX];
    zl_path_join(p, sizeof(p), dst, "Zuma.exe");
    assert(write_synthetic_exe(p, false));
    static const char *const kFiles[] = {
        "bass.dll",
        "zumares.dll",
        "levels/levels.xml",
        "properties/resources.xml",
        "music/zuma.mo3",
        "fonts/Arial12Bold.txt",
        "fonts/Cancun12.txt",
        "fonts/NativeAlien48.txt",
        "images/baBallRed.gif",
        "images/baBallBlue.gif",
        "images/baBallGreen.gif",
        "images/baBallYellow.gif",
        "images/_ballalpha.gif",
        "images/mmscreen.jpg",
        "images/loadingscreen.jpg",
        "images/Menubar.jpg",
        "levels/spiral/spiral.dat",
        "levels/claw/claw.dat",
        "levels/riverbed/riverbed.dat",
        "levels/space/space.dat"
    };
    for (size_t i = 0; i < sizeof(kFiles) / sizeof(kFiles[0]); ++i) {
        zl_path_join(p, sizeof(p), dst, kFiles[i]);
        assert(zl_write_bytes(p, "VANILLA", 7));
    }
}

int main(void) {
    const char *root_tmp = "/tmp/zl_core_suite";
    zl_rm_tree(root_tmp);
    assert(zl_mkdir_p(root_tmp));

    /* 1. Test real retail folders if present on disk */
    const char *real_van = "/run/media/rizkybayuu_/IntDATA/Files/Project/Reverse Engineer/Zuma Deluxe - Vanilla";
    if (zl_dir_exists(real_van)) {
        ZlValidationReport r;
        zl_validate_zuma_dir(real_van, &r);
        printf("[TEST 1a] Real Vanilla state=%s edition=%s missing=%d\n",
               zl_state_label(r.state), r.edition_name, r.missing_count);
        assert(r.state == ZL_STATE_VANILLA);
        assert(r.edition == ZL_EDITION_GAMEHOUSE);
    }

    const char *real_ra = "/run/media/rizkybayuu_/IntDATA/Files/Project/Reverse Engineer/Zuma Deluxe - Aizad";
    if (zl_dir_exists(real_ra)) {
        ZlValidationReport r;
        zl_validate_zuma_dir(real_ra, &r);
        printf("[TEST 1b] RealArcade state=%s edition=%s missing=%d exe=%s\n",
               zl_state_label(r.state), r.edition_name, r.missing_count, r.exe_name);
        assert(r.edition == ZL_EDITION_REALARCADE);
        assert(r.has_exe);
    }

    const char *real_exp = "/run/media/rizkybayuu_/IntDATA/Files/Project/Reverse Engineer/Zuma Deluxe - Experiment";
    if (zl_dir_exists(real_exp)) {
        ZlValidationReport r;
        zl_validate_zuma_dir(real_exp, &r);
        printf("[TEST 1c] Real Experiment state=%s missing=%d\n",
               zl_state_label(r.state), r.missing_count);
        assert(r.state == ZL_STATE_PATCHED_FULL);
    }

    /* 2. Synthetic Vanilla + Missing Assets + Nearby Parent/Child Probe */
    char van_dir[ZL_PATH_MAX], child_dir[ZL_PATH_MAX];
    zl_path_join(van_dir, sizeof(van_dir), root_tmp, "zuma_box/ZumaGame");
    zl_path_join(child_dir, sizeof(child_dir), van_dir, "images");
    create_minimal_vanilla_copy(van_dir);

    ZlValidationReport vr;
    zl_validate_zuma_dir(van_dir, &vr);
    assert(vr.state == ZL_STATE_VANILLA);

    /* Probe parent folder -> should find child ZumaGame */
    char box_dir[ZL_PATH_MAX];
    zl_path_dirname(van_dir, box_dir, sizeof(box_dir));
    ZlNearbyCandidate cands[ZL_MAX_NEARBY_CANDS];
    int nc = zl_probe_nearby_zuma_dirs(box_dir, cands, ZL_MAX_NEARBY_CANDS);
    printf("[TEST 2a] Child nearby probe count=%d\n", nc);
    assert(nc == 1 && !cands[0].is_parent);

    /* Probe child folder (images/) -> should find parent ZumaGame */
    nc = zl_probe_nearby_zuma_dirs(child_dir, cands, ZL_MAX_NEARBY_CANDS);
    printf("[TEST 2b] Parent nearby probe count=%d is_parent=%d\n", nc, cands[0].is_parent);
    assert(nc == 1 && cands[0].is_parent);

    /* Delete one asset -> must detect MISSING_ASSETS and identify the file */
    char del_p[ZL_PATH_MAX];
    zl_path_join(del_p, sizeof(del_p), van_dir, "music/zuma.mo3");
    assert(zl_remove_file(del_p));
    zl_validate_zuma_dir(van_dir, &vr);
    printf("[TEST 2c] Missing asset state=%s count=%d first=%s\n",
           zl_state_label(vr.state), vr.missing_count, vr.missing_files[0]);
    assert(vr.state == ZL_STATE_MISSING_ASSETS && vr.missing_count == 1);
    assert(strcmp(vr.missing_files[0], "music/zuma.mo3") == 0);
    assert(zl_write_bytes(del_p, "VANILLA", 7));

    /* 3. Patch-Only Migration Test (Extra colors stay in extras/patch/ZuCompleluxe/, NOT mods/) */
    char po_dir[ZL_PATH_MAX];
    zl_path_join(po_dir, sizeof(po_dir), root_tmp, "patch_only_game");
    create_minimal_vanilla_copy(po_dir);
    zl_path_join(del_p, sizeof(del_p), po_dir, "bak/Zuma.exe");
    char root_exe[ZL_PATH_MAX];
    zl_path_join(root_exe, sizeof(root_exe), po_dir, "Zuma.exe");
    assert(zl_copy_file(root_exe, del_p));
    assert(write_synthetic_exe(root_exe, true));
    zl_path_join(del_p, sizeof(del_p), po_dir, "modules/zumadllchecker.dll");
    assert(zl_write_bytes(del_p, "DLL", 3));
    zl_path_join(del_p, sizeof(del_p), po_dir, "images/baBallOrange.gif");
    assert(zl_write_bytes(del_p, "ORANGE", 6));
    zl_path_join(del_p, sizeof(del_p), po_dir, "images/baDotz_extra.gif");
    assert(zl_write_bytes(del_p, "DOTZ", 4));
    zl_path_join(del_p, sizeof(del_p), po_dir, "properties/zucomplexconf.ini");
    assert(zl_write_bytes(del_p, "[Cfg]\n", 6));

    assert(zl_migrate_root_to_extras(po_dir, "ZuCompleluxe", "Zuma Compleluxe", log_cb, NULL));
    zl_validate_zuma_dir(po_dir, &vr);
    assert(vr.state == ZL_STATE_VANILLA);
    ZlExtrasCatalog cat;
    zl_extras_scan(po_dir, &cat);
    printf("[TEST 3] Patch-Only migrated (pure-engine contract): mods=%d patches=%d\n", cat.mod_count, cat.patch_count);
    assert(cat.mod_count == 0 && cat.patch_count == 1);
    zl_path_join(del_p, sizeof(del_p), po_dir, "extras/patch/ZuCompleluxe/modules/zumadllchecker.dll");
    assert(zl_file_exists(del_p));
    zl_path_join(del_p, sizeof(del_p), po_dir, "extras/patch/ZuCompleluxe/images/baBallOrange.gif");
    assert(!zl_file_exists(del_p));
    zl_path_join(del_p, sizeof(del_p), po_dir, "images/baBallOrange.gif");
    assert(!zl_file_exists(del_p));

    /* 4. Real Experiment Copy Full-Game Migration Test */
    if (zl_dir_exists(real_exp)) {
        char fg_dir[ZL_PATH_MAX];
        zl_path_join(fg_dir, sizeof(fg_dir), root_tmp, "exp_full_copy");
        assert(zl_copy_tree(real_exp, fg_dir, false));
        assert(zl_migrate_root_to_extras(fg_dir, "ZuCompleluxe", "Zuma Compleluxe", log_cb, NULL));
        zl_validate_zuma_dir(fg_dir, &vr);
        assert(vr.state == ZL_STATE_VANILLA);
        zl_extras_scan(fg_dir, &cat);
        printf("[TEST 4] Real Full-Game migrated: mods=%d (%s, %d files) patches=%d (%s, %d files)\n",
               cat.mod_count, cat.mods[0].name, cat.mods[0].file_count,
               cat.patch_count, cat.patches[0].name, cat.patches[0].file_count);
        assert(cat.mod_count == 1 && cat.patch_count == 1);
        assert(cat.mods[0].file_count > 10 && cat.patches[0].file_count > 20);
        zl_path_join(del_p, sizeof(del_p), fg_dir, "bak");
        assert(!zl_dir_exists(del_p));
        zl_path_join(del_p, sizeof(del_p), fg_dir, "modules");
        assert(!zl_dir_exists(del_p));
        zl_path_join(del_p, sizeof(del_p), fg_dir, "levels/dummy");
        assert(!zl_dir_exists(del_p));
        zl_path_join(del_p, sizeof(del_p), fg_dir, "levels/tzompantli");
        assert(!zl_dir_exists(del_p));
        zl_path_join(del_p, sizeof(del_p), fg_dir, "levels/cached_thumbnails");
        assert(!zl_dir_exists(del_p));
        zl_path_join(del_p, sizeof(del_p), fg_dir, "levels/blackswirley/overlay.png");
        assert(!zl_file_exists(del_p));
        zl_path_join(del_p, sizeof(del_p), fg_dir, "levels/blackswirley/overlay.webp");
        assert(!zl_file_exists(del_p));
        zl_path_join(del_p, sizeof(del_p), fg_dir, "levels/riverbed/_quake1.gif");
        assert(!zl_file_exists(del_p));
        zl_path_join(del_p, sizeof(del_p), fg_dir, "levels/coaster/_tunnel1.jpg");
        assert(!zl_file_exists(del_p));
        zl_path_join(del_p, sizeof(del_p), fg_dir, "levels/perm_thumbnails/tzompantli.jpg");
        assert(!zl_file_exists(del_p));

        /* Check NO case-duplicate Blackswirley / blackswirley directories remain */
        char bw_up[ZL_PATH_MAX], bw_lo[ZL_PATH_MAX];
        zl_path_join(bw_up, sizeof(bw_up), fg_dir, "levels/Blackswirley");
        zl_path_join(bw_lo, sizeof(bw_lo), fg_dir, "levels/blackswirley");
        assert(!(zl_dir_exists(bw_up) && zl_dir_exists(bw_lo)));

        /* Verify Vanilla levels.xml matches clean retail Vanilla byte-for-byte */
        if (zl_dir_exists(real_van)) {
            char fg_xml[ZL_PATH_MAX], van_xml[ZL_PATH_MAX];
            zl_path_join(fg_xml, sizeof(fg_xml), fg_dir, "levels/levels.xml");
            zl_path_join(van_xml, sizeof(van_xml), real_van, "levels/levels.xml");
            assert(zl_files_equal(fg_xml, van_xml));
        }

        /* Verify Compleluxe assets & DLL Checker live inside extras/ */
        zl_path_join(del_p, sizeof(del_p), fg_dir, "extras/mods/Zuma Compleluxe/levels/tzompantli/tzompantli-1.dat");
        assert(zl_file_exists(del_p));
        zl_path_join(del_p, sizeof(del_p), fg_dir, "extras/patch/ZuCompleluxe/modules/zumadllchecker.dll");
        assert(zl_file_exists(del_p));
    }

    /* 4b. Residual Contamination Cleanup Test (no bak/, Vanilla EXE, leftover Compleluxe levels & case duplicates) */
    char res_dir[ZL_PATH_MAX];
    zl_path_join(res_dir, sizeof(res_dir), root_tmp, "residual_ra");
    create_minimal_vanilla_copy(res_dir);
    zl_path_join(del_p, sizeof(del_p), res_dir, "levels/tzompantli/tzompantli-1.dat");
    assert(zl_write_bytes(del_p, "TZ", 2));
    zl_path_join(del_p, sizeof(del_p), res_dir, "levels/blackswirley/overlay.webp");
    assert(zl_write_bytes(del_p, "WEBP", 4));
    zl_path_join(del_p, sizeof(del_p), res_dir, "levels/Blackswirley/BlackSwirley.jpg");
    assert(zl_write_bytes(del_p, "SMALL", 5));
    zl_path_join(del_p, sizeof(del_p), res_dir, "levels/riverbed/Riverbed.jpg");
    assert(zl_write_bytes(del_p, "VAN", 3));
    zl_path_join(del_p, sizeof(del_p), res_dir, "levels/riverbed/riverbed.jpg");
    assert(zl_write_bytes(del_p, "COMPLELUXE_BIGGER", 17));
    zl_validate_zuma_dir(res_dir, &vr);
    assert(vr.state == ZL_STATE_RESIDUAL_DIRTY);
    assert(zl_migrate_root_to_extras(res_dir, "ZuCompleluxe", "Zuma Compleluxe", log_cb, NULL));
    zl_validate_zuma_dir(res_dir, &vr);
    assert(vr.state == ZL_STATE_VANILLA);
    zl_path_join(del_p, sizeof(del_p), res_dir, "levels/tzompantli");
    assert(!zl_dir_exists(del_p));
    zl_path_join(del_p, sizeof(del_p), res_dir, "levels/blackswirley");
    assert(!zl_dir_exists(del_p));
    zl_path_join(del_p, sizeof(del_p), res_dir, "levels/riverbed/riverbed.jpg");
    assert(!zl_file_exists(del_p));
    zl_path_join(del_p, sizeof(del_p), res_dir, "levels/riverbed/Riverbed.jpg");
    assert(zl_file_exists(del_p));
    printf("[TEST 4b] Residual half-migrated cleanup & POSIX case dedup passed.\n");

    /* 5. Custom Mod ZIP & Folder Installation (including 1-level child confirm + ZIP-slip rejection) */
    char zip_nested[ZL_PATH_MAX], zip_evil[ZL_PATH_MAX];
    zl_path_join(zip_nested, sizeof(zip_nested), root_tmp, "ZumaGlitchedRemake.zip");
    zl_path_join(zip_evil, sizeof(zip_evil), root_tmp, "EvilMod.zip");

    const char *n1[] = { "Zuma Glitched Remake/levels/levels.xml", "Zuma Glitched Remake/images/mmscreen.jpg" };
    const char *b1[] = { "<Levels/>", "GLITCH_IMG" };
    assert(write_synthetic_zip(zip_nested, n1, b1, 2));

    ZlModProbeResult mp;
    assert(zl_probe_mod_source(zip_nested, &mp));
    printf("[TEST 5a] Nested ZIP outcome=%d cands=%d prefix=%s\n",
           (int)mp.outcome, mp.cand_count, mp.cands[0].resolved_path);
    assert(mp.outcome == ZL_PROBE_NEEDS_CONFIRM && mp.cand_count == 1);
    assert(zl_install_mod_candidate(po_dir, &mp, &mp.cands[0], ZL_PKG_MOD, "Zuma Glitched Remake", log_cb, NULL));
    zl_extras_scan(po_dir, &cat);
    assert(cat.mod_count == 1 && strcmp(cat.mods[0].name, "Zuma Glitched Remake") == 0);

    const char *n2[] = { "../../etc/passwd" };
    const char *b2[] = { "x" };
    assert(write_synthetic_zip(zip_evil, n2, b2, 1));
    assert(!zl_probe_mod_source(zip_evil, &mp));
    printf("[TEST 5b] ZIP-slip properly rejected.\n");

    /* 5c. Synthetic TAR.GZ Mod Archive Test (builtin pure-C gzip + tar extractor) */
    char tgz_src[ZL_PATH_MAX], tgz_arc[ZL_PATH_MAX];
    zl_path_join(tgz_src, sizeof(tgz_src), root_tmp, "tar_src/MyTarMod/levels");
    zl_mkdir_p(tgz_src);
    char tgz_xml[ZL_PATH_MAX];
    zl_path_join(tgz_xml, sizeof(tgz_xml), tgz_src, "levels.xml");
    assert(zl_write_bytes(tgz_xml, "<TarLevels/>", 12));
    zl_path_join(tgz_arc, sizeof(tgz_arc), root_tmp, "MyTarMod.tar.gz");
    char cmd[ZL_PATH_MAX * 2];
    snprintf(cmd, sizeof(cmd), "tar -czf \"%s\" -C \"%s/tar_src\" MyTarMod", tgz_arc, root_tmp);
    assert(system(cmd) == 0);
    assert(zl_probe_mod_source(tgz_arc, &mp));
    assert(mp.outcome == ZL_PROBE_NEEDS_CONFIRM && mp.cand_count == 1);
    assert(zl_install_mod_candidate(po_dir, &mp, &mp.cands[0], ZL_PKG_MOD, "MyTarMod", log_cb, NULL));
    zl_probe_cleanup(&mp);
    assert(mp.temp_extract_dir[0] == '\0');
    zl_extras_scan(po_dir, &cat);
    assert(cat.mod_count == 2);
    printf("[TEST 5c] TAR.GZ built-in extractor & cleanup passed.\n");

    /* 6. Staging Overlay Priority (Mod > Patch > Vanilla), Pure-Engine Prune & Userdata Isolation */
    zl_path_join(del_p, sizeof(del_p), po_dir, "extras/patch/ZuCompleluxe/images/mmscreen.jpg");
    assert(zl_write_bytes(del_p, "PATCH_IMG", 9));
    ZlConfig cfg;
    zl_config_defaults(&cfg);
    snprintf(cfg.selected_mod, sizeof(cfg.selected_mod), "Zuma Glitched Remake");
    snprintf(cfg.selected_patch, sizeof(cfg.selected_patch), "ZuCompleluxe");
    zl_validate_zuma_dir(po_dir, &vr);

    ZlLaunchPlan plan;
    assert(zl_prepare_launch_plan(po_dir, &vr, &cfg, &plan, log_cb, NULL));
    /* Staging automatically prunes forbidden images/ from extras/patch/ZuCompleluxe/ */
    zl_path_join(del_p, sizeof(del_p), po_dir, "extras/patch/ZuCompleluxe/images");
    assert(!zl_dir_exists(del_p));
    zl_path_join(del_p, sizeof(del_p), plan.runtime_dir, "images/mmscreen.jpg");
    uint8_t *rd = NULL; size_t rsz = 0;
    assert(zl_read_file_alloc(del_p, &rd, &rsz, 1024));
    assert(rsz == 10 && memcmp(rd, "GLITCH_IMG", 10) == 0);
    free(rd);
    /* Write a simulated save in runtime userdata -> must sync to extras/userdata/ */
    zl_path_join(del_p, sizeof(del_p), plan.runtime_dir, "userdata/users.dat");
    assert(zl_write_bytes(del_p, "SAVE1", 5));
    zl_finish_launch_plan(&plan, log_cb, NULL);
    assert(!zl_dir_exists(plan.runtime_dir));
    zl_path_join(del_p, sizeof(del_p), plan.userdata_dir, "users.dat");
    assert(zl_file_exists(del_p));
    printf("[TEST 6] Overlay priority & userdata isolation passed.\n");

    /* 7. GitHub Nested JSON Matcher (Rule 9.A.2) */
    const char *gh_json =
        "{\"tag_name\":\"v0.8.1\",\"assets\":["
        "{\"uploader\":{\"login\":\"bot\",\"id\":1},\"browser_download_url\":\"https://example.com/ZuCompleluxe-lite-v0.8.1-windows-x86-32bit.zip\"},"
        "{\"uploader\":{\"login\":\"bot\",\"id\":2},\"browser_download_url\":\"https://example.com/ZuCompleluxe-v0.8.1-windows-x86-32bit.zip.asc\"},"
        "{\"uploader\":{\"login\":\"bot\",\"id\":3},\"browser_download_url\":\"https://example.com/ZuCompleluxe-v0.8.1-windows-x86-32bit.zip\"}"
        "]}";
    char picked[512], tag[32];
    assert(zl_pick_release_asset_url(gh_json, false, true, picked, sizeof(picked), tag, sizeof(tag)));
    assert(strcmp(picked, "https://example.com/ZuCompleluxe-lite-v0.8.1-windows-x86-32bit.zip") == 0 ||
           strcmp(picked, "https://example.com/ZuCompleluxe-v0.8.1-windows-x86-32bit.zip") == 0);
    assert(strcmp(picked, "https://example.com/ZuCompleluxe-v0.8.1-windows-x86-32bit.zip") == 0);
    assert(strcmp(tag, "v0.8.1") == 0);
    printf("[TEST 7] Smart Release Asset Matcher passed.\n");

    /* 8. zl_path_join aliasing, empty extras dir skip, Compleluxe XML detection, real APK/EXE unpack */
    char alias_buf[ZL_PATH_MAX] = "/tmp/base/mods";
    zl_path_join(alias_buf, sizeof(alias_buf), alias_buf, "levels");
    zl_path_join(alias_buf, sizeof(alias_buf), alias_buf, "blackswirley");
    assert(strcmp(alias_buf, "/tmp/base/mods/levels/blackswirley") == 0);

    char empty_patch[ZL_PATH_MAX];
    zl_path_join(empty_patch, sizeof(empty_patch), res_dir, "extras/patch/PhantomEmpty");
    assert(zl_mkdir_p(empty_patch));
    zl_extras_scan(res_dir, &cat);
    for (int i = 0; i < cat.patch_count; ++i) {
        assert(strcmp(cat.patches[i].name, "PhantomEmpty") != 0);
    }

    char stray_bs[ZL_PATH_MAX];
    zl_path_join(stray_bs, sizeof(stray_bs), res_dir, "blackswirley/blackswirley.dat");
    assert(zl_write_bytes(stray_bs, "x", 1));
    zl_validate_zuma_dir(res_dir, &vr);
    assert(vr.state == ZL_STATE_RESIDUAL_DIRTY);
    assert(zl_migrate_root_to_extras(res_dir, "ZuCompleluxe", "Zuma Compleluxe", log_cb, NULL));
    zl_path_join(stray_bs, sizeof(stray_bs), res_dir, "blackswirley");
    assert(!zl_dir_exists(stray_bs));
    zl_validate_zuma_dir(res_dir, &vr);
    assert(vr.state == ZL_STATE_VANILLA);

    /* Safe residual preservation: AppImage/APK port files, zumatest.log, crash.txt, random user notes */
    const char *keep_files[] = {
        "Zuma Deluxe.AppImage", ".zc_linux_appimage", "zuma_icon.png",
        "crash.txt", "zumatest.log", "my_notes.txt"
    };
    for (size_t i = 0; i < sizeof(keep_files) / sizeof(keep_files[0]); i++) {
        char kp[ZL_PATH_MAX];
        zl_path_join(kp, sizeof(kp), res_dir, keep_files[i]);
        assert(zl_write_bytes(kp, "keep", 4));
    }
    zl_validate_zuma_dir(res_dir, &vr);
    assert(vr.state == ZL_STATE_VANILLA);
    assert(vr.has_zumatest_log == true);
    /* Already Vanilla Ready: migrator refuses as no-op and preserves all 6 safe/port/user files */
    assert(!zl_migrate_root_to_extras(res_dir, "ZuCompleluxe", "Zuma Compleluxe", log_cb, NULL));
    for (size_t i = 0; i < sizeof(keep_files) / sizeof(keep_files[0]); i++) {
        char kp[ZL_PATH_MAX];
        zl_path_join(kp, sizeof(kp), res_dir, keep_files[i]);
        assert(zl_file_exists(kp));
    }
    /* When real stray blackswirley/ IS present too, cleanup removes blackswirley/ but still keeps all 6 files */
    zl_path_join(stray_bs, sizeof(stray_bs), res_dir, "blackswirley/blackswirley.dat");
    assert(zl_write_bytes(stray_bs, "x", 1));
    assert(zl_migrate_root_to_extras(res_dir, "ZuCompleluxe", "Zuma Compleluxe", log_cb, NULL));
    {
        char bs_dir[ZL_PATH_MAX];
        zl_path_join(bs_dir, sizeof(bs_dir), res_dir, "blackswirley");
        assert(!zl_dir_exists(bs_dir));
    }
    for (size_t i = 0; i < sizeof(keep_files) / sizeof(keep_files[0]); i++) {
        char kp[ZL_PATH_MAX];
        zl_path_join(kp, sizeof(kp), res_dir, keep_files[i]);
        assert(zl_file_exists(kp));
    }
    zl_validate_zuma_dir(res_dir, &vr);
    assert(vr.state == ZL_STATE_VANILLA);
    assert(vr.has_zumatest_log == true);

    /* Staging with use_zumatest_log == false suppresses runtime_dir/zumatest.log while preserving root */
    {
        ZlConfig cfg_zt;
        zl_config_defaults(&cfg_zt);
        cfg_zt.use_zumatest_log = false;
        ZlLaunchPlan plan_zt;
        assert(zl_prepare_launch_plan(res_dir, &vr, &cfg_zt, &plan_zt, log_cb, NULL));
        char rt_zt[ZL_PATH_MAX], root_zt[ZL_PATH_MAX];
        zl_path_join(rt_zt, sizeof(rt_zt), plan_zt.runtime_dir, "zumatest.log");
        zl_path_join(root_zt, sizeof(root_zt), res_dir, "zumatest.log");
        assert(!zl_file_exists(rt_zt));
        assert(zl_file_exists(root_zt));
    }

    /* Semver comparison */
    assert(zl_compare_semver("v0.8.1", "v0.8.0.2") > 0);
    assert(zl_compare_semver("0.8.2", "v0.8.1") > 0);
    assert(zl_compare_semver("v0.1", "v0.1.0") == 0);
    assert(zl_compare_semver("v0.7.4", "v0.8") < 0);

    /* Repo auth save / load / disconnect */
    {
        char auth_dir[ZL_PATH_MAX];
        zl_path_join(auth_dir, sizeof(auth_dir), root_tmp, "auth_conf");
        ZlRepoAuth auth;
        zl_repo_auth_init(&auth, auth_dir);
        assert(!auth.gh_connected && !auth.gl_connected);
        snprintf(auth.gh_token, sizeof(auth.gh_token), "ghp_test123456");
        snprintf(auth.gh_user, sizeof(auth.gh_user), "tester");
        auth.gh_connected = true;
        snprintf(auth.gl_token, sizeof(auth.gl_token), "glpat_abcdef");
        snprintf(auth.gl_user, sizeof(auth.gl_user), "gl_tester");
        auth.gl_connected = true;
        assert(zl_repo_auth_save(&auth));

        ZlRepoAuth auth2;
        zl_repo_auth_init(&auth2, auth_dir);
        assert(auth2.gh_connected && strcmp(auth2.gh_token, "ghp_test123456") == 0);
        assert(auth2.gl_connected && strcmp(auth2.gl_token, "glpat_abcdef") == 0);
        zl_repo_auth_disconnect(&auth2, ZL_PROV_GITHUB);
        assert(!auth2.gh_connected && auth2.gl_connected);
    }

    /* Nested uploader object + api_asset_url JSON release parser */
    {
        const char *gh_json =
            "{"
            "  \"tag_name\": \"v0.8.1\","
            "  \"html_url\": \"https://github.com/rizkybayuu/ZuCompleluxe/releases/tag/v0.8.1\","
            "  \"assets\": ["
            "    {"
            "      \"id\": 999,"
            "      \"url\": \"https://api.github.com/repos/rizkybayuu/ZuCompleluxe/releases/assets/999\","
            "      \"name\": \"ZuCompleluxe-lite-v0.8.1-linux-x86_64-64bit.tar.gz\","
            "      \"uploader\": { \"login\": \"rizkybayuu\", \"id\": 1 },"
            "      \"browser_download_url\": \"https://github.com/rizkybayuu/ZuCompleluxe/releases/download/v0.8.1/ZuCompleluxe-lite-v0.8.1-linux-x86_64-64bit.tar.gz\""
            "    },"
            "    {"
            "      \"id\": 1001,"
            "      \"url\": \"https://api.github.com/repos/rizkybayuu/ZuCompleluxe/releases/assets/1001\","
            "      \"name\": \"ZuCompleluxe-lite-v0.8.1-windows-x86-32bit.zip\","
            "      \"uploader\": { \"login\": \"rizkybayuu\", \"id\": 1 },"
            "      \"browser_download_url\": \"https://github.com/rizkybayuu/ZuCompleluxe/releases/download/v0.8.1/ZuCompleluxe-lite-v0.8.1-windows-x86-32bit.zip\""
            "    }"
            "  ]"
            "}";
        ZlReleaseInfo ri;
        assert(zl_parse_release_json(gh_json, ZL_PROV_GITHUB, ZL_APP_ZUCOMPLELUXE, true,
                                     ZL_TARGET_OS_WINDOWS, true, &ri));
        assert(strcmp(ri.tag, "v0.8.1") == 0);
        assert(strstr(ri.asset_name, "windows-x86-32bit.zip") != NULL);
        assert(strstr(ri.api_asset_url, "/releases/assets/1001") != NULL);
        assert(strstr(ri.browser_url, "ZuCompleluxe-lite-v0.8.1-windows-x86-32bit.zip") != NULL);
    }

    /* .zl_zc_meta.ini write/read */
    {
        assert(zl_zc_write_installed_meta(res_dir, "ZuCompleluxe", true, "v0.8.1", true,
                                          1200, 675, true, "GitHub"));
        bool present = false, is_lite = false, full_game = false, off_sp = false;
        char tag[64] = {0};
        int w = 0, h = 0;
        assert(zl_zc_read_installed_meta(res_dir, &present, &is_lite, tag, sizeof(tag),
                                         &full_game, &w, &h, &off_sp));
        assert(present && is_lite && full_game && off_sp);
        assert(strcmp(tag, "v0.8.1") == 0 && w == 1200 && h == 675);
    }

    const char *real_exe_zip = "/run/media/rizkybayuu_/RizkybySSD/RizkybyDATA/Games/Zuma Compleluxe/ZuCompleluxe/ZuCompleluxe-v0.8.1-windows.zip";
    if (zl_file_exists(real_exe_zip)) {
        char unpack_work[ZL_PATH_MAX], out_exe[ZL_PATH_MAX], out_assets[ZL_PATH_MAX];
        zl_path_join(unpack_work, sizeof(unpack_work), root_tmp, "unpack_exe_zip");
        assert(zl_unpack_zucompleluxe_package(real_exe_zip, unpack_work, out_exe, sizeof(out_exe), out_assets, sizeof(out_assets), log_cb, NULL));
        zl_path_join(del_p, sizeof(del_p), out_assets, "patch-only/properties/layout.xml");
        assert(zl_file_exists(del_p));
        zl_path_join(del_p, sizeof(del_p), out_assets, "patch-only/images/baBallOrange.gif");
        assert(zl_file_exists(del_p));
        zl_path_join(del_p, sizeof(del_p), out_assets, "modules/zumadllchecker.dll");
        assert(zl_file_exists(del_p));
        zl_path_join(del_p, sizeof(del_p), out_assets, "full-game/levels/levels.xml");
        assert(zl_file_exists(del_p));
        printf("[TEST 8a] 146MB ZuCompleluxe-v0.8.1-windows.zip (PE RCDATA + Appended ZIP) unpacked cleanly!\n");
    }
    const char *real_lite_exe = "/run/media/rizkybayuu_/RizkybySSD/RizkybyDATA/Games/Zuma Compleluxe/ZuCompleluxe/ZuCompleluxe-lite.exe";
    if (zl_file_exists(real_lite_exe)) {
        char unpack_work[ZL_PATH_MAX], out_exe[ZL_PATH_MAX], out_assets[ZL_PATH_MAX];
        zl_path_join(unpack_work, sizeof(unpack_work), root_tmp, "unpack_lite_exe");
        assert(zl_unpack_zucompleluxe_package(real_lite_exe, unpack_work, out_exe, sizeof(out_exe), out_assets, sizeof(out_assets), log_cb, NULL));
        zl_path_join(del_p, sizeof(del_p), out_assets, "modules/zumadllchecker.dll");
        assert(zl_file_exists(del_p));
        zl_path_join(del_p, sizeof(del_p), out_assets, "patch-only/properties/layout.xml");
        assert(zl_file_exists(del_p));
        zl_path_join(del_p, sizeof(del_p), out_assets, "full-game/levels/levels.xml");
        assert(zl_file_exists(del_p));
        printf("[TEST 8b] ZuCompleluxe-lite.exe ZCZL .zdll + RCDATA (Full-Game + Patch-Only) unpacked cleanly!\n");
    }

    /* 9. Featured catalog defaults (ZuCompleluxe + ZuLuxer Coming Soon) & dynamic merge */
    {
        ZlFeaturedCatalog fcat;
        zl_featured_init_defaults(&fcat);
        assert(fcat.count == 2);
        assert(strcmp(fcat.items[0].id, "zucompleluxe") == 0);
        assert(fcat.items[0].tier == ZL_TIER_OFFICIAL && !fcat.items[0].coming_soon);
        assert(strcmp(fcat.items[1].id, "zuluxer") == 0);
        assert(fcat.items[1].tier == ZL_TIER_PARTNERED && fcat.items[1].kind == ZL_FEAT_PATCHER);
        assert(fcat.items[1].coming_soon == true);
        assert(strcmp(fcat.items[1].github_repo, "rizkybayuu/ZuLuxer") == 0);
        assert(strcmp(fcat.items[1].gitlab_repo, "rizkybayuu/ZuLuxer") == 0);

        const char *patch_json =
            "{\"schema\":1,\"entries\":["
            "{\"id\":\"zuluxer\",\"coming_soon\":false,\"slot_name\":\"ZuLuxer\"},"
            "{\"id\":\"partner3\",\"title\":\"Custom Partner Mod\",\"tier\":\"partnered\",\"kind\":\"mod\",\"slot_name\":\"Custom Partner\"}"
            "]}";
        assert(zl_featured_merge_json(&fcat, patch_json));
        assert(fcat.count == 3);
        assert(fcat.items[1].coming_soon == false);
        assert(strcmp(fcat.items[2].id, "partner3") == 0 && fcat.items[2].tier == ZL_TIER_PARTNERED && fcat.items[2].kind == ZL_FEAT_MOD);
        printf("[TEST 9] Featured catalog (ZuCompleluxe + ZuLuxer Coming Soon + dynamic partner merge) PASSED!\n");
    }

    /* 10. ZuCompleluxe (Full) public v0.8.2 release JSON parsing */
    {
        const char *gh_full_json =
            "{"
            "  \"tag_name\": \"v0.8.2\","
            "  \"html_url\": \"https://github.com/rizkybayuu/ZuCompleluxe/releases/tag/v0.8.2\","
            "  \"assets\": ["
            "    {"
            "      \"id\": 2001,"
            "      \"url\": \"https://api.github.com/repos/rizkybayuu/ZuCompleluxe/releases/assets/2001\","
            "      \"name\": \"ZuCompleluxe-v0.8.2-windows-x86-32bit.zip\","
            "      \"uploader\": { \"login\": \"rizkybayuu\", \"id\": 1 },"
            "      \"browser_download_url\": \"https://github.com/rizkybayuu/ZuCompleluxe/releases/download/v0.8.2/ZuCompleluxe-v0.8.2-windows-x86-32bit.zip\""
            "    },"
            "    {"
            "      \"id\": 2002,"
            "      \"url\": \"https://api.github.com/repos/rizkybayuu/ZuCompleluxe/releases/assets/2002\","
            "      \"name\": \"ZuCompleluxe-v0.8.2-android-arm64-v8a_x86_64-64bit.zip\","
            "      \"uploader\": { \"login\": \"rizkybayuu\", \"id\": 1 },"
            "      \"browser_download_url\": \"https://github.com/rizkybayuu/ZuCompleluxe/releases/download/v0.8.2/ZuCompleluxe-v0.8.2-android-arm64-v8a_x86_64-64bit.zip\""
            "    },"
            "    {"
            "      \"id\": 2003,"
            "      \"url\": \"https://api.github.com/repos/rizkybayuu/ZuCompleluxe/releases/assets/2003\","
            "      \"name\": \"ZuCompleluxe-v0.8.2-linux-x86_64-64bit.tar.gz\","
            "      \"uploader\": { \"login\": \"rizkybayuu\", \"id\": 1 },"
            "      \"browser_download_url\": \"https://github.com/rizkybayuu/ZuCompleluxe/releases/download/v0.8.2/ZuCompleluxe-v0.8.2-linux-x86_64-64bit.tar.gz\""
            "    }"
            "  ]"
            "}";
        ZlReleaseInfo ri_full;
        assert(zl_parse_release_json(gh_full_json, ZL_PROV_GITHUB, ZL_APP_ZUCOMPLELUXE, false,
                                     ZL_TARGET_OS_LINUX, true, &ri_full));
        assert(strcmp(ri_full.tag, "v0.8.2") == 0);
        assert(strstr(ri_full.asset_name, "ZuCompleluxe-v0.8.2-") != NULL);
        assert(strstr(ri_full.asset_name, "-lite") == NULL);
        assert(strstr(ri_full.browser_url, "https://github.com/rizkybayuu/ZuCompleluxe/releases/download/v0.8.2/") != NULL);
        printf("[TEST 10] ZuCompleluxe (Full) v0.8.2 public JSON parse PASSED (%s)!\n", ri_full.asset_name);
    }

    /* 11. System Default theme, behavior toggles & permanent safeguard mute INI round-trip */
    {
        char cfg_dir[ZL_PATH_MAX];
        zl_path_join(cfg_dir, sizeof(cfg_dir), root_tmp, "cfg_rt");
        assert(zl_mkdir_p(cfg_dir));
        ZlConfig c1, c2;
        zl_config_defaults(&c1);
        assert(c1.theme == ZL_THEME_SYSTEM);
        assert(c1.remember_selections && c1.auto_scroll_console && !c1.minimize_on_launch);
        c1.theme = ZL_THEME_SYSTEM;
        c1.remember_selections = false;
        c1.auto_scroll_console = false;
        c1.minimize_on_launch = true;
        c1.warn_perm[ZL_SAFE_REMOVE_ITEM] = true;
        c1.warn_perm[ZL_SAFE_SHARE_SAVES] = true;
        c1.warn_perm[ZL_SAFE_SOUND_ALERTS] = true;
        assert(zl_config_save(cfg_dir, &c1));
        assert(zl_config_load(cfg_dir, &c2));
        assert(c2.theme == ZL_THEME_SYSTEM);
        assert(!c2.remember_selections && !c2.auto_scroll_console && c2.minimize_on_launch);
        assert(c2.warn_perm[ZL_SAFE_REMOVE_ITEM] && !c2.warn_perm[ZL_SAFE_SEPARATE_ROOT]);
        assert(!c2.warn_perm[ZL_SAFE_MOD_WITHOUT_PATCH] && c2.warn_perm[ZL_SAFE_SHARE_SAVES]);
        assert(c2.warn_perm[ZL_SAFE_SOUND_ALERTS]);
        printf("[TEST 11] System Default theme, behavior flags & safeguard INI round-trip PASSED!\n");
    }

    /* 12. Delta-only resources_extra.xml merge, MM_BUTTON strip/extract, staging & VFS merge */
    {
        const char *patch_delta =
            "<?xml version=\"1.0\"?>\r\n"
            "<ResourceManifest>\r\n"
            "<Resources id=\"Register\">\r\n"
            "<SetDefaults path=\"images\" idprefix=\"IMAGE_\" />\r\n"
            "<Image id=\"DIALOG_BUTTON_LOCKED\" path=\"DialogButtonLocked\" requires=\"zumatestingkit.dll\" />\r\n"
            "</Resources>\r\n"
            "<Resources id=\"AdventureScreen\">\r\n"
            "<SetDefaults path=\"images\" idprefix=\"IMAGE_\" />\r\n"
            "<Image id=\"ADVTEMPLE5\" path=\"advtemple5\" alphaimage=\"_advtemple5\" requires=\"zumatestingkit.dll\" />\r\n"
            "<Image id=\"ADVDOOR5\" path=\"advdoor5\" cols=\"3\" requires=\"zumatestingkit.dll\" />\r\n"
            "</Resources>\r\n"
            "<Resources id=\"LoadingThread\" requires=\"zumaextracolor.dll\">\r\n"
            "<SetDefaults path=\"images\" idprefix=\"IMAGE_\" />\r\n"
            "<Image id=\"ORANGE_BALL\" path=\"baBallOrange\" alphagrid=\"_ballalpha\" rows=\"50\" />\r\n"
            "<Image id=\"NEXT_BALL\" path=\"baDotz_extra\" cols=\"12\" />\r\n"
            "</Resources>\r\n"
            "</ResourceManifest>\r\n";

        const char *mod_delta =
            "<?xml version=\"1.0\"?>\r\n"
            "<ResourceManifest>\r\n"
            "<Resources id=\"MainMenu\">\r\n"
            "<SetDefaults path=\"images\" idprefix=\"IMAGE_\" />\r\n"
            "<Image id=\"MM_BUTTON\" path=\"mmbutton\" cols=\"7\" requires=\"zumareshandler.dll\" />\r\n"
            "<Image id=\"MM_BUTTON_TRIGGER\" path=\"mmbutton_trigger\" cols=\"3\" requires=\"zumareshandler.dll\" />\r\n"
            "</Resources>\r\n"
            "<Resources id=\"AdventureScreen\">\r\n"
            "<SetDefaults path=\"images\" idprefix=\"IMAGE_\" />\r\n"
            "<Image id=\"ADVTEMPLE5\" path=\"advtemple5_custom\" alphaimage=\"_advtemple5\" />\r\n"
            "</Resources>\r\n"
            "<Resources id=\"LoadingThread\">\r\n"
            "<SetDefaults path=\"images\" idprefix=\"IMAGE_\" />\r\n"
            "<Image id=\"MOD_CUSTOM_FX\" path=\"mod_fx\" />\r\n"
            "</Resources>\r\n"
            "</ResourceManifest>\r\n";

        /* 12a. Direct delta merge */
        char *merged = NULL;
        size_t merged_len = 0;
        assert(zl_merge_resources_extra_xml(patch_delta, strlen(patch_delta),
                                            mod_delta, strlen(mod_delta),
                                            &merged, &merged_len));
        assert(merged != NULL && merged_len > 0);
        assert(strstr(merged, "DIALOG_BUTTON_LOCKED") != NULL);
        assert(strstr(merged, "ADVDOOR5") != NULL);
        assert(strstr(merged, "MM_BUTTON") != NULL);
        assert(strstr(merged, "MM_BUTTON_TRIGGER") != NULL);
        /* Mod overrides ADVTEMPLE5 cleanly with zero duplicate IDs */
        const char *adv5 = strstr(merged, "id=\"ADVTEMPLE5\"");
        assert(adv5 != NULL);
        assert(strstr(adv5, "advtemple5_custom") != NULL);
        assert(strstr(adv5 + 15, "id=\"ADVTEMPLE5\"") == NULL);
        /* LoadingThread mixed requires: group tag drops requires, ORANGE_BALL keeps it, MOD_CUSTOM_FX does not inherit it */
        assert(strstr(merged, "<Resources id=\"LoadingThread\">") != NULL);
        const char *ob = strstr(merged, "id=\"ORANGE_BALL\"");
        assert(ob != NULL);
        const char *ob_end = strchr(ob, '>');
        assert(ob_end != NULL);
        char ob_line[256] = {0};
        size_t ob_n = (size_t)(ob_end - ob + 1);
        if (ob_n >= sizeof(ob_line)) ob_n = sizeof(ob_line) - 1;
        memcpy(ob_line, ob, ob_n);
        assert(strstr(ob_line, "requires=\"zumaextracolor.dll\"") != NULL);

        const char *mf = strstr(merged, "id=\"MOD_CUSTOM_FX\"");
        assert(mf != NULL);
        const char *mf_end = strchr(mf, '>');
        assert(mf_end != NULL);
        char mf_line[256] = {0};
        size_t mf_n = (size_t)(mf_end - mf + 1);
        if (mf_n >= sizeof(mf_line)) mf_n = sizeof(mf_line) - 1;
        memcpy(mf_line, mf, mf_n);
        assert(strstr(mf_line, "zumaextracolor.dll") == NULL);

        /* 12b. Strip & extract MM_BUTTON */
        char *stripped = NULL;
        size_t stripped_len = 0;
        assert(zl_strip_mmbutton_from_resources_extra(merged, merged_len, &stripped, &stripped_len));
        assert(strstr(stripped, "MM_BUTTON") == NULL);
        assert(strstr(stripped, "MM_BUTTON_TRIGGER") == NULL);
        /* Empty MainMenu group must be pruned */
        assert(strstr(stripped, "id=\"MainMenu\"") == NULL);
        assert(strstr(stripped, "ORANGE_BALL") != NULL);
        free(stripped);

        char *extracted = NULL;
        size_t extracted_len = 0;
        assert(zl_extract_mmbutton_delta_xml(merged, merged_len, &extracted, &extracted_len));
        assert(strstr(extracted, "id=\"MainMenu\"") != NULL);
        assert(strstr(extracted, "MM_BUTTON") != NULL);
        assert(strstr(extracted, "MM_BUTTON_TRIGGER") != NULL);
        assert(strstr(extracted, "ORANGE_BALL") == NULL);
        assert(strstr(extracted, "ADVDOOR5") == NULL);
        free(extracted);
        free(merged);

        /* 12c. Win32 staging merges Patch + Mod resources_extra.xml without mutating Mod original */
        char stg_root[ZL_PATH_MAX], stg_exe[ZL_PATH_MAX], stg_prop[ZL_PATH_MAX];
        char stg_levels[ZL_PATH_MAX], stg_patch[ZL_PATH_MAX], stg_mod[ZL_PATH_MAX], p_tmp[ZL_PATH_MAX];
        zl_path_join(stg_root, sizeof(stg_root), root_tmp, "merge_stage_root");
        zl_path_join(stg_prop, sizeof(stg_prop), stg_root, "properties");
        assert(zl_mkdir_p(stg_prop));
        zl_path_join(stg_exe, sizeof(stg_exe), stg_root, "Zuma.exe");
        assert(write_synthetic_exe(stg_exe, false));
        zl_path_join(stg_levels, sizeof(stg_levels), stg_root, "levels");
        assert(zl_mkdir_p(stg_levels));
        zl_path_join(p_tmp, sizeof(p_tmp), stg_levels, "levels.xml");
        assert(zl_write_bytes(p_tmp, "<Levels />", 10));
        zl_path_join(p_tmp, sizeof(p_tmp), stg_prop, "resources.xml");
        assert(zl_write_bytes(p_tmp, "<ResourceManifest></ResourceManifest>", 37));

        zl_path_join(stg_patch, sizeof(stg_patch), stg_root, "extras/patch/ZuCompleluxe/properties");
        assert(zl_mkdir_p(stg_patch));
        zl_path_join(p_tmp, sizeof(p_tmp), stg_patch, "resources_extra.xml");
        assert(zl_write_bytes(p_tmp, patch_delta, strlen(patch_delta)));

        zl_path_join(stg_mod, sizeof(stg_mod), stg_root, "extras/mods/FullGame/properties");
        assert(zl_mkdir_p(stg_mod));
        char mod_orig_xml[ZL_PATH_MAX];
        zl_path_join(mod_orig_xml, sizeof(mod_orig_xml), stg_mod, "resources_extra.xml");
        assert(zl_write_bytes(mod_orig_xml, mod_delta, strlen(mod_delta)));

        ZlValidationReport rep;
        zl_validate_zuma_dir(stg_root, &rep);
        /* Synthetic stub lacks music/sounds/images; force VANILLA state to test staging overlay merge */
        rep.state = ZL_STATE_VANILLA;
        ZlConfig mcfg;
        zl_config_defaults(&mcfg);
        snprintf(mcfg.selected_patch, sizeof(mcfg.selected_patch), "ZuCompleluxe");
        snprintf(mcfg.selected_mod, sizeof(mcfg.selected_mod), "FullGame");
        ZlLaunchPlan plan;
        assert(zl_prepare_launch_plan(stg_root, &rep, &mcfg, &plan, log_cb, NULL));
        assert(plan.use_staging);

        char rt_xml[ZL_PATH_MAX];
        zl_path_join(rt_xml, sizeof(rt_xml), plan.runtime_dir, "properties/resources_extra.xml");
        uint8_t *rt_bytes = NULL, *mod_after = NULL;
        size_t rt_len = 0, mod_after_len = 0;
        assert(zl_read_file_alloc(rt_xml, &rt_bytes, &rt_len, 1024u * 1024u));
        assert(strstr((const char *)rt_bytes, "ORANGE_BALL") != NULL);
        assert(strstr((const char *)rt_bytes, "MM_BUTTON") != NULL);
        assert(strstr((const char *)rt_bytes, "advtemple5_custom") != NULL);
        free(rt_bytes);
        /* Verify Mod's original file was NOT overwritten through hardlink */
        assert(zl_read_file_alloc(mod_orig_xml, &mod_after, &mod_after_len, 1024u * 1024u));
        assert(mod_after_len == strlen(mod_delta));
        assert(memcmp(mod_after, mod_delta, mod_after_len) == 0);
        free(mod_after);
        zl_finish_launch_plan(&plan, log_cb, NULL);

        /* 12d. POSIX VFS merges Patch + Mod resources_extra.xml and cleans up on clear */
        char vfs_patch_dir[ZL_PATH_MAX], vfs_mod_dir[ZL_PATH_MAX], vfs_out[1024];
        zl_path_join(vfs_patch_dir, sizeof(vfs_patch_dir), stg_root, "extras/patch/ZuCompleluxe");
        zl_path_join(vfs_mod_dir, sizeof(vfs_mod_dir), stg_root, "extras/mods/FullGame");
        zc_vfs_set_overlay_layers(vfs_mod_dir, vfs_patch_dir, "");
        assert(zc_vfs_resolve_file(stg_root, "properties/resources_extra.xml", vfs_out, sizeof(vfs_out)) == 1);
        uint8_t *vfs_bytes = NULL;
        size_t vfs_len = 0;
        assert(zl_read_file_alloc(vfs_out, &vfs_bytes, &vfs_len, 1024u * 1024u));
        assert(strstr((const char *)vfs_bytes, "ORANGE_BALL") != NULL);
        assert(strstr((const char *)vfs_bytes, "MM_BUTTON") != NULL);
        assert(strstr((const char *)vfs_bytes, "advtemple5_custom") != NULL);
        free(vfs_bytes);
        zc_vfs_set_overlay_layers("", "", "");
        assert(!zl_file_exists(vfs_out));

        printf("[TEST 12] Delta-only resources_extra.xml merge, MM_BUTTON split, staging & VFS PASSED!\n");
    }

    /* 13. Pure-engine rescue + legacy full-copy resources_extra.xml delta sanitization */
    {
        char pe_root[ZL_PATH_MAX], p_dir[ZL_PATH_MAX], m_dir[ZL_PATH_MAX], tmp_f[ZL_PATH_MAX];
        zl_path_join(pe_root, sizeof(pe_root), root_tmp, "pure_engine_test");
        zl_path_join(p_dir, sizeof(p_dir), pe_root, "extras/patch/ZuCompleluxe");
        zl_path_join(m_dir, sizeof(m_dir), pe_root, "extras/mods/Zuma Compleluxe");
        assert(zl_mkdir_p(p_dir) && zl_mkdir_p(m_dir));

        zl_path_join(tmp_f, sizeof(tmp_f), p_dir, "images/ach_frog_sungod.jpg");
        assert(zl_write_bytes(tmp_f, "RESCUE_ME", 9));
        zl_path_join(tmp_f, sizeof(tmp_f), p_dir, "imagescustomres/mmbutton.jpg");
        assert(zl_write_bytes(tmp_f, "MM_JPG", 6));
        zl_path_join(tmp_f, sizeof(tmp_f), p_dir, "properties/overlay.xml");
        assert(zl_write_bytes(tmp_f, "<Overlay/>", 10));
        zl_path_join(tmp_f, sizeof(tmp_f), p_dir, "properties/transitions.xml");
        assert(zl_write_bytes(tmp_f, "<Trans/>", 8));
        zl_path_join(tmp_f, sizeof(tmp_f), p_dir, "properties/resources.xml");
        assert(zl_write_bytes(tmp_f, "<Base/>", 7));
        const char *leg_rxml =
            "<?xml version=\"1.0\"?><ResourceManifest>"
            "<Resources id=\"Init\"><Image id=\"LOADING_SCREEN\" path=\"loadingscreen\" /></Resources>"
            "<Resources id=\"MainMenu\"><Image id=\"MM_BUTTON\" path=\"mmbutton\" cols=\"7\" /></Resources>"
            "<Resources id=\"LoadingThread\">"
            "<Image id=\"BLUE_BALL\" path=\"baBallBlue\" rows=47 />"
            "<Image id=\"ORANGE_BALL\" path=\"baBallOrange\" rows=50 />"
            "<Image id=\"NEXT_BALL\" path=\"baDotz_extra\" cols=12 />"
            "<Image id=\"ORANGE_BOMB\" path=\"baBombOrange\" alphaimage=\"_baBomb\" />"
            "</Resources></ResourceManifest>";
        zl_path_join(tmp_f, sizeof(tmp_f), p_dir, "properties/resources_extra.xml");
        assert(zl_write_bytes(tmp_f, leg_rxml, strlen(leg_rxml)));

        assert(zl_sanitize_patch_resources_extra(pe_root, p_dir));
        uint8_t *san = NULL; size_t san_len = 0;
        assert(zl_read_file_alloc(tmp_f, &san, &san_len, 65536));
        assert(strstr((const char *)san, "ORANGE_BALL") != NULL);
        assert(strstr((const char *)san, "ORANGE_BOMB") != NULL);
        assert(strstr((const char *)san, "NEXT_BALL") != NULL);
        assert(strstr((const char *)san, "BLUE_BALL") == NULL);
        assert(strstr((const char *)san, "LOADING_SCREEN") == NULL);
        assert(strstr((const char *)san, "MM_BUTTON") == NULL);
        free(san);

        assert(zl_prune_patch_non_engine_files(pe_root, p_dir, log_cb, NULL));
        zl_path_join(tmp_f, sizeof(tmp_f), p_dir, "images");
        assert(!zl_dir_exists(tmp_f));
        zl_path_join(tmp_f, sizeof(tmp_f), p_dir, "imagescustomres");
        assert(!zl_dir_exists(tmp_f));
        zl_path_join(tmp_f, sizeof(tmp_f), p_dir, "properties/overlay.xml");
        assert(!zl_file_exists(tmp_f));
        zl_path_join(tmp_f, sizeof(tmp_f), p_dir, "properties/transitions.xml");
        assert(!zl_file_exists(tmp_f));
        zl_path_join(tmp_f, sizeof(tmp_f), p_dir, "properties/resources.xml");
        assert(!zl_file_exists(tmp_f));
        /* Rescued into extras/mods/Zuma Compleluxe/ */
        zl_path_join(tmp_f, sizeof(tmp_f), m_dir, "images/ach_frog_sungod.jpg");
        assert(zl_file_exists(tmp_f));
        zl_path_join(tmp_f, sizeof(tmp_f), m_dir, "imagescustomres/mmbutton.jpg");
        assert(zl_file_exists(tmp_f));
        zl_path_join(tmp_f, sizeof(tmp_f), m_dir, "properties/overlay.xml");
        assert(zl_file_exists(tmp_f));
        zl_path_join(tmp_f, sizeof(tmp_f), m_dir, "properties/transitions.xml");
        assert(zl_file_exists(tmp_f));
        printf("[TEST 13] Pure-engine rescue, prune & delta-only sanitization PASSED!\n");
    }

    /* 14. Patch-Only separation preserves Vanilla levels.xml & pre-existing mods */
    {
        static const char *const kVanAssets[] = {
            "bass.dll", "levels/levels.xml", "properties/resources.xml", "music/zuma.mo3",
            "fonts/Arial12Bold.txt", "fonts/Cancun12.txt", "fonts/NativeAlien48.txt",
            "images/baBallRed.gif", "images/baBallBlue.gif", "images/baBallGreen.gif",
            "images/baBallYellow.gif", "images/_ballalpha.gif", "images/mmscreen.jpg",
            "images/loadingscreen.jpg", "images/Menubar.jpg", "levels/spiral/spiral.dat",
            "levels/claw/claw.dat", "levels/riverbed/riverbed.dat", "levels/space/space.dat"
        };
        const char *van_lxml = "<?xml version=\"1.0\"?><Levels><Graphics id=\"spiral\" /></Levels>";
        char po_root[ZL_PATH_MAX], tmp_f[ZL_PATH_MAX], mod_sent[ZL_PATH_MAX];
        zl_path_join(po_root, sizeof(po_root), root_tmp, "po_sep_test");
        assert(zl_mkdir_p(po_root));
        for (size_t i = 0; i < sizeof(kVanAssets) / sizeof(kVanAssets[0]); ++i) {
            zl_path_join(tmp_f, sizeof(tmp_f), po_root, kVanAssets[i]);
            char pd[ZL_PATH_MAX]; zl_path_dirname(tmp_f, pd, sizeof(pd));
            assert(zl_mkdir_p(pd));
            const char *body = (strcmp(kVanAssets[i], "levels/levels.xml") == 0) ? van_lxml : "VAN";
            assert(zl_write_bytes(tmp_f, body, strlen(body)));
        }
        /* Pre-existing Zuma Compleluxe mod must NOT be touched during Patch-Only separation */
        zl_path_join(mod_sent, sizeof(mod_sent), po_root, "extras/mods/Zuma Compleluxe/levels/tzompantli/dummy.dat");
        { char pd[ZL_PATH_MAX]; zl_path_dirname(mod_sent, pd, sizeof(pd)); assert(zl_mkdir_p(pd)); }
        assert(zl_write_bytes(mod_sent, "KEEP_ME", 7));

        /* Apply Patch-Only files into root */
        zl_path_join(tmp_f, sizeof(tmp_f), po_root, "Zuma.exe");
        assert(write_synthetic_exe(tmp_f, true));
        zl_path_join(tmp_f, sizeof(tmp_f), po_root, "bak/Zuma.exe");
        { char pd[ZL_PATH_MAX]; zl_path_dirname(tmp_f, pd, sizeof(pd)); assert(zl_mkdir_p(pd)); }
        assert(write_synthetic_exe(tmp_f, false));
        zl_path_join(tmp_f, sizeof(tmp_f), po_root, "modules/zumadllchecker.dll");
        { char pd[ZL_PATH_MAX]; zl_path_dirname(tmp_f, pd, sizeof(pd)); assert(zl_mkdir_p(pd)); }
        assert(zl_write_bytes(tmp_f, "DLL", 3));
        zl_path_join(tmp_f, sizeof(tmp_f), po_root, "properties/overlay.xml");
        assert(zl_write_bytes(tmp_f, "<Overlay/>", 10));
        zl_path_join(tmp_f, sizeof(tmp_f), po_root, "properties/transitions.xml");
        assert(zl_write_bytes(tmp_f, "<Trans/>", 8));
        zl_path_join(tmp_f, sizeof(tmp_f), po_root, "properties/resources_extra.xml");
        assert(zl_write_bytes(tmp_f, "<ResourceManifest><Resources id=\"LoadingThread\"><Image id=\"ORANGE_BALL\" path=\"baBallOrange\" /></Resources></ResourceManifest>", 127));
        zl_path_join(tmp_f, sizeof(tmp_f), po_root, "properties/layout.xml");
        assert(zl_write_bytes(tmp_f, "<Layout><AchievementsScreen space=\"640x480\" /></Layout>", 55));
        zl_path_join(tmp_f, sizeof(tmp_f), po_root, "properties/zucomplexconf.ini");
        assert(zl_write_bytes(tmp_f, "[Sidecars]\n", 11));
        zl_path_join(tmp_f, sizeof(tmp_f), po_root, "images/ach_frog_cosmic.jpg");
        assert(zl_write_bytes(tmp_f, "JPG", 3));
        zl_path_join(tmp_f, sizeof(tmp_f), po_root, "images/_ach_frog_cosmic.jpg");
        assert(zl_write_bytes(tmp_f, "MSK", 3));
        zl_path_join(tmp_f, sizeof(tmp_f), po_root, "images/baBallOrange.gif");
        assert(zl_write_bytes(tmp_f, "GIF", 3));
        zl_path_join(tmp_f, sizeof(tmp_f), po_root, "imagescustomres/menubar.jpg");
        { char pd[ZL_PATH_MAX]; zl_path_dirname(tmp_f, pd, sizeof(pd)); assert(zl_mkdir_p(pd)); }
        assert(zl_write_bytes(tmp_f, "MB", 2));
        zl_path_join(tmp_f, sizeof(tmp_f), po_root, "bak/.zc_deployed_manifest.txt");
        assert(zl_write_bytes(tmp_f, "images/ach_frog_cosmic.jpg\nimages/_ach_frog_cosmic.jpg\nimages/baBallOrange.gif\n", 80));

        ZlValidationReport pre, post;
        zl_validate_zuma_dir(po_root, &pre);
        assert(pre.state == ZL_STATE_PATCHED_ONLY);
        assert(zl_migrate_root_to_extras(po_root, "ZuCompleluxe", "Zuma Compleluxe", log_cb, NULL));
        zl_validate_zuma_dir(po_root, &post);
        assert(post.state == ZL_STATE_VANILLA);

        /* Root Vanilla levels.xml intact & non-engine files purged */
        uint8_t *lbuf = NULL; size_t llen = 0;
        zl_path_join(tmp_f, sizeof(tmp_f), po_root, "levels/levels.xml");
        assert(zl_read_file_alloc(tmp_f, &lbuf, &llen, 4096));
        assert(llen == strlen(van_lxml) && memcmp(lbuf, van_lxml, llen) == 0);
        free(lbuf);
        zl_path_join(tmp_f, sizeof(tmp_f), po_root, "images/ach_frog_cosmic.jpg"); assert(!zl_file_exists(tmp_f));
        zl_path_join(tmp_f, sizeof(tmp_f), po_root, "images/_ach_frog_cosmic.jpg"); assert(!zl_file_exists(tmp_f));
        zl_path_join(tmp_f, sizeof(tmp_f), po_root, "images/baBallOrange.gif"); assert(!zl_file_exists(tmp_f));
        zl_path_join(tmp_f, sizeof(tmp_f), po_root, "properties/overlay.xml"); assert(!zl_file_exists(tmp_f));
        zl_path_join(tmp_f, sizeof(tmp_f), po_root, "properties/transitions.xml"); assert(!zl_file_exists(tmp_f));
        zl_path_join(tmp_f, sizeof(tmp_f), po_root, "imagescustomres"); assert(!zl_dir_exists(tmp_f));
        assert(zl_file_exists(mod_sent));
        /* Patch bucket strictly pure-engine */
        zl_path_join(tmp_f, sizeof(tmp_f), po_root, "extras/patch/ZuCompleluxe/images"); assert(!zl_dir_exists(tmp_f));
        zl_path_join(tmp_f, sizeof(tmp_f), po_root, "extras/patch/ZuCompleluxe/imagescustomres"); assert(!zl_dir_exists(tmp_f));
        zl_path_join(tmp_f, sizeof(tmp_f), po_root, "extras/patch/ZuCompleluxe/properties/overlay.xml"); assert(!zl_file_exists(tmp_f));
        zl_path_join(tmp_f, sizeof(tmp_f), po_root, "extras/patch/ZuCompleluxe/properties/transitions.xml"); assert(!zl_file_exists(tmp_f));
        zl_path_join(tmp_f, sizeof(tmp_f), po_root, "extras/patch/ZuCompleluxe/properties/resources.xml"); assert(!zl_file_exists(tmp_f));
        zl_path_join(tmp_f, sizeof(tmp_f), po_root, "extras/patch/ZuCompleluxe/properties/layout.xml"); assert(zl_file_exists(tmp_f));
        printf("[TEST 14] Patch-Only separation preserves Vanilla levels.xml & mods PASSED!\n");
    }

    /* 15. Full-Game separation generates dynamic patch layout.xml & moves all mod assets */
    {
        static const char *const kVanAssets[] = {
            "bass.dll", "levels/levels.xml", "properties/resources.xml", "music/zuma.mo3",
            "fonts/Arial12Bold.txt", "fonts/Cancun12.txt", "fonts/NativeAlien48.txt",
            "images/baBallRed.gif", "images/baBallBlue.gif", "images/baBallGreen.gif",
            "images/baBallYellow.gif", "images/_ballalpha.gif", "images/mmscreen.jpg",
            "images/loadingscreen.jpg", "images/Menubar.jpg", "levels/spiral/spiral.dat",
            "levels/claw/claw.dat", "levels/riverbed/riverbed.dat", "levels/space/space.dat"
        };
        const char *van_lxml = "<?xml version=\"1.0\"?><Levels><Graphics id=\"spiral\" /></Levels>";
        const char *fg_lxml  = "<?xml version=\"1.0\"?><Levels><Graphics id=\"tzompantli\"><Variant /></Graphics></Levels>";
        char fg_root[ZL_PATH_MAX], tmp_f[ZL_PATH_MAX];
        zl_path_join(fg_root, sizeof(fg_root), root_tmp, "fg_sep_test");
        assert(zl_mkdir_p(fg_root));
        for (size_t i = 0; i < sizeof(kVanAssets) / sizeof(kVanAssets[0]); ++i) {
            zl_path_join(tmp_f, sizeof(tmp_f), fg_root, kVanAssets[i]);
            char pd[ZL_PATH_MAX]; zl_path_dirname(tmp_f, pd, sizeof(pd));
            assert(zl_mkdir_p(pd));
            const char *body = (strcmp(kVanAssets[i], "levels/levels.xml") == 0) ? fg_lxml : "VAN";
            assert(zl_write_bytes(tmp_f, body, strlen(body)));
        }
        zl_path_join(tmp_f, sizeof(tmp_f), fg_root, "Zuma.exe");
        assert(write_synthetic_exe(tmp_f, true));
        zl_path_join(tmp_f, sizeof(tmp_f), fg_root, "bak/Zuma.exe");
        { char pd[ZL_PATH_MAX]; zl_path_dirname(tmp_f, pd, sizeof(pd)); assert(zl_mkdir_p(pd)); }
        assert(write_synthetic_exe(tmp_f, false));
        zl_path_join(tmp_f, sizeof(tmp_f), fg_root, "bak/levels/levels.xml");
        { char pd[ZL_PATH_MAX]; zl_path_dirname(tmp_f, pd, sizeof(pd)); assert(zl_mkdir_p(pd)); }
        assert(zl_write_bytes(tmp_f, van_lxml, strlen(van_lxml)));
        zl_path_join(tmp_f, sizeof(tmp_f), fg_root, "bak/.fullgame_deployed");
        assert(zl_write_bytes(tmp_f, "1\n", 2));
        zl_path_join(tmp_f, sizeof(tmp_f), fg_root, "modules/zumadllchecker.dll");
        { char pd[ZL_PATH_MAX]; zl_path_dirname(tmp_f, pd, sizeof(pd)); assert(zl_mkdir_p(pd)); }
        assert(zl_write_bytes(tmp_f, "DLL", 3));
        zl_path_join(tmp_f, sizeof(tmp_f), fg_root, "images/ach_frog_cosmic.jpg");
        assert(zl_write_bytes(tmp_f, "COSMIC", 6));
        zl_path_join(tmp_f, sizeof(tmp_f), fg_root, "imagescustomres/mmscreen.webp");
        { char pd[ZL_PATH_MAX]; zl_path_dirname(tmp_f, pd, sizeof(pd)); assert(zl_mkdir_p(pd)); }
        assert(zl_write_bytes(tmp_f, "WEBP", 4));
        zl_path_join(tmp_f, sizeof(tmp_f), fg_root, "imagescustomres/mmbutton.jpg");
        assert(zl_write_bytes(tmp_f, "MMB", 3));
        zl_path_join(tmp_f, sizeof(tmp_f), fg_root, "imagescustomres/_mmbutton.jpg");
        assert(zl_write_bytes(tmp_f, "MMM", 3));
        zl_path_join(tmp_f, sizeof(tmp_f), fg_root, "properties/overlay.xml");
        assert(zl_write_bytes(tmp_f, "<Overlay/>", 10));
        zl_path_join(tmp_f, sizeof(tmp_f), fg_root, "properties/transitions.xml");
        assert(zl_write_bytes(tmp_f, "<Trans/>", 8));
        zl_path_join(tmp_f, sizeof(tmp_f), fg_root, "properties/layout.xml");
        assert(zl_write_bytes(tmp_f, "<Layout><CompositeButton /></Layout>", 36));
        const char *fg_rxml =
            "<?xml version=\"1.0\"?><ResourceManifest>"
            "<Resources id=\"MainMenu\"><Image id=\"MM_BUTTON\" path=\"mmbutton\" cols=\"7\" /></Resources>"
            "<Resources id=\"LoadingThread\"><Image id=\"ORANGE_BALL\" path=\"baBallOrange\" /></Resources>"
            "</ResourceManifest>";
        zl_path_join(tmp_f, sizeof(tmp_f), fg_root, "properties/resources_extra.xml");
        assert(zl_write_bytes(tmp_f, fg_rxml, strlen(fg_rxml)));
        zl_path_join(tmp_f, sizeof(tmp_f), fg_root, "properties/zucomplexconf.ini");
        assert(zl_write_bytes(tmp_f, "[Sidecars]\n", 11));

        ZlValidationReport pre, post;
        zl_validate_zuma_dir(fg_root, &pre);
        assert(pre.state == ZL_STATE_PATCHED_FULL);
        assert(zl_migrate_root_to_extras(fg_root, "ZuCompleluxe", "Zuma Compleluxe", log_cb, NULL));
        zl_validate_zuma_dir(fg_root, &post);
        assert(post.state == ZL_STATE_VANILLA);

        /* Root restored to Vanilla levels.xml */
        uint8_t *buf = NULL; size_t blen = 0;
        zl_path_join(tmp_f, sizeof(tmp_f), fg_root, "levels/levels.xml");
        assert(zl_read_file_alloc(tmp_f, &buf, &blen, 4096));
        assert(blen == strlen(van_lxml) && memcmp(buf, van_lxml, blen) == 0);
        free(buf);

        /* Mod contains all Full-Game assets + MM_BUTTON resources_extra.xml */
        zl_path_join(tmp_f, sizeof(tmp_f), fg_root, "extras/mods/Zuma Compleluxe/levels/levels.xml");
        assert(zl_read_file_alloc(tmp_f, &buf, &blen, 4096));
        assert(strstr((const char *)buf, "tzompantli") != NULL);
        free(buf);
        zl_path_join(tmp_f, sizeof(tmp_f), fg_root, "extras/mods/Zuma Compleluxe/images/ach_frog_cosmic.jpg"); assert(zl_file_exists(tmp_f));
        zl_path_join(tmp_f, sizeof(tmp_f), fg_root, "extras/mods/Zuma Compleluxe/imagescustomres/mmscreen.webp"); assert(zl_file_exists(tmp_f));
        zl_path_join(tmp_f, sizeof(tmp_f), fg_root, "extras/mods/Zuma Compleluxe/properties/overlay.xml"); assert(zl_file_exists(tmp_f));
        zl_path_join(tmp_f, sizeof(tmp_f), fg_root, "extras/mods/Zuma Compleluxe/properties/transitions.xml"); assert(zl_file_exists(tmp_f));
        zl_path_join(tmp_f, sizeof(tmp_f), fg_root, "extras/mods/Zuma Compleluxe/properties/layout.xml"); assert(zl_file_exists(tmp_f));
        zl_path_join(tmp_f, sizeof(tmp_f), fg_root, "extras/mods/Zuma Compleluxe/properties/resources_extra.xml");
        assert(zl_read_file_alloc(tmp_f, &buf, &blen, 4096));
        assert(strstr((const char *)buf, "MM_BUTTON") != NULL);
        free(buf);

        /* Patch bucket is pure-engine with dynamic layout.xml and MM_BUTTON-stripped resources_extra.xml */
        zl_path_join(tmp_f, sizeof(tmp_f), fg_root, "extras/patch/ZuCompleluxe/images"); assert(!zl_dir_exists(tmp_f));
        zl_path_join(tmp_f, sizeof(tmp_f), fg_root, "extras/patch/ZuCompleluxe/imagescustomres"); assert(!zl_dir_exists(tmp_f));
        zl_path_join(tmp_f, sizeof(tmp_f), fg_root, "extras/patch/ZuCompleluxe/properties/layout.xml");
        assert(zl_read_file_alloc(tmp_f, &buf, &blen, 65536));
        assert(strstr((const char *)buf, "<CompositeButton") == NULL);
        assert(strstr((const char *)buf, "<AchievementsScreen") != NULL);
        free(buf);
        zl_path_join(tmp_f, sizeof(tmp_f), fg_root, "extras/patch/ZuCompleluxe/properties/resources_extra.xml");
        assert(zl_read_file_alloc(tmp_f, &buf, &blen, 4096));
        assert(strstr((const char *)buf, "MM_BUTTON") == NULL);
        assert(strstr((const char *)buf, "ORANGE_BALL") != NULL);
        free(buf);
        printf("[TEST 15] Full-Game separation generates dynamic patch layout.xml & moves all assets PASSED!\n");
    }

    /* 16. ZuLuxer full detection, separation, delta XML split, merge order, & native-alpha PNG masking */
    {
        static const char *const kVanAssets[] = {
            "bass.dll", "levels/levels.xml", "properties/resources.xml", "music/zuma.mo3",
            "fonts/Arial12Bold.txt", "fonts/Cancun12.txt", "fonts/NativeAlien48.txt",
            "images/baBallRed.gif", "images/baBallBlue.gif", "images/baBallGreen.gif",
            "images/baBallYellow.gif", "images/_ballalpha.gif", "images/mmscreen.jpg",
            "images/loadingscreen.jpg", "images/Menubar.jpg", "levels/spiral/spiral.dat",
            "levels/claw/claw.dat", "levels/riverbed/riverbed.dat", "levels/space/space.dat"
        };
        char zlx_root[ZL_PATH_MAX], tmp_f[ZL_PATH_MAX], pd[ZL_PATH_MAX];
        zl_path_join(zlx_root, sizeof(zlx_root), root_tmp, "zuluxer_sep_test");
        assert(zl_mkdir_p(zlx_root));

        static const char k_van_res[] = "<?xml version=\"1.0\"?>\n<ResourceManifest><Resources id=\"LoadingThread\"><Image id=\"BLUE_BALL\" path=\"baBallBlue\" rows=\"50\" alias=\"BALL_START\" /><Image id=\"WHITE_BALL\" path=\"baBallWhite\" rows=\"50\" alias=\"BALL_END\" /></Resources></ResourceManifest>\n";
        static const char k_van_lvl[] = "<Levels><Graphics id=\"spiral\" dispname=\"Spiral of Doom\" /></Levels>\n";
        static const char k_lx_lvl[]  = "<Levels><Graphics id=\"spiral\" dispname=\"Spiral of Nerfetari\" /></Levels>\n";
        static const char k_lx_rxml[] =
            "<?xml version=\"1.0\"?>\r\n"
            "<ResourceManifest>\r\n"
            "<Resources id=\"Register\"><SetDefaults path=\"images\" idprefix=\"IMAGE_\" />"
            "<Image id=\"DIALOG_BUTTON_LOCKED\" path=\"DialogButtonLocked\" requires=\"zumatestingkit.dll\" /></Resources>\r\n"
            "<Resources id=\"LoadingThread\"><SetDefaults path=\"images\" idprefix=\"IMAGE_\" />"
            "<Image id=\"BLUE_BALL\" path=\"baBallBlue\" alphagrid=\"_ballalpha\" rows=\"32\" alias=\"BALL_START\" />"
            "<Image id=\"YELLOW_BALL\" path=\"baBallYellow\" alphagrid=\"_ballalpha\" rows=\"32\" />"
            "<Image id=\"RED_BALL\" path=\"baBallRed\" alphagrid=\"_ballalpha\" rows=\"32\" />"
            "<Image id=\"GREEN_BALL\" path=\"baBallGreen\" alphagrid=\"_ballalpha\" rows=\"32\" />"
            "<Image id=\"PURPLE_BALL\" path=\"baBallPurple\" alphagrid=\"_ballalpha\" rows=\"32\" />"
            "<Image id=\"WHITE_BALL\" path=\"baBallWhite\" alphagrid=\"_ballalpha\" rows=\"32\" />"
            "<Image id=\"BLACK_BALL\" path=\"baBallBlack\" alphagrid=\"_ballalpha\" rows=\"32\" alias=\"BALL_END\" requires=\"zumaextracolor.dll\" />"
            "<Image id=\"COIN\" path=\"coin\" rows=\"32\" />"
            "<Image id=\"ZUMA_BAR\" path=\"gauge\" />"
            "<Image id=\"ZUMA_BAR_DONE\" path=\"gaugegreen\" />"
            "<Image id=\"NEXT_BALL\" path=\"baDotz_extra\" cols=\"7\" requires=\"zumaextracolor.dll\" />"
            "<Image id=\"BLACK_ACCURACY\" path=\"baAccuracyBlack\" alphaimage=\"_ballalpha\" requires=\"zumaextracolor.dll\" />"
            "<Image id=\"BLACK_BACKWARDS\" path=\"baBackwardsBlack\" alphaimage=\"_ballalpha\" requires=\"zumaextracolor.dll\" />"
            "<Image id=\"BLACK_SLOW\" path=\"baSlowBlack\" alphaimage=\"_ballalpha\" requires=\"zumaextracolor.dll\" />"
            "<Image id=\"BLACK_BOMB\" path=\"baBombBlack\" alphaimage=\"_baBomb\" requires=\"zumaextracolor.dll\" />"
            "<Image id=\"BLACK_LIGHT\" path=\"baLightBlack\" alphaimage=\"_baLight\" requires=\"zumaextracolor.dll\" />"
            "</Resources>\r\n</ResourceManifest>\r\n";

        for (size_t i = 0; i < sizeof(kVanAssets) / sizeof(kVanAssets[0]); ++i) {
            /* Real ZuLuxer hides Vanilla images/Menubar.jpg after backing it up into bak/ */
            if (strcmp(kVanAssets[i], "images/Menubar.jpg") == 0) continue;
            zl_path_join(tmp_f, sizeof(tmp_f), zlx_root, kVanAssets[i]);
            zl_path_dirname(tmp_f, pd, sizeof(pd));
            assert(zl_mkdir_p(pd));
            const char *body = (strcmp(kVanAssets[i], "levels/levels.xml") == 0) ? k_lx_lvl :
                               (strcmp(kVanAssets[i], "properties/resources.xml") == 0) ? k_van_res : "VAN";
            assert(zl_write_bytes(tmp_f, body, strlen(body)));
        }

        /* Vanilla backup state */
        zl_path_join(tmp_f, sizeof(tmp_f), zlx_root, "bak/Zuma.exe");
        zl_path_dirname(tmp_f, pd, sizeof(pd)); assert(zl_mkdir_p(pd));
        assert(write_synthetic_exe(tmp_f, false));
        zl_path_join(tmp_f, sizeof(tmp_f), zlx_root, "bak/levels/levels.xml");
        zl_path_dirname(tmp_f, pd, sizeof(pd)); assert(zl_mkdir_p(pd));
        assert(zl_write_bytes(tmp_f, k_van_lvl, strlen(k_van_lvl)));
        zl_path_join(tmp_f, sizeof(tmp_f), zlx_root, "bak/images/menubar.jpg");
        zl_path_dirname(tmp_f, pd, sizeof(pd)); assert(zl_mkdir_p(pd));
        assert(zl_write_bytes(tmp_f, "VAN_MB_JPG", 10));
        zl_path_join(tmp_f, sizeof(tmp_f), zlx_root, "bak/images/_menubar.gif");
        assert(zl_write_bytes(tmp_f, "VAN_MB_MASK", 11));
        /* Plant fake legacy-bug backups that must never be restored into Vanilla root */
        zl_path_join(tmp_f, sizeof(tmp_f), zlx_root, "bak/fonts/NativeAlienExtended16.gif");
        zl_path_dirname(tmp_f, pd, sizeof(pd)); assert(zl_mkdir_p(pd));
        assert(zl_write_bytes(tmp_f, "VAN_NAE16_GIF", 13));
        zl_path_join(tmp_f, sizeof(tmp_f), zlx_root, "bak/fonts/nativealienextended16.png");
        assert(zl_write_bytes(tmp_f, "BAD_BAK_PNG", 11));
        zl_path_join(tmp_f, sizeof(tmp_f), zlx_root, "bak/images/baAccuracyBlack.gif");
        assert(zl_write_bytes(tmp_f, "BAD_BAK_ACC", 11));
        zl_path_join(tmp_f, sizeof(tmp_f), zlx_root, "bak/images/DialogButtonLocked.jpg");
        assert(zl_write_bytes(tmp_f, "BAD_BAK_DLG", 11));
        zl_path_join(tmp_f, sizeof(tmp_f), zlx_root, "bak/.zl_deployed_manifest.txt");
        static const char k_man[] = "images/menubar.png\nimages/menubar.jpg\nimages/_menubar.gif\nfonts/nativealienextended16.png\nimages/baAccuracyBlack.gif\n";
        assert(zl_write_bytes(tmp_f, k_man, strlen(k_man)));

        /* Live ZuLuxer patched state */
        zl_path_join(tmp_f, sizeof(tmp_f), zlx_root, "Zuma.exe");
        assert(write_synthetic_exe(tmp_f, true));
        zl_path_join(tmp_f, sizeof(tmp_f), zlx_root, "modules/zumaluxorport.dll");
        zl_path_dirname(tmp_f, pd, sizeof(pd)); assert(zl_mkdir_p(pd));
        assert(zl_write_bytes(tmp_f, "FAKE_ZLP_DLL", 12));
        zl_path_join(tmp_f, sizeof(tmp_f), zlx_root, "images/menubar.png");
        assert(zl_write_bytes(tmp_f, "LUXOR_MB_PNG", 12));
        zl_path_join(tmp_f, sizeof(tmp_f), zlx_root, "fonts/nativealienextended16.png");
        zl_path_dirname(tmp_f, pd, sizeof(pd)); assert(zl_mkdir_p(pd));
        assert(zl_write_bytes(tmp_f, "LUXOR_NAE16_PNG", 15));
        zl_path_join(tmp_f, sizeof(tmp_f), zlx_root, "images/baAccuracyBlack.gif");
        assert(zl_write_bytes(tmp_f, "LUXOR_ACC_BLK", 13));
        zl_path_join(tmp_f, sizeof(tmp_f), zlx_root, "properties/resources_extra.xml");
        assert(zl_write_bytes(tmp_f, k_lx_rxml, strlen(k_lx_rxml)));
        zl_path_join(tmp_f, sizeof(tmp_f), zlx_root, "sounds/cached_test.wav");
        zl_path_dirname(tmp_f, pd, sizeof(pd)); assert(zl_mkdir_p(pd));
        assert(zl_write_bytes(tmp_f, "STALE_WAV", 9));

        /* 16a. Detection */
        ZlValidationReport rep;
        zl_validate_zuma_dir(zlx_root, &rep);
        assert(rep.state == ZL_STATE_PATCHED_FULL);
        assert(rep.is_zuluxer == true);
        assert(rep.is_lite_patched == false);

        /* 16b. Auto-routed separation */
        assert(zl_migrate_root_to_extras(zlx_root, NULL, NULL, log_cb, NULL));

        /* Root restored cleanly to Vanilla */
        zl_validate_zuma_dir(zlx_root, &rep);
        assert(rep.state == ZL_STATE_VANILLA);
        zl_path_join(tmp_f, sizeof(tmp_f), zlx_root, "sounds/cached_test.wav");
        assert(!zl_file_exists(tmp_f));
        zl_path_join(tmp_f, sizeof(tmp_f), zlx_root, "images/menubar.jpg");
        assert(zl_file_exists(tmp_f));
        zl_path_join(tmp_f, sizeof(tmp_f), zlx_root, "images/_menubar.gif");
        assert(zl_file_exists(tmp_f));
        zl_path_join(tmp_f, sizeof(tmp_f), zlx_root, "images/menubar.png");
        assert(!zl_file_exists(tmp_f));
        zl_path_join(tmp_f, sizeof(tmp_f), zlx_root, "fonts/NativeAlienExtended16.gif");
        assert(zl_file_exists(tmp_f));
        zl_path_join(tmp_f, sizeof(tmp_f), zlx_root, "fonts/nativealienextended16.png");
        assert(!zl_file_exists(tmp_f));
        zl_path_join(tmp_f, sizeof(tmp_f), zlx_root, "images/baAccuracyBlack.gif");
        assert(!zl_file_exists(tmp_f));
        zl_path_join(tmp_f, sizeof(tmp_f), zlx_root, "images/DialogButtonLocked.jpg");
        assert(!zl_file_exists(tmp_f));
        uint8_t *buf = NULL;
        size_t blen = 0;
        zl_path_join(tmp_f, sizeof(tmp_f), zlx_root, "levels/levels.xml");
        assert(zl_read_file_alloc(tmp_f, &buf, &blen, 4096));
        assert(strstr((const char *)buf, "Spiral of Doom") != NULL);
        free(buf);
        zl_path_join(tmp_f, sizeof(tmp_f), zlx_root, "properties/resources.xml");
        assert(zl_read_file_alloc(tmp_f, &buf, &blen, 4096));
        assert(blen == strlen(k_van_res) && memcmp(buf, k_van_res, blen) == 0);
        free(buf);

        /* 16c. Pure-engine extras/patch/ZuLuxer */
        char p_dir[ZL_PATH_MAX], m_dir[ZL_PATH_MAX];
        zl_path_join(p_dir, sizeof(p_dir), zlx_root, "extras/patch/ZuLuxer");
        zl_path_join(m_dir, sizeof(m_dir), zlx_root, "extras/mods/Zuma Luxor Enhanced");
        zl_path_join(tmp_f, sizeof(tmp_f), p_dir, "modules/zumaluxorport.dll"); assert(zl_file_exists(tmp_f));
        zl_path_join(tmp_f, sizeof(tmp_f), p_dir, "properties/layout.xml"); assert(zl_file_exists(tmp_f));
        zl_path_join(tmp_f, sizeof(tmp_f), p_dir, "images"); assert(!zl_dir_exists(tmp_f));
        char p_xml[ZL_PATH_MAX], m_xml[ZL_PATH_MAX], mg_xml[ZL_PATH_MAX];
        zl_path_join(p_xml, sizeof(p_xml), p_dir, "properties/resources_extra.xml");
        assert(zl_read_file_alloc(p_xml, &buf, &blen, 16384));
        assert(strstr((const char *)buf, "BLUE_BALL") == NULL);
        assert(strstr((const char *)buf, "COIN") == NULL);
        assert(strstr((const char *)buf, "ZUMA_BAR_DONE") == NULL);
        assert(strstr((const char *)buf, "BLACK_BALL") != NULL);
        assert(strstr((const char *)buf, "NEXT_BALL") != NULL);
        assert(strstr((const char *)buf, "BLACK_ACCURACY") != NULL);
        free(buf);

        /* 16d. Mod extras/mods/Zuma Luxor Enhanced & required-patch check */
        zl_path_join(tmp_f, sizeof(tmp_f), m_dir, "images/menubar.png"); assert(zl_file_exists(tmp_f));
        zl_path_join(tmp_f, sizeof(tmp_f), m_dir, "fonts/nativealienextended16.png"); assert(zl_file_exists(tmp_f));
        zl_path_join(tmp_f, sizeof(tmp_f), m_dir, "images/baAccuracyBlack.gif"); assert(zl_file_exists(tmp_f));
        zl_path_join(tmp_f, sizeof(tmp_f), m_dir, "levels/levels.xml");
        assert(zl_read_file_alloc(tmp_f, &buf, &blen, 4096));
        assert(strstr((const char *)buf, "Spiral of Nerfetari") != NULL);
        free(buf);
        zl_path_join(m_xml, sizeof(m_xml), m_dir, "properties/resources_extra.xml");
        assert(zl_read_file_alloc(m_xml, &buf, &blen, 16384));
        assert(strstr((const char *)buf, "BLUE_BALL") != NULL);
        assert(strstr((const char *)buf, "BLACK_BALL") != NULL);
        assert(strstr((const char *)buf, "COIN") != NULL);
        assert(strstr((const char *)buf, "ZUMA_BAR_DONE") != NULL);
        free(buf);
        assert(zl_mod_requires_zuluxer(m_dir) == true);
        assert(zl_mod_requires_zucompleluxe(m_dir) == false);

        /* 16e. Merged XML preserves contiguous Mod ball order BLUE..WHITE..BLACK */
        zl_path_join(mg_xml, sizeof(mg_xml), root_tmp, "zlx_merged.xml");
        assert(zl_merge_resources_extra_files(p_xml, m_xml, mg_xml));
        assert(zl_read_file_alloc(mg_xml, &buf, &blen, 16384));
        const char *p_blue  = strstr((const char *)buf, "id=\"BLUE_BALL\"");
        const char *p_white = strstr((const char *)buf, "id=\"WHITE_BALL\"");
        const char *p_black = strstr((const char *)buf, "id=\"BLACK_BALL\"");
        assert(p_blue && p_white && p_black && p_blue < p_white && p_white < p_black);
        assert(strstr((const char *)buf, "alias=\"BALL_END\"") != NULL);
        assert(strstr((const char *)buf, "id=\"COIN\"") != NULL);
        assert(strstr((const char *)buf, "id=\"ZUMA_BAR_DONE\"") != NULL);
        assert(strstr((const char *)buf, "id=\"NEXT_BALL\"") != NULL);
        assert(strstr((const char *)buf, "id=\"BLACK_LIGHT\"") != NULL);
        free(buf);

        /* 16f. POSIX VFS & Win32 staging suppress Vanilla menubar.jpg + _menubar.gif */
        char vfs_out[ZL_PATH_MAX];
        zc_vfs_set_overlay_layers(m_dir, p_dir, "");
        assert(zc_vfs_resolve_file(zlx_root, "images/menubar.png", vfs_out, sizeof(vfs_out)) == 1);
        assert(zc_vfs_resolve_file(zlx_root, "images/menubar.jpg", vfs_out, sizeof(vfs_out)) == 0);
        assert(zc_vfs_resolve_file(zlx_root, "images/_menubar.gif", vfs_out, sizeof(vfs_out)) == 0);
        zc_vfs_set_overlay_layers("", "", "");

        ZlConfig cfg;
        zl_config_defaults(&cfg);
        snprintf(cfg.selected_patch, sizeof(cfg.selected_patch), "ZuLuxer");
        snprintf(cfg.selected_mod, sizeof(cfg.selected_mod), "Zuma Luxor Enhanced");
        ZlLaunchPlan plan;
        assert(zl_prepare_launch_plan(zlx_root, &rep, &cfg, &plan, log_cb, NULL));
        zl_path_join(tmp_f, sizeof(tmp_f), plan.runtime_dir, "images/menubar.png");
        assert(zl_file_exists(tmp_f));
        zl_path_join(tmp_f, sizeof(tmp_f), plan.runtime_dir, "images/menubar.jpg");
        assert(!zl_file_exists(tmp_f));
        zl_path_join(tmp_f, sizeof(tmp_f), plan.runtime_dir, "images/_menubar.gif");
        assert(!zl_file_exists(tmp_f));
        zl_finish_launch_plan(&plan, log_cb, NULL);

        printf("[TEST 16] ZuLuxer detection, separation, delta split, merge order & PNG masking PASSED!\n");
    }

    zl_rm_tree(root_tmp);
    printf("=== ALL CORE TESTS PASSED ===\n");
    return 0;
}

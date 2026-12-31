// On-console copy-only BootMii NAND archive helper.
// Copies nand.bin and keys.bin. Does not read or write console NAND.
//
// Copyright (c) 2026 Syntaxis. SPDX-License-Identifier: MIT

#include "nand_archive.h"

#include <dirent.h>
#include <errno.h>
#include <fat.h>
#include <gccore.h>
#include <ogc/lwp_watchdog.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/statvfs.h>
#include <unistd.h>
#include <wiiuse/wpad.h>

static void *xfb;
static GXRModeObj *rmode;

static int have_loader_stub(void) {
    return *(volatile u32 *)0x80001804 == 0x53545542U && *(volatile u32 *)0x80001808 == 0x48415858U;
}

static void vol_stats(const char *root, unsigned long long *free_b, unsigned long long *total_b) {
    struct statvfs vfs;
    char probe[16];
    *free_b = 0;
    *total_b = 0;
    snprintf(probe, sizeof probe, "%s/", root);
    if (statvfs(probe, &vfs) == 0) {
        *free_b = (unsigned long long)vfs.f_bavail * (unsigned long long)vfs.f_frsize;
        *total_b = (unsigned long long)vfs.f_blocks * (unsigned long long)vfs.f_frsize;
    }
}

static void rm_tree(const char *path) {
    DIR *dir;
    struct dirent *ent;
    struct stat st;
    if (!path || !strstr(path, "nand_verify_")) return;
    if (stat(path, &st) != 0) return;
    if (!S_ISDIR(st.st_mode)) {
        unlink(path);
        return;
    }
    dir = opendir(path);
    if (dir) {
        while ((ent = readdir(dir)) != NULL) {
            char child[NA_PATH_MAX];
            if (strcmp(ent->d_name, ".") == 0 || strcmp(ent->d_name, "..") == 0) continue;
            if (snprintf(child, sizeof child, "%s/%s", path, ent->d_name) < (int)sizeof child) {
                rm_tree(child);
            }
        }
        closedir(dir);
    }
    rmdir(path);
}

static int ensure_dir(const char *path, char *err, size_t err_sz) {
    struct stat st;
    if (stat(path, &st) == 0 && S_ISDIR(st.st_mode)) return 0;
    errno = 0;
    if (mkdir(path, 0777) == 0 || errno == EEXIST) {
        if (stat(path, &st) == 0 && S_ISDIR(st.st_mode)) return 0;
    }
    if (err && err_sz) snprintf(err, err_sz, "mkdir %s errno=%d (%s)", path, errno, strerror(errno));
    return -1;
}

static int write_seeded_file(const char *path, uint32_t seed, size_t total, char *err, size_t err_sz) {
    FILE *f;
    uint8_t *buf;
    size_t chunk = 16384, left = total;
    uint32_t x = seed ? seed : 1u;
    errno = 0;
    f = fopen(path, "wb");
    if (!f) {
        if (err && err_sz) snprintf(err, err_sz, "fopen %s errno=%d (%s)", path, errno, strerror(errno));
        return -1;
    }
    buf = (uint8_t *)malloc(chunk);
    if (!buf) {
        fclose(f);
        if (err && err_sz) snprintf(err, err_sz, "malloc failed");
        return -1;
    }
    while (left > 0) {
        size_t n = left < chunk ? left : chunk;
        for (size_t i = 0; i < n; i++) {
            x ^= x << 13;
            x ^= x >> 17;
            x ^= x << 5;
            buf[i] = (uint8_t)(x & 0xffu);
        }
        errno = 0;
        if (fwrite(buf, 1, n, f) != n) {
            if (err && err_sz) snprintf(err, err_sz, "fwrite %s errno=%d (%s)", path, errno, strerror(errno));
            free(buf);
            fclose(f);
            return -1;
        }
        left -= n;
    }
    free(buf);
    errno = 0;
    if (fflush(f) != 0 || fclose(f) != 0) {
        if (err && err_sz) snprintf(err, err_sz, "fclose %s errno=%d (%s)", path, errno, strerror(errno));
        return -1;
    }
    return 0;
}

static int write_seeded_pair(const char *root, uint32_t nand_seed, uint32_t keys_seed, char *err, size_t err_sz) {
    char nand_p[NA_PATH_MAX], keys_p[NA_PATH_MAX];
    if (err && err_sz) err[0] = '\0';
    if (ensure_dir(root, err, err_sz) != 0) return -1;
    snprintf(nand_p, sizeof nand_p, "%s/nand.bin", root);
    snprintf(keys_p, sizeof keys_p, "%s/keys.bin", root);
    if (write_seeded_file(nand_p, nand_seed, 131072u, err, err_sz) != 0) return -1;
    if (write_seeded_file(keys_p, keys_seed, 1024u, err, err_sz) != 0) return -1;
    return 0;
}

static void vcheck(FILE *logf, int *total, int *failed, int ok, const char *name, const char *detail) {
    (*total)++;
    if (!ok) (*failed)++;
    printf("%s %s%s%s\n", ok ? "PASS" : "FAIL", name, detail && detail[0] ? ": " : "", detail ? detail : "");
    if (logf) {
        fprintf(logf, "check_%s=%s", name, ok ? "PASS" : "FAIL");
        if (detail && detail[0]) fprintf(logf, " (%s)", detail);
        fprintf(logf, "\n");
    }
}

static int run_fat32_verify(void) {
    const char *sd_vroot = "sd:/wai/nand_verify_sd";
    const char *usb_vroot = "usb:/wai/nand_verify_usb";
    unsigned long long sd_free = 0, sd_tot = 0, usb_free = 0, usb_tot = 0;
    int sd_ok, usb_ok, total = 0, failed = 0;
    NaConfig cfg, cfg_full;
    NaResult res;
    char golden_sha[NA_HASH_HEX] = "", sha_a[NA_HASH_HEX] = "", sha_b[NA_HASH_HEX] = "";
    char pbuf[NA_PATH_MAX], io_err[160] = "";
    FILE *logf;
    u64 t0 = gettime();

    printf("Running physical FAT32 SD/USB verification...\n");
    sd_ok = na_volume_mounted("sd:");
    usb_ok = na_volume_mounted("usb:");
    if (sd_ok) vol_stats("sd:", &sd_free, &sd_tot);
    if (usb_ok) vol_stats("usb:", &usb_free, &usb_tot);

    mkdir("sd:/wai", 0777);
    logf = fopen("sd:/wai/nand_verify.log", "wb");
    if (logf) {
        fprintf(logf, "suite=er-041-fat32-verify\n");
        fprintf(logf, "sd_mounted=%d\n", sd_ok);
        fprintf(logf, "sd_free_bytes=%llu\n", sd_free);
        fprintf(logf, "sd_total_bytes=%llu\n", sd_tot);
        fprintf(logf, "sd_real_pair_present=%d\n", na_pair_present("sd:"));
        fprintf(logf, "sd_real_golden_present=%d\n", na_golden_ready("sd:"));
        fprintf(logf, "usb_mounted=%d\n", usb_ok);
        fprintf(logf, "usb_free_bytes=%llu\n", usb_free);
        fprintf(logf, "usb_total_bytes=%llu\n", usb_tot);
        fprintf(logf, "usb_real_pair_present=%d\n", na_pair_present("usb:"));
        fprintf(logf, "usb_real_golden_present=%d\n", na_golden_ready("usb:"));
    }

    if (!sd_ok) {
        vcheck(logf, &total, &failed, 0, "sd_mounted", "front SD not mounted");
        goto done;
    }
    vcheck(logf, &total, &failed, 1, "sd_mounted", "front FAT32 SD mounted");

    rm_tree("sd:/wai/.nand_verify_sd");
    rm_tree(sd_vroot);
    if (usb_ok) {
        rm_tree("usb:/wai/.nand_verify_usb");
        rm_tree(usb_vroot);
    }

    na_config_default(&cfg);
    cfg.fixture = 1;
    cfg.min_free = 1024u * 1024u;
    snprintf(cfg.today, sizeof cfg.today, "2026-12-31");
    cfg_full = cfg;
    cfg_full.min_free = ~(uint64_t)0;

    {
        int ok = write_seeded_pair(sd_vroot, 0x11111111u, 0xAAAA0001u, io_err, sizeof io_err) == 0;
        vcheck(logf, &total, &failed, ok, "sd_seed_pair_1", ok ? "131072 B nand + 1024 B keys" : io_err);
    }
    snprintf(pbuf, sizeof pbuf, "%s/nand.bin", sd_vroot);
    golden_sha[0] = '\0';
    vcheck(logf, &total, &failed, na_sha256_file(pbuf, golden_sha) == 0, "sd_source_sha256", golden_sha);

    {
        int ok = na_archive_dests(sd_vroot, sd_vroot, usb_vroot, NA_DEST_SD, "4.3U", &cfg, &res) == 0 &&
                 strstr(res.dest, "/golden") != NULL && strcmp(res.nand_sha256, golden_sha) == 0;
        vcheck(logf, &total, &failed, ok, "sd_archive_golden", ok ? res.dest : res.error);
    }

    {
        int ok = write_seeded_pair(sd_vroot, 0x22222222u, 0xAAAA0001u, io_err, sizeof io_err) == 0 &&
                 na_archive_dests(sd_vroot, sd_vroot, usb_vroot, NA_DEST_SD, "4.3U", &cfg, &res) == 0 &&
                 strstr(res.dest, "2026-12-31-4.3U") != NULL;
        vcheck(logf, &total, &failed, ok, "sd_archive_dated", ok ? res.dest : (io_err[0] ? io_err : res.error));
    }

    snprintf(pbuf, sizeof pbuf, "%s/wai/nand-archive/golden/nand.bin", sd_vroot);
    sha_a[0] = '\0';
    vcheck(logf, &total, &failed, na_sha256_file(pbuf, sha_a) == 0 && strcmp(sha_a, golden_sha) == 0,
           "sd_golden_immutable", sha_a);

    {
        int ok = write_seeded_pair(sd_vroot, 0x33333333u, 0xAAAA0001u, io_err, sizeof io_err) == 0 &&
                 na_restore(sd_vroot, "golden", &cfg, &res) == 0 && res.archived_current[0] != '\0';
        vcheck(logf, &total, &failed, ok, "sd_restore_staging",
               ok ? res.archived_current : (io_err[0] ? io_err : res.error));
    }

    snprintf(pbuf, sizeof pbuf, "%s/nand.bin", sd_vroot);
    sha_a[0] = '\0';
    vcheck(logf, &total, &failed, na_sha256_file(pbuf, sha_a) == 0 && strcmp(sha_a, golden_sha) == 0,
           "sd_restore_readback_sha256", sha_a);

    snprintf(pbuf, sizeof pbuf, "%s/wai/nand-archive/2026-12-31-full", sd_vroot);
    vcheck(logf, &total, &failed,
           na_archive_dests(sd_vroot, sd_vroot, usb_vroot, NA_DEST_SD, "full", &cfg_full, &res) != 0 &&
               access(pbuf, F_OK) != 0,
           "sd_fail_closed_free_space", res.error);

    if (usb_ok) {
        char src_found[NA_PATH_MAX] = "";
        int usb_dir_ok = ensure_dir("usb:/wai", io_err, sizeof io_err) == 0 &&
                         ensure_dir(usb_vroot, io_err, sizeof io_err) == 0;
        vcheck(logf, &total, &failed, usb_dir_ok, "usb_mounted",
               usb_dir_ok ? "Wii USB FAT32 storage mounted and writable" : io_err);

        {
            int ok = usb_dir_ok &&
                     na_archive_dests(sd_vroot, sd_vroot, usb_vroot, NA_DEST_USB, "4.3U", &cfg, &res) == 0 &&
                     strstr(res.dest, "/golden") != NULL && strcmp(res.nand_sha256, golden_sha) == 0;
            vcheck(logf, &total, &failed, ok, "usb_only_golden", ok ? res.dest : (usb_dir_ok ? res.error : io_err));
        }

        {
            int ok = usb_dir_ok &&
                     write_seeded_pair(sd_vroot, 0x44444444u, 0xAAAA0001u, io_err, sizeof io_err) == 0 &&
                     na_archive_dests(sd_vroot, sd_vroot, usb_vroot, NA_DEST_SD | NA_DEST_USB, "dual", &cfg, &res) == 0;
            vcheck(logf, &total, &failed, ok, "dual_sd_and_usb_archive",
                   ok ? res.dest : (io_err[0] ? io_err : res.error));
        }

        sha_a[0] = sha_b[0] = '\0';
        snprintf(pbuf, sizeof pbuf, "%s/wai/nand-archive/2026-12-31-dual/nand.bin", sd_vroot);
        int ok_sd = na_sha256_file(pbuf, sha_a) == 0;
        snprintf(pbuf, sizeof pbuf, "%s/wai/nand-archive/2026-12-31-dual/nand.bin", usb_vroot);
        int ok_usb = na_sha256_file(pbuf, sha_b) == 0;
        vcheck(logf, &total, &failed, ok_sd && ok_usb && strcmp(sha_a, sha_b) == 0 && strcmp(sha_a, res.nand_sha256) == 0,
               "dual_sd_usb_sha256_match", ok_usb ? sha_b : "missing USB dual archive file");

        sha_a[0] = '\0';
        snprintf(pbuf, sizeof pbuf, "%s/wai/nand-archive/golden/nand.bin", usb_vroot);
        vcheck(logf, &total, &failed, na_sha256_file(pbuf, sha_a) == 0 && strcmp(sha_a, golden_sha) == 0,
               "usb_golden_immutable", sha_a[0] ? sha_a : "missing USB golden file");

        snprintf(pbuf, sizeof pbuf, "%s/wai/nand-archive/2026-12-31-atomic-full", sd_vroot);
        vcheck(logf, &total, &failed,
               na_archive_dests(sd_vroot, sd_vroot, usb_vroot, NA_DEST_SD | NA_DEST_USB, "atomic-full", &cfg_full, &res) != 0 &&
                   access(pbuf, F_OK) != 0,
               "dual_fail_closed_atomic_preflight", res.error);

        {
            int ok = usb_dir_ok &&
                     write_seeded_pair(usb_vroot, 0x55555555u, 0xBBBB0002u, io_err, sizeof io_err) == 0 &&
                     na_find_source("sd:/wai/.no_such_sd", usb_vroot, src_found, sizeof src_found) == 0 &&
                     strcmp(src_found, usb_vroot) == 0;
            vcheck(logf, &total, &failed, ok, "usb_source_fallback", ok ? src_found : io_err);
        }
    } else {
        snprintf(pbuf, sizeof pbuf, "%s/wai/nand-archive/2026-12-31-atomic-nousb", sd_vroot);
        vcheck(logf, &total, &failed,
               na_archive_dests(sd_vroot, sd_vroot, "usb:", NA_DEST_SD | NA_DEST_USB, "atomic-nousb", &cfg, &res) != 0 &&
                   access(pbuf, F_OK) != 0,
               "unmounted_usb_fail_closed_atomic", res.error);
    }

    rm_tree(sd_vroot);
    if (usb_ok) rm_tree(usb_vroot);
    vcheck(logf, &total, &failed,
           access(sd_vroot, F_OK) != 0 && (!usb_ok || access(usb_vroot, F_OK) != 0),
           "sandbox_cleanup", "removed nand_verify_*");

done:
    if (logf) {
        fprintf(logf, "checks_total=%d\n", total);
        fprintf(logf, "checks_failed=%d\n", failed);
        fprintf(logf, "elapsed_ms=%u\n", (unsigned)ticks_to_millisecs(diff_ticks(t0, gettime())));
        fprintf(logf, "verdict=%s\n", failed == 0 && total > 0 ? "PASS" : "FAIL");
        fflush(logf);
        fsync(fileno(logf));
        fclose(logf);
    }
    printf("\nFAT32 VERIFY %s (%d/%d passed)\n", failed == 0 && total > 0 ? "PASS" : "FAIL", total - failed, total);
    fatUnmount("sd");
    fatUnmount("sd:");
    if (usb_ok) {
        fatUnmount("usb");
        fatUnmount("usb:");
    }
    for (int i = 0; i < 90; i++) VIDEO_WaitVSync();
    if (have_loader_stub()) exit(0);
    return failed ? 1 : 0;
}

static void wait_home(void) {
    printf("\nPress HOME to exit.\n");
    while (1) {
        WPAD_ScanPads();
        if (WPAD_ButtonsDown(0) & WPAD_BUTTON_HOME) break;
        VIDEO_WaitVSync();
    }
}

static int wait_confirm(const char *prompt) {
    printf("%s\n", prompt);
    printf("A = continue    B = cancel\n");
    while (1) {
        u32 down;
        WPAD_ScanPads();
        down = WPAD_ButtonsDown(0);
        if (down & WPAD_BUTTON_A) return 1;
        if (down & (WPAD_BUTTON_B | WPAD_BUTTON_HOME)) return 0;
        VIDEO_WaitVSync();
    }
}

static void print_dests(unsigned dests) {
    printf("Destinations: %s%s%s\n",
           (dests & NA_DEST_SD) ? "SD" : "",
           ((dests & NA_DEST_SD) && (dests & NA_DEST_USB)) ? " and " : "",
           (dests & NA_DEST_USB) ? "USB" : (!(dests & NA_DEST_SD) ? "none" : ""));
}

int main(int argc, char **argv) {
    NaConfig cfg;
    NaResult res;
    char src[8];
    unsigned dests = 0;
    int verify_mode = 0;

    for (int i = 0; i < argc; i++) {
        if (argv[i] && strcmp(argv[i], "--verify-fat32") == 0) verify_mode = 1;
    }

    VIDEO_Init();
    WPAD_Init();
    rmode = VIDEO_GetPreferredMode(NULL);
    xfb = MEM_K0_TO_K1(SYS_AllocateFramebuffer(rmode));
    console_init(xfb, 20, 20, rmode->fbWidth, rmode->xfbHeight, rmode->fbWidth * VI_DISPLAY_PIX_SZ);
    VIDEO_Configure(rmode);
    VIDEO_SetNextFramebuffer(xfb);
    VIDEO_SetBlack(FALSE);
    VIDEO_Flush();
    VIDEO_WaitVSync();
    if (rmode->viTVMode & VI_NON_INTERLACE) VIDEO_WaitVSync();

    printf("NAND archive vault\n");
    printf("Copies BootMii nand.bin and keys.bin.\n");
    printf("Console NAND is not read or written.\n\n");

    if (!fatInitDefault()) {
        printf("ERROR: storage mount failed.\n");
        if (verify_mode) {
            for (int i = 0; i < 120; i++) VIDEO_WaitVSync();
            if (have_loader_stub()) exit(0);
            return 1;
        }
        wait_home();
        return 1;
    }
    if (verify_mode) {
        return run_fat32_verify();
    }
    if (na_volume_mounted("sd:")) dests |= NA_DEST_SD;
    if (na_volume_mounted("usb:")) dests |= NA_DEST_USB;
    if (na_find_source("sd:", "usb:", src, sizeof src) == 0) printf("Source pair: %s/nand.bin\n", src);
    else printf("Source pair: missing on SD and USB\n");
    printf("SD mounted: %s\n", na_volume_mounted("sd:") ? "yes" : "no");
    printf("USB mounted: %s\n", na_volume_mounted("usb:") ? "yes" : "no");
    print_dests(dests);
    printf("golden on SD: %s\n", na_golden_ready("sd:") ? "yes" : "no");
    printf("golden on USB: %s\n\n", na_golden_ready("usb:") ? "yes" : "no");

    na_config_default(&cfg);
    printf("Left = toggle SD destination\n");
    printf("Right = toggle USB destination\n");
    printf("A = archive to the selected volumes\n");
    printf("1 = restore golden/ to SD root\n");
    printf("HOME = exit\n");

    while (1) {
        u32 down;
        WPAD_ScanPads();
        down = WPAD_ButtonsDown(0);
        if (down & WPAD_BUTTON_HOME) break;
        if (down & WPAD_BUTTON_LEFT) {
            dests ^= NA_DEST_SD;
            print_dests(dests);
        } else if (down & WPAD_BUTTON_RIGHT) {
            dests ^= NA_DEST_USB;
            print_dests(dests);
        } else if (down & WPAD_BUTTON_A) {
            if (!dests) {
                printf("Select SD, USB, or both.\n");
            } else if (na_find_source("sd:", "usb:", src, sizeof src) != 0) {
                printf("ERROR: missing nand.bin and keys.bin\n");
            } else if (!wait_confirm("Copy current nand.bin and keys.bin to the selected volumes?")) {
                printf("Archive cancelled.\n");
            } else if (na_archive_dests(src, "sd:", "usb:", dests, "4.3U", &cfg, &res) == 0) {
                printf("Archived to %s\n", res.dest);
                printf("nand SHA-256 %s\n", res.nand_sha256);
            } else {
                printf("ERROR: %s\n", res.error);
            }
        } else if (down & WPAD_BUTTON_1) {
            if (!wait_confirm("Restore golden/ to SD-root nand.bin and keys.bin?")) {
                printf("Restore cancelled.\n");
            } else if (na_restore("sd:", "golden", &cfg, &res) == 0) {
                printf("Restored golden/ to SD root.\n");
                if (res.archived_current[0]) printf("Previous root pair saved at %s\n", res.archived_current);
            } else {
                printf("ERROR: %s\n", res.error);
            }
        }
        VIDEO_WaitVSync();
    }
    return 0;
}

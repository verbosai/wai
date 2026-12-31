// Host selftest for the copy-only NAND archive vault.
//
// Copyright (c) 2026 Syntaxis. SPDX-License-Identifier: MIT

#define _DEFAULT_SOURCE
#include "nand_archive.h"

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

static int g_fail;

static void check(int ok, const char *msg) {
    if (ok) printf("PASS %s\n", msg);
    else {
        g_fail++;
        printf("FAIL %s\n", msg);
    }
}

static int write_file(const char *path, const char *text) {
    FILE *f = fopen(path, "wb");
    if (!f) return -1;
    if (fwrite(text, 1, strlen(text), f) != strlen(text)) {
        fclose(f);
        return -1;
    }
    return fclose(f) == 0 ? 0 : -1;
}

static int write_pair(const char *root, const char *nand, const char *keys) {
    char nand_path[256], keys_path[256];
    snprintf(nand_path, sizeof nand_path, "%s/nand.bin", root);
    snprintf(keys_path, sizeof keys_path, "%s/keys.bin", root);
    return write_file(nand_path, nand) == 0 && write_file(keys_path, keys) == 0 ? 0 : -1;
}

static int read_file(const char *path, char *buf, size_t buf_sz) {
    FILE *f = fopen(path, "rb");
    size_t n;
    if (!f) return -1;
    n = fread(buf, 1, buf_sz - 1, f);
    buf[n] = '\0';
    fclose(f);
    return 0;
}

int main(void) {
    char tmpl[] = "/tmp/nand-archive-XXXXXX";
    char sd[256], usb[256], golden_nand[320], root_nand[320], hash_before[NA_HASH_HEX], hash_after[NA_HASH_HEX];
    char body[64];
    NaConfig cfg;
    NaResult res;
    if (!mkdtemp(tmpl)) {
        perror("mkdtemp");
        return 1;
    }
    snprintf(sd, sizeof sd, "%s/sd", tmpl);
    snprintf(usb, sizeof usb, "%s/usb", tmpl);
    mkdir(sd, 0777);
    mkdir(usb, 0777);
    na_config_default(&cfg);
    cfg.fixture = 1;
    cfg.min_free = 1;
    snprintf(cfg.today, sizeof cfg.today, "2026-12-31");

    check(write_pair(sd, "NAND-DUMP-ONE", "KEYS-ONE") == 0, "write first fixture pair");
    check(na_archive(sd, "4.3U", &cfg, &res) == 0, "first archive succeeds");
    check(strstr(res.dest, "/golden") != NULL, "first archive lands in golden/");
    snprintf(golden_nand, sizeof golden_nand, "%s/wai/nand-archive/golden/nand.bin", sd);
    check(na_sha256_file(golden_nand, hash_before) == 0, "hash golden nand.bin");

    check(write_pair(sd, "NAND-DUMP-TWO", "KEYS-ONE") == 0, "write second fixture pair");
    check(na_archive(sd, "4.3U", &cfg, &res) == 0, "second archive succeeds");
    check(strstr(res.dest, "2026-12-31-4.3U") != NULL, "second archive uses dated folder");
    check(na_sha256_file(golden_nand, hash_after) == 0 && strcmp(hash_before, hash_after) == 0,
          "golden/ survives a later root dump");

    check(write_pair(sd, "NAND-DUMP-THREE", "KEYS-ONE") == 0, "write third fixture pair");
    check(na_restore(sd, "golden", &cfg, &res) == 0, "restore golden succeeds");
    snprintf(root_nand, sizeof root_nand, "%s/nand.bin", sd);
    check(read_file(root_nand, body, sizeof body) == 0 && strcmp(body, "NAND-DUMP-ONE") == 0,
          "restore copies golden/ back to SD root");
    check(res.archived_current[0] != '\0', "restore archives the current root pair first");
    check(na_sha256_file(golden_nand, hash_after) == 0 && strcmp(hash_before, hash_after) == 0,
          "golden/ stays unchanged after restore");

    check(na_usb_copy(sd, usb, &cfg, &res) == 0, "USB overflow copy succeeds");
    snprintf(root_nand, sizeof root_nand, "%s/wai/nand-archive/golden/nand.bin", usb);
    check(na_sha256_file(root_nand, hash_after) == 0 && strcmp(hash_before, hash_after) == 0,
          "USB golden/ hash matches SD golden/");

    {
        char src[NA_PATH_MAX], usb_golden[320], sd_dated[320];
        check(na_find_source(sd, usb, src, sizeof src) == 0 && strcmp(src, sd) == 0, "source prefers SD-root pair");
        check(write_pair(sd, "NAND-DUMP-FOUR", "KEYS-ONE") == 0, "write dual-dest fixture pair");
        check(na_archive_dests(sd, sd, usb, NA_DEST_SD | NA_DEST_USB, "4.3U", &cfg, &res) == 0,
              "archive writes both SD and USB");
        snprintf(sd_dated, sizeof sd_dated, "%s/wai/nand-archive/2026-12-31-4.3U-2/nand.bin", sd);
        snprintf(usb_golden, sizeof usb_golden, "%s/wai/nand-archive/golden/nand.bin", usb);
        check(access(sd_dated, F_OK) == 0, "dual dest keeps a dated SD archive");
        check(na_sha256_file(usb_golden, hash_after) == 0, "USB vault still has golden/");
        check(na_archive_dests(sd, sd, usb, NA_DEST_USB, "usb-only", &cfg, &res) == 0, "USB-only archive succeeds");
        check(na_archive_dests(sd, sd, usb, 0, "none", &cfg, &res) != 0, "fail closed when no destination is selected");
        {
            char missing_usb[320], untouched_sd[320], colon_usb[320], colon_golden[360];
            snprintf(missing_usb, sizeof missing_usb, "%s/no-such-usb", tmpl);
            snprintf(untouched_sd, sizeof untouched_sd, "%s/wai/nand-archive/2026-12-31-atomic", sd);
            check(na_archive_dests(sd, sd, missing_usb, NA_DEST_SD | NA_DEST_USB, "atomic", &cfg, &res) != 0,
                  "fail closed when USB destination is missing");
            check(access(untouched_sd, F_OK) != 0, "preflight failure leaves SD untouched");
            snprintf(colon_usb, sizeof colon_usb, "%s/usb:", tmpl);
            mkdir(colon_usb, 0777);
            check(na_archive_dests(sd, sd, colon_usb, NA_DEST_USB, "4.3U", &cfg, &res) == 0 &&
                      strstr(res.dest, "usb:/wai/nand-archive/golden") != NULL,
                  "colon volume root joins with slash before wai/");
            snprintf(colon_golden, sizeof colon_golden, "%s/wai/nand-archive/golden/nand.bin", colon_usb);
            check(na_sha256_file(colon_golden, hash_after) == 0, "colon volume root golden/ readable");
        }
    }

    cfg.min_free = ~(uint64_t)0;
    check(na_archive(sd, "full", &cfg, &res) != 0, "fail closed when free space is below the minimum");

    if (g_fail) {
        printf("SELFTEST FAIL %d\n", g_fail);
        return 1;
    }
    printf("SELFTEST PASS\n");
    return 0;
}

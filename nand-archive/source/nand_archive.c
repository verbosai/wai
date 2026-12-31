// Copy-only BootMii NAND archive vault. FAT file copies only.
//
// Copyright (c) 2026 Syntaxis. SPDX-License-Identifier: MIT

#ifndef __wii__
#define _DEFAULT_SOURCE
#endif

#include "nand_archive.h"

#include <dirent.h>
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/statvfs.h>
#include <time.h>
#include <unistd.h>

#define COPY_BUF 32768

typedef struct {
    uint32_t state[8];
    uint64_t bitcount;
    uint8_t buf[64];
    size_t buflen;
} Sha256Ctx;

static const uint32_t K256[64] = {
    0x428a2f98U,0x71374491U,0xb5c0fbcfU,0xe9b5dba5U,0x3956c25bU,0x59f111f1U,0x923f82a4U,0xab1c5ed5U,
    0xd807aa98U,0x12835b01U,0x243185beU,0x550c7dc3U,0x72be5d74U,0x80deb1feU,0x9bdc06a7U,0xc19bf174U,
    0xe49b69c1U,0xefbe4786U,0x0fc19dc6U,0x240ca1ccU,0x2de92c6fU,0x4a7484aaU,0x5cb0a9dcU,0x76f988daU,
    0x983e5152U,0xa831c66dU,0xb00327c8U,0xbf597fc7U,0xc6e00bf3U,0xd5a79147U,0x06ca6351U,0x14292967U,
    0x27b70a85U,0x2e1b2138U,0x4d2c6dfcU,0x53380d13U,0x650a7354U,0x766a0abbU,0x81c2c92eU,0x92722c85U,
    0xa2bfe8a1U,0xa81a664bU,0xc24b8b70U,0xc76c51a3U,0xd192e819U,0xd6990624U,0xf40e3585U,0x106aa070U,
    0x19a4c116U,0x1e376c08U,0x2748774cU,0x34b0bcb5U,0x391c0cb3U,0x4ed8aa4aU,0x5b9cca4fU,0x682e6ff3U,
    0x748f82eeU,0x78a5636fU,0x84c87814U,0x8cc70208U,0x90befffaU,0xa4506cebU,0xbef9a3f7U,0xc67178f2U
};

static uint32_t rotr32(uint32_t x, unsigned int n) { return (x >> n) | (x << (32U - n)); }

static void sha256_block(Sha256Ctx *c, const uint8_t blk[64]) {
    uint32_t w[64];
    for (int i = 0; i < 16; i++) {
        w[i] = ((uint32_t)blk[i * 4] << 24) | ((uint32_t)blk[i * 4 + 1] << 16) |
               ((uint32_t)blk[i * 4 + 2] << 8) | (uint32_t)blk[i * 4 + 3];
    }
    for (int i = 16; i < 64; i++) {
        uint32_t s0 = rotr32(w[i - 15], 7) ^ rotr32(w[i - 15], 18) ^ (w[i - 15] >> 3);
        uint32_t s1 = rotr32(w[i - 2], 17) ^ rotr32(w[i - 2], 19) ^ (w[i - 2] >> 10);
        w[i] = w[i - 16] + s0 + w[i - 7] + s1;
    }
    uint32_t a = c->state[0], b = c->state[1], d0 = c->state[2], d = c->state[3];
    uint32_t e = c->state[4], f = c->state[5], g = c->state[6], h = c->state[7];
    for (int i = 0; i < 64; i++) {
        uint32_t S1 = rotr32(e, 6) ^ rotr32(e, 11) ^ rotr32(e, 25);
        uint32_t ch = (e & f) ^ ((~e) & g);
        uint32_t t1 = h + S1 + ch + K256[i] + w[i];
        uint32_t S0 = rotr32(a, 2) ^ rotr32(a, 13) ^ rotr32(a, 22);
        uint32_t maj = (a & b) ^ (a & d0) ^ (b & d0);
        uint32_t t2 = S0 + maj;
        h = g; g = f; f = e; e = d + t1;
        d = d0; d0 = b; b = a; a = t1 + t2;
    }
    c->state[0] += a; c->state[1] += b; c->state[2] += d0; c->state[3] += d;
    c->state[4] += e; c->state[5] += f; c->state[6] += g; c->state[7] += h;
}

static void sha256_init(Sha256Ctx *c) {
    c->state[0] = 0x6a09e667U; c->state[1] = 0xbb67ae85U;
    c->state[2] = 0x3c6ef372U; c->state[3] = 0xa54ff53aU;
    c->state[4] = 0x510e527fU; c->state[5] = 0x9b05688cU;
    c->state[6] = 0x1f83d9abU; c->state[7] = 0x5be0cd19U;
    c->bitcount = 0;
    c->buflen = 0;
}

static void sha256_update(Sha256Ctx *c, const void *data, size_t len) {
    const uint8_t *p = (const uint8_t *)data;
    c->bitcount += (uint64_t)len * 8ULL;
    while (len > 0) {
        size_t take = 64U - c->buflen;
        if (take > len) take = len;
        memcpy(c->buf + c->buflen, p, take);
        c->buflen += take;
        p += take;
        len -= take;
        if (c->buflen == 64U) {
            sha256_block(c, c->buf);
            c->buflen = 0;
        }
    }
}

static void sha256_final_hex(Sha256Ctx *c, char out_hex[65]) {
    c->buf[c->buflen++] = 0x80U;
    if (c->buflen > 56U) {
        while (c->buflen < 64U) c->buf[c->buflen++] = 0;
        sha256_block(c, c->buf);
        c->buflen = 0;
    }
    while (c->buflen < 56U) c->buf[c->buflen++] = 0;
    for (int i = 0; i < 8; i++) {
        c->buf[56 + i] = (uint8_t)((c->bitcount >> ((7 - i) * 8)) & 0xffU);
    }
    sha256_block(c, c->buf);
    static const char hex[] = "0123456789abcdef";
    for (int i = 0; i < 8; i++) {
        uint32_t v = c->state[i];
        for (int j = 0; j < 8; j++) {
            out_hex[i * 8 + j] = hex[(v >> ((7 - j) * 4)) & 0xfU];
        }
    }
    out_hex[64] = '\0';
}

static void set_error(NaResult *out, const char *msg) {
    if (!out) return;
    snprintf(out->error, sizeof out->error, "%s", msg ? msg : "archive error");
}

static int join_path(char *dst, size_t dst_sz, const char *a, const char *b) {
    size_t alen;
    if (!dst || !a || !b) return -1;
    alen = strlen(a);
    if (alen > 0 && a[alen - 1] == '/') {
        if (snprintf(dst, dst_sz, "%s%s", a, b) >= (int)dst_sz) return -1;
    } else {
        if (snprintf(dst, dst_sz, "%s/%s", a, b) >= (int)dst_sz) return -1;
    }
    return 0;
}

static int file_size(const char *path, uint64_t *out) {
    struct stat st;
    if (stat(path, &st) != 0 || !S_ISREG(st.st_mode)) return -1;
    *out = (uint64_t)st.st_size;
    return 0;
}

static int is_dir(const char *path) {
    struct stat st;
    return stat(path, &st) == 0 && S_ISDIR(st.st_mode);
}

static int mkdir_one(const char *path) {
    if (is_dir(path)) return 0;
    if (mkdir(path, 0777) == 0 || errno == EEXIST) return is_dir(path) ? 0 : -1;
    return -1;
}

static int mkdir_p(const char *path) {
    char tmp[NA_PATH_MAX];
    size_t n = strlen(path);
    if (n == 0 || n >= sizeof tmp) return -1;
    memcpy(tmp, path, n + 1);
    for (size_t i = 1; i < n; i++) {
        if (tmp[i] == '/') {
            tmp[i] = '\0';
            if (tmp[0] && !(tmp[strlen(tmp) - 1] == ':')) {
                if (mkdir_one(tmp) != 0) return -1;
            }
            tmp[i] = '/';
        }
    }
    return mkdir_one(tmp);
}

static uint64_t free_bytes(const char *path) {
    struct statvfs vfs;
    char probe[NA_PATH_MAX];
    size_t n;
    if (!path || !path[0]) return 0;
    n = strlen(path);
    if (path[n - 1] == ':') {
        if (snprintf(probe, sizeof probe, "%s/", path) >= (int)sizeof probe) return 0;
    } else {
        if (snprintf(probe, sizeof probe, "%s", path) >= (int)sizeof probe) return 0;
    }
    while (statvfs(probe, &vfs) != 0) {
        char *slash = strrchr(probe, '/');
        if (!slash) return 0;
        if (slash == probe || (slash > probe && slash[-1] == ':')) {
            slash[1] = '\0';
            if (statvfs(probe, &vfs) != 0) return 0;
            break;
        }
        *slash = '\0';
    }
    return (uint64_t)vfs.f_bavail * (uint64_t)vfs.f_frsize;
}

int na_sha256_file(const char *path, char out_hex[NA_HASH_HEX]) {
    FILE *f = fopen(path, "rb");
    Sha256Ctx ctx;
    unsigned char fallback[4096];
    unsigned char *heap = NULL, *buf = fallback;
    size_t cap = sizeof fallback, n;
    int err = 0;
    if (!f) return -1;
    heap = (unsigned char *)malloc(COPY_BUF);
    if (heap) {
        buf = heap;
        cap = COPY_BUF;
    }
    sha256_init(&ctx);
    while ((n = fread(buf, 1, cap, f)) > 0) sha256_update(&ctx, buf, n);
    if (ferror(f)) err = -1;
    fclose(f);
    free(heap);
    if (err) return -1;
    sha256_final_hex(&ctx, out_hex);
    return 0;
}

static int copy_file(const char *src, const char *dst) {
    FILE *in = fopen(src, "rb");
    FILE *out;
    unsigned char fallback[4096];
    unsigned char *heap = NULL, *buf = fallback;
    size_t cap = sizeof fallback, n;
    int err = 0;
    if (!in) return -1;
    out = fopen(dst, "wb");
    if (!out) {
        fclose(in);
        return -1;
    }
    heap = (unsigned char *)malloc(COPY_BUF);
    if (heap) {
        buf = heap;
        cap = COPY_BUF;
    }
    while ((n = fread(buf, 1, cap, in)) > 0) {
        if (fwrite(buf, 1, n, out) != n) {
            err = -1;
            break;
        }
    }
    if (ferror(in) || fflush(out) != 0) err = -1;
    fclose(in);
    if (fclose(out) != 0) err = -1;
    free(heap);
    return err;
}

static int verify_copy(const char *src, const char *dst, char out_hex[NA_HASH_HEX]) {
    char src_hex[NA_HASH_HEX];
    char dst_hex[NA_HASH_HEX];
    uint64_t src_sz = 0, dst_sz = 0;
    if (na_sha256_file(src, src_hex) != 0) return -1;
    if (na_sha256_file(dst, dst_hex) != 0) return -1;
    if (strcmp(src_hex, dst_hex) != 0) return -1;
    if (file_size(src, &src_sz) != 0 || file_size(dst, &dst_sz) != 0) return -1;
    if (src_sz != dst_sz) return -1;
    memcpy(out_hex, src_hex, NA_HASH_HEX);
    return 0;
}

static int pair_paths(const char *root, char *nand, char *keys) {
    if (join_path(nand, NA_PATH_MAX, root, "nand.bin") != 0) return -1;
    if (join_path(keys, NA_PATH_MAX, root, "keys.bin") != 0) return -1;
    return 0;
}

int na_pair_present(const char *root) {
    char nand[NA_PATH_MAX], keys[NA_PATH_MAX];
    uint64_t nand_sz = 0, keys_sz = 0;
    if (!root || pair_paths(root, nand, keys) != 0) return 0;
    return file_size(nand, &nand_sz) == 0 && file_size(keys, &keys_sz) == 0;
}

int na_volume_mounted(const char *root) {
    struct stat st;
    char probe[NA_PATH_MAX];
    if (!root || !root[0]) return 0;
    if (snprintf(probe, sizeof probe, "%s/", root) >= (int)sizeof probe) return 0;
    return stat(probe, &st) == 0 || stat(root, &st) == 0;
}

int na_find_source(const char *sd_root, const char *usb_root, char *out, size_t cap) {
    if (!out || cap == 0) return -1;
    out[0] = '\0';
    if (sd_root && na_pair_present(sd_root)) {
        snprintf(out, cap, "%s", sd_root);
        return 0;
    }
    if (usb_root && na_pair_present(usb_root)) {
        snprintf(out, cap, "%s", usb_root);
        return 0;
    }
    return -1;
}

static int require_pair(const char *root, const NaConfig *cfg, uint64_t *nand_sz, uint64_t *keys_sz, NaResult *out) {
    char nand[NA_PATH_MAX], keys[NA_PATH_MAX];
    if (pair_paths(root, nand, keys) != 0) {
        set_error(out, "path too long");
        return -1;
    }
    if (file_size(nand, nand_sz) != 0) {
        set_error(out, "missing nand.bin");
        return -1;
    }
    if (file_size(keys, keys_sz) != 0) {
        set_error(out, "missing keys.bin");
        return -1;
    }
    if (cfg->fixture) {
        if (*nand_sz == 0 || *keys_sz == 0) {
            set_error(out, "fixture files must be non-empty");
            return -1;
        }
        return 0;
    }
    if (*nand_sz != NA_NAND_SIZE && *nand_sz != NA_NAND_SIZE_WITH_KEYS) {
        set_error(out, "nand.bin size is not a BootMii dump");
        return -1;
    }
    if (*keys_sz != NA_KEYS_SIZE) {
        set_error(out, "keys.bin size is not 1024 bytes");
        return -1;
    }
    return 0;
}

static int archive_base(const char *sd_root, char *out) {
    char wai[NA_PATH_MAX];
    if (join_path(wai, sizeof wai, sd_root, "wai") != 0) return -1;
    return join_path(out, NA_PATH_MAX, wai, "nand-archive");
}

int na_golden_ready(const char *sd_root) {
    char base[NA_PATH_MAX], golden[NA_PATH_MAX], nand[NA_PATH_MAX], keys[NA_PATH_MAX];
    uint64_t nand_sz = 0, keys_sz = 0;
    if (archive_base(sd_root, base) != 0) return 0;
    if (join_path(golden, sizeof golden, base, "golden") != 0) return 0;
    if (pair_paths(golden, nand, keys) != 0) return 0;
    return file_size(nand, &nand_sz) == 0 && file_size(keys, &keys_sz) == 0;
}

static int valid_label(const char *label) {
    size_t n;
    if (!label || !label[0]) return 1;
    n = strlen(label);
    if (n > 32) return 0;
    for (size_t i = 0; i < n; i++) {
        char c = label[i];
        if (!((c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') ||
              (c >= '0' && c <= '9') || c == '.' || c == '_' || c == '-')) {
            return 0;
        }
    }
    return 1;
}

static void fill_today(const NaConfig *cfg, char out[16]) {
    time_t now;
    struct tm *tm_now;
    if (cfg->today[0]) {
        snprintf(out, 16, "%s", cfg->today);
        return;
    }
    now = time(NULL);
    tm_now = localtime(&now);
    if (!tm_now || strftime(out, 16, "%Y-%m-%d", tm_now) == 0) {
        snprintf(out, 16, "undated");
    }
}

static int next_archive_dir(const char *sd_root, const char *label, const NaConfig *cfg, char *dest, NaResult *out) {
    char base[NA_PATH_MAX], today[16], stem[64];
    if (archive_base(sd_root, base) != 0) {
        set_error(out, "path too long");
        return -1;
    }
    if (!valid_label(label)) {
        set_error(out, "invalid label");
        return -1;
    }
    if (!na_golden_ready(sd_root)) {
        return join_path(dest, NA_PATH_MAX, base, "golden");
    }
    fill_today(cfg, today);
    if (label && label[0]) snprintf(stem, sizeof stem, "%s-%s", today, label);
    else snprintf(stem, sizeof stem, "%s", today);
    if (join_path(dest, NA_PATH_MAX, base, stem) != 0) {
        set_error(out, "path too long");
        return -1;
    }
    if (!is_dir(dest) && access(dest, F_OK) != 0) return 0;
    for (int i = 2; i < 100; i++) {
        char numbered[80];
        snprintf(numbered, sizeof numbered, "%s-%d", stem, i);
        if (join_path(dest, NA_PATH_MAX, base, numbered) != 0) return -1;
        if (!is_dir(dest) && access(dest, F_OK) != 0) return 0;
    }
    set_error(out, "too many archives for today");
    return -1;
}

static int copy_pair(const char *src_root, const char *dst_root, const NaConfig *cfg, NaResult *out) {
    char src_nand[NA_PATH_MAX], src_keys[NA_PATH_MAX];
    char dst_nand[NA_PATH_MAX], dst_keys[NA_PATH_MAX];
    uint64_t nand_sz = 0, keys_sz = 0;
    if (require_pair(src_root, cfg, &nand_sz, &keys_sz, out) != 0) return -1;
    if (mkdir_p(dst_root) != 0) {
        set_error(out, "cannot create archive folder");
        return -1;
    }
    if (pair_paths(src_root, src_nand, src_keys) != 0 || pair_paths(dst_root, dst_nand, dst_keys) != 0) {
        set_error(out, "path too long");
        return -1;
    }
    if (copy_file(src_nand, dst_nand) != 0 || copy_file(src_keys, dst_keys) != 0) {
        set_error(out, "copy failed");
        return -1;
    }
    if (verify_copy(src_nand, dst_nand, out->nand_sha256) != 0 ||
        verify_copy(src_keys, dst_keys, out->keys_sha256) != 0) {
        set_error(out, "SHA-256 mismatch after copy");
        return -1;
    }
    snprintf(out->dest, sizeof out->dest, "%s", dst_root);
    return 0;
}

void na_config_default(NaConfig *cfg) {
    memset(cfg, 0, sizeof *cfg);
    cfg->min_free = NA_MIN_FREE_BYTES;
}

int na_archive_to(const char *src_root, const char *dest_root, const char *label, const NaConfig *cfg, NaResult *out) {
    uint64_t nand_sz = 0, keys_sz = 0, need, avail;
    char dest[NA_PATH_MAX];
    memset(out, 0, sizeof *out);
    if (!src_root || !dest_root || !na_volume_mounted(dest_root)) {
        set_error(out, "missing archive volume");
        return -1;
    }
    if (require_pair(src_root, cfg, &nand_sz, &keys_sz, out) != 0) return -1;
    if (next_archive_dir(dest_root, label, cfg, dest, out) != 0) return -1;
    need = cfg->min_free;
    if (nand_sz + keys_sz > need) need = nand_sz + keys_sz;
    avail = free_bytes(dest_root);
    if (avail < need) {
        set_error(out, "free space below required minimum");
        return -1;
    }
    return copy_pair(src_root, dest, cfg, out);
}

int na_archive(const char *sd_root, const char *label, const NaConfig *cfg, NaResult *out) {
    return na_archive_to(sd_root, sd_root, label, cfg, out);
}

int na_archive_dests(const char *src_root, const char *sd_root, const char *usb_root, unsigned dests,
                     const char *label, const NaConfig *cfg, NaResult *out) {
    NaResult one;
    uint64_t nand_sz = 0, keys_sz = 0, need;
    char sd_dest[NA_PATH_MAX], usb_dest[NA_PATH_MAX], dests_text[NA_PATH_MAX];
    int wrote = 0;
    memset(out, 0, sizeof *out);
    sd_dest[0] = usb_dest[0] = dests_text[0] = '\0';
    if (!dests) {
        set_error(out, "select SD, USB, or both");
        return -1;
    }
    if (!src_root) {
        set_error(out, "missing source volume");
        return -1;
    }
    if (require_pair(src_root, cfg, &nand_sz, &keys_sz, out) != 0) return -1;
    need = cfg->min_free;
    if (nand_sz + keys_sz > need) need = nand_sz + keys_sz;
    if (dests & NA_DEST_SD) {
        if (!sd_root || !na_volume_mounted(sd_root)) {
            set_error(out, "SD card is not mounted");
            return -1;
        }
        if (next_archive_dir(sd_root, label, cfg, sd_dest, out) != 0) return -1;
        if (free_bytes(sd_root) < need) {
            set_error(out, "SD free space below required minimum");
            return -1;
        }
    }
    if (dests & NA_DEST_USB) {
        if (!usb_root || !na_volume_mounted(usb_root)) {
            set_error(out, "USB storage is not mounted");
            return -1;
        }
        if ((dests & NA_DEST_SD) && strcmp(sd_root, usb_root) == 0) {
            set_error(out, "SD and USB roots must be distinct");
            return -1;
        }
        if (next_archive_dir(usb_root, label, cfg, usb_dest, out) != 0) return -1;
        if (free_bytes(usb_root) < need) {
            set_error(out, "USB free space below required minimum");
            return -1;
        }
    }
    if (dests & NA_DEST_SD) {
        memset(&one, 0, sizeof one);
        if (copy_pair(src_root, sd_dest, cfg, &one) != 0) {
            set_error(out, one.error[0] ? one.error : "SD archive failed");
            return -1;
        }
        memcpy(out->nand_sha256, one.nand_sha256, NA_HASH_HEX);
        memcpy(out->keys_sha256, one.keys_sha256, NA_HASH_HEX);
        snprintf(dests_text, sizeof dests_text, "%s", one.dest);
        wrote++;
    }
    if (dests & NA_DEST_USB) {
        memset(&one, 0, sizeof one);
        if (copy_pair(src_root, usb_dest, cfg, &one) != 0) {
            if (wrote) snprintf(out->dest, sizeof out->dest, "%s", dests_text);
            set_error(out, one.error[0] ? one.error : "USB archive failed");
            return -1;
        }
        memcpy(out->nand_sha256, one.nand_sha256, NA_HASH_HEX);
        memcpy(out->keys_sha256, one.keys_sha256, NA_HASH_HEX);
        if (wrote) {
            char both[NA_PATH_MAX];
            snprintf(both, sizeof both, "%.120s | %.120s", dests_text, one.dest);
            snprintf(dests_text, sizeof dests_text, "%s", both);
        } else {
            snprintf(dests_text, sizeof dests_text, "%s", one.dest);
        }
        wrote++;
    }
    snprintf(out->dest, sizeof out->dest, "%s", dests_text);
    return wrote ? 0 : -1;
}

int na_restore(const char *sd_root, const char *folder, const NaConfig *cfg, NaResult *out) {
    char base[NA_PATH_MAX], src[NA_PATH_MAX], staging[NA_PATH_MAX];
    char src_nand[NA_PATH_MAX], src_keys[NA_PATH_MAX];
    char root_nand[NA_PATH_MAX], root_keys[NA_PATH_MAX];
    uint64_t nand_sz = 0, keys_sz = 0, root_nand_sz = 0, root_keys_sz = 0, need, avail;
    NaResult archived;
    memset(out, 0, sizeof *out);
    if (!folder || !folder[0] || strchr(folder, '/') || strcmp(folder, ".") == 0 || strcmp(folder, "..") == 0) {
        set_error(out, "restore source must be one folder name");
        return -1;
    }
    if (archive_base(sd_root, base) != 0 || join_path(src, sizeof src, base, folder) != 0) {
        set_error(out, "path too long");
        return -1;
    }
    if (require_pair(src, cfg, &nand_sz, &keys_sz, out) != 0) return -1;
    if (pair_paths(sd_root, root_nand, root_keys) != 0) {
        set_error(out, "path too long");
        return -1;
    }
    if (file_size(root_nand, &root_nand_sz) == 0 && file_size(root_keys, &root_keys_sz) == 0) {
        if (na_archive(sd_root, "pre-restore", cfg, &archived) != 0) {
            set_error(out, archived.error[0] ? archived.error : "could not archive current root pair");
            return -1;
        }
        snprintf(out->archived_current, sizeof out->archived_current, "%s", archived.dest);
    }
    need = cfg->min_free;
    if (nand_sz + keys_sz > need) need = nand_sz + keys_sz;
    avail = free_bytes(sd_root);
    if (avail < need) {
        set_error(out, "free space below required minimum");
        return -1;
    }
    if (join_path(staging, sizeof staging, base, ".restore-staging") != 0) {
        set_error(out, "path too long");
        return -1;
    }
    if (copy_pair(src, staging, cfg, out) != 0) return -1;
    if (pair_paths(staging, src_nand, src_keys) != 0) {
        set_error(out, "path too long");
        return -1;
    }
    unlink(root_nand);
    unlink(root_keys);
    if (rename(src_nand, root_nand) != 0 || rename(src_keys, root_keys) != 0) {
        set_error(out, "restore rename failed");
        return -1;
    }
    if (pair_paths(src, src_nand, src_keys) != 0) {
        set_error(out, "path too long");
        return -1;
    }
    if (verify_copy(src_nand, root_nand, out->nand_sha256) != 0 ||
        verify_copy(src_keys, root_keys, out->keys_sha256) != 0) {
        set_error(out, "SHA-256 mismatch after restore");
        return -1;
    }
    snprintf(out->dest, sizeof out->dest, "%s", sd_root);
    return 0;
}

int na_usb_copy(const char *sd_root, const char *usb_root, const NaConfig *cfg, NaResult *out) {
    char src_base[NA_PATH_MAX], dst_base[NA_PATH_MAX];
    DIR *dir;
    struct dirent *ent;
    uint64_t need, avail;
    int copied = 0;
    memset(out, 0, sizeof *out);
    if (archive_base(sd_root, src_base) != 0 || archive_base(usb_root, dst_base) != 0) {
        set_error(out, "path too long");
        return -1;
    }
    if (!is_dir(src_base)) {
        set_error(out, "missing archive tree");
        return -1;
    }
    need = cfg->fixture ? 1 : cfg->min_free;
    avail = free_bytes(usb_root);
    if (avail < need) {
        set_error(out, "USB free space below required minimum");
        return -1;
    }
    if (mkdir_p(dst_base) != 0) {
        set_error(out, "cannot create USB archive folder");
        return -1;
    }
    dir = opendir(src_base);
    if (!dir) {
        set_error(out, "cannot read archive tree");
        return -1;
    }
    while ((ent = readdir(dir)) != NULL) {
        char src_folder[NA_PATH_MAX], dst_folder[NA_PATH_MAX];
        uint64_t nand_sz = 0, keys_sz = 0;
        if (ent->d_name[0] == '.') continue;
        if (join_path(src_folder, sizeof src_folder, src_base, ent->d_name) != 0) continue;
        if (!is_dir(src_folder)) continue;
        if (require_pair(src_folder, cfg, &nand_sz, &keys_sz, out) != 0) {
            closedir(dir);
            return -1;
        }
        if (join_path(dst_folder, sizeof dst_folder, dst_base, ent->d_name) != 0) {
            closedir(dir);
            set_error(out, "path too long");
            return -1;
        }
        if (copy_pair(src_folder, dst_folder, cfg, out) != 0) {
            closedir(dir);
            return -1;
        }
        copied++;
    }
    closedir(dir);
    if (copied == 0) {
        set_error(out, "no archive folders to copy");
        return -1;
    }
    snprintf(out->dest, sizeof out->dest, "%s", dst_base);
    return 0;
}

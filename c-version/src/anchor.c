#include <stdio.h>
#include <string.h>
#include "anchor.h"
#include "sha256.h"
#include "fsutil.h"

#define ANCHOR_MAGIC "CLANCHOR1"

static Hash256 chain_next(const Hash256 *prev, int count, const Hash256 *root) {
    uint8_t cnt[4] = { (uint8_t)(count >> 24), (uint8_t)(count >> 16),
                       (uint8_t)(count >> 8),  (uint8_t)count };
    Sha256Ctx c;
    Hash256 out;
    sha256_init(&c);
    sha256_update(&c, prev->b, 32);
    sha256_update(&c, cnt, 4);
    sha256_update(&c, root->b, 32);
    sha256_final(&c, &out);
    return out;
}

void anchor_init(AnchorLog *log) {
    log->n = 0;
}

Hash256 anchor_head(const AnchorLog *log) {
    Hash256 zero;
    memset(&zero, 0, sizeof(zero));
    return log->n > 0 ? log->cp[log->n - 1].chain : zero;
}

void anchor_append(AnchorLog *log, int count, const Hash256 *root) {
    if (log->n >= MAX_RECORDS) return;
    Hash256 prev = anchor_head(log);
    Checkpoint *c = &log->cp[log->n++];
    c->count = count;
    c->root = *root;
    c->chain = chain_next(&prev, count, root);
}

int anchor_save(const AnchorLog *log, const char *path) {
    char tmp[512];
    snprintf(tmp, sizeof(tmp), "%s.tmp", path);
    FILE *fp = fopen(tmp, "w");
    if (!fp) {
        fprintf(stderr, "  [ERROR] Could not open \"%s\" for writing.\n", tmp);
        return 0;
    }
    int ok = fprintf(fp, "%s\n", ANCHOR_MAGIC) > 0;
    for (int i = 0; ok && i < log->n; i++) {
        char root[65], chain[65];
        hash_to_hex(&log->cp[i].root, root);
        hash_to_hex(&log->cp[i].chain, chain);
        if (fprintf(fp, "%d %s %s\n", log->cp[i].count, root, chain) < 0) ok = 0;
    }
    if (fclose(fp) != 0) ok = 0;
    if (ok && !fs_replace(tmp, path)) ok = 0;
    if (!ok) {
        remove(tmp);
        fprintf(stderr, "  [ERROR] Failed writing anchor log to \"%s\".\n", path);
        return 0;
    }
    return 1;
}

AnchorLoadResult anchor_load(AnchorLog *log, const char *path, int *bad_line) {
    anchor_init(log);
    if (bad_line) *bad_line = 0;
    FILE *fp = fopen(path, "r");
    if (!fp) return ANCHOR_LOAD_MISSING;

    char line[256];
    if (!fgets(line, sizeof(line), fp) || strncmp(line, ANCHOR_MAGIC, strlen(ANCHOR_MAGIC)) != 0) {
        fclose(fp);
        return ANCHOR_LOAD_BAD_FORMAT;
    }

    Hash256 prev;
    memset(&prev, 0, sizeof(prev));
    int lineno = 1, prev_count = 0;
    while (fgets(line, sizeof(line), fp)) {
        lineno++;
        int count;
        char root_hex[80], chain_hex[80];
        if (sscanf(line, "%d %79s %79s", &count, root_hex, chain_hex) != 3 ||
            count <= prev_count || count > MAX_RECORDS || log->n >= MAX_RECORDS) {
            fclose(fp);
            return ANCHOR_LOAD_BAD_FORMAT;
        }
        Hash256 root, chain;
        if (!hash_from_hex(root_hex, &root) || !hash_from_hex(chain_hex, &chain)) {
            fclose(fp);
            return ANCHOR_LOAD_BAD_FORMAT;
        }
        Hash256 expect = chain_next(&prev, count, &root);
        if (!hash_equal(&expect, &chain)) {
            if (bad_line) *bad_line = lineno;
            fclose(fp);
            return ANCHOR_LOAD_CHAIN_BROKEN;
        }
        Checkpoint *c = &log->cp[log->n++];
        c->count = count;
        c->root = root;
        c->chain = chain;
        prev = chain;
        prev_count = count;
    }
    fclose(fp);
    return ANCHOR_LOAD_OK;
}

AnchorCheckResult anchor_check(const AnchorLog *log, const Ledger *ledger, int *lo, int *hi) {
    int prev_count = 0;
    for (int i = 0; i < log->n; i++) {
        const Checkpoint *c = &log->cp[i];
        if (c->count > ledger->record_count) {
            *lo = ledger->record_count;
            *hi = c->count - 1;
            return ANCHOR_CHECK_RECORDS_MISSING;
        }
        Hash256 root = merkle_root_of_prefix(ledger, c->count);
        if (!hash_equal(&root, &c->root)) {
            /* Earlier checkpoints held, so the change is in the records
               this checkpoint added: [prev_count, c->count - 1]. */
            *lo = prev_count;
            *hi = c->count - 1;
            return ANCHOR_CHECK_ALTERED;
        }
        prev_count = c->count;
    }
    if (ledger->record_count > prev_count) {
        *lo = prev_count;
        *hi = ledger->record_count - 1;
        return ANCHOR_CHECK_UNANCHORED;
    }
    return ANCHOR_CHECK_OK;
}

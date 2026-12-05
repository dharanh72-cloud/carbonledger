#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include "merkle.h"
#include "hash.h"
#include "sha256.h"
#include "fsutil.h"

/* --- internal: build a tree bottom-up from an array of leaf hashes ---

   LEAF hash: each leaf's hash IS the record's fingerprint - i.e.
   hash_record() from hash.c, computed fresh from that record's
   current field values (user, action, co2, timestamp). It is NOT
   read from the record's stored record_hash field, which is what
   makes tampering detectable (see merkle_build() below).

   PARENT hash: a parent's hash = SHA-256(0x01 || leftHash || rightHash).
   Concatenating both children's hashes and hashing the result means
   the parent's hash depends on everything beneath it, all the way
   down to every leaf in its subtree.

   WHY ONE CHANGED RECORD CHANGES THE ROOT: because each parent hash
   folds in both children's hashes, a change to any single leaf
   changes that leaf's hash, which changes its parent's hash, which
   changes ITS parent's hash, and so on up to the root. So comparing
   just the root hash against a trusted root is enough to detect a
   tampered record ANYWHERE in the tree - no need to check every
   record individually. */
static MerkleNode *build_from_hashes(const Hash256 *hashes, int count) {
    if (count == 0) return NULL;

    /* create leaf nodes */
    MerkleNode **level = malloc(sizeof(MerkleNode *) * count);
    for (int i = 0; i < count; i++) {
        level[i] = malloc(sizeof(MerkleNode));
        level[i]->hash = hashes[i];
        level[i]->left = level[i]->right = NULL;
        level[i]->lo = level[i]->hi = i;
    }

    int level_size = count;
    while (level_size > 1) {
        int next_size = (level_size + 1) / 2;
        MerkleNode **next_level = malloc(sizeof(MerkleNode *) * next_size);

        for (int i = 0; i < next_size; i++) {
            MerkleNode *l = level[2 * i];
            /* if odd number of nodes, pair the last one with itself */
            MerkleNode *r = (2 * i + 1 < level_size) ? level[2 * i + 1] : level[2 * i];

            MerkleNode *parent = malloc(sizeof(MerkleNode));
            parent->hash = hash_node(&l->hash, &r->hash);
            parent->left = l;
            parent->right = r;
            parent->lo = l->lo;
            parent->hi = r->hi;
            next_level[i] = parent;
        }
        free(level);
        level = next_level;
        level_size = next_size;
    }

    MerkleNode *root = level[0];
    free(level);
    return root;
}

void ledger_init(Ledger *ledger) {
    ledger->record_count = 0;
    ledger->root = NULL;
}

Hash256 merkle_build(Ledger *ledger) {
    Hash256 zero;
    memset(&zero, 0, sizeof(zero));
    if (ledger->record_count == 0) {
        merkle_free(ledger->root);
        ledger->root = NULL;
        return zero;
    }

    /* IMPORTANT: recompute each leaf hash fresh from the record's current
       field values (not the stored record_hash field). This is what makes
       tampering detectable - if a field like co2_saved is edited directly
       in memory/disk, the freshly computed hash will no longer match the
       old stored one, and the root hash will change. */
    Hash256 hashes[MAX_RECORDS];
    for (int i = 0; i < ledger->record_count; i++)
        hashes[i] = hash_record(&ledger->records[i]);

    merkle_free(ledger->root);
    ledger->root = build_from_hashes(hashes, ledger->record_count);
    return ledger->root->hash;
}

Hash256 merkle_root_of_prefix(const Ledger *ledger, int count) {
    Hash256 zero;
    memset(&zero, 0, sizeof(zero));
    if (count <= 0 || count > ledger->record_count) return zero;
    Hash256 hashes[MAX_RECORDS];
    for (int i = 0; i < count; i++)
        hashes[i] = hash_record(&ledger->records[i]);
    MerkleNode *root = build_from_hashes(hashes, count);
    Hash256 out = root->hash;
    merkle_free(root);
    return out;
}

Hash256 ledger_commit(Ledger *ledger, Record r) {
    r.record_hash = hash_record(&r);
    ledger->records[ledger->record_count++] = r;
    return merkle_build(ledger);
}

int ledger_verify(Ledger *ledger, const Hash256 *trusted_root) {
    Hash256 current_root = merkle_build(ledger);
    return hash_equal(&current_root, trusted_root);
}

/* Walks two trees (trusted snapshot vs recomputed) together.
   Only descends into branches whose hashes differ - O(log n) instead
   of O(n) record-by-record comparison. */
/* --- Tamper localization ---
   Walks the TRUSTED tree and the freshly-recomputed CURRENT tree in
   lockstep, one level at a time, starting from both roots.

   Key idea: a node's hash is a function of everything below it (see
   build_from_hashes()). So if trusted->hash == current->hash for a
   given node, EVERY record under that subtree is guaranteed unchanged
   - we can skip the whole subtree without looking at it.

   If the hashes differ, the tampered record must be somewhere under
   this node, so we recurse into both children (each covering half the
   remaining [lo, hi] record range) and repeat. This halves the search
   space at every level, so a single tampered leaf is found in
   O(log n) node visits instead of O(n) record-by-record comparison.

   [lo, hi] tracks which record-index range the current node covers;
   when lo == hi we've narrowed it down to exactly one record - that's
   the tampered one, so we record its index. */
static void locate_tamper(MerkleNode *trusted, MerkleNode *current,
                           int *out_indices, int *out_count) {
    if (trusted == NULL || current == NULL) return;

    if (hash_equal(&trusted->hash, &current->hash)) return; /* this whole branch is fine */

    /* Each node stores the record range [lo, hi] it covers. Using the stored
       range (instead of splitting [lo, hi] at the midpoint) keeps indices
       correct when the ledger size is not a power of two, because the tree
       is built by pairing nodes bottom-up, so left and right subtrees are
       not always equal halves. */
    if (trusted->lo == trusted->hi) {
        out_indices[(*out_count)++] = trusted->lo;
        return;
    }

    locate_tamper(trusted->left, current->left, out_indices, out_count);
    /* an unpaired node is paired with itself: descend into it only once */
    if (trusted->right != trusted->left)
        locate_tamper(trusted->right, current->right, out_indices, out_count);
}

void ledger_find_tampered(Ledger *ledger, const Hash256 *trusted_root) {
    /* Rebuild "trusted" tree from the hashes ledger currently thinks are
       correct is not possible after tampering in-place, so in real use
       the trusted tree must be kept from the last verified snapshot.
       Here we demonstrate by rebuilding current tree and walking against
       the last known-good root's stored structure. */
    Hash256 current_root = merkle_build(ledger);
    if (hash_equal(&current_root, trusted_root)) {
        printf("  -> No tampering found.\n");
        return;
    }
    char want[65], got[65];
    hash_to_hex(trusted_root, want);
    hash_to_hex(&current_root, got);
    printf("  -> Root mismatch! Expected %.16s..., got %.16s...\n", want, got);
    printf("  -> (Use ledger_find_tampered_against snapshot for exact index)\n");
}

/* Proper version: compare against an explicit trusted snapshot tree */
int ledger_find_tampered_against(Ledger *ledger, MerkleNode *trusted_root_node, int *out_indices) {
    MerkleNode *current_root = build_from_hashes_from_ledger(ledger);
    int count = 0;
    locate_tamper(trusted_root_node, current_root, out_indices, &count);
    merkle_free(current_root);
    return count;
}

MerkleNode *build_from_hashes_from_ledger(Ledger *ledger) {
    Hash256 hashes[MAX_RECORDS];
    for (int i = 0; i < ledger->record_count; i++)
        hashes[i] = hash_record(&ledger->records[i]); /* recompute fresh, catches edits */
    return build_from_hashes(hashes, ledger->record_count);
}

void merkle_free(MerkleNode *node) {
    if (!node) return;
    if (node->left != node->right) { /* avoid double-free on self-paired leaf */
        merkle_free(node->left);
    }
    merkle_free(node->right);
    free(node);
}

/* ---------------- persistence ---------------- */

/* See merkle.h for the v2 format. Every field is written byte by byte in
   little-endian order, so the file does not depend on struct padding, the
   size of `long`, or the CPU's byte order. We deliberately do NOT persist the
   Merkle tree, AVL registry, or hash table - they are derived state and are
   rebuilt from the records after loading (no pointers are ever serialized). */

#define REC_BYTES (MAX_STR + MAX_STR + 8 + 8 + 32)

static void put_u32(uint8_t *p, uint32_t v) {
    for (int i = 0; i < 4; i++) p[i] = (uint8_t)(v >> (8 * i));
}
static void put_u64(uint8_t *p, uint64_t v) {
    for (int i = 0; i < 8; i++) p[i] = (uint8_t)(v >> (8 * i));
}
static uint32_t get_u32(const uint8_t *p) {
    uint32_t v = 0;
    for (int i = 3; i >= 0; i--) v = (v << 8) | p[i];
    return v;
}
static uint64_t get_u64(const uint8_t *p) {
    uint64_t v = 0;
    for (int i = 7; i >= 0; i--) v = (v << 8) | p[i];
    return v;
}

static void encode_record(const Record *r, uint8_t *out) {
    memset(out, 0, REC_BYTES);
    memcpy(out, r->user_id, MAX_STR);
    memcpy(out + MAX_STR, r->action, MAX_STR);
    uint64_t bits;
    memcpy(&bits, &r->co2_saved, 8);              /* assumes IEEE-754 doubles */
    put_u64(out + 2 * MAX_STR, bits);
    put_u64(out + 2 * MAX_STR + 8, (uint64_t)(int64_t)r->timestamp);
    memcpy(out + 2 * MAX_STR + 16, r->record_hash.b, 32);
}

static void decode_record(const uint8_t *in, Record *r) {
    memcpy(r->user_id, in, MAX_STR);
    memcpy(r->action, in + MAX_STR, MAX_STR);
    r->user_id[MAX_STR - 1] = '\0';               /* never trust the file to terminate strings */
    r->action[MAX_STR - 1] = '\0';
    uint64_t bits = get_u64(in + 2 * MAX_STR);
    memcpy(&r->co2_saved, &bits, 8);
    r->timestamp = (long)(int64_t)get_u64(in + 2 * MAX_STR + 8);
    memcpy(r->record_hash.b, in + 2 * MAX_STR + 16, 32);
}

int ledger_save(const Ledger *ledger, const char *filepath) {
    if (!ledger || !filepath) return 0;

    char tmp[512];
    snprintf(tmp, sizeof(tmp), "%s.tmp", filepath);

    FILE *fp = fopen(tmp, "wb");
    if (!fp) {
        fprintf(stderr, "  [ERROR] Could not open \"%s\" for writing.\n", tmp);
        return 0;
    }

    int ok = 1;
    uint8_t head[8];
    memcpy(head, LEDGER_SAVE_MAGIC, 4);
    put_u32(head + 4, (uint32_t)ledger->record_count);
    if (fwrite(head, 1, 8, fp) != 8) ok = 0;

    uint8_t buf[REC_BYTES];
    for (int i = 0; ok && i < ledger->record_count; i++) {
        encode_record(&ledger->records[i], buf);
        if (fwrite(buf, 1, REC_BYTES, fp) != REC_BYTES) ok = 0;
    }

    if (fclose(fp) != 0) ok = 0;
    if (ok && !fs_replace(tmp, filepath)) ok = 0;

    if (!ok) {
        remove(tmp);
        fprintf(stderr, "  [ERROR] Failed writing ledger to \"%s\".\n", filepath);
        return 0;
    }
    return 1;
}

int ledger_load(Ledger *ledger, const char *filepath) {
    if (!ledger || !filepath) return 0;

    FILE *fp = fopen(filepath, "rb");
    if (!fp) return 0;   /* no save file yet (first run) - not an error */

    uint8_t head[8];
    if (fread(head, 1, 8, fp) != 8) {
        fprintf(stderr, "  [ERROR] \"%s\" is not a valid ledger save file (too short).\n", filepath);
        fclose(fp);
        return -1;
    }
    if (memcmp(head, LEDGER_LEGACY_MAGIC, 4) == 0) {
        fprintf(stderr, "  [ERROR] \"%s\" is a legacy v1 ledger (raw structs, 32/64-bit hashes).\n"
                        "          It cannot be verified by this version and has been left untouched.\n"
                        "          Move it aside to start a fresh ledger.\n", filepath);
        fclose(fp);
        return -1;
    }
    if (memcmp(head, LEDGER_SAVE_MAGIC, 4) != 0) {
        fprintf(stderr, "  [ERROR] \"%s\" is not a valid ledger save file.\n", filepath);
        fclose(fp);
        return -1;
    }

    uint32_t count = get_u32(head + 4);
    if (count > MAX_RECORDS) {
        fprintf(stderr, "  [ERROR] Corrupt ledger save file (invalid record count %u).\n", (unsigned)count);
        fclose(fp);
        return -1;
    }

    uint8_t buf[REC_BYTES];
    for (uint32_t i = 0; i < count; i++) {
        if (fread(buf, 1, REC_BYTES, fp) != REC_BYTES) {
            fprintf(stderr, "  [ERROR] Corrupt ledger save file (truncated records).\n");
            fclose(fp);
            return -1;
        }
        decode_record(buf, &ledger->records[i]);
    }
    fclose(fp);

    ledger->record_count = (int)count;
    ledger->root = NULL; /* caller rebuilds via refresh_trusted_snapshot()/merkle_build() */
    return 1;
}

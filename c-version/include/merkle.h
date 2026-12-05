#ifndef MERKLE_H
#define MERKLE_H

#include "common.h"

#define MAX_RECORDS 1024

typedef struct MerkleNode {
    Hash256 hash;
    struct MerkleNode *left;
    struct MerkleNode *right;
    int lo;   /* first record index covered by this subtree */
    int hi;   /* last record index covered by this subtree  */
} MerkleNode;

typedef struct {
    Record records[MAX_RECORDS];   /* the actual ledger, in commit order */
    int record_count;
    MerkleNode *root;              /* current root of the Merkle tree    */
} Ledger;

void ledger_init(Ledger *ledger);

/* Adds an already-hashed record as the next leaf and rebuilds the tree.
   Returns the new root hash. */
Hash256 ledger_commit(Ledger *ledger, Record r);

/* Rebuilds the Merkle tree from scratch over ledger->records[0..count-1]
   and returns the root hash (all zero for an empty ledger). Used both after
   a commit and during verify. */
Hash256 merkle_build(Ledger *ledger);

/* Root over only the first `count` records, without touching ledger->root.
   Used to check an old checkpoint against the current data. */
Hash256 merkle_root_of_prefix(const Ledger *ledger, int count);

/* Recomputes the tree fresh from stored records and compares to the
   currently trusted root. Returns 1 if the ledger is intact, 0 if tampered. */
int ledger_verify(Ledger *ledger, const Hash256 *trusted_root);

/* If verify fails, this finds and prints the index of the tampered record
   by walking the tree in O(log n) rather than rechecking every record. */
void ledger_find_tampered(Ledger *ledger, const Hash256 *trusted_root);

/* Compares live ledger data against a saved trusted snapshot tree and
   finds the exact record index(es) that were tampered with, in O(log n)
   per mismatched branch rather than O(n) full comparison.
   Writes tampered indices into out_indices (caller-allocated, must hold
   at least ledger->record_count ints) and returns how many were found. */
int ledger_find_tampered_against(Ledger *ledger, MerkleNode *trusted_root_node, int *out_indices);
MerkleNode *build_from_hashes_from_ledger(Ledger *ledger);

void merkle_free(MerkleNode *node);

/* --- Persistence ---
   Saves/loads only the raw records (source of truth). The Merkle tree,
   AVL registry, and duplicate hash table are all cheap to rebuild from
   records on load, so we never serialize pointers/tree structure.

   File format v2 (little-endian, fixed width - identical on every platform):
     "CLD2" | u32 count | count x 176-byte records
     record = user_id[64] | action[64] | f64 co2 (IEEE-754 bits) |
              i64 timestamp | 32-byte record_hash                          */
#define LEDGER_SAVE_MAGIC "CLD2"
#define LEDGER_LEGACY_MAGIC "CLDG"   /* v1: raw structs, not portable */

/* Returns 1 on success, 0 on failure (prints an error message). Writes to a
   temporary file first and renames it into place. */
int ledger_save(const Ledger *ledger, const char *filepath);

/* Returns 1 on success, 0 if there is no file yet, -1 if the file exists but
   cannot be used (corrupt, truncated, wrong magic, legacy v1); a message is
   printed for -1. The file is never modified by a load. On success the ledger
   is initialised; the caller rebuilds registry/hash table/Merkle snapshot. */
int ledger_load(Ledger *ledger, const char *filepath);

#endif

#ifndef HASH_H
#define HASH_H

#include "common.h"

#define HASH_TABLE_SIZE 1024

/* A record's fingerprint = SHA-256 over 0x00 || "user|action|co2|timestamp".
   Used as the Merkle tree leaf. The 0x00 prefix separates leaf hashes from
   internal-node hashes (0x01 prefix), so a leaf can never be passed off as
   an internal node. Includes the timestamp so every ledger entry is unique. */
Hash256 hash_record(const Record *r);

/* Internal Merkle node = SHA-256 over 0x01 || left || right. */
Hash256 hash_node(const Hash256 *left, const Hash256 *right);

/* Key for (user_id + action) only - used to detect a user claiming credit
   for the exact same action more than once. First 8 bytes of a SHA-256,
   as a fixed-width uint64_t (same value on every platform). */
uint64_t hash_duplicate_key(const char *user_id, const char *action);

/* --- Hash table used purely for O(1) duplicate detection --- */
typedef struct HashNode {
    uint64_t key;               /* duplicate-claim key            */
    struct HashNode *next;      /* chaining for collisions        */
} HashNode;

typedef struct {
    HashNode *buckets[HASH_TABLE_SIZE];
    int count;
} HashTable;

void hash_table_init(HashTable *table);
int  hash_table_contains(HashTable *table, uint64_t key); /* 1 if duplicate */
void hash_table_insert(HashTable *table, uint64_t key);
void hash_table_free(HashTable *table);

#endif

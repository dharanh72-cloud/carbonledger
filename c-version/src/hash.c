#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "hash.h"
#include "sha256.h"

Hash256 hash_record(const Record *r) {
    char buffer[256];
    /* long long + %lld so the text is identical wherever `long` is 32 or 64 bits */
    snprintf(buffer, sizeof(buffer), "%s|%s|%.4f|%lld",
             r->user_id, r->action, r->co2_saved, (long long)r->timestamp);

    Sha256Ctx c;
    uint8_t prefix = 0x00;
    Hash256 out;
    sha256_init(&c);
    sha256_update(&c, &prefix, 1);
    sha256_update(&c, buffer, strlen(buffer));
    sha256_final(&c, &out);
    return out;
}

Hash256 hash_node(const Hash256 *left, const Hash256 *right) {
    Sha256Ctx c;
    uint8_t prefix = 0x01;
    Hash256 out;
    sha256_init(&c);
    sha256_update(&c, &prefix, 1);
    sha256_update(&c, left->b, 32);
    sha256_update(&c, right->b, 32);
    sha256_final(&c, &out);
    return out;
}

uint64_t hash_duplicate_key(const char *user_id, const char *action) {
    char buffer[256];
    snprintf(buffer, sizeof(buffer), "%s|%s", user_id, action);
    Hash256 h;
    sha256(buffer, strlen(buffer), &h);
    uint64_t k = 0;
    for (int i = 0; i < 8; i++)
        k = (k << 8) | h.b[i];
    return k;
}

void hash_table_init(HashTable *table) {
    for (int i = 0; i < HASH_TABLE_SIZE; i++)
        table->buckets[i] = NULL;
    table->count = 0;
}

int hash_table_contains(HashTable *table, uint64_t key) {
    int idx = (int)(key % HASH_TABLE_SIZE);
    HashNode *node = table->buckets[idx];
    while (node) {
        if (node->key == key) return 1;
        node = node->next;
    }
    return 0;
}

void hash_table_insert(HashTable *table, uint64_t key) {
    int idx = (int)(key % HASH_TABLE_SIZE);
    HashNode *node = malloc(sizeof(HashNode));
    node->key = key;
    node->next = table->buckets[idx];   /* insert at head (chaining) */
    table->buckets[idx] = node;
    table->count++;
}

void hash_table_free(HashTable *table) {
    for (int i = 0; i < HASH_TABLE_SIZE; i++) {
        HashNode *node = table->buckets[i];
        while (node) {
            HashNode *tmp = node;
            node = node->next;
            free(tmp);
        }
    }
}

#ifndef COMMON_H
#define COMMON_H

#include <stdint.h>

#define MAX_STR 64

/* A 256-bit digest (SHA-256). Fixed width, so it means the same thing on
   every platform - unlike the old `unsigned long`, which is 32 bits on
   Windows and 64 bits on Linux. */
typedef struct {
    uint8_t b[32];
} Hash256;

/* One logged eco-action = one record in the ledger */
typedef struct {
    char user_id[MAX_STR];      /* who did the action            */
    char action[MAX_STR];       /* e.g. "planted_tree"            */
    double co2_saved;           /* kg of CO2 saved/reduced        */
    long timestamp;             /* unix-style timestamp or batch  */
    Hash256 record_hash;        /* fingerprint of this record     */
} Record;

#endif

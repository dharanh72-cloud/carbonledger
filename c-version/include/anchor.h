#ifndef ANCHOR_H
#define ANCHOR_H

#include "common.h"
#include "merkle.h"

/* Anchor log: a small append-only file kept NEXT TO the ledger. After every
   commit the app records a checkpoint (record count + Merkle root over those
   records), and chains each checkpoint to the previous one:

       chain[k] = SHA-256( chain[k-1] || count[k] (4 bytes, big-endian) || root[k] )

   On the next start the ledger is re-checked against every checkpoint. This is
   what lets the C version notice a record edited, deleted or appended in the
   data file BETWEEN runs - the root is no longer just rebuilt from whatever
   the file happens to contain.

   Limit: someone who rewrites the data file AND recomputes the whole anchor
   log leaves no trace on this machine. The chain head (printed on save) is
   the one value to keep somewhere else; pass it back with --expect-anchor. */

typedef struct {
    int     count;    /* number of records covered by this checkpoint */
    Hash256 root;     /* Merkle root over records[0..count-1]         */
    Hash256 chain;    /* hash chain value up to and including this one */
} Checkpoint;

typedef struct {
    Checkpoint cp[MAX_RECORDS];
    int n;
} AnchorLog;

void anchor_init(AnchorLog *log);

/* Appends a checkpoint (count must be greater than the previous one). */
void anchor_append(AnchorLog *log, int count, const Hash256 *root);

/* Chain head, or all-zero if the log is empty. */
Hash256 anchor_head(const AnchorLog *log);

/* Atomic write. Returns 1 on success, 0 on failure. */
int anchor_save(const AnchorLog *log, const char *path);

typedef enum {
    ANCHOR_LOAD_OK = 1,
    ANCHOR_LOAD_MISSING = 0,
    ANCHOR_LOAD_BAD_FORMAT = -1,   /* unreadable or malformed                  */
    ANCHOR_LOAD_CHAIN_BROKEN = -2  /* a line was edited; *bad_line is its number */
} AnchorLoadResult;

AnchorLoadResult anchor_load(AnchorLog *log, const char *path, int *bad_line);

typedef enum {
    ANCHOR_CHECK_OK = 0,
    ANCHOR_CHECK_ALTERED,        /* a record covered by a checkpoint was changed   */
    ANCHOR_CHECK_RECORDS_MISSING,/* ledger has fewer records than a checkpoint     */
    ANCHOR_CHECK_UNANCHORED      /* ledger has records no checkpoint covers        */
} AnchorCheckResult;

/* Re-checks `ledger` against every checkpoint. For ALTERED, the changed record
   lies in [*lo, *hi] (a single index when lo == hi: checkpoints are written
   one per commit, so the first failing checkpoint pins down the record).
   For RECORDS_MISSING, *lo is the first missing index. For UNANCHORED, *lo is
   the first record no checkpoint covers. */
AnchorCheckResult anchor_check(const AnchorLog *log, const Ledger *ledger, int *lo, int *hi);

#endif

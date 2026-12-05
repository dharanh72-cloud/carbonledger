# CarbonLedger
[![CI](https://github.com/dharanh72-cloud/carbonledger/actions/workflows/ci.yml/badge.svg)](https://github.com/dharanh72-cloud/carbonledger/actions/workflows/ci.yml)

**Live demo:** https://carbonledger-three.vercel.app

A tamper-evident carbon-credit ledger, built to show six data structures and algorithms doing real work on one problem
instead of six toy demos. Log eco-actions, reject duplicate claims, rank contributors, allocate a green-fund budget, and
**prove after the fact whether any record was edited, and which one**.

It exists twice, with the same core logic: a terminal application in **C99** (standard library only) and a browser
dashboard in **React + TypeScript** that runs the same structures client-side with no backend.

![Hero](docs/screenshots/hero.png)

## What it demonstrates

| Problem | Structure | Cost | C | TypeScript |
|---|---|---|---|---|
| Detect a silent edit anywhere in the ledger; locate the record | **Merkle tree** | verify O(n); locate one record O(log n) | `c-version/src/merkle.c` | `web/client/src/lib/dsa/merkle.ts` |
| Sorted per-user registry that survives sorted input | **AVL tree** (LL/RR/LR/RL rotations) | O(log n) insert/update/search | `avl.c` | `avl.ts` |
| Reject a duplicate claim before it is written | **Hash table**, separate chaining | O(1) average | `hash.c` | `hashTable.ts` |
| Validate and autocomplete action names | **Trie** | O(L) lookup, O(L + matches) autocomplete | `trie.c` | `trie.ts` |
| Top-K contributors without sorting everyone | **Max-heap** | build O(n) (bottom-up heapify), extract O(k log n) | `heap.c` | `maxHeap.ts` |
| Spend a fixed budget on the best projects | **DP, Greedy, Branch & Bound** (0/1 knapsack) | O(n·W) / O(n log n) / pruned search | `knapsack.c` | `knapsack.ts` |

## Results

Measured, reproducible with `cd web && pnpm bench` (full tables in [docs/BENCHMARKS.md](docs/BENCHMARKS.md)):

- **Tamper localisation (TypeScript library):** one edited record among **100,000** is found with **35 node comparisons** instead of scanning 100,000.
- **AVL vs unbalanced BST, sorted keys:** AVL height **17** for 100,000 keys (measured); an unbalanced BST would reach height 100,000 (calculated, since sorted insertion always attaches to the right).
- **Knapsack (web demo data, 6 projects, budget 220):** DP and Branch & Bound save **87 kg CO2**, Greedy only **70 kg** (19.5% worse).
  Branch & Bound visits 22 of 127 tree nodes.

![Tamper detected](docs/screenshots/simulator-tamper-verify.png)

## Run it

**C version**
```bash
cd c-version
make            # builds with -Wall -Wextra
make test       # SHA-256 known-answer tests + 30 end-to-end tests against the real binary
./carbonledger
```
On Windows without `make`: `gcc -Wall -Wextra -Iinclude src/*.c -o carbonledger.exe`, then `.\carbonledger.exe`.
The tests are a bash script, so run them from Git Bash or WSL: `bash tests/smoke.sh ./carbonledger.exe`.

**Web dashboard** (Node 22, pnpm)
```bash
cd web
pnpm install
pnpm dev        # http://localhost:3000
pnpm check      # type check
pnpm test       # 20 unit tests for the data-structure library
pnpm build
```
It is a static app: no backend, no accounts, and the fonts are bundled, so it makes no external requests. Records are saved in the browser's `localStorage` on that machine. Use **Download backup / Restore backup** in the app to
move them. The simulator and the integrity, leaderboard and solver views are computed live by the library above.

## Tests and the bugs they found

CI (`.github/workflows/ci.yml`) builds the C code with warnings as errors, runs the SHA-256 known-answer tests and the C end-to-end suite (30 tests), then type-checks,
tests and builds the web app. The tests are written to catch edge cases: tamper localisation is checked at **every index
for ledger sizes 1 to 8** (C) and for sizes 1, 2, 3, 5, 8, 13, 64 and 100 (TypeScript), DP and Branch & Bound are checked
against brute force on 60 random instances, and SHA-256 is checked against published vectors in both C and TypeScript (and against Node's `crypto`).

Defects found while building this, all fixed:

- **Wrong record reported for non-power-of-two ledgers (C), found by the tests.** Localisation split index ranges at the
  midpoint, but the tree is built by pairing, so halves are not equal. With 5 records, tampering record 3 reported
  record 2. Nodes now store the range they cover.
- **Infinite loop when input ends at the menu (C), found by the tests,** for example Ctrl+D or a closed pipe. It now exits and saves.
- **The same record reported several times (TypeScript), found by the tests,** for unpaired nodes that are paired with themselves.
- **Found by reading the web code:** "DP" and "Branch & Bound" were both plain brute force, the "SHA-256" label sat on a
  32-bit hash, and the simulator printed fixed text. All three are now real implementations whose output is computed.

## Design notes and limitations

- **Where the trust anchor lives (C).** The C app writes an append-only *anchor log* (`carbonledger.anchor`) next to the
  data file: after every commit it records the record count and the Merkle root over those records, each entry
  hash-chained to the previous one. On the next start the data file is re-checked against every checkpoint, so a record
  that was **edited, deleted, or appended** in `carbonledger.dat` between runs is detected, and an edit is pinned to its
  exact index. A ledger that fails the check opens read-only and never overwrites the evidence. What this cannot stop is
  someone who rewrites the data file *and* recomputes the whole anchor log: nothing on the machine remembers the
  original. The chain head printed on save is the one value to keep elsewhere; `./carbonledger --expect-anchor <head>`
  turns that into a check. In the web app each record's leaf hash is stored next to the record in `localStorage`, so
  someone who edits both in DevTools is not detected there.
- **C hashing is SHA-256 and the file format is portable.** The C version used a djb2 hash on `unsigned long` (32 bits on
  Windows, 64 on Linux) and dumped raw structs, so roots and `carbonledger.dat` differed between platforms. It now uses
  its own SHA-256 (checked against NIST test vectors) with fixed-width little-endian fields, domain-separated leaf and
  node hashes, and atomic saves. A golden file in the tests is verified against a root computed independently in Python.
  Files from the old format are refused and left untouched.
- **Anchor log edge cases.** If the data file exists but the anchor log was deleted, the app warns and starts a new chain
  from the current records (they are accepted unverified) unless `--expect-anchor` is given. A crash between writing the
  two files can leave a record with no checkpoint; that is reported as a failed check, not silently accepted.
- **The web app is client-only:** no backend, no accounts, data lives in one browser (about 5 MB of `localStorage`).
- Fixed capacity in C (`MAX_RECORDS`), single user, no locking on the data file.

## Layout

```
c-version/   C99 terminal app: src/, include/, Makefile, tests/smoke.sh
web/         React + Vite + TypeScript dashboard
  client/src/lib/dsa/   the data-structure library (pure TypeScript) and its unit tests
  scripts/bench.ts      benchmarks
docs/        benchmarks and screenshots
```

## Deploy the web app

Import the repo in Vercel and set **Root Directory** to `web`. `web/vercel.json` sets the build command, the output
directory (`dist`) and the single-page-app rewrite.

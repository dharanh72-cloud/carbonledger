#!/bin/bash
# End-to-end tests: drive the real binary through scripted menu sessions.
# Usage: bash tests/smoke.sh ./carbonledger
BIN="$(cd "$(dirname "${1:-./carbonledger}")" && pwd)/$(basename "${1:-./carbonledger}")"
GOLDEN="$(cd "$(dirname "$0")" && pwd)/golden"
WORK="$(mktemp -d)"; cd "$WORK" || exit 1
pass=0; fail=0
ok()  { pass=$((pass+1)); echo "  ok   - $1"; }
bad() { fail=$((fail+1)); echo "  FAIL - $1"; }
run() { rm -f carbonledger.dat carbonledger.anchor; printf "$1" | "$BIN" 2>&1; }
has() { echo "$1" | grep -qF -- "$2"; }

acts=(tree_planted solar_panel_installed led_bulbs_switch bicycle_commute compost_started rainwater_harvesting tree_planted bicycle_commute)
log_n() { local s=""; for ((i=0;i<$1;i++)); do s+="1\\nuser$i\\n${acts[$i]}\\n"; done; echo -n "$s"; }

echo "CarbonLedger smoke tests"

out=$(run "1\nalice\nTree Planted\n1\nbob\nsolar panel installed\n0\n")
has "$out" "[COMMITTED] tree_planted by alice" && ok "logs an action and normalises 'Tree Planted'" || bad "log + normalise case/space"
has "$out" "[COMMITTED] solar_panel_installed by bob" && ok "normalises spaces to underscores" || bad "normalise spaces"

out=$(printf "" | "$BIN" 2>&1 | head -c 20000 | wc -c)
[ "$out" -lt 5000 ] && ok "exits cleanly when input ends at the menu (no infinite loop)" || bad "EOF loop"

out=$(run "1\nalice\ntree_planted\n1\nalice\ntree_planted\n0\n")
has "$out" "duplicate" && ok "rejects a duplicate claim" || bad "duplicate rejection"

out=$(run "1\nalice\nnot_an_action\n0\n")
has "$out" "Unknown action" && ok "rejects an unknown action" || bad "unknown action"

out=$(run "$(log_n 3)0\n")
has "$out" "RR rotation" && ok "AVL rebalances (RR rotation) on sorted input" || bad "AVL rotation"

out=$(run "1\nalice\ntree_planted\n4\n0\n")
has "$out" "OK - ledger intact" && ok "verify passes on an untouched ledger" || bad "verify clean"

# Tamper at every index for several ledger sizes, including non powers of two.
allgood=1
for n in 1 2 3 4 5 6 7 8; do
  for ((idx=0; idx<n; idx++)); do
    out=$(run "$(log_n $n)5\n$idx\n999\n4\n0\n")
    found=$(echo "$out" | grep -E "Record [0-9]+ tampered" | sed -E 's/.*Record ([0-9]+) tampered.*/\1/' | tr '\n' ',')
    [ "$found" = "$idx," ] || { allgood=0; echo "       n=$n tamper=$idx reported [$found]"; }
  done
done
[ $allgood = 1 ] && ok "Merkle localises the exact tampered record (n=1..8, every index)" || bad "tamper localisation"

out=$(run "$(log_n 3)5\n1\n999\n4\n0\n")
has "$out" "Old CO2: 120.0 kg -> New CO2: 999.0 kg" && ok "tamper report shows old and new CO2" || bad "old/new CO2"

out=$(run "1\nalice\ntree_planted\n1\nbob\nsolar_panel_installed\n0\n"; printf "8\n4\n0\n" | "$BIN" 2>&1)
has "$out" "LOADED] 2 record(s) restored" && ok "persists and reloads records" || bad "persistence"

out=$(run "1\\nlow\\nled_bulbs_switch\\n1\\nhigh\\nsolar_panel_installed\\n1\\nmid\\ntree_planted\\n1\\nmid2\\ncompost_started\\n2\\n3\\n0\\n")
order=$(echo "$out" | grep -E "^  #[0-9]" | awk '{print $2}' | tr '\n' ' ')
[ "$order" = "high mid mid2 " ] && ok "leaderboard (heapify build) ranks top 3 correctly" || bad "leaderboard order: [$order]"

out=$(run "6\n150\n0\n")
has "$out" "DP (optimal):      560.0 kg CO2" && ok "knapsack DP optimum = 560 kg at budget 150" || bad "DP"
has "$out" "Greedy:             420.0 kg CO2" && ok "greedy is suboptimal (420 kg)" || bad "greedy"
has "$out" "Branch & Bound:     560.0 kg CO2" && ok "branch and bound matches DP" || bad "B&B"

# ---- persistence: portable format, anchor log, offline tampering ----
# data file layout: 8-byte header, then 176-byte records (co2 is an f64 at offset 128 in a record)
REC=176
poke() { printf "$2" | dd of=carbonledger.dat bs=1 seek="$1" conv=notrunc 2>/dev/null; }

# a golden file written on one machine must verify on any other (fixed-width, SHA-256)
rm -f carbonledger.dat carbonledger.anchor; cp "$GOLDEN"/carbonledger.dat "$GOLDEN"/carbonledger.anchor .
out=$(printf "10\n0\n" | "$BIN" 2>&1)
has "$out" "[VERIFIED] 3 record(s) match 3 anchored checkpoint(s)" && ok "golden v2 file loads and verifies (portable format)" || bad "golden load"
has "$out" "a9caaf9f19c41dcd1929efa6bd90ddc2be2fd9d48938d2976f05015c4c69752d" && ok "golden Merkle root equals the value computed independently in Python" || bad "golden root"

# clean restart
run "$(log_n 3)0\n" >/dev/null
out=$(printf "4\n0\n" | "$BIN" 2>&1)
has "$out" "[VERIFIED] 3 record(s)" && has "$out" "OK - ledger intact" && ok "restart verifies against the anchor log" || bad "clean restart"

# record edited in the data file between runs: exact index, and the files are not overwritten
run "$(log_n 3)0\n" >/dev/null
poke $((8 + REC*1 + 128)) '\x00\x00\x00\x00\x00\x00\x59\x40'    # co2 = 100.0
before=$(cksum carbonledger.dat carbonledger.anchor)
out=$(printf "4\n1\nx\nx\n0\n" | "$BIN" 2>&1)
has "$out" "TAMPER DETECTED ON LOAD] record 1 was altered" && ok "offline edit of record 1 is detected and pinned to record 1" || bad "offline edit: $(echo "$out" | grep -m1 TAMPER)"
has "$out" "TAMPERED!" && ok "verify reports TAMPERED after a locked load" || bad "locked verify"
has "$out" "REFUSED" && ok "commits are refused while locked" || bad "locked commit"
[ "$before" = "$(cksum carbonledger.dat carbonledger.anchor)" ] && ok "locked session leaves both files untouched (evidence kept)" || bad "files modified while locked"

# edit to the LAST record, and to the first
for idx in 0 2; do
  run "$(log_n 3)0\n" >/dev/null
  poke $((8 + REC*idx + 128)) '\x00\x00\x00\x00\x00\x00\x59\x40'
  out=$(printf "0\n" | "$BIN" 2>&1)
  has "$out" "record $idx was altered" && ok "offline edit of record $idx pinned exactly" || bad "offline edit idx $idx"
done

# record deleted from the data file (count lowered, file truncated)
run "$(log_n 3)0\n" >/dev/null
poke 4 '\x02'; head -c $((8 + REC*2)) carbonledger.dat > t && mv t carbonledger.dat
out=$(printf "0\n" | "$BIN" 2>&1)
has "$out" "records are missing" && ok "a deleted record is detected" || bad "deleted record"

# anchor log: last line removed (data file now has an uncovered record), and a line edited
run "$(log_n 3)0\n" >/dev/null
sed -i '$d' carbonledger.anchor
out=$(printf "0\n" | "$BIN" 2>&1)
has "$out" "never committed through this app" && ok "a record with no checkpoint is detected" || bad "unanchored tail"

run "$(log_n 3)0\n" >/dev/null
sed -i '2s/^1 \(.\)/1 f/' carbonledger.anchor
out=$(printf "0\n" | "$BIN" 2>&1)
has "$out" "hash chain breaks at line 2" && ok "an edited anchor log breaks its hash chain" || bad "anchor chain: $(echo "$out" | grep -m1 -i tamper)"

# --expect-anchor catches a rewritten data file + rewritten anchor log
out=$(run "$(log_n 3)11\n0\n")
head=$(echo "$out" | grep "chain head:" | head -1 | awk '{print $NF}')
out=$(printf "0\n" | "$BIN" --expect-anchor "$head" 2>&1)
has "$out" "[VERIFIED]" && ok "--expect-anchor accepts the right chain head" || bad "expect ok"
out=$(printf "0\n" | "$BIN" --expect-anchor "$(printf '0%.0s' $(seq 64))" 2>&1)
has "$out" "ANCHOR HEAD MISMATCH" && ok "--expect-anchor rejects a wrong chain head" || bad "expect mismatch"

# a tampered in-memory ledger blocks new commits
out=$(run "$(log_n 3)5\n1\n999\n1\nzed\ntree_planted\n0\n")
has "$out" "[REFUSED] The ledger fails its integrity check" && ok "no commit on top of a tampered ledger" || bad "commit after tamper"

# a legacy v1 file is refused and never overwritten
printf 'CLDG\002\000\000\000garbage' > carbonledger.dat; rm -f carbonledger.anchor
before=$(cksum carbonledger.dat)
out=$(printf "0\n" | "$BIN" 2>&1)
has "$out" "legacy v1" && [ "$before" = "$(cksum carbonledger.dat)" ] && ok "legacy v1 file is refused and left untouched" || bad "legacy v1"

rm -rf "$WORK"
echo "passed=$pass failed=$fail"
[ $fail -eq 0 ]

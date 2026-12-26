#!/usr/bin/env bash
# Item 20 (50-things list), partial: static worst-case stack analysis via gcc -fstack-usage. [M]
# Host build (x86-64, -O2), not target Cortex-M0+/M33 -fstack-usage output -- frame sizes differ
# by ISA and register count. Call-graph shape and absence of dynamic frames are target-independent.
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/.." && pwd)"; cd "$ROOT"
BUILD="$ROOT/build"; mkdir -p "$BUILD"
gcc -std=c99 -O2 -fstack-usage -I src -c src/policy8.c -o "$BUILD/policy8_stack.o"
SU="$BUILD/policy8_stack.su"

echo "Per-function worst-case frame size (policy8.c, host x86-64, gcc -O2 -- NOT target silicon):"
sed 's|^src/policy8.c:||' "$SU"

upper_f=$(awk -F'\t' '$1 ~ /ac_tbl_upper$/ {print $2; exit}' "$SU")
cov_f=$(awk -F'\t' '$1 ~ /covered(\.|$)/ {if ($2 > m) m = $2} END {print m+0}' "$SU")
ki_f=$(awk -F'\t' '$1 ~ /ac_key_install_authorised$/ {print $2; exit}' "$SU")
auth_f=$(awk -F'\t' '$1 ~ /[: ]ac_tbl_authorises$/ {print $2; exit}' "$SU")
upper_f=${upper_f:-0}; ki_f=${ki_f:-0}; auth_f=${auth_f:-0}
upper_chain=$(( upper_f + cov_f ))

echo
echo "Call-chain analysis (static, host x86-64):"
echo "  ac_tbl_upper -> covered(): ${upper_f}B + ${cov_f}B = ${upper_chain}B (deepest chain found)"
echo "  ac_key_install_authorised -> ac_tbl_authorises: ${ki_f}B + ${auth_f}B = $(( ki_f + auth_f ))B"
echo
echo "Comparison to docs/specifications/resource-estimates.md (88 B, M33-targeted, pre-hardening):"
echo "  host x86-64 deepest chain measured here: ${upper_chain} B"
echo "  NOTE: different ISA/compiler than M33; does not supersede or validate the M33 figure."

gcc -std=c99 -O2 -fstack-usage -I src -c src/ac_step.c -o "$BUILD/ac_step_stack.o"
echo
echo "Top frames in ac_step.c (host x86-64, gcc -O2 -- full call-chain bound checked by arch_check.py R7):"
sort -k2 -n -r "$BUILD/ac_step_stack.su" | head -8 | sed 's|^src/||; s|^prototypes/||'

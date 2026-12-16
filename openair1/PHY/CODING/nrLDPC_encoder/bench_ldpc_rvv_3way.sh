#!/bin/bash
# stock vs staged-RVV vs factored-RVV, all in one libldpc.so via LDPC_ENC_MODE.
#   ./bench_ldpc_rvv_3way.sh [path-to-openairinterface5g]
#   CORE=<n> pin, REPS=<n> default 3, TRIALS=<n> default 200
set -u
OAI=${1:-$HOME/openairinterface5g}
BUILD=${BUILD:-$OAI/cmake_targets/ran_build/build}
REPS=${REPS:-3}; TRIALS=${TRIALS:-200}; MODES=${MODES:-"stock rvv fac"}
PIN=""; [ -n "${CORE:-}" ] && command -v taskset >/dev/null && PIN="taskset -c $CORE"
[ -x "$BUILD/ldpctest" ] || { echo "no $BUILD/ldpctest -- build the tree first"; exit 1; }
CASES=("BG1_K8448_r1/3:8448:1:3" "BG1_K8448_r2/3:8448:2:3" "BG1_K8448_r22/25:8448:22:25"
       "BG2_K3840_r1/5:3840:1:5" "BG2_K3840_r1/3:3840:1:3" "BG2_K3840_r2/3:3840:2:3")
echo "host    : $(hostname)"
echo "vlen    : $(grep -m1 vlenb /proc/cpuinfo 2>/dev/null | tr -s ' ' | cut -d' ' -f2- || echo unknown)"
echo "ldpc    : $(md5sum "$BUILD/libldpc.so" 2>/dev/null | cut -c1-12)"
echo "pinning : ${PIN:-NONE -- set CORE=<n>, else expect ~10% noise}"
echo
declare -A PAR TOT
sweep() {
  local mode=$1 c tag K NUM DEN out p t ap at n
  for c in "${CASES[@]}"; do
    IFS=: read -r tag K NUM DEN <<<"$c"; ap=0; at=0; n=0
    for _ in $(seq "$REPS"); do
      out=$($PIN env LDPC_ENC_MODE="$mode" "$BUILD/ldpctest" -l "$K" -r "$NUM" -d "$DEN" -n "$TRIALS" -s 4 2>&1)
      if ! grep -q "LDPC_ENC_MODE=$mode " <<<"$out"; then
        echo "ERROR: mode $mode not honoured for -l $K -r $NUM/$DEN" >&2
        grep -m3 'ldpc-enc' <<<"$out" >&2; exit 1
      fi
      # this tree's ldpctest prints the encoder-under-test timing as
      # "Encoding time mean: <us> us"; the ldpc_encoder_optim(parity) label
      # belongs to the ARM tree and is not emitted here.
      # README 7.1 convention: time the parity part and the total encoder separately
      p=$(awk '/\[ldpc-split\]/{for(i=1;i<=NF;i++){v=$i; if(v ~ /^parity=/){sub(/^parity=/,"",v); if(v=="")v=$(i+1); s+=v; c++}}} END{if(c)printf "%.4f",s/c}' <<<"$out")
      t=$(awk '/\[ldpc-split\]/{for(i=1;i<=NF;i++){v=$i; if(v ~ /^total=/){sub(/^total=/,"",v); if(v=="")v=$(i+1); s+=v; c++}}} END{if(c)printf "%.4f",s/c}' <<<"$out")
      [ -n "$p" ] && { ap=$(awk -v a="$ap" -v b="$p" 'BEGIN{print a+b}'); n=$((n+1)); }
      [ -n "$t" ] && { at=$(awk -v a="$at" -v b="$t" 'BEGIN{print a+b}'); }
    done
    if [ "$n" -gt 0 ]; then
      PAR[$mode,$tag]=$(awk -v s="$ap" -v n="$n" 'BEGIN{printf "%.3f",s/n}')
      TOT[$mode,$tag]=$(awk -v s="$at" -v n="$n" 'BEGIN{printf "%.3f",s/n}')
    else PAR[$mode,$tag]=n/a; TOT[$mode,$tag]=n/a; fi
  done
}
for m in $MODES; do echo "running $m ..."; sweep "$m"; done
echo
report() {
  local -n M=$1; local c tag
  printf '%-20s' "$2 (us)"; for m in $MODES; do printf '%10s' "$m"; done
  printf '%11s%11s\n' "stock/fac" "rvv/fac"
  for c in "${CASES[@]}"; do
    IFS=: read -r tag _ _ _ <<<"$c"; printf '%-20s' "$tag"
    for m in $MODES; do printf '%10s' "${M[$m,$tag]}"; done
    printf '%11s' "$(awk -v a="${M[stock,$tag]:-n/a}" -v b="${M[fac,$tag]:-n/a}" 'BEGIN{if(b+0>0)printf "%.2fx",a/b;else print "n/a"}')"
    printf '%11s\n' "$(awk -v a="${M[rvv,$tag]:-n/a}" -v b="${M[fac,$tag]:-n/a}" 'BEGIN{if(b+0>0)printf "%.2fx",a/b;else print "n/a"}')"
  done; echo
}
report PAR "parity generation"
report TOT "encoder total"
echo "--- correctness: BLER at 4 dB, 100 trials ---"
for m in $MODES; do printf '%-8s ' "$m"
  $PIN env LDPC_ENC_MODE="$m" "$BUILD/ldpctest" -l 8448 -r 1 -d 3 -n 100 -s 4 2>&1 | grep -m1 BLER || echo "no BLER line"
done

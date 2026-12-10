#!/bin/sh
# SPDX-License-Identifier: LicenseRef-CSSL-1.0
# Runs a ThreadSanitizer test binary. TSan refuses the address space layout of
# kernels with high mmap randomization: run without randomization where the
# sandbox allows it, and report a skip (77) if TSan still cannot start or the
# test was not built.
[ -x "$1" ] || { echo "$1 not built"; exit 77; }
out=$(mktemp)
if setarch "$(uname -m)" -R true 2>/dev/null; then
  setarch "$(uname -m)" -R "$@" >"$out" 2>&1
else
  "$@" >"$out" 2>&1
fi
ret=$?
cat "$out"
if grep -q "ThreadSanitizer: unexpected memory mapping" "$out"; then
  ret=77
fi
rm -f "$out"
exit $ret

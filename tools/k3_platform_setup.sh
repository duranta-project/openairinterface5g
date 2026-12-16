#!/bin/sh
# k3_platform_setup.sh -- host-side settings that the gNB needs on the Spacemit K3
#                         pico-ITX board.  Run once after every boot, as root.
#
# Nothing here is part of nr-softmodem: these are kernel/host knobs.
#
#   usage: sudo ./tools/k3_platform_setup.sh
#
# 1) Real-time throttling must be disabled.  With the default 95% RT budget the
#    L1 threads get throttled every second; measured effect on this board: DL
#    first-transmission BLER 1.4% -> 12.7% and the throughput collapses to
#    1-10 Mbps.
#
# 2) The xhci (USB) interrupts of the USRP must not share a core with the RU
#    thread pool (the pool runs on core 2 here).  OAI_USB_IRQ_CPU selects the
#    target core; -1 disables the pinning, 0 is a valid core.
set -u

# --- 1) real-time throttling -------------------------------------------------
if [ -w /proc/sys/kernel/sched_rt_runtime_us ]; then
  echo 990000 > /proc/sys/kernel/sched_rt_runtime_us
  echo "[k3] sched_rt_runtime_us = $(cat /proc/sys/kernel/sched_rt_runtime_us)"
else
  echo "[k3] cannot write /proc/sys/kernel/sched_rt_runtime_us (need root?)" >&2
fi

# --- 2) USRP USB interrupt pinning ------------------------------------------
cpu="${OAI_USB_IRQ_CPU:-7}"
if [ "$cpu" = "-1" ]; then
  echo "[k3] USB IRQ pinning disabled (OAI_USB_IRQ_CPU=-1)"
else
  irqs=$(awk -F: '/xhci-hcd/ {gsub(/ /,"",$1); print $1}' /proc/interrupts 2>/dev/null)
  if [ -z "$irqs" ]; then
    echo "[k3] WARN: no xhci-hcd interrupt in /proc/interrupts (USRP not connected?)" >&2
  else
    n=0
    for irq in $irqs; do
      if [ -w "/proc/irq/$irq/smp_affinity_list" ]; then
        echo "$cpu" > "/proc/irq/$irq/smp_affinity_list" 2>/dev/null && n=$((n + 1))
      fi
    done
    echo "[k3] pinned $n xhci interrupt(s) to cpu$cpu"
  fi
fi

# --- 3) reminder for the A100 cluster ---------------------------------------
# Threads that must run on the A100 cores (8..15) have to be registered by
# writing their PID to /proc/set_ai_thread *before* they start doing work;
# see doc/RISCV_K3_PORTING.md section 4.

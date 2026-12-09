#!/bin/bash
# SPDX-License-Identifier: MIT

if [ -z "$1" ] || [ -z "$2" ] || [ -z "$3" ]; then
    echo "Usage: $0 <bandwidth> <peer-mac> <o-ran|legacy> [reboot]"
    exit 1
fi

BANDWIDTH="$1"
PEER_MAC="$2"
POWER_SCALING="$3"
DO_REBOOT="$4"

if [ "$POWER_SCALING" != "o-ran" ] && [ "$POWER_SCALING" != "legacy" ]; then
    echo "Invalid digital power scaling '$POWER_SCALING', expected 'o-ran' or 'legacy'"
    exit 1
fi

RU_IP="10.10.0.115"
HOST="root@$RU_IP"
LOGFILE="/tmp/radio_config_$(date +%Y%m%d_%H%M%S).log"

echo "=== Starting at $(date) ===" | tee "$LOGFILE"
echo "Target bandwidth: $BANDWIDTH" | tee -a "$LOGFILE"
echo "Target peer MAC: $PEER_MAC" | tee -a "$LOGFILE"
echo "Target digital power scaling: $POWER_SCALING" | tee -a "$LOGFILE"
echo "Reboot before configuration: ${DO_REBOOT:-no}" | tee -a "$LOGFILE"

if [ "$DO_REBOOT" == "reboot" ]; then
    echo "=== Rebooting RU ($RU_IP) ... ===" | tee -a "$LOGFILE"

    expect <<EOF | tee -a "$LOGFILE" > /dev/null 2>&1
set timeout 10
spawn ssh -tt $HOST

expect "#"
send "reboot\r"
expect "Continue?"
send "Y\r"
expect eof
EOF

    echo "→ Waiting for $RU_IP SSH to go down..." | tee -a "$LOGFILE"
    sleep 10

    echo "→ Waiting for $RU_IP SSH port 22 to be open..." | tee -a "$LOGFILE"
    while ! nc -zv $RU_IP 22 >/dev/null 2>&1; do
        echo "SSH port 22 not open, waiting 5 seconds..." | tee -a "$LOGFILE"
        sleep 5
    done

    echo "✓ SSH port 22 is open on $RU_IP" | tee -a "$LOGFILE"
fi

echo "=== Applying radio configuration ===" | tee -a "$LOGFILE"

expect <<EOF | tee -a "$LOGFILE" > /dev/null 2>&1
set timeout 10
spawn ssh -tt $HOST

expect "#"
send "radio disable\r"

expect "#"
send "config\r"

expect "(config)#"
send "radio 1\r"

expect "(conf-rf 1)#"
send "bandwidth ${BANDWIDTH}\r"

expect "(conf-rf 1)#"
send "transport peer-mac ${PEER_MAC}\r"

expect "(conf-rf 1)#"
send "digital-power-scaling ${POWER_SCALING}\r"

expect "(conf-rf 1)#"
send "exit\r"

expect "(config)#"
send "exit\r"

expect "#"
send "radio enable\r"

expect "#"
send "show running-config\r"

expect "#"
send "exit\r"
EOF

echo "=== Checking configuration in running-config ===" | tee -a "$LOGFILE"

FOUND_BW=$(grep -E "bandwidth[[:space:]]+[0-9]+" "$LOGFILE" \
    | tail -n 1 \
    | awk '{print $2}' \
    | tr -d '\r[:space:]')

FOUND_MAC=$(grep -E "transport peer-mac[[:space:]]+" "$LOGFILE" \
    | tail -n 1 \
    | awk '{print $3}' \
    | tr -d '\r[:space:]')

FOUND_PS=$(grep -E "digital-power-scaling[[:space:]]+" "$LOGFILE" \
    | tail -n 1 \
    | awk '{print $2}' \
    | tr -d '\r[:space:]')

if [ "$FOUND_BW" -eq "$BANDWIDTH" ] && [ "$FOUND_MAC" = "$PEER_MAC" ] && [ "$FOUND_PS" = "$POWER_SCALING" ]; then
    echo "✓ SUCCESS: Bandwidth $FOUND_BW, peer MAC $FOUND_MAC, digital power scaling $FOUND_PS" | tee -a "$LOGFILE"
    rm "$LOGFILE"
    exit 0
else
    echo "✖ ERROR: Expected bandwidth $BANDWIDTH, peer MAC $PEER_MAC, digital power scaling $POWER_SCALING" \
         "but found bandwidth $FOUND_BW, peer MAC $FOUND_MAC, digital power scaling $FOUND_PS" | tee -a "$LOGFILE"
    exit 1
fi

#!/bin/bash
# mmirun.sh SCRIPT : runs a ksh script on the MMI via stdin with the Wi-Fi kept awake
C="$(cd "$(dirname "$0")" && pwd)"
python -I "$C/keep_awake.py" 50 5 & K=$!
sleep 0.7
/c/Windows/System32/OpenSSH/ssh.exe -F "$C/keys/ssh_config" -o BatchMode=yes -o ConnectTimeout=20 mmi 'exec /bin/ksh -s' < "$1" 2>&1 | tr -d '\r'
kill $K 2>/dev/null

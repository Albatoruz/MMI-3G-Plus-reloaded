#!/usr/bin/bash
# QNX's own ksh (pdksh, from the toolchain) for sim_test.sh: KSH=test/qnx_ksh.sh
# It must see itself and SHELL as plain "ksh": a Windows path with an r before the "sh" makes pdksh a restricted shell.
exec "${PYTHON:-python}" -c 'import os,subprocess,sys; sys.exit(subprocess.call(["ksh"]+sys.argv[1:], env=dict(os.environ, SHELL="ksh"), executable=r"C:\QNX632\host\win32\x86\usr\bin\ksh.exe"))' "$@"

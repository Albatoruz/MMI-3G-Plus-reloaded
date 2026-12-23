# source this in Git Bash: QNX 6.3.2 SH4 toolchain extracted to C:\QNX632 (aa-carplay/tools/extract_qnx632_win.py)
export QNX_HOST='C:\QNX632\host\win32\x86'
export QNX_TARGET='C:\QNX632\target\qnx6'
export PATH="/c/QNX632/host/win32/x86/usr/bin:$PATH"
export COMPILER_PATH='C:\QNX632\host\win32\x86\usr\sh-unknown-nto-qnx6.3.0\bin'
QCC="sh-unknown-nto-qnx6.3.0-gcc -ml -m4"

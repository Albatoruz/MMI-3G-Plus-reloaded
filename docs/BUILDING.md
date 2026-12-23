# Building

Windows with Git Bash. The scripts still expect this folder layout next to each other; paths at the top of each script may need changing.

| Needed | For | Note |
|---|---|---|
| MinGW-w64, mbed TLS 3.6.7 | PC build | `android-auto/native/build_pc.sh` |
| QNX Momentics 6.3.2 (SH4) in `C:\QNX632` | MMI build | your own copy and licence; `android-auto/tools/extract_qnx632_win.py` unpacks it, then `build_qnx.sh` |
| Jitterentropy 3.7.0 | random numbers on the MMI | with the QNX timer patch of the qnx632-openssh project |
| x509 patch for mbed TLS | certificate dates | from the BMW CIC Android Auto project |
| JDK 8, ASM | menu part | `android-auto/tester/make_card.py`, see [TESTERS.md](TESTERS.md). |
| Python 3 | everything else | |

Put your certificate and key in `certs/`. That folder, keys, Audi files and recordings are blocked by `.gitignore`.
On the PC, `aa-hu` switches a connected phone into Android Auto mode; use `--no-usb` for tests without a phone.

## The programs
| File | What |
|---|---|
| `aa-hu` | talks to the phone, draws the App connect pages, own decoder |
| `aa-chip` | shows the phone's picture with the MMI's video chip. Works only with the exact Audi video programs it was made for, otherwise it refuses and `aa-hu` decodes itself |
| `aa-sound` | plays the prompts on the output of Audi's navigation voice |
| `aa-mic` | reads the car's microphone for the assistant |
| `blank25.mp4` | black film that starts the MMI's player: `ffmpeg -f lavfi -i color=black:s=720x480:r=25 -t 6 -c:v libx264 -profile:v baseline -level 3.0 -pix_fmt yuv420p -bf 0 -refs 1 blank25.mp4` |

Prompts: our player must hold the sound output **before** it asks Audi's sound system for the connection. The other way round one of Audi's programs has it already.

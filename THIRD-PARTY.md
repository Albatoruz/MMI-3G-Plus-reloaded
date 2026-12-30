# Credits and third-party work

| Part | From | Licence |
|---|---|---|
| `android-auto/native/swdec` (h264bsd; changed for speed, `fast.c` added) | [oneam/h264bsd](https://github.com/oneam/h264bsd), Android Open Source Project | Apache 2.0 / MIT, see `LICENSE.md` there |
| `native/usb_qnx.c`, layout of `native/aa.h`, `native/aa_mbedtls_config.h`, `pc/aa_proto.py` | BMW CIC Android Auto project | [PolyForm Noncommercial 1.0.0](https://polyformproject.org/licenses/noncommercial/1.0.0) |
| `tools/extract_qnx632_win.py` | follows the extractor of qnx632-openssh, Copyright (c) 2026 chundla | BSD 2-Clause |
| `android-auto/tester/convert/jxe2jar` (Python 3 port, changed) | [moradek/jxe2jar](https://github.com/moradek/jxe2jar), Copyright (c) 2017 moradek | MIT, see `LICENSE` there |
| `android-auto/tester/convert/pcmexplorer` (reads the update files; only the parts we need) | PCM-Explorer, Copyright (c) 2026 dspl1236 | MIT, see `LICENSE` there |
| In the built program, source not included | [Mbed TLS 3.6.7](https://github.com/Mbed-TLS/mbedtls) | Apache 2.0 (chosen from Apache 2.0 or GPL 2.0+) |
| In the built program, source not included | [Jitterentropy 3.7.0](https://github.com/smuellerDD/jitterentropy-library), with the QNX timer patch of qnx632-openssh | BSD 3-Clause (chosen from BSD or GPL 2.0) / BSD 2-Clause |
| `carplay/third_party/libavc` (H.264 decoder; changed, marked "CarPlay project change") | [Android Open Source Project, libavc](https://android.googlesource.com/platform/external/libavc), Ittiam Systems | Apache 2.0, see `LICENSE` and `NOTICE` there |
| `carplay/third_party/jitterentropy` | [Jitterentropy 3.7.0](https://github.com/smuellerDD/jitterentropy-library), with the QNX timer file of qnx632-openssh | BSD 3-Clause (chosen from BSD or GPL 2.0) / BSD 2-Clause |
| In the built CarPlay programs, source not included | [lwIP 2.2.1](https://savannah.nongnu.org/projects/lwip/) and Mbed TLS 3.6.7 | BSD 3-Clause / Apache 2.0 |
| In the built chip program, not included | the C runtime library of TI's C6000 compiler 7.4.24 | TI's own licence, comes with the compiler |
| Facts about CarPlay's messages | [bmw-cic-mmi](https://github.com/wdijahah/bmw-cic-mmi) (GPL-3.0) | facts only, no code copied |
| Letters on the App connect pages (drawn, no font file included) | [Barlow](https://github.com/jpt/barlow) | SIL Open Font License 1.1 |
| Used by the tester tool, not included | [ASM](https://asm.ow2.io) | BSD 3-Clause |
| Facts about Android Auto's message format | the BMW CIC project, which names the open-source head units aasdk (GPLv3) and openauto as its reference | no code of those two is included as far as we know |
| Facts about the MMI's video chip | [rivit98/audi-MMI-tools](https://github.com/rivit98/audi-MMI-tools) (no licence: nothing copied) | - |

Required Notice: Copyright (c) 2026 josemalm32 (https://github.com/josemalm32)

Our own code is under the same licence, see [LICENSE.md](LICENSE.md) and [NOTICE.md](NOTICE.md). The MIT, BSD and Apache parts above keep their own licences.

## qnx632-openssh licence (BSD 2-Clause)

```
BSD 2-Clause License

Copyright (c) 2026, chundla

Redistribution and use in source and binary forms, with or without
modification, are permitted provided that the following conditions are met:

1. Redistributions of source code must retain the above copyright notice, this
   list of conditions and the following disclaimer.

2. Redistributions in binary form must reproduce the above copyright notice,
   this list of conditions and the following disclaimer in the documentation
   and/or other materials provided with the distribution.

THIS SOFTWARE IS PROVIDED BY THE COPYRIGHT HOLDERS AND CONTRIBUTORS "AS IS"
AND ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE
IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE ARE
DISCLAIMED. IN NO EVENT SHALL THE COPYRIGHT HOLDER OR CONTRIBUTORS BE LIABLE
FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR CONSEQUENTIAL
DAMAGES (INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS OR
SERVICES; LOSS OF USE, DATA, OR PROFITS; OR BUSINESS INTERRUPTION) HOWEVER
CAUSED AND ON ANY THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY,
OR TORT (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE
OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.
```

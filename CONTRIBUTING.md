# Contributing

Thank you for helping. This project changes the software of real cars, so careful beats fast.

## Never put these in an issue, a pull request or a file
- Audi, QNX or Google files, or anything made from them (`*.jar`, `*.jxe`, `*.ifs`, `*.efs`, finished cards)
- certificates and keys, also not "just for testing"
- your VIN, number plate, phone or Wi-Fi names, addresses, or recordings that show places

## Reporting a problem
Say which car, which software (`HN+R_..._K....`), what you did, what you expected and what happened, and the last `RESULT:` line of `log.txt`.
Say too whether it was parked or driving, and whether the MMI still starts.

## Changing code
1. Open an issue first for anything bigger than a small fix.
2. Everything that installs must check before it changes, compare every copy, and be undone by the undo card. Audi's own start must always win when in doubt.
3. The MMI has an old shell (pdksh) and few commands: no `head`, `awk`, `wc`, `cut`. Its Java is 1.4. Its compiler is gcc 3.3.5 (C99 subset).
4. Run the tests: `android-auto/tester/test/notice_test.py`, `android-auto/tester/test/sim_test.sh` for the cards, `native/build_pc.sh` and its tests for the program. PC tests always with `--no-usb`.
5. Say in the pull request what was tested **in a car** and what only on a PC.

## The notice against resale stays
"If you bought this software, you have been scammed. It is non-commercial and free for everyone."
Changes that remove, hide or weaken this notice are not accepted, see [NOTICE.md](NOTICE.md).

## Whose code
Only send code you wrote or may pass on, and name its source and licence in [THIRD-PARTY.md](THIRD-PARTY.md). Projects without a licence: facts only,
no copied code. Keep GPL code out of PolyForm programs and PolyForm code out of GPL programs.
Contributions follow the licence of the component they modify. Android Auto
uses [PolyForm Noncommercial 1.0.0](LICENSE.md). The BMW-derived CarPlay
patch uses [GPLv3](carplay/LICENSE). See [NOTICE.md](NOTICE.md) for scope.

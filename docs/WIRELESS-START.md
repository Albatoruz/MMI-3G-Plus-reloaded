# How wireless Android Auto starts, and why

> **If you bought this software, you have been scammed. It is non-commercial and free for everyone.**

This page explains the timing of the wireless start and the reasons behind it. Everything here was measured in one car (A8 D4,
`HN+R_EU_AU_K0942_4`) with the logs the programs write. Other cars and software versions may behave differently: please report what you see.

## In short
| What | Why |
|---|---|
| After a **cold start**, Android Auto connects about **3 min 50 s** after power-on | the MMI is at its busiest before that; a connection made earlier broke and paused the music |
| The car **offers** Android Auto over Bluetooth only once the MMI has settled | a phone that is held back keeps knocking, and each try paused the music |
| After a **wake from sleep** it connects within seconds | that start is not busy |
| At connecting, the phone may **pause its music once** | it does that by itself; its Android Auto setting to resume media helps (section 3) |
| Between sessions the program **keeps listening** | the phone calls again within a second after a drop |

## 1. The MMI's own start-up
For the first minutes after a cold start the MMI does a lot of its own work:
- From about 00:02:20 to 00:03:00 after power-on, the processor runs at **100 %** for about 40 seconds.
- Audi's Bluetooth program is busy with the phone's data (likely the phonebook), and Audi's main application only reports as running at
  **00:02:37**. That time was the same in every cold start we logged.
- If wireless Android Auto is already connected then, the phone gets no answers for a few seconds. It lets go of its Bluetooth link to
  the car, starts Android Auto again, and pauses its music each time. Typically this happened once or twice, between 00:02:40 and 00:03:25.

We cannot make Audi's start-up lighter, and the phone decides by itself when to give up. So the only clean way is to connect after it.

## 2. Why the car offers Android Auto late
Three ways were tried:

| Way | Result |
|---|---|
| Offer at once, connect at once | Android Auto after ~2 min, then 1–2 drops while the MMI starts; 6–8 music pauses |
| Offer at once, but leave the phone's requests unanswered until the MMI settled | one clean connection, but the phone asked every 5–10 s (24 times), and the music paused 11 times |
| **Offer only once the MMI has settled** (now) | no requests while waiting, the phone connected by itself 2 s after the offer, one connection |

The phone remembers that this car has Android Auto, so it notices the late offer by itself. The rule we learned:
**every Android Auto attempt of the phone that does not end in a full start makes it try again, and each try can pause the music.**
Holding the phone back cannot avoid that; not offering anything until we are ready can.

"Settled" means: Audi's log reports its main application as running (`'RUN' '/usr/apps/MMI3GApplication'`), plus 60 seconds. The start
script checks every 10 seconds; if that line never comes (other software versions), it stops waiting after 5 minutes.
A wake from sleep does not wait at all, because that start is not busy.

**To switch the waiting off:** create a file named `aa-no-hold` in `/mnt/efs-persist/mmi3gplus` (beside `aa.conf`). Android Auto then
connects early again, with the drops described above.

## 3. The music focus at connecting
At the start of every session the phone sends "I release the audio focus", and the car answers "you have lost it", as other head units do.
The phone then pauses its music about 3 seconds later, because with this setup the music plays over the car's own Bluetooth, not through
Android Auto. Answering "you keep it" instead was tried: the phone then repeated its "release" about 40 times a second for the whole
session, so that answer was taken back.
**On the phone:** Android Auto's settings have an option to start or resume media automatically when Android Auto connects.

## 4. After a drop
- The program no longer ends after a wireless session. It keeps listening with its encryption ready, so a phone that calls again is
  answered within a second. Before, a restart took about 20 seconds, and a phone calling in that time found nobody and gave up.
- The Bluetooth part tells the phone to connect only while the program is listening. If the phone joins the Wi-Fi but does not call,
  it gets a fresh start after 20 s, a few times at most.
- If the car's first "accept" of the phone fails after a drop, the Bluetooth part tries once more by itself 2 s later,
  instead of waiting for the phone's next try (which paused the music again).
- When a new session follows within a second, the picture waits until the last session's video chip player has finished (a few seconds).
  Starting the film at once made the player hang, and the picture came only from the slower own decoder.

## 5. Logs that survive a restart
- `aa-diary.log` in `/mnt/efs-persist/mmi3gplus`: one line with the clock time per important event (start, session start and end,
  drops, chip hangs, settings, the Bluetooth part's results). At most 2 x 16 KB, a few lines a minute.
- At each broken session the last minutes of the MMI's own log are saved in memory (`/fs/tmpfs/aa/slog-*.txt`, the last three).
- Read them yourself before you share them: the MMI's log can name your phone and the music you play.

## Known open points
- One pause during the very first minute after a cold start can still happen: the phone's own Bluetooth start-up, before our program is
  involved.
- After a wake from sleep, the first seconds can be slow while the MMI comes back.
- All of this was measured in one car with two phones. Please report other cars, software versions and phones.

# Problem reports: how they work and how to read them

## For players
See "Report a problem" on the front page. In short: R3, then **Game > Report a problem**, within a minute.

## What is recorded
The game keeps its last minute in memory: 30 short lines a second with the buttons, place, Link's position and state, and the time each picture took. Nothing is written to disk while playing. On a PC, keeping it costs about half a microsecond per picture.

A file is written only when:
- the player chooses **Report a problem**: `reports/report-DATE.txt`
- the game crashes, or shows no new picture for 8 seconds: the last seconds go to the log, and the next start keeps it as `reports/crash-DATE.txt`

It holds the log, the settings, the nearest objects and the items Link has. It has no name, account or network address.

## Reading one
```
python3 scripts/read-report.py REPORT.txt [TriAevum.pie]
```
It prints the version, the place, what changed in the last minute, slow pictures with their likely cause, and the source files to look at first. With the `TriAevum.pie` of the same version it also turns crash addresses into function names. That file is made by every build; keep it with each release.

## Code
`ps5/include/triaevum_flight_recorder.h` (recorder and report), `ps5/src/ps5_start.cpp` (crashes and freezes), `scripts/read-report.py` and `scripts/symbolize.py`.

`test-env.txt` in the game's data folder can switch on more detailed logs, one `NAME=value` per line. They slow the game down:

| Name | Effect |
|---|---|
| `TRIAEVUM_PAD_TRACE=1` | Every button press and dialog |
| `TRIAEVUM_COVER_TRACE=1` | Full-screen fades and covers |
| `TRIAEVUM_PS5_KLOG=1` | Copies the log to the system log and saves each line at once |
| `TRIAEVUM_PS5_WATCHDOG=0` | Turns the freeze check off |

# wkBallisticHistory

A just-for-fun WormKit module for **Worms Armageddon 3.8.1**: it dresses W:A up as its ancestors – the artillery
games that came before it. W:A keeps doing all the game logic underneath; only the drawing changes.

| look | after | what you see |
|---|---|---|
| `osc` | Tennis for Two (1958) | green beams on an oscilloscope, land as an outline, vector worms with afterglow |
| `gunner` | 1970s BASIC "GUNNER" games | a teletype: worms are letters, the game is told in typed lines (angle, wind, damage …) |
| `duel` | Artillery Duel (1983) | blocky cannons on stepped hills |
| `gorilla` | GORILLA.BAS (QBasic, 1991) | EGA chimps throwing bananas, royal blue sky |
| `scorch` | Scorched Earth (1991) | tanks, starry sky, shot trails |
| `worms1` | Worms (DOS, 1995) | Worms 1 worms, water and font – from your own Worms 1, or our chimp-mode look-alikes |
| `off` | Worms Armageddon (1999) | standard W:A |

> **Alpha.** Made in a few evenings for fun; bugs may stay. It replaces the single modules wkGORILLAdotBAS,
> wkOscilloscope and wkWormsOne.

## Install

1. W:A 3.8.1 with WormKit modules enabled (Options → Advanced → *Load WormKit modules*).
2. Unzip the release into the W:A folder: `wkBallisticHistory.dll`, `wkBallisticHistory.ini` and the folder
   `wkBallisticHistory\` (one folder per look: `look.ini`, mapping table, our graphics, font).
3. Remove the old single modules (wkGORILLAdotBAS, wkOscilloscope, wkWormsOne, wkMinimal) or set `Enabled=0` in
   their ini – they draw the same things.
4. Start W:A. `wkBallisticHistory.log` says what was found and hooked.

## Switching looks

- **In a lobby** (also the lobby after a match): press **Ctrl+J** – each press shows the next look in the chat
  ("next match: …"); the next match comes in it. Or type `/look` (list) / `/look gorilla`.
- **In a match:** Ctrl+J switches between your own graphics (BYO) and ours, for looks that have both.
- The key is `SwitchKey=` in the ini. The last choice is saved.

## Bring your own (BYO)

Nothing from Worms 1 or GORILLA.BAS is included. If you own them, the module can use the originals locally:

- **worms1:** it finds your Worms 1 (GOG Worms United, Steam "Worms", or the folder in `Worms1Dir=`) and reads the
  graphics from there at run time. Without it you get *chimp mode* – our own worms in the same style.
- **gorilla:** run `python3 tools/byo_gorilla.py path\to\GORILLA.BAS` once; it draws the gorillas from your file into
  `wkBallisticHistory\gorilla\gorilla-byo.bin`. Without it you get our chimps.

## Hats

With [wkHatFun](https://github.com/kai-dj/wkHatFun) every look shows the hats its own way: a pixel hat on Worms 1
worms and chimps, a two-stroke top hat on vector worms, a little block "drone" following the hat line next to tanks
and cannons, and the teletype now and then reports that a worm is wearing one.

## Fair play

Some looks hide or simplify W:A's graphics. That is no advantage – but to keep it honest the module **announces
itself** in every online lobby you are in (greentext) and in the game chat at the start of every online match.
The MIT licence allows you to remove that. Please don't.

## Building

`./build.sh` (mingw-w64, i686) with the MinHook sources in `minhook/` or `MINHOOK_DIR`. The graphics are made by the
scripts in `tools/` (`make_w1chimp.py`, `make_duel.py`, `make_scorch.py`, `make_assets.py`).

## Known issues / not yet

- worms1 water is close to Worms 1, not exact. A BYO ↔ own switch in a match changes the water only in the next match.
- Umlauts in W:A's messages are wrong (font charset).
- Only tested with W:A 3.8.1 (CD build) under Wine; Windows testers welcome.

Research notes (dates, dead ends included): [docs/research-notes.md](docs/research-notes.md).

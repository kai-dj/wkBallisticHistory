# Changelog

## 0.1.0-alpha – 2026-12-11

First release. One module for all looks; it replaces the single modules wkGORILLAdotBAS, wkOscilloscope and
wkWormsOne (their repos stay as an archive).

- Looks, in historical order: **osc** (Tennis for Two, 1958), **gunner** (1970s BASIC teletype), **duel** (Artillery
  Duel, 1983), **gorilla** (GORILLA.BAS, 1991), **scorch** (Scorched Earth, 1991), **worms1** (Worms, 1995),
  **off** (standard W:A).
- Switch looks in a lobby (SwitchKey, default Ctrl+J, or `/look <name>`) – the next match comes in the new look, no
  restart. In a match the same key switches between BYO and our own graphics.
- worms1: water close to Worms 1 (five wave layers with humps), chimp mode (own Worms-1-style worms, no Worms 1 needed),
  mini hats for wkHatFun hats. duel / scorch: the hat as a little blocky drone following the hat line.
  gunner: the turn news may mention a worm's hat.
- Fixes compared with the single modules: the in-game announcement now comes reliably at the start of every match
  (it hung on the chat function before and could stay away); a crash at the start of a second match from the end
  lobby (buffer overflow) found and fixed.

Thanks: WormForge (ProcessInput / match chat), wkRealTime + wkTerrainSync (lobby and chat hooks), VileR (font),
everyone in the TUS threads who tried the single modules.

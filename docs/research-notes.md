# Research notes

Working notes from development, kept as written: dates, dead ends and outdated status lines included (later sections supersede earlier ones). "aik" is the author, quotes are from the author's test sessions.

Merged successor of wkWormsOne, wkGORILLAdotBAS and wkOscilloscope (plan + timeline: [artillery-legacy/README.org](../artillery-legacy/README.org)). Just for fun – bugs may stay. Working mode: "educated vibecoding" (Claude builds, aik watches muted replays, skims code, gives feedback).

# Layout

- `module/src/wkBallisticHistory.cpp` – one source; started as a copy of wkOscilloscope.cpp (which already contained the gorilla + worms1 code paths as ini switches). Look-specific code is gated by `g_look` / `g_osc`.
- `module/wkBallisticHistory.ini` – \[General\] Enabled, Look, LogDir, LooksDir; \[Worms1\] Worms1Dir (a player setting).
- `module/looks/<look>/look.ini` + the look's files (sheet, map, font). Relative paths = relative to the look folder. Release layout: `wkBallisticHistory.dll`, `wkBallisticHistory.ini`, `wkBallisticHistory\<look>\…`.
- `tools/show.sh LOOK [replay]` – watch a replay in that look, visible and muted ("Unterhaltungsmodus"); `tools/stop.sh` – red button (`wineserver -k` for worms-wa-cd only).
- Linked in the CD prefix (`wkBallisticHistory.dll/.ini` → here). The three old modules stay linked but `Enabled=0`.

# Looks

| key | ancestor | state (2026-12-11) |
|----|----|----|
| worms1 | Worms 1 (1995) | merged, replay ✓ (BYO Worms 1 files) |
| gorilla | GORILLA.BAS (1991) | merged, replay ✓ |
| osc | Tennis for Two-ish | merged, replay ✓ |
| gunner | GUNNER (BASIC 1973) | new: teletype lines + 'M' worms, replay ✓ (screenshots) |
| duel | Artillery Duel 1983 | new: own cannons (`tools/make_duel.py`), purple sky, olive land ✓ |
| scorch | Scorched Earth 1991 | new: own dome tanks in team colour, barrel at real angle, stars, trails |

Reference screenshots (only looked at, never in repo/thread): atarimania (Artillery Duel 2600), Wikipedia (Scorched Earth). Sheets are drawn from scratch by `tools/make_duel.py` / `tools/make_scorch.py` (W1S1 format, index 8 = team/hat colour).

# Merge notes (2026-12-11)

Differences that were **not** ini switches and are now gated:

- osc: water beam, rope beam, team marks before names, green text/HUD slot, HUD bar scanlines, afterglow tick, palette/land outline instead of EGA palette + block filter, crater = soil slot, detail key cycles styles, aim text position, RedrawLandRegion lookup.
- gorilla: placement arrow at sheet 112,0 hidden while the ghost chimp shows.
- worms1: rope colours red/orange (gorilla: browns).
- Announcement text names the look (`LOOKS[].like`).

Not done yet: lobby `/look` (switch + persist to the ini), look changes need a restart for now.

# GUNNER text mode – building blocks found (WormForge offsets, 3.8.1)

- Worm messages go through `CTaskWorm::Message` 0x510B40 (our `hookWormMessage`): 0x1C explosion (amount +0x10, team +0x18), 0x4B hit (amount +0x14, flag +0x00, 10 = percent), 0x3B nonlethal, 0x3E poison, 0x44 commit health.
- Worm: health target +0x17C / shown +0x178 (16.16), team +0xFC, index +0x100, state +0x44 (0x87 dead), pos +0x84/+0x88, aim angle +0x24C, power +0x248 (states 0x67 aiming, 0x68 charging).
- Camera: display +0x3560 / +0x3564 (view x/y), size +0x3548 / +0x354C → screen-fixed teletype lines.
- Impact point: last position of a projectile sprite before it disappears (replaceSprite sees every object sprite).
- Never through the chat queue (that is network/replay data) – display only.

# GUNNER v1 (2026-12-11)

- Lines: turn + wind, "FIRES: ELEVATION a, VELOCITY v" (end of charging), "IMPACT 47 PX RIGHT, 12 PX DOWN OF X" / "DIRECT HIT ON X" (last position of a `shot` sprite, nearest worm), "X: 75 HP LEFT (-25)" (health target falls at the turn's end), "X IS DESTROYED", "X HIT: n DAMAGE" (msg 0x4B), poison.
- Dropped: msg 0x1C – it goes to **every** worm with the blast's full strength (seen: 9 × "50 DAMAGE").
- Drawing: world text box (world+0x544) via our SetTextboxText hook (→ EGA font) + DrawScaled at screen pos ((sx − view<sub>x</sub> + w/2) \<\< 16, flags 0x100000), from inside our DrawScaled hook, once per frame. Works (screenshot).
- Map: `glyph=C` (one EGA character on the 8×14 grid), `shot` (tracked projectile). Land: `Colours=mono` + `Mono`.

# Per-match reset (2026-12-11)

`newMatch()`: DDGame (worm +0x2C) changed or no worm drawn for 3 s → palettes, soil, sky slot, GUNNER state, trails start over and g<sub>ddgame</sub> is searched again. (The three old modules kept g<sub>ddgame</sub> from the first match – stale pointer in the second match of a session; osc read the land through it every 100 ms.)

# Lobby `/look` (built 2026-12-11, **untested in a real lobby**)

`/look` lists the looks, `/look <key>` writes Look= to the main ini; active from the next W:A start. Command hooks from wkHatFun (pattern with wildcard prefix – both modules may hook). A true in-lobby switch needs config/sheet reload

- hooks installed for every look (labels stub is chosen at install time, water remap at sprite load) → later.

Test: host a lobby, type `/look`, `/look duel`, restart, check the look + the announcement text.

# worms1 mini hat (aik 2026-12-11: "braucht noch spezifische Hut-Umsetzung, 1-2 px")

No `?hat` cell (BYO sheet) → 3 + 1 sheet pixels above the topmost row of the standing cell, hat colour (PixelHat=2).

# Feedback aik (2026-12-11)

GUNNER teletype ✓ ("telegramm gefällt"), scorch shot trails ✓. The 2016 test replays were Bigrr games – fine for looks.

# worms1: water (2026-12-11)

Worms 1 reference: aik's DOSBox captures ((local setup)): 5 opaque wave rows, dark → bright, big humps (top edge ±3–4 px, moving) although the `DATA\WATER` strips are only 9 rows with 0–4 px crests → Worms 1 bends them per column. Fixes:

- colours: the strip indices 80..95 are theme colours (MARS = greens) → blues from `DATA\JUNK\COLTAB1` written into the water slots of W:A's palette; deep-water rect = Worms 1's (0,113,207). (aik: Worms 1 also had red/green seas – theme.)
- humps: column offset `W1Hump` (2) × (1 + sin), one hump per 256-px tile, layers nearly in phase.
- body boxes: each layer gets a body-only box (frame copy 3) 16 px lower behind it – the 32-px sprite box is too short for crest + hump + layer spacing (land shone through).
- frame request a quarter into the frame (layer.spr rounds to the nearest frame – middle picked the neighbour).
- render order: in the queue a SMALLER layer value is further in front. All back rows used to share W:A's value → unstable sort → back rows now and then over the front ones (flat crests every few seconds). Now own values.
- `[Water] W1Debug=1` paints the never-requested frame copies solid (shows wrong frame picks).

Left: slight edge between the front body box and W:A's deep-water rect.

# worms1: chimp mode (2026-12-11)

Own pixel worms + objects + water in the Worms 1 style, no Worms 1 copy needed: `tools/make_w1chimp.py` → `looks/worms1/w1chimp.bin` (W1S1 sheet), `w1chimp-map.txt`, `w1chimp-water.bin` ("W1W1": 40 strips 264×9 + 16 blues). `[Worms] Chimp=auto` (own graphics only when no Worms 1 is found; 1 = always, 0 = never). Mini hat in chimp mode: blocks of 2×2 (`MiniHatScale`, 0 = auto), one px further back. aik (first look): "für chimpmode reicht es". Water fixes in the same round: whole water stack in front of the worms (a worm stood in front of it: our worms and W:A's row 0 shared layer 0x20000), body boxes follow their layer's wave shape (flat block behind the back waves), deep water = the front layer's body colour.

# Live look switch + standard W:A (2026-12-11 night)

- Look switch without restarting W:A: `loadLook(look)` (all look.ini reading + graphics) runs at start and whenever the look changes in a lobby (Ctrl+J cycle, `/look`). All hooks are always installed and ask the current look at run time; every match loads its sprites anew → the next match comes in the new look. Live-tested by aik ✓ (all looks, several end lobbies in a row). Lobby detection for the key: no game input for 0.5 s (the flag alone missed an end lobby once).
- Look `off` = standard W:A (last entry of the cycle, W:A 1999): every hook passes straight through.
- Cycle order chronological: osc 1958, gunner 1973ff, duel 1983, gorilla 1991, scorch 1991, worms1 1995, off.
- Chimp: labels 3 Worms 1 px higher (`ChimpLabelGap`), head height measured again per graphics set; jump wind-up = standing (the stretched cell froze in mid-air).
- `tint=body` (animation without own graphics, e.g. jetpack): no red worm any more – a small flickering flame under its feet.
- Duel/scorch: `HatDrone=1` = the hat as ONE block in team colour where wkHatFun would draw it (follows the hat line → floats beside the tank like a little drone; aik: "nice"). MiniHat default back to 1 (4 blocks need an eye); fallback block on the highest point when no head is found. `blob.spr` no longer counts as a hat.
- GUNNER hat line: hat name = the hat's folder, line ≤ 54 characters (longer ones W:A drew in its own big font).
- Open: white bounding-box edges of an explosion in worms1 BYO (once, screenshot wanted); a teleported crate in GUNNER looked like a scarf emoji (screenshot wanted).

# BYO \<-\> own graphics, SwitchKey, notes (2026-12-11 evening)

- Both sets are loaded at start (worms1: Worms 1 folder / chimp files; gorilla: `ByoSheet=gorilla-byo.bin` / `gorilla.bin`). `[General] SwitchKey=` (default **Ctrl+J**): in a match = switch at once (local only; worms1 water follows next match), in a lobby = cycle all looks + variants for the next match (since the live switch, see above) ("next start: …", saved: `Look=` + `[<look>] Byo=`). Tested live by aik ✓ (match + lobby). Ctrl+G and Ctrl+B made W:A lose focus (until a click) – also when the module ignored the key (local note, aik: Wine/i3 setup – not general advice). Ctrl+H = wkHatFun.
- Local lines: ShowChatMessage (chat) + a ~4 s note top left (world text box; also in replays, where the chat never opens).
- BYO missing → one local note per room / match with how to get it.
- Cache bug found: `g_objForId` pointed into the other map after a switch (drums became bananas) → cleared on switch.
- **Announcement fix (affects the released modules too!)**: the in-game chat announcement hooked process<sub>chat</sub> (0x52C140), which runs only while the chat is used (frame 10189 in one game, never in short ones). Now ProcessInput (0x5305E0, every frame, EAX = runtime, WormForge PROCESS<sub>INPUT</sub>), queue = \[runtime+0x28\] (checked: 0x52CB17 mov eax,\[esi+0x28\]), sent at frame 50 – live ✓. wkMinimal / wkWormsOne / wkGORILLAdotBAS / wkOscilloscope still have the old trigger.
- Telegram (GUNNER): now and then "\<WORM\> IS WEARING A \<ADJ\> \<HAT\>." with wkHatFun (hash of name + turn) – untested.
- **Crash at the start of a 2nd match** from the end lobby – found + fixed: `findMasks` runs once per match (g<sub>ddgame</sub> is reset per match) and appended 22 entries to `g_masks[32]` without resetting `g_nMasks` → match 2 wrote past the array into `origWormMessage` → W:A jumped into garbage. Now reset + bounds check; aik: 3 matches in a row stable ✓. newMatch also resets render queue, runtime, toast, text-bitmap map, osc afterglow (stale pointers). Released single modules: wkMinimal fixed 2026-12-12 (newMatch + announcement via OnChatInput from the worm render hook, commits e407c95 + 350797e; see its README). **TODO here**: ProcessInput only runs on the machine on turn and the hand-made PlayerChat from a client not on turn never arrives – port the wkMinimal announcement (render trigger + OnChatInput). wkWormsOne / wkGORILLAdotBAS / wkOscilloscope (superseded) still have the stale DDGame + old announcement trigger.
- Water: deep-water rect 32 px lower (`W1DeepDrop`); aik: still not 100 % – parked.

# worms1: hats (2026-12-11)

Mini hat MiniHat=4 (brim 3 + crown 1 on the eye) per drawn cell, anchored to the worm body's cell (an extra drawn after it – rope cuff – made it float). Game sprites used as hats by wkHatFun (e.g. hmissil1/sheeplau) count as hats. Demo of this build: pending.

# Next

- Release layout + export script (one repo "wkBallisticHistory"), README per look, one TUS thread.
- Later: sounds per look via wkSoundbankFun (after that module exists).
- **Next version (no hotfix, aik 2026-12-12)**: invisible worms (Invisibility utility) – `hookWormMessage` calls `drawWorm()` unconditionally, so the look's worm (block worm, chimp, vector worm …) is most likely drawn even when the game skips the invisible worm's sprites. Decide per look: hide (`if (g_nHidden)`) or show a deliberate "invisible" variant like wkMinimal's outline. Not a league module, so low priority. Port the in-game announcement fix from wkMinimal in the same go.
- **Idea (aik 2026-12-12, future)**: generate look-specific maps from the lobby, e.g. GORILLA.BAS skyscrapers for the gorilla look (also Scorched-style hills, Artillery-Duel mountains …). Material: Impossible's OpenWorms Map Editor (open .BIT/.LEV decoder/encoder + LEV generator, `../quellen/OpenWorms-Map-Editor/`, **no licence file** → learn from it, ask before reusing code), and how W:A sets/transfers a map in the lobby (Map-Bibliothek idea, CLAUDE.md item 7).

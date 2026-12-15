# Third-party material

- **IBM EGA 8×14 font** (`ibm-ega-8x14.bin` in the look folders): from *The Ultimate Oldschool PC Font Pack* v2.2 by
  **VileR** (https://int10h.org/oldschool-pc-fonts/), file `Bm437_IBM_EGA_8x14.FON`, licensed **CC BY-SA 4.0**
  (`LICENSE-font.txt`). Converted unchanged to 256 × 14 raw bytes; the converted file stays under CC BY-SA 4.0.
- **MinHook** (Tsuda Kageyu, BSD 2-clause) – compiled in, not part of this repository.
- **wkcommon** (`third_party/wkcommon/`): aik's shared WormKit helpers, MIT like this repository (a copy is kept in
  each repository). The announcement code in it uses the patterns credited below (wkTerrainSync / wkRealTime, WormForge).
- Hook patterns and research from wkHatFun, wkMinimal, wkWormsOne, wkGORILLAdotBAS, wkOscilloscope (same author),
  wkTerrainSync / wkRealTime (lobby + chat functions, WTFPL), wkJellyWorm (land redraw, bitmap layout, WTFPL),
  WormForge (display blit, text boxes, ProcessInput / match chat), rUNaW4y's wkRGBA (worm labels) – see the notes.
- **No Team17 or Microsoft material.** Worms 1 and GORILLA.BAS graphics are never included: the module reads your own
  Worms 1 files at run time (BYO), and `tools/byo_gorilla.py` draws the gorillas locally from your own GORILLA.BAS.
  Everything shipped (chimps, tanks, cannons, water, vector figures) is our own, made by the scripts in `tools/`.

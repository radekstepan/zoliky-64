# Assets

Zoliky/64 has no binary asset files: every graphic is generated from Python
definitions so it can be inspected, versioned and rebuilt.

* `tools/art/fontdata.py`, `tiles.py`, `artlib.py` – the 80-glyph hires font,
  card pips, frame cells, felt dither pattern and card-back lattice.
* `tools/art/gen_assets.py` – writes `src/c64/assets_data.c` (run
  `make assets`); the committed file is byte-identical to its output.
* `tools/art/mock_*.py` – Python mock-up renderers used to design the title,
  card faces, game table and font against the reference screenshots in
  `olky-c64-game-development.zip`.
* Card faces, card backs and mini meld cards are drawn at runtime by
  `src/c64/cards_render.c` from the generated glyph and pip data.
* Sound is generated at runtime by `src/c64/sound.c` (SID register writes);
  there are no sample files.

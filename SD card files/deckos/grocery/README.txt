DeckOS Grocery List - SD Card Format
====================================

File: /deckos/grocery/items.txt

You can edit items.txt right on the Cardputer (press E in GROCERY),
over Wi-Fi (Settings > CONNECTIVITY > SHARE FILES), or by pulling the
microSD card and opening items.txt in any plain text editor.

FORMAT:
  - Lines starting with # are comments (ignored).
  - Lines in [brackets] set the category/section for items below them.
  - Every other non-blank line is one grocery item.
  - Blank lines are ignored.

EXAMPLE:
  # My weekend list
  [Produce]
  Apples
  Spinach

  [Pantry]
  Pasta
  Olive oil

Save the file as plain UTF-8 / ASCII text (keep the .txt extension).
If you delete items.txt, DeckOS recreates the neutral starter list.

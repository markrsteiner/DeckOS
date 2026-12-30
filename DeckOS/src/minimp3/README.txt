minimp3 by lieff, https://github.com/lieff/minimp3 (CC0 1.0, public domain; see LICENSE).
Vendored unchanged from commit a86cb039a949337a271c7a342a73b3392628a882 (2026-12-13), minimp3.h sha256
4cad6217a2aacbe0a0b3daef92832dc8b3c9157fead653b22d8e725708fb49a1.
Don't go back to an older one: 601b520 (2026-12-11) stopped damaged audio from reading memory past the end of its data.
DeckOS's audio engine decodes with it. The implementation is compiled once, in
DeckOS/src/minimp3/minimp3.cpp (#define MINIMP3_IMPLEMENTATION).
Note: mp3dec_decode_frame() keeps a ~16 KB scratch struct on the stack, so the decode task needs a 20 KB+ stack.

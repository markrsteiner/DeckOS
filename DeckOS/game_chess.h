// =====================================================================
//  CHESS: full legal chess (castling, en passant, promotion, check,
//  checkmate, stalemate, 50-move, threefold & material draws, undo)
//  with a 4-tier honest alpha-beta engine (iterative deepening, TT,
//  quiescence, killer moves, tapered PST, and compact opening book).
// =====================================================================
#pragma once
#include "games_common.h"

namespace Chess {

// Piece encoding: 0=empty, 1..6=White (P,N,B,R,Q,K), 9..14=Black (P,N,B,R,Q,K)
enum PieceType : uint8_t { PT_NONE = 0, PT_P = 1, PT_N = 2, PT_B = 3, PT_R = 4, PT_Q = 5, PT_K = 6 };
constexpr uint8_t BLACK_BIT = 8;
inline uint8_t pieceType(uint8_t p) { return p & 7; }
inline uint8_t pieceColor(uint8_t p) { return (p & BLACK_BIT) ? 1 : 0; }   // 0=White, 1=Black
inline uint8_t makePiece(uint8_t color, uint8_t pt) { return (uint8_t)(pt | (color ? BLACK_BIT : 0)); }

// Castling flags
constexpr uint8_t CR_WK = 1, CR_WQ = 2, CR_BK = 4, CR_BQ = 8;

struct Move {
  uint8_t from = 0, to = 0, promo = 0, flags = 0;
  // flags: 1=ep, 2=castle
  bool valid() const { return from != to; }
  bool operator==(const Move& o) const { return from == o.from && to == o.to && promo == o.promo; }
};

struct UndoRec {
  Move m;
  uint8_t captured = 0;
  uint8_t castle = 0;
  int8_t epSq = -1;
  uint16_t halfmove = 0;
  uint32_t hash = 0;
};

struct TTEntry {
  uint32_t key = 0;
  int16_t score = 0;
  int8_t depth = -1;
  uint8_t flag = 0;   // 0=empty, 1=exact, 2=lower, 3=upper
  uint8_t from = 0, to = 0, promo = 0, pad = 0;
};

// Base material values (centipawns)
static constexpr int16_t MAT_VAL[7] = { 0, 100, 320, 330, 500, 900, 20000 };

// Tapered piece-square tables from White's perspective (index 0=a8 .. 63=h1). They started from Tomasz Michniewski's
// "Simplified Evaluation Function" (Chess Programming Wiki).
static constexpr int8_t PST_P[64] = {
   0,  0,  0,  0,  0,  0,  0,  0,
  50, 50, 50, 50, 50, 50, 50, 50,
  10, 10, 20, 30, 30, 20, 10, 10,
   5,  5, 10, 27, 27, 10,  5,  5,
   0,  0,  0, 24, 24,  0,  0,  0,
   5, -5,-10,  0,  0,-10, -5,  5,
   5, 10, 10,-22,-22, 10, 10,  5,
   0,  0,  0,  0,  0,  0,  0,  0
};
static constexpr int8_t PST_N[64] = {
 -50,-40,-30,-30,-30,-30,-40,-50,
 -40,-20,  0,  0,  0,  0,-20,-40,
 -30,  0, 10, 15, 15, 10,  0,-30,
 -30,  5, 15, 22, 22, 15,  5,-30,
 -30,  0, 15, 22, 22, 15,  0,-30,
 -30,  5, 10, 15, 15, 10,  5,-30,
 -40,-20,  0,  5,  5,  0,-20,-40,
 -50,-40,-30,-30,-30,-30,-40,-50
};
static constexpr int8_t PST_B[64] = {
 -20,-10,-10,-10,-10,-10,-10,-20,
 -10,  0,  0,  0,  0,  0,  0,-10,
 -10,  0,  8, 10, 10,  8,  0,-10,
 -10,  6,  8, 12, 12,  8,  6,-10,
 -10,  0, 12, 12, 12, 12,  0,-10,
 -10, 10, 10, 10, 10, 10, 10,-10,
 -10,  6,  0,  0,  0,  0,  6,-10,
 -20,-10,-10,-10,-10,-10,-10,-20
};
static constexpr int8_t PST_R[64] = {
   0,  0,  0,  0,  0,  0,  0,  0,
   5, 10, 10, 10, 10, 10, 10,  5,
  -5,  0,  0,  0,  0,  0,  0, -5,
  -5,  0,  0,  0,  0,  0,  0, -5,
  -5,  0,  0,  0,  0,  0,  0, -5,
  -5,  0,  0,  0,  0,  0,  0, -5,
  -5,  0,  0,  0,  0,  0,  0, -5,
   0,  0,  0,  6,  6,  0,  0,  0
};
static constexpr int8_t PST_Q[64] = {
 -20,-10,-10, -5, -5,-10,-10,-20,
 -10,  0,  0,  0,  0,  0,  0,-10,
 -10,  0,  5,  5,  5,  5,  0,-10,
  -5,  0,  5,  5,  5,  5,  0, -5,
   0,  0,  5,  5,  5,  5,  0, -5,
 -10,  5,  5,  5,  5,  5,  0,-10,
 -10,  0,  5,  0,  0,  0,  0,-10,
 -20,-10,-10, -5, -5,-10,-10,-20
};
static constexpr int8_t PST_K_MG[64] = {
 -30,-40,-40,-50,-50,-40,-40,-30,
 -30,-40,-40,-50,-50,-40,-40,-30,
 -30,-40,-40,-50,-50,-40,-40,-30,
 -30,-40,-40,-50,-50,-40,-40,-30,
 -20,-30,-30,-40,-40,-30,-30,-20,
 -10,-20,-20,-20,-20,-20,-20,-10,
  20, 20,  0,  0,  0,  0, 20, 20,
  20, 32, 10,  0,  0, 10, 32, 20
};
static constexpr int8_t PST_K_EG[64] = {
 -50,-40,-30,-20,-20,-30,-40,-50,
 -30,-20,-10,  0,  0,-10,-20,-30,
 -30,-10, 20, 30, 30, 20,-10,-30,
 -30,-10, 30, 40, 40, 30,-10,-30,
 -30,-10, 30, 40, 40, 30,-10,-30,
 -30,-10, 20, 30, 30, 20,-10,-30,
 -30,-30,  0,  0,  0,  0,-30,-30,
 -50,-30,-30,-30,-30,-30,-30,-50
};

// Lightweight deterministic 32-bit Zobrist hash (computed on the fly, 0 bytes table RAM!).
inline uint32_t zMix(uint32_t x) {
  x ^= x >> 16; x *= 0x7FEB352Du; x ^= x >> 15; x *= 0x846CA68Bu; x ^= x >> 16;
  return x;
}
inline uint32_t zPieceSq(uint8_t p, int sq) { return zMix((uint32_t)(p * 64 + sq + 1) * 0x9E3779B1u); }

// 12x12 pixel chess piece silhouettes in Flash (1 = body, 0 = transparent).
// Drawn with an outline in the contrasting color so both White & Black read sharply on 14x14 squares.
static constexpr uint16_t PIECE_SPRITE[7][12] = {
  // empty
  {0},
  // Pawn
  {0x000,0x000,0x0C0,0x1E0,0x1E0,0x0C0,0x0C0,0x1E0,0x1E0,0x3F0,0x3F0,0x000},
  // Knight
  {0x000,0x0E0,0x1F0,0x3F8,0x3D8,0x3F0,0x1E0,0x1E0,0x3E0,0x3F0,0x7F8,0x000},
  // Bishop
  {0x000,0x0C0,0x1E0,0x3F0,0x370,0x3F0,0x1E0,0x0C0,0x1E0,0x3F0,0x7F8,0x000},
  // Rook
  {0x000,0x36C,0x36C,0x3FC,0x3FC,0x1F8,0x1F8,0x1F8,0x1F8,0x3FC,0x7FE,0x000},
  // Queen
  {0x000,0x492,0x492,0x6DB,0x3FC,0x3FC,0x1F8,0x1F8,0x3FC,0x3FC,0x7FE,0x000},
  // King
  {0x0C0,0x1E0,0x0C0,0x336,0x7FE,0x7FE,0x3FC,0x1F8,0x1F8,0x3FC,0x7FE,0x000}
};

// Compact Flash opening book: move sequence encoded as algebraic-square strings ("e2e4", "e7e5", ...).
struct BookLine { const char* seq; };
static const BookLine OPENING_BOOK[] = {
  // vs e4: Sicilian, French, e5 Ruy/Italian
  { "e2e4 e7e5 g1f3 b8c6 f1b5 a7a6 b5a4 g8f6" },
  { "e2e4 e7e5 g1f3 b8c6 f1c4 f8c5" },
  { "e2e4 e7e5 g1f3 b8c6 d2d4 e5d4 f3d4 g8f6" },
  { "e2e4 c7c5 g1f3 d7d6 d2d4 c5d4 f3d4 g8f6 b1c3 a7a6" },
  { "e2e4 c7c5 g1f3 e7e6 d2d4 c5d4 f3d4 b8c6" },
  { "e2e4 e7e6 d2d4 d7d5 b1c3 g8f6" },
  { "e2e4 c7c6 d2d4 d7d5 b1c3 d5e4" },
  // vs d4: QGD, Nimzo/Indian
  { "d2d4 d7d5 c2c4 e7e6 b1c3 g8f6" },
  { "d2d4 d7d5 c2c4 c7c6 g1f3 g8f6" },
  { "d2d4 g8f6 c2c4 e7e6 b1c3 f8b4" },
  { "d2d4 g8f6 c2c4 g7g6 b1c3 f8g7" },
  // vs c4 / Nf3
  { "c2c4 e7e5 b1c3 g8f6" },
  { "g1f3 d7d5 d2d4 g8f6" },
  { "g1f3 g8f6 c2c4 g7g6" }
};

struct Engine {
  static constexpr int MAX_PLY = 10;
  static constexpr int MAX_MOVES = 96;
  static constexpr int TT_SIZE = 1024;   // 12 bytes each: 12 KB
  static constexpr int TT_MASK = TT_SIZE - 1;
  static constexpr int MAX_HISTORY = 160;

  uint8_t board[64] = {};
  uint8_t side = 0;         // 0=White, 1=Black
  uint8_t castle = 0;
  int8_t epSq = -1;
  uint16_t halfmove = 0;
  uint32_t hash = 0;
  int kingSq[2] = { 60, 4 };

  UndoRec history[MAX_HISTORY];
  int histLen = 0;
  int movesForgotten = 0;   // half moves too old to take back
  Move moveBuf[MAX_PLY + 2][MAX_MOVES];
  Move killers[MAX_PLY + 2][2];
  TTEntry tt[TT_SIZE];

  // Search control
  uint32_t nodes = 0;
  int scoreBuf[MAX_PLY + 2][MAX_MOVES];   // here, not on the task's small stack: a search goes 10 deep
  uint32_t stopAtMs = 0;
  bool aborted = false;

  // UI state
  int cursorSq = 52;   // e2
  int selectedSq = -1;
  Move lastMove;
  char lastMoveStr[12] = "";
  bool gameOver = false;
  char statusMsg[28] = "Your turn";
  bool whiteInCheck = false;
  bool blackInCheck = false;
  bool promoPending = false;
  Move promoMove;
  int promoChoice = 0;  // 0=Q,1=R,2=B,3=N
  bool thinking = false;
  GameDifficulty diff = DIFF_MEDIUM;
  Move legalHints[32];
  int legalHintCount = 0;
  bool resultRecorded = false;
  int8_t countedAs = 0;   // 1 a win, -1 a loss: taken back when the last move is

  void computeHash() {
    uint32_t h = side ? 0xA3C59AC3u : 0u;
    h ^= zMix(castle + 100);
    if (epSq >= 0) h ^= zMix(epSq + 200);
    for (int i = 0; i < 64; ++i)
      if (board[i]) h ^= zPieceSq(board[i], i);
    hash = h;
  }

  void reset() {
    diff = currentDifficulty();
    memset(board, 0, sizeof(board));
    static const uint8_t back[8] = { PT_R, PT_N, PT_B, PT_Q, PT_K, PT_B, PT_N, PT_R };
    for (int f = 0; f < 8; ++f) {
      board[f] = makePiece(1, back[f]);
      board[8 + f] = makePiece(1, PT_P);
      board[48 + f] = makePiece(0, PT_P);
      board[56 + f] = makePiece(0, back[f]);
    }
    side = 0;
    castle = CR_WK | CR_WQ | CR_BK | CR_BQ;
    epSq = -1;
    halfmove = 0;
    kingSq[0] = 60; kingSq[1] = 4;
    histLen = movesForgotten = 0;
    countedAs = 0;
    cursorSq = 52;
    selectedSq = -1;
    lastMove = Move();
    lastMoveStr[0] = 0;
    gameOver = false;
    promoPending = false;
    thinking = false;
    whiteInCheck = blackInCheck = false;
    legalHintCount = 0;
    resultRecorded = false;
    strcpy(statusMsg, "Your turn (White)");
    memset(tt, 0, sizeof(tt));
    memset(killers, 0, sizeof(killers));
    computeHash();
  }

  bool isAttacked(int sq, uint8_t byColor) const {
    int r = sq >> 3, f = sq & 7;
    // Pawn attacks
    int pr = byColor == 0 ? r + 1 : r - 1;
    if (pr >= 0 && pr < 8) {
      uint8_t ep = makePiece(byColor, PT_P);
      if (f > 0 && board[pr * 8 + f - 1] == ep) return true;
      if (f < 7 && board[pr * 8 + f + 1] == ep) return true;
    }
    // Knights
    static const int8_t nd[8][2] = {{-2,-1},{-2,1},{-1,-2},{-1,2},{1,-2},{1,2},{2,-1},{2,1}};
    uint8_t en = makePiece(byColor, PT_N);
    for (int i = 0; i < 8; ++i) {
      int nr = r + nd[i][0], nf = f + nd[i][1];
      if ((unsigned)nr < 8 && (unsigned)nf < 8 && board[nr * 8 + nf] == en) return true;
    }
    // King
    uint8_t ek = makePiece(byColor, PT_K);
    for (int dr = -1; dr <= 1; ++dr)
      for (int df = -1; df <= 1; ++df)
        if (dr || df) {
          int nr = r + dr, nf = f + df;
          if ((unsigned)nr < 8 && (unsigned)nf < 8 && board[nr * 8 + nf] == ek) return true;
        }
    // Sliders: orthogonals (R,Q)
    static const int8_t od[4][2] = {{-1,0},{1,0},{0,-1},{0,1}};
    uint8_t er = makePiece(byColor, PT_R), eq = makePiece(byColor, PT_Q);
    for (int d = 0; d < 4; ++d) {
      int nr = r + od[d][0], nf = f + od[d][1];
      while ((unsigned)nr < 8 && (unsigned)nf < 8) {
        uint8_t p = board[nr * 8 + nf];
        if (p) { if (p == er || p == eq) return true; break; }
        nr += od[d][0]; nf += od[d][1];
      }
    }
    // Sliders: diagonals (B,Q)
    static const int8_t dd[4][2] = {{-1,-1},{-1,1},{1,-1},{1,1}};
    uint8_t eb = makePiece(byColor, PT_B);
    for (int d = 0; d < 4; ++d) {
      int nr = r + dd[d][0], nf = f + dd[d][1];
      while ((unsigned)nr < 8 && (unsigned)nf < 8) {
        uint8_t p = board[nr * 8 + nf];
        if (p) { if (p == eb || p == eq) return true; break; }
        nr += dd[d][0]; nf += dd[d][1];
      }
    }
    return false;
  }

  bool inCheck(uint8_t color) const {
    return isAttacked(kingSq[color], color ^ 1);
  }

  int generatePseudo(Move* out, bool capturesOnly = false) const {
    int count = 0;
    uint8_t us = side, them = side ^ 1;
    auto push = [&](int f, int t, uint8_t promo = 0, uint8_t flags = 0) {
      if (count < MAX_MOVES) out[count++] = { (uint8_t)f, (uint8_t)t, promo, flags };
    };
    for (int sq = 0; sq < 64; ++sq) {
      uint8_t p = board[sq];
      if (!p || pieceColor(p) != us) continue;
      uint8_t pt = pieceType(p);
      int r = sq >> 3, f = sq & 7;
      if (pt == PT_P) {
        int dir = us == 0 ? -1 : 1;
        int startRank = us == 0 ? 6 : 1;
        int promoRank = us == 0 ? 0 : 7;
        int nr = r + dir;
        if ((unsigned)nr < 8) {
          // Captures
          for (int df : {-1, 1}) {
            int nf = f + df;
            if ((unsigned)nf < 8) {
              int t = nr * 8 + nf;
              if (board[t] && pieceColor(board[t]) == them) {
                if (nr == promoRank) { push(sq, t, PT_Q); push(sq, t, PT_R); push(sq, t, PT_B); push(sq, t, PT_N); }
                else push(sq, t);
              } else if (t == epSq) {
                push(sq, t, 0, 1);
              }
            }
          }
          // Pushes
          int t1 = nr * 8 + f;
          if (!board[t1]) {
            if (nr == promoRank) {
              push(sq, t1, PT_Q);
              if (!capturesOnly) { push(sq, t1, PT_R); push(sq, t1, PT_B); push(sq, t1, PT_N); }
            } else if (!capturesOnly) {
              push(sq, t1);
              if (r == startRank) {
                int t2 = (r + dir * 2) * 8 + f;
                if (!board[t2]) push(sq, t2);
              }
            }
          }
        }
      } else if (pt == PT_N) {
        static const int8_t nd[8][2] = {{-2,-1},{-2,1},{-1,-2},{-1,2},{1,-2},{1,2},{2,-1},{2,1}};
        for (int i = 0; i < 8; ++i) {
          int nr = r + nd[i][0], nf = f + nd[i][1];
          if ((unsigned)nr < 8 && (unsigned)nf < 8) {
            int t = nr * 8 + nf;
            if (!board[t]) { if (!capturesOnly) push(sq, t); }
            else if (pieceColor(board[t]) == them) push(sq, t);
          }
        }
      } else if (pt == PT_K) {
        for (int dr = -1; dr <= 1; ++dr)
          for (int df = -1; df <= 1; ++df)
            if (dr || df) {
              int nr = r + dr, nf = f + df;
              if ((unsigned)nr < 8 && (unsigned)nf < 8) {
                int t = nr * 8 + nf;
                if (!board[t]) { if (!capturesOnly) push(sq, t); }
                else if (pieceColor(board[t]) == them) push(sq, t);
              }
            }
        if (!capturesOnly && !isAttacked(sq, them)) {
          if (us == 0 && sq == 60) {
            if ((castle & CR_WK) && !board[61] && !board[62] && !isAttacked(61, 1) && !isAttacked(62, 1)) push(60, 62, 0, 2);
            if ((castle & CR_WQ) && !board[59] && !board[58] && !board[57] && !isAttacked(59, 1) && !isAttacked(58, 1)) push(60, 58, 0, 2);
          } else if (us == 1 && sq == 4) {
            if ((castle & CR_BK) && !board[5] && !board[6] && !isAttacked(5, 0) && !isAttacked(6, 0)) push(4, 6, 0, 2);
            if ((castle & CR_BQ) && !board[3] && !board[2] && !board[1] && !isAttacked(3, 0) && !isAttacked(2, 0)) push(4, 2, 0, 2);
          }
        }
      } else {
        static const int8_t dirs[8][2] = {{-1,0},{1,0},{0,-1},{0,1},{-1,-1},{-1,1},{1,-1},{1,1}};
        int dStart = (pt == PT_B) ? 4 : 0;
        int dEnd   = (pt == PT_R) ? 4 : 8;
        for (int d = dStart; d < dEnd; ++d) {
          int nr = r + dirs[d][0], nf = f + dirs[d][1];
          while ((unsigned)nr < 8 && (unsigned)nf < 8) {
            int t = nr * 8 + nf;
            if (!board[t]) { if (!capturesOnly) push(sq, t); }
            else {
              if (pieceColor(board[t]) == them) push(sq, t);
              break;
            }
            nr += dirs[d][0]; nf += dirs[d][1];
          }
        }
      }
    }
    return count;
  }

  void makeMoveUnchecked(const Move& m, UndoRec& u) {
    u.m = m;
    u.captured = board[m.to];
    u.castle = castle;
    u.epSq = epSq;
    u.halfmove = halfmove;
    u.hash = hash;

    uint8_t p = board[m.from];
    uint8_t pt = pieceType(p);
    uint8_t us = side;

    hash ^= zPieceSq(p, m.from);
    if (u.captured) hash ^= zPieceSq(u.captured, m.to);
    if (epSq >= 0) hash ^= zMix(epSq + 200);
    hash ^= zMix(castle + 100);

    board[m.from] = 0;
    if (m.flags == 1) {
      int capSq = us == 0 ? m.to + 8 : m.to - 8;
      u.captured = board[capSq];
      hash ^= zPieceSq(board[capSq], capSq);
      board[capSq] = 0;
    }
    uint8_t placed = m.promo ? makePiece(us, m.promo) : p;
    board[m.to] = placed;
    hash ^= zPieceSq(placed, m.to);

    if (m.flags == 2) {
      if (m.to == 62) { hash ^= zPieceSq(board[63], 63) ^ zPieceSq(board[63], 61); board[61] = board[63]; board[63] = 0; }
      else if (m.to == 58) { hash ^= zPieceSq(board[56], 56) ^ zPieceSq(board[56], 59); board[59] = board[56]; board[56] = 0; }
      else if (m.to == 6) { hash ^= zPieceSq(board[7], 7) ^ zPieceSq(board[7], 5); board[5] = board[7]; board[7] = 0; }
      else if (m.to == 2) { hash ^= zPieceSq(board[0], 0) ^ zPieceSq(board[0], 3); board[3] = board[0]; board[0] = 0; }
    }

    if (pt == PT_K) kingSq[us] = m.to;
    // Update castling rights
    if (m.from == 60 || m.to == 60) castle &= ~(CR_WK | CR_WQ);
    if (m.from == 4 || m.to == 4)   castle &= ~(CR_BK | CR_BQ);
    if (m.from == 63 || m.to == 63) castle &= ~CR_WK;
    if (m.from == 56 || m.to == 56) castle &= ~CR_WQ;
    if (m.from == 7 || m.to == 7)   castle &= ~CR_BK;
    if (m.from == 0 || m.to == 0)   castle &= ~CR_BQ;

    epSq = -1;
    if (pt == PT_P && abs((int)m.to - (int)m.from) == 16) epSq = (int8_t)((m.from + m.to) / 2);

    halfmove = (pt == PT_P || u.captured) ? 0 : (uint16_t)(halfmove + 1);
    hash ^= zMix(castle + 100);
    if (epSq >= 0) hash ^= zMix(epSq + 200);
    side ^= 1;
    hash ^= 0xA3C59AC3u;
  }

  void unmakeMove(const UndoRec& u) {
    side ^= 1;
    uint8_t us = side;
    const Move& m = u.m;
    uint8_t p = m.promo ? makePiece(us, PT_P) : board[m.to];
    board[m.from] = p;
    if (m.flags == 1) {
      board[m.to] = 0;
      int capSq = us == 0 ? m.to + 8 : m.to - 8;
      board[capSq] = u.captured;
    } else {
      board[m.to] = u.captured;
    }
    if (m.flags == 2) {
      if (m.to == 62) { board[63] = board[61]; board[61] = 0; }
      else if (m.to == 58) { board[56] = board[59]; board[59] = 0; }
      else if (m.to == 6) { board[7] = board[5]; board[5] = 0; }
      else if (m.to == 2) { board[0] = board[3]; board[3] = 0; }
    }
    if (pieceType(p) == PT_K) kingSq[us] = m.from;
    castle = u.castle;
    epSq = u.epSq;
    halfmove = u.halfmove;
    hash = u.hash;
  }

  bool makeLegalMove(const Move& m, UndoRec& u) {
    makeMoveUnchecked(m, u);
    if (inCheck(side ^ 1)) { unmakeMove(u); return false; }
    return true;
  }

  int generateLegal(Move* out) {
    Move tmp[MAX_MOVES];
    int n = generatePseudo(tmp, false);
    int k = 0;
    UndoRec u;
    for (int i = 0; i < n; ++i) {
      if (makeLegalMove(tmp[i], u)) {
        out[k++] = tmp[i];
        unmakeMove(u);
      }
    }
    return k;
  }

  void formatMove(const Move& m, char* buf, size_t cap) const {
    if (!m.valid()) { buf[0] = 0; return; }
    uint8_t pt = pieceType(board[m.from]);
    if (m.flags == 2) {
      snprintf(buf, cap, "%s", (m.to & 7) == 6 ? "O-O" : "O-O-O");
      return;
    }
    static const char pch[7] = { 0, 0, 'N', 'B', 'R', 'Q', 'K' };
    char f1 = (char)('a' + (m.from & 7)), r1 = (char)('8' - (m.from >> 3));
    char f2 = (char)('a' + (m.to & 7)), r2 = (char)('8' - (m.to >> 3));
    bool capFlag = board[m.to] != 0 || m.flags == 1;
    if (pt == PT_P) {
      if (m.promo) snprintf(buf, cap, "%c%c%c%c=%c", f1, r1, f2, r2, pch[m.promo]);
      else snprintf(buf, cap, "%c%c%c%c%c", f1, r1, capFlag ? 'x' : '-', f2, r2);
    } else {
      snprintf(buf, cap, "%c%c%c%c%c", pch[pt], f1, capFlag ? 'x' : '-', f2, r2);
    }
  }

  bool isInsufficientMaterial() const {
    int minors = 0, heavyOrPawns = 0;
    for (int i = 0; i < 64; ++i) {
      uint8_t pt = pieceType(board[i]);
      if (pt == PT_P || pt == PT_R || pt == PT_Q) heavyOrPawns++;
      else if (pt == PT_N || pt == PT_B) minors++;
    }
    return heavyOrPawns == 0 && minors <= 1;
  }

  int evaluate() const {
    int mg[2] = {0, 0}, eg[2] = {0, 0};
    int bishops[2] = {0, 0};
    int phase = 0;
    static const int phaseW[7] = { 0, 0, 1, 1, 2, 4, 0 };
    for (int sq = 0; sq < 64; ++sq) {
      uint8_t p = board[sq];
      if (!p) continue;
      uint8_t c = pieceColor(p), pt = pieceType(p);
      int idx = c == 0 ? sq : (sq ^ 56);
      int mat = MAT_VAL[pt];
      int pstMg = 0, pstEg = 0;
      switch (pt) {
        case PT_P: pstMg = pstEg = PST_P[idx]; break;
        case PT_N: pstMg = pstEg = PST_N[idx]; break;
        case PT_B: pstMg = pstEg = PST_B[idx]; bishops[c]++; break;
        case PT_R: pstMg = pstEg = PST_R[idx]; break;
        case PT_Q: pstMg = pstEg = PST_Q[idx]; break;
        case PT_K: pstMg = PST_K_MG[idx]; pstEg = PST_K_EG[idx]; break;
      }
      mg[c] += mat + pstMg;
      eg[c] += mat + pstEg;
      phase += phaseW[pt];
    }
    if (bishops[0] >= 2) { mg[0] += 32; eg[0] += 48; }
    if (bishops[1] >= 2) { mg[1] += 32; eg[1] += 48; }
    if (phase > 24) phase = 24;
    int scoreWhite = ((mg[0] - mg[1]) * phase + (eg[0] - eg[1]) * (24 - phase)) / 24;
    return side == 0 ? scoreWhite : -scoreWhite;
  }

  int materialDiffWhite() const {
    int diff = 0;
    static const int simple[7] = { 0, 1, 3, 3, 5, 9, 0 };
    for (int i = 0; i < 64; ++i) {
      uint8_t p = board[i];
      if (!p) continue;
      diff += pieceColor(p) == 0 ? simple[pieceType(p)] : -simple[pieceType(p)];
    }
    return diff;
  }

  int scoreMoveForOrder(const Move& m, int ply, const Move& ttMove) const {
    if (ttMove.valid() && m == ttMove) return 1000000;
    uint8_t victim = m.flags == 1 ? PT_P : pieceType(board[m.to]);
    if (victim) {
      uint8_t attacker = pieceType(board[m.from]);
      return 100000 + MAT_VAL[victim] * 10 - MAT_VAL[attacker];
    }
    if (m.promo) return 90000 + MAT_VAL[m.promo];
    if (ply < MAX_PLY) {
      if (m == killers[ply][0]) return 80000;
      if (m == killers[ply][1]) return 75000;
    }
    return 0;
  }

  int quiesce(int alpha, int beta, int ply) {
    if ((++nodes & 1023u) == 0) {
      if (stopAtMs && millis() >= stopAtMs) { aborted = true; return 0; }
      serviceBackgroundTasks();
      yield();
    }
    int standPat = evaluate();
    if (ply >= MAX_PLY) return standPat;
    if (standPat >= beta) return beta;
    if (standPat > alpha) alpha = standPat;

    Move* moves = moveBuf[ply];
    int n = generatePseudo(moves, true);
    Move none;
    int* scores = scoreBuf[ply];
    for (int i = 0; i < n; ++i) scores[i] = scoreMoveForOrder(moves[i], ply, none);
    UndoRec u;
    for (int i = 0; i < n; ++i) {
      int best = i;
      for (int j = i + 1; j < n; ++j) if (scores[j] > scores[best]) best = j;
      if (best != i) { Move tm = moves[i]; moves[i] = moves[best]; moves[best] = tm; int ts = scores[i]; scores[i] = scores[best]; scores[best] = ts; }
      if (!makeLegalMove(moves[i], u)) continue;
      int sc = -quiesce(-beta, -alpha, ply + 1);
      unmakeMove(u);
      if (aborted) return 0;
      if (sc >= beta) return beta;
      if (sc > alpha) alpha = sc;
    }
    return alpha;
  }

  int negamax(int depth, int alpha, int beta, int ply, bool allowNull) {
    if ((++nodes & 1023u) == 0) {
      if (stopAtMs && millis() >= stopAtMs) { aborted = true; return 0; }
      serviceBackgroundTasks();
      yield();
    }
    if (halfmove >= 100) return 0;
    bool check = inCheck(side);
    if (check && depth <= 0 && ply < MAX_PLY - 1) depth = 1;   // check extension
    if (depth <= 0) return quiesce(alpha, beta, ply);

    int origAlpha = alpha;
    TTEntry& tte = tt[hash & TT_MASK];
    Move ttMove;
    if (tte.flag && tte.key == hash) {
      ttMove = { tte.from, tte.to, tte.promo, 0 };
      if (tte.depth >= depth && ply > 0) {
        int ts = tte.score;
        if (ts > 15000) ts -= ply;
        else if (ts < -15000) ts += ply;
        if (tte.flag == 1) return ts;
        if (tte.flag == 2 && ts >= beta) return ts;
        if (tte.flag == 3 && ts <= alpha) return ts;
      }
    }

    // Null-move pruning (Expert / deep nodes only, never when in check or pure pawn endgame)
    if (allowNull && diff == DIFF_EXPERT && depth >= 3 && !check && ply > 0 && ply < MAX_PLY - 2) {
      bool hasNonPawn = false;
      for (int i = 0; i < 64; ++i) {
        uint8_t p = board[i];
        if (p && pieceColor(p) == side) {
          uint8_t pt = pieceType(p);
          if (pt >= PT_N && pt <= PT_Q) { hasNonPawn = true; break; }
        }
      }
      if (hasNonPawn) {
        int8_t oldEp = epSq;
        uint32_t oldHash = hash;
        if (epSq >= 0) hash ^= zMix(epSq + 200);
        epSq = -1;
        side ^= 1;
        hash ^= 0xA3C59AC3u;
        int nsc = -negamax(depth - 3, -beta, -beta + 1, ply + 1, false);
        side ^= 1;
        epSq = oldEp;
        hash = oldHash;
        if (aborted) return 0;
        if (nsc >= beta) return beta;
      }
    }

    Move* moves = moveBuf[ply];
    int n = generatePseudo(moves, false);
    int* scores = scoreBuf[ply];
    for (int i = 0; i < n; ++i) scores[i] = scoreMoveForOrder(moves[i], ply, ttMove);

    UndoRec u;
    int legalCount = 0;
    int bestScore = -30000;
    Move bestMove;
    for (int i = 0; i < n; ++i) {
      int best = i;
      for (int j = i + 1; j < n; ++j) if (scores[j] > scores[best]) best = j;
      if (best != i) { Move tm = moves[i]; moves[i] = moves[best]; moves[best] = tm; int ts = scores[i]; scores[i] = scores[best]; scores[best] = ts; }
      if (!makeLegalMove(moves[i], u)) continue;
      legalCount++;
      int sc = -negamax(depth - 1, -beta, -alpha, ply + 1, true);
      unmakeMove(u);
      if (aborted) return 0;
      if (sc > bestScore) { bestScore = sc; bestMove = moves[i]; }
      if (sc > alpha) alpha = sc;
      if (alpha >= beta) {
        if (!board[moves[i].to] && moves[i].flags != 1 && ply < MAX_PLY) {
          killers[ply][1] = killers[ply][0];
          killers[ply][0] = moves[i];
        }
        break;
      }
    }

    if (legalCount == 0) return check ? (-20000 + ply) : 0;

    int storeScore = bestScore;
    if (storeScore > 15000) storeScore += ply;
    else if (storeScore < -15000) storeScore -= ply;
    tte.key = hash;
    tte.score = (int16_t)storeScore;
    tte.depth = (int8_t)depth;
    tte.flag = bestScore <= origAlpha ? 3 : bestScore >= beta ? 2 : 1;
    tte.from = bestMove.from; tte.to = bestMove.to; tte.promo = bestMove.promo;
    return bestScore;
  }

  static int parseSq(const char* s) {
    int f = s[0] - 'a', r = '8' - s[1];
    return (unsigned)f < 8 && (unsigned)r < 8 ? (r * 8 + f) : -1;
  }

  bool tryBookMove(Move& outMove) {
    if (diff < DIFF_HARD || histLen > 10) return false;
    Move cands[8];
    int candCount = 0;
    for (const auto& line : OPENING_BOOK) {
      const char* p = line.seq;
      bool match = true;
      for (int i = 0; i < histLen; ++i) {
        while (*p == ' ') p++;
        if (strlen(p) < 4) { match = false; break; }
        int f = parseSq(p), t = parseSq(p + 2);
        if (history[i].m.from != f || history[i].m.to != t) { match = false; break; }
        p += 4;
      }
      if (!match) continue;
      while (*p == ' ') p++;
      if (strlen(p) < 4) continue;
      int f = parseSq(p), t = parseSq(p + 2);
      Move legal[MAX_MOVES];
      int ln = generateLegal(legal);
      for (int i = 0; i < ln; ++i) {
        if (legal[i].from == f && legal[i].to == t && candCount < 8) {
          cands[candCount++] = legal[i];
          break;
        }
      }
    }
    if (!candCount) return false;
    outMove = cands[gameRandInt(candCount)];
    return true;
  }

  Move findBestMove() {
    Move bookMove;
    if (tryBookMove(bookMove)) return bookMove;

    Move legal[MAX_MOVES];
    int ln = generateLegal(legal);
    if (ln == 0) return Move();
    if (ln == 1) return legal[0];

    int maxDepth = diff == DIFF_EASY ? 1 : diff == DIFF_MEDIUM ? 2 : diff == DIFF_HARD ? 3 : 5;
    uint32_t budgetMs = diff == DIFF_EASY ? 200 : diff == DIFF_MEDIUM ? 350 : diff == DIFF_HARD ? 800 : 1850;
    int evalNoise = diff == DIFF_EASY ? 160 : diff == DIFF_MEDIUM ? 38 : 0;

    nodes = 0;
    aborted = false;
    stopAtMs = millis() + budgetMs;

    Move bestOverall = legal[0];
    UndoRec u;
    for (int d = 1; d <= maxDepth; ++d) {
      int bestSc = -30000;
      Move bestAtDepth = bestOverall;
      // Put previous iteration's best first
      for (int i = 1; i < ln; ++i) {
        if (legal[i] == bestOverall) { Move t = legal[0]; legal[0] = legal[i]; legal[i] = t; break; }
      }
      for (int i = 0; i < ln; ++i) {
        makeMoveUnchecked(legal[i], u);
        int sc = timesSeen() >= 2 ? 0 : -negamax(d - 1, -30000, 30000, 1, true);   // a third time is a draw
        unmakeMove(u);
        if (aborted) break;
        if (evalNoise > 0 && d == maxDepth) sc += gameRandInt(evalNoise * 2 + 1) - evalNoise;
        if (sc > bestSc) { bestSc = sc; bestAtDepth = legal[i]; }
      }
      if (!aborted) bestOverall = bestAtDepth;
      else break;
      if (bestSc > 18000) break;   // forced mate found
    }
    return bestOverall;
  }

  // How often this position (same pieces, side, castling, en passant) was on the board before
  int timesSeen() const {
    int seen = 0;
    for (int back = histLen - 1; back >= 0 && back >= histLen - halfmove; --back) seen += history[back].hash == hash;
    return seen;
  }

  void refreshState() {
    whiteInCheck = inCheck(0);
    blackInCheck = inCheck(1);
    Move legal[MAX_MOVES];
    int ln = generateLegal(legal);
    if (ln == 0) {
      gameOver = true;
      if (inCheck(side)) {
        if (side == 0) {
          strcpy(statusMsg, "Checkmate! AI wins");
          if (!resultRecorded) { gamesSave.chessLosses++; countedAs = -1; saveGamesState(); resultRecorded = true; }
        } else {
          strcpy(statusMsg, "Checkmate! You win!");
          if (!resultRecorded) { gamesSave.chessWins++; countedAs = 1; saveGamesState(); resultRecorded = true; }
        }
        gameBeep(side == 0 ? 180 : 880, 180);
      } else {
        strcpy(statusMsg, "Stalemate: a draw");
        resultRecorded = true;
      }
    } else if (halfmove >= 100 || isInsufficientMaterial()) {
      gameOver = true;
      strcpy(statusMsg, halfmove >= 100 ? "Draw: 50 moves" : "Draw: too few men");
      resultRecorded = true;
    } else if (timesSeen() >= 2) {
      gameOver = true;
      strcpy(statusMsg, "Draw: 3 repeats");
      resultRecorded = true;
    } else {
      if (side == 0) strcpy(statusMsg, whiteInCheck ? "You are in CHECK!" : "Your turn (White)");
      else strcpy(statusMsg, blackInCheck ? "AI in check..." : "AI thinking...");
    }
  }

  void commitMove(const Move& m) {
    formatMove(m, lastMoveStr, sizeof(lastMoveStr));
    UndoRec u;
    makeMoveUnchecked(m, u);
    if (histLen == MAX_HISTORY) { memmove(history, history + 1, sizeof(history) - sizeof(history[0])); --histLen; ++movesForgotten; }   // the oldest makes room
    history[histLen++] = u;
    lastMove = m;
    selectedSq = -1;
    legalHintCount = 0;
    gameBeep(u.captured ? 320 : 520, 22);
    refreshState();
  }

  // Takes back your last move and the answer to it
  void undo() {
    int steps = (side == 0 && histLen >= 2) ? 2 : 1;
    for (int i = 0; i < steps && histLen > 0; ++i) unmakeMove(history[--histLen]);
    if (countedAs) {   // the result goes with it
      uint16_t& count = countedAs > 0 ? gamesSave.chessWins : gamesSave.chessLosses;
      if (count) --count;
      countedAs = 0;
      saveGamesState();
    }
    gameOver = false; resultRecorded = false;
    selectedSq = -1; legalHintCount = 0;
    lastMove = histLen > 0 ? history[histLen - 1].m : Move();
    lastMoveStr[0] = 0;
    refreshState();
  }

  void updateHints() {
    legalHintCount = 0;
    if (selectedSq < 0) return;
    Move legal[MAX_MOVES];
    int ln = generateLegal(legal);
    for (int i = 0; i < ln; ++i)
      if (legal[i].from == selectedSq && legalHintCount < 32)
        legalHints[legalHintCount++] = legal[i];
  }
};

// Draw a crisp 12x12 pixel chess piece with contrasting outline centered inside a 14x14 square.
inline void drawPiece(int sqX, int sqY, uint8_t piece) {
  if (!piece) return;
  uint8_t pt = pieceType(piece);
  bool isWhite = pieceColor(piece) == 0;
  uint16_t fill = isWhite ? SLOT_PAPER : SLOT_BLACK;
  uint16_t rim  = isWhite ? SLOT_BLACK : theme.bright;
  int ox = sqX + 1, oy = sqY + 1;
  // Pass 1: 1px outline around silhouette
  for (int r = 0; r < 12; ++r) {
    uint16_t row = PIECE_SPRITE[pt][r];
    if (!row) continue;
    for (int c = 0; c < 12; ++c) {
      if (!(row & (1u << (11 - c)))) continue;
      int px = ox + c, py = oy + r;
      if (px > sqX) screenCanvas.drawPixel(px - 1, py, rim);
      if (px < sqX + 13) screenCanvas.drawPixel(px + 1, py, rim);
      if (py > sqY) screenCanvas.drawPixel(px, py - 1, rim);
      if (py < sqY + 13) screenCanvas.drawPixel(px, py + 1, rim);
    }
  }
  // Pass 2: solid fill
  for (int r = 0; r < 12; ++r) {
    uint16_t row = PIECE_SPRITE[pt][r];
    if (!row) continue;
    for (int c = 0; c < 12; ++c) {
      if (row & (1u << (11 - c)))
        screenCanvas.drawPixel(ox + c, oy + r, fill);
    }
  }
}

inline void drawBoard(const Engine& e) {
  clearScreen();
  drawStatusBar("CHESS");

  constexpr int BX = 4, BY = 19, SQ = 14;
  screenCanvas.drawRect(BX - 1, BY - 1, SQ * 8 + 2, SQ * 8 + 2, theme.dim);
  for (int r = 0; r < 8; ++r) {
    for (int f = 0; f < 8; ++f) {
      int sq = r * 8 + f;
      int sx = BX + f * SQ, sy = BY + r * SQ;
      bool light = ((r + f) & 1) == 0;
      uint16_t bg = light ? theme.dim : theme.dark;
      if (e.lastMove.valid() && (sq == e.lastMove.from || sq == e.lastMove.to)) bg = theme.info;
      screenCanvas.fillRect(sx, sy, SQ, SQ, bg);
      if ((e.whiteInCheck && sq == e.kingSq[0]) || (e.blackInCheck && sq == e.kingSq[1]))
        screenCanvas.drawRect(sx, sy, SQ, SQ, theme.alert);
      drawPiece(sx, sy, e.board[sq]);
      if (sq == e.selectedSq) {
        screenCanvas.drawRect(sx, sy, SQ, SQ, theme.bright);
        screenCanvas.drawRect(sx + 1, sy + 1, SQ - 2, SQ - 2, theme.bright);
      } else if (sq == e.cursorSq && !e.promoPending) {
        screenCanvas.drawRect(sx, sy, SQ, SQ, theme.accent);
      }
    }
  }
  // Legal target dots
  for (int i = 0; i < e.legalHintCount; ++i) {
    int t = e.legalHints[i].to;
    int tx = BX + (t & 7) * SQ + SQ / 2;
    int ty = BY + (t >> 3) * SQ + SQ / 2;
    if (e.board[t]) screenCanvas.drawCircle(tx, ty, 6, theme.good);
    else screenCanvas.fillCircle(tx, ty, 2, theme.good);
  }

  // Right info panel
  int px = 122;
  screenCanvas.fillRoundRect(px, 19, 114, 112, 4, theme.dark);
  screenCanvas.drawRoundRect(px, 19, 114, 112, 4, theme.dim);
  screenCanvas.setFont(FONT_SMALL);
  screenCanvas.setTextDatum(top_left);
  screenCanvas.setTextColor(theme.dim);
  screenCanvas.drawString("MOVE " + String((e.histLen + e.movesForgotten) / 2 + 1), px + 6, 24);
  drawDifficultyPill(px + 110, 22, e.diff);

  screenCanvas.setTextDatum(top_left);
  screenCanvas.drawFastHLine(px + 4, 36, 106, theme.background);
  screenCanvas.setTextColor(e.thinking ? theme.accent : (e.whiteInCheck && e.side == 0) ? theme.alert : theme.normal);
  screenCanvas.drawString(fitTextToWidth(e.thinking ? "AI THINKING" : e.statusMsg, 102), px + 6, 40);
  if (e.thinking) drawRefreshSpinner(px + 96, 56);

  // Last move & material
  screenCanvas.setTextColor(theme.info);
  screenCanvas.drawString("LAST", px + 6, 56);
  screenCanvas.setTextColor(theme.bright);
  screenCanvas.drawString(e.lastMoveStr[0] ? e.lastMoveStr : "--", px + 40, 56);

  int mat = e.materialDiffWhite();
  char mbuf[20];
  snprintf(mbuf, sizeof(mbuf), "%s%d", mat > 0 ? "+" : "", mat);
  screenCanvas.setTextColor(theme.info);
  screenCanvas.drawString("LEAD", px + 6, 70);
  screenCanvas.setTextColor(mat > 0 ? theme.good : mat < 0 ? theme.alert : theme.normal);
  screenCanvas.drawString(mbuf, px + 40, 70);

  char sqBuf[6];
  snprintf(sqBuf, sizeof(sqBuf), "%c%c", 'a' + (e.cursorSq & 7), '8' - (e.cursorSq >> 3));
  screenCanvas.setTextColor(theme.info);
  screenCanvas.drawString("SQ", px + 6, 84);
  screenCanvas.setTextColor(theme.accent);
  screenCanvas.drawString(sqBuf, px + 40, 84);

  char recBuf[24];
  snprintf(recBuf, sizeof(recBuf), "Won %u  Lost %u", gamesSave.chessWins, gamesSave.chessLosses);
  screenCanvas.setTextColor(theme.normal);
  screenCanvas.drawString(fitTextToWidth(recBuf, 104), px + 6, 98);
  int keyX = px + 6;
  for (const auto& key : { std::pair<const char*, const char*>("U", "undo"), std::pair<const char*, const char*>("N", "new") }) {
    keyX += drawHintCap(key.first, keyX, 119) + 3;
    screenCanvas.setTextColor(theme.normal); screenCanvas.drawString(key.second, keyX, 119);
    keyX += screenCanvas.textWidth(key.second) + 10;
  }

  if (e.promoPending) {
    static const char* const pNames[4] = { "Q", "R", "B", "N" };
    screenCanvas.fillRoundRect(px + 6, 80, 102, 42, 3, theme.background);
    screenCanvas.drawRoundRect(px + 6, 80, 102, 42, 3, theme.accent);
    screenCanvas.setTextDatum(top_center);
    screenCanvas.setTextColor(theme.accent);
    screenCanvas.drawString("PROMOTE TO:", px + 57, 84);
    for (int i = 0; i < 4; ++i) {
      int bx = px + 11 + i * 24;
      bool sel = i == e.promoChoice;
      screenCanvas.fillRoundRect(bx, 98, 20, 18, 2, sel ? theme.bright : theme.dark);
      screenCanvas.setTextDatum(middle_center);
      screenCanvas.setTextColor(sel ? SLOT_BLACK : theme.normal);
      screenCanvas.drawString(pNames[i], bx + 10, 108);
    }
  }

  drawHintBarPages(";.,/ move  OK pick  DEL back", "U undo  N new  DEL back");
}

} // namespace Chess

inline void runChessGame() {
  auto e = newGame<Chess::Engine>("CHESS");
  if (!e) return;
  e->reset();
  for (;;) {
    M5Cardputer.update();
    if (!e->gameOver && e->side == 1 && !e->promoPending) {
      e->thinking = true;
      Chess::drawBoard(*e);
      presentFrame();
      Chess::Move aiMove = e->findBestMove();
      e->thinking = false;
      if (aiMove.valid()) e->commitMove(aiMove);
      else e->refreshState();
      Chess::drawBoard(*e);
      presentFrame();
      continue;
    }

    KeyPress key = readNavigationKey();
    if (key.any) {
      if (key.back) {
        if (e->promoPending) { e->promoPending = false; }
        else if (e->selectedSq >= 0) { e->selectedSq = -1; e->legalHintCount = 0; }
        else if (e->histLen < 2 || e->gameOver || askYesNo("CHESS", "Leave this game?")) { releaseGameSpeaker(); return; }
      } else if (e->promoPending) {
        if (key.left)  e->promoChoice = (e->promoChoice + 3) % 4;
        if (key.right) e->promoChoice = (e->promoChoice + 1) % 4;
        if (key.enter || key.space) {
          static const uint8_t map[4] = { Chess::PT_Q, Chess::PT_R, Chess::PT_B, Chess::PT_N };
          e->promoMove.promo = map[e->promoChoice];
          e->promoPending = false;
          e->commitMove(e->promoMove);
        }
      } else {
        char c = key.typedCharacter;
        if (c == 'n' || c == 'N') { if (e->histLen < 2 || e->gameOver || askYesNo("CHESS", "Start a new game?")) e->reset(); }
        else if ((c == 'u' || c == 'U') && e->histLen > 0 && !e->thinking) {
          e->undo();
        } else if (!e->gameOver) {
          int r = e->cursorSq >> 3, f = e->cursorSq & 7;
          if (key.up    && r > 0) r--;
          if (key.down  && r < 7) r++;
          if (key.left  && f > 0) f--;
          if (key.right && f < 7) f++;
          e->cursorSq = r * 8 + f;

          if (key.enter || key.space) {
            if (e->selectedSq < 0) {
              uint8_t p = e->board[e->cursorSq];
              if (p && Chess::pieceColor(p) == 0) {
                e->selectedSq = e->cursorSq;
                e->updateHints();
              }
            } else if (e->cursorSq == e->selectedSq) {
              e->selectedSq = -1;
              e->legalHintCount = 0;
            } else {
              bool moved = false;
              for (int i = 0; i < e->legalHintCount; ++i) {
                if (e->legalHints[i].to == e->cursorSq) {
                  if (e->legalHints[i].promo) {
                    e->promoMove = e->legalHints[i];
                    e->promoChoice = 0;
                    e->promoPending = true;
                  } else {
                    e->commitMove(e->legalHints[i]);
                  }
                  moved = true;
                  break;
                }
              }
              if (!moved) {
                uint8_t p = e->board[e->cursorSq];
                if (p && Chess::pieceColor(p) == 0) {
                  e->selectedSq = e->cursorSq;
                  e->updateHints();
                } else {
                  e->selectedSq = -1;
                  e->legalHintCount = 0;
                }
              }
            }
          }
        }
      }
    }
    Chess::drawBoard(*e);
    presentFrame();
    waitGameFrame(28);
  }
}

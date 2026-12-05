# TIAN Predator V2 — Ghost Domination (GPL-3.0-or-later)

Experimental legal-chess Stockfish fork, based on TIAN Predator V1.
Stockfish's original move generation, NNUE, and authorship/license remain intact.

## What changed
- At most six completed main-thread PV candidates (three in the late endgame).
- Map safe mobility and activity for each piece; asymmetric threats; six board regions;
  protected penetration, enemy escape squares, central and forward control, and king rings.
- Analyze every legal enemy reply for safe mobility, pawn advances, development,
  available captures, equal exchanges, and immediate SEE-positive punishment.
- Reward quiet, non-capturing double threats and check-with-threat from safe squares.
- Probe concrete mate-in-one replies when the enemy king has few safe exits and there
  are at most 18 replies. Native Stockfish mate search overrides style preferences.
- Penalize risky captures, equal exchanges, passive moves, repetition, and mirrored formations.
- Favor legal two-square pawn pushes, advanced pawns, queen promotion, and castling.
- Black is given stronger forward-space pressure. King's active mobility is emphasized only in endgame.
- Gedult/Barnes (1.f3) is deliberately selected from the exact standard start position
  by default. Optional UCI setting: setoption name Predator Gedult value false.
- In explicit MultiPV > 1, strength handicap, go mate, or root tablebase mode,
  style reranking is bypassed. In very short searches it falls back to the native best move.
- Tolerance in native internal units: 440 opening, 520 middlegame, 180 late endgame.
  These are intentionally aggressive experimental weights, NOT UCI centipawns.
  Mate and tablebase values are kept objective.

These are heuristics, not guarantees of human blunders or invulnerability. SEE is
an approximation, and extra candidates can reduce depth and Elo. Always use where
engine assistance is allowed. No illegal moves, no changes to a host app.

## Android build
Unzip the archive over your existing V1 source repository. From the repository:
1. git add src/predator.h src/search.cpp src/thread.cpp src/engine.cpp src/misc.cpp tests/predator_v2.cpp PREDATOR_README.md .github/workflows/predator-v2-android.yml
2. git commit -m "Predator V2 Ghost Domination"
3. git push origin main
4. gh workflow run predator-v2-android.yml
5. Wait for success and download the artifact TIAN-PREDATOR-V2-ANDROID.
The new executable is TIAN_PREDATOR_V2_ANDROID, with the original NNUE embedded
by the upstream NDK build and a static C++ runtime. Existing V1 workflow is not overwritten.

## Host-only regression test
From src, with GCC 14:
    g++ -std=c++17 -O2 -ffunction-sections -fdata-sections -I. ../tests/predator_v2.cpp position.cpp movegen.cpp attacks.cpp bitboard.cpp misc.cpp uci.cpp -Wl,--gc-sections -pthread -o /tmp/predator_v2_test
    /tmp/predator_v2_test

Full Android runtime/playing strength still need testing. No binary or NNUE
weights are included in the source ZIP; workflow downloads and embeds the net.

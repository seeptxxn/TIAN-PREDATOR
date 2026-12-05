# TIAN Predator V1 — experimental Stockfish fork
GPL v3; original Stockfish authors and license retained. Modified search.cpp, misc.cpp, added src/predator.h.
Default single-PV play searches up to four candidates internally and reranks exact non-decisive scores within 160 internal Stockfish units. Style favors asymmetric threats, multiple board zones, restricted escape squares, activity, counterpressure, safe captures; penalizes quiet pawn moves, risky moves and equal exchanges. Clear best immediate SEE-positive captures and decisive scores bypass reranking. Threat maps are heuristic, not a human blunder probability model. No guarantee of avoiding sacrifices or winning tempo. Explicit MultiPV > 1 or strength handicap disables the policy.
Syntax checked with GCC 14; full linking, NNUE and Android runtime not tested. The source archive does not include NNUE weights or Android NDK.
## Android build (Linux host)
Install Android NDK r27c or later, make, and curl. Set PATH to the NDK toolchain bin directory (replace path below):
```
export PATH=/path/to/android-ndk/toolchains/llvm/prebuilt/linux-x86_64/bin:$PATH
cd src
make -j4 build ARCH=armv8 COMP=ndk
cp stockfish tian-predator-arm64
```
The upstream build downloads its required NNUE network. Android target API 29, ARM64. Use only in analysis, training, or engine-permitted games.

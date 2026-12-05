// Standalone regression tests for Predator's root heuristic. No NNUE required.
#include "predator.h"
#include "uci.h"
#include <cassert>
#include <iostream>
#include <memory>
#include <random>

using namespace Stockfish;

static void exercise(Position& p, int count) {
    const auto key = p.key();
    const auto fen = p.fen();
    const auto a = Predator::control(p, p.side_to_move());
    const auto b = Predator::control(p, ~p.side_to_move());
    const auto before = Predator::shape(p, p.side_to_move(), a, b);
    const auto danger = Predator::shape(p, ~p.side_to_move(), b, a);
    Search::RootMoves roots;
    for (Move m : MoveList<ALL>(p)) {
        assert(p.legal(m));
        const int style = Predator::style(p, m, before, danger);
        assert(style > -100000 && style < 100000);
        assert(p.fen() == fen && p.key() == key);
        assert(p.pos_is_ok());
        roots.emplace_back(m);
        roots.back().score = roots.back().uciScore = 20 - int(roots.size());
        if (int(roots.size()) >= count) break;
    }
    if (!roots.empty()) {
        const auto pick = Predator::select(p, roots);
        assert(pick < roots.size() && p.legal(roots[pick].pv[0]));
        assert(p.fen() == fen && p.key() == key);
        roots[0].score = mate_in(1);
        assert(Predator::select(p, roots) == 0);
    }
}

int main() {
    auto p = std::make_unique<Position>();
    const char* fens[] = {
        StartFEN,
        "rnbqkbnr/pppppppp/8/8/4P3/8/PPPP1PPP/RNBQKBNR b KQkq - 0 1",
        "r3k2r/ppp2ppp/2n5/3pp3/3PP3/2N5/PPP2PPP/R3K2R w KQkq - 0 12",
        "4k3/8/8/3pP3/8/8/8/4K3 w - d6 0 20",
        "7k/P7/8/8/8/8/8/7K w - - 0 30",
        "7k/5K2/6Q1/8/8/8/8/8 w - - 0 1",
        "4k3/4r3/8/8/8/8/4R3/4K3 w - - 0 1",
        "7k/5K2/6Q1/8/8/8/8/8 b - - 0 1"
    };
    for (auto fen : fens) {
        auto err = p->set(fen, false);
        if (err) { std::cerr << err->what() << " " << fen << '\n'; return 1; }
        exercise(*p, 256);
    }
    assert(!p->set(fens[5], false));
    assert(Predator::mate_one(*p));
    assert(!p->set(fens[7], false));
    assert(MoveList<ALL>(*p).size() == 0 && !p->checkers());
    assert(!p->set("1r1r3k/8/8/4N3/8/8/8/K7 w - - 0 1", false));
    assert(Predator::quiet_punish(*p)); // Nc6 forks both rooks without a capture.
    std::mt19937 rng(1234);
    for (int game = 0; game < 5; ++game) {
        assert(!p->set(StartFEN, false));
        for (int ply = 0; ply < 40; ++ply) {
            MoveList<ALL> list(*p);
            if (!list.size()) break;
            exercise(*p, 6);
            p->do_move(*(list.begin() + rng() % list.size()));
        }
    }
    std::cout << "Predator V2 regression tests PASS (9 FENs + up to 200 random positions)\n";
}

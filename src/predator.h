// TIAN Predator V2 - Ghost Domination. GPL-3.0-or-later.
// Root policy: never change Stockfish's move legality or NNUE.
#pragma once

#include <algorithm>
#include <array>
#include "position.h"
#include "movegen.h"
#include "search.h"

namespace Stockfish::Predator {

constexpr int MaxCandidates = 6;
constexpr int FreeGain = PawnValue / 2;

inline bool valid_score(Value v) { return v > -VALUE_INFINITE && v < VALUE_INFINITE; }

inline int material_value(PieceType pt) {
    return pt == KING ? 100000 : PieceValue[make_piece(WHITE, pt)];
}

inline Bitboard local_attacks(const Position& p, Color c, Square s) {
    const PieceType pt = type_of(p.piece_on(s));
    Bitboard b = pt == PAWN ? Attacks::attacks_bb(PAWN, s, c)
                           : Attacks::attacks_bb(pt, s, p.pieces());
    if (pt != KING && (p.blockers_for_king(c) & square_bb(s)))
        b &= Attacks::line_bb(p.square<KING>(c), s);
    return b;
}

struct Map {
    Bitboard all = 0;
    Bitboard doubleControl = 0;
    std::array<Bitboard, SQUARE_NB> from{};
    std::array<int, SQUARE_NB> cheapest{};
};

inline Map control(const Position& p, Color c) {
    Map a;
    a.cheapest.fill(1000000);
    Bitboard b = p.pieces(c);
    while (b) {
        const Square s = pop_lsb(b);
        const Bitboard attacks = local_attacks(p, c, s);
        a.from[s] = attacks;
        a.doubleControl |= a.all & attacks;
        a.all |= attacks;
        const int cost = material_value(type_of(p.piece_on(s)));
        Bitboard t = attacks;
        while (t) {
            const Square to = pop_lsb(t);
            a.cheapest[to] = std::min(a.cheapest[to], cost);
        }
    }
    return a;
}

inline Bitboard half(Color c) {
    return c == WHITE ? (Rank5BB | Rank6BB | Rank7BB | Rank8BB)
                      : (Rank1BB | Rank2BB | Rank3BB | Rank4BB);
}

inline int regions(Bitboard b) {
    const Bitboard wings[] = {FileABB | FileBBB | FileCBB, FileDBB | FileEBB,
                              FileFBB | FileGBB | FileHBB};
    int count = 0;
    for (Bitboard wing : wings)
        for (Color c : {WHITE, BLACK})
            count += bool(b & wing & half(c));
    return count;
}

struct Shape {
    int pressure = 0, activity = 0, lockdown = 0, kingNet = 0, ghosts = 0;
    int threats = 0, safeKingExits = 0;
    Bitboard targets = 0;
    int total() const { return pressure + activity + lockdown + kingNet + ghosts; }
};

inline Shape shape(const Position& p, Color us, const Map& ours, const Map& theirs) {
    const Color them = ~us;
    const Bitboard own = p.pieces(us), enemy = p.pieces(them);
    const Bitboard forward = half(us);
    const Bitboard centre = (FileCBB | FileDBB | FileEBB | FileFBB)
                          & (Rank3BB | Rank4BB | Rank5BB | Rank6BB);
    Shape out;
    Bitboard real = 0, allSafe = 0;
    Bitboard ownPieces = own;
    const bool late = p.non_pawn_material() <= 2 * RookValue;
    while (ownPieces) {
        const Square s = pop_lsb(ownPieces);
        const PieceType pt = type_of(p.piece_on(s));
        const int cost = material_value(pt);
        const Bitboard raw = ours.from[s] & ~own;
        // Geometric safe mobility is an approximation; legal SEE below checks immediate tactics.
        const Bitboard safe = raw & ~theirs.all;
        const Bitboard contested = raw & theirs.all & ours.doubleControl;
        const bool ghost = !(theirs.all & square_bb(s));
        const Bitboard attacks = raw & p.pieces(them, KNIGHT, BISHOP, ROOK, QUEEN);
        out.targets |= attacks;
        allSafe |= safe;
        if (pt == KING && !late) continue;
        out.activity += 4 * popcount(safe) + 2 * popcount(contested)
                      + 4 * popcount(safe & forward) + 3 * popcount(raw & centre);
        // Every pawn and officer should contribute, rather than relying on one attacker.
        if (safe || attacks) out.activity += 12;
        else out.activity -= (pt == PAWN ? 10 : 35);
        if (pt != PAWN && pt != KING && relative_rank(us, s) == RANK_1)
            out.activity -= 32;
        if (ghost && (forward & square_bb(s)) && (pt != KING || late))
            out.ghosts += 25 + 9 * popcount(attacks) + 3 * popcount(safe);
        if (!ghost && theirs.cheapest[s] <= cost)
            out.ghosts -= (pt == PAWN ? 24 : 65);
    }
    Bitboard victims = p.pieces(them, PAWN, KNIGHT, BISHOP, ROOK, QUEEN);
    while (victims) {
        const Square s = pop_lsb(victims);
        const PieceType pt = type_of(p.piece_on(s));
        const Bitboard b = square_bb(s);
        const int cost = material_value(pt);
        const bool attacked = bool(ours.all & b);
        const bool defended = bool(theirs.all & b);
        // Equal defended contact is not a quality threat.
        const bool asym = attacked && (!defended || ours.cheapest[s] < cost);
        if (asym) {
            real |= b;
            out.pressure += (pt == PAWN ? 24 : 66) + (defended ? 0 : 30);
            if (ours.doubleControl & b) out.pressure += 22;
        }
        if (pt == PAWN) {
            const Square to = s + pawn_push(them);
            if (is_ok(to) && p.empty(to)) {
                if (ours.all & square_bb(to)) out.lockdown += 17;
            } else out.lockdown += 20;
            continue;
        }
        const Bitboard escape = theirs.from[s] & ~enemy & ~ours.all;
        const int n = popcount(escape);
        out.lockdown += 8 * std::max(0, 6 - n);
        if (asym) out.pressure += 10 * std::max(0, 5 - n);
        if (relative_rank(them, s) == RANK_1)
            out.lockdown += 9 * std::max(0, 5 - n);
    }
    out.threats = popcount(real & ~p.pieces(PAWN));
    out.pressure += 18 * out.threats * out.threats + 38 * regions(real);
    out.activity += 10 * regions(allSafe);
    out.lockdown += (us == BLACK ? 8 : 6) * popcount(ours.all & forward)
                  + 5 * popcount(ours.all & centre) + 4 * popcount(ours.doubleControl & forward);
    const Bitboard ring = Attacks::attacks_bb(KING, p.square<KING>(them));
    out.safeKingExits = popcount(ring & ~enemy & ~ours.all);
    out.kingNet = 30 * popcount(ring & ours.all) + 16 * popcount(ring & ours.doubleControl)
                + 18 * std::max(0, 4 - out.safeKingExits);
    return out;
}

// SEE only models normal moves in this Stockfish version. Handle rare move types
// separately and never pretend that a special capture is a verified free gain.
inline bool free_gain(const Position& p, Move m) {
    return m.type_of() == NORMAL && p.capture(m) && p.see_ge(m, FreeGain);
}

inline bool mate_one(Position& p) {
    for (Move m : MoveList<ALL>(p)) {
        if (!p.gives_check(m)) continue;
        p.do_move(m);
        const bool mate = p.checkers() && MoveList<ALL>(p).size() == 0;
        p.undo_move(m);
        if (mate) return true;
    }
    return false;
}

// Look for a quiet counterattack that creates a new quality threat, preferably
// a fork or a check, while the attacking piece lands outside enemy control.
// This is a tactical pressure proxy, not a proof that the target must be lost.
inline bool quiet_punish(Position& p) {
    const Color us = p.side_to_move();
    const Map enemy = control(p, ~us);
    const Bitboard officers = p.pieces(~us, KNIGHT, BISHOP, ROOK, QUEEN);
    for (Move m : MoveList<ALL>(p)) {
        if (m.type_of() != NORMAL || p.capture(m) || !p.see_ge(m, 0)) continue;
        const PieceType pt = type_of(p.moved_piece(m));
        if (pt == KING) continue;
        if (enemy.all & square_bb(m.to_sq())) continue;
        const Bitboard old = local_attacks(p, us, m.from_sq());
        const Bitboard occ = p.pieces() ^ square_bb(m.from_sq()) ^ square_bb(m.to_sq());
        const Bitboard next = pt == PAWN ? Attacks::attacks_bb(PAWN, m.to_sq(), us)
                                       : Attacks::attacks_bb(pt, m.to_sq(), occ);
        Bitboard targets = next & ~old & officers;
        int quality = 0;
        while (targets) {
            const Square s = pop_lsb(targets);
            if (!(enemy.all & square_bb(s))
                || material_value(pt) < material_value(type_of(p.piece_on(s))))
                ++quality;
        }
        if (quality >= 2 || (quality && p.gives_check(m))) return true;
    }
    return false;
}

struct Replies {
    int legal = 0, safe = 0, pawn = 0, develop = 0, exchange = 0;
    int gain = 0, traps = 0, quietTraps = 0, mates = 0, maxLoss = 0;
    bool stale = false;
    Bitboard captureTargets = 0;
};

inline Replies replies(Position& p, bool probeMates) {
    Replies r;
    const MoveList<ALL> list(p);
    r.legal = int(list.size());
    r.stale = !r.legal && !p.checkers();
    for (Move reply : list) {
        const PieceType pt = type_of(p.moved_piece(reply));
        const bool capture = p.capture(reply);
        const bool special = reply.type_of() != NORMAL;
        const bool safe = special || p.see_ge(reply, 0);
        if (safe) {
            ++r.safe;
            if (pt == PAWN && !capture) ++r.pawn;
            if ((pt == KNIGHT || pt == BISHOP || pt == ROOK || pt == QUEEN)
                && relative_rank(p.side_to_move(), reply.from_sq()) == RANK_1
                && relative_rank(p.side_to_move(), reply.to_sq()) > RANK_1)
                ++r.develop;
        }
        if (capture) {
            const Square target = reply.type_of() == EN_PASSANT
                                ? reply.to_sq() - pawn_push(p.side_to_move()) : reply.to_sq();
            r.captureTargets |= square_bb(target);
            if (free_gain(p, reply)) {
                ++r.gain;
                r.maxLoss = std::max(r.maxLoss, int(PieceValue[p.piece_on(target)]));
            } else if (safe) ++r.exchange;
        }
        // Examine actual legal replies, not just pseudo-attacks. A "trap" is a
        // reply permitting an immediate SEE-positive capture or a verified mate in 1.
        p.do_move(reply);
        bool mate = probeMates && mate_one(p);
        bool punish = mate;
        if (!punish)
            for (Move counter : MoveList<ALL>(p))
                if (free_gain(p, counter)) { punish = true; break; }
        const bool quietTrap = quiet_punish(p);
        r.quietTraps += quietTrap;
        r.mates += mate;
        r.traps += punish || quietTrap;
        p.undo_move(reply);
    }
    return r;
}

inline int mirrored(const Position& p, Color us) {
    int n = 0;
    Bitboard b = p.pieces(us, PAWN, KNIGHT, BISHOP, ROOK, QUEEN);
    while (b) {
        const Square s = pop_lsb(b);
        const Square opposite = Square(int(s) ^ 56);
        n += p.piece_on(opposite) == make_piece(~us, type_of(p.piece_on(s)));
    }
    return n;
}

inline int style(Position& p, Move m, const Shape& before, const Shape& danger) {
    const Color us = p.side_to_move();
    const bool early = p.game_ply() < 28;
    const PieceType pt = type_of(p.moved_piece(m));
    const bool capture = p.capture(m), check = p.gives_check(m);
    const bool free = free_gain(p, m);
    int score = 0;
    const int initialMirror = early ? mirrored(p, us) : 0;
    if (m.type_of() == NORMAL && !p.see_ge(m, 0)) score -= 850;
    if (capture) score += free ? 100 : -620;
    if (pt == PAWN && !capture) {
        const int advance = int(relative_rank(us, m.to_sq())) - int(relative_rank(us, m.from_sq()));
        score += advance == 2 ? 80 : -65;
        if (relative_rank(us, m.to_sq()) >= RANK_6) score += 110;
    }
    if (m.type_of() == PROMOTION) score += m.promotion_type() == QUEEN ? 420 : 230;
    if (m.type_of() == CASTLING) score += 90;
    if (pt != PAWN && pt != KING && relative_rank(us, m.to_sq()) > relative_rank(us, m.from_sq()))
        score += 40;
    p.do_move(m);
    const Map a = control(p, us), b = control(p, ~us);
    const Shape after = shape(p, us, a, b), threat = shape(p, ~us, b, a);
    // Score both sustained coverage and new safe pressure, not raw attack count alone.
    score += after.total() / 2 + 2 * (after.total() - before.total());
    score += (danger.pressure - threat.pressure) + (danger.ghosts - threat.ghosts) / 2
             - threat.pressure / 2;
    if (after.threats > before.threats && danger.pressure > 0) score += 70;
    if (check) score += 25;
    if (p.is_draw(1)) score -= 1200;
    if (p.rule50_count() >= 40) score -= 8 * (p.rule50_count() - 39);
    const MoveList<ALL> repliesList(p);
    const Replies r = replies(p, after.safeKingExits <= 2 && repliesList.size() <= 18);
    if (r.stale) score -= 3000;
    score -= 7 * r.safe + 16 * r.pawn + 24 * r.develop;
    // Extreme anti-exchange: penalize even available equal captures on our pieces.
    score -= 45 * popcount(r.captureTargets) + 120 * r.exchange
           + 230 * r.gain + r.maxLoss;
    if (r.legal) {
        score += 190 * r.traps / r.legal + 420 * r.quietTraps / r.legal
               + 350 * r.mates / r.legal;
        if (r.mates == r.legal) score += 2200;
        if (r.safe <= 4) score += 35 * (5 - r.safe);
    }
    // Retreats and passive mirroring are disfavored, but safe defensive moves remain legal.
    if (early) {
        // Symmetric copycat formations receive a penalty even for quiet moves.
        score += 100 * (initialMirror - mirrored(p, us));
        if (pt != KING && pt != PAWN && after.total() <= before.total()) score -= 65;
    }
    p.undo_move(m);
    return score;
}

inline usize candidates(const Position& p) {
    return p.non_pawn_material() <= 2 * RookValue ? 3 : MaxCandidates;
}

// Choose only among exact, completed root-search results. Scores are in native SF
// units, not centipawns. This is deliberately a strong style bias, not an Elo claim.
inline usize select(Position& p, const Search::RootMoves& roots) {
    if (roots.empty()) return 0;
    const auto& base = roots[0];
    if (base.is_inexact() || !valid_score(base.score) || is_decisive(base.score)) return 0;
    // Never rerank tablebase results. Normal tactical wins can still be played without trade.
    const Value best = base.score;
    const int tolerance = p.non_pawn_material() <= 2 * RookValue ? 180
                        : p.game_ply() < 28 ? 440 : 520;
    const Map a = control(p, p.side_to_move()), b = control(p, ~p.side_to_move());
    const Shape before = shape(p, p.side_to_move(), a, b);
    const Shape danger = shape(p, ~p.side_to_move(), b, a);
    int highest = style(p, base.pv[0], before, danger);
    usize pick = 0;
    for (usize i = 1; i < std::min(roots.size(), usize(MaxCandidates)); ++i) {
        const auto& r = roots[i];
        if (r.is_inexact() || !valid_score(r.score) || is_decisive(r.score)
            || r.tbRank != base.tbRank || best - r.score > tolerance
            || (best > 250 && r.score < -100)) continue;
        int score = style(p, r.pv[0], before, danger) - 2 * (best - r.score);
        if (score > highest) { highest = score; pick = i; }
    }
    return pick;
}
} // namespace Stockfish::Predator

// TIAN Predator experimental root policy. GPL-3.0-or-later.
#pragma once
#include "position.h"
#include "movegen.h"
#include "search.h"
#include <algorithm>
namespace Stockfish::Predator {
inline int pressure(const Position& p, Color us) {
    int score=0, targets=0, zones=0;
    Bitboard enemies=p.pieces(~us, KNIGHT,BISHOP,ROOK,QUEEN);
    while(enemies) {
        Square s=pop_lsb(enemies);
        Bitboard a=p.attackers_to(s)&p.pieces(us);
        if(!a) continue;
        Bitboard defenders=p.attackers_to(s)&p.pieces(~us);
        int cheapest=100000;
        while(a) cheapest=std::min(cheapest, PieceValue[p.piece_on(pop_lsb(a))]);
        if(defenders && cheapest>=PieceValue[p.piece_on(s)]) continue;
        ++targets; zones |= 1 << (int(file_of(s))/3);
        score += 24 + (!defenders ? 18 : 0);
        Bitboard escapes=Attacks::attacks_bb(type_of(p.piece_on(s)),s,p.pieces()) & ~p.pieces(~us);
        Bitboard controlled=0;
        for(PieceType pt : {PAWN,KNIGHT,BISHOP,ROOK,QUEEN,KING}) controlled |= p.xattacks_by(pt,us,p.pieces());
        score += 3 * std::max(0, 5-popcount(escapes & ~controlled));
    }
    return score + 12*targets*targets + 15*((zones&1)!=0)+15*((zones&2)!=0)+15*((zones&4)!=0);
}
inline int activity(const Position& p, Color us) {
    int score=0;
    Bitboard b=p.pieces(us,KNIGHT,BISHOP,ROOK,QUEEN);
    while(b) { Square s=pop_lsb(b); score+=3*popcount(Attacks::attacks_bb(type_of(p.piece_on(s)),s,p.pieces()) & ~p.pieces(us)); if(relative_rank(us,s)==RANK_1) score-=18; }
    return score;
}
inline int style(Position& p, Move m) {
    Color us=p.side_to_move(); PieceType pt=type_of(p.moved_piece(m));
    bool capture=p.capture(m), safe=p.see_ge(m,0), check=p.gives_check(m);
    int before=pressure(p,us), danger=pressure(p,~us), active=activity(p,us);
    int score=0;
    if(pt==PAWN && !capture) score-=35;
    if(!safe) score-=220;
    if(capture && !p.see_ge(m,1)) score-=110;
    if(capture && p.see_ge(m,100)) score+=110;
    p.do_move(m);
    int after=pressure(p,us), risk=pressure(p,~us);
    score+=after/2+(after-before)+2*(activity(p,us)-active)-risk/2+danger-risk;
    if(check) score+=12;
    // Count legal replies that win material or can neutralize pressure by exchange.
    int profitable=0, exchanges=0;
    for(Move reply: MoveList<ALL>(p)) if(p.legal(reply) && p.capture(reply)) {
        if(p.see_ge(reply,100)) ++profitable;
        else if(p.see_ge(reply,0)) ++exchanges;
    }
    score-=45*profitable+12*exchanges;
    p.undo_move(m);
    return score;
}
inline void select(Position& p, Search::RootMoves& roots) {
    if(roots.size()<2 || roots[0].is_inexact() || is_decisive(roots[0].score)) return;
    const auto best=roots[0].score;
    // Preserve clear tactical gains over stylistic preferences.
    if(p.capture(roots[0].pv[0]) && p.see_ge(roots[0].pv[0],100)) return;
    int chosen=0, highest=style(p,roots[0].pv[0]);
    for(size_t i=1;i<std::min<size_t>(4,roots.size());++i) {
        auto& r=roots[i];
        if(r.is_inexact() || r.score==-VALUE_INFINITE || is_decisive(r.score) || r.tbRank!=roots[0].tbRank || best-r.score>160) continue;
        int score=style(p,r.pv[0])-(best-r.score);
        if(score>highest) {highest=score; chosen=int(i);}
    }
    if(chosen) std::swap(roots[0],roots[chosen]);
}
}

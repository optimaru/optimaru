#ifndef BP_SEARCH_MOVES_HPP
#define BP_SEARCH_MOVES_HPP

// The domain's macro moves, registered with the engine by Solver (see
// solver.cpp, runEngine), one class per header. Header-only so the tests can
// drive them through a Editor directly. RepackMove reads the derived facts of
// ScoreCalculator::prepare (every solve and every calculator reset runs it).
// A new move is a header of its own in this folder, included here.

#include "bp/search/moves/empty_bin_move.hpp"
#include "bp/search/moves/repack_move.hpp"
#include "bp/search/moves/trade_move.hpp"

#endif  // BP_SEARCH_MOVES_HPP

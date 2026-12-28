#ifndef ST_SCORE_CONSTRAINT_GLOBAL_GLOBAL_CONSTRAINT_HPP
#define ST_SCORE_CONSTRAINT_GLOBAL_GLOBAL_CONSTRAINT_HPP

#include "st/score/constraint/common.hpp"

namespace st::canon {

// Base of the globals over several slots: their totals follow from joins and leaves alone, also
// those of a move that is taken back.
using MemberChangeGlobalConstraint = optimaru::MemberChangeGlobalConstraint<Timetable>;

}  // namespace st::canon

#endif  // ST_SCORE_CONSTRAINT_GLOBAL_GLOBAL_CONSTRAINT_HPP

#ifndef ST_SCORE_CONSTRAINT_SLOT_ROOM_CAPACITY_COST_HPP
#define ST_SCORE_CONSTRAINT_SLOT_ROOM_CAPACITY_COST_HPP

#include "st/score/constraint/occupancy.hpp"

namespace st::canon {

namespace detail {
// A room type's demand over its capacity in one slot.
inline auto roomExcess(const Timetable& table) {
    return [&table](int type, int demand) {
        return ScoreCalculator::max0(demand - table.roomCapacityByType[type]);
    };
}
}  // namespace detail

// roomCapacityCost — hard, weight 1. Raw cost per slot = sum over the
// special-room types of max(0, demand - owned rooms) (a merged lesson
// carries the SUM of its member courses' demands), so 0 = every special-room
// lesson finds a room of its type. Not a per-pair cost, but the marginal
// cost of one lesson joining/leaving is still exact from the other members'
// demand.
struct RoomCapacityCost final : SlotLoadConstraint {
    static constexpr double kDefaultWeight = 1.0;
    static constexpr optimaru::Level kDefaultLevel = optimaru::Level::Hard;

    explicit RoomCapacityCost(double weight = kDefaultWeight)
        : SlotLoadConstraint("roomCapacityCost", weight, kDefaultLevel) {}
    double cost(const Timetable& table, int /*unit*/,
                const std::vector<int>& members) const override {
        std::int64_t excess = 0;
        for (int type = 0; type < table.roomTypeCount; ++type) {
            std::int64_t demand = 0;
            for (int i : members) demand += table.lessons[i].roomTypeDemand[type];
            excess += ScoreCalculator::max0(demand - table.roomCapacityByType[type]);
        }
        return static_cast<double>(excess);
    }
    double delta_cost(const Timetable& table, int unit, const std::vector<int>& /*members*/,
                      int entity) const override {
        return static_cast<double>(
                occupancy().marginal(occupancy().rooms(), unit, entity, detail::roomExcess(table)));
    }
    double batch_delta_cost(const Timetable& table, int unit, const std::vector<int>& /*members*/,
                            const optimaru::UnitBatch& batch) const override {
        return static_cast<double>(
                occupancy().batched(occupancy().rooms(), unit, batch, detail::roomExcess(table)));
    }
    const optimaru::ViolationSource* violation_source() const override {
        return &occupancy().fullRooms();
    }
};

}  // namespace st::canon

#endif  // ST_SCORE_CONSTRAINT_SLOT_ROOM_CAPACITY_COST_HPP

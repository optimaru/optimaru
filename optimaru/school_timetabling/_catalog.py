"""Every constraint of `optimaru.school_timetabling`, one per file of `_constraints/`.

Written by scripts/catalog.py: do not edit.
"""

from .._constraint import default_set
from ._constraints.avoided_period_cost import AvoidedPeriodCost
from ._constraints.block_across_break_cost import BlockAcrossBreakCost
from ._constraints.block_adjacency_cost import BlockAdjacencyCost
from ._constraints.class_conflict_cost import ClassConflictCost
from ._constraints.class_daily_periods_cost import ClassDailyPeriodsCost
from ._constraints.class_gap_cost import ClassGapCost
from ._constraints.class_interval_max_days_cost import ClassIntervalMaxDaysCost
from ._constraints.class_last_period_cost import ClassLastPeriodCost
from ._constraints.class_late_start_cost import ClassLateStartCost
from ._constraints.class_lunch_break_cost import ClassLunchBreakCost
from ._constraints.class_max_gaps_cost import ClassMaxGapsCost
from ._constraints.class_max_span_cost import ClassMaxSpanCost
from ._constraints.class_teacher_daily_cost import ClassTeacherDailyCost
from ._constraints.course_day_spread_cost import CourseDaySpreadCost
from ._constraints.course_max_periods_per_day_cost import CourseMaxPeriodsPerDayCost
from ._constraints.course_min_days_between_cost import CourseMinDaysBetweenCost
from ._constraints.course_pair_relation_cost import CoursePairRelationCost
from ._constraints.course_period_variety_cost import CoursePeriodVarietyCost
from ._constraints.course_same_period_cost import CourseSamePeriodCost
from ._constraints.disallowed_slot_cost import DisallowedSlotCost
from ._constraints.disruption_cost import DisruptionCost
from ._constraints.fixed_slots_cost import FixedSlotsCost
from ._constraints.late_subject_cost import LateSubjectCost
from ._constraints.non_preferred_period_cost import NonPreferredPeriodCost
from ._constraints.parallel_groups_cost import ParallelGroupsCost
from ._constraints.room_capacity_cost import RoomCapacityCost
from ._constraints.standby_teacher_cost import StandbyTeacherCost
from ._constraints.subject_daily_load_cost import SubjectDailyLoadCost
from ._constraints.subject_succession_cost import SubjectSuccessionCost
from ._constraints.teacher_conflict_cost import TeacherConflictCost
from ._constraints.teacher_daily_load_balance_cost import TeacherDailyLoadBalanceCost
from ._constraints.teacher_free_day_cost import TeacherFreeDayCost
from ._constraints.teacher_gap_cost import TeacherGapCost
from ._constraints.teacher_gap_length_cost import TeacherGapLengthCost
from ._constraints.teacher_interval_max_days_cost import TeacherIntervalMaxDaysCost
from ._constraints.teacher_lunch_break_cost import TeacherLunchBreakCost
from ._constraints.teacher_max_consecutive_periods_cost import TeacherMaxConsecutivePeriodsCost
from ._constraints.teacher_max_days_cost import TeacherMaxDaysCost
from ._constraints.teacher_max_gaps_cost import TeacherMaxGapsCost
from ._constraints.teacher_max_periods_cost import TeacherMaxPeriodsCost
from ._constraints.teacher_max_span_cost import TeacherMaxSpanCost
from ._constraints.teacher_min_daily_periods_cost import TeacherMinDailyPeriodsCost
from ._constraints.teacher_period_balance_cost import TeacherPeriodBalanceCost
from ._constraints.teacher_room_change_cost import TeacherRoomChangeCost
from ._constraints.teacher_split_days_cost import TeacherSplitDaysCost
from ._constraints.teacher_workday_cost import TeacherWorkdayCost
from ._constraints.unassigned_lessons_cost import UnassignedLessonsCost
from ._constraints.unintended_double_cost import UnintendedDoubleCost

__all__ = [
    "AvoidedPeriodCost",
    "BlockAcrossBreakCost",
    "BlockAdjacencyCost",
    "ClassConflictCost",
    "ClassDailyPeriodsCost",
    "ClassGapCost",
    "ClassIntervalMaxDaysCost",
    "ClassLastPeriodCost",
    "ClassLateStartCost",
    "ClassLunchBreakCost",
    "ClassMaxGapsCost",
    "ClassMaxSpanCost",
    "ClassTeacherDailyCost",
    "CourseDaySpreadCost",
    "CourseMaxPeriodsPerDayCost",
    "CourseMinDaysBetweenCost",
    "CoursePairRelationCost",
    "CoursePeriodVarietyCost",
    "CourseSamePeriodCost",
    "DisallowedSlotCost",
    "DisruptionCost",
    "FixedSlotsCost",
    "LateSubjectCost",
    "NonPreferredPeriodCost",
    "ParallelGroupsCost",
    "RoomCapacityCost",
    "StandbyTeacherCost",
    "SubjectDailyLoadCost",
    "SubjectSuccessionCost",
    "TeacherConflictCost",
    "TeacherDailyLoadBalanceCost",
    "TeacherFreeDayCost",
    "TeacherGapCost",
    "TeacherGapLengthCost",
    "TeacherIntervalMaxDaysCost",
    "TeacherLunchBreakCost",
    "TeacherMaxConsecutivePeriodsCost",
    "TeacherMaxDaysCost",
    "TeacherMaxGapsCost",
    "TeacherMaxPeriodsCost",
    "TeacherMaxSpanCost",
    "TeacherMinDailyPeriodsCost",
    "TeacherPeriodBalanceCost",
    "TeacherRoomChangeCost",
    "TeacherSplitDaysCost",
    "TeacherWorkdayCost",
    "UnassignedLessonsCost",
    "UnintendedDoubleCost",
    "avoided_period_cost",
    "block_across_break_cost",
    "block_adjacency_cost",
    "class_conflict_cost",
    "class_daily_periods_cost",
    "class_gap_cost",
    "class_interval_max_days_cost",
    "class_last_period_cost",
    "class_late_start_cost",
    "class_lunch_break_cost",
    "class_max_gaps_cost",
    "class_max_span_cost",
    "class_teacher_daily_cost",
    "course_day_spread_cost",
    "course_max_periods_per_day_cost",
    "course_min_days_between_cost",
    "course_pair_relation_cost",
    "course_period_variety_cost",
    "course_same_period_cost",
    "disallowed_slot_cost",
    "disruption_cost",
    "fixed_slots_cost",
    "late_subject_cost",
    "non_preferred_period_cost",
    "parallel_groups_cost",
    "room_capacity_cost",
    "standby_teacher_cost",
    "subject_daily_load_cost",
    "subject_succession_cost",
    "teacher_conflict_cost",
    "teacher_daily_load_balance_cost",
    "teacher_free_day_cost",
    "teacher_gap_cost",
    "teacher_gap_length_cost",
    "teacher_interval_max_days_cost",
    "teacher_lunch_break_cost",
    "teacher_max_consecutive_periods_cost",
    "teacher_max_days_cost",
    "teacher_max_gaps_cost",
    "teacher_max_periods_cost",
    "teacher_max_span_cost",
    "teacher_min_daily_periods_cost",
    "teacher_period_balance_cost",
    "teacher_room_change_cost",
    "teacher_split_days_cost",
    "teacher_workday_cost",
    "unassigned_lessons_cost",
    "unintended_double_cost",
]

avoided_period_cost = AvoidedPeriodCost()
block_across_break_cost = BlockAcrossBreakCost()
block_adjacency_cost = BlockAdjacencyCost()
class_conflict_cost = ClassConflictCost()
class_daily_periods_cost = ClassDailyPeriodsCost()
class_gap_cost = ClassGapCost()
class_interval_max_days_cost = ClassIntervalMaxDaysCost()
class_last_period_cost = ClassLastPeriodCost()
class_late_start_cost = ClassLateStartCost()
class_lunch_break_cost = ClassLunchBreakCost()
class_max_gaps_cost = ClassMaxGapsCost()
class_max_span_cost = ClassMaxSpanCost()
class_teacher_daily_cost = ClassTeacherDailyCost()
course_day_spread_cost = CourseDaySpreadCost()
course_max_periods_per_day_cost = CourseMaxPeriodsPerDayCost()
course_min_days_between_cost = CourseMinDaysBetweenCost()
course_pair_relation_cost = CoursePairRelationCost()
course_period_variety_cost = CoursePeriodVarietyCost()
course_same_period_cost = CourseSamePeriodCost()
disallowed_slot_cost = DisallowedSlotCost()
disruption_cost = DisruptionCost()
fixed_slots_cost = FixedSlotsCost()
late_subject_cost = LateSubjectCost()
non_preferred_period_cost = NonPreferredPeriodCost()
parallel_groups_cost = ParallelGroupsCost()
room_capacity_cost = RoomCapacityCost()
standby_teacher_cost = StandbyTeacherCost()
subject_daily_load_cost = SubjectDailyLoadCost()
subject_succession_cost = SubjectSuccessionCost()
teacher_conflict_cost = TeacherConflictCost()
teacher_daily_load_balance_cost = TeacherDailyLoadBalanceCost()
teacher_free_day_cost = TeacherFreeDayCost()
teacher_gap_cost = TeacherGapCost()
teacher_gap_length_cost = TeacherGapLengthCost()
teacher_interval_max_days_cost = TeacherIntervalMaxDaysCost()
teacher_lunch_break_cost = TeacherLunchBreakCost()
teacher_max_consecutive_periods_cost = TeacherMaxConsecutivePeriodsCost()
teacher_max_days_cost = TeacherMaxDaysCost()
teacher_max_gaps_cost = TeacherMaxGapsCost()
teacher_max_periods_cost = TeacherMaxPeriodsCost()
teacher_max_span_cost = TeacherMaxSpanCost()
teacher_min_daily_periods_cost = TeacherMinDailyPeriodsCost()
teacher_period_balance_cost = TeacherPeriodBalanceCost()
teacher_room_change_cost = TeacherRoomChangeCost()
teacher_split_days_cost = TeacherSplitDaysCost()
teacher_workday_cost = TeacherWorkdayCost()
unassigned_lessons_cost = UnassignedLessonsCost()
unintended_double_cost = UnintendedDoubleCost()

#: What a solve scores unless told otherwise, in the order of the file names.
DEFAULTS = default_set(globals())

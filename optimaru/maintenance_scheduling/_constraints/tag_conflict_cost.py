from ..._constraint import Constraint


class TagConflictCost(Constraint):
    """Calendar days two jobs sharing a tag overlap. Default: soft, weight 1000.

    Counted once **per shared tag**. Each tag owns one row, so a job occupies as many
    rows as it carries tags. Global for the same reason as `crew_conflict_cost`."""

    name = "tag_conflict_cost"
    label_en = "Tag conflict"
    label_ko = "태그 충돌"
    description_en = (
        "Calendar days on which two jobs that share a tag overlap, counted once per shared tag "
        "and summed over every pair of jobs. One unit of cost is one day two jobs with a common "
        "tag run at once (two shared tags count twice); 0 means jobs with a common tag never "
        "run on the same day."
    )
    description_ko = (
        "태그를 공유하는 두 작업이 겹치는 날수를 공유 태그마다 한 번씩 세어 작업 쌍마다 모두 더합니다. "
        "공통 태그가 있는 두 작업이 하루 겹칠 때마다 비용 1(공유 태그가 둘이면 2)이며, "
        "0이면 공통 태그가 있는 작업끼리 같은 날 진행되지 않습니다."
    )

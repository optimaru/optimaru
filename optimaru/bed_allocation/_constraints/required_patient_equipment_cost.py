from ..._constraint import Constraint


class RequiredPatientEquipmentCost(Constraint):
    """Room assignments missing required equipment. Default: hard, weight 50.

    If the room lacks any required equipment, it is valued by the number of required
    equipment items the room **has** (so a room with none of the required equipment
    costs 0); the tests pin these semantics."""

    name = "required_patient_equipment_cost"
    label_en = "Required equipment"
    label_ko = "필수 장비"
    description_en = (
        "For a stay whose room lacks at least one required equipment item: its nights times the number "
        "of required items the room does have (by design, a room with none of the required items also "
        "costs 0). 0 means every stay's room has all of its required equipment, or none of it."
    )
    description_ko = (
        "필수 장비가 하나라도 빠진 병실에 배정된 입원마다, 재원 밤 수에 그 병실이 갖춘 필수 장비 수를 곱해 더합니다. "
        "설계상 필수 장비를 하나도 갖추지 않은 병실도 비용이 0입니다. "
        "0이면 모든 입원의 병실이 필수 장비를 모두 갖추었거나 하나도 갖추지 않았습니다."
    )

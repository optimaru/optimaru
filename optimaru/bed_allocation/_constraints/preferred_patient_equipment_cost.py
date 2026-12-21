from ..._constraint import Constraint


class PreferredPatientEquipmentCost(Constraint):
    """Nights spent in a room missing preferred equipment. Default: soft, weight 50.

    Valued by the number of preferred equipment items the room lacks."""

    name = "preferred_patient_equipment_cost"
    label_en = "Preferred equipment"
    label_ko = "선호 장비"
    description_en = (
        "For each stay: its nights times the number of preferred equipment items its room lacks. "
        "One unit of cost is one missing item for one night; 0 means every stay's room has all of its "
        "preferred equipment."
    )
    description_ko = (
        "입원마다 재원 밤 수에 병실에 없는 선호 장비 수를 곱해 더합니다. "
        "비용은 1박 동안 빠진 선호 장비 1개당 1이며, 0이면 모든 입원의 병실이 선호 장비를 모두 갖추었습니다."
    )

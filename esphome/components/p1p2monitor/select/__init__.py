import esphome.codegen as cg
from esphome.components import select
import esphome.config_validation as cv

from .. import (
    CONF_P1P2MONITOR_ID,
    MAIN,
    P1P2MonitorComponent,
    ParameterControl,
    control_spec,
    p1p2monitor_ns,
    setup_parameter_control,
)

DEPENDENCIES = ["p1p2monitor"]

ParameterSelect = p1p2monitor_ns.class_("ParameterSelect", select.Select, ParameterControl)

# Parameter selects (need allow_control and L1). Option n has the parameter value n.
SELECTS = {
    # Heating / cooling / auto (stock "Heating_Cooling_Auto", E3A004E).
    "operation_mode": (
        control_spec([(0x3A, 0x004E)], ("operation_mode",)),
        ["Heating", "Cooling", "Auto"],
        "mdi:sun-snowflake-variant",
    ),
    # LWT program. Status: 00 00 13 byte 2 bits 6-7 (stock "Program_WD_Abs").
    "lwt_program": (
        control_spec([(0x35, 0x0056)], ("bits", MAIN, 0x13, 2, 6, 3)),
        ["Abs", "WD", "Abs + schedule", "WD + schedule"],
        "mdi:chart-bell-curve",
    ),
    # Quiet mode setting (stock "Quiet_Mode", E3A004C). The status bit 00 00 10 byte 10 bit 2 shows if quiet
    # mode is ACTIVE now (also from the schedule), not the setting. So only the parameter packet.
    "quiet_mode": (
        control_spec([(0x3A, 0x004C)]),
        ["Auto", "Always off", "On"],
        "mdi:volume-off",
    ),
    # Quiet level when quiet mode is on (stock "Quiet_Level_When_On", E3A004D, level 1-3 = value 0-2).
    # 00 00 10 byte 9 bits 6-7 is the CURRENT level, not this setting. So only the parameter packet.
    "quiet_level": (
        control_spec([(0x3A, 0x004D)]),
        ["Level 1", "Level 2", "Level 3"],
        "mdi:volume-low",
    ),
}

CONFIG_SCHEMA = cv.Schema(
    {
        cv.GenerateID(CONF_P1P2MONITOR_ID): cv.use_id(P1P2MonitorComponent),
        **{
            cv.Optional(key): select.select_schema(ParameterSelect, icon=icon)
            for key, (_, _, icon) in SELECTS.items()
        },
    }
)


async def to_code(config):
    hub = await cg.get_variable(config[CONF_P1P2MONITOR_ID])
    for key, (spec, options, _) in SELECTS.items():
        if conf := config.get(key):
            sel = await select.new_select(conf, options=options)
            setup_parameter_control(sel, spec)
            cg.add(sel.set_hub(hub))

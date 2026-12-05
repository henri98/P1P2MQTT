import esphome.codegen as cg
from esphome.components import switch
import esphome.config_validation as cv
from esphome.const import ENTITY_CATEGORY_CONFIG

from .. import (
    CONF_P1P2MONITOR_ID,
    DHW_BOOST,
    DHW_ON,
    SPACE_OPERATION,
    P1P2MonitorComponent,
    ParameterControl,
    p1p2monitor_ns,
    setup_parameter_control,
)

DEPENDENCIES = ["p1p2monitor"]

CONF_COUNTER_REQUESTS = "counter_requests"

CounterRequestsSwitch = p1p2monitor_ns.class_("CounterRequestsSwitch", switch.Switch)
ParameterSwitch = p1p2monitor_ns.class_("ParameterSwitch", switch.Switch, ParameterControl)

# Parameter switches (need allow_control and L1). Value 0 = off, 1 = on.
SWITCHES = {
    # Space operation on/off (heating and cooling). See SPACE_OPERATION in ../__init__.py.
    "space_operation": (SPACE_OPERATION, "mdi:hvac"),
    # DHW on/off and DHW boost. See DHW_ON and DHW_BOOST in ../__init__.py.
    "dhw": (DHW_ON, "mdi:water-boiler"),
    "dhw_boost": (DHW_BOOST, "mdi:rocket-launch"),
}

CONFIG_SCHEMA = cv.Schema(
    {
        cv.GenerateID(CONF_P1P2MONITOR_ID): cv.use_id(P1P2MonitorComponent),
        # ON = C2 (the ATmega requests the energy counters each minute), OFF = C0.
        # The ATmega then writes request packets to the P1/P2 bus in a free auxiliary controller slot.
        cv.Optional(CONF_COUNTER_REQUESTS): switch.switch_schema(
            CounterRequestsSwitch,
            icon="mdi:counter",
            entity_category=ENTITY_CATEGORY_CONFIG,
        ),
        **{
            cv.Optional(key): switch.switch_schema(ParameterSwitch, icon=icon)
            for key, (_, icon) in SWITCHES.items()
        },
    }
)


async def to_code(config):
    hub = await cg.get_variable(config[CONF_P1P2MONITOR_ID])
    if conf := config.get(CONF_COUNTER_REQUESTS):
        sw = await switch.new_switch(conf)
        cg.add(sw.set_hub(hub))
    for key, (spec, _) in SWITCHES.items():
        if conf := config.get(key):
            sw = await switch.new_switch(conf)
            setup_parameter_control(sw, spec)
            cg.add(sw.set_hub(hub))

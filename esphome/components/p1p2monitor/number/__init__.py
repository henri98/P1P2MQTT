import esphome.codegen as cg
from esphome.components import number
import esphome.config_validation as cv
from esphome.const import CONF_MAX_VALUE, CONF_MIN_VALUE, CONF_STEP, UNIT_CELSIUS

from .. import (
    CONF_P1P2MONITOR_ID,
    MAIN,
    ROOM_COOLING_SETPOINT,
    ROOM_HEATING_SETPOINT,
    P1P2MonitorComponent,
    ParameterControl,
    control_spec,
    p1p2monitor_ns,
    setup_parameter_control,
)

DEPENDENCIES = ["p1p2monitor"]

ParameterNumber = p1p2monitor_ns.class_("ParameterNumber", number.Number, ParameterControl)

# Parameter numbers (need allow_control and L1). Type 36 parameters, value x 10.
# key: (spec, unit, icon, default min, default max, default step)
NUMBERS = {
    # LWT setpoint heating, main zone, Abs program only. Status: 00 00 14 bytes 0-1 f8.8 (stock "Abs_Heating").
    # Default range = field settings [9-01] / [9-00] of this system (25 / 55 C).
    "lwt_heating_setpoint": (
        control_spec([(0x36, 0x0006)], ("f8_8", MAIN, 0x14, 1)),
        UNIT_CELSIUS, "mdi:thermometer-water", 25, 55, 1,
    ),
    # LWT deviation heating, main zone, WD program only. Status: 00 00 14 byte 8 (stock "Deviation_Heating").
    "lwt_heating_deviation": (
        control_spec([(0x36, 0x0008)], ("s4abs1c", MAIN, 0x14, 8)),
        UNIT_CELSIUS, "mdi:thermometer-plus", -10, 10, 1,
    ),
    # LWT deviation cooling, main zone, WD program only. The stock decoder "guesses" 00 00 14 byte 9, but on
    # an EHVX byte 9 = 0 while parameter 36:0009 = +1.0 K. So only the parameter packet.
    "lwt_cooling_deviation": (
        control_spec([(0x36, 0x0009)]),
        UNIT_CELSIUS, "mdi:thermometer-minus", -10, 10, 1,
    ),
    # Room setpoints (see ../__init__.py). The same parameters as the targets of the room thermostat, but
    # Home Assistant also shows these while the thermostat is OFF. Default ranges 12-30 C and 15-35 C.
    "room_heating_setpoint": (ROOM_HEATING_SETPOINT, UNIT_CELSIUS, "mdi:home-thermometer", 12, 30, 0.5),
    "room_cooling_setpoint": (ROOM_COOLING_SETPOINT, UNIT_CELSIUS, "mdi:home-thermometer-outline", 15, 35, 0.5),
}


def _schema(key, unit, icon, min_value, max_value, step):
    return number.number_schema(ParameterNumber, unit_of_measurement=unit, icon=icon).extend(
        {
            cv.Optional(CONF_MIN_VALUE, default=min_value): cv.float_,
            cv.Optional(CONF_MAX_VALUE, default=max_value): cv.float_,
            cv.Optional(CONF_STEP, default=step): cv.positive_float,
        }
    )


CONFIG_SCHEMA = cv.Schema(
    {
        cv.GenerateID(CONF_P1P2MONITOR_ID): cv.use_id(P1P2MonitorComponent),
        **{cv.Optional(key): _schema(key, *rest) for key, (_, *rest) in NUMBERS.items()},
    }
)


async def to_code(config):
    hub = await cg.get_variable(config[CONF_P1P2MONITOR_ID])
    for key, (spec, *_) in NUMBERS.items():
        if conf := config.get(key):
            num = await number.new_number(
                conf, min_value=conf[CONF_MIN_VALUE], max_value=conf[CONF_MAX_VALUE], step=conf[CONF_STEP]
            )
            setup_parameter_control(num, spec)
            cg.add(num.set_hub(hub))

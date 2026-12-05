import esphome.codegen as cg
from esphome.components import climate, sensor
import esphome.config_validation as cv

from .. import (
    CONF_P1P2MONITOR_ID,
    DHW_BOOST,
    DHW_ON,
    MAIN,
    ROOM_COOLING_SETPOINT,
    ROOM_HEATING_SETPOINT,
    SPACE_OPERATION,
    P1P2MonitorComponent,
    control_spec,
    p1p2monitor_ns,
    setup_parameter_control,
)

DEPENDENCIES = ["p1p2monitor"]

CONF_CURRENT_TEMPERATURE_SENSOR = "current_temperature_sensor"
CONF_DHW = "dhw"
CONF_ROOM = "room"

ParameterClimate = p1p2monitor_ns.class_("ParameterClimate", climate.Climate)
RoomClimate = p1p2monitor_ns.class_("RoomClimate", climate.Climate)

# Thermostats (need allow_control and L1). The same parameters as the stock P1P2MQTT climate entities.
# For the LWT setpoint or deviation, use the numbers (number/).

# DHW: modes OFF / HEAT, one target, presets none / boost. Default range 30-60 C.
#   mode:   DHW_ON (see ../__init__.py).
#   target: DHW setpoint 36:0003. Status: 00 00 10 bytes 18-19 f8s8 (stock "DHW_Setpoint").
#   preset: DHW_BOOST (see ../__init__.py).
DHW_TARGET = control_spec([(0x36, 0x0003)], ("f8s8", MAIN, 0x10, 19))

# Room: modes OFF / HEAT / COOL / HEAT_COOL, two targets. Default range 12-35 C, step 0.5.
# Home Assistant hides the targets while the mode is OFF. Use the room setpoint numbers to change them then.
#   on/off:         SPACE_OPERATION (see ../__init__.py).
#   operation mode: 3A:004E, 0 heating, 1 cooling, 2 auto (stock "Heating_Cooling_Auto").
#                   Status: 40 00 10 byte 2 bit 1 = cooling, 00 00 10 byte 9 bit 5 = auto.
#   low target:     ROOM_HEATING_SETPOINT, high target: ROOM_COOLING_SETPOINT (see ../__init__.py).
ROOM_OPERATION_MODE = control_spec([(0x3A, 0x004E)], ("operation_mode",))


def _schema(class_, icon):
    return climate.climate_schema(class_, icon=icon).extend(
        {
            cv.Optional(CONF_CURRENT_TEMPERATURE_SENSOR): cv.use_id(sensor.Sensor),
        }
    )


CONFIG_SCHEMA = cv.Schema(
    {
        cv.GenerateID(CONF_P1P2MONITOR_ID): cv.use_id(P1P2MonitorComponent),
        cv.Optional(CONF_DHW): _schema(ParameterClimate, "mdi:water-boiler"),
        cv.Optional(CONF_ROOM): _schema(RoomClimate, "mdi:home-thermometer"),
    }
)


async def _setup_common(var, conf, hub, min_temperature, max_temperature, step):
    cg.add(var.set_default_range(min_temperature, max_temperature, step))
    if CONF_CURRENT_TEMPERATURE_SENSOR in conf:
        sens = await cg.get_variable(conf[CONF_CURRENT_TEMPERATURE_SENSOR])
        cg.add(var.set_current_temperature_sensor(sens))
    cg.add(var.set_hub(hub))


async def to_code(config):
    hub = await cg.get_variable(config[CONF_P1P2MONITOR_ID])
    if conf := config.get(CONF_DHW):
        var = await climate.new_climate(conf)
        setup_parameter_control(var.mode_control(), DHW_ON)
        setup_parameter_control(var.target_control(), DHW_TARGET)
        cg.add(var.enable_boost())
        setup_parameter_control(var.boost_control(), DHW_BOOST)
        await _setup_common(var, conf, hub, 30, 60, 1)
    if conf := config.get(CONF_ROOM):
        var = await climate.new_climate(conf)
        setup_parameter_control(var.on_control(), SPACE_OPERATION)
        setup_parameter_control(var.operation_mode_control(), ROOM_OPERATION_MODE)
        setup_parameter_control(var.heating_setpoint_control(), ROOM_HEATING_SETPOINT)
        setup_parameter_control(var.cooling_setpoint_control(), ROOM_COOLING_SETPOINT)
        await _setup_common(var, conf, hub, 12, 35, 0.5)

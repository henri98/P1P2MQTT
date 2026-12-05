import esphome.codegen as cg
from esphome.components import sensor
import esphome.config_validation as cv
from esphome.const import (
    CONF_ID,
    DEVICE_CLASS_DURATION,
    DEVICE_CLASS_ENERGY,
    DEVICE_CLASS_PRESSURE,
    DEVICE_CLASS_TEMPERATURE,
    DEVICE_CLASS_VOLTAGE,
    ENTITY_CATEGORY_DIAGNOSTIC,
    STATE_CLASS_MEASUREMENT,
    STATE_CLASS_TOTAL_INCREASING,
    UNIT_CELSIUS,
    UNIT_HOUR,
    UNIT_KILOWATT_HOURS,
    UNIT_SECOND,
    UNIT_VOLT,
)

from . import CONF_P1P2MONITOR_ID, P1P2MonitorComponent

AUTO_LOAD = ["p1p2monitor"]

UNIT_BAR = "bar"
UNIT_LITRE_PER_MINUTE = "L/min"

_TEMPERATURE = sensor.sensor_schema(
    unit_of_measurement=UNIT_CELSIUS,
    accuracy_decimals=1,
    device_class=DEVICE_CLASS_TEMPERATURE,
    state_class=STATE_CLASS_MEASUREMENT,
)
_SETPOINT = sensor.sensor_schema(
    unit_of_measurement=UNIT_CELSIUS,
    accuracy_decimals=1,
    device_class=DEVICE_CLASS_TEMPERATURE,
)
_DEVIATION = sensor.sensor_schema(
    unit_of_measurement=UNIT_CELSIUS,
    accuracy_decimals=0,
)
_PRESSURE = sensor.sensor_schema(
    unit_of_measurement=UNIT_BAR,
    accuracy_decimals=1,
    device_class=DEVICE_CLASS_PRESSURE,
    state_class=STATE_CLASS_MEASUREMENT,
)
_FLOW = sensor.sensor_schema(
    unit_of_measurement=UNIT_LITRE_PER_MINUTE,
    accuracy_decimals=1,
    icon="mdi:pump",
    state_class=STATE_CLASS_MEASUREMENT,
)
_ENERGY = sensor.sensor_schema(
    unit_of_measurement=UNIT_KILOWATT_HOURS,
    accuracy_decimals=0,
    device_class=DEVICE_CLASS_ENERGY,
    state_class=STATE_CLASS_TOTAL_INCREASING,
)
_HOURS = sensor.sensor_schema(
    unit_of_measurement=UNIT_HOUR,
    accuracy_decimals=0,
    device_class=DEVICE_CLASS_DURATION,
    state_class=STATE_CLASS_TOTAL_INCREASING,
)
_STARTS = sensor.sensor_schema(
    accuracy_decimals=0,
    icon="mdi:counter",
    state_class=STATE_CLASS_TOTAL_INCREASING,
)
_VOLTAGE = sensor.sensor_schema(
    unit_of_measurement=UNIT_VOLT,
    accuracy_decimals=1,
    device_class=DEVICE_CLASS_VOLTAGE,
    state_class=STATE_CLASS_MEASUREMENT,
    entity_category=ENTITY_CATEGORY_DIAGNOSTIC,
)
_UPTIME = sensor.sensor_schema(
    unit_of_measurement=UNIT_SECOND,
    accuracy_decimals=0,
    device_class=DEVICE_CLASS_DURATION,
    state_class=STATE_CLASS_TOTAL_INCREASING,
    entity_category=ENTITY_CATEGORY_DIAGNOSTIC,
)
_DIAGNOSTIC = sensor.sensor_schema(
    accuracy_decimals=0,
    state_class=STATE_CLASS_MEASUREMENT,
    entity_category=ENTITY_CATEGORY_DIAGNOSTIC,
)

# Each key must have a field with the same name in fields.h (packet position and conversion).
CONFIG_SCHEMA = cv.Schema(
    {
        cv.GenerateID(CONF_P1P2MONITOR_ID): cv.use_id(P1P2MonitorComponent),
        # Packet 0x11: temperatures
        cv.Optional("leaving_water_temperature"): _TEMPERATURE,
        cv.Optional("dhw_tank_temperature"): _TEMPERATURE,
        cv.Optional("outdoor_unit_temperature"): _TEMPERATURE,
        cv.Optional("return_water_temperature"): _TEMPERATURE,
        cv.Optional("heat_exchanger_water_temperature"): _TEMPERATURE,
        cv.Optional("refrigerant_temperature"): _TEMPERATURE,
        cv.Optional("room_temperature"): _TEMPERATURE,
        cv.Optional("outdoor_temperature"): _TEMPERATURE,
        cv.Optional("thermostat_room_temperature"): _TEMPERATURE,
        # Packet 0x13: DHW setpoint, pressure, flow
        cv.Optional("dhw_setpoint"): _SETPOINT,
        cv.Optional("water_pressure"): _PRESSURE,
        cv.Optional("water_flow"): _FLOW,
        # Packet 0x10 / 0x14: setpoints
        cv.Optional("room_heating_setpoint"): _SETPOINT,
        cv.Optional("dhw_user_setpoint"): _SETPOINT,
        cv.Optional("room_cooling_setpoint"): _SETPOINT,
        cv.Optional("lwt_setpoint"): _SETPOINT,
        cv.Optional("lwt_heating_setpoint_abs"): _SETPOINT,
        cv.Optional("lwt_heating_deviation"): _DEVIATION,
        # Pseudo packet 00 00 0F made by P1P2Monitor on the ATmega
        cv.Optional("bus_voltage"): _VOLTAGE,
        cv.Optional("atmega_supply_voltage"): _VOLTAGE,
        cv.Optional("atmega_uptime"): _UPTIME,
        cv.Optional("atmega_read_errors"): _DIAGNOSTIC,
        cv.Optional("atmega_error_budget"): _DIAGNOSTIC,
        cv.Optional("atmega_write_budget"): _DIAGNOSTIC,
        cv.Optional("atmega_parameter_writes"): _DIAGNOSTIC,
        # Packet 0xB8: counters (only if a controller requests them)
        cv.Optional("electricity_backup_heating"): _ENERGY,
        cv.Optional("electricity_backup_dhw"): _ENERGY,
        cv.Optional("electricity_compressor_heating"): _ENERGY,
        cv.Optional("electricity_compressor_cooling"): _ENERGY,
        cv.Optional("electricity_compressor_dhw"): _ENERGY,
        cv.Optional("electricity_total"): _ENERGY,
        cv.Optional("energy_produced_heating"): _ENERGY,
        cv.Optional("energy_produced_cooling"): _ENERGY,
        cv.Optional("energy_produced_dhw"): _ENERGY,
        cv.Optional("energy_produced_total"): _ENERGY,
        cv.Optional("hours_circulation_pump"): _HOURS,
        cv.Optional("hours_compressor_heating"): _HOURS,
        cv.Optional("hours_compressor_cooling"): _HOURS,
        cv.Optional("hours_compressor_dhw"): _HOURS,
        cv.Optional("hours_backup_heater_1_heating"): _HOURS,
        cv.Optional("hours_backup_heater_1_dhw"): _HOURS,
        cv.Optional("hours_backup_heater_2_heating"): _HOURS,
        cv.Optional("hours_backup_heater_2_dhw"): _HOURS,
        cv.Optional("hours_booster_heater"): _HOURS,
        cv.Optional("hours_drain_pan_heater"): _HOURS,
        cv.Optional("compressor_starts"): _STARTS,
    }
).extend(cv.COMPONENT_SCHEMA)


async def to_code(config):
    hub = await cg.get_variable(config[CONF_P1P2MONITOR_ID])

    sensors = []
    for key, conf in config.items():
        if not isinstance(conf, dict):
            continue
        id = conf[CONF_ID]
        if id and id.type == sensor.Sensor:
            sens = await sensor.new_sensor(conf)
            cg.add(getattr(hub, f"set_{key}")(sens))
            sensors.append(f"F({key})")

    if sensors:
        cg.add_define("P1P2MONITOR_SENSOR_LIST(F, sep)", cg.RawExpression(" sep ".join(sensors)))

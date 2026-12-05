import esphome.codegen as cg
from esphome.components import binary_sensor
import esphome.config_validation as cv
from esphome.const import DEVICE_CLASS_RUNNING

from .. import CONF_P1P2MONITOR_ID, HEAT_PUMP, P1P2MonitorComponent, p1p2monitor_ns

DEPENDENCIES = ["p1p2monitor"]

BitBinarySensor = p1p2monitor_ns.class_("BitBinarySensor", binary_sensor.BinarySensor)

# Status bits. key: (source, packet type, payload index, bit, device class, icon)
# Positions come from P1P2_ParameterConversion.h of the stock firmware (E-series).
BITS = {
    # Defrost active: 40 00 10 byte 17 bit 1 (stock "Defrost_Response").
    "defrost": (HEAT_PUMP, 0x10, 17, 1, DEVICE_CLASS_RUNNING, "mdi:snowflake-melt"),
}

CONFIG_SCHEMA = cv.Schema(
    {
        cv.GenerateID(CONF_P1P2MONITOR_ID): cv.use_id(P1P2MonitorComponent),
        **{
            cv.Optional(key): binary_sensor.binary_sensor_schema(
                BitBinarySensor, device_class=device_class, icon=icon
            )
            for key, (_, _, _, _, device_class, icon) in BITS.items()
        },
    }
)


async def to_code(config):
    hub = await cg.get_variable(config[CONF_P1P2MONITOR_ID])
    for key, (source, packet_type, index, bit, _, _) in BITS.items():
        if conf := config.get(key):
            sens = await binary_sensor.new_binary_sensor(conf)
            cg.add(sens.set_position(source, packet_type, index, bit))
            cg.add(sens.set_hub(hub))

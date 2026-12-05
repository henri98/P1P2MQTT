import esphome.codegen as cg
from esphome.components import text_sensor
import esphome.config_validation as cv
from esphome.const import ENTITY_CATEGORY_DIAGNOSTIC

from .. import CONF_P1P2MONITOR_ID, P1P2MonitorComponent, p1p2monitor_ns

DEPENDENCIES = ["p1p2monitor"]

PacketTextSensor = p1p2monitor_ns.class_("PacketTextSensor", text_sensor.TextSensor)
Kind = PacketTextSensor.enum("Kind", is_class=True)

# Diagnostic text sensors.
# Positions are the same as in the esphome-p1p2monitor test project.
# key: (kind, icon)
TEXTS = {
    # Packet 40 00 B1, ASCII from payload byte 1. Sent now and then, so it can stay empty for a while.
    "indoor_unit_model": (Kind.INDOOR_UNIT_MODEL, "mdi:information-outline"),
    # Packet 40 00 13, payload bytes 10-11 (indoor) and 12-13 (outdoor, FFFF = not reported).
    "indoor_micon_id": (Kind.INDOOR_MICON_ID, "mdi:chip"),
    "outdoor_micon_id": (Kind.OUTDOOR_MICON_ID, "mdi:chip"),
}

CONFIG_SCHEMA = cv.Schema(
    {
        cv.GenerateID(CONF_P1P2MONITOR_ID): cv.use_id(P1P2MonitorComponent),
        **{
            cv.Optional(key): text_sensor.text_sensor_schema(
                PacketTextSensor, entity_category=ENTITY_CATEGORY_DIAGNOSTIC, icon=icon
            )
            for key, (_, icon) in TEXTS.items()
        },
    }
)


async def to_code(config):
    hub = await cg.get_variable(config[CONF_P1P2MONITOR_ID])
    for key, (kind, _) in TEXTS.items():
        if conf := config.get(key):
            sens = await text_sensor.new_text_sensor(conf)
            cg.add(sens.set_kind(kind))
            cg.add(sens.set_hub(hub))

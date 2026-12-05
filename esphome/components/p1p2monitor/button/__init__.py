import esphome.codegen as cg
from esphome.components import button
import esphome.config_validation as cv
from esphome.const import ENTITY_CATEGORY_CONFIG

from .. import CONF_P1P2MONITOR_ID, P1P2MonitorComponent, p1p2monitor_ns

DEPENDENCIES = ["p1p2monitor"]

CONF_REQUEST_COUNTERS = "request_counters"
CONF_FORCE_DEFROST = "force_defrost"

RequestCountersButton = p1p2monitor_ns.class_(
    "RequestCountersButton", button.Button, cg.Parented.template(P1P2MonitorComponent)
)
CommandButton = p1p2monitor_ns.class_("CommandButton", button.Button, cg.Parented.template(P1P2MonitorComponent))

CONFIG_SCHEMA = cv.Schema(
    {
        cv.GenerateID(CONF_P1P2MONITOR_ID): cv.use_id(P1P2MonitorComponent),
        # C3: one counter request cycle. The ATmega refuses it while C2 (the switch) is active.
        cv.Optional(CONF_REQUEST_COUNTERS): button.button_schema(
            RequestCountersButton,
            icon="mdi:counter",
            entity_category=ENTITY_CATEGORY_CONFIG,
        ),
        # E35003601: ask for a defrost (stock button "Defrost"). The outdoor unit starts it only if the
        # conditions allow it. Needs allow_control and L1.
        cv.Optional(CONF_FORCE_DEFROST): button.button_schema(CommandButton, icon="mdi:snowflake-melt"),
    }
)


async def to_code(config):
    hub = await cg.get_variable(config[CONF_P1P2MONITOR_ID])
    if conf := config.get(CONF_REQUEST_COUNTERS):
        btn = await button.new_button(conf)
        await cg.register_parented(btn, hub)
    if conf := config.get(CONF_FORCE_DEFROST):
        btn = await button.new_button(conf)
        await cg.register_parented(btn, hub)
        cg.add(btn.set_command("E35003601"))

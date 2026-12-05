import logging

from esphome import pins
import esphome.codegen as cg
from esphome.components import uart
import esphome.config_validation as cv
from esphome.const import CONF_ID, CONF_RX_BUFFER_SIZE, CONF_UART_ID
import esphome.final_validate as fv
from esphome.types import ConfigType

_LOGGER = logging.getLogger(__name__)

MULTI_CONF = True

DEPENDENCIES = ["uart"]
AUTO_LOAD = ["sensor"]

CONF_ALLOW_CONTROL = "allow_control"
CONF_ALLOW_EXPERT_COMMANDS = "allow_expert_commands"
CONF_CRC_CHECK = "crc_check"
CONF_P1P2MONITOR_ID = "p1p2monitor_id"
CONF_SERIAL_ENABLE_PIN = "serial_enable_pin"

p1p2monitor_ns = cg.esphome_ns.namespace("p1p2monitor")
P1P2MonitorComponent = p1p2monitor_ns.class_("P1P2MonitorComponent", cg.Component, uart.UARTDevice)
ParameterControl = p1p2monitor_ns.class_("ParameterControl")

# Packet sources (packetSrc): main controller and heat pump.
MAIN = 0x00
HEAT_PUMP = 0x40


# Control specs for the switch/select/number platforms. Each control has:
#   targets: the parameters (type, number) that one "E" command writes. The first one is also read back
#            from the parameter packets that the main controller sends after each change.
#   status:  optional status position that the bus sends all the time:
#            ("bits", src, type, index, shift, mask), ("f8_8", src, type, last), ("f8s8", src, type, last),
#            ("s4abs1c", src, type, index),
#            or ("operation_mode",).
# Commands and positions are the same as in P1P2_ParameterConversion.h of the stock P1P2MQTT firmware.
def control_spec(targets, status=None):
    return {"targets": targets, "status": status}


# Space operation on/off, for heating and cooling (stock "Altherma_On"). Status: 00 00 10 byte 0 bit 0.
# The operation mode (3A:004E) selects heating, cooling or auto. Used by the space_operation switch
# and the room thermostat.
SPACE_OPERATION = control_spec(
    [(0x35, 0x002F), (0x35, 0x0031), (0x35, 0x002D)], ("bits", MAIN, 0x10, 0, 0, 1)
)
# DHW on/off 35:0040 + 35:003E. Status: 40 00 10 byte 3 bit 0 (stock "DHW"). Used by the dhw switch and the DHW
# thermostat.
DHW_ON = control_spec([(0x35, 0x0040), (0x35, 0x003E)], ("bits", HEAT_PUMP, 0x10, 3, 0, 1))
# DHW boost (powerful) 35:0048 + 35:0046. Status: 00 00 10 byte 17 bit 1 (stock "DHW_Boost"). Used by the dhw_boost
# switch and the boost preset of the DHW thermostat.
DHW_BOOST = control_spec([(0x35, 0x0048), (0x35, 0x0046)], ("bits", MAIN, 0x10, 17, 1, 1))
# Room setpoints, used by the room thermostat and the numbers. The heat pump uses them only with room thermostat
# control (RT or RT-ext).
#   heating 36:0000. Status: 00 00 10 bytes 7-8 f8s8 (stock "Room_Heating_Setpoint").
#   cooling 36:0001. Status: 00 00 10 bytes 15-16 f8s8 (stock "Room_Cooling_Setpoint").
ROOM_HEATING_SETPOINT = control_spec([(0x36, 0x0000)], ("f8s8", MAIN, 0x10, 8))
ROOM_COOLING_SETPOINT = control_spec([(0x36, 0x0001)], ("f8s8", MAIN, 0x10, 16))


def setup_parameter_control(var, spec):
    for type_, number in spec["targets"]:
        cg.add(var.add_target(type_, number))
    status = spec["status"]
    if status is None:
        return
    kind, *args = status
    if kind == "bits":
        cg.add(var.set_status_bits(*args))
    elif kind == "f8_8":
        cg.add(var.set_status_f8_8(*args))
    elif kind == "f8s8":
        cg.add(var.set_status_f8s8(*args))
    elif kind == "s4abs1c":
        cg.add(var.set_status_s4abs1c(*args))
    elif kind == "operation_mode":
        cg.add(var.set_status_operation_mode())
    else:
        raise ValueError(f"unknown status kind {kind}")

CONFIG_SCHEMA = (
    cv.Schema(
        {
            cv.GenerateID(): cv.declare_id(P1P2MonitorComponent),
            cv.Optional(CONF_CRC_CHECK, default=True): cv.boolean,
            # true = entities (for example the LWT deviation number) may write parameters to the heat pump.
            # The ATmega must also be in auxiliary control mode (L1).
            cv.Optional(CONF_ALLOW_CONTROL, default=False): cv.boolean,
            # true = send_command() also accepts K, L96-L99, W, Q<n>, M<n>, N<n>, I<n>, T<n>, O<n>, U<n>, X<n>
            # (restarts, raw bus writes, timing and output format changes). See commands.h.
            cv.Optional(CONF_ALLOW_EXPERT_COMMANDS, default=False): cv.boolean,
            # P1P2MQTT bridge v1.2+: GPIO15 must be HIGH, else the ATmega output does not reach the ESP.
            cv.Optional(CONF_SERIAL_ENABLE_PIN): pins.gpio_output_pin_schema,
        }
    )
    .extend(uart.UART_DEVICE_SCHEMA)
    .extend(cv.COMPONENT_SCHEMA)
)


async def to_code(config):
    uart_component = await cg.get_variable(config[CONF_UART_ID])
    if CONF_SERIAL_ENABLE_PIN in config:
        serial_enable_pin = await cg.gpio_pin_expression(config[CONF_SERIAL_ENABLE_PIN])
    else:
        serial_enable_pin = cg.nullptr
    var = cg.new_Pvariable(
        config[CONF_ID],
        uart_component,
        config[CONF_CRC_CHECK],
        serial_enable_pin,
    )
    await cg.register_component(var, config)
    cg.add(var.set_allow_control(config[CONF_ALLOW_CONTROL]))
    cg.add(var.set_allow_expert_commands(config[CONF_ALLOW_EXPERT_COMMANDS]))


MIN_RX_BUFFER_SIZE = 1024

_validate_uart = uart.final_validate_device_schema("p1p2monitor", baud_rate=250000, require_rx=True)


def final_validate(config: ConfigType) -> ConfigType:
    _validate_uart(config)
    # The ATmega sends about 700 B/s of text, with bursts. A small buffer loses lines.
    for uart_conf in fv.full_config.get()["uart"]:
        if uart_conf[CONF_ID] == config[CONF_UART_ID]:
            rx_buffer_size = uart_conf[CONF_RX_BUFFER_SIZE]
            if rx_buffer_size < MIN_RX_BUFFER_SIZE:
                _LOGGER.warning(
                    "UART '%s' rx_buffer_size should be %d bytes or more to avoid lost packets (now %d bytes).",
                    config[CONF_UART_ID],
                    MIN_RX_BUFFER_SIZE,
                    rx_buffer_size,
                )
            break
    return config


FINAL_VALIDATE_SCHEMA = final_validate

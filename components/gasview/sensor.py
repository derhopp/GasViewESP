"""GasViewESP sensor platform."""
import esphome.codegen as cg
import esphome.config_validation as cv
from esphome.components import binary_sensor, ble_client, sensor
from esphome.const import CONF_ID, CONF_UPDATE_INTERVAL

DEPENDENCIES = ["ble_client"]
AUTO_LOAD = ["binary_sensor"]
gasview_ns = cg.esphome_ns.namespace("gasview")
GasView = gasview_ns.class_("GasView", cg.PollingComponent, ble_client.BLEClientNode)

CONF_TARE_WEIGHT = "tare_weight"
CONF_GAS_CAPACITY = "gas_capacity"
CONF_GROSS_WEIGHT = "gross_weight"
CONF_GAS_WEIGHT = "gas_weight"
CONF_FILL_LEVEL = "fill_level"
CONF_BATTERY_LEVEL = "battery_level"
CONF_RAW_STATUS = "raw_status"
CONF_FAILED_REQUESTS = "failed_requests"
CONF_CONNECTED = "connected"

WEIGHT_SCHEMA = sensor.sensor_schema(
    unit_of_measurement="kg",
    accuracy_decimals=3,
    device_class="weight",
    state_class="measurement",
)

def validate_interval(config):
    if config[CONF_UPDATE_INTERVAL].total_milliseconds < 30000:
        raise cv.Invalid("GasView requires an update_interval of at least 30s")
    return config

CONFIG_SCHEMA = cv.All(
    cv.Schema({
        cv.GenerateID(): cv.declare_id(GasView),
        cv.Required(CONF_TARE_WEIGHT): cv.float_range(min=0, max=1000),
        cv.Required(CONF_GAS_CAPACITY): cv.float_range(min=0.001, max=1000),
        cv.Required(CONF_GROSS_WEIGHT): WEIGHT_SCHEMA,
        cv.Optional(CONF_GAS_WEIGHT): WEIGHT_SCHEMA,
        cv.Optional(CONF_FILL_LEVEL): sensor.sensor_schema(
            unit_of_measurement="%", accuracy_decimals=1,
            state_class="measurement", icon="mdi:gas-cylinder",
        ),
        cv.Optional(CONF_BATTERY_LEVEL): sensor.sensor_schema(
            unit_of_measurement="%", accuracy_decimals=0,
            device_class="battery", state_class="measurement",
            entity_category="diagnostic",
        ),
        cv.Optional(CONF_RAW_STATUS): sensor.sensor_schema(
            accuracy_decimals=0, entity_category="diagnostic",
        ),
        cv.Optional(CONF_FAILED_REQUESTS): sensor.sensor_schema(
            accuracy_decimals=0, entity_category="diagnostic",
        ),
        cv.Optional(CONF_CONNECTED): binary_sensor.binary_sensor_schema(
            device_class="connectivity", entity_category="diagnostic",
        ),
    }).extend(cv.polling_component_schema("5min")).extend(ble_client.BLE_CLIENT_SCHEMA),
    validate_interval,
)

async def to_code(config):
    var = cg.new_Pvariable(config[CONF_ID])
    await cg.register_component(var, config)
    await ble_client.register_ble_node(var, config)
    cg.add(var.set_tare_weight(config[CONF_TARE_WEIGHT]))
    cg.add(var.set_gas_capacity(config[CONF_GAS_CAPACITY]))
    for key, setter in (
        (CONF_GROSS_WEIGHT, var.set_gross_weight_sensor),
        (CONF_GAS_WEIGHT, var.set_gas_weight_sensor),
        (CONF_FILL_LEVEL, var.set_fill_level_sensor),
        (CONF_BATTERY_LEVEL, var.set_battery_level_sensor),
        (CONF_RAW_STATUS, var.set_raw_status_sensor),
        (CONF_FAILED_REQUESTS, var.set_failed_requests_sensor),
    ):
        if key in config:
            sens = await sensor.new_sensor(config[key])
            cg.add(setter(sens))
    if CONF_CONNECTED in config:
        sens = await binary_sensor.new_binary_sensor(config[CONF_CONNECTED])
        cg.add(var.set_connected_sensor(sens))

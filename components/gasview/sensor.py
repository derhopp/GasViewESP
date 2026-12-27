"""GasViewESP sensor platform with persistent ESP-owned cylinder settings."""
import math

import esphome.codegen as cg
import esphome.config_validation as cv
from esphome.components import binary_sensor, ble_client, button, number, select, sensor
from esphome.const import CONF_ID, CONF_INITIAL_VALUE, CONF_UPDATE_INTERVAL

DEPENDENCIES = ["ble_client"]
AUTO_LOAD = ["binary_sensor", "button", "number", "select"]
gasview_ns = cg.esphome_ns.namespace("gasview")
GasView = gasview_ns.class_("GasView", cg.PollingComponent, ble_client.BLEClientNode)
GasViewNumber = gasview_ns.class_("GasViewNumber", number.Number)
GasViewCycleNumber = gasview_ns.class_("GasViewCycleNumber", number.Number)
GasViewRefreshButton = gasview_ns.class_("GasViewRefreshButton", button.Button)
GasViewConnectionSelect = gasview_ns.class_("GasViewConnectionSelect", select.Select)

CONF_TARE_WEIGHT = "tare_weight"
CONF_GAS_CAPACITY = "gas_capacity"
CONF_GROSS_WEIGHT = "gross_weight"
CONF_GAS_WEIGHT = "gas_weight"
CONF_FILL_LEVEL = "fill_level"
CONF_BATTERY_LEVEL = "battery_level"
CONF_RAW_STATUS = "raw_status"
CONF_FAILED_REQUESTS = "failed_requests"
CONF_CONNECTED = "connected"
CONF_CONFIGURATION_SOURCE = "configuration_source"
CONF_TOTAL_TARE_WEIGHT = "total_tare_weight"
CONF_FULL_WEIGHT = "full_weight"
CONF_NOMINAL_CAPACITY = "nominal_capacity"
CONF_CYLINDER_TARE_WEIGHT = "cylinder_tare_weight"
CONF_REGULATOR_WEIGHT = "regulator_weight"
CONF_GAS_CAPACITY_SETTING = "gas_capacity_setting"
CONF_CONFIGURATION_SAVED = "configuration_saved"
CONF_CYCLE_TIME = "cycle_time"
CONF_REFRESH = "refresh"
CONF_CONNECTION_MODE = "connection_mode"
CONNECTION_MODES = ["Persistent", "On-demand"]
MIN_CYCLE_SECONDS = 30
MAX_CYCLE_SECONDS = 86400

WEIGHT_SCHEMA = sensor.sensor_schema(
    unit_of_measurement="kg",
    accuracy_decimals=3,
    device_class="weight",
    state_class="measurement",
)

def finite_range(minimum, maximum):
    def validate(value):
        value = cv.float_range(min=minimum, max=maximum)(value)
        if not math.isfinite(value):
            raise cv.Invalid("Weight must be finite")
        return value
    return validate

def setting_schema(unit, minimum, maximum):
    return number.number_schema(
        GasViewNumber, unit_of_measurement=unit, device_class="weight",
        entity_category="config",
    ).extend({
        cv.Required(CONF_INITIAL_VALUE): finite_range(minimum, maximum),
    })

def validate_source(value):
    value = cv.string(value).lower()
    if value == "experimental_device_readback":
        raise cv.Invalid("Device readback was unsuccessful on hardware. Use configuration_source: esp and the three initial_value settings, or local with fixed tare_weight and gas_capacity.")
    return cv.one_of("esp", "local")(value)

MAX_FULL_GRAMS = 100_000
MAX_REGULATOR_GRAMS = 2_000

def initial_configuration_grams(config):
    return (
        math.floor(config[CONF_CYLINDER_TARE_WEIGHT][CONF_INITIAL_VALUE] * 1000 + 0.5),
        math.floor(config[CONF_REGULATOR_WEIGHT][CONF_INITIAL_VALUE] + 0.5),
        math.floor(config[CONF_GAS_CAPACITY_SETTING][CONF_INITIAL_VALUE] * 1000 + 0.5),
    )

def validate_config(config):
    interval_ms = config[CONF_UPDATE_INTERVAL].total_milliseconds
    if interval_ms < MIN_CYCLE_SECONDS * 1000:
        raise cv.Invalid("GasView requires an update_interval of at least 30s")
    if CONF_CYCLE_TIME in config and (
        interval_ms > MAX_CYCLE_SECONDS * 1000 or interval_ms % 1000 != 0
    ):
        raise cv.Invalid("Editable cycle_time requires update_interval between 30s and 24h in whole seconds")
    keys = (CONF_CYLINDER_TARE_WEIGHT, CONF_REGULATOR_WEIGHT, CONF_GAS_CAPACITY_SETTING)
    if config[CONF_CONFIGURATION_SOURCE] == "local":
        if CONF_TARE_WEIGHT not in config or CONF_GAS_CAPACITY not in config:
            raise cv.Invalid("Local mode requires tare_weight and gas_capacity")
        if config[CONF_TARE_WEIGHT] + config[CONF_GAS_CAPACITY] > 100.0:
            raise cv.Invalid("Full cylinder weight (tare_weight + gas_capacity) must not exceed 100 kg")
        if any(key in config for key in (*keys, CONF_CONFIGURATION_SAVED)):
            raise cv.Invalid("Number settings and configuration_saved require configuration_source: esp")
    else:
        if not all(key in config for key in keys):
            raise cv.Invalid("ESP mode requires cylinder_tare_weight, regulator_weight and gas_capacity_setting")
        if CONF_TARE_WEIGHT in config or CONF_GAS_CAPACITY in config:
            raise cv.Invalid("ESP mode uses the three Number initial_value settings, not local tare_weight/gas_capacity")
        if sum(initial_configuration_grams(config)) > MAX_FULL_GRAMS:
            raise cv.Invalid("Initial full cylinder weight (cylinder tare + regulator + gas capacity) must not exceed 100 kg")
    return config

CONFIG_SCHEMA = cv.All(
    cv.Schema({
        cv.GenerateID(): cv.declare_id(GasView),
        cv.Optional(CONF_CONFIGURATION_SOURCE, default="local"): validate_source,
        cv.Optional(CONF_TARE_WEIGHT): finite_range(0, 100),
        cv.Optional(CONF_GAS_CAPACITY): finite_range(0.001, 100),
        cv.Optional(CONF_CYLINDER_TARE_WEIGHT): setting_schema("kg", 0, 100),
        cv.Optional(CONF_REGULATOR_WEIGHT): setting_schema("g", 0, MAX_REGULATOR_GRAMS),
        cv.Optional(CONF_GAS_CAPACITY_SETTING): setting_schema("kg", 0.001, 100),
        cv.Optional(CONF_TOTAL_TARE_WEIGHT): WEIGHT_SCHEMA,
        cv.Optional(CONF_FULL_WEIGHT): WEIGHT_SCHEMA,
        cv.Optional(CONF_NOMINAL_CAPACITY): WEIGHT_SCHEMA,
        cv.Optional(CONF_CYCLE_TIME): number.number_schema(
            GasViewCycleNumber, unit_of_measurement="s", entity_category="config",
            icon="mdi:timer-outline",
        ),
        cv.Optional(CONF_CONNECTION_MODE): select.select_schema(
            GasViewConnectionSelect, entity_category="config",
            icon="mdi:bluetooth-settings",
        ).extend({
            cv.Optional(CONF_INITIAL_VALUE, default="Persistent"): cv.one_of(*CONNECTION_MODES),
        }),
        cv.Optional(CONF_REFRESH): button.button_schema(
            GasViewRefreshButton, icon="mdi:refresh",
        ),
        cv.Optional(CONF_CONFIGURATION_SAVED): binary_sensor.binary_sensor_schema(
            entity_category="diagnostic",
        ),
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
    validate_config,
)

async def to_code(config):
    var = cg.new_Pvariable(config[CONF_ID])
    await cg.register_component(var, config)
    await ble_client.register_ble_node(var, config)
    if config[CONF_CONFIGURATION_SOURCE] == "esp":
        cg.add(var.set_initial_configuration(*initial_configuration_grams(config)))
        for field, key, setter, minimum, maximum, step in (
            (0, CONF_CYLINDER_TARE_WEIGHT, var.set_cylinder_number, 0, 100, 0.001),
            (1, CONF_REGULATOR_WEIGHT, var.set_regulator_number, 0, MAX_REGULATOR_GRAMS, 1),
            (2, CONF_GAS_CAPACITY_SETTING, var.set_capacity_number, 0.001, 100, 0.001),
        ):
            entity = await number.new_number(config[key], min_value=minimum, max_value=maximum, step=step)
            cg.add(entity.set_parent(var))
            cg.add(entity.set_field(field))
            cg.add(setter(entity))
    else:
        cg.add(var.set_tare_weight(config[CONF_TARE_WEIGHT]))
        cg.add(var.set_gas_capacity(config[CONF_GAS_CAPACITY]))
    if CONF_CYCLE_TIME in config:
        entity = await number.new_number(
            config[CONF_CYCLE_TIME], min_value=MIN_CYCLE_SECONDS,
            max_value=MAX_CYCLE_SECONDS, step=1,
        )
        cg.add(entity.set_parent(var))
        cg.add(var.set_cycle_number(entity))
    if CONF_CONNECTION_MODE in config:
        mode = config[CONF_CONNECTION_MODE]
        entity = await select.new_select(mode, options=CONNECTION_MODES)
        cg.add(entity.set_parent(var))
        cg.add(var.set_connection_select(entity))
        cg.add(var.set_initial_connection_mode(CONNECTION_MODES.index(mode[CONF_INITIAL_VALUE])))
    if CONF_REFRESH in config:
        entity = await button.new_button(config[CONF_REFRESH])
        cg.add(entity.set_parent(var))
        cg.add(var.set_refresh_button(entity))
    for key, setter in (
        (CONF_GROSS_WEIGHT, var.set_gross_weight_sensor),
        (CONF_TOTAL_TARE_WEIGHT, var.set_total_tare_weight_sensor),
        (CONF_FULL_WEIGHT, var.set_full_weight_sensor),
        (CONF_NOMINAL_CAPACITY, var.set_nominal_capacity_sensor),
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
    if CONF_CONFIGURATION_SAVED in config:
        sens = await binary_sensor.new_binary_sensor(config[CONF_CONFIGURATION_SAVED])
        cg.add(var.set_configuration_saved_sensor(sens))

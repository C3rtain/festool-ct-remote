idf_component_register(
    SRCS "main.cpp" "ble_scanner.cpp" "state_machine.cpp" "hardware_interface.cpp"
    INCLUDE_DIRS "."
    REQUIRES bt nvs_flash esp_driver_rmt
)
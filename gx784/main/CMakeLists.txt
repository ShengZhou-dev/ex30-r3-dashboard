idf_component_register(SRCS "main.c" "cluster.c" "render_gx.c" "controls.c" "traffic.c"
    "../../ws7b/main/vehicle.c" "../../ws7b/main/vlink.c"
    "../../main/gps_receiver.c" "../../main/gps_packet.c" "../../main/dashboard_state.c"
    "../../wide/map_receiver.c" "../../wide/speed_history.c"
    INCLUDE_DIRS "." "../../main" "../../wide" "../../ws7b/main"
    REQUIRES esp_timer esp_lcd nvs_flash esp_driver_jpeg bt esp_psram esp_driver_gpio esp_hw_support)
target_compile_definitions(${COMPONENT_LIB} PRIVATE EX30_WIDE_MAP=1 EX30_HD_MAP=1 EX30_VLINK=1 EX30_GX784=1)

# Shared sources live outside the IDF project. Keep absolute paths out of __FILE__.
get_filename_component(dashboard_root "${CMAKE_CURRENT_LIST_DIR}/../.." ABSOLUTE)
target_compile_options(${COMPONENT_LIB} PRIVATE "-fmacro-prefix-map=${dashboard_root}/=ex30/")

cmake_minimum_required(VERSION 3.16)
set(IDF_TARGET "esp32p4")
set(PROJECT_VER "0.5.9")
include($ENV{IDF_PATH}/tools/cmake/project.cmake)
# ESP-Hosted 2.12.9 also reads this IDF 6 environment variable on IDF 5.5.
include($ENV{IDF_PATH}/tools/cmake/version.cmake)
set(ENV{ESP_IDF_VERSION} "${IDF_VERSION_MAJOR}.${IDF_VERSION_MINOR}")
project(ex30_gx784)

# Keep the IDF 5.5 dual-core startup routine, but enter its tight wait loop
# only once CPU0 is ready. Rename the FreeRTOS definition in this build alone.
if(IDF_VERSION_MAJOR EQUAL 5 AND IDF_VERSION_MINOR EQUAL 5 AND NOT CONFIG_FREERTOS_UNICORE)
    idf_component_get_property(rtos freertos COMPONENT_LIB)
    idf_component_get_property(dash main COMPONENT_LIB)
    target_compile_definitions(${rtos} PRIVATE esp_startup_start_app_other_cores=gx_idf_start_secondary)
    target_compile_definitions(${dash} PRIVATE GX_P4_STARTUP_WAIT=1)
endif()

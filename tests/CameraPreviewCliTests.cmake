execute_process(
    COMMAND ${RAILFLOW_RUNNER} "${RAILFLOW_PREVIEW}" --help
    RESULT_VARIABLE exit_code
    OUTPUT_VARIABLE output
    ERROR_VARIABLE errors
    TIMEOUT 10
)
if(NOT "${exit_code}" STREQUAL "0" OR NOT output MATCHES "Usage: railflow_camera_preview")
    message(FATAL_ERROR "Preview help failed: ${exit_code}\n${output}\n${errors}")
endif()

foreach(color all blue yellow green black brown red)
    set(expected 1)
    if(color STREQUAL "all")
        set(expected 6)
    endif()
    execute_process(
        COMMAND ${RAILFLOW_RUNNER} "${RAILFLOW_PREVIEW}" --test-pattern --detect-heads "${color}"
            --frames 2 --no-preview
        RESULT_VARIABLE exit_code OUTPUT_VARIABLE output ERROR_VARIABLE errors TIMEOUT 10
    )
    if(NOT "${exit_code}" STREQUAL "0" OR NOT output MATCHES
        "head_count_min=${expected} head_count_max=${expected} frames_with_heads=2")
        message(FATAL_ERROR "Head detection failed for ${color}: ${exit_code}\n${output}\n${errors}")
    endif()
endforeach()

set(zone_file "railflow-test-head-zones.json")
file(REMOVE "${CMAKE_CURRENT_BINARY_DIR}/${zone_file}")
execute_process(
    COMMAND ${RAILFLOW_RUNNER} "${RAILFLOW_PREVIEW}" --test-pattern --detect-heads all
        --width 960 --height 240 --frames 12 --no-preview --head-zones "${zone_file}"
    WORKING_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}"
    RESULT_VARIABLE exit_code OUTPUT_VARIABLE output ERROR_VARIABLE errors TIMEOUT 10
)
if(NOT "${exit_code}" STREQUAL "0" OR NOT EXISTS "${CMAKE_CURRENT_BINARY_DIR}/${zone_file}")
    message(FATAL_ERROR "Head-zone output failed: ${exit_code}\n${output}\n${errors}")
endif()
file(READ "${CMAKE_CURRENT_BINARY_DIR}/${zone_file}" zones)
string(STRIP "${zones}" zones)
if(NOT zones STREQUAL [[{"ready":true,"source":"test-pattern","cars":[{"front":2,"rear":0},{"front":2,"rear":1},{"front":0,"rear":1}]}]])
    message(FATAL_ERROR "Unexpected head-zone output: ${zones}")
endif()

set(layout_file "railflow-test-zone-layout.yml")
file(WRITE "${CMAKE_CURRENT_BINARY_DIR}/${layout_file}" [=[%YAML:1.0
---
width: 960
height: 240
platform_back: [ [0,0], [320,0], [640,0], [959,0] ]
platform_edge: [ [0,100], [320,100], [640,100], [959,100] ]
train_door:    [ [0,120], [320,120], [640,120], [959,120] ]
train_wall:    [ [0,239], [320,239], [640,239], [959,239] ]
]=])
execute_process(
    COMMAND ${RAILFLOW_RUNNER} "${RAILFLOW_PREVIEW}" --test-pattern --detect-heads all
        --width 960 --height 240 --frames 12 --no-preview --head-zones "${zone_file}" --zone-layout "${layout_file}"
    WORKING_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}"
    RESULT_VARIABLE exit_code OUTPUT_VARIABLE output ERROR_VARIABLE errors TIMEOUT 10
)
file(READ "${CMAKE_CURRENT_BINARY_DIR}/${zone_file}" zones)
string(STRIP "${zones}" zones)
if(NOT "${exit_code}" STREQUAL "0" OR NOT zones STREQUAL
    [[{"ready":true,"source":"test-pattern","cars":[{"front":1,"rear":0},{"front":1,"rear":0},{"front":0,"rear":0}],"platform":[1,2,1]}]])
    message(FATAL_ERROR "Train and platform counts failed: ${exit_code}\n${zones}\n${output}\n${errors}")
endif()

set(live_frame "railflow-test-live-frame.jpg")
file(REMOVE "${CMAKE_CURRENT_BINARY_DIR}/${live_frame}")
execute_process(
    COMMAND ${RAILFLOW_RUNNER} "${RAILFLOW_PREVIEW}" --test-pattern --frames 3 --no-preview --live-frame "${live_frame}"
    WORKING_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}"
    RESULT_VARIABLE exit_code
    OUTPUT_VARIABLE output
    ERROR_VARIABLE errors
    TIMEOUT 10
)
if(NOT "${exit_code}" STREQUAL "0" OR NOT output MATCHES "source=TEST_PATTERN" OR NOT output MATCHES "frames=3 ")
    message(FATAL_ERROR "Bounded test pattern failed: ${exit_code}\n${output}\n${errors}")
endif()
file(READ "${CMAKE_CURRENT_BINARY_DIR}/${live_frame}" jpeg_header LIMIT 3 HEX)
if(NOT jpeg_header STREQUAL "ffd8ff")
    message(FATAL_ERROR "Live frame is not a JPEG: ${jpeg_header}")
endif()

execute_process(
    COMMAND ${RAILFLOW_RUNNER} "${RAILFLOW_PREVIEW}" --camera -1
    RESULT_VARIABLE exit_code
    ERROR_VARIABLE errors
    TIMEOUT 10
)
if(NOT "${exit_code}" STREQUAL "1" OR NOT errors MATCHES "allowed range")
    message(FATAL_ERROR "Invalid camera index must fail before opening hardware: ${exit_code}\n${errors}")
endif()

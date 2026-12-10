# Define minimal required version of CMake.
cmake_minimum_required(VERSION "3.25")

# Project definition
project(
	wisun_node_monitoring_lfn_2
	VERSION 1.0
	LANGUAGES C CXX ASM
)

option(APP_LWM2M_WAKAAMA_ENABLE "Enable the Wakaama LwM2M client" ON)

# Include the definition of the slc_wisun_node_monitoring_lfn_2 target,
# which contains the content of the SLC project
include(wisun_node_monitoring_lfn_2.cmake)

# Exclude optional application sources that are not present in this project.
get_target_property(_slc_sources slc SOURCES)
list(FILTER _slc_sources EXCLUDE REGEX "(^|/)(app_propagation|app_tcp_server|app_wisun_multicast_ota)\\.c$")
set_property(TARGET slc PROPERTY SOURCES "${_slc_sources}")

add_executable(wisun_node_monitoring_lfn_2
    # Add additional sources here
)

target_include_directories(wisun_node_monitoring_lfn_2 PUBLIC
    # Add additional include paths here
)

target_compile_definitions(wisun_node_monitoring_lfn_2 PUBLIC
    # Add additional macros here
)

target_compile_options(wisun_node_monitoring_lfn_2 PUBLIC
    # Set additional compiler flags here
)

target_link_options(wisun_node_monitoring_lfn_2 PUBLIC
    # Set additional linker flags here
)

# Link with the content defined in the SLC project
target_link_libraries(wisun_node_monitoring_lfn_2 PRIVATE
    slc
)

if(APP_LWM2M_WAKAAMA_ENABLE)
    include(FetchContent)

    set(WAKAAMA_MODE_CLIENT ON CACHE BOOL "" FORCE)
    set(WAKAAMA_MODE_SERVER OFF CACHE BOOL "" FORCE)
    set(WAKAAMA_MODE_BOOTSTRAP_SERVER OFF CACHE BOOL "" FORCE)
    set(WAKAAMA_CLIENT_INITIATED_BOOTSTRAP OFF CACHE BOOL "" FORCE)
    set(WAKAAMA_DATA_TLV ON CACHE BOOL "" FORCE)
    set(WAKAAMA_DATA_JSON OFF CACHE BOOL "" FORCE)
    set(WAKAAMA_DATA_SENML_JSON OFF CACHE BOOL "" FORCE)
    set(WAKAAMA_DATA_SENML_CBOR OFF CACHE BOOL "" FORCE)
    set(WAKAAMA_DATA_SENML_CBOR_FLOAT16_SUPPORT OFF CACHE BOOL "" FORCE)
    set(WAKAAMA_DATA_OLD_CONTENT_FORMAT OFF CACHE BOOL "" FORCE)
    set(WAKAAMA_COAP_DEFAULT_BLOCK_SIZE 512 CACHE STRING "" FORCE)
    set(WAKAAMA_COAP_MAX_MESSAGE_SIZE 1200 CACHE STRING "" FORCE)
    set(WAKAAMA_TRANSPORT NONE CACHE STRING "" FORCE)
    set(WAKAAMA_PLATFORM NONE CACHE STRING "" FORCE)
    set(WAKAAMA_UNIT_TESTS OFF CACHE BOOL "" FORCE)
    set(WAKAAMA_ENABLE_EXAMPLES OFF CACHE BOOL "" FORCE)

    FetchContent_Declare(
        wakaama
        SOURCE_DIR "${CMAKE_CURRENT_LIST_DIR}/build/_deps/wakaama-src"
    )
    FetchContent_MakeAvailable(wakaama)

    get_target_property(_slc_compile_options slc INTERFACE_COMPILE_OPTIONS)
    target_compile_options(wakaama_static PRIVATE ${_slc_compile_options})

    target_sources(slc PRIVATE
        "${CMAKE_CURRENT_LIST_DIR}/../app_lwm2m_wakaama.c"
    )
    target_sources(slc PRIVATE
        "${wakaama_SOURCE_DIR}/examples/client/common/object_security.c"
        "${wakaama_SOURCE_DIR}/examples/client/common/object_server.c"
        "${wakaama_SOURCE_DIR}/examples/client/common/object_device.c"
        "${wakaama_SOURCE_DIR}/examples/client/common/object_access_control.c"
        "${wakaama_SOURCE_DIR}/examples/client/common/object_connectivity_moni.c"
        "${wakaama_SOURCE_DIR}/examples/client/common/object_location.c"
        "${wakaama_SOURCE_DIR}/examples/client/common/object_connectivity_stat.c"
    )
    set_source_files_properties(
        "${wakaama_SOURCE_DIR}/examples/client/common/object_security.c"
        "${wakaama_SOURCE_DIR}/examples/client/common/object_server.c"
        "${wakaama_SOURCE_DIR}/examples/client/common/object_device.c"
        PROPERTIES COMPILE_DEFINITIONS "_POSIX_C_SOURCE=200809"
    )
    target_include_directories(slc PRIVATE
        "${wakaama_SOURCE_DIR}/examples/client/common"
        "${wakaama_SOURCE_DIR}/coap/er-coap-13"
    )
    target_link_libraries(slc PRIVATE wakaama_static)
    target_compile_definitions(slc PRIVATE APP_LWM2M_WAKAAMA_ENABLE)
    target_link_libraries(wisun_node_monitoring_lfn_2 PRIVATE wakaama_static)
endif()

# Include managed project content if available
include(wisun_node_monitoring_lfn_2_project.cmake OPTIONAL RESULT_VARIABLE managed_project)
if(managed_project)
    message(STATUS "Using managed project content from ${managed_project}")
endif()

# Force the gcc linker command
set_target_properties(wisun_node_monitoring_lfn_2 PROPERTIES LINKER_LANGUAGE C)

# Create .bin, .hex and .s37 artifacts after building the project
add_custom_command(TARGET wisun_node_monitoring_lfn_2
    POST_BUILD
    COMMAND ${CMAKE_OBJCOPY} ${OBJCOPY_SREC_CMD} --srec-len=28 "$<TARGET_FILE:wisun_node_monitoring_lfn_2>" "$<TARGET_FILE_DIR:wisun_node_monitoring_lfn_2>/$<TARGET_FILE_BASE_NAME:wisun_node_monitoring_lfn_2>.s37"
    COMMAND ${CMAKE_OBJCOPY} ${OBJCOPY_IHEX_CMD} "$<TARGET_FILE:wisun_node_monitoring_lfn_2>" "$<TARGET_FILE_DIR:wisun_node_monitoring_lfn_2>/$<TARGET_FILE_BASE_NAME:wisun_node_monitoring_lfn_2>.hex"
    COMMAND ${CMAKE_OBJCOPY} ${OBJCOPY_BIN_CMD}  "$<TARGET_FILE:wisun_node_monitoring_lfn_2>" "$<TARGET_FILE_DIR:wisun_node_monitoring_lfn_2>/$<TARGET_FILE_BASE_NAME:wisun_node_monitoring_lfn_2>.bin" 
)

# Run post-build pipeline to perform additional post-processing
if(post_build_command)
add_custom_command(TARGET wisun_node_monitoring_lfn_2
    POST_BUILD
    WORKING_DIRECTORY ${CMAKE_CURRENT_LIST_DIR}/..
    COMMAND ${post_build_command}
)
endif()
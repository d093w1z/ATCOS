# Main executable
file(GLOB_RECURSE SRC_FILES CONFIGURE_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/*.cpp)
file(GLOB_RECURSE UTIL_SRC_FILES CONFIGURE_DEPENDS ${CMAKE_SOURCE_DIR}/src/utils/*.cpp)

add_executable(ATCOS ${SRC_FILES} ${UTIL_SRC_FILES})
target_link_libraries(ATCOS PRIVATE ATCOS_lib PRIVATE SFML::Graphics SFML::Audio PRIVATE spdlog tomlplusplus::tomlplusplus PUBLIC TracyClient)
target_include_directories(ATCOS PUBLIC ${CMAKE_SOURCE_DIR}/src/game ${CMAKE_SOURCE_DIR}/src/utils)

# Live ADS-B feeds need libcurl (HTTPS); without it the game builds with live mode disabled
find_package(CURL)
if(CURL_FOUND)
    target_link_libraries(ATCOS PRIVATE CURL::libcurl)
    target_compile_definitions(ATCOS PRIVATE ATCOS_HAS_CURL)
else()
    message(STATUS "libcurl not found: live traffic (--live) disabled")
endif()

# Set folders for IDEs (like VS or CLion)
set_target_properties(ATCOS PROPERTIES FOLDER "Executables")


# Copy assets to bin/ on every build (a post-build step would skip new assets when the
# executable is up to date)
add_custom_target(ATCOS_assets ALL
    COMMAND ${CMAKE_COMMAND} -E copy_directory
            ${CMAKE_SOURCE_DIR}/assets
            ${CMAKE_RUNTIME_OUTPUT_DIRECTORY}/assets
)
add_dependencies(ATCOS ATCOS_assets)
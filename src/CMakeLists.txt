find_package(Threads REQUIRED)
find_package(nlohmann_json REQUIRED)

add_library(app_components STATIC
    hello/hello.cpp
    viewer/image_client.cpp
    viewer/panel_layout.cpp
    viewer/settings.cpp
)
target_include_directories(app_components PUBLIC
    "${CMAKE_CURRENT_SOURCE_DIR}/hello"
    "${CMAKE_CURRENT_SOURCE_DIR}/viewer"
)
target_link_libraries(app_components PUBLIC Threads::Threads nlohmann_json::nlohmann_json)

add_executable(viewporter main.cpp)
target_link_libraries(viewporter PRIVATE Siv3D app_components)
target_include_directories(viewporter PRIVATE
    "${CMAKE_SOURCE_DIR}/external/OpenSiv3D/Siv3D/include"
    "${CMAKE_SOURCE_DIR}/external/OpenSiv3D/Siv3D/include/ThirdParty"
)
set_target_properties(viewporter PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)
add_custom_command(TARGET viewporter POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_directory
        "${CMAKE_SOURCE_DIR}/external/OpenSiv3D/Linux/App/resources"
        "$<TARGET_FILE_DIR:viewporter>/resources"
)

add_executable(lz77_tests test_lz77.cpp)
target_include_directories(lz77_tests PRIVATE ${CMAKE_SOURCE_DIR}/modules/liblandstalker/landstalker/include)
target_link_libraries(lz77_tests PRIVATE landstalker GTest::gtest_main)

include(GoogleTest)
gtest_discover_tests(lz77_tests)

add_executable(tilemap3d_tests test_tilemap3d.cpp)
target_include_directories(tilemap3d_tests PRIVATE ${CMAKE_SOURCE_DIR}/modules/liblandstalker/landstalker/include)
target_link_libraries(tilemap3d_tests PRIVATE landstalker GTest::gtest_main)
# The TMX cases include MapToTmx.h, and landstalker links pugixml privately.
if(${LANDSTALKER_BUILD_SHARED})
    target_link_libraries(tilemap3d_tests PRIVATE pugixml::shared)
else()
    target_link_libraries(tilemap3d_tests PRIVATE pugixml::static)
endif()

gtest_discover_tests(tilemap3d_tests)

add_executable(labels_tests test_labels.cpp)
target_include_directories(labels_tests PRIVATE ${CMAKE_SOURCE_DIR}/modules/liblandstalker/landstalker/include)
target_link_libraries(labels_tests PRIVATE landstalker yaml-cpp::yaml-cpp GTest::gtest_main)

gtest_discover_tests(labels_tests)

add_executable(script_tests test_script.cpp)
target_include_directories(script_tests PRIVATE ${CMAKE_SOURCE_DIR}/modules/liblandstalker/landstalker/include)
target_link_libraries(script_tests PRIVATE landstalker yaml-cpp::yaml-cpp GTest::gtest_main)

gtest_discover_tests(script_tests)

add_executable(asm_file_tests test_asm_file.cpp)
target_include_directories(asm_file_tests PRIVATE ${CMAKE_SOURCE_DIR}/modules/liblandstalker/landstalker/include)
target_link_libraries(asm_file_tests PRIVATE landstalker GTest::gtest_main)

gtest_discover_tests(asm_file_tests)

add_executable(z80_asm_file_tests test_z80_asm_file.cpp)
target_include_directories(z80_asm_file_tests PRIVATE ${CMAKE_SOURCE_DIR}/modules/liblandstalker/landstalker/include)
target_link_libraries(z80_asm_file_tests PRIVATE landstalker GTest::gtest_main)

gtest_discover_tests(z80_asm_file_tests)

add_executable(music_data_tests test_music_data.cpp)
target_include_directories(music_data_tests PRIVATE ${CMAKE_SOURCE_DIR}/modules/liblandstalker/landstalker/include)
target_link_libraries(music_data_tests PRIVATE landstalker yaml-cpp::yaml-cpp GTest::gtest_main)

gtest_discover_tests(music_data_tests)

# The ROM cases are skipped unless LANDSTALKER_ROM_PATH names a Landstalker ROM.
add_executable(room_yaml_tests test_room_yaml.cpp)
target_include_directories(room_yaml_tests PRIVATE ${CMAKE_SOURCE_DIR}/modules/liblandstalker/landstalker/include)
target_link_libraries(room_yaml_tests PRIVATE landstalker yaml-cpp::yaml-cpp GTest::gtest_main)

gtest_discover_tests(room_yaml_tests)

# Behaviour scripts. The ROM round trip runs on the ROMs given as arguments, or in
# LANDSTALKER_BEHAVIOUR_ROMS (path-list separated), or LANDSTALKER_ROM_PATH; skipped otherwise.
add_executable(behaviours_tests test_behaviours.cpp)
target_include_directories(behaviours_tests PRIVATE ${CMAKE_SOURCE_DIR}/modules/liblandstalker/landstalker/include)
target_link_libraries(behaviours_tests PRIVATE landstalker yaml-cpp::yaml-cpp GTest::gtest)

gtest_discover_tests(behaviours_tests)

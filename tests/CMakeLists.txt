add_executable(lz77_tests test_lz77.cpp)
target_include_directories(lz77_tests PRIVATE ${CMAKE_SOURCE_DIR}/modules/liblandstalker/landstalker/include)
target_link_libraries(lz77_tests PRIVATE landstalker GTest::gtest_main)

include(GoogleTest)

# Parallel Windows DLL builds can exceed the default five seconds while
# launching test binaries to list tests. This only affects discovery.
function(landstalker_discover_tests target)
    gtest_discover_tests(${target} DISCOVERY_TIMEOUT 60)
endfunction()

landstalker_discover_tests(lz77_tests)

add_executable(blockset_tests test_blockset.cpp)
target_link_libraries(blockset_tests PRIVATE landstalker GTest::gtest_main)
landstalker_discover_tests(blockset_tests)

add_executable(tilemap2d_tests test_tilemap2d.cpp)
target_link_libraries(tilemap2d_tests PRIVATE landstalker yaml-cpp::yaml-cpp GTest::gtest_main)
landstalker_discover_tests(tilemap2d_tests)

add_executable(tilemap3d_tests test_tilemap3d.cpp)
target_include_directories(tilemap3d_tests PRIVATE ${CMAKE_SOURCE_DIR}/modules/liblandstalker/landstalker/include)
target_link_libraries(tilemap3d_tests PRIVATE landstalker GTest::gtest_main)
# The TMX cases include MapToTmx.h, and landstalker links pugixml privately.
if(${LANDSTALKER_BUILD_SHARED})
    target_link_libraries(tilemap3d_tests PRIVATE pugixml::shared)
else()
    target_link_libraries(tilemap3d_tests PRIVATE pugixml::static)
endif()

landstalker_discover_tests(tilemap3d_tests)

add_executable(labels_tests test_labels.cpp)
target_include_directories(labels_tests PRIVATE ${CMAKE_SOURCE_DIR}/modules/liblandstalker/landstalker/include)
target_link_libraries(labels_tests PRIVATE landstalker yaml-cpp::yaml-cpp GTest::gtest_main)

landstalker_discover_tests(labels_tests)

# UTF-8 to wide strings and back (misc/Utils), in place of the deprecated std::codecvt_utf8
add_executable(utf8_tests test_utf8.cpp)
target_include_directories(utf8_tests PRIVATE ${CMAKE_SOURCE_DIR}/modules/liblandstalker/landstalker/include)
target_link_libraries(utf8_tests PRIVATE landstalker GTest::gtest_main)

landstalker_discover_tests(utf8_tests)

add_executable(script_tests test_script.cpp)
target_include_directories(script_tests PRIVATE ${CMAKE_SOURCE_DIR}/modules/liblandstalker/landstalker/include)
target_link_libraries(script_tests PRIVATE landstalker yaml-cpp::yaml-cpp GTest::gtest_main)

landstalker_discover_tests(script_tests)

add_executable(asm_file_tests test_asm_file.cpp)
target_include_directories(asm_file_tests PRIVATE ${CMAKE_SOURCE_DIR}/modules/liblandstalker/landstalker/include)
target_link_libraries(asm_file_tests PRIVATE landstalker GTest::gtest_main)

landstalker_discover_tests(asm_file_tests)

add_executable(z80_asm_file_tests test_z80_asm_file.cpp)
target_include_directories(z80_asm_file_tests PRIVATE ${CMAKE_SOURCE_DIR}/modules/liblandstalker/landstalker/include)
target_link_libraries(z80_asm_file_tests PRIVATE landstalker GTest::gtest_main)

landstalker_discover_tests(z80_asm_file_tests)

add_executable(music_data_tests test_music_data.cpp)
target_include_directories(music_data_tests PRIVATE ${CMAKE_SOURCE_DIR}/modules/liblandstalker/landstalker/include)
target_link_libraries(music_data_tests PRIVATE landstalker yaml-cpp::yaml-cpp GTest::gtest_main)

landstalker_discover_tests(music_data_tests)

# The ROM cases are skipped unless LANDSTALKER_ROM_PATH names a Landstalker ROM.
add_executable(room_yaml_tests test_room_yaml.cpp)
target_include_directories(room_yaml_tests PRIVATE ${CMAKE_SOURCE_DIR}/modules/liblandstalker/landstalker/include)
target_link_libraries(room_yaml_tests PRIVATE landstalker yaml-cpp::yaml-cpp GTest::gtest_main)

landstalker_discover_tests(room_yaml_tests)

# Behaviour scripts. The ROM round trip runs on the ROMs given as arguments, or in
# LANDSTALKER_BEHAVIOUR_ROMS (path-list separated), or LANDSTALKER_ROM_PATH; skipped otherwise.
add_executable(behaviours_tests test_behaviours.cpp)
target_include_directories(behaviours_tests PRIVATE ${CMAKE_SOURCE_DIR}/modules/liblandstalker/landstalker/include)
target_link_libraries(behaviours_tests PRIVATE landstalker yaml-cpp::yaml-cpp GTest::gtest)

landstalker_discover_tests(behaviours_tests)

# WaitForCondition's conditions: the strict YAML and the golden set (tests/data/conditions). The
# ROM cases (each release reads the golden set; value write-back; refusals) run on the ROMs given
# as arguments, or in LANDSTALKER_BEHAVIOUR_ROMS, or LANDSTALKER_ROM_PATH; skipped otherwise. A
# .asm argument is a disassembly's main file, read with the same templates.
add_executable(conditions_tests test_conditions.cpp)
target_include_directories(conditions_tests PRIVATE ${CMAKE_SOURCE_DIR}/modules/liblandstalker/landstalker/include)
target_compile_definitions(conditions_tests PRIVATE CONDITIONS_GOLDEN_DIR="${CMAKE_CURRENT_SOURCE_DIR}/data/conditions")
target_link_libraries(conditions_tests PRIVATE landstalker yaml-cpp::yaml-cpp GTest::gtest)

landstalker_discover_tests(conditions_tests)

# The room actions (rooms/room_actions.yaml): the strict YAML and the golden file
# (tests/data/room_actions); the ROM and disassembly cases (each release reads the golden file;
# value write-back and its refusals; the disassembly's write-back by splicing) run on the ROMs and
# .asm main files given as arguments, or in LANDSTALKER_BEHAVIOUR_ROMS, or LANDSTALKER_ROM_PATH;
# skipped otherwise.
add_executable(room_actions_tests test_room_actions.cpp)
target_include_directories(room_actions_tests PRIVATE ${CMAKE_SOURCE_DIR}/modules/liblandstalker/landstalker/include)
target_compile_definitions(room_actions_tests PRIVATE ROOM_ACTIONS_GOLDEN_DIR="${CMAKE_CURRENT_SOURCE_DIR}/data/room_actions")
target_link_libraries(room_actions_tests PRIVATE landstalker yaml-cpp::yaml-cpp GTest::gtest)

landstalker_discover_tests(room_actions_tests)

# The view masks (rooms/view_masks.yaml): the strict YAML, its round trip and the game's list; the
# list each release's rooms get (ViewMasks::ForGame) on the ROMs and .asm main files given as
# arguments, or in LANDSTALKER_BEHAVIOUR_ROMS, or LANDSTALKER_ROM_PATH; skipped otherwise.
add_executable(view_masks_tests test_view_masks.cpp)
target_include_directories(view_masks_tests PRIVATE ${CMAKE_SOURCE_DIR}/modules/liblandstalker/landstalker/include)
target_link_libraries(view_masks_tests PRIVATE landstalker yaml-cpp::yaml-cpp GTest::gtest)

landstalker_discover_tests(view_masks_tests)

# The input playback table (entities/input_playback.yaml, InputPlayback.h): its bytes as the game
# reads them, the strict YAML and its round trip; each release's table and uses
# (SpriteData::GetInputPlaybackUses) from its ROM's bytes and code or its disassembly's, patched
# code read or refused, the table written back into a ROM and a disassembly (the US one, copied),
# uses that differ from the code's refused, on the ROMs and .asm main files given as arguments, or
# in LANDSTALKER_BEHAVIOUR_ROMS, or LANDSTALKER_ROM_PATH; skipped otherwise.
add_executable(input_playback_tests test_input_playback.cpp)
target_include_directories(input_playback_tests PRIVATE ${CMAKE_SOURCE_DIR}/modules/liblandstalker/landstalker/include)
target_link_libraries(input_playback_tests PRIVATE landstalker yaml-cpp::yaml-cpp GTest::gtest)

landstalker_discover_tests(input_playback_tests)

# The special floors' rules (physics.yaml floors.damage and floors.ice, SpriteData::PhysicsRules):
# the strict YAML (blocked_by optional for every floor) and its refusals; each release's floors read
# from its ROM's code and its disassembly's, the same; the ice's boots written back into a copy of
# the ROM and of the disassembly (the US one) and read again, uses.ice still read; patched code
# refused, on the ROMs and .asm main files given as arguments, or in LANDSTALKER_BEHAVIOUR_ROMS, or
# LANDSTALKER_ROM_PATH; skipped otherwise.
add_executable(floors_tests test_floors.cpp)
target_include_directories(floors_tests PRIVATE ${CMAKE_SOURCE_DIR}/modules/liblandstalker/landstalker/include)
target_link_libraries(floors_tests PRIVATE landstalker yaml-cpp::yaml-cpp GTest::gtest)

landstalker_discover_tests(floors_tests)

# Item use (items/use/ItemNNN.yaml, items/item_use.yaml, ItemUse.h, ItemUseCode.h): the strict YAML
# and its contexts; each release's handlers and module read by code shape (the whistle's
# FIX_WHISTLE_CHECK test where the release has it), value edits written back into a ROM and read
# back, structural edits refused; the disassembly read as its ROM and written back by splicing, on
# the ROMs and .asm main files given as arguments, or in LANDSTALKER_BEHAVIOUR_ROMS, or
# LANDSTALKER_ROM_PATH; skipped otherwise.
add_executable(item_use_tests test_item_use.cpp)
target_include_directories(item_use_tests PRIVATE ${CMAKE_SOURCE_DIR}/modules/liblandstalker/landstalker/include)
target_link_libraries(item_use_tests PRIVATE landstalker yaml-cpp::yaml-cpp GTest::gtest)

landstalker_discover_tests(item_use_tests)

# Friday's overlay animation (entities/friday.yaml, SpriteData::GetFridayRules): each release's
# values read from UpdateFridayAnimation's code by shape, the same in all six, and its 15 paths; the
# strict YAML's round trip and refusals; edits written into a ROM and a disassembly (the first given,
# copied) and read back, only the changed operands; patched code refused, naming the routine, on the
# ROMs and .asm main files given as arguments, or in LANDSTALKER_BEHAVIOUR_ROMS; skipped otherwise.
add_executable(friday_tests test_friday.cpp)
target_include_directories(friday_tests PRIVATE ${CMAKE_SOURCE_DIR}/modules/liblandstalker/landstalker/include)
target_link_libraries(friday_tests PRIVATE landstalker yaml-cpp::yaml-cpp GTest::gtest)

landstalker_discover_tests(friday_tests)

# Cutscenes (cutscenes/CutsceneNNN.yaml, cutscenes/helpers.yaml, Cutscenes.h, CutsceneCode.h): the
# strict YAML and its checks; each release's 347 handlers and their helpers read by statement
# templates with no Raw, the releases' differences (the ending's coins and pose target, the
# Armlet's hidden entities), value edits written back into a ROM and read back, structural edits
# refused, ScriptData's cutscene data; the disassembly read as its ROM and written back by
# splicing, on the ROMs and .asm main files given as arguments, or in LANDSTALKER_BEHAVIOUR_ROMS,
# or LANDSTALKER_ROM_PATH; skipped otherwise.
add_executable(cutscene_tests test_cutscenes.cpp)
target_include_directories(cutscene_tests PRIVATE ${CMAKE_SOURCE_DIR}/modules/liblandstalker/landstalker/include)
target_link_libraries(cutscene_tests PRIVATE landstalker yaml-cpp::yaml-cpp GTest::gtest)

landstalker_discover_tests(cutscene_tests)

# The dialogue scripts (dialogue/*.yaml, Dialogue.h, DialogueCode.h): the strict YAML, its round trip
# and Check's refusals; each release's blob, tables, functions, progress lists and rules read from
# its ROM and its disassembly (equal, no Raw code), value edits written into a ROM and a
# disassembly and read back, structural edits refused on the ROM and written whole into the
# disassembly, on the ROMs and .asm main files given as arguments, or in LANDSTALKER_BEHAVIOUR_ROMS;
# skipped otherwise. With LANDSTALKER_DISASM_BUILD (a scratch folder) and wine, the archive form is
# re-emitted and assembled into each release's ROM.
add_executable(dialogue_tests test_dialogue.cpp)
target_include_directories(dialogue_tests PRIVATE ${CMAKE_SOURCE_DIR}/modules/liblandstalker/landstalker/include)
target_link_libraries(dialogue_tests PRIVATE landstalker yaml-cpp::yaml-cpp GTest::gtest)

landstalker_discover_tests(dialogue_tests)

# The enemy AI's ported modules (entities/enemy_ai/<Module>.yaml and .lua, EnemyAi.h): the schemas,
# the strict params files and their refusals, the canonical bodies and the edited-body check; each
# release's values read through the templates (the same in all six), value edits written into a
# ROM and a disassembly (the first given, copied) and read back, only the changed operands; patched
# code refused naming the routine, the address or line and the first line that differs, on the ROMs
# and .asm main files given as arguments, or in LANDSTALKER_BEHAVIOUR_ROMS; skipped otherwise.
add_executable(enemy_ai_tests test_enemy_ai.cpp)
target_include_directories(enemy_ai_tests PRIVATE ${CMAKE_SOURCE_DIR}/modules/liblandstalker/landstalker/include)
target_link_libraries(enemy_ai_tests PRIVATE landstalker yaml-cpp::yaml-cpp GTest::gtest)

# GoogleTest reports only the SEH code for access violations. Retain source
# locations in Release and report the fault before GoogleTest unwinds the stack.
if(MSVC)
    target_sources(enemy_ai_tests PRIVATE WindowsTestDiagnostics.cpp)
    target_compile_options(landstalker PRIVATE $<$<CONFIG:Release>:/Zi>)
    target_compile_options(enemy_ai_tests PRIVATE $<$<CONFIG:Release>:/Zi>)
    target_link_options(enemy_ai_tests PRIVATE $<$<CONFIG:Release>:/DEBUG:FULL> /INCREMENTAL:NO)
    if(LANDSTALKER_BUILD_SHARED)
        target_link_options(landstalker PRIVATE $<$<CONFIG:Release>:/DEBUG:FULL>)
    endif()
    target_link_libraries(enemy_ai_tests PRIVATE dbghelp)
endif()

landstalker_discover_tests(enemy_ai_tests)

add_executable(asset_export_tests test_asset_export.cpp)
target_link_libraries(asset_export_tests PRIVATE landstalker yaml-cpp::yaml-cpp GTest::gtest_main)
landstalker_discover_tests(asset_export_tests)

# CodeShape's conditional assembly (ActiveLines: if, elseif, else) and alternatives (ResolvePairs),
# on hand-written lines (src/main/CodeShape.h is internal: header-only)
add_executable(code_shape_tests test_code_shape.cpp)
target_include_directories(code_shape_tests PRIVATE ${CMAKE_SOURCE_DIR}/modules/liblandstalker/landstalker/include)
target_link_libraries(code_shape_tests PRIVATE landstalker GTest::gtest_main)

landstalker_discover_tests(code_shape_tests)

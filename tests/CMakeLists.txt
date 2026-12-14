# Plain C tests, no framework. Each test is an executable that exits 0 on success.
foreach(t test_ini test_crc32 test_pack test_rom test_table test_text test_mod test_lz test_dialogue test_png test_gfx test_brr test_audio test_song test_sfx test_events test_bust test_stagemap test_terrain test_itemext test_classext test_endrules test_credits test_sprites test_stageext test_modsave test_tilemap test_attackname test_attackext)
  add_executable(${t} ${t}.c)
  target_link_libraries(${t} PRIVATE ogre_res m)
  add_test(NAME ${t} COMMAND ${t})
endforeach()

# Fast-forward / pause state from the mouse side buttons (no SDL).
add_executable(test_pacing test_pacing.c ${CMAKE_SOURCE_DIR}/src/platform/pacing.c)
add_test(NAME test_pacing COMMAND test_pacing)

# The item overlay in the memory map needs the engine (no SDL).
add_executable(test_itemov test_itemov.c)
target_link_libraries(test_itemov PRIVATE ogre_engine ogre_res m)
add_test(NAME test_itemov COMMAND test_itemov)

# The class overlay hooks and the name window (no game data).
add_executable(test_classov test_classov.c)
target_link_libraries(test_classov PRIVATE ogre_engine ogre_res m)
add_test(NAME test_classov COMMAND test_classov)

# Optional: run the real game from an install (never uses the ROM directly).
#   cmake -B build -DOGRE_TEST_INSTALL=/path/to/install   (or env OGRE_TEST_INSTALL)
if(NOT OGRE_TEST_INSTALL AND DEFINED ENV{OGRE_TEST_INSTALL})
  set(OGRE_TEST_INSTALL "$ENV{OGRE_TEST_INSTALL}")
endif()
if(OGRE_TEST_INSTALL)
  add_test(NAME game_headless
           COMMAND $<TARGET_FILE:ogre> --data ${OGRE_TEST_INSTALL} --headless 300 --no-sram --hash)
endif()

# Windows cross build under wine (tools/wine_smoke.sh): skipped (exit 77) without wine, build-win or ROM.
if(NOT WIN32)
  add_test(NAME wine_smoke COMMAND ${CMAKE_SOURCE_DIR}/tools/wine_smoke.sh ${CMAKE_SOURCE_DIR}/build-win)
  set_tests_properties(wine_smoke PROPERTIES SKIP_RETURN_CODE 77 TIMEOUT 900)
  # Windows release zip (tools/build_win_package.sh): built and checked, then the unzipped package is
  # installed and booted under wine. Both skip (77) without the user-space toolchain, wine or ROM.
  add_test(NAME win_package COMMAND ${CMAKE_SOURCE_DIR}/tools/build_win_package.sh --check-only)
  set_tests_properties(win_package PROPERTIES SKIP_RETURN_CODE 77 TIMEOUT 1800 RUN_SERIAL ON)
  add_test(NAME wine_smoke_zip COMMAND ${CMAKE_SOURCE_DIR}/tools/wine_smoke.sh ${CMAKE_SOURCE_DIR}/build-win/ogre-${OGRE_VERSION}-windows-${CMAKE_SYSTEM_PROCESSOR}.zip)
  set_tests_properties(wine_smoke_zip PROPERTIES SKIP_RETURN_CODE 77 TIMEOUT 900 DEPENDS win_package)
endif()

# Example mods: static check always; applied to a real install and run 300 frames when one is given.
find_package(Python3 REQUIRED COMPONENTS Interpreter)
add_test(NAME example_mods
         COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/run_example_mods.py
                 ${CMAKE_SOURCE_DIR} $<TARGET_FILE:ogre> "${OGRE_TEST_INSTALL}")

# tools/soak.py helpers (hash-log parsing, divergence and hang detection); no ROM needed.
add_test(NAME soak_tool
         COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/test_soak.py ${CMAKE_SOURCE_DIR})

# Package checker self-test (synthetic trees, no ROM).
add_test(NAME package_check
         COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/test_package_check.py ${CMAKE_SOURCE_DIR})

# ogre-install window (headless dummy video driver). The valid-ROM part runs when a ROM is given:
# cmake -B build -DOGRE_TEST_ROM=/path/ogre.sfc (or env OGRE_TEST_ROM). The ROM is never copied into the repo.
if(NOT OGRE_TEST_ROM AND DEFINED ENV{OGRE_TEST_ROM})
  set(OGRE_TEST_ROM "$ENV{OGRE_TEST_ROM}")
endif()
add_test(NAME installer_gui
         COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/test_installer_gui.py
                 $<TARGET_FILE:ogre-install> "${OGRE_TEST_ROM}")
# ogre-install --prepare (the RecompLauncher setup step); the valid-ROM part runs when a ROM is given
add_test(NAME installer_prepare
         COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/test_installer_prepare.py
                 $<TARGET_FILE:ogre-install> "${OGRE_TEST_ROM}")

# Which ROM code can load the tilemap blocks no traced screen reached (static scan, OGRE-131); skips without a ROM
if(OGRE_TEST_ROM)
  add_test(NAME tilemap_callers
           COMMAND ${Python3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/tools/tilemap_callers.py "${OGRE_TEST_ROM}")
endif()

# Stage 0 cleared by mouse only, from a cold boot (OGRE-66; tools/stage_route.py): needs an install, no save state.
# stage_clear_mouse also saves the stage-2 map to the build directory; stage2_clear_mouse (OGRE-152) plays on from it,
# stage3_clear_mouse (OGRE-153) from the world map that one saves, stage4_clear_mouse (OGRE-159) from the next one and
# stage5_clear_mouse (OGRE-167) from the one after, stage6_city_mouse (OGRE-175) and stage6_clear_mouse (OGRE-172) from the next;
# stage6_clear_mouse saves the world map after DATA SAVE, stage7_clear_mouse (OGRE-189) plays on from it.
if(OGRE_TEST_INSTALL)
  set(STAGE2_STATE ${CMAKE_CURRENT_BINARY_DIR}/stage2_map.state)
  set(STAGE3_STATE ${CMAKE_CURRENT_BINARY_DIR}/stage3_map.state)
  set(STAGE4_STATE ${CMAKE_CURRENT_BINARY_DIR}/stage4_map.state)
  set(STAGE5_STATE ${CMAKE_CURRENT_BINARY_DIR}/stage5_map.state)
  set(STAGE6_STATE ${CMAKE_CURRENT_BINARY_DIR}/stage6_map.state)
  set(STAGE7_STATE ${CMAKE_CURRENT_BINARY_DIR}/stage7_map.state)
  set(STAGE8_STATE ${CMAKE_CURRENT_BINARY_DIR}/stage8_map.state)
  add_test(NAME stage_clear_mouse
           COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/run_stage_clear_check.py
                   $<TARGET_FILE:ogre> ${OGRE_TEST_INSTALL} ${STAGE2_STATE})
  add_test(NAME stage2_clear_mouse
           COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/run_stage2_clear_check.py
                   $<TARGET_FILE:ogre> ${OGRE_TEST_INSTALL} ${STAGE2_STATE} ${STAGE3_STATE})
  add_test(NAME stage3_clear_mouse
           COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/run_stage3_clear_check.py
                   $<TARGET_FILE:ogre> ${OGRE_TEST_INSTALL} ${STAGE3_STATE} ${STAGE4_STATE})
  add_test(NAME stage4_clear_mouse
           COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/run_stage4_clear_check.py
                   $<TARGET_FILE:ogre> ${OGRE_TEST_INSTALL} ${STAGE4_STATE} ${STAGE5_STATE})
  add_test(NAME stage5_clear_mouse
           COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/run_stage5_clear_check.py
                   $<TARGET_FILE:ogre> ${OGRE_TEST_INSTALL} ${STAGE5_STATE} ${STAGE6_STATE})
  add_test(NAME stage6_city_mouse
           COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/run_stage6_city_check.py
                   $<TARGET_FILE:ogre> ${OGRE_TEST_INSTALL} ${STAGE6_STATE})
  set_tests_properties(stage6_city_mouse PROPERTIES FIXTURES_REQUIRED stage6_map)
  add_test(NAME stage6_clear_mouse
           COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/run_stage6_clear_check.py
                   $<TARGET_FILE:ogre> ${OGRE_TEST_INSTALL} ${STAGE6_STATE} ${STAGE7_STATE})
  set_tests_properties(stage6_clear_mouse PROPERTIES FIXTURES_REQUIRED stage6_map FIXTURES_SETUP stage7_map)
  add_test(NAME stage7_clear_mouse
           COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/run_stage7_clear_check.py
                   $<TARGET_FILE:ogre> ${OGRE_TEST_INSTALL} ${STAGE7_STATE} ${STAGE8_STATE})
  set_tests_properties(stage7_clear_mouse PROPERTIES FIXTURES_REQUIRED stage7_map FIXTURES_SETUP stage8_map)
  # Deploy the first unit and click its destination on stage 7, mouse against pad (OGRE-193).
  add_test(NAME stage7_deploy_mouse
           COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/run_stage7_deploy_check.py
                   $<TARGET_FILE:ogre> ${OGRE_TEST_INSTALL} ${STAGE7_STATE})
  set_tests_properties(stage7_deploy_mouse PROPERTIES FIXTURES_REQUIRED stage7_map)
  # Windows of a five- and a three-member enemy unit on the stage 7 map, mouse against pad (OGRE-179).
  foreach(kind five7 three7)
    add_test(NAME ${kind}_window_mouse
             COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/run_unit_window_check.py
                     $<TARGET_FILE:ogre> ${OGRE_TEST_INSTALL} ${kind} ${STAGE7_STATE})
    set_tests_properties(${kind}_window_mouse PROPERTIES FIXTURES_REQUIRED stage7_map)
  endforeach()
  # YES to the boss's surrender question on stage 6, mouse against pad (OGRE-191).
  add_test(NAME stage6_boss_yes_mouse
           COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/run_stage6_boss_yes_check.py
                   $<TARGET_FILE:ogre> ${OGRE_TEST_INSTALL} ${STAGE6_STATE})
  set_tests_properties(stage6_boss_yes_mouse PROPERTIES FIXTURES_REQUIRED stage6_map)
  add_test(NAME stage8_clear_mouse
           COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/run_stage8_clear_check.py
                   $<TARGET_FILE:ogre> ${OGRE_TEST_INSTALL} ${STAGE8_STATE})
  set_tests_properties(stage8_clear_mouse PROPERTIES FIXTURES_REQUIRED stage8_map)
  set_tests_properties(stage_clear_mouse PROPERTIES FIXTURES_SETUP stage2_map)
  # TACTICS and RETREAT in the second fight state 03:8828, in a stage-2 fight (OGRE-156).
  add_test(NAME battle_menu_step_mouse
           COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/run_battle_menu_check.py
                   $<TARGET_FILE:ogre> ${OGRE_TEST_INSTALL} ${STAGE2_STATE} step)
  set_tests_properties(battle_menu_step_mouse PROPERTIES FIXTURES_REQUIRED stage2_map)
  # BEFRIEND in a real neutral monster fight, met on the stage-2 map (OGRE-161).
  add_test(NAME befriend_neutral_mouse
           COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/run_battle_menu_check.py
                   $<TARGET_FILE:ogre> ${OGRE_TEST_INSTALL} ${STAGE2_STATE} neutral)
  set_tests_properties(befriend_neutral_mouse PROPERTIES FIXTURES_REQUIRED stage2_map)
  # The same fight with a full army: the erase question and screen (OGRE-166).
  add_test(NAME befriend_full_army_mouse
           COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/run_battle_menu_check.py
                   $<TARGET_FILE:ogre> ${OGRE_TEST_INSTALL} ${STAGE2_STATE} full)
  set_tests_properties(befriend_full_army_mouse PROPERTIES FIXTURES_REQUIRED stage2_map)
  # The erase question of a full army: a stock character, and a member of a unit not on the map (OGRE-176).
  add_test(NAME befriend_full_erase_stock_mouse
           COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/run_battle_menu_check.py
                   $<TARGET_FILE:ogre> ${OGRE_TEST_INSTALL} ${STAGE2_STATE} full_stock)
  set_tests_properties(befriend_full_erase_stock_mouse PROPERTIES FIXTURES_REQUIRED stage2_map)
  add_test(NAME befriend_full_erase_other_mouse
           COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/run_battle_menu_check.py
                   $<TARGET_FILE:ogre> ${OGRE_TEST_INSTALL} ${STAGE2_STATE} full_other)
  set_tests_properties(befriend_full_erase_other_mouse PROPERTIES FIXTURES_REQUIRED stage2_map)
  set_tests_properties(stage2_clear_mouse PROPERTIES FIXTURES_REQUIRED stage2_map FIXTURES_SETUP stage3_map)
  set_tests_properties(stage3_clear_mouse PROPERTIES FIXTURES_REQUIRED stage3_map FIXTURES_SETUP stage4_map)
  set_tests_properties(stage4_clear_mouse PROPERTIES FIXTURES_REQUIRED stage4_map FIXTURES_SETUP stage5_map)
  set_tests_properties(stage5_clear_mouse PROPERTIES FIXTURES_REQUIRED stage5_map FIXTURES_SETUP stage6_map)
  # YES to Deneb's question on stage 5, mouse against pad (OGRE-173).
  add_test(NAME stage5_deneb_yes_mouse
           COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/run_stage5_deneb_check.py
                   $<TARGET_FILE:ogre> ${OGRE_TEST_INSTALL} ${STAGE5_STATE})
  set_tests_properties(stage5_deneb_yes_mouse PROPERTIES FIXTURES_REQUIRED stage5_map)
  # A town liberated and a tarot card used there, mouse against pad: stage 3 (OGRE-164), stage 4 (OGRE-168) and stage 5 (OGRE-183).
  foreach(n 3 4 5)
    add_test(NAME stage${n}_town_mouse
             COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/run_town_check.py
                     $<TARGET_FILE:ogre> ${OGRE_TEST_INSTALL} ${STAGE${n}_STATE} stage${n})
    set_tests_properties(stage${n}_town_mouse PROPERTIES FIXTURES_REQUIRED stage${n}_map)
  endforeach()
  # An item bought at the stage-5 shop (the Trade City ROSEANHELS), mouse against pad (OGRE-185).
  add_test(NAME stage5_shop_buy_mouse
           COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/run_shop_check.py
                   $<TARGET_FILE:ogre> ${OGRE_TEST_INSTALL} ${STAGE5_STATE})
  set_tests_properties(stage5_shop_buy_mouse PROPERTIES FIXTURES_REQUIRED stage5_map)
  # NO to either card question of the stage-3 town, mouse against pad (OGRE-170).
  foreach(v nopull nokeep)
    add_test(NAME stage3_town_${v}_mouse
             COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/run_town_check.py
                     $<TARGET_FILE:ogre> ${OGRE_TEST_INSTALL} ${STAGE3_STATE} stage3 ${v})
    set_tests_properties(stage3_town_${v}_mouse PROPERTIES FIXTURES_REQUIRED stage3_map)
  endforeach()
  # The destination click on the stage-3 town itself, mouse against pad (OGRE-181).
  add_test(NAME stage3_town_dest_mouse
           COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/run_town_check.py
                   $<TARGET_FILE:ogre> ${OGRE_TEST_INSTALL} ${STAGE3_STATE} stage3 dest)
  set_tests_properties(stage3_town_dest_mouse PROPERTIES FIXTURES_REQUIRED stage3_map)
  # A second unit deployed and two units marched to different destinations, mouse against pad (OGRE-169).
  add_test(NAME stage4_two_units_mouse
           COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/run_two_units_check.py
                   $<TARGET_FILE:ogre> ${OGRE_TEST_INSTALL} ${STAGE4_STATE})
  set_tests_properties(stage4_two_units_mouse PROPERTIES FIXTURES_REQUIRED stage4_map)
  # A second unit deployed and marched on stage 5, mouse against pad (OGRE-186).
  add_test(NAME stage5_second_unit_mouse
           COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/run_stage5_two_units_check.py
                   $<TARGET_FILE:ogre> ${OGRE_TEST_INSTALL} ${STAGE5_STATE})
  set_tests_properties(stage5_second_unit_mouse PROPERTIES FIXTURES_REQUIRED stage5_map)
  # A fight of the marching unit on stage 5: command bar, TACTICS, WEAK, mouse against pad (OGRE-188).
  add_test(NAME stage5_fight_mouse
           COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/run_stage5_fight_check.py
                   $<TARGET_FILE:ogre> ${OGRE_TEST_INSTALL} ${STAGE5_STATE})
  set_tests_properties(stage5_fight_mouse PROPERTIES FIXTURES_REQUIRED stage5_map)
  # The first unit's destination click on stage 4, mouse against pad (OGRE-182).
  add_test(NAME stage4_first_dest_mouse
           COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/run_first_dest_check.py
                   $<TARGET_FILE:ogre> ${OGRE_TEST_INSTALL} ${STAGE4_STATE})
  set_tests_properties(stage4_first_dest_mouse PROPERTIES FIXTURES_REQUIRED stage4_map)
  # A marching unit's first fight on stage 4, the tactic set from the command bar, mouse against pad (OGRE-187).
  add_test(NAME stage4_fight_mouse
           COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/run_stage4_fight_check.py
                   $<TARGET_FILE:ogre> ${OGRE_TEST_INSTALL} ${STAGE4_STATE})
  set_tests_properties(stage4_fight_mouse PROPERTIES FIXTURES_REQUIRED stage4_map)
  # A marching unit loses its first fight on stage 4 and its leader falls, mouse against pad (OGRE-190).
  add_test(NAME lost_fight_mouse
           COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/run_lost_fight_check.py
                   $<TARGET_FILE:ogre> ${OGRE_TEST_INSTALL} ${STAGE4_STATE})
  set_tests_properties(lost_fight_mouse PROPERTIES FIXTURES_REQUIRED stage4_map)
  # A dead character revived at the stage-0 temple, YES and NO at "Are you ready?", mouse against pad (OGRE-171).
  add_test(NAME temple_revive_mouse
           COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/run_temple_check.py
                   $<TARGET_FILE:ogre> ${OGRE_TEST_INSTALL})
  add_test(NAME temple_revive_no_mouse
           COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/run_temple_check.py
                   $<TARGET_FILE:ogre> ${OGRE_TEST_INSTALL} no)
  # The two refusals: not enough gold, and a unit that is not on a temple (OGRE-174).
  add_test(NAME temple_revive_poor_mouse
           COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/run_temple_check.py
                   $<TARGET_FILE:ogre> ${OGRE_TEST_INSTALL} poor)
  add_test(NAME temple_revive_away_mouse
           COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/run_temple_check.py
                   $<TARGET_FILE:ogre> ${OGRE_TEST_INSTALL} away)
  # Two dead characters: revive the second by mouse; right click at the character list and at the monk's question (OGRE-178).
  foreach(v two back_list back_monk)
    add_test(NAME temple_revive_${v}_mouse
             COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/run_temple_check.py
                     $<TARGET_FILE:ogre> ${OGRE_TEST_INSTALL} ${v})
  endforeach()
  # The unit click from the map and the choice box (pad: A), and a right click at the price message (OGRE-180).
  foreach(v unit back_price)
    add_test(NAME temple_revive_${v}_mouse
             COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/run_temple_check.py
                     $<TARGET_FILE:ogre> ${OGRE_TEST_INSTALL} ${v})
  endforeach()
  # The Recruit command of the unit window at the stage-1 headquarters: success, the two refusals, right click at each screen (OGRE-195).
  foreach(v yes full poor back_list back_cost back_sure back_place multi big big_right big_one)
    add_test(NAME recruit_${v}_mouse
             COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/run_recruit_ui_check.py
                     $<TARGET_FILE:ogre> ${OGRE_TEST_INSTALL} ${v})
  endforeach()
endif()

# Event screens stage 0 does not use, by mouse only from a cold boot (OGRE-74; tests/event_screens_mod): needs an install.
if(OGRE_TEST_INSTALL)
  add_test(NAME event_screens_mouse
           COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/run_event_screens_check.py
                   $<TARGET_FILE:ogre> ${OGRE_TEST_INSTALL})
endif()

# Title sequence and attract screens by mouse only (OGRE-117; src/game/title_screen.c): needs an install, no save state.
if(OGRE_TEST_INSTALL)
  add_test(NAME title_sequence_mouse
           COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/run_title_sequence_check.py
                   $<TARGET_FILE:ogre> ${OGRE_TEST_INSTALL})
endif()

# Optional HD font (OGRE-123): hashes unchanged, screenshot of a text window, settings file.
if(OGRE_TEST_INSTALL)
  add_test(NAME hd_font
           COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/run_hd_font_check.py
                   $<TARGET_FILE:ogre> ${OGRE_TEST_INSTALL})
endif()

# Army management by mouse only (OGRE-72; tools/army_route.py): needs an install, no save state.
if(OGRE_TEST_INSTALL)
  add_test(NAME army_mouse
           COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/run_army_check.py
                   $<TARGET_FILE:ogre> ${OGRE_TEST_INSTALL})
  # Equip swap on a character that already holds an item, mouse against pad (OGRE-201).
  add_test(NAME equip_swap_mouse
           COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/run_equip_swap_check.py
                   $<TARGET_FILE:ogre> ${OGRE_TEST_INSTALL})
endif()

# Shop and item flows of the army, other items, amounts and shops, mouse against pad (OGRE-198): need an install, no save state.
if(OGRE_TEST_INSTALL)
  foreach(v buy_heal3 buy_shop7 buy_shop28 sell_cure2 sell_sonic equip_sonic equip_durandal)
    add_test(NAME shop_items_${v}_mouse
             COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/run_shop_items_check.py
                     $<TARGET_FILE:ogre> ${OGRE_TEST_INSTALL} ${v})
  endforeach()
endif()

# Shop of a town that is not liberated is never offered (OGRE-202): needs an install, no save state.
if(OGRE_TEST_INSTALL)
  add_test(NAME shop_unliberated_refused
           COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/run_shop_unliberated_check.py
                   $<TARGET_FILE:ogre> ${OGRE_TEST_INSTALL})
endif()

# Save and load by mouse only (OGRE-146): needs an install, no save state.
if(OGRE_TEST_INSTALL)
  add_test(NAME save_mouse
           COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/run_save_check.py
                   $<TARGET_FILE:ogre> ${OGRE_TEST_INSTALL})
endif()

# Both OPTIONS screens by mouse only (OGRE-150 world map, OGRE-151 stage map): need an install, no save state.
if(OGRE_TEST_INSTALL)
  add_test(NAME options_mouse
           COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/run_options_check.py
                   $<TARGET_FILE:ogre> ${OGRE_TEST_INSTALL})
  add_test(NAME stage_options_mouse
           COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/run_options_check.py
                   $<TARGET_FILE:ogre> ${OGRE_TEST_INSTALL} stage)
endif()

# Every widget of the stage-map unit window but MOVE, by mouse against the pad (OGRE-162): needs an install, no save state.
if(OGRE_TEST_INSTALL)
  add_test(NAME unit_window_mouse
           COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/run_unit_window_check.py
                   $<TARGET_FILE:ogre> ${OGRE_TEST_INSTALL})
  # The window of an enemy unit and its members' status cards, the same way (OGRE-163).
  add_test(NAME enemy_window_mouse
           COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/run_unit_window_check.py
                   $<TARGET_FILE:ogre> ${OGRE_TEST_INSTALL} enemy)
  # The same for a unit holding a large monster and for a boss unit (OGRE-165).
  foreach(kind large boss)
    add_test(NAME ${kind}_window_mouse
             COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/run_unit_window_check.py
                     $<TARGET_FILE:ogre> ${OGRE_TEST_INSTALL} ${kind})
  endforeach()
endif()

# Ending selection (docs/CAMPAIGN.md section 4): needs an install and the user's save state ogre.state (neither is in
# the repo): cmake -B build -DOGRE_TEST_INSTALL=... -DOGRE_TEST_STATE=/path/ogre.state (or env OGRE_TEST_STATE).
if(NOT OGRE_TEST_STATE AND DEFINED ENV{OGRE_TEST_STATE})
  set(OGRE_TEST_STATE "$ENV{OGRE_TEST_STATE}")
endif()
if(NOT OGRE_TEST_RECOMP AND DEFINED ENV{OGRE_TEST_RECOMP})
  set(OGRE_TEST_RECOMP "$ENV{OGRE_TEST_RECOMP}")
endif()
if(OGRE_TEST_INSTALL AND OGRE_TEST_STATE)
  add_test(NAME ending_selection
           COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/run_ending_check.py
                   $<TARGET_FILE:ogre> ${OGRE_TEST_INSTALL} ${OGRE_TEST_STATE})
endif()

# The seven conditional stage flags $1741..$1747 (OGRE-112, docs/CAMPAIGN.md 3): the map-object handler sets them
# (only with item 7), and the stage link table then offers the conditional targets.
if(OGRE_TEST_INSTALL AND OGRE_TEST_STATE)
  add_test(NAME cond_flags
           COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/run_cond_flags_check.py
                   $<TARGET_FILE:ogre> ${OGRE_TEST_INSTALL} ${OGRE_TEST_STATE})
endif()

# map_objects table (OGRE-126): the example mod chaos-gate-stage0 makes object 0 of stage 0 a Chaos Gate ($C3).
if(OGRE_TEST_INSTALL AND OGRE_TEST_STATE)
  add_test(NAME map_objects
           COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/run_map_objects_check.py
                   ${CMAKE_SOURCE_DIR} $<TARGET_FILE:ogre> ${OGRE_TEST_INSTALL} ${OGRE_TEST_STATE})
endif()

# Right click opens the battle command bar in a fight (OGRE-118, docs/UI.md): same frames as the A press.
if(OGRE_TEST_INSTALL AND OGRE_TEST_STATE)
  add_test(NAME battle_menu_mouse
           COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/run_battle_menu_check.py
                   $<TARGET_FILE:ogre> ${OGRE_TEST_INSTALL} ${OGRE_TEST_STATE})
endif()

# The ending slots $0EFE/$0EFF, $F620 and 05:C75D (OGRE-116, docs/CAMPAIGN.md 4.1, 4.5).
if(OGRE_TEST_INSTALL AND OGRE_TEST_STATE)
  add_test(NAME ending_slots
           COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/run_ending_slots_check.py
                   $<TARGET_FILE:ogre> ${OGRE_TEST_INSTALL} ${OGRE_TEST_STATE})
endif()

# The scene number "SCENE n" before a stage (OGRE-114, docs/CAMPAIGN.md 2.1): 1 + the count of stage flags set.
if(OGRE_TEST_INSTALL AND OGRE_TEST_STATE)
  add_test(NAME scene_number
           COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/run_scene_number_check.py
                   $<TARGET_FILE:ogre> ${OGRE_TEST_INSTALL} ${OGRE_TEST_STATE})
endif()

# Event scripts in game (docs/EVENTS.md): an edited script runs, and every conditional opcode branches as named.
if(OGRE_TEST_INSTALL AND OGRE_TEST_STATE)
  add_test(NAME event_scripts
           COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/run_event_check.py
                   $<TARGET_FILE:ogre> ${OGRE_TEST_INSTALL} ${OGRE_TEST_STATE})
endif()

# Dialogue window raster split (OGRE-122): no stray sprite row above the text box.
if(OGRE_TEST_INSTALL AND OGRE_TEST_STATE)
  add_test(NAME dialogue_split
           COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/run_dialogue_split_check.py
                   $<TARGET_FILE:ogre> ${OGRE_TEST_INSTALL} ${OGRE_TEST_STATE})
endif()

# New classes in stage rosters, recruits and level-up (OGRE-61): same inputs as the ending check, plus stage0-start.state
# next to ogre.state.
if(OGRE_TEST_INSTALL AND OGRE_TEST_STATE)
  get_filename_component(OGRE_TEST_STATE_DIR "${OGRE_TEST_STATE}" DIRECTORY)
  if(EXISTS "${OGRE_TEST_STATE_DIR}/stage0-start.state")
    add_test(NAME class_rosters
             COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/run_class_roster_check.py
                     $<TARGET_FILE:ogre> ${OGRE_TEST_INSTALL} ${OGRE_TEST_STATE_DIR})
    # Decoded bytes of the characters (recruit N) records (OGRE-100)
    add_test(NAME characters
             COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/run_characters_check.py
                     $<TARGET_FILE:ogre> ${OGRE_TEST_INSTALL} ${OGRE_TEST_STATE_DIR})
    # OBJ palette slot and colours of each battle unit (OGRE-103)
    add_test(NAME unit_palette
             COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/run_unit_palette_check.py
                     $<TARGET_FILE:ogre> ${OGRE_TEST_INSTALL} ${OGRE_TEST_STATE_DIR})
    # Own attacks, counts and sprites of new classes in battle (OGRE-64)
    add_test(NAME class_battle
             COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/run_class_battle_check.py
                     $<TARGET_FILE:ogre> ${OGRE_TEST_INSTALL} ${OGRE_TEST_STATE_DIR})
    # Own leader flag and compatibility of new classes, read by game routines run with --call (OGRE-81)
    add_test(NAME class_flags
             COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/run_class_flags_check.py
                     $<TARGET_FILE:ogre> ${OGRE_TEST_INSTALL} ${OGRE_TEST_STATE_DIR})
    # A dialogue block grown past 8449 unpacked bytes, served from the image (OGRE-84)
    add_test(NAME long_block
             COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/run_long_block_check.py
                     $<TARGET_FILE:ogre> ${OGRE_TEST_INSTALL} ${OGRE_TEST_STATE_DIR})
    # Attack names past the original block, read from the added area in the name box (OGRE-93)
    add_test(NAME attack_names
             COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/run_attack_names_check.py
                     $<TARGET_FILE:ogre> ${OGRE_TEST_INSTALL} ${OGRE_TEST_STATE_DIR})
    # New attack codes: own name, effect of an existing code (OGRE-95)
    add_test(NAME new_attacks
             COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/run_new_attacks_check.py
                     $<TARGET_FILE:ogre> ${OGRE_TEST_INSTALL} ${OGRE_TEST_STATE_DIR})
    # effect_kind w0, w1, b3 (OGRE-135)
    add_test(NAME effect_kind
             COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/run_effect_kind_check.py
                     $<TARGET_FILE:ogre> ${OGRE_TEST_INSTALL} ${OGRE_TEST_STATE_DIR})
    # Own Change Class targets and leader icon of new classes (OGRE-83)
    add_test(NAME class_change
             COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/run_class_change_check.py
                     $<TARGET_FILE:ogre> ${OGRE_TEST_INSTALL} ${OGRE_TEST_STATE_DIR})
    # terrain_speed: names and movement types agree with the speed the game reads (OGRE-98)
    add_test(NAME terrain_speed
             COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/run_terrain_speed_check.py
                     $<TARGET_FILE:ogre> ${OGRE_TEST_INSTALL} ${OGRE_TEST_STATE_DIR})
    # Recruit table: the classes the Recruit screen offers per recruiter row (OGRE-96)
    add_test(NAME recruit
             COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/run_recruit_check.py
                     $<TARGET_FILE:ogre> ${OGRE_TEST_INSTALL} ${OGRE_TEST_STATE_DIR})
    # Own battle sheet and map sprite of a new class on screen (OGRE-69)
    add_test(NAME class_art
             COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/run_class_art_check.py
                     $<TARGET_FILE:ogre> ${OGRE_TEST_INSTALL} ${OGRE_TEST_STATE_DIR})
    # New items that copy an original item: use effect and equip rule (OGRE-75)
    add_test(NAME item_like
             COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/run_item_like_check.py
                     $<TARGET_FILE:ogre> ${OGRE_TEST_INSTALL} ${OGRE_TEST_STATE_DIR})
    # Which screen reads which tilemap block, traced with --trace-lz (OGRE-97)
    add_test(NAME tilemap_screens
             COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/run_tilemap_screens_check.py
                     $<TARGET_FILE:ogre> ${OGRE_TEST_INSTALL} ${OGRE_TEST_STATE_DIR})
    # Which sound effect id fires at which action, traced with --trace-sfx (OGRE-101); needs worldmap.state too
    if(EXISTS "${OGRE_TEST_STATE_DIR}/worldmap.state")
      add_test(NAME sfx_trace
               COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/run_sfx_trace_check.py
                       $<TARGET_FILE:ogre> ${OGRE_TEST_INSTALL} ${OGRE_TEST_STATE_DIR})
    endif()
    # New items with an own use effect and amount (OGRE-85)
    add_test(NAME item_effect
             COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/run_item_effect_check.py
                     $<TARGET_FILE:ogre> ${OGRE_TEST_INSTALL} ${OGRE_TEST_STATE_DIR})
    # Portrait busts added by a mod (OGRE-70); with OGRE_TEST_RECOMP it also compares hashes with --interp
    add_test(NAME bust_art
             COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/run_bust_check.py
                     $<TARGET_FILE:ogre> ${OGRE_TEST_INSTALL} ${OGRE_TEST_STATE_DIR} "${OGRE_TEST_RECOMP}")
    # Battle screen layout, tilemaps, backdrop sheet and effect / Mode 7 palettes replaced by mods (OGRE-73); needs the ROM and worldmap.state too
    if(OGRE_TEST_ROM AND EXISTS "${OGRE_TEST_STATE_DIR}/worldmap.state")
      add_test(NAME backdrop_mods
               COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/run_backdrop_check.py
                       ${CMAKE_SOURCE_DIR} $<TARGET_FILE:ogre> $<TARGET_FILE:ogre-install> ${OGRE_TEST_ROM} ${OGRE_TEST_STATE_DIR}
                       "${OGRE_TEST_RECOMP}")
    endif()
  endif()
endif()

# Late-game states from a cold boot (OGRE-62; tools/late_states.py): Music Mode, ending, credits. Needs an install.
if(OGRE_TEST_INSTALL)
  add_test(NAME late_states
           COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/run_late_states_check.py
                   $<TARGET_FILE:ogre> ${OGRE_TEST_INSTALL})
endif()

# Last screen (OGRE-139): a left click resets to the boot screens. Needs an install; builds final.state (about 55 s); also loads a save after the reset.
if(OGRE_TEST_INSTALL)
  add_test(NAME final_screen
           COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/run_final_screen_check.py
                   $<TARGET_FILE:ogre> ${OGRE_TEST_INSTALL})
endif()

# A stage added by a mod (OGRE-68): world map, start, clear, Data Save / Continue, save state, from a cold boot with the example
# mod examples/mods/new-stage. Needs an install. With OGRE_TEST_RECOMP (a recompiled build) it also compares hashes with --interp.
if(OGRE_TEST_INSTALL)
  add_test(NAME new_stage
           COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/run_new_stage_check.py
                   ${CMAKE_SOURCE_DIR} $<TARGET_FILE:ogre> ${OGRE_TEST_INSTALL} "${OGRE_TEST_RECOMP}" "${OGRE_TEST_STATE}")
endif()

# Two stages added by one mod (OGRE-86): ids 30 and 31, the second at world-map object 34. Needs an install.
if(OGRE_TEST_INSTALL)
  add_test(NAME new_stages
           COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/run_new_stages_check.py
                   ${CMAKE_SOURCE_DIR} $<TARGET_FILE:ogre> ${OGRE_TEST_INSTALL})
endif()

# Where the songs play (OGRE-76, docs/AUDIO.md 3c): title, attract demo, town visit, scripted battle ($1667), Rest in Peace, MUSIC MODE
# lines, ending, a scene_music mod row. Needs an install and ogre.state.
if(OGRE_TEST_INSTALL AND OGRE_TEST_STATE)
  add_test(NAME music_scenes
           COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/run_music_scenes_check.py
                   ${CMAKE_SOURCE_DIR} $<TARGET_FILE:ogre> ${OGRE_TEST_INSTALL} ${OGRE_TEST_STATE})
endif()

# Pitch scale of the instrument records (OGRE-102, docs/AUDIO.md 2a): the formula against the DSP pitch of the title music,
# an instruments mod and an sfx_instruments mod. Needs an install.
if(OGRE_TEST_INSTALL)
  add_test(NAME pitch_scale
           COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/run_pitch_check.py
                   ${CMAKE_SOURCE_DIR} $<TARGET_FILE:ogre> ${OGRE_TEST_INSTALL})
  # A replacement sample longer than the original goes to free sound RAM (OGRE-104)
  add_test(NAME long_sample
           COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/run_long_sample_check.py
                   $<TARGET_FILE:ogre> ${OGRE_TEST_INSTALL})
endif()

# A placed replacement sample survives battle start (OGRE-107, docs/AUDIO.md 2b): bytes and directory entries after uploads 16 and 3.
# Needs an install and ogre.state.
if(OGRE_TEST_INSTALL AND OGRE_TEST_STATE)
  add_test(NAME battle_sample
           COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/run_battle_sample_check.py
                   $<TARGET_FILE:ogre> ${OGRE_TEST_INSTALL} ${OGRE_TEST_STATE})
endif()

# The battle turn scheduler (OGRE-134, docs/BATTLE.md 9): tools/battle_order.py predicts every attacker of three different battles. Needs
# an install, ogre.state and the ROM (two table reads for the predictor).
if(OGRE_TEST_INSTALL AND OGRE_TEST_STATE AND OGRE_TEST_ROM)
  add_test(NAME turn_order
           COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/run_turn_order_check.py
                   $<TARGET_FILE:ogre> ${OGRE_TEST_INSTALL} ${OGRE_TEST_STATE} ${OGRE_TEST_ROM} ${CMAKE_SOURCE_DIR}/tools)
  add_test(NAME battle_order_selftest
           COMMAND ${Python3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/tools/battle_order.py --selftest)
endif()

# The damage line, $F8B5 alignment and $F926 daylight (OGRE-138, docs/BATTLE.md 4.1): tools/battle_damage.py predicts every hit of three battles. Needs
# an install, ogre.state and the ROM (table reads for the predictor).
if(OGRE_TEST_INSTALL AND OGRE_TEST_STATE AND OGRE_TEST_ROM)
  add_test(NAME battle_damage
           COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/run_battle_damage_check.py
                   $<TARGET_FILE:ogre> ${OGRE_TEST_INSTALL} ${OGRE_TEST_STATE} ${OGRE_TEST_ROM} ${CMAKE_SOURCE_DIR}/tools)
  add_test(NAME battle_damage_selftest
           COMMAND ${Python3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/tools/battle_damage.py --selftest)
endif()

# The target pick by stance, $F901 states 1 and 3 (OGRE-136, docs/BATTLE.md 10): the enemy side's stance is set to 1, 2, 3 and the picks follow HP. Needs
# an install and ogre.state.
if(OGRE_TEST_INSTALL AND OGRE_TEST_STATE)
  add_test(NAME target_stance
           COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/run_target_stance_check.py
                   $<TARGET_FILE:ogre> ${OGRE_TEST_INSTALL} ${OGRE_TEST_STATE})
endif()

# The added song, upload id 37 (OGRE-113, docs/AUDIO.md 1): the title screen plays it, an original song is unchanged. Needs an install.
if(OGRE_TEST_INSTALL)
  add_test(NAME new_song
           COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/run_new_song_check.py
                   ${CMAKE_SOURCE_DIR} $<TARGET_FILE:ogre> ${OGRE_TEST_INSTALL})
endif()

# World-map place object 34 (OGRE-105, docs/CAMPAIGN.md 3.1): shown, scrolled, selected and marked by native hooks, enabled by the
# test option --test-place34, from a cold boot. Needs an install. With OGRE_TEST_RECOMP it also compares hashes with --interp.
if(OGRE_TEST_INSTALL)
  add_test(NAME place34
           COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/run_place34_check.py
                   ${CMAKE_SOURCE_DIR} $<TARGET_FILE:ogre> ${OGRE_TEST_INSTALL} "${OGRE_TEST_RECOMP}")
endif()

# Stages 9-29 audit of the event scripts and the one late flow with begin_battle, mouse against pad (OGRE-196): needs an install.
if(OGRE_TEST_INSTALL)
  add_test(NAME late_events_mouse
           COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/run_late_events_check.py
                   $<TARGET_FILE:ogre> ${OGRE_TEST_INSTALL})
endif()

add_executable(slavezero_test test_app.cpp test_assets.cpp test_audio.cpp test_battle.cpp test_gfx.cpp test_launcher.cpp test_level.cpp test_menu.cpp test_player.cpp test_setup.cpp)
# Pictures of the original (tools/oracle.py) lie in the main work tree, also for builds of other work trees.
execute_process(COMMAND git -C ${CMAKE_SOURCE_DIR} rev-parse --path-format=absolute --git-common-dir
  OUTPUT_VARIABLE git_dir OUTPUT_STRIP_TRAILING_WHITESPACE)
get_filename_component(main_tree "${git_dir}" DIRECTORY)
target_compile_definitions(slavezero_test PRIVATE SLAVEZERO_ORACLE="${main_tree}/.local/oracle/runs"
  SLAVEZERO_SOURCE="${CMAKE_SOURCE_DIR}")
target_compile_options(slavezero_test PRIVATE /W4 /WX)
target_link_libraries(slavezero_test PRIVATE slavezero_launcher_model slavezero_setup_check user32 shell32 advapi32)
re_test_main(slavezero_test SLAVEZERO Data/textures.zip)
add_dependencies(slavezero_test slavezero slavezero_launcher slavezero_setup)  # started by the tests
if(NOT RE_CHECK)
  target_link_options(slavezero_test PRIVATE /SUBSYSTEM:CONSOLE,5.01)
endif()

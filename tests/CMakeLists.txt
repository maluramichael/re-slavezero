add_executable(slavezero_test test_app.cpp test_assets.cpp test_gfx.cpp)
target_compile_options(slavezero_test PRIVATE /W4 /WX)
target_link_libraries(slavezero_test PRIVATE slavezero_engine user32)
re_test_main(slavezero_test SLAVEZERO Data/textures.zip)
add_dependencies(slavezero_test slavezero)  # started by the tests
if(NOT RE_CHECK)
  target_link_options(slavezero_test PRIVATE /SUBSYSTEM:CONSOLE,5.01)
endif()

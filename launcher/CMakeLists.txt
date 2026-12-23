# What the launcher adds to the one of anvil, as a library so that tests have it.
add_library(slavezero_launcher_model STATIC slavezero.cpp)
target_include_directories(slavezero_launcher_model PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}
  PRIVATE ${PROJECT_SOURCE_DIR}/setup)
target_compile_options(slavezero_launcher_model PRIVATE ${SLAVEZERO_WARNINGS})
target_compile_definitions(slavezero_launcher_model PRIVATE SLAVEZERO_VERSION="${PROJECT_VERSION}")
target_link_libraries(slavezero_launcher_model PUBLIC anvil::launcher_ui slavezero_engine)
anvil_embed(slavezero_launcher_model slavezero_title art/title.png)
anvil_embed(slavezero_launcher_model slavezero_icon art/icon.png)

if(NOT WIN32)
  return()  # no launcher program there yet
endif()
target_link_libraries(slavezero_launcher_model PRIVATE slavezero_setup_check)  # where installed games lie

add_executable(slavezero_launcher WIN32 main.cpp launcher.rc)
set_target_properties(slavezero_launcher PROPERTIES OUTPUT_NAME re-slavezero-launcher)
target_compile_options(slavezero_launcher PRIVATE "$<$<COMPILE_LANGUAGE:CXX>:${SLAVEZERO_WARNINGS}>")
target_link_libraries(slavezero_launcher PRIVATE slavezero_launcher_model)
if(NOT RE_CHECK)
  target_link_options(slavezero_launcher PRIVATE /SUBSYSTEM:WINDOWS,5.01)
endif()

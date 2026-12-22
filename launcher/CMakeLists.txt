# What the launcher knows without a window, so that tests have it.
add_library(slavezero_launcher_model STATIC model.cpp)
target_include_directories(slavezero_launcher_model PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_compile_options(slavezero_launcher_model PRIVATE ${SLAVEZERO_WARNINGS})
target_link_libraries(slavezero_launcher_model PUBLIC slavezero_engine)

if(NOT WIN32)
  return()  # the window is Win32
endif()

add_executable(slavezero_launcher WIN32 launcher.cpp launcher.rc)
set_target_properties(slavezero_launcher PROPERTIES OUTPUT_NAME re-slavezero-launcher)
target_compile_definitions(slavezero_launcher PRIVATE SLAVEZERO_VERSION="${PROJECT_VERSION}")
target_compile_options(slavezero_launcher PRIVATE "$<$<COMPILE_LANGUAGE:CXX>:${SLAVEZERO_WARNINGS}>")
target_link_libraries(slavezero_launcher PRIVATE slavezero_launcher_model user32 gdi32 comctl32 shell32 ole32 advapi32)
if(NOT RE_CHECK)
  target_link_options(slavezero_launcher PRIVATE /SUBSYSTEM:WINDOWS,5.01)
endif()

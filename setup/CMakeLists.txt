# re-slavezero-setup.exe and the portable zip (docs/installer.md). Both carry the programs and no game files.
add_library(slavezero_setup_check STATIC game_dir.cpp)
target_include_directories(slavezero_setup_check PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_compile_options(slavezero_setup_check PRIVATE /W4 /WX)
target_link_libraries(slavezero_setup_check PUBLIC shell32 advapi32)

file(GENERATE OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/payload-$<CONFIG>.rc" CONTENT
"2000 RCDATA \"$<TARGET_FILE:slavezero>\"
2001 RCDATA \"$<TARGET_FILE:slavezero_launcher>\"
2002 RCDATA \"${PROJECT_SOURCE_DIR}/LICENSE\"
2003 RCDATA \"${PROJECT_SOURCE_DIR}/NOTICE\"
")
# The manifest is in the .rc already; as a source Ninja (tools/check.ps1) would embed it a second time.
set_source_files_properties(setup.manifest PROPERTIES HEADER_FILE_ONLY ON)
add_executable(slavezero_setup WIN32 setup.cpp setup.rc resource.h setup.manifest
  "${CMAKE_CURRENT_BINARY_DIR}/payload-$<CONFIG>.rc")
# The resource compiler does not see that the payload changed.
set_source_files_properties("${CMAKE_CURRENT_BINARY_DIR}/payload-$<CONFIG>.rc"
  PROPERTIES OBJECT_DEPENDS "$<TARGET_FILE:slavezero>;$<TARGET_FILE:slavezero_launcher>")
add_dependencies(slavezero_setup slavezero slavezero_launcher)
set_target_properties(slavezero_setup PROPERTIES OUTPUT_NAME re-slavezero-setup)
target_compile_definitions(slavezero_setup PRIVATE UNICODE _UNICODE SLAVEZERO_VERSION="${PROJECT_VERSION}")
target_compile_options(slavezero_setup PRIVATE "$<$<COMPILE_LANGUAGE:CXX>:/W4;/WX>")
target_link_libraries(slavezero_setup PRIVATE slavezero_setup_check slavezero_engine user32 gdi32 comctl32 shell32 ole32
  advapi32)
target_link_options(slavezero_setup PRIVATE /MANIFEST:NO)
if(NOT RE_CHECK)
  target_link_options(slavezero_setup PRIVATE /SUBSYSTEM:WINDOWS,5.01)
endif()

# The same programs to unpack anywhere, without registry or Start menu.
if(NOT RE_CHECK)
  set(stage "${CMAKE_CURRENT_BINARY_DIR}/portable")
  add_custom_target(slavezero_portable ALL
    COMMAND ${CMAKE_COMMAND} -E make_directory "${stage}/re-slavezero"
    COMMAND ${CMAKE_COMMAND} -E copy "$<TARGET_FILE:slavezero>" "$<TARGET_FILE:slavezero_launcher>"
      "${stage}/re-slavezero"
    COMMAND ${CMAKE_COMMAND} -E copy "${PROJECT_SOURCE_DIR}/LICENSE" "${stage}/re-slavezero/LICENSE.txt"
    COMMAND ${CMAKE_COMMAND} -E copy "${PROJECT_SOURCE_DIR}/NOTICE" "${stage}/re-slavezero/NOTICE.txt"
    COMMAND ${CMAKE_COMMAND} -E copy "${CMAKE_CURRENT_SOURCE_DIR}/portable-readme.txt"
      "${stage}/re-slavezero/README.txt"
    COMMAND ${CMAKE_COMMAND} -E chdir "${stage}" ${CMAKE_COMMAND} -E tar cf
      "$<TARGET_FILE_DIR:slavezero>/re-slavezero-${PROJECT_VERSION}-portable.zip" --format=zip re-slavezero
    VERBATIM)
  add_dependencies(slavezero_portable slavezero slavezero_launcher)
endif()

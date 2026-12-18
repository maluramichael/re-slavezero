add_library(slavezero_engine STATIC
  assets/chunks.cpp
  assets/level.cpp
  assets/menu_data.cpp
  assets/zip.cpp
  game/autopilot.cpp
  game/battle.cpp
  game/collision.cpp
  game/controls.cpp
  game/wcamera.cpp
  game/whud.cpp
  game/zplayer.cpp
  gfx/canvas.cpp
  gfx/d3d9_renderer.cpp
  gfx/renderer.cpp
  gfx/soft_renderer.cpp
  menu/menu.cpp
  platform/window.cpp
  scene/scene.cpp)
target_include_directories(slavezero_engine PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_compile_options(slavezero_engine PRIVATE /W4 /WX)
target_link_libraries(slavezero_engine PUBLIC anvil::core PRIVATE zinflate user32 gdi32)

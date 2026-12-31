add_library(slavezero_engine STATIC
  assets/chunks.cpp
  assets/language.cpp
  assets/level.cpp
  assets/menu_data.cpp
  assets/sound.cpp
  assets/zip.cpp
  audio/audio.cpp
  audio/mixer.cpp
  audio/reverb.cpp
  audio/soundscape.cpp
  game/autopilot.cpp
  game/autopilot_roofs.cpp
  game/battle.cpp
  game/battle_setup.cpp
  game/battle_minds.cpp
  game/battle_enemies.cpp
  game/battle_world.cpp
  game/battle_weapons.cpp
  game/battle_shots.cpp
  game/battle_enemy_scripts.cpp
  game/battle_bosses.cpp
  game/battle_noises.cpp
  game/battle_traffic.cpp
  game/collision.cpp
  game/controls.cpp
  game/messages.cpp
  game/settings.cpp
  game/savegame.cpp
  game/wcamera.cpp
  game/whud.cpp
  game/zanimplayer.cpp
  game/zboss1.cpp
  game/zboss2.cpp
  game/zboss3.cpp
  game/zboss4.cpp
  game/zboss5.cpp
  game/zconvoy.cpp
  game/zcounter.cpp
  game/zdestructible.cpp
  game/zcruiser.cpp
  game/zdoor.cpp
  game/zendtext.cpp
  game/zexplosion.cpp
  game/zfma.cpp
  game/zpath.cpp
  game/zplayer.cpp
  game/ztimer.cpp
  game/zjammer.cpp
  game/ztitan.cpp
  game/zraider.cpp
  game/zshiva.cpp
  game/ztrigger.cpp
  game/zvoiceover.cpp
  gfx/canvas.cpp
  gfx/renderer.cpp
  gfx/soft_renderer.cpp
  menu/internal_menu.cpp
  menu/menu.cpp
  platform/bmp.cpp
  platform/input.cpp
  scene/flare.cpp
  scene/rain.cpp
  scene/relief.cpp
  scene/scene.cpp)
target_include_directories(slavezero_engine PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_compile_options(slavezero_engine PRIVATE ${SLAVEZERO_WARNINGS})
target_link_libraries(slavezero_engine PUBLIC anvil::core PRIVATE zinflate)
# One implementation of window, sound and system for each platform.
if(NOT WIN32)
  target_sources(slavezero_engine PRIVATE gfx/d3d9_none.cpp platform/speaker_sdl.cpp platform/system_posix.cpp
    platform/window_sdl.cpp)
  target_link_libraries(slavezero_engine PUBLIC anvil::sdl)
else()
  target_sources(slavezero_engine PRIVATE gfx/d3d9_renderer.cpp platform/speaker.cpp platform/system.cpp
    platform/window.cpp)
  target_link_libraries(slavezero_engine PRIVATE user32 gdi32 winmm)
endif()

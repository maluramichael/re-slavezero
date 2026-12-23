// re-slavezero-launcher.exe: the launcher of anvil ("Big Box", docs/launcher.md there) with the controls of
// slavezero.h. Play writes what was changed to slavezero.ini beside the program and starts slavezero.exe; the game
// folder is remembered in launcher.ini. Switches for runs without a mouse: -data, -ini, -set <id>=<value>, -save,
// -play, -tab <page or number>, -shot <png>, -quit, -background, -size WxH, -scale N.
#include <windows.h>

#include <cstdlib>

#include "slavezero.h"

#pragma comment(linker,                                                                        \
                "/manifestdependency:\"type='win32' name='Microsoft.Windows.Common-Controls' " \
                "version='6.0.0.0' processorArchitecture='*' publicKeyToken='6595b64144ccf1df' language='*'\"")

// A window program: no console opens beside the launcher.
int WINAPI WinMain(HINSTANCE, HINSTANCE, LPSTR, int) {
    sz::launcher::View view(sz::launcher::theme());
    sz::launcher::Launcher launcher(sz::launcher::info(), view);
    return re::launcher::ui::run(launcher, view, __argc, __argv);
}

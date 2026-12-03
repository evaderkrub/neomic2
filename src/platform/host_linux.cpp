#include "platform/platform.h"
#include <SDL3/SDL.h>

namespace tpl::platform {
std::filesystem::path executable_directory() {
    // SDL resolves /proc/self/exe, including when launched through a symlink.
    const char* base = SDL_GetBasePath();
    return base ? std::filesystem::path(base) : std::filesystem::path{};
}

namespace host {
void decorate_window(SDL_Window*) {
    // SDL and the compositor manage Linux window decorations.
}
void set_dark_title_bar(SDL_Window*, bool) {
    // Window decorations follow the desktop's theme on Linux.
}
}
}

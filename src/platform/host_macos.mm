#include "platform/platform.h"
#include <SDL3/SDL.h>
#import <Cocoa/Cocoa.h>

namespace tpl::platform {
std::filesystem::path executable_directory() {
    // SDL returns Contents/Resources for a bundle, or the binary's directory
    // for the standalone test executables.
    const char* base = SDL_GetBasePath();
    return base ? std::filesystem::path(base) : std::filesystem::path{};
}
namespace host {
void decorate_window(SDL_Window*) {}
void set_dark_title_bar(SDL_Window* window, bool dark) {
    NSWindow* native = (__bridge NSWindow*)SDL_GetPointerProperty(
        SDL_GetWindowProperties(window), SDL_PROP_WINDOW_COCOA_WINDOW_POINTER, nullptr);
    native.appearance = [NSAppearance appearanceNamed:dark ? NSAppearanceNameDarkAqua : NSAppearanceNameAqua];
}
}
}

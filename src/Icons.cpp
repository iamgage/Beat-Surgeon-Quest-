#include "Icons.hpp"

// Puts the pictures from the assets folder into the mod. ASSETS is set by CMakeLists.txt.
#define PICTURE(name, file)                                                                      \
    asm(".section .rodata.pictures,\"a\",%progbits\n.balign 8\n" #name "_from:\n.incbin \"" ASSETS "/" file "\"\n" #name "_to:\n.previous\n"); \
    extern "C" __attribute__((visibility("hidden"))) unsigned char const name##_from[], name##_to[];
#define ICON(name) PICTURE(name##_off, #name ".png") PICTURE(name##_on, #name "-on.png")
#define PAIR(name) {{name##_off_from, name##_off_to}, {name##_on_from, name##_on_to}}

ICON(rainbow) ICON(disappear) ICON(ghost) ICON(bomb) ICON(faster) ICON(superfast) ICON(slower) ICON(flashbang) ICON(bit) ICON(sub) ICON(follow) ICON(raid) ICON(notecolor)

namespace Surgeon::Ui {
    std::span<unsigned char const> Picture(Icon icon, bool on) {
        struct Part { unsigned char const *from, *to; };
        static Part const all[IconCount][2] = {PAIR(rainbow), PAIR(disappear), PAIR(ghost), PAIR(bomb), PAIR(faster), PAIR(superfast), PAIR(slower), PAIR(flashbang), PAIR(bit), PAIR(sub), PAIR(follow), PAIR(raid), PAIR(notecolor)};
        auto& part = all[icon][on];
        return {part.from, part.to};
    }
}

#pragma once

#ifdef __EMSCRIPTEN__
#include <emscripten.h>
#endif

// Flush after a complete save, not between writing boards and the descriptor.
inline void persist_browser_files() {
#ifdef __EMSCRIPTEN__
    EM_ASM({ Module.persist(); });
#endif
}

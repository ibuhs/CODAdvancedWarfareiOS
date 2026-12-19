// Call of Duty: Advanced Warfare, default.xex 0.0.0.10 (title 41560914, media 4FA17C64), as pinned
// in disc-manifest.json. Hooks into the translated code go here.
//
// The campaign needs none: every map was opened and played on the Mac without one, and no thread
// spins while it waits for the GPU. The only game-specific code is the manifest's setjmp and
// longjmp addresses, install_content.h (the second disc's packages) and the hosts' OnTitleExit.
#include "codaw_pch.h"

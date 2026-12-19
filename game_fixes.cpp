// Call of Duty: Advanced Warfare, default.xex 0.0.0.10 (title 41560914, media 4FA17C64), as pinned
// in disc-manifest.json. Hooks into the translated code go here.
//
// The campaign needed none on the Mac: every map was opened and played there without one, and no
// thread spins while it waits for the GPU. The other game-specific code is the manifest's setjmp
// and longjmp addresses, install_content.h (the second disc's packages) and the hosts' OnTitleExit.
#include "codaw_pch.h"

#include <rex/logging/log_category.h>

#include <cstdlib>
#include <cstring>

// The engine's hang watchdog. sub_8241F040 runs on a thread of its own: it sleeps 4,000 times
// 10 ms, then looks at a word the main loop sets to 1 on every pass (sub_8241F0E8). If the word is
// set, it clears it and sleeps again; if not, it decides the game has hung, suspends the game's
// threads and writes to address 0 on purpose. On the iPhone the first launch builds every recorded
// shader before the first draw, which kept the main loop from passing for more than 40 seconds, and
// the watchdog ended the game near the end of the Preparing shaders screen (SIGBUS, guest write to
// 0x00000000 at 0x8241F0C0, on the Duo). The Mac builds the same store in seconds, so it never
// tripped there. This copy does the same checks and only logs; a real hang now stays a hang.
// CODAW_WATCHDOG=original in the environment runs the game's own watchdog instead (Mac tests).
namespace {
constexpr uint32_t kMainLoopHeartbeat = 0x83EF9330;
}  // namespace

REX_EXTERN(sub_8263BAA8);
REX_EXTERN(__imp__sub_8241F040);
REX_HOOK_RAW(sub_8241F040) {
  const char* choice = std::getenv("CODAW_WATCHDOG");
  if (choice != nullptr && std::strcmp(choice, "original") == 0) {
    REXLOG_INFO("Watchdog: the game's own, as CODAW_WATCHDOG asks");
    __imp__sub_8241F040(ctx, base);
    return;
  }
  uint32_t missed = 0;
  for (;;) {
    for (int i = 0; i < 4000; ++i) {
      ctx.r3.s64 = 10;
      sub_8263BAA8(ctx, base);  // Sleep(10)
    }
    if (REX_LOAD_U32(kMainLoopHeartbeat) != 0) {
      REX_STORE_U32(kMainLoopHeartbeat, 0);
      if (missed != 0) {
        REXLOG_INFO("Watchdog: the main loop is running again after {} s", missed * 40);
        missed = 0;
      }
      continue;
    }
    ++missed;
    REXLOG_WARN("Watchdog: the main loop has not passed for {} s (the game would end itself here)",
                missed * 40);
  }
}

// Call of Duty: Advanced Warfare, default.xex 0.0.0.10 (title 41560914, media 4FA17C64), as pinned
// in disc-manifest.json. Hooks into the translated code go here.
//
// No thread spins while it waits for the GPU. The other game-specific code is the manifest's setjmp
// and longjmp addresses, install_content.h (the second disc's packages) and the hosts' OnTitleExit.
#include "codaw_pch.h"

#include <rex/logging/log_category.h>

#include <TargetConditionals.h>

#include <atomic>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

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

// The engine's command system. The retail executable keeps it, without a console to type into:
// Cbuf_Execute (sub_8240A1F8), which the main loop calls every frame, hands each line of the command
// buffer to Cmd_ExecuteSingleCommand (sub_82409FD8). Lines queued here run first, for client 0, on
// the main thread, with the caller's registers put back afterwards.
//
// The frame rate. The game runs at 60 FPS, capped by the engine's com_maxfps (registered by
// sub_82418030 with 60 as its default, 0 to 1000, no cheat flag). At 30 the main loop waits between
// frames, so each second has half the game, render and GPU work: in Greece on the Mac, GPU busy fell
// from 31-36% to 16-17% and the busy time of the game's threads from 118-164% to 65-87% of a core.
// The runtime's own Frame Rate Limit only presents fewer pictures; the game went on making 60 a
// second, and its threads were busier (167-203%). So the app's Frame Rate setting sets com_maxfps,
// at once, and again every 600 frames at 30 in case a level sets it back. CODAW_FRAME_RATE=30 in
// the environment does the same on the Mac.
namespace {
std::mutex g_commands_lock;
std::vector<std::string> g_commands;
std::atomic<int> g_frame_rate{0};

void RunNow(PPCContext& ctx, uint8_t* base, const std::string& command);
}  // namespace

void RunConsoleCommand(const std::string& text) {
  std::lock_guard lock(g_commands_lock);
  g_commands.push_back(text);
}

namespace codaw {
void SetFrameRate(int fps) {
  g_frame_rate.store(fps == 30 ? 30 : 60, std::memory_order_relaxed);
}
}  // namespace codaw

REX_EXTERN(sub_82409FD8);  // Cmd_ExecuteSingleCommand(localClientNum, controllerIndex, text)

namespace {
void RunNow(PPCContext& ctx, uint8_t* base, const std::string& command) {
#if !TARGET_OS_IPHONE
  // "stall <seconds>" (Mac tests) holds the main loop for that long, as the iPhone's first-launch
  // shader build does, to test the hang watchdog above.
  if (command.rfind("stall ", 0) == 0) {
    const int seconds = std::atoi(command.c_str() + 6);
    std::fprintf(stderr, "test command: holding the main loop for %d s\n", seconds);
    std::this_thread::sleep_for(std::chrono::seconds(seconds));
    std::fprintf(stderr, "test command: main loop released\n");
    return;
  }
#endif
  const std::string line = command.substr(0, 900);
  const PPCContext saved = ctx;
  ctx.r1.u64 -= 1280;
  const uint32_t text = ctx.r1.u32 + 256;
  std::memcpy(base + text, line.c_str(), line.size() + 1);
  ctx.r3.u64 = 0;
  ctx.r4.u64 = saved.r4.u64;
  ctx.r5.u64 = text;
  sub_82409FD8(ctx, base);
  ctx = saved;
}
}  // namespace

REX_EXTERN(__imp__sub_8240A1F8);
REX_HOOK_RAW(sub_8240A1F8) {
  if (ctx.r3.u32 == 0) {
    static int applied = 60;
    static uint32_t passes = 0;
    if (g_frame_rate.load(std::memory_order_relaxed) == 0) {
      const char* env = std::getenv("CODAW_FRAME_RATE");
      codaw::SetFrameRate(env != nullptr ? std::atoi(env) : 60);
    }
    const int wanted = g_frame_rate.load(std::memory_order_relaxed);
    if (wanted != applied || (wanted == 30 && ++passes % 600 == 0)) {
      if (wanted != applied) {
        REXLOG_INFO("Frame rate: the game now runs at up to {} FPS (com_maxfps)", wanted);
      }
      RunNow(ctx, base, "com_maxfps " + std::to_string(wanted));
      applied = wanted;
    }
    std::vector<std::string> commands;
    {
      std::lock_guard lock(g_commands_lock);
      commands.swap(g_commands);
    }
    for (const std::string& command : commands) {
      RunNow(ctx, base, command);
      REXLOG_INFO("Console command: {}", command);
    }
  }
  __imp__sub_8240A1F8(ctx, base);
}

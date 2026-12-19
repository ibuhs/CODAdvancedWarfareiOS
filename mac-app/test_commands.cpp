// Console commands for the macOS build only; the iOS app does not contain them.
//
// The retail executable still has the engine's command system (map, ...), though it has no console
// to type into. "cmd <text>" in the input script (input_script.cpp) queues a line here, so every
// campaign map can be loaded, checked and have its shaders recorded without playing the story to its
// end. "cmd stall <seconds>" is not passed to the game: it holds the main loop on this thread for that
// long, as the iPhone's first-launch shader build does, to test the hang watchdog (game_fixes.cpp).
//
// Addresses belong to default.xex 0.0.0.10 (title 41560914, media 4FA17C64).

#include "codaw_pch.h"

#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

namespace {
std::mutex g_lock;
std::vector<std::string> g_commands;
}  // namespace

void RunConsoleCommand(const std::string& text) {
  std::lock_guard lock(g_lock);
  g_commands.push_back(text);
}

REX_EXTERN(sub_82409FD8);  // Cmd_ExecuteSingleCommand(localClientNum, controllerIndex, text)

// Cbuf_Execute(localClientNum, controllerIndex), which the main loop calls every frame: queued lines
// run first for client 0, with the caller's registers put back afterwards.
REX_EXTERN(__imp__sub_8240A1F8);
REX_HOOK_RAW(sub_8240A1F8) {
  if (ctx.r3.u32 == 0) {
    std::vector<std::string> commands;
    {
      std::lock_guard lock(g_lock);
      commands.swap(g_commands);
    }
    for (const std::string& command : commands) {
      if (command.rfind("stall ", 0) == 0) {
        const int seconds = std::atoi(command.c_str() + 6);
        std::fprintf(stderr, "test command: holding the main loop for %d s\n", seconds);
        std::this_thread::sleep_for(std::chrono::seconds(seconds));
        std::fprintf(stderr, "test command: main loop released\n");
        continue;
      }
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
      std::fprintf(stderr, "test command: %s\n", command.c_str());
    }
  }
  __imp__sub_8240A1F8(ctx, base);
}

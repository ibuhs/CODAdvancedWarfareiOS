// The second disc of Call of Duty: Advanced Warfare holds two content packages
// (content/0000000000000000/41560914/00000002/4156091407406280, 1.98 GB, and 41560914051BF3C0,
// 2.13 GB) that a console installs before playing. This port runs the game disc, so the host
// installs the packages instead: copy each file into the app root under its own name and the next
// launch installs it. tools/extract_install_content.py copies them off the disc.

#pragma once

#include <chrono>
#include <filesystem>
#include <system_error>

#include <rex/kernel/title_runtime.h>
#include <rex/logging/log_category.h>
#include <rex/path_settings.h>
#include <rex/xam/content_manager.h>

namespace codaw {

inline constexpr const char* kInstallPackages[] = {"4156091407406280", "41560914051BF3C0"};

// Installs <app root>/<package> into the profile-independent content store whenever that file is
// present, replacing an earlier install, then deletes the copied file. Copying a package in again
// is how an install is repaired. A failed install leaves the earlier one and the file in place.
// Runs before the guest starts.
inline void InstallDiscContent(rex::kernel::TitleRuntime& title,
                               const std::filesystem::path& app_root) {
  for (const char* package : kInstallPackages) {
    const std::filesystem::path installed = REX_PATHS().user_root.Get() / "0000000000000000" /
                                            "41560914" / "00000002" / package;
    const std::filesystem::path source = app_root / package;
    std::error_code ec;
    if (!std::filesystem::is_regular_file(source, ec)) {
      if (!std::filesystem::is_directory(installed, ec)) {
        REXLOG_WARN("Install disc package {} is not installed and '{}' is missing", package,
                    source.string());
      }
      continue;
    }
    REXLOG_INFO("Installing the install disc's package from '{}'", source.string());
    const auto start = std::chrono::steady_clock::now();
    rex::xam::InstallOptions options;
    options.require_running_title = false;
    options.extract = true;
    auto result = title.GetContentManager().InstallContent(source, options);
    if (!result) {
      REXLOG_ERROR("Content install failed: {}", result.error().GetDescription());
      continue;
    }
    std::filesystem::remove(source, ec);
    REXLOG_INFO("Package installed to '{}' in {} ms", installed.string(),
                std::chrono::duration_cast<std::chrono::milliseconds>(
                    std::chrono::steady_clock::now() - start)
                    .count());
  }
}

}  // namespace codaw

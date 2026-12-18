// Copyright 2026 TRIMASEL contributors.
// Distributed under the same BSD-3-Clause terms as Mozc (see LICENSE).
//
// trimasel_mozc_launcher.exe: starts mozc_server.exe the way Mozc's own client
// does (client/server_launcher.cc), using Mozc's WinSandbox unchanged:
// USER_NON_ADMIN primary token, USER_RESTRICTED_SAME_ACCESS impersonation
// token on the main thread, Low integrity, locked-down job.
//
// TRIMASEL starts this launcher inside its own Job Object
// (JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE, no breakaway). WinSandbox's own job is
// then nested in TRIMASEL's job, so mozc_server.exe and every process it
// starts stay in TRIMASEL's job after this launcher exits.
//
// Usage: trimasel_mozc_launcher.exe [--below-normal] [path-to-mozc_server.exe]
// Without a path, mozc_server.exe next to this executable is started.
// On success, prints one line "server_pid=<pid>" to stdout and exits with 0.
// On failure, prints one line "error=<step> code=<GetLastError>" and exits
// with 1. The environment of this process is inherited by the server.

#include <windows.h>

#include <cstdio>
#include <string>

#include "base/win32/win_sandbox.h"

namespace {

std::string WideToUtf8(const std::wstring& wide) {
  if (wide.empty()) {
    return "";
  }
  const int len = ::WideCharToMultiByte(CP_UTF8, 0, wide.data(),
                                        static_cast<int>(wide.size()), nullptr,
                                        0, nullptr, nullptr);
  if (len <= 0) {
    return "";
  }
  std::string utf8(len, '\0');
  ::WideCharToMultiByte(CP_UTF8, 0, wide.data(), static_cast<int>(wide.size()),
                        utf8.data(), len, nullptr, nullptr);
  return utf8;
}

std::wstring SiblingServerPath() {
  std::wstring module_path(32768, L'\0');
  const DWORD len = ::GetModuleFileNameW(
      nullptr, module_path.data(), static_cast<DWORD>(module_path.size()));
  if (len == 0 || len >= module_path.size()) {
    return L"";
  }
  module_path.resize(len);
  const size_t sep = module_path.find_last_of(L"\\/");
  if (sep == std::wstring::npos) {
    return L"";
  }
  return module_path.substr(0, sep + 1) + L"mozc_server.exe";
}

int Fail(const char* step) {
  std::printf("error=%s code=%lu\n", step, ::GetLastError());
  std::fflush(stdout);
  return 1;
}

}  // namespace

int wmain(int argc, wchar_t** argv) {
  bool below_normal = false;
  std::wstring server_path;
  for (int i = 1; i < argc; ++i) {
    const std::wstring arg = argv[i];
    if (arg == L"--below-normal") {
      below_normal = true;
    } else if (server_path.empty()) {
      server_path = arg;
    } else {
      std::printf("error=usage code=0\n");
      return 2;
    }
  }
  if (server_path.empty()) {
    server_path = SiblingServerPath();
    if (server_path.empty()) {
      return Fail("GetModuleFileName");
    }
  }

  // Same SecurityInfo as client/server_launcher.cc.
  mozc::WinSandbox::SecurityInfo info;
  info.primary_level = mozc::WinSandbox::USER_NON_ADMIN;
  info.impersonation_level = mozc::WinSandbox::USER_RESTRICTED_SAME_ACCESS;
  info.integrity_level = mozc::WinSandbox::INTEGRITY_LEVEL_LOW;
  info.use_locked_down_job = true;
  info.allow_ui_operation = false;
  info.in_system_dir = true;
  info.creation_flags = CREATE_DEFAULT_ERROR_MODE | CREATE_NO_WINDOW;
  if (below_normal) {
    info.creation_flags |= BELOW_NORMAL_PRIORITY_CLASS;
  }

  DWORD pid = 0;
  if (!mozc::WinSandbox::SpawnSandboxedProcess(WideToUtf8(server_path), "",
                                               info, &pid)) {
    return Fail("SpawnSandboxedProcess");
  }
  std::printf("server_pid=%lu\n", pid);
  std::fflush(stdout);
  return 0;
}

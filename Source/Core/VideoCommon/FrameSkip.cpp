// Copyright 2026 Dolphin Emulator Project
// SPDX-License-Identifier: GPL-2.0-or-later

#include "VideoCommon/FrameSkip.h"

#include <algorithm>
#include <mutex>
#include <vector>

#include "VideoCommon/FrameDumper.h"
#include "VideoCommon/VideoConfig.h"

namespace FrameSkip
{
namespace
{
bool s_skipping = false;
u32 s_frame_index = 0;

std::mutex s_stale_lock;
std::vector<u32> s_stale_xfbs;

bool CanSkip()
{
  if (g_ActiveConfig.iFrameSkip <= 0)
    return false;

  // Anything the emulated console can read back must not depend on what the host drew.
  if (!g_ActiveConfig.bSkipEFBCopyToRam || !g_ActiveConfig.bSkipXFBCopyToRam)
    return false;
  if (g_ActiveConfig.bEFBAccessEnable || g_ActiveConfig.bBBoxEnable ||
      g_ActiveConfig.bPerfQueriesEnable)
  {
    return false;
  }

  // Frame dumps need every frame.
  if (g_frame_dumper && g_frame_dumper->IsFrameDumping())
    return false;

  return true;
}
}  // namespace

bool IsSkippingFrame()
{
  return s_skipping;
}

void OnXFBCopy(u32 xfb_address, bool was_skipped)
{
  {
    std::lock_guard lk(s_stale_lock);
    const auto it = std::ranges::find(s_stale_xfbs, xfb_address);
    if (was_skipped && it == s_stale_xfbs.end())
      s_stale_xfbs.push_back(xfb_address);
    else if (!was_skipped && it != s_stale_xfbs.end())
      s_stale_xfbs.erase(it);
  }

  if (!CanSkip())
  {
    s_skipping = false;
    s_frame_index = 0;
    std::lock_guard lk(s_stale_lock);
    s_stale_xfbs.clear();
    return;
  }

  // Draw one frame, then skip iFrameSkip frames.
  const u32 period = static_cast<u32>(g_ActiveConfig.iFrameSkip) + 1;
  s_frame_index = (s_frame_index + 1) % period;
  s_skipping = s_frame_index != 0;
}

bool IsXFBStale(u32 xfb_address)
{
  std::lock_guard lk(s_stale_lock);
  return std::ranges::find(s_stale_xfbs, xfb_address) != s_stale_xfbs.end();
}

void Reset()
{
  s_skipping = false;
  s_frame_index = 0;
  std::lock_guard lk(s_stale_lock);
  s_stale_xfbs.clear();
}
}  // namespace FrameSkip

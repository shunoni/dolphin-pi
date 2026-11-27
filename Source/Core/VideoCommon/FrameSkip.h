// Copyright 2026 Dolphin Emulator Project
// SPDX-License-Identifier: GPL-2.0-or-later

// dolphin-pi: host-side frame skip.
//
// The emulated console still runs every frame: the game's CPU code, the FIFO, tokens, interrupts
// and everything written to emulated RAM are exactly the same as with frame skip off. On a skipped
// frame only the host's own work is dropped: drawing geometry, loading textures for those draws,
// EFB clears, EFB/XFB copies on the host GPU, and presenting the frame.
//
// It only switches on when nothing the emulated console can read depends on host rendering:
// EFB and XFB copies stored to texture only, no EFB access from the CPU, no bounding box, no
// performance queries. Otherwise it stays inactive and every frame is drawn.

#pragma once

#include "Common/CommonTypes.h"

namespace FrameSkip
{
// True while the current emulated frame is not being drawn on the host. GPU thread only.
bool IsSkippingFrame();

// Called after every XFB copy, which marks the end of an emulated frame. GPU thread only.
void OnXFBCopy(u32 xfb_address, bool was_skipped);

// True if the XFB at this address belongs to a skipped frame, so presenting it would show an
// older image. The presenter shows nothing new instead.
bool IsXFBStale(u32 xfb_address);

void Reset();
}  // namespace FrameSkip

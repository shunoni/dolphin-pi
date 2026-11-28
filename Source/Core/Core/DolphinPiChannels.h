// Copyright 2026 Dolphin Emulator Project
// SPDX-License-Identifier: GPL-2.0-or-later

// dolphin-pi: Wii Menu channels for disc games.
//
// "Add to Wii Menu" installs a small channel into the emulated NAND for a Wii disc image. The
// channel holds the disc's own banner (so it looks like the game in the Wii Menu) and a
// placeholder program that just waits. When the Wii Menu launches it, Dolphin Pi stops emulation
// and boots the disc image instead, as if the game had been started from the game list.
//
// These channels aren't signed by Nintendo. Their TMD and ticket carry an HMAC made with a
// random key kept in the user folder, outside the emulated NAND, and emulated ES accepts exactly
// those blobs (the only change to the license checks). Everything else is still verified
// normally, so no other unsigned title is accepted.
//
// Setting: [DolphinPi] WiiMenuChannels in Dolphin.ini (default True).

#pragma once

#include <optional>
#include <string>
#include <vector>

#include "Common/CommonTypes.h"

namespace IOS::ES
{
class SignedBlobReader;
}

namespace DolphinPiChannels
{
bool IsEnabled();

// License check exception: true only for a TMD or ticket made by this install.
bool IsTrustedBlob(const IOS::ES::SignedBlobReader& blob);

// The disc image a Dolphin Pi channel boots, if title_id is one.
std::optional<std::string> GetGamePathForChannel(u64 title_id);

// The installed channel for a disc image, if any.
std::optional<u64> GetChannelForGame(const std::string& game_path);

enum class AddResult
{
  Success,
  NotAWiiDisc,
  NoBanner,
  NoSystemMenu,
  WriteFailed,
};

// Only call while emulation is stopped (the NAND must not be in use).
AddResult AddToWiiMenu(const std::string& game_path);
bool RemoveFromWiiMenu(const std::string& game_path);
}  // namespace DolphinPiChannels

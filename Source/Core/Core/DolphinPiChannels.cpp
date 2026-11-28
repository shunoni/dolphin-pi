// Copyright 2026 Dolphin Emulator Project
// SPDX-License-Identifier: GPL-2.0-or-later

#include "Core/DolphinPiChannels.h"

#include <array>
#include <cstddef>
#include <cstring>
#include <mutex>
#include <span>

#include <fmt/format.h>

#include "Common/CommonPaths.h"
#include "Common/Crypto/HMAC.h"
#include "Common/Crypto/SHA1.h"
#include "Common/FileUtil.h"
#include "Common/IniFile.h"
#include "Common/Logging/Log.h"
#include "Common/NandPaths.h"
#include "Common/Random.h"
#include "Core/CommonTitles.h"
#include "Core/Config/MainSettings.h"
#include "Core/IOS/ES/ES.h"
#include "Core/IOS/ES/Formats.h"
#include "Core/IOS/FS/FileSystem.h"
#include "Core/IOS/IOS.h"
#include "Core/IOS/IOSC.h"
#include "Core/IOS/Uids.h"
#include "DiscIO/DiscExtractor.h"
#include "DiscIO/Enums.h"
#include "DiscIO/Filesystem.h"
#include "DiscIO/Volume.h"

namespace DolphinPiChannels
{
namespace
{
namespace FS = IOS::HLE::FS;

// Not a real Nintendo issuer. Blobs with this issuer are only accepted with a valid HMAC.
constexpr std::string_view ISSUER = "Root-CA00000001-DPCH00000001";
constexpr size_t KEY_SIZE = 32;
constexpr size_t SIGNED_DATA_OFFSET = offsetof(IOS::SignatureRSA2048, issuer);
constexpr const char* MAP_SECTION = "Channels";

std::mutex s_key_lock;
std::vector<u8> s_key;

std::string GetKeyPath()
{
  return File::GetUserPath(D_USER_IDX) + "WiiMenuChannels.key";
}

std::string GetMapPath()
{
  return File::GetUserPath(D_CONFIG_IDX) + "WiiMenuChannels.ini";
}

// The key never goes into the emulated NAND, so emulated software can't read it.
std::vector<u8> GetKey(bool create)
{
  std::lock_guard lk(s_key_lock);
  if (!s_key.empty())
    return s_key;

  std::string data;
  if (File::ReadFileToString(GetKeyPath(), data) && data.size() == KEY_SIZE)
  {
    s_key.assign(data.begin(), data.end());
    return s_key;
  }

  if (!create)
    return {};

  std::vector<u8> key(KEY_SIZE);
  Common::Random::Generate(key.data(), key.size());
  if (!File::WriteStringToFile(GetKeyPath(), std::string_view(
                                                 reinterpret_cast<const char*>(key.data()),
                                                 key.size())))
  {
    ERROR_LOG_FMT(CORE, "Wii Menu channels: couldn't write {}", GetKeyPath());
    return {};
  }
  s_key = std::move(key);
  return s_key;
}

std::optional<std::array<u8, 20>> ComputeMAC(const std::vector<u8>& blob, bool create_key)
{
  const std::vector<u8> key = GetKey(create_key);
  if (key.empty() || blob.size() <= SIGNED_DATA_OFFSET)
    return std::nullopt;

  std::array<u8, 20> mac{};
  const std::span<const u8> signed_data = std::span(blob).subspan(SIGNED_DATA_OFFSET);
  if (!Common::HMAC::HMACWithSHA1(key, signed_data, mac.data()))
    return std::nullopt;
  return mac;
}

void PutBE(std::vector<u8>& bytes, size_t offset, u64 value, size_t size)
{
  for (size_t i = 0; i < size; ++i)
    bytes[offset + i] = static_cast<u8>(value >> (8 * (size - 1 - i)));
}

void WriteSignatureHeader(std::vector<u8>& blob)
{
  PutBE(blob, offsetof(IOS::SignatureRSA2048, type),
        static_cast<u32>(IOS::SignatureType::RSA2048), 4);
  std::memcpy(&blob[offsetof(IOS::SignatureRSA2048, issuer)], ISSUER.data(), ISSUER.size());
}

bool Sign(std::vector<u8>& blob)
{
  const auto mac = ComputeMAC(blob, true);
  if (!mac)
    return false;
  std::memcpy(&blob[offsetof(IOS::SignatureRSA2048, sig)], mac->data(), mac->size());
  return true;
}

std::vector<u8> BuildTMD(u64 title_id, u64 ios_id, const std::vector<std::vector<u8>>& contents,
                         u16 boot_index)
{
  using IOS::ES::Content;
  using IOS::ES::TMDHeader;

  std::vector<u8> tmd(sizeof(TMDHeader) + contents.size() * sizeof(Content));
  WriteSignatureHeader(tmd);
  PutBE(tmd, offsetof(TMDHeader, ios_id), ios_id, 8);
  PutBE(tmd, offsetof(TMDHeader, title_id), title_id, 8);
  PutBE(tmd, offsetof(TMDHeader, title_flags), IOS::ES::TITLE_TYPE_DEFAULT, 4);
  PutBE(tmd, offsetof(TMDHeader, region), 3, 2);  // Region free
  PutBE(tmd, offsetof(TMDHeader, num_contents), contents.size(), 2);
  PutBE(tmd, offsetof(TMDHeader, boot_index), boot_index, 2);

  for (size_t i = 0; i < contents.size(); ++i)
  {
    const size_t base = sizeof(TMDHeader) + i * sizeof(Content);
    PutBE(tmd, base + offsetof(Content, id), i, 4);
    PutBE(tmd, base + offsetof(Content, index), i, 2);
    PutBE(tmd, base + offsetof(Content, type), 0x0001, 2);  // Normal content
    PutBE(tmd, base + offsetof(Content, size), contents[i].size(), 8);
    const auto sha1 = Common::SHA1::CalculateDigest(contents[i]);
    std::memcpy(&tmd[base + offsetof(Content, sha1)], sha1.data(), sha1.size());
  }
  return tmd;
}

std::vector<u8> BuildTicket(u64 title_id)
{
  using IOS::ES::Ticket;

  std::vector<u8> ticket(sizeof(Ticket));
  WriteSignatureHeader(ticket);
  PutBE(ticket, offsetof(Ticket, ticket_id), title_id, 8);
  PutBE(ticket, offsetof(Ticket, title_id), title_id, 8);
  PutBE(ticket, offsetof(Ticket, access_mask), 0xFFFF, 2);
  std::memset(&ticket[offsetof(Ticket, content_access_permissions)], 0xFF,
              sizeof(Ticket::content_access_permissions));
  return ticket;
}

// A DOL whose only code is "b ." (branch to itself). The Wii Menu launches it, and Dolphin Pi
// replaces it with the real game before it matters.
// NAND titles always start at 0x3400 with address translation off, whatever the DOL's entry
// point says, so the code has to be loaded at 0x80003400 (physical 0x3400).
std::vector<u8> BuildPlaceholderDOL()
{
  constexpr u32 ADDRESS = 0x80003400;
  constexpr u32 CODE_SIZE = 0x20;
  std::vector<u8> dol(0x100 + CODE_SIZE);
  PutBE(dol, 0x00, 0x100, 4);       // Text section 0 file offset
  PutBE(dol, 0x48, ADDRESS, 4);     // Text section 0 load address
  PutBE(dol, 0x90, CODE_SIZE, 4);   // Text section 0 size
  PutBE(dol, 0xE0, ADDRESS, 4);     // Entry point
  PutBE(dol, 0x100, 0x48000000, 4);  // b .
  return dol;
}

Common::IniFile LoadMap()
{
  Common::IniFile ini;
  ini.Load(GetMapPath());
  return ini;
}

std::string TitleKey(u64 title_id)
{
  return fmt::format("{:016x}", title_id);
}

u64 PickTitleID(const std::string& game_id, IOS::HLE::ESCore& es, Common::IniFile& map)
{
  constexpr std::string_view CHARS = "ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789";
  constexpr u32 COUNT = 36 * 36;
  const auto digest = Common::SHA1::CalculateDigest(game_id);
  const u32 start = (digest[0] << 8 | digest[1]) % COUNT;

  const auto* section = map.GetOrCreateSection(MAP_SECTION);
  for (u32 attempt = 0; attempt < COUNT; ++attempt)
  {
    const u32 n = (start + attempt) % COUNT;
    const u64 title_id = 0x0001000100000000ULL | (u64('D') << 24) | (u64('P') << 16) |
                         (u64(CHARS[n / 36]) << 8) | u64(CHARS[n % 36]);
    if (section->Exists(TitleKey(title_id)))
      continue;
    if (es.FindInstalledTMD(title_id).IsValid())
      continue;
    return title_id;
  }
  return 0;
}

bool WriteNANDFile(FS::FileSystem& fs, const std::string& path, const std::vector<u8>& data)
{
  constexpr FS::Modes modes{FS::Mode::ReadWrite, FS::Mode::ReadWrite, FS::Mode::None};
  fs.Delete(IOS::PID_KERNEL, IOS::PID_KERNEL, path);
  fs.CreateFullPath(IOS::PID_KERNEL, IOS::PID_KERNEL, path, 0, modes);
  const auto file = fs.CreateAndOpenFile(IOS::PID_KERNEL, IOS::PID_KERNEL, path, modes);
  return file && file->Write(data.data(), data.size());
}
}  // namespace

bool IsEnabled()
{
  return Config::Get(Config::MAIN_PI_WII_MENU_CHANNELS);
}

bool IsTrustedBlob(const IOS::ES::SignedBlobReader& blob)
{
  if (!IsEnabled())
    return false;
  if (blob.GetSignatureType() != IOS::SignatureType::RSA2048 || blob.GetIssuer() != ISSUER)
    return false;

  const auto mac = ComputeMAC(blob.GetBytes(), false);
  if (!mac)
    return false;
  const std::vector<u8> signature = blob.GetSignatureData();
  return signature.size() >= mac->size() &&
         std::memcmp(signature.data(), mac->data(), mac->size()) == 0;
}

std::optional<std::string> GetGamePathForChannel(u64 title_id)
{
  if (static_cast<u32>(title_id >> 32) != 0x00010001)
    return std::nullopt;
  std::string path;
  if (!LoadMap().GetOrCreateSection(MAP_SECTION)->Get(TitleKey(title_id), &path) || path.empty())
    return std::nullopt;
  return path;
}

std::optional<u64> GetChannelForGame(const std::string& game_path)
{
  const Common::IniFile map = LoadMap();
  const auto* section = map.GetSection(MAP_SECTION);
  if (!section)
    return std::nullopt;
  for (const auto& [key, value] : section->GetValues())
  {
    if (value == game_path)
      return std::stoull(key, nullptr, 16);
  }
  return std::nullopt;
}

AddResult AddToWiiMenu(const std::string& game_path)
{
  const std::unique_ptr<DiscIO::Volume> volume = DiscIO::CreateVolume(game_path);
  if (!volume || volume->GetVolumeType() != DiscIO::Platform::WiiDisc)
    return AddResult::NotAWiiDisc;

  // The disc's banner becomes the channel's banner content.
  const DiscIO::Partition partition = volume->GetGamePartition();
  const DiscIO::FileSystem* disc_fs = volume->GetFileSystem(partition);
  const std::unique_ptr<DiscIO::FileInfo> banner_info =
      disc_fs ? disc_fs->FindFileInfo("opening.bnr") : nullptr;
  if (!banner_info || banner_info->GetSize() == 0)
    return AddResult::NoBanner;
  std::vector<u8> banner(banner_info->GetSize());
  if (DiscIO::ReadFile(*volume, partition, banner_info.get(), banner.data(), banner.size()) !=
      banner.size())
  {
    return AddResult::NoBanner;
  }
  // A channel's banner content has a 0x40-byte build tag area before the disc layout (names at
  // 0x9C instead of 0x5C, as VolumeWAD and VolumeWii read them). Leave it zeroed.
  banner.insert(banner.begin(), 0x40, 0);

  IOS::HLE::Kernel ios;
  IOS::HLE::ESCore& es = ios.GetESCore();
  const IOS::ES::TMDReader system_menu = es.FindInstalledTMD(Titles::SYSTEM_MENU);
  if (!system_menu.IsValid())
    return AddResult::NoSystemMenu;

  // Use the game's IOS if it's installed, otherwise the Wii Menu's (which always is).
  u64 ios_id = 0;
  if (const IOS::ES::TMDReader& game_tmd = volume->GetTMD(partition); game_tmd.IsValid())
    ios_id = game_tmd.GetIOSId();
  if (ios_id == 0 || !es.FindInstalledTMD(ios_id).IsValid())
    ios_id = system_menu.GetIOSId();

  Common::IniFile map = LoadMap();
  u64 title_id = GetChannelForGame(game_path).value_or(0);
  if (title_id == 0)
    title_id = PickTitleID(volume->GetGameID(partition), es, map);
  if (title_id == 0)
    return AddResult::WriteFailed;

  const std::vector<std::vector<u8>> contents = {std::move(banner), BuildPlaceholderDOL()};
  std::vector<u8> tmd = BuildTMD(title_id, ios_id, contents, 1);
  std::vector<u8> ticket = BuildTicket(title_id);
  if (!Sign(tmd) || !Sign(ticket))
    return AddResult::WriteFailed;

  if (!es.CreateTitleDirectories(title_id, 0))
    return AddResult::WriteFailed;

  const auto fs = ios.GetFS();
  for (size_t i = 0; i < contents.size(); ++i)
  {
    const std::string path =
        fmt::format("{}/{:08x}.app", Common::GetTitleContentPath(title_id), i);
    if (!WriteNANDFile(*fs, path, contents[i]))
      return AddResult::WriteFailed;
  }
  if (!WriteNANDFile(*fs, Common::GetTMDFileName(title_id), tmd) ||
      !WriteNANDFile(*fs, Common::GetTicketFileName(title_id), ticket))
  {
    return AddResult::WriteFailed;
  }

  map.GetOrCreateSection(MAP_SECTION)->Set(TitleKey(title_id), game_path);
  if (!map.Save(GetMapPath()))
    return AddResult::WriteFailed;

  NOTICE_LOG_FMT(CORE, "Wii Menu channels: added {:016x} for {}", title_id, game_path);
  return AddResult::Success;
}

bool RemoveFromWiiMenu(const std::string& game_path)
{
  const std::optional<u64> title_id = GetChannelForGame(game_path);
  if (!title_id)
    return true;

  IOS::HLE::Kernel ios;
  const auto delete_result = ios.GetESCore().DeleteTitle(*title_id);
  ios.GetFS()->Delete(IOS::PID_KERNEL, IOS::PID_KERNEL,
                      Common::GetTicketFileName(*title_id));

  Common::IniFile map = LoadMap();
  map.GetOrCreateSection(MAP_SECTION)->Delete(TitleKey(*title_id));
  const bool saved = map.Save(GetMapPath());

  NOTICE_LOG_FMT(CORE, "Wii Menu channels: removed {:016x}", *title_id);
  return saved && (delete_result == IOS::HLE::IPC_SUCCESS ||
                   !ios.GetESCore().FindInstalledTMD(*title_id).IsValid());
}
}  // namespace DolphinPiChannels

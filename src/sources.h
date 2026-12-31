// Finds the full single files that installed mods ship, also those the mod manager hides because another mod wins.
// No game or Windows code: the caller passes the folders in.
#pragma once
#include <filesystem>
#include "merge.h"

namespace adl {
namespace fs = std::filesystem;

std::optional<std::string> readWhole(const fs::path& p);  // empty if missing, unreadable or over 256 MB
std::string utf8(const fs::path& p);
fs::path fromUtf8(const std::string& s);

struct ModFolders { std::vector<std::pair<std::string, fs::path>> mods; std::string problem; };  // highest priority first

// Mod Organizer 2: the enabled mods of the profile that ModOrganizer.ini in this folder names.
ModFolders mo2Mods(const fs::path& instance);
// Vortex: the mods with at least one deployed file, from vortex.deployment.json in Data. Their order is not in that file.
ModFolders vortexMods(const fs::path& data);

// One file from a Skyrim SE archive (version 105). Path in lower case with backslashes. Throws if the archive is damaged.
std::optional<std::string> readArchived(const fs::path& bsa, const std::string& path);
std::string lz4Frame(const std::string& in, size_t size);

// Copies from mod folders first, then from archives. Texts equal to an earlier copy are left out.
Copies findCopies(const ModFolders& mods, const std::vector<fs::path>& archives, const Log& log);
}  // namespace adl

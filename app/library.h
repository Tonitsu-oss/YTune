// SPDX-License-Identifier: GPL-3.0-or-later
// The saved albums and artists of the signed-in account, and the songs inside one of them.
#pragma once
#include <string>
#include <vector>
#include "account.h"
#include "library_parse.h"

std::vector<AccountPlaylist> library_items(const std::string &kind, std::string &error); // kind: "albums" or "artists"
bool library_open(const std::string &id, std::string &name, std::vector<Track> &tracks, std::string &error);

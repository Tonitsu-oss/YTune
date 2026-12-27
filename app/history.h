// SPDX-License-Identifier: GPL-3.0-or-later
// Plays in the account's YouTube history. Off until turned on from the page; signing out turns it off.
#pragma once
#include "library_parse.h"

bool history_on();
void history_set(bool on);
void history_add(const std::string &id, int seconds); // one play; slow, it asks YouTube

// 30 seconds of music count as a play, or half of a shorter song
inline bool history_counts(double heard_s, double length_s) { return heard_s >= (length_s > 0 ? std::min(30.0, length_s / 2) : 30.0); }
// "signatureTimestamp:20810" in YouTube's player script
inline std::string signature_time(const std::string &js)
{
    for (const std::string key : {"signatureTimestamp:", "sts:"})
        for (size_t p = js.find(key); p != std::string::npos; p = js.find(key, p + 1)) {
            const std::string n = js.substr(p + key.size(), 5);
            if (n.size() == 5 && n.find_first_not_of("0123456789") == std::string::npos) return n;
        }
    return {};
}
// Where a play ("videostatsPlaybackUrl") or the time listened ("videostatsWatchtimeUrl") is reported. The account's token
// goes along, so only to YouTube's own address.
inline std::string play_url(yyjson_val *answer, const char *kind, const std::string &nonce, int seconds)
{
    std::string url = str(at(answer, {"playbackTracking", kind, "baseUrl"}));
    if (url.rfind("https://s.youtube.com/api/stats/", 0) && url.rfind("https://www.youtube.com/api/stats/", 0)) return {};
    for (size_t p; (p = url.find("&el=")) != std::string::npos;) url.erase(p, url.find('&', p + 1) - p); // ours is below
    const std::string t = std::to_string(seconds);
    url += "&ver=2&el=detailpage&cmt=" + t + "&cpn=" + nonce;
    return strcmp(kind, "videostatsWatchtimeUrl") ? url : url + "&st=0&et=" + t;
}

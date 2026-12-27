// SPDX-License-Identifier: GPL-3.0-or-later
// The songs are fetched without the account, so YouTube does not know who played them. This asks for the song once more
// and calls, with the account, the address YouTube gives its own players to report a play.
#include "history.h"
#include "account.h"
#include "yt/http.hpp"
#include "yt/log.hpp"
#include <cstdio>
#include <cstdlib>
#include <mutex>
#include <unistd.h>

static const char *const ON = "/data/ytm/history-on"; // there = on
static const char *const TV = "Mozilla/5.0 (ChromiumStylePlatform) Cobalt/25.lts.30.1034943-gold (unlike Gecko), Unknown_TV_Unknown_0/Unknown (Unknown, Unknown)";

bool history_on() { return access(ON, F_OK) == 0; }
void history_set(bool on)
{
    if (!on) unlink(ON);
    else if (FILE *f = fopen(ON, "w")) fclose(f);
}

// Without this number YouTube answers "The page needs to be reloaded".
static std::string player_time()
{
    const std::string api = yt::http::get("https://www.youtube.com/iframe_api", {}, 15).body, key = "player\\/";
    const size_t p = api.find(key);
    if (p == std::string::npos) return {};
    const std::string version = api.substr(p + key.size(), 8);
    if (version.size() != 8 || version.find_first_not_of("0123456789abcdef") != std::string::npos) return {};
    return signature_time(yt::http::get("https://www.youtube.com/s/player/" + version + "/player_ias.vflset/en_US/base.js", {}, 30).body);
}

// YouTube's TV app has a music side with its own name; only plays from there go to YouTube Music's history too.
static const char *const MUSIC = "\"clientVersion\":\"7.20261220.19.00.MUSIC\",\"theme\":\"MUSIC\",\"tvAppInfo\":{\"livingRoomAppMode\":\"LIVING_ROOM_APP_MODE_MUSIC\"}";
static const char *const VIDEO = "\"clientVersion\":\"7.20260707.07.00\"";

struct Report { std::string play, time; };
// The addresses for this play, asked with the account: YouTube only counts those. Empty when this player is refused.
static Report ask(const char *app, const std::string &token, const std::string &id, const std::string &when, int seconds)
{
    // 001 after the number: the TV player's own, without it signed-in requests get "The page needs to be reloaded"
    const auto r = yt::http::post_json("https://www.youtube.com/youtubei/v1/player?prettyPrint=false",
        {{"Content-Type", "application/json"}, {"User-Agent", TV}, {"Authorization", "Bearer " + token}},
        std::string("{\"context\":{\"client\":{\"clientName\":\"TVHTML5\",") + app + ",\"hl\":\"en\"}},\"contentCheckOk\":true,\"racyCheckOk\":true,"
        "\"playbackContext\":{\"contentPlaybackContext\":{\"html5Preference\":\"HTML5_PREF_WANTS\",\"signatureTimestamp\":" + when + "001}},\"videoId\":\"" + id + "\"}", 15);
    yyjson_doc *d = r.http_ok() ? yyjson_read(r.body.data(), r.body.size(), 0) : nullptr;
    std::string nonce;
    while (nonce.size() < 16) nonce += "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789-_"[arc4random_uniform(64)];
    yyjson_val *root = d ? yyjson_doc_get_root(d) : nullptr;
    Report out{play_url(root, "videostatsPlaybackUrl", nonce, seconds), play_url(root, "videostatsWatchtimeUrl", nonce, seconds)};
    if (app == MUSIC) // YouTube's own player says so as well
        for (std::string *url : {&out.play, &out.time})
            if (!url->empty()) *url += "&c=TVHTML5&cver=7.20261220.19.00.MUSIC&ctheme=MUSIC";
    yt::log::line("history %s: %s %s, http %ld %s %s", id.c_str(), app == MUSIC ? "music" : "video", out.play.empty() ? "refused" : "ok", (long)r.status,
                  str(at(root, {"playabilityStatus", "status"})).c_str(), str(at(root, {"playabilityStatus", "reason"})).c_str());
    if (d) yyjson_doc_free(d);
    return out;
}

void history_add(const std::string &id, int seconds)
{
    static std::mutex one;
    static std::string when; // the player script is large: read once
    std::lock_guard<std::mutex> g(one);
    const std::string token = account_token();
    if (token.empty() || id.size() != 11 || !history_on()) return;
    if (when.empty()) when = player_time();
    if (when.empty()) { yt::log::line("history: no player number"); return; }
    Report to = ask(MUSIC, token, id, when, seconds);
    if (to.play.empty()) to = ask(VIDEO, token, id, when, seconds);
    if (to.play.empty()) { when.clear(); return; } // perhaps too old: read again for the next song
    for (const std::string &url : {to.play, to.time}) {
        if (url.empty()) continue;
        const auto sent = yt::http::get(url, {{"User-Agent", TV}, {"Authorization", "Bearer " + token}}, 15);
        yt::log::line("history %s: reported, http %ld", id.c_str(), (long)sent.status);
    }
}

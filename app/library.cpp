// SPDX-License-Identifier: GPL-3.0-or-later
// Read with the TV client, as account.cpp does: trees of tileRenderer objects, walked without a fixed path.
#include "library.h"
#include "yt/http.hpp"
#include "yt/log.hpp"
#include "third_party/yyjson/yyjson.h"
#include <cctype>
#include <cstdio>
#include <cstring>
#include <set>

namespace {
// shortcut: the last answer of each kind stays on the console, to fix the reader if YouTube's layout differs.
void keep(const std::string &what, const std::string &body)
{
    const std::string path = "/data/ytm/lib-" + what + ".json";
    if (FILE *f = fopen(path.c_str(), "w")) { fwrite(body.data(), 1, body.size(), f); fclose(f); }
}
// one browse request; null with error set when it fails
yyjson_doc *browse(const std::string &field, const std::string &value, const std::string &what, std::string &error)
{
    const std::string token = account_token();
    if (token.empty()) { error = "Sign in to your YouTube account"; return nullptr; }
    std::string safe; // an id or a continuation token: nothing that could end the JSON string
    for (char c : value) if (c != '"' && c != '\\' && (unsigned char)c >= 32) safe += c;
    const std::string body = "{\"context\":{\"client\":{\"clientName\":\"TVHTML5\",\"clientVersion\":\"7.20260707.07.00\",\"hl\":\"en\",\"gl\":\"PT\","
                             "\"deviceMake\":\"Sony\",\"deviceModel\":\"PS5\"}},\"" + field + "\":\"" + safe + "\"}";
    // the key is YouTube's own public one, the same in every browser
    auto r = yt::http::post_json("https://www.youtube.com/youtubei/v1/browse?key=AIzaSyAO_FJ2SlqU8Q4STEHLGCilw_Y9_11qcW8&prettyPrint=false",
        {{"Content-Type", "application/json"},
         {"User-Agent", "Mozilla/5.0 (ChromiumStylePlatform) Cobalt/25.lts.30.1034943-gold (unlike Gecko), Unknown_TV_Unknown_0/Unknown (Unknown, Unknown)"},
         {"Authorization", "Bearer " + token}}, body, 15);
    keep(what, r.body);
    yt::log::line("library %s: http %ld, %zu bytes", what.c_str(), (long)r.status, r.body.size());
    yyjson_doc *d = r.http_ok() ? yyjson_read(r.body.data(), r.body.size(), 0) : nullptr;
    if (!d) error = "YouTube answered " + std::to_string(r.status);
    return d;
}
yyjson_doc *music(const char *what, const std::string &tail, std::string &body)
{
    auto r = yt::http::post_json(std::string("https://music.youtube.com/youtubei/v1/") + what + "?prettyPrint=false",
        {{"Content-Type", "application/json"}, {"User-Agent", "Mozilla/5.0"}, {"Origin", "https://music.youtube.com"}},
        "{\"context\":{\"client\":{\"clientName\":\"WEB_REMIX\",\"clientVersion\":\"1.20260114.01.00\",\"hl\":\"en\",\"gl\":\"PT\"}}," + tail + "}", 15);
    yt::log::line("artist %s: http %ld, %zu bytes", what, (long)r.status, r.body.size());
    body = r.body;
    return r.http_ok() ? yyjson_read(r.body.data(), r.body.size(), 0) : nullptr;
}
// An artist's page, to be freed. The mix is all we are given, and it has other singers too: the artist is the one whose
// page offers this same mix. Null when none does; songs then has what the mix plays.
yyjson_doc *artist_page(const std::string &mix, std::string &name, std::vector<LibraryItem> &songs)
{
    for (unsigned char c : mix) if (!isalnum(c) && c != '-' && c != '_') return nullptr;
    std::string body;
    yyjson_doc *d = music("next", "\"playlistId\":\"" + mix + "\",\"params\":\"wAEB\"", body);
    if (!d) return nullptr;
    const std::vector<std::string> channels = mix_parse(yyjson_doc_get_root(d), songs);
    yyjson_doc_free(d);
    for (size_t i = 0; i < channels.size() && i < 3; i++) {
        if (!(d = music("browse", "\"browseId\":\"" + channels[i] + "\"", body))) continue;
        if (body.find(mix) != std::string::npos) {
            std::vector<yyjson_val *> heads;
            collect(yyjson_doc_get_root(d), "musicImmersiveHeaderRenderer", heads);
            if (!heads.empty()) name = text(yyjson_obj_get(heads[0], "title"));
            return d;
        }
        yyjson_doc_free(d);
    }
    return nullptr;
}
// The list with an artist's own songs; empty when there is none, with the songs of the mix in tracks.
std::string artist_songs(const std::string &mix, std::string &name, std::vector<Track> &tracks)
{
    std::vector<LibraryItem> songs;
    std::string list;
    if (yyjson_doc *d = artist_page(mix, name, songs)) { list = top_songs(yyjson_doc_get_root(d)); yyjson_doc_free(d); }
    if (list.empty()) for (const auto &s : songs) tracks.push_back({s.id, s.title, s.subtitle});
    return list;
}
} // namespace

std::vector<AccountPlaylist> library_items(const std::string &kind, std::string &error)
{
    std::vector<LibraryItem> found;
    std::set<std::string> seen;
    const bool albums = kind == "albums";
    std::string field = "browseId", value = albums ? "FEmusic_liked_albums" : "FEmusic_library_corpus_artists";
    for (int page = 0; page < 20 && !value.empty(); page++) {
        yyjson_doc *d = browse(field, value, kind, error);
        if (!d) break;
        library_parse(yyjson_doc_get_root(d), albums, found, seen);
        field = "continuation";
        value = continuation(yyjson_doc_get_root(d));
        yyjson_doc_free(d);
    }
    std::vector<AccountPlaylist> out;
    for (const auto &i : found) out.push_back({i.id, i.title, i.subtitle, i.thumb});
    if (!out.empty()) error.clear();
    else if (error.empty()) error = albums ? "No saved albums" : "Artists you subscribe to on YouTube Music show up here";
    return out;
}

bool library_open(const std::string &wanted, std::string &name, std::vector<Track> &tracks, std::string &error)
{
    const std::string id = artist_mix(wanted) ? artist_songs(wanted, name, tracks) : wanted;
    std::set<std::string> seen;
    std::string field = "browseId", value = (album_id(id) ? "VL" : "") + id;
    for (int page = 0; page < 20 && !value.empty() && tracks.size() < 1500; page++) {
        yyjson_doc *d = browse(field, value, "open", error);
        if (!d) break;
        yyjson_val *root = yyjson_doc_get_root(d);
        std::vector<LibraryItem> found;
        songs_parse(root, album_id(id), name, found, seen);
        for (const auto &f : found) tracks.push_back({f.id, f.title, f.subtitle});
        field = "continuation";
        value = continuation(root);
        yyjson_doc_free(d);
    }
    if (tracks.empty()) error = "No songs found here";
    return !tracks.empty();
}

std::vector<ArtistSection> artist_releases(const std::string &mix, std::string &name)
{
    std::vector<ArtistSection> out;
    std::vector<LibraryItem> songs;
    yyjson_doc *d = artist_page(mix, name, songs);
    if (!d) return out;
    std::vector<yyjson_val *> shelves;
    collect(yyjson_doc_get_root(d), "musicCarouselShelfRenderer", shelves);
    for (auto *shelf : shelves) {
        std::vector<LibraryItem> items = releases_parse(shelf);
        if (items.empty()) continue; // videos, playlists, similar artists
        yyjson_val *head = at(shelf, {"header", "musicCarouselShelfBasicHeaderRenderer"});
        // the page shows ten at most; its "More" button leads to the rest
        yyjson_val *more = at(head, {"moreContentButton", "buttonRenderer", "navigationEndpoint", "browseEndpoint"});
        const std::string id = str(yyjson_obj_get(more, "browseId")), params = str(yyjson_obj_get(more, "params"));
        if (!id.empty() && (id + params).find_first_of("\"\\") == std::string::npos) {
            std::string body;
            if (yyjson_doc *all = music("browse", "\"browseId\":\"" + id + "\",\"params\":\"" + params + "\"", body)) {
                std::vector<LibraryItem> full = releases_parse(yyjson_doc_get_root(all));
                if (full.size() > items.size()) items = full;
                yyjson_doc_free(all);
            }
        }
        out.push_back({text(yyjson_obj_get(head, "title")), items});
    }
    yyjson_doc_free(d);
    return out;
}

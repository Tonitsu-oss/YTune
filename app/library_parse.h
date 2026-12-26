// SPDX-License-Identifier: GPL-3.0-or-later
// Reads the TV client's answers. Only yyjson, so the tests run it on a PC.
#pragma once
#include "third_party/yyjson/yyjson.h"
#include <cstring>
#include <set>
#include <string>
#include <vector>

struct LibraryItem { std::string id, title, subtitle, thumb; };
inline bool library_id(const std::string &id) { return id.rfind("MPRE", 0) == 0 || id.rfind("MPLA", 0) == 0 || id.rfind("UC", 0) == 0; }

inline bool album_id(const std::string &id) { return id.rfind("OLAK", 0) == 0; } // an album seen as a playlist

inline yyjson_val *at(yyjson_val *v, std::initializer_list<const char *> keys)
{
    for (const char *k : keys) v = yyjson_obj_get(v, k);
    return v;
}
inline std::string str(yyjson_val *v) { const char *s = yyjson_get_str(v); return s ? s : ""; }
inline std::string text(yyjson_val *v)
{
    std::string o = str(yyjson_obj_get(v, "simpleText"));
    size_t i, n;
    yyjson_val *r;
    if (o.empty()) yyjson_arr_foreach(yyjson_obj_get(v, "runs"), i, n, r) o += str(yyjson_obj_get(r, "text"));
    return o;
}
inline void collect(yyjson_val *v, const char *name, std::vector<yyjson_val *> &out)
{
    size_t i, n;
    yyjson_val *k, *x;
    if (yyjson_is_obj(v)) yyjson_obj_foreach(v, i, n, k, x) { if (!strcmp(yyjson_get_str(k), name)) out.push_back(x); collect(x, name, out); }
    else if (yyjson_is_arr(v)) yyjson_arr_foreach(v, i, n, x) collect(x, name, out);
}
inline std::string lines(yyjson_val *all)
{
    std::string o;
    size_t i, n, j, m;
    yyjson_val *line, *item;
    yyjson_arr_foreach(all, i, n, line)
        yyjson_arr_foreach(at(line, {"lineRenderer", "items"}), j, m, item) {
            const std::string s = text(at(item, {"lineItemRenderer", "text"}));
            if (!s.empty()) o += (o.empty() ? "" : " · ") + s;
        }
    return o;
}
inline std::string subtitle(yyjson_val *tile) { return lines(at(tile, {"metadata", "tileMetadataRenderer", "lines"})); }
// The songs of one page. An album's tiles keep the title in the header, and the singer is only in the album's own byline.
inline void songs_parse(yyjson_val *root, bool album, std::string &name, std::vector<LibraryItem> &out, std::set<std::string> &seen)
{
    std::vector<yyjson_val *> heads, tiles;
    collect(root, "entityMetadataRenderer", heads);
    if (name.empty() && !heads.empty()) name = text(yyjson_obj_get(heads[0], "title"));
    const std::string by = album && !heads.empty() ? lines(yyjson_obj_get(heads[0], "bylines")) : "";
    collect(root, "tileRenderer", tiles);
    for (auto *t : tiles) {
        LibraryItem s;
        s.id = str(at(t, {"onSelectCommand", "watchEndpoint", "videoId"}));
        if (s.id.size() != 11 || !seen.insert(s.id).second) continue;
        s.title = text(at(t, {"metadata", "tileMetadataRenderer", "title"}));
        if (s.title.empty()) s.title = text(at(t, {"header", "trackTileHeaderRenderer", "title"}));
        if (s.title.empty()) s.title = s.id;
        std::string sub = subtitle(t);
        if (sub.empty()) sub = by;
        s.subtitle = sub.substr(0, sub.find(" · "));
        out.push_back(s);
    }
}
// the token that asks for the next page; empty on the last one
inline std::string continuation(yyjson_val *root)
{
    for (const char *key : {"nextContinuationData", "continuationCommand"}) {
        std::vector<yyjson_val *> found;
        collect(root, key, found);
        for (auto *x : found) {
            std::string t = str(yyjson_obj_get(x, "continuation"));
            if (t.empty()) t = str(yyjson_obj_get(x, "token"));
            if (!t.empty()) return t;
        }
    }
    return {};
}
inline void library_parse(yyjson_val *root, bool albums, std::vector<LibraryItem> &out, std::set<std::string> &seen)
{
    std::vector<yyjson_val *> tiles;
    collect(root, "tileRenderer", tiles);
    for (auto *t : tiles) {
        LibraryItem p;
        p.id = str(at(t, {"onSelectCommand", "browseEndpoint", "browseId"}));
        p.title = text(at(t, {"metadata", "tileMetadataRenderer", "title"}));
        // a saved album is its playlist, "VLOLAK5uy_..."; an artist is a channel
        if (p.id.rfind("VL", 0) == 0) p.id.erase(0, 2);
        if (!(albums ? album_id(p.id) : library_id(p.id)) || p.title.empty() || !seen.insert(p.id).second) continue;
        p.subtitle = subtitle(t);
        yyjson_val *thumbs = at(t, {"header", "tileHeaderRenderer", "thumbnail", "thumbnails"});
        p.thumb = str(yyjson_obj_get(yyjson_arr_get_last(thumbs), "url"));
        if (p.thumb.rfind("//", 0) == 0) p.thumb = "https:" + p.thumb;
        out.push_back(p);
    }
}

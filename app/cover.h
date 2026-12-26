// Square album art from YouTube Music. A video's own thumbnail has bars; the song's art does not.
#pragma once
#include <cctype>
#include <chrono>
#include <deque>
#include <map>
#include <mutex>
#include <set>
#include <string>
#include <thread>

namespace cover {

// POST JSON and return the body; empty when the request failed. Set once, before any other call.
using Post = std::string (*)(const std::string &url, const std::string &body);
inline Post post = nullptr;

struct Want { std::string id, title, artist; };

inline std::mutex lock;
inline std::map<std::string, std::string> found;
inline std::set<std::string> asked;
inline std::map<std::string, int> failed;
inline std::deque<Want> waiting;
inline bool working = false;

// 16:9 frame: the only plain thumbnail without black bars.
inline std::string fallback(const std::string &id) { return "https://i.ytimg.com/vi/" + id + "/mqdefault.jpg"; }

inline std::string get(const std::string &id)
{
    std::lock_guard<std::mutex> g(lock);
    auto hit = found.find(id);
    return hit == found.end() ? fallback(id) : hit->second;
}

inline std::string escape(const std::string &s)
{
    std::string o;
    for (unsigned char c : s) {
        if (c == '"' || c == '\\') { o += '\\'; o += (char)c; }
        else if (c >= 32) o += (char)c;
    }
    return o;
}

inline std::string lower(std::string s)
{
    for (char &c : s) c = (char)std::tolower((unsigned char)c);
    return s;
}

// The first square image in a piece of an answer, asked for at 800x800.
inline std::string square(const std::string &part)
{
    size_t at = std::string::npos;
    for (const char *host : {"https://lh3.googleusercontent.com/", "https://yt3.googleusercontent.com/"}) {
        const size_t p = part.find(host);
        if (p < at) at = p;
    }
    if (at == std::string::npos) return "";
    const std::string url = part.substr(at, part.find('"', at) - at);
    const size_t size = url.rfind("=w");
    return size == std::string::npos ? "" : url.substr(0, size) + "=w800-h800-l90-rj";
}

inline std::string ask(const char *what, const std::string &fields)
{
    return post(std::string("https://music.youtube.com/youtubei/v1/") + what + "?prettyPrint=false",
                "{\"context\":{\"client\":{\"clientName\":\"WEB_REMIX\",\"clientVersion\":\"1.20250101.01.00\",\"hl\":\"en\"}}," + fields + "}");
}

// Blocks on the network. A failed request is not remembered, so it is tried again later.
inline std::string resolve(const Want &w)
{
    {
        std::lock_guard<std::mutex> g(lock);
        auto hit = found.find(w.id);
        if (hit != found.end()) return hit->second;
    }
    if (!post) return fallback(w.id);

    // 1. The id itself: when it is a song, the first entry of its "up next" panel carries the art.
    const std::string next = ask("next", "\"videoId\":\"" + escape(w.id) + "\",\"isAudioOnly\":true");
    if (next.empty()) return fallback(w.id);
    std::string art;
    const std::string panel = "\"playlistPanelVideoRenderer\"";
    const size_t first = next.find(panel);
    if (first != std::string::npos) {
        const size_t end = next.find(panel, first + panel.size());
        art = square(next.substr(first, end == std::string::npos ? std::string::npos : end - first));
    }

    // 2. A music video: look for the same song, and take it only if title and artist agree.
    if (art.empty() && !w.title.empty()) {
        const std::string hits = ask("search", "\"query\":\"" + escape(w.title + " " + w.artist) +
                                     "\",\"params\":\"EgWKAQIIAWoKEAkQBRAKEAMQBA%3D%3D\"");
        if (hits.empty()) return fallback(w.id);
        const std::string row = "\"musicResponsiveListItemRenderer\"", title = lower(escape(w.title)), artist = lower(escape(w.artist));
        size_t at = hits.find(row);
        for (int n = 0; n < 5 && at != std::string::npos && art.empty(); n++) {
            const size_t end = hits.find(row, at + row.size());
            const std::string part = hits.substr(at, end == std::string::npos ? std::string::npos : end - at);
            at = end;
            size_t t = part.find("\"flexColumns\"");
            if (t == std::string::npos || (t = part.find("\"text\":\"", t)) == std::string::npos) continue;
            t += 8;
            const std::string name = lower(part.substr(t, part.find('"', t) - t));
            if (name.empty() || (name.find(title) == std::string::npos && title.find(name) == std::string::npos)) continue;
            if (!artist.empty() && lower(part).find(artist) == std::string::npos) continue;
            art = square(part);
        }
    }

    if (art.empty()) art = fallback(w.id);
    std::lock_guard<std::mutex> g(lock);
    found[w.id] = art;
    return art;
}

inline void work()
{
    for (;;) {
        Want w;
        {
            std::lock_guard<std::mutex> g(lock);
            if (waiting.empty()) { working = false; return; }
            w = waiting.front();
            waiting.pop_front();
        }
        resolve(w);
        {
            std::lock_guard<std::mutex> g(lock);
            if (!found.count(w.id) && ++failed[w.id] < 3) asked.erase(w.id); // three tries, never a loop
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(150));
    }
}

// Queue a song for the background thread; never blocks on the network.
inline void want(const std::string &id, const std::string &title, const std::string &artist)
{
    std::lock_guard<std::mutex> g(lock);
    if (id.empty() || found.count(id) || !asked.insert(id).second) return;
    waiting.push_back({id, title, artist});
    if (!working) { working = true; std::thread(work).detach(); }
}

} // namespace cover

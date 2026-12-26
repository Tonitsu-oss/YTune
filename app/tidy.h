// YouTube names songs "Singer - Song (Official Video)" and artists "Singer - Topic". Shows the two apart.
#include <algorithm>
#include <cctype>
#include <string>

struct Named { std::string title, artist; };

static std::string low_(std::string s)
{
    for (char &c : s) c = (char)std::tolower((unsigned char)c);
    return s;
}

static std::string trim_(const std::string &s)
{
    const size_t a = s.find_first_not_of(" \t"), b = s.find_last_not_of(" \t");
    return a == std::string::npos ? "" : s.substr(a, b - a + 1);
}

static bool any_(const std::string &s, const char *const *words)
{
    const std::string l = low_(s);
    for (; *words; words++)
        if (l.find(*words) != std::string::npos) return true;
    return false;
}

static Named tidy(const std::string &title, const std::string &artist)
{
    static const char *const video[] = {"official", "oficial", "video", "vídeo", "audio", "áudio", "lyric", "letra", "visualizer", "clipe", "videoclip", nullptr};
    static const char *const version[] = {"remaster", "version", "versão", "live", "ao vivo", "remix", "edit", "mix", "acoustic", "acústico", "instrumental", nullptr};
    std::string t = title, a = trim_(artist);
    for (const char *tail : {" - Topic", "VEVO"}) {
        const size_t n = std::string(tail).size();
        if (a.size() > n && a.compare(a.size() - n, n, tail) == 0) a = trim_(a.substr(0, a.size() - n));
    }
    if (a == "Release" || a == "MSN" || a == "YTune") a.clear();

    for (size_t open = t.find_first_of("(["); open != std::string::npos;) {
        const size_t close = t.find(t[open] == '(' ? ')' : ']', open);
        if (close == std::string::npos) break;
        if (any_(t.substr(open, close - open), video)) t.erase(open, close - open + 1);
        else open++;
        open = t.find_first_of("([", open);
    }

    const size_t dash = t.find(" - ");
    if (dash != std::string::npos) {
        const std::string left = trim_(t.substr(0, dash)), right = trim_(t.substr(dash + 3));
        const std::string l = low_(left), r = low_(right), who = low_(a);
        const bool left_is_artist = !who.empty() && (l.find(who) != std::string::npos || who.find(l) != std::string::npos);
        const bool right_is_artist = !who.empty() && !left_is_artist && r.find(who) != std::string::npos;
        if (right_is_artist) { t = left; }
        else if (!left.empty() && !right.empty() && (left_is_artist || !any_(right, version))) { t = right; a = left; }
    }
    t = trim_(t);
    for (size_t p; (p = t.find("  ")) != std::string::npos;) t.erase(p, 1);
    return {t.empty() ? title : t, a};
}

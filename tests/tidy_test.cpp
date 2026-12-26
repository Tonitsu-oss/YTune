#include <cstdio>
#include "tidy.h"

int main()
{
    const char *const cases[][4] = {
        {"REI TUÊ", "Matuê - Topic", "REI TUÊ", "Matuê"},
        {"JULINHO KSD - Conclusão (Official Video)", "JULINHO KSD", "Conclusão", "JULINHO KSD"},
        {"Matuê - AUTOBAHN [Áudio Oficial]", "30PRAUM", "AUTOBAHN", "Matuê"},
        {"Bohemian Rhapsody - Remastered 2011", "Queen - Topic", "Bohemian Rhapsody - Remastered 2011", "Queen"},
        {"Lealdade - Djonga", "Djonga", "Lealdade", "Djonga"},
        {"Ciumenta (feat. WIU)", "Release - Topic", "Ciumenta (feat. WIU)", ""},
        {"O Meu Drip Brilha", "MSN", "O Meu Drip Brilha", ""},
    };
    int bad = 0;
    for (const auto &c : cases) {
        const Named n = tidy(c[0], c[1]);
        const bool ok = n.title == c[2] && n.artist == c[3];
        bad += !ok;
        std::printf("%s %s | %s  ->  %s | %s\n", ok ? "ok  " : "FAIL", c[0], c[1], n.title.c_str(), n.artist.c_str());
    }
    return bad;
}

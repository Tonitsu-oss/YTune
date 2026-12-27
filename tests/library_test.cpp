#include "history.h"
#include <cassert>
#include <cstdio>
int main()
{
    const char json[] = R"({"a":[{"tileRenderer":{"onSelectCommand":{"browseEndpoint":{"browseId":"VLOLAK5uy_x"}},
        "metadata":{"tileMetadataRenderer":{"title":{"runs":[{"text":"Album"}]}}},
        "header":{"tileHeaderRenderer":{"thumbnail":{"thumbnails":[{"url":"//small"},{"url":"//big"}]}}}}},
      {"tileRenderer":{"onSelectCommand":{"browseEndpoint":{"browseId":"VLPLmine"}},"metadata":{"tileMetadataRenderer":{"title":{"simpleText":"Playlist"}}}}}],
      "c":{"nextContinuationData":{"continuation":"next%3D"}}})";
    yyjson_doc *d = yyjson_read(json, sizeof json - 1, 0);
    assert(d);
    std::vector<LibraryItem> out;
    std::set<std::string> seen;
    library_parse(yyjson_doc_get_root(d), true, out, seen);
    assert(out.size() == 1 && out[0].id == "OLAK5uy_x" && out[0].title == "Album" && out[0].thumb == "https://big");
    assert(continuation(yyjson_doc_get_root(d)) == "next%3D");
    const char album[] = R"({"h":{"entityMetadataRenderer":{"title":{"simpleText":"Album"},"bylines":[{"lineRenderer":{"items":[
        {"lineItemRenderer":{"text":{"simpleText":"Singer"}}},{"lineItemRenderer":{"text":{"simpleText":"2 songs"}}}]}}]}},
      "t":[{"tileRenderer":{"header":{"trackTileHeaderRenderer":{"title":{"simpleText":"First"}}},"onSelectCommand":{"watchEndpoint":{"videoId":"aaaaaaaaaaa"}}}},
        {"tileRenderer":{"onSelectCommand":{"watchEndpoint":{"videoId":"bbbbbbbbbbb"}},"metadata":{"tileMetadataRenderer":{"title":{"simpleText":"Second"},
          "lines":[{"lineRenderer":{"items":[{"lineItemRenderer":{"text":{"simpleText":"Guest"}}}]}}]}}}}]})";
    yyjson_doc *a = yyjson_read(album, sizeof album - 1, 0);
    assert(a);
    std::string name;
    out.clear();
    songs_parse(yyjson_doc_get_root(a), true, name, out, seen);
    assert(name == "Album" && out.size() == 2);
    assert(out[0].title == "First" && out[0].subtitle == "Singer" && out[1].title == "Second" && out[1].subtitle == "Guest");
    const char artists[] = R"({"tileRenderer":{"onSelectCommand":{"watchPlaylistEndpoint":{"playlistId":"RDEMx"}},
        "metadata":{"tileMetadataRenderer":{"title":{"simpleText":"Singer"},"lines":[{"lineRenderer":{"items":[{"lineItemRenderer":{"text":{"simpleText":"Mix"}}}]}}]}}}})";
    yyjson_doc *s = yyjson_read(artists, sizeof artists - 1, 0);
    assert(s);
    out.clear();
    library_parse(yyjson_doc_get_root(s), false, out, seen);
    assert(out.size() == 1 && out[0].id == "RDEMx" && out[0].title == "Singer" && out[0].subtitle.empty() && library_id(out[0].id));
    const char mix[] = R"([{"playlistPanelVideoRenderer":{"videoId":"ccccccccccc","title":{"runs":[{"text":"One"}]},"longBylineText":{"runs":[
        {"text":"Other","navigationEndpoint":{"browseEndpoint":{"browseId":"UCother"}}},{"text":"Singer","navigationEndpoint":{"browseEndpoint":{"browseId":"UCsinger"}}}]}}},
      {"playlistPanelVideoRenderer":{"videoId":"ddddddddddd","title":{"runs":[{"text":"Two"}]},"longBylineText":{"runs":[
        {"text":"Singer","navigationEndpoint":{"browseEndpoint":{"browseId":"UCsinger"}}}]}}},
      {"musicShelfRenderer":{"bottomEndpoint":{"browseEndpoint":{"browseId":"VLOLAK5uy_top"}}}}])";
    yyjson_doc *m = yyjson_read(mix, sizeof mix - 1, 0);
    assert(m);
    out.clear();
    const auto channels = mix_parse(yyjson_doc_get_root(m), out);
    assert(channels.size() == 2 && channels[0] == "UCsinger" && out.size() == 2 && out[0].subtitle == "Other");
    assert(top_songs(yyjson_doc_get_root(m)) == "OLAK5uy_top");
    const char page[] = R"([{"musicTwoRowItemRenderer":{"title":{"runs":[{"text":"Disc"}]},"subtitle":{"runs":[{"text":"Single"},{"text":" • 2026"}]},
        "navigationEndpoint":{"browseEndpoint":{"browseId":"MPREb_1"}},"thumbnailRenderer":{"thumbnails":[{"url":"https://s"},{"url":"https://b"}]},
        "thumbnailOverlay":{"watchPlaylistEndpoint":{"playlistId":"OLAK5uy_d"}}}},
      {"musicTwoRowItemRenderer":{"title":{"runs":[{"text":"Playlist"}]},"navigationEndpoint":{"browseEndpoint":{"browseId":"VLPL1"}},
        "thumbnailOverlay":{"watchPlaylistEndpoint":{"playlistId":"PL1"}}}}])";
    yyjson_doc *p = yyjson_read(page, sizeof page - 1, 0);
    assert(p);
    const auto discs = releases_parse(yyjson_doc_get_root(p));
    assert(discs.size() == 1 && discs[0].id == "OLAK5uy_d" && discs[0].title == "Disc" && discs[0].subtitle == "Single • 2026" && discs[0].thumb == "https://b");
    const auto report = [](const char *kind, const std::string &url) {
        const std::string json = "{\"playbackTracking\":{\"" + std::string(kind) + "\":{\"baseUrl\":\"" + url + "\"}}}";
        yyjson_doc *t = yyjson_read(json.data(), json.size(), 0);
        const std::string out = play_url(yyjson_doc_get_root(t), kind, "n", 30);
        yyjson_doc_free(t);
        return out;
    };
    const std::string stats = "https://s.youtube.com/api/stats/";
    assert(report("videostatsPlaybackUrl", stats + "playback?docid=x&el=leanback&len=9") == stats + "playback?docid=x&len=9&ver=2&el=detailpage&cmt=30&cpn=n");
    assert(report("videostatsWatchtimeUrl", stats + "watchtime?docid=x&el=leanback") == stats + "watchtime?docid=x&ver=2&el=detailpage&cmt=30&cpn=n&st=0&et=30");
    assert(report("videostatsPlaybackUrl", "https://s.youtube.com.evil.example/api/stats/playback?docid=x").empty() && report("videostatsPlaybackUrl", "").empty()); // the token stays with YouTube
    assert(signature_time("a.sts:b;c={signatureTimestamp:20810}") == "20810" && signature_time("sts:12") .empty());
    assert(!history_counts(29, 200) && history_counts(30, 200) && history_counts(10, 20) && !history_counts(9, 20) && !history_counts(5, 0));
    puts("library ok");
}

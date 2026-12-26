#include "library_parse.h"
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
    puts("library ok");
}

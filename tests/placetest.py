"""PlaceFinder on the console's own media module (firmware 13.20). The file is Sony's, so it is not in the repository:
without VSH_MEDIA, the path of a decrypted copy, this is skipped."""
import os, struct, subprocess, sys, tempfile
from pathlib import Path
module = os.environ.get("VSH_MEDIA", "")
if not Path(module).is_file():
    print("places skipped (no VSH_MEDIA)")
    sys.exit()
d = Path(module).read_bytes()
start, = struct.unpack_from("<Q", d, 32)
size, count = struct.unpack_from("<HH", d, 54)
code = next(d[o:o + n] for t, f, o, v, _, n, _, _ in (struct.unpack_from("<IIQQQQQQ", d, start + i * size) for i in range(count)) if t == 1 and f & 1)
c = r"""
#undef NDEBUG
#include "places.hpp"
#include <algorithm>
#include <cassert>
#include <cstdio>
#include <vector>
using namespace pcm_transport;
int main(int, char** a) {
    FILE* f = fopen(a[1], "rb"); assert(f);
    std::vector<unsigned char> m(0x40000); m.resize(fread(m.data(), 1, m.size(), f)); fclose(f);
    const MediaExports e{0x3230, 0x5f0, 0x32d0, 0x2530};
    Places p; const char* missing = PlaceFinder(m.data(), m.size()).find(e, p);
    if (missing) { printf("not found: %s\n", missing); return 1; }
    assert(p.texts == 1 && p.awake == 1);
    std::vector<unsigned> read; PlaceFinder(m.data(), m.size()).fields(e.info, [&](unsigned f) { read.push_back(f); });
    for (unsigned f : {0x1060, 0x130a, 0x11b5, 0x145f}) assert(std::find(read.begin(), read.end(), f) != read.end());
    assert(p.type == 0x14018 && p.table == 0x291b0 && p.show == 0x1050 && p.hide == 0x3240);
    // the same code further on, as in another firmware
    std::vector<unsigned char> moved(0x100, 0xcc); moved.insert(moved.end(), m.begin(), m.end());
    Places q; assert(!PlaceFinder(moved.data(), moved.size()).find({0x3330, 0x6f0, 0x33d0, 0x2630}, q));
    assert(q.type == 0x14118 && q.table == 0x292b0 && q.show == 0x1150 && q.hide == 0x3340);
    // anything different: hands off
    const auto refused = [&](std::size_t at) { auto x = m; x[at] ^= 1; Places r; return PlaceFinder(x.data(), x.size()).find(e, r) != nullptr; };
    assert(refused(0x3234) && refused(0x32d6) && refused(0x32f2) && refused(0x1050) && refused(0x107a) && refused(0x3240) && refused(0x327f));
    // other fields in an entry: still an entry, but nothing is written into it
    { auto x = m; x[0x2614] ^= 1; Places r; assert(!PlaceFinder(x.data(), x.size()).find(e, r) && !r.texts && r.awake && r.show == p.show && r.hide == p.hide); }
    Places r; assert(PlaceFinder(m.data(), m.size()).find({m.size(), 0x5f0, 0x32d0, 0x2530}, r) && PlaceFinder(m.data(), 8).find(e, r));
    puts("places ok");
}
"""
with tempfile.TemporaryDirectory() as t:
    Path(t, "code.bin").write_bytes(code)
    Path(t, "t.cpp").write_text(c, encoding="utf-8")
    here = Path(__file__).parent.parent / "transport/connectd/modular"
    subprocess.check_call(["g++", "-std=c++20", "-g", "-fsanitize=address,undefined", "-Wall", "-Wextra", "-Werror", f"-I{here}", t + "/t.cpp", "-o", t + "/t"])
    subprocess.check_call([t + "/t", t + "/code.bin"])

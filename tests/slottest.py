"""pick_slot(): the hook's place, with all three functions known (11.00 and up) and with only the first (10.01)."""
import re, subprocess, tempfile
from pathlib import Path
src = (Path(__file__).parent.parent / "card/payload/main.c").read_text(encoding="utf-8")
block = re.search(r"#define X 0x100.*?(?=static uintptr_t find_slot\()", src, re.S).group(0)
c = r"""
#undef NDEBUG
#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#define say(...) ((void)0)
""" + block + r"""
#define TN 0x2000
#define BASE 0x800000000ull
static uint8_t m[0x3000];
static void put(size_t at, const uint16_t *s, size_t l) { for (size_t i = 0; i < l; i++) m[at + i] = (uint8_t)s[i]; }
static void table(size_t at, uint64_t a, uint64_t b, uint64_t d) { uint64_t f[3] = {a, b, d}; memcpy(m + at, f, 24); }
static uintptr_t pick(void) { return pick_slot(m, TN, sizeof(m), BASE); }
int main(void)
{
    put(0x100, SIG_EVAL, COUNT(SIG_EVAL));
    assert(!pick());                                              /* no table */
    table(0x2100, BASE + 0x100, 5, BASE + 0x900); assert(!pick()); /* not followed by functions */
    table(0x2100, BASE + 0x100, BASE + 0x500, BASE + 0x900);
    assert(pick() == BASE + 0x2100);                              /* 10.01 */
    table(0x2200, BASE + 0x100, BASE + 0x500, BASE + 0x900);
    assert(!pick());                                              /* two candidates: hands off */
    memset(m + 0x2200, 0, 24);
    put(0x500, SIG_PREP, COUNT(SIG_PREP)); put(0x900, SIG_EPREP, COUNT(SIG_EPREP));
    assert(pick() == BASE + 0x2100);                              /* newer: same place, both ways */
    table(0x2100, 0x900000000ull, BASE + 0x500, BASE + 0x900);
    assert(pick() == BASE + 0x2100);                              /* newer, already hooked */
    puts("slot ok");
}
"""
with tempfile.TemporaryDirectory() as d:
    Path(d, "t.c").write_text(c, encoding="utf-8")
    subprocess.check_call(["gcc", "-Wall", "-Wextra", "-Werror", d + "/t.c", "-o", d + "/t"])
    subprocess.check_call([d + "/t"])

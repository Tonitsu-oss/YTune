"""card_list(): a known list is answered at once, even when it is old, and renewed once behind the answer."""
import re, subprocess, tempfile
from pathlib import Path
src = (Path(__file__).parent.parent / "app/ytm_spotify.cpp").read_text(encoding="utf-8")
block = re.search(r"static std::mutex card_lock_;.*?(?=static void card_play\()", src, re.S).group(0)
cpp = r"""
#undef NDEBUG
#include <atomic>
#include <cassert>
#include <chrono>
#include <algorithm>
#include <cstdio>
#include <ctime>
#include <functional>
#include <map>
#include <mutex>
#include <string>
#include <thread>
#include <unistd.h>
#include <vector>
struct Track { std::string id, title, artist; };
static std::atomic<int> asked{0}, size_{3}, delay{0};
static bool library_id(const std::string &) { return false; }
static bool album_id(const std::string &) { return false; }
static bool library_open(const std::string &, std::string &, std::vector<Track> &, std::string &) { return false; }
static bool source_playlist(const std::string &, std::string &name, std::string &, const std::function<bool(const std::vector<Track> &)> &page)
{
    ++asked;
    std::this_thread::sleep_for(std::chrono::milliseconds(delay));
    name = "L";
    if (size_) page(std::vector<Track>(size_));
    return size_ > 0;
}
""" + block + r"""
static size_t get() { std::string n, e; std::vector<Track> t; bool ok = card_list("x", n, t, e); assert(ok == !t.empty()); return t.size(); }
static void old() { std::lock_guard<std::mutex> g(card_lock_); card_when_["x"] -= 1000; }
static void rest() { std::this_thread::sleep_for(std::chrono::milliseconds(400)); }
int main()
{
    size_ = 0; assert(get() == 0);
    size_ = 3; assert(get() == 3 && asked == 2);
    assert(get() == 3 && asked == 2);
    size_ = 5; delay = 200; old();
    auto t = std::chrono::steady_clock::now();
    assert(get() == 3 && get() == 3);
    assert(std::chrono::steady_clock::now() - t < std::chrono::milliseconds(150));
    rest(); assert(asked == 3 && get() == 5);
    size_ = 0; old(); assert(get() == 5); rest(); assert(get() == 5); // a failed renewal keeps the list
    lists_file_ = "lists.txt";
    { std::lock_guard<std::mutex> g(card_lock_); card_lists_["y"] = {"A\tB", {{"id1", "One\n", ""}, {"id2", "Two", "Singer"}}}; }
    lists_save({"y", "unknown"});
    card_lists_.clear();
    lists_load();
    assert(card_lists_.size() == 1 && card_lists_["y"].first == "A B" && card_when_["y"] == 0);
    const auto &y = card_lists_["y"].second;
    assert(y.size() == 2 && y[0].title == "One " && y[0].artist.empty() && y[1].id == "id2" && y[1].artist == "Singer");
    puts("list ok");
}
"""
with tempfile.TemporaryDirectory() as d:
    Path(d, "t.cpp").write_text(cpp, encoding="utf-8")
    subprocess.check_call(["g++", "-std=c++20", "-pthread", d + "/t.cpp", "-o", d + "/t"])
    subprocess.check_call([d + "/t"], cwd=d)

// SPDX-License-Identifier: GPL-3.0-or-later
// YTune in the background on PS5 13.20.
// Audio out: librespot-ps5's ShellUI PCM transport (unchanged). YouTube: Miami YTRadio's client code.
#include "source.h"
#include "account.h"
#include "library.h"
#include "logo.h"
#include "logo_small.h"
#include "decode.h"
#include "yt/log.hpp"
#include <curl/curl.h>
#include <arpa/inet.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/time.h>
#include <unistd.h>
#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include <mutex>
#include <random>
#include <string>
#include <thread>
#include <vector>
#include "page.h"
#include "tv.h"
#include "cover.h"
#include "yt/http.hpp"

extern "C" {
int usb_transport_quiesce_previous(void);
void usb_transport_request(int action);
int usb_transport_state(void);
void pcm_transport_intent(int playing);
void pcm_transport_gate(int playing);
void pcm_transport_flush(void);
uint64_t pcm_transport_generation(void);
int pcm_transport_write(const int16_t *samples, size_t count, uint64_t generation);
int pcm_transport_shutdown(void);
int sceNotificationSend(int user, bool logged, const char *payload);
int ui_es(void) { return 0; }
volatile int ui_game_es = -1;
}

static const int PORT = 5757;

static std::mutex lock_;
static std::vector<Track> queue_;
#include "tidy.h"
#include "history.h"

static size_t index_ = 0;
static std::atomic<long> seek_ms_{-1}, length_ms_{0};
static std::atomic<long long> frames_{0}; // 48 kHz frames from the start of the song
static bool paused_ = false, audio_on_ = false, loading_ = false;
static int volume_ = 100;
static int repeat_ = 0; // Sony's numbers: 0 off, 1 this song, 2 the whole queue
static std::string error_, list_name_;
static std::atomic<unsigned> song_epoch_{0}, list_epoch_{0};

static void nap(int ms) { std::this_thread::sleep_for(std::chrono::milliseconds(ms)); }

static std::string quote(const std::string &s)
{
    std::string o = "\"";
    for (unsigned char c : s) {
        if (c == '"' || c == '\\') { o += '\\'; o += (char)c; }
        else if (c < 32) { char b[8]; snprintf(b, sizeof b, "\\u%04x", c); o += b; }
        else o += (char)c;
    }
    return o + "\"";
}

static void notify(const std::string &text)
{
    std::string payload =
        "{\"rawData\":{\"viewTemplateType\":\"ToastTemplateB\",\"channelType\":\"ServiceFeedback\","
        "\"useCaseId\":\"IDC\",\"toastOverwriteType\":\"No\",\"isImmediate\":true,\"priority\":100,"
        "\"viewData\":{\"message\":{\"body\":" + quote(text) + "}}},"
        "\"createdDateTime\":\"2026-12-23T00:00:00.000Z\",\"localNotificationId\":\"588193128\"}";
    sceNotificationSend(0xfe, true, payload.c_str());
}

static void notify_song(const std::string &title, const std::string &artist, const std::string &id)
{
    const std::string payload =
        "{\"rawData\":{\"viewTemplateType\":\"ToastTemplateB\",\"channelType\":\"ServiceFeedback\","
        "\"useCaseId\":\"IDC\",\"toastOverwriteType\":\"No\",\"isImmediate\":true,\"priority\":100,"
        "\"viewData\":{\"icon\":{\"type\":\"Url\",\"parameters\":{\"url\":" + quote(cover::get(id)) + "}},"
        "\"message\":{\"body\":" + quote(title) + "},\"subMessage\":{\"body\":" + quote(artist) + "}}},"
        "\"createdDateTime\":\"2026-12-23T00:00:00.000Z\",\"localNotificationId\":\"588193129\"}";
    if (sceNotificationSend(0xfe, true, payload.c_str()) != 0) notify(artist.empty() ? title : title + " - " + artist);
}

// ---- audio on/off (call with lock_ held) ------------------------------------------------
static void audio_start()
{
    const int now = usb_transport_state();
    pcm_transport_intent(1); // first: a request without it is refused
    if (now != 1 && now != 2) usb_transport_request(1);
    pcm_transport_gate(1);
    audio_on_ = true;
}
static void audio_pause()
{
    pcm_transport_intent(0);
    pcm_transport_gate(0);
}
static void audio_stop()
{
    if (!audio_on_) return;
    audio_pause();
    usb_transport_request(2);
    audio_on_ = false;
}

static void set_paused(bool pause)
{
    std::lock_guard<std::mutex> g(lock_);
    paused_ = pause;
    if (pause) audio_pause();
    else { error_.clear(); if (!queue_.empty()) audio_start(); }
}

static void jump(size_t to)
{
    std::lock_guard<std::mutex> g(lock_);
    if (queue_.empty()) return;
    index_ = std::min(to, queue_.size() - 1);
    seek_ms_ = -1;
    frames_ = 0;
    length_ms_ = 0;
    ++song_epoch_;
    pcm_transport_flush();
    paused_ = false;
    error_.clear();
    audio_start();
}

// ---- queue ------------------------------------------------------------------------------
static void extend_with_related(std::string id, unsigned list)
{
    std::vector<Track> more = source_related(id, false);
    std::lock_guard<std::mutex> g(lock_);
    if (list != list_epoch_.load()) return;
    for (auto &t : more) {
        bool have = false;
        for (auto &q : queue_) if (q.id == t.id) have = true;
        if (!have && queue_.size() < 2000) queue_.push_back(t);
    }
}

static void play_one(Track t)
{
    unsigned list = ++list_epoch_;
    {
        std::lock_guard<std::mutex> g(lock_);
        queue_.assign(1, t);
        list_name_.clear();
        loading_ = false;
    }
    jump(0);
    std::thread(extend_with_related, t.id, list).detach();
}

static void card_play(const std::string &value, const std::string &id, size_t at);
static void load_list(std::string value)
{
    unsigned list = ++list_epoch_;
    { std::lock_guard<std::mutex> g(lock_); loading_ = true; error_.clear(); }
    if (const std::string album = source_id(value, "list"); album_id(album)) return card_play(album, "", 0);
    std::string name, error;
    bool started = false;
    bool ok = source_playlist(value, name, error, [&](const std::vector<Track> &tracks) {
        if (list != list_epoch_.load() || tracks.empty()) return false;
        {
            std::lock_guard<std::mutex> g(lock_);
            queue_ = tracks;
            list_name_ = name;
        }
        if (!started) { started = true; jump(0); }
        return true;
    });
    std::lock_guard<std::mutex> g(lock_);
    if (list != list_epoch_.load()) return;
    loading_ = false;
    if (!ok) error_ = error;
}

static const char *NOW_FILE = "/data/spotifyps5/pcm-transport-v12/now.txt";
extern "C" int sceUserServiceInitialize(void *);
extern "C" int sceUserServiceGetForegroundUser(int *);
static void publish_song(const Track &t)
{
    int user = 0;
    sceUserServiceInitialize(nullptr); // harmless if already done
    if (sceUserServiceGetForegroundUser(&user)) user = 0;
    yt::log::line("card user %08x", user);
    auto line = [](std::string s) { for (char &c : s) if ((unsigned char)c < 32) c = ' '; return s; };
    const std::string part = std::string(NOW_FILE) + ".new";
    FILE *f = std::fopen(part.c_str(), "w");
    if (!f) return;
    std::fprintf(f, "%s\n%s\n%s\n%u\n", line(tidy(t.title, t.artist).title).c_str(), line(tidy(t.title, t.artist).artist).c_str(), cover::get(t.id).c_str(), (unsigned)user);
    std::fclose(f);
    std::rename(part.c_str(), NOW_FILE);
}

// ---- player -----------------------------------------------------------------------------
// Sends decoded frames; waits while paused; false = this song was abandoned.
static bool feed(const int16_t *pcm, size_t frames, unsigned epoch)
{
    static int16_t block[4800 * 2];
    for (size_t pos = 0; pos < frames;) {
        if (epoch != song_epoch_.load()) return false;
        bool pause;
        int volume;
        { std::lock_guard<std::mutex> g(lock_); pause = paused_; volume = volume_; }
        if (pause) { nap(20); continue; }
        const size_t n = std::min<size_t>(frames - pos, 4800);
        for (size_t i = 0; i < n * 2; i++) block[i] = (int16_t)((int)pcm[pos * 2 + i] * volume / 100);
        pcm_transport_write(block, n * 2, pcm_transport_generation());
        pos += n;
        frames_ += (long long)n;
        if (usb_transport_state() < 0) {
            std::lock_guard<std::mutex> g(lock_);
            paused_ = true;
            audio_pause();
            error_ = "The console stopped the sound (other music playing?). Press Play.";
        }
    }
    return true;
}

static void player()
{
    int failures = 0;
    Song last; // kept so that a seek does not fetch the song again
    bool repeated = false, counted = false;
    long long heard = 0; // frames of this play, seeks aside
    for (;;) {
        Track track;
        unsigned epoch = song_epoch_.load();
        {
            std::lock_guard<std::mutex> g(lock_);
            if (audio_on_ && index_ < queue_.size()) track = queue_[index_];
        }
        if (track.id.empty()) { nap(100); continue; }

        Song song = last.ready() && last.track.id == track.id ? last : source_song(track, song_epoch_, epoch);
        if (epoch != song_epoch_.load()) continue;
        std::string error = song.error;
        if (song.ready()) {
            {
                std::lock_guard<std::mutex> g(lock_);
                if (index_ < queue_.size() && queue_[index_].id == song.track.id) queue_[index_] = song.track;
            }
            const long at = seek_ms_.exchange(-1);
            if (at < 0 || last.track.id != track.id) { heard = 0; counted = false; }
            if (at < 0 && !(repeated && last.track.id == track.id)) { // no notice every time round
                const Named shown = tidy(song.track.title, song.track.artist);
                // the cover can take seconds: the song does not wait for it
                std::thread([shown, t = song.track, epoch] {
                    cover::resolve({t.id, shown.title, shown.artist});
                    if (epoch != song_epoch_.load()) return;
                    notify_song(shown.title, shown.artist, t.id);
                    publish_song(t);
                }).detach();
            }
            repeated = false;
            last = song;
            length_ms_ = (long)(song.length_s * 1000);
            const double start = at > 1000 ? at / 1000.0 : 0;
            double started = 0;
            size_t skip = (size_t)(start * 48000);
            frames_ = (long long)skip;
            auto play = [&](const int16_t *pcm, size_t frames) {
                if (!feed(pcm, frames, epoch)) return false;
                heard += (long long)frames;
                if (!counted && history_counts(heard / 48000.0, song.length_s)) {
                    counted = true;
                    if (history_on()) std::thread(history_add, track.id, (int)(heard / 48000)).detach();
                }
                return true;
            };
            PcmSink sink = [&](const int16_t *pcm, size_t frames) {
                if (started > 0 || !skip) return play(pcm, frames);
                const size_t drop = std::min(skip, frames); // the decoder could not seek: run up to the point
                skip -= drop;
                if (epoch != song_epoch_.load()) return false;
                return drop == frames || play(pcm + drop * 2, frames - drop);
            };
            bool done;
            if (song.remote) {
                auto r = song.remote;
                done = decode_audio(remote_size(*r), [r](int64_t p, uint8_t *o, int n) { return remote_read(*r, p, o, n); },
                                    sink, error, start, &started);
            } else {
                done = decode_audio(song.bytes, sink, error, start, &started);
            }
            if (epoch != song_epoch_.load()) continue;
            if (done) { failures = 0; error.clear(); }
        }

        std::string related;
        unsigned list = list_epoch_.load();
        {
            std::lock_guard<std::mutex> g(lock_);
            if (epoch != song_epoch_.load()) continue;
            if (!error.empty()) {
                yt::log::line("song %s failed: %s", track.id.c_str(), error.c_str());
                error_ = error;
                if (++failures >= 5) { paused_ = true; audio_stop(); failures = 0; continue; }
            }
            if (repeat_ == 1 && error.empty()) { repeated = true; frames_ = 0; ++song_epoch_; continue; }
            if (index_ + 1 < queue_.size()) { ++index_; ++song_epoch_; continue; }
            if (repeat_ == 2 && !queue_.empty()) { index_ = 0; ++song_epoch_; continue; }
            related = track.id;
        }
        extend_with_related(related, list);
        std::lock_guard<std::mutex> g(lock_);
        if (epoch != song_epoch_.load()) continue;
        if (index_ + 1 < queue_.size()) { ++index_; ++song_epoch_; }
        else audio_stop();
    }
}

static void card_shuffle();
// Play/pause pressed on the console itself (the Music card): states 7 and 6.
static void console_watcher()
{
    int previous = 0;
    for (;;) {
        nap(150);
        card_shuffle();
        const int state = usb_transport_state();
        if (state == previous) continue;
        previous = state;
        yt::log::line("transport state %d", state);
        bool pause;
        { std::lock_guard<std::mutex> g(lock_); pause = paused_; }
        if (state == 7 && !pause) set_paused(true);
        if (state == 6 && pause) set_paused(false);
    }
}

// ---- shuffle (call with lock_ held): only the songs still to come move --------------------
static std::vector<std::string> order_;
static void shuffle_upcoming()
{
    static std::mt19937 rng((unsigned)std::chrono::steady_clock::now().time_since_epoch().count());
    order_.clear();
    for (auto &t : queue_) order_.push_back(t.id);
    if (index_ + 1 < queue_.size()) std::shuffle(queue_.begin() + index_ + 1, queue_.end(), rng);
}
static void restore_upcoming()
{
    if (index_ + 1 >= queue_.size()) return;
    auto place = [](const Track &t) { return std::find(order_.begin(), order_.end(), t.id) - order_.begin(); };
    std::stable_sort(queue_.begin() + index_ + 1, queue_.end(), [&](const Track &a, const Track &b) { return place(a) < place(b); });
}

// The Music card's shuffle button, reported by the console-side worker.
static const char *SHUFFLE_FILE = "/data/spotifyps5/pcm-transport-v12/shuffle.txt";
static void card_shuffle()
{
    static int previous = -1;
    FILE *f = std::fopen(SHUFFLE_FILE, "r");
    if (!f) return;
    int mode = -1;
    const bool read = std::fscanf(f, "%d", &mode) == 1;
    std::fclose(f);
    if (!read || mode == previous) return;
    if (previous >= 0) {
        std::lock_guard<std::mutex> g(lock_);
        if (mode > previous) shuffle_upcoming();
        else restore_upcoming();
        yt::log::line("card shuffle %d -> %d", previous, mode);
    }
    previous = mode;
}

// ---- the Music card ---------------------------------------------------------------------
static std::mutex card_lock_;
static std::map<std::string, std::pair<std::string, std::vector<Track>>> card_lists_;
static std::map<std::string, time_t> card_when_;
static std::string lists_file_ = "/data/ytm/lists.txt"; // the lists of the last session, so a start does not wait for them

static std::vector<std::string> fields(const std::string &line)
{
    std::vector<std::string> out(1);
    for (char c : line) if (c == '\t') out.emplace_back(); else out.back() += c;
    return out;
}
// One "=id, name" line for each list, then its songs. They count as old, so the first use renews them.
static void lists_load()
{
    std::string text;
    char piece[4096];
    FILE *in = fopen(lists_file_.c_str(), "r");
    if (!in) return;
    for (size_t n; (n = fread(piece, 1, sizeof piece, in)) > 0;) text.append(piece, n);
    fclose(in);
    std::pair<std::string, std::vector<Track>> *list = nullptr;
    std::lock_guard<std::mutex> g(card_lock_);
    for (size_t at = 0, end; (end = text.find('\n', at)) != std::string::npos; at = end + 1) {
        const std::vector<std::string> f = fields(text.substr(at, end - at));
        if (f.size() == 3 && f[0] == "=") { card_when_[f[1]] = 0; list = &(card_lists_[f[1]] = {f[2], {}}); }
        else if (f.size() == 3 && list) list->second.push_back({f[0], f[1], f[2]});
    }
    std::erase_if(card_lists_, [](const auto &l) { return l.second.second.empty(); });
}
static void lists_save(const std::vector<std::string> &ids)
{
    const auto clean = [](std::string s) { for (char &c : s) if ((unsigned char)c < 32) c = ' '; return s; };
    std::string text;
    {
        std::lock_guard<std::mutex> g(card_lock_);
        for (const std::string &id : ids) {
            const auto hit = card_lists_.find(id);
            if (hit == card_lists_.end()) continue;
            text += "=\t" + id + "\t" + clean(hit->second.first) + "\n";
            for (const Track &t : hit->second.second) text += t.id + "\t" + clean(t.title) + "\t" + clean(t.artist) + "\n";
        }
    }
    const std::string part = lists_file_ + ".part"; // renamed when whole: the console can be turned off at any time
    FILE *out = fopen(part.c_str(), "w");
    if (!out) return;
    const bool whole = fwrite(text.data(), 1, text.size(), out) == text.size();
    if (fclose(out) || !whole || rename(part.c_str(), lists_file_.c_str())) unlink(part.c_str());
}

// Asks YouTube for the whole list and keeps it.
static bool card_load(const std::string &value, std::string &name, std::vector<Track> &tracks, std::string &error)
{
    if (library_id(value) || album_id(value)) library_open(value, name, tracks, error);
    if (tracks.empty() && !library_id(value)) {
        error.clear();
        source_playlist(value, name, error, [&](const std::vector<Track> &so_far) {
            tracks = so_far;
            return tracks.size() < 1500;
        });
    }
    if (tracks.empty()) return false;
    std::lock_guard<std::mutex> g(card_lock_);
    card_when_[value] = time(nullptr);
    card_lists_[value] = {name, tracks};
    return true;
}

// YouTube needs about 11 s for 700 songs, so a list already here is given at once and renewed behind it.
static bool card_list(const std::string &value, std::string &name, std::vector<Track> &tracks, std::string &error)
{
    bool known = false;
    {
        std::lock_guard<std::mutex> g(card_lock_);
        auto hit = card_lists_.find(value);
        if (hit != card_lists_.end()) {
            known = true;
            name = hit->second.first;
            tracks = hit->second.second;
            if (time(nullptr) - card_when_[value] < 300) return true;
            card_when_[value] = time(nullptr); // one renewal at a time
        }
    }
    if (!known) return card_load(value, name, tracks, error);
    std::thread([value] {
        std::string name, error;
        std::vector<Track> tracks;
        card_load(value, name, tracks, error);
    }).detach();
    return true;
}

static void card_play(const std::string &value, const std::string &id, size_t at)
{
    std::string name, error;
    std::vector<Track> tracks;
    const unsigned list = ++list_epoch_;
    if (!card_list(value, name, tracks, error)) {
        yt::log::line("card list %s failed: %s", value.c_str(), error.c_str());
        std::lock_guard<std::mutex> g(lock_);
        if (list == list_epoch_.load()) { loading_ = false; error_ = error; }
        return;
    }
    for (size_t i = 0; i < tracks.size(); i++)
        if (!id.empty() && tracks[i].id == id) at = i;
    {
        std::lock_guard<std::mutex> g(lock_);
        if (list != list_epoch_.load()) return; // something newer was chosen while this list was loading
        queue_ = tracks;
        list_name_ = name;
        loading_ = false;
    }
    jump(at);
}

static std::vector<AccountPlaylist> card_playlists_;
static time_t card_playlists_at_ = 0;

static std::vector<AccountPlaylist> playlists_cached(std::string &error)
{
    {
        std::lock_guard<std::mutex> g(card_lock_);
        if (!card_playlists_.empty() && time(nullptr) - card_playlists_at_ < 300) return card_playlists_;
    }
    std::vector<AccountPlaylist> lists = account_playlists(error);
    // every video liked on YouTube; the songs are in "Liked Music" (LM)
    std::erase_if(lists, [](const AccountPlaylist &p) { return p.id == "LL"; });
    std::lock_guard<std::mutex> g(card_lock_);
    if (!lists.empty()) { card_playlists_ = lists; card_playlists_at_ = time(nullptr); }
    return card_playlists_;
}
static std::vector<AccountPlaylist> card_albums_;
static time_t card_albums_at_ = 0;
static std::vector<AccountPlaylist> albums_cached(std::string &error)
{
    {
        std::lock_guard<std::mutex> g(card_lock_);
        if (!card_albums_.empty() && time(nullptr) - card_albums_at_ < 300) return card_albums_;
    }
    const std::vector<AccountPlaylist> lists = library_items("albums", error);
    std::lock_guard<std::mutex> g(card_lock_);
    if (!lists.empty()) { card_albums_ = lists; card_albums_at_ = time(nullptr); }
    return card_albums_;
}
static int card_total(const std::string &id)
{
    std::lock_guard<std::mutex> g(card_lock_);
    auto hit = card_lists_.find(id);
    return hit == card_lists_.end() ? -1 : (int)hit->second.second.size();
}
static std::atomic<bool> prefetched_{false};
static void card_prefetch()
{
    std::string error;
    std::vector<std::string> ids;
    const auto renew = [&](const std::vector<AccountPlaylist> &lists) {
        for (const auto &list : lists) {
            std::string name;
            std::vector<Track> tracks;
            card_load(list.id, name, tracks, error);
            ids.push_back(list.id);
        }
    };
    if (access("/data/ytm/auth.json", F_OK) == 0) lists_load();
    const std::vector<AccountPlaylist> playlists = playlists_cached(error);
    // with lists from the last session the card is ready now, and they are renewed behind it; a new one loads when opened
    if (std::any_of(playlists.begin(), playlists.end(), [](const auto &p) { return card_total(p.id) > 0; })) prefetched_ = true;
    renew(playlists);
    yt::log::line("card playlists ready");
    prefetched_ = true;
    renew(albums_cached(error));
    if (!ids.empty() && !account_token().empty()) lists_save(ids);
}

// ---- web --------------------------------------------------------------------------------
static std::string decode_url(const std::string &s)
{
    std::string o;
    for (size_t i = 0; i < s.size(); i++) {
        if (s[i] == '+') o += ' ';
        else if (s[i] == '%' && i + 2 < s.size()) { o += (char)strtol(s.substr(i + 1, 2).c_str(), nullptr, 16); i += 2; }
        else o += s[i];
    }
    return o;
}
static std::string param(const std::string &query, const std::string &key)
{
    size_t at = 0;
    while (at < query.size()) {
        size_t end = query.find('&', at);
        if (end == std::string::npos) end = query.size();
        const std::string pair = query.substr(at, end - at);
        if (pair.compare(0, key.size() + 1, key + "=") == 0) return decode_url(pair.substr(key.size() + 1));
        at = end + 1;
    }
    return {};
}

// whole = false: only the current song and the next, for the menus, which ask every second
static std::string status(bool whole = true)
{
    std::lock_guard<std::mutex> g(lock_);
    std::string j = "{\"paused\":" + std::string(paused_ ? "true" : "false") +
                    ",\"on\":" + (audio_on_ ? "true" : "false") + ",\"loading\":" + (loading_ ? "true" : "false") +
                    ",\"state\":" + std::to_string(usb_transport_state()) + ",\"volume\":" + std::to_string(volume_) +
                    ",\"position\":" + std::to_string(frames_.load() / 48) + ",\"duration\":" + std::to_string(length_ms_.load()) +
                    ",\"repeat\":" + std::to_string(repeat_) + ",\"index\":" + std::to_string(index_) + ",\"total\":" + std::to_string(queue_.size()) + ",\"list\":" + quote(list_name_) +
                    ",\"error\":" + quote(error_) + ",\"history\":" + (history_on() ? "true" : "false") + ",\"account\":" + account_json() + ",\"queue\":[";
    const size_t from = whole ? 0 : std::min(index_, queue_.size()), to = whole ? queue_.size() : std::min(from + 2, queue_.size());
    for (size_t i = from; i < to; i++) {
        if (i > from) j += ',';
        const Named n = tidy(queue_[i].title, queue_[i].artist);
        j += "{\"id\":" + quote(queue_[i].id) + ",\"title\":" + quote(n.title) + ",\"artist\":" + quote(n.artist) + ",\"cover\":" + quote(cover::get(queue_[i].id)) + "}";
        // covers only for the songs about to be seen: asking for thousands gets YouTube to refuse us
        if (i + 1 >= index_ && i < index_ + 20) cover::want(queue_[i].id, n.title, n.artist);
    }
    return j + "]}";
}

static void reply(int fd, int code, const char *type, const std::string &body)
{
    std::string out = "HTTP/1.1 " + std::to_string(code) + " OK\r\nContent-Type: " + type +
                      "\r\nContent-Length: " + std::to_string(body.size()) +
                      "\r\nCache-Control: no-store\r\nConnection: close\r\n\r\n" + body;
    for (size_t p = 0; p < out.size();) {
        ssize_t n = send(fd, out.data() + p, out.size() - p, MSG_NOSIGNAL);
        if (n <= 0) return;
        p += (size_t)n;
    }
}

static std::string own_ip();


static void serve(int fd)
{
    timeval timeout{5, 0};
    setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, &timeout, sizeof timeout);
    std::string request;
    char buffer[2048];
    while (request.find("\r\n\r\n") == std::string::npos && request.size() < 16384) {
        ssize_t n = recv(fd, buffer, sizeof buffer, 0);
        if (n <= 0) break;
        request.append(buffer, (size_t)n);
    }
    const size_t a = request.find(' '), b = a == std::string::npos ? a : request.find(' ', a + 1);
    if (b == std::string::npos) { close(fd); return; }
    std::string path = request.substr(a + 1, b - a - 1), query;
    const size_t mark = path.find('?');
    if (mark != std::string::npos) { query = path.substr(mark + 1); path.resize(mark); }
    const char *json = "application/json; charset=utf-8";

    if (path == "/logo-small.png") reply(fd, 200, "image/png", std::string((const char *)LOGO_SMALL_PNG, sizeof LOGO_SMALL_PNG));
    else if (path == "/logo.png") reply(fd, 200, "image/png", std::string((const char *)LOGO_PNG, sizeof LOGO_PNG));
    else if (path == "/") reply(fd, 200, "text/html; charset=utf-8", PAGE);
    else if (path == "/tv") reply(fd, 200, "text/html; charset=utf-8", tv_page("http://" + own_ip() + ":" + std::to_string(PORT)));
    // Only our own page sends this header, so other web sites cannot drive the player.
    else if (request.find("\r\nX-YTM: 1\r\n") == std::string::npos && request.find("\r\nx-ytm: 1\r\n") == std::string::npos)
        reply(fd, 403, "text/plain", "no");
    else if (path == "/api/status") reply(fd, 200, json, status());
    else if (path == "/api/now") reply(fd, 200, json, status(false));
    else if (path == "/api/search") {
        std::string error;
        std::vector<Found> found = source_search(param(query, "q").substr(0, 200), error);
        std::string j = "{\"error\":" + quote(error) + ",\"items\":[";
        for (size_t i = 0; i < found.size(); i++) {
            if (i) j += ',';
            j += "{\"id\":" + quote(found[i].id) + ",\"title\":" + quote(tidy(found[i].title, found[i].artist).title) + ",\"sub\":" + quote(tidy(found[i].title, found[i].artist).artist) +
                 ",\"thumb\":" + quote(found[i].thumb) + "}";
        }
        reply(fd, 200, json, j + "]}");
    } else if (path == "/api/list") {
        std::string name, error;
        std::vector<Track> tracks;
        card_list(param(query, "v"), name, tracks, error);
        // the card asks for a page at a time (from, n), our own page for everything
        const size_t from = std::min((size_t)std::max(0, atoi(param(query, "from").c_str())), tracks.size());
        const int n = atoi(param(query, "n").c_str());
        const size_t to = n > 0 ? std::min(from + (size_t)n, tracks.size()) : tracks.size();
        std::string j = "{\"error\":" + quote(error) + ",\"name\":" + quote(name) + ",\"total\":" + std::to_string(tracks.size()) + ",\"items\":[";
        for (size_t i = from; i < to; i++) {
            if (i > from) j += ',';
            const Named t = tidy(tracks[i].title, tracks[i].artist);
            j += "{\"id\":" + quote(tracks[i].id) + ",\"title\":" + quote(t.title) + ",\"artist\":" + quote(t.artist) + ",\"cover\":" + quote(cover::get(tracks[i].id)) + "}";
            if (n > 0 || i < from + 40) cover::want(tracks[i].id, t.title, t.artist); // as in status(): not thousands
        }
        reply(fd, 200, json, j + "]}");
    } else if (path == "/api/artist") {
        std::string name;
        const std::vector<ArtistSection> sections = artist_releases(param(query, "v"), name);
        std::string j = "{\"name\":" + quote(name) + ",\"sections\":[";
        for (size_t s = 0; s < sections.size(); s++) {
            j += (s ? ",{\"title\":" : "{\"title\":") + quote(sections[s].title) + ",\"items\":[";
            for (size_t i = 0; i < sections[s].items.size(); i++) {
                const LibraryItem &r = sections[s].items[i];
                j += (i ? ",{\"id\":" : "{\"id\":") + quote(r.id) + ",\"title\":" + quote(r.title) + ",\"sub\":" + quote(r.subtitle) + ",\"thumb\":" + quote(r.thumb) + "}";
            }
            j += "]}";
        }
        reply(fd, 200, json, j + "]}");
    } else if (path == "/api/library") {
        std::string error;
        const std::vector<AccountPlaylist> items = param(query, "k") == "albums" ? albums_cached(error) : library_items("artists", error);
        std::string j = "{\"error\":" + quote(error) + ",\"items\":[";
        for (size_t i = 0; i < items.size(); i++) {
            if (i) j += ',';
            j += "{\"id\":" + quote(items[i].id) + ",\"title\":" + quote(items[i].title) + ",\"sub\":" + quote(items[i].subtitle) +
                 ",\"thumb\":" + quote(items[i].thumb) + ",\"total\":" + std::to_string(card_total(items[i].id)) + "}";
        }
        reply(fd, 200, json, j + "]}");
    } else if (path == "/api/playlists") {
        std::string error;
        std::vector<AccountPlaylist> lists = playlists_cached(error);
        std::string j = "{\"error\":" + quote(error) + ",\"items\":[";
        for (size_t i = 0; i < lists.size(); i++) {
            if (i) j += ',';
            j += "{\"id\":" + quote(lists[i].id) + ",\"title\":" + quote(lists[i].title) + ",\"sub\":" + quote(lists[i].subtitle) +
                 ",\"thumb\":" + quote(lists[i].thumb) + ",\"total\":" + std::to_string(card_total(lists[i].id)) + "}";
        }
        reply(fd, 200, json, j + "]}");
    } else {
        if (path == "/api/play") {
            const std::string id = source_id(param(query, "id"), "v");
            if (!id.empty()) play_one({id, param(query, "title"), param(query, "artist")});
        } else if (path == "/api/playat")
            card_play(param(query, "v"), param(query, "id"), (size_t)std::max(0, atoi(param(query, "i").c_str())));
        else if (path == "/api/load") std::thread(load_list, param(query, "v")).detach();
        else if (path == "/api/pause") set_paused(true);
        else if (path == "/api/resume") set_paused(false);
        else if (path == "/api/seek") {
            std::lock_guard<std::mutex> g(lock_);
            const long ms = std::max(0l, atol(param(query, "ms").c_str()));
            seek_ms_ = ms;
            frames_ = (long long)ms * 48;
            ++song_epoch_;
            pcm_transport_flush();
        }
        else if (path == "/api/unshuffle") {
            std::lock_guard<std::mutex> g(lock_);
            restore_upcoming();
        }
        else if (path == "/api/repeat") {
            std::lock_guard<std::mutex> g(lock_);
            repeat_ = std::min(2, std::max(0, atoi(param(query, "m").c_str())));
        }
        else if (path == "/api/history") history_set(param(query, "on") == "1");
        else if (path == "/api/shuffle") {
            std::lock_guard<std::mutex> g(lock_);
            shuffle_upcoming();
        }
        else if (path == "/api/next" || path == "/api/prev" || path == "/api/jump") {
            size_t to;
            bool wrap;
            { std::lock_guard<std::mutex> g(lock_); to = index_; wrap = repeat_ == 2 && index_ + 1 >= queue_.size(); }
            if (path == "/api/next") to = wrap ? 0 : to + 1;
            else if (path == "/api/prev") to = to ? to - 1 : 0;
            else to = (size_t)std::max(0, atoi(param(query, "i").c_str()));
            jump(to);
        } else if (path == "/api/volume") {
            std::lock_guard<std::mutex> g(lock_);
            volume_ = std::min(100, std::max(0, atoi(param(query, "v").c_str())));
        } else if (path == "/api/login") account_login();
        else if (path == "/api/logout") {
            account_logout();
            history_set(false); // the next account decides for itself
            unlink(lists_file_.c_str());
            std::lock_guard<std::mutex> g(card_lock_); // the next account has other lists
            card_lists_.clear();
            card_playlists_.clear();
            card_albums_.clear();
        }
        else if (path == "/api/quit") {
            reply(fd, 200, json, "{}");
            close(fd);
            { std::lock_guard<std::mutex> g(lock_); audio_on_ = false; paused_ = true; }
            notify("YTune closed");
            if (pcm_transport_shutdown()) yt::log::line("cleanup not confirmed");
            _exit(0);
        }
        reply(fd, 200, json, status());
    }
    close(fd);
}

static int listen_on(int port)
{
    int s = socket(AF_INET, SOCK_STREAM, 0);
    if (s < 0) return -1;
    int yes = 1;
    setsockopt(s, SOL_SOCKET, SO_REUSEADDR, &yes, sizeof yes);
    sockaddr_in a{};
    a.sin_len = sizeof a;
    a.sin_family = AF_INET;
    a.sin_port = htons(port);
    if (bind(s, (sockaddr *)&a, sizeof a) || listen(s, 8)) { close(s); return -1; }
    return s;
}

// Ask an older copy to leave, so loading the payload again replaces it.
static void quit_old_copy(int port)
{
    int s = socket(AF_INET, SOCK_STREAM, 0);
    sockaddr_in a{};
    a.sin_len = sizeof a;
    a.sin_family = AF_INET;
    a.sin_port = htons(port);
    a.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    if (!connect(s, (sockaddr *)&a, sizeof a)) {
        const char *q = "GET /api/quit HTTP/1.1\r\nX-YTM: 1\r\n\r\n";
        send(s, q, strlen(q), 0);
        char b[256];
        recv(s, b, sizeof b, 0);
    }
    close(s);
}

static std::string own_ip()
{
    int s = socket(AF_INET, SOCK_DGRAM, 0);
    sockaddr_in a{};
    a.sin_len = sizeof a;
    a.sin_family = AF_INET;
    a.sin_port = htons(53);
    a.sin_addr.s_addr = inet_addr("8.8.8.8");
    std::string ip = "<PS5-IP>";
    if (!connect(s, (sockaddr *)&a, sizeof a)) {
        sockaddr_in mine{};
        socklen_t n = sizeof mine;
        char text[32];
        if (!getsockname(s, (sockaddr *)&mine, &n) && inet_ntop(AF_INET, &mine.sin_addr, text, sizeof text)) ip = text;
    }
    close(s);
    return ip;
}

extern "C" int card_main(void);
extern "C" volatile int msn_card_ready;

int main()
{
    mkdir("/data/spotifyps5", 0777); // the transport keeps its files here
    mkdir("/data/ytm", 0777);
    int server = listen_on(PORT);
    if (server < 0) {
        quit_old_copy(PORT);
        for (int i = 0; i < 150 && server < 0; i++) { nap(100); server = listen_on(PORT); }
        if (server < 0) { notify("YTune: another copy is already open. Restart the PS5."); return 1; }
    }
    yt::log::open("/data/ytm/ytm.log");
    curl_global_init(CURL_GLOBAL_DEFAULT);
    unlink("/data/spotifyps5/pcm-transport-v12/shuffle.txt");
    unlink(NOW_FILE);
    account_init("/data/ytm/auth.json");
    if (usb_transport_quiesce_previous() != 0) {
        notify("YTune: the previous session was not cleaned up. Restart the PS5.");
        return 1;
    }
    // Only network: the lists load while the menus restart and settle.
    cover::post = [](const std::string &url, const std::string &body) {
        const yt::http::Response r = yt::http::post_json(url, {{"Content-Type", "application/json"}, {"Origin", "https://music.youtube.com"}}, body, 6);
        return r.http_ok() ? r.body : std::string();
    };
    std::thread(card_prefetch).detach();
    // The card goes first: it restarts the menus once, and the sound is set up in the menus afterwards.
    std::thread([] { card_main(); msn_card_ready = 1; }).detach();
    const auto begun = std::chrono::steady_clock::now();
    for (int i = 0; i < 900 && !msn_card_ready; i++) nap(100);
    // The card only needs the lists. A song chosen before the player starts, below, waits for it.
    std::thread([begun] {
        nap(2000);
        for (int i = 0; i < 600 && !prefetched_; i++) nap(100);
        yt::log::line("ready after %ld ms", (long)std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - begun).count());
        notify("YTune: ready");
    }).detach();
    nap(5000); // the sound goes into the menus: let them settle
    std::thread(player).detach();
    std::thread(console_watcher).detach();
    std::thread([] {
        const std::string hsm = "http://127.0.0.1:9797/api/nexfolders";
        const yt::http::Response r = yt::http::get(hsm, {}, 6);
        if (!r.http_ok() || r.body.find("\"wanted\":true") == std::string::npos ||
            r.body.find("\"running\":false") == std::string::npos) return;
        yt::log::line("home screen folders were off: asking HSM to start them");
        yt::http::get(hsm + "/set?on=1", {}, 20);
    }).detach();
    if (access("/data/ytm/auth.json", F_OK) != 0) std::thread([] {
        nap(1500);
        if (!browser_open("http://127.0.0.1:" + std::to_string(PORT) + "/tv"))
            notify("YTune: could not open the browser for the QR code");
    }).detach();
    for (;;) {
        int client = accept(server, nullptr, nullptr);
        if (client >= 0) std::thread(serve, client).detach();
        else nap(50);
    }
}

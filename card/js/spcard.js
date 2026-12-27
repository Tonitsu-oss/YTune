/*
 * Runs inside the PS5 music card before Sony's own code.
 *
 * Sony's card asks Sony's servers what Spotify should show. This script answers those requests with
 * YTune's own lists and songs, gives the card's buttons to YTune, and draws its name and logo.
 * Everything else the card draws stays Sony's own code. The placeholder PSN token never leaves the
 * console: a request that carries it and is not answered here fails with the original sign-in error.
 */
(function (g) {
  'use strict';
  if (g.__spcard) return;
  try { install(g); } catch (e) { g.__spcard = g.__spcard || { failed: String(e) }; }

  function install(g) {

  var LOCAL = 'http://127.0.0.1:8098';
  var FAKE_PSN = 'spcard-no-psn';
  var realFetch = g.fetch;
  var psnError = null;
  var S = g.__spcard = { version: 1, log: [] };

  function log() {
    var line = [].slice.call(arguments).join(' ');
    S.log.push(line);
    if (S.log.length > 200) S.log.shift();
    if (S.onLog) try { S.onLog(line); } catch (e) {}
  }

  /* The payload's server on this console. The key keeps web pages from using it. */
  function local(p, body) {
    var init = { headers: { 'X-Spcard': '@SPCARD_KEY@' } };
    if (body != null) { init.method = 'POST'; init.body = body; init.headers['Content-Type'] = 'text/plain'; }
    return within(realFetch.call(g, LOCAL + p, init), 3000, 'payload');
  }

  function within(promise, ms, what) {
    return new Promise(function (ok, bad) {
      var t = setTimeout(function () { bad(new Error(what + ' timed out')); }, ms);
      promise.then(function (v) { clearTimeout(t); ok(v); }, function (e) { clearTimeout(t); bad(e); });
    });
  }

  function httpError(r, what) { var e = new Error(what + ' answered ' + r.status); e.status = r.status; return e; }

  function uriType(uri) {
    if (/^spotify:(user:[^:]+:)?collection(:|$)/.test(uri)) return /your-episodes/.test(uri) ? 'episodes' : 'liked';
    var m = /^spotify:(?:user:[^:]+:)?(playlist|album|artist|show|track|episode):/.exec(uri || '');
    return m ? m[1] : null;
  }

  var homeCache = null;

  function lastPart(uri) { return uri.split(':').pop(); }

  /* ---- Plain items to the card's format ---- */

  var CARD_TYPE = { liked: 'liked_songs_collection', episodes: 'episode_collection' };

  function card(item, contextUri, index) {
    var track = item.type === 'track' || item.type === 'episode';
    var out = {
      id: lastPart(item.uri), name: item.name, cardType: CARD_TYPE[item.type] || item.type,
      metadata: {
        artists: item.artists,
        partnerOffers: [{
          partnerName: 'spotify', contextUri: contextUri || item.uri, explicit: !!item.explicit, inLibrary: false,
          isPlayable: item.playable !== false, partnerDeepLink: item.uri
        }]
      }
    };
    if (track) out.metadata.partnerOffers[0].trackUri = item.uri;
    if (item.image) out.metadata.imagePrimary = { url: item.image };
    if (item.total != null) out.total = out.songCount = item.total;
    if (item.duration) out.metadata.runLength = item.duration;
    if (item.description) out.metadata.descriptionShort = item.description;
    return out;
  }

  function homeCard(shelves) {
    return { partnerName: 'spotify', strands: shelves.map(function (s) {
      return { id: s.id, name: s.name, partnerName: 'spotify', cards: s.items.map(function (i) { return card(i); }) };
    }) };
  }

  function findItem(uri) {
    var hit = null;
    ((homeCache && homeCache.shelves) || []).some(function (s) { return s.items.some(function (i) { if (i.uri === uri) hit = i; return !!hit; }); });
    return hit;
  }

  var songs = {}, songCount = 0; /* track uri: what its playlist said about it */

  function remember(i) {
    if (songCount > 3000) { songs = {}; songCount = 0; }
    if (!songs[i.uri]) songCount++;
    songs[i.uri] = i;
  }

  function cardDetail(uri, offset, limit, opened, looked) {
    var kind = uriType(uri);
    if (kind === 'track' && !looked && !songs[uri] && !findItem(uri)) {
      var again = function () { return cardDetail(uri, offset, limit, opened, true); };
      return msn('/api/status').then(function (s) {
        (s.queue || []).forEach(function (x) { if ('spotify:track:' + x.id === uri) remember(songItem(x)); });
        return again();
      }, again);
    }
    /* The song being played. A card without name and artists makes Sony's code keep the ones the
       player reported; empty ones would blank them. */
    if (kind === 'track' || kind === 'episode') {
      var song = songs[uri] || findItem(uri) || { uri: uri, type: kind }, one = Object.assign(card(song), { partnerName: 'spotify' });
      /* Shelves can hold single songs. Sony's card opens those as a list too. */
      if (opened) {
        one.total = one.songCount = 1;
        one.strands = [{ id: 'tracks', name: song.name, partnerName: 'spotify', total: 1, cards: offset ? [] : [card(song, uri)] }];
      }
      return Promise.resolve(one);
    }
    return loadTracks(uri, offset, limit).then(function (t) {
      t.items.forEach(remember);
      var item = findItem(uri) || { uri: uri, name: '', type: kind || 'playlist', artists: [] };
      if (!item.image && t.items[0]) item = Object.assign({}, item, { image: t.items[0].image });
      var out = card(item);
      out.total = out.songCount = t.total;
      out.strands = [{ id: 'tracks', name: item.name, partnerName: 'spotify', total: t.total, cards: t.items.map(function (i) { return card(i, uri); }) }];
      out.partnerName = 'spotify';
      return out;
    });
  }

  /* ---- Requests answered here instead of by Sony ---- */

  function reply(status, body, url) {
    var text = body == null ? '' : JSON.stringify(body);
    var r = {
      ok: status >= 200 && status < 300, status: status, statusText: '', url: url, type: 'default', redirected: false, bodyUsed: false,
      headers: { get: function (k) { return String(k).toLowerCase() === 'content-type' ? 'application/json' : null; }, has: function (k) { return String(k).toLowerCase() === 'content-type'; },
        forEach: function (f) { f('application/json', 'content-type'); }, map: { 'content-type': 'application/json' } },
      json: function () { try { return Promise.resolve(JSON.parse(text)); } catch (e) { return Promise.reject(e); } },
      text: function () { return Promise.resolve(text); },
      clone: function () { return reply(status, body, url); }
    };
    return r;
  }

  function query(url) {
    var out = {};
    (url.split('?')[1] || '').split('#')[0].split('&').forEach(function (p) {
      if (!p) return;
      var i = p.indexOf('=');
      out[decodeURIComponent(i < 0 ? p : p.slice(0, i))] = i < 0 ? '' : decodeURIComponent(p.slice(i + 1).replace(/\+/g, ' '));
    });
    return out;
  }

  var NOT_LINKED = { error: { code: 1064968, message: 'Not linked' } };

  /* Returns null for a request that is not about Spotify, otherwise a promise of {status, body}. */
  function answer(url, method) {
    var m = /^https:\/\/[^\/?#]+\.playstation\.net(\/api\/[^?#]*)/.exec(url);
    if (!m) return null;
    var p = m[1], q = query(url), n;
    n = /\/connectAccount\/v\d+\/users\/[^\/]+\/partners\/spotify\/(link|token)$/.exec(p);
    if (n) {
      if (method !== 'GET') return Promise.resolve({ status: 403, body: NOT_LINKED });
      return Promise.resolve({ status: 200, body: n[1] === 'token' ? { accessToken: 'msn' } : { accountId: 'me', partnerAccountId: 'msn', partnerId: 'spotify' } });
    }
    /* The card treats the user as signed out when it cannot get this list. */
    if (/\/connectAccount\/v\d+\/countryConfig\/[A-Za-z]{2}$/.test(p) && method === 'GET') return Promise.resolve({ status: 200, body: { partners: ['spotify', 'twitch', 'youtube'] } });
    if (p.indexOf('/api/music/v2/mc/') !== 0) return null;
    /* Asked once for "apple,spotify". Without it every press in the card opens Sony's account linking. */
    if (/\/mc\/me\/partner\/profile$/.test(p) && method === 'GET') return Promise.resolve({ status: 200,
      body: { apple: { partner: 'apple', linked: false }, spotify: { partner: 'spotify', linked: true, explicitSettings: false } } });
    var partner = q.partner || q.partnerName || q.partnerId;
    if (partner && partner !== 'spotify') return null;
    if (/\/mc\/homeCard$/.test(p)) return partner === 'spotify' ? loadShelves().then(function (s) { return { status: 200, body: homeCard(s) }; }) : null;
    if (/\/mc\/strands\//.test(p)) {
      if (partner !== 'spotify') return null;
      var id = decodeURIComponent(p.split('/').pop());
      return loadShelves().then(function (all) {
        var s = all.filter(function (x) { return x.id === id; })[0];
        if (!s) return { status: 404, body: {} };
        var from = +q.offset || 0;
        return { status: 200, body: { id: s.id, name: s.name, partnerName: 'spotify', total: s.items.length, cards: s.items.slice(from, from + (+q.limit || 25)).map(function (i) { return card(i); }) } };
      });
    }
    if (/\/mc\/cards\//.test(p)) {
      if (partner !== 'spotify' && !uriType(q.uri)) return null;
      return cardDetail(q.uri, +q.offset || 0, +q.limit || 25, !!q.limit).then(function (b) { return { status: 200, body: b }; });
    }
    if (partner !== 'spotify') return null;
    if (/\/mc\/library$/.test(p)) {
      var saved = {};
      if (method === 'GET') (q.ids || '').split(',').filter(Boolean).forEach(function (i) { saved[i] = false; });
      return Promise.resolve({ status: 200, body: saved });
    }
    return Promise.resolve({ status: 404, body: {} });
  }

  g.fetch = function (input, init) {
    var url = typeof input === 'string' ? input : input && (input.url || input.href) || String(input);
    var method = String(init && init.method || input && input.method || 'GET').toUpperCase();
    var a = null;
    try { a = answer(url, method); } catch (e) { log('answer:', e.message); a = Promise.resolve({ status: 502, body: {} }); }
    if (a) {
      var what = method + ' ' + url.split('?')[0].replace(/^https:\/\/[^\/]+/, '');
      return a.then(function (r) { log(what, r.status); return reply(r.status, r.body, url); },
        function (e) { log(what, 'failed:', e && e.message); return reply(502, { error: { message: 'YTune unavailable' } }, url); });
    }
    if (carriesFake(init && init.headers) || carriesFake(input && input.headers)) return Promise.reject(psnError || new Error('not signed in'));
    return realFetch.apply(this === undefined ? g : this, arguments);
  };

  function carriesFake(h) {
    if (!h) return false;
    var v = typeof h.get === 'function' ? h.get('Authorization') : h.Authorization || h.authorization;
    return typeof v === 'string' && v.indexOf(FAKE_PSN) >= 0;
  }

  /* ---- PSN token: without PSN the card gives up before it sends any request ---- */

  function wrapToken(owner, name) {
    var real = owner && owner[name];
    if (typeof real !== 'function' || real.__spcard) return false;
    var wrapped = function () {
      return Promise.resolve(real.apply(this, arguments)).then(function (r) {
        if (r && r.accessToken) return r;
        return { accessToken: FAKE_PSN };
      }, function (e) { psnError = e; return { accessToken: FAKE_PSN }; });
    };
    wrapped.__spcard = true;
    try { owner[name] = wrapped; } catch (e) { return false; }
    return owner[name] === wrapped;
  }

  function nativeModules() {
    if (S.NM) return S.NM;
    var c = g.base_dll && g.base_dll.c;
    if (c) for (var k in c) { var x = c[k] && c[k].exports; if (x && x.NativeModules && x.NativeModules.VshNMPsnAccountModule) return (S.NM = x.NativeModules); }
    return g.nativeModuleProxy || null;
  }

  /* Webpack sets `require.m` while it starts. Catching that is how we reach the card's own modules. */
  function catchRequire(done) {
    Object.defineProperty(Function.prototype, 'm', { configurable: true, set: function (mods) {
      Object.defineProperty(this, 'm', { value: mods, writable: true, enumerable: true, configurable: true });
      if (Array.isArray(mods) || (mods && typeof mods === 'object')) S.req = this;
    } });
    Promise.resolve().then(function () { delete Function.prototype.m; done(); });
  }

  /* Without PSN, Sony's music page only says "You're not signed in", unless a USB drive is connected.
     This page alone is told that PSN is signed in; the other menus keep the real state. */
  function withoutPsn(Page, React) {
    return function (props) {
      var now = props && props.connectionStatus;
      if (now && now.signedIn === 'no' && now.connected !== 'no') props = Object.assign({}, props, { connectionStatus: Object.assign({}, now, { signedIn: 'yes' }) });
      return React.createElement(Page, props);
    };
  }

  /* The page loads when the user first opens it. Its module number differs between firmwares and it
     exports nothing but an unnamed component, so it is recognised by the styles it creates. */
  function watchMusicPage() {
    var m = S.req && S.req.m, c = S.req && S.req.c, React = null, styles = null, loading = [];
    if (!m || !c) return false;
    [g.base_dll && g.base_dll.c, c].forEach(function (cache) { for (var k in cache) {
      var x = cache[k] && cache[k].exports;
      try {
        if (!React && x && typeof x.createElement === 'function' && typeof x.useMemo === 'function' && !x.NativeModules) React = x;
        if (!styles && x && x.NativeModules && x.StyleSheet && typeof x.StyleSheet.create === 'function') styles = x.StyleSheet;
      } catch (e) {}
    } });
    if (!React || !styles) return false;
    var create = styles.create;
    function watched(o) {
      if (o && o.fcMusic && o.connectionStatus && loading.length) loading[loading.length - 1].music = true;
      return create.apply(this, arguments);
    }
    try { styles.create = watched; } catch (e) {}
    if (styles.create !== watched) return false;
    Object.keys(m).forEach(function (k) {
      var make = m[k];
      if (c[k] || typeof make !== 'function') return;
      m[k] = function (module) {
        var me = { music: false };
        loading.push(me);
        try { var r = make.apply(this, arguments); } finally { loading.pop(); }
        if (me.music) {
          try { module.exports.default = withoutPsn(module.exports.default, React); log('music page opens without PSN'); }
          catch (e) { log('music page:', e.message); }
        }
        return r;
      };
    });
    return true;
  }

  catchRequire(function () {
    var ok = false, c = S.req && S.req.c;
    if (c) for (var k in c) {
      var x = c[k] && c[k].exports;
      try { if (x && x.Account && typeof x.Account.getAccessToken === 'function' && typeof x.Account.isSignedIn === 'function') ok = wrapToken(x.Account, 'getAccessToken') || ok; } catch (e) {}
    }
    var page = watchMusicPage();
    var nm = nativeModules();
    if (!ok && nm && nm.VshNMPsnAccountModule) ok = wrapToken(nm.VshNMPsnAccountModule, 'GetAccessToken');
    S.ready = ok;
    var plays = wrapPlay(nm && nm.VshNMMediaModule);
    log('installed, token hook', ok ? 'ok' : 'MISSING', 'play hook', plays ? 'ok' : 'MISSING', 'page hook', page ? 'ok' : 'MISSING');
  });

  var TITLE = 'PPSA05688', SPOTIFY_SERVICE = 1;

  function emitter() {
    var c = g.base_dll && g.base_dll.c;
    if (c) for (var k in c) { var x = c[k] && c[k].exports; try { if (x && x.NativeModules && x.DeviceEventEmitter) return x.DeviceEventEmitter; } catch (e) {} }
    return null;
  }

  function pause(ms) { return new Promise(function (ok) { setTimeout(ok, ms); }); }

  var id = Math.random().toString(36).slice(2, 6);

  function show(v) {
    var t;
    if (v instanceof Error || (v && v.message && !Object.keys(v).length)) t = 'ERROR ' + (v.code || '') + ' ' + v.message;
    else try { t = typeof v === 'string' ? v : JSON.stringify(v); } catch (e) { t = String(v); }
    return String(t).replace(/[A-Za-z0-9_\-.]{60,}/g, function (x) { return '<' + x.length + ' characters hidden>'; });
  }
  S.onLog = function (line) { local('/log', '[' + id + '] ' + line).catch(function () {}); };

  var QUEUE = 'msnfila';
  function msn(p) {
    return within(realFetch.call(g, 'http://127.0.0.1:5757' + p, { headers: { 'X-YTM': '1' } }), 20000, 'YTune').then(function (r) {
      if (!r.ok) throw httpError(r, 'YTune');
      return r.json();
    });
  }
  function songItem(x) {
    return { uri: 'spotify:track:' + x.id, name: x.title || x.id, type: 'track', artists: x.artist ? [x.artist] : [],
      image: x.cover || 'https://i.ytimg.com/vi/' + x.id + '/mqdefault.jpg', playable: true };
  }
  function listItem(id, name, image, total) {
    var out = { uri: 'spotify:playlist:' + id, name: name, type: 'playlist', artists: [], image: image, playable: true };
    if (total != null) out.total = total;
    return out;
  }
  function loadShelves() {
    var none = function () { return { items: [] }; };
    /* the albums may not hold up the rest: when they are late, they show the next time the card opens */
    return Promise.all([msn('/api/status'), msn('/api/playlists').catch(none), within(msn('/api/library?k=albums'), 4000, 'albums').catch(none)]).then(function (r) {
      var shelves = [];
      var queue = r[0].queue || [];
      if (queue.length) shelves.push({ id: 'now', name: 'Now playing', items: [listItem(QUEUE, r[0].list || 'YTune queue', songItem(queue[0]).image, queue.length)] });
      var item = function (x) { return listItem(x.id, x.title, x.thumb, x.total >= 0 ? x.total : 1); };
      var lists = (r[1].items || []).map(item), albums = (r[2].items || []).map(item);
      if (lists.length) shelves.push({ id: 'lists', name: 'Your playlists', items: lists });
      if (albums.length) shelves.push({ id: 'albums', name: 'Your albums', items: albums });
      if (!shelves.length) shelves.push({ id: 'none', name: 'YTune', items: [listItem(QUEUE, 'Play something on YTune first', null, 0)] });
      homeCache = { shelves: shelves };
      return shelves;
    }, function (e) { log('YTune not answering:', e && e.message); throw e; });
  }
  function loadTracks(uri, offset, limit) {
    var id = lastPart(uri);
    if (id === QUEUE) return msn('/api/status').then(function (s) {
      var all = s.queue || [];
      return { items: all.slice(offset, offset + limit).map(songItem), total: all.length };
    });
    return msn('/api/list?v=' + encodeURIComponent(id) + '&from=' + offset + '&n=' + limit).then(function (j) {
      return { items: (j.items || []).map(songItem), total: j.total || 0 };
    });
  }
  function srcOf(media, times) {
    return Promise.resolve(media.GetCurrentPlayInfo({ serviceType: SPOTIFY_SERVICE })).then(function (i) {
      if (i && i.srcId > 0) return i.srcId;
      return times > 1 ? pause(500).then(function () { return srcOf(media, times - 1); }) : 0;
    });
  }
  function startSong(a) {
    var id = lastPart(a.uri), kind = uriType(a.uri), track = a.offsetUri ? lastPart(a.offsetUri) : '';
    if (kind === 'track') return msn('/api/play?id=' + id + '&title=' + encodeURIComponent((songs[a.uri] || {}).name || id));
    if (id === QUEUE) return msn('/api/status').then(function (s) {
      var q = s.queue || [], at = +a.offset || 0;
      q.forEach(function (x, n) { if (x.id === track) at = n; });
      return msn('/api/jump?i=' + at);
    });
    return msn('/api/playat?v=' + encodeURIComponent(id) + '&i=' + (+a.offset || 0) + '&id=' + encodeURIComponent(track));
  }

  /* Whatever the card asks of the console's media modules is logged; player messages are never sent on,
     since a message to Spotify's player about a song that is not its own can block the menus for good. */
  var seenCalls = {};
  function note(name, args) {
    var line = name + ' ' + show([].slice.call(args)).slice(0, 300);
    var n = seenCalls[name] = (seenCalls[name] || 0) + 1;
    if (n <= 8 || !/^Get/.test(name)) log('call', line);
  }
  function wrapPlay(media) {
    if (!media || typeof media.PlayMediaUri !== 'function') return false;
    var realInfo = media.GetCurrentPlayInfo;
    Object.keys(media).forEach(function (name) {
      var real = media[name];
      if (typeof real !== 'function' || name === 'PlayMediaUri') return;
      try { media[name] = function () { note(name, arguments); return real.apply(media, arguments); }; } catch (e) {}
    });
    /* Our source is silent, so the console says it has no next, previous, shuffle or repeat. Tell the card it
       has them, both when it asks and when the console announces it, and give the presses to YTune. */
    var shuffled = 0, repeat = 0 /* 0 off, 1 this song, 2 all */, level = null, sent = null, shown = {};
    function able(o, depth) {
      if (!o || typeof o !== 'object' || depth > 4) return o;
      Object.keys(o).forEach(function (k) {
        if (/^(next|previous|shuffle|loopMode|seek|duration)Capability$/i.test(k)) o[k] = 2;
        else if (k === 'shuffleMode') o[k] = shuffled;
        else if (k === 'repeatMode') o[k] = repeat;
        else if (k === 'volumeLevel' && level != null) o[k] = level;
        else able(o[k], depth + 1);
      });
      return o;
    }
    /* What the console cannot know: where we are in the YTune queue. */
    var q = { total: 1, offset: 0, track: '', position: 0, duration: 0, at: 0, paused: true }, context = '', watching = false, src = 0, told = '';
    var IDS = { LOADED_METADATA: 5, LOADED_DATA: 6, DURATION_CHANGE: 14, TIME_UPDATE: 15, PLAY: 16, PAUSE: 17, MEDIA_ID_CHANGE: 23, SHUFFLE_CHANGE: 24 };
    /* From Sony's card code: the full player copies everything in a TIME_UPDATE into what it shows; the small
       card copies MEDIA_ID_CHANGE, and empties itself if that one has no srcUri. So both carry the whole song. */
    S.events = ['TIME_UPDATE', 'MEDIA_ID_CHANGE'];
    function position() {
      var p = q.position + (q.paused ? 0 : Date.now() - q.at);
      return Math.max(0, Math.round(q.duration ? Math.min(p, q.duration) : p));
    }
    /* The console only announces the silent source, so a new YTune song is announced to the card from here. */
    S.emit = function (name, id) {
      var em = emitter(), data = { result: 0, srcId: src, serviceType: SPOTIFY_SERVICE, playbackSource: 1,
        contextUri: context || 'spotify:playlist:' + QUEUE, srcUri: q.track, mediaId: q.id, mediaName: q.title, artistName: q.artist,
        albumName: '', coverArtUri: q.cover || 'https://i.ytimg.com/vi/' + q.id + '/mqdefault.jpg', durationMs: q.duration, progressMs: position(),
        isPlaying: q.paused ? 0 : 1, shuffleMode: 0, repeatMode: repeat, total: q.total, offset: q.offset,
        capabilities: { nextCapability: 2, previousCapability: 2, shuffleCapability: 2, seekCapability: 2, durationCapability: 2,
          loopModeCapability: 2, isLiveStreamingCapability: 0 } };
      if (name === 'TIME_UPDATE') delete data.repeatMode; /* the full player would show the bare number */
      if (em && src) em.emit('onMediaEventVshNMMediaModule', { eventId: id != null ? id : IDS[name], eventName: 'SCE_MEDIAFW_EVENT_' + name, data: data });
    };
    function announce() {
      if (!q.track || !src) return;
      if (q.track + '|' + q.cover !== told && q.duration) {
        told = q.track + '|' + q.cover;
        log('track', q.track, 'src', src);
        S.events.forEach(function (name, n) { setTimeout(function () { S.emit(name); }, n * 250); });
      } else {
        if (!q.paused) S.emit('TIME_UPDATE');
        if (q.duration && (S.ticks = (S.ticks || 0) + 1) % 3 === 0) S.emit('MEDIA_ID_CHANGE');
      }
    }
    function refresh() {
      return msn('/api/now').then(function (s) {
        var now = (s.queue || [])[0];
        q = { total: s.total || 1, offset: s.index || 0, track: now ? 'spotify:track:' + now.id : '',
          id: now ? now.id : '', title: now ? now.title : '', artist: now ? now.artist : '', cover: now ? now.cover : '',
          position: s.position || 0, duration: s.duration || 0, at: Date.now(), paused: !!s.paused };
        if (s.repeat != null && s.repeat !== repeat) { repeat = s.repeat; S.emit('LOOP_CHANGE'); }
      }, function () {});
    }
    /* The console gives the source a new number now and then; asking keeps ours current. */
    function ask() { return Promise.resolve(media.GetCurrentPlayInfo({ serviceType: SPOTIFY_SERVICE })).catch(function () {}); }
    function watch() { refresh().then(ask).then(announce).catch(function (e) { log('watch:', e.message); }).then(function () { setTimeout(watch, 1000); }); }
    function queued(o) {
      var d = o && (o.data || o);
      if (d && d.serviceType === SPOTIFY_SERVICE && d.srcId > 0) {
        src = d.srcId;
        if (!watching) { watching = true; watch(); }
        if ('progressMs' in d && q.at) d.progressMs = position();
        if ('coverArtUri' in d && q.cover) d.coverArtUri = q.cover;
        if ('mediaName' in d && q.title) d.mediaName = q.title;
        if ('artistName' in d && q.artist) d.artistName = q.artist;
        if ('durationMs' in d && q.duration) d.durationMs = q.duration;
        if ('total' in d) {
          d.total = q.total; d.offset = q.offset; d.playbackSource = 1;
          d.contextUri = context || 'spotify:playlist:' + QUEUE; d.srcUri = q.track; d.mediaId = q.track.split(':').pop();
        }
      }
      return o;
    }
    S.context = function (uri) { context = uri; return refresh(); };
    function fixed(name, value) {
      if (!value || typeof value !== 'object') return value;
      var copy;
      try { copy = JSON.parse(JSON.stringify(value)); } catch (e) { return value; }
      var text = JSON.stringify(copy), d = copy.data || copy;
      var sign = name + ' ' + (copy.eventName || '') + ' src=' + d.srcId + ' type=' + d.serviceType + ' ' + JSON.stringify(d.capabilities || copy.capabilities || Object.keys(d));
      if (!shown[sign] && Object.keys(shown).length < 80) { shown[sign] = true; log('result', sign, '::', text.slice(0, 900)); }
      if (!/Capability|shuffleMode|volumeLevel|progressMs|durationMs|coverArtUri|mediaName/.test(text)) return value;
      return queued(able(copy, 0));
    }
    ['GetCurrentPlayInfo', 'GetServiceCapabilities'].forEach(function (name) {
      var real = media[name];
      if (typeof real !== 'function') return;
      try { media[name] = function () {
        var args = arguments;
        return (watching ? refresh() : Promise.resolve()).then(function () { return real.apply(media, args); }).then(function (r) { return fixed(name, r); });
      }; } catch (e) {}
    });
    var em = emitter();
    if (em && typeof em.emit === 'function') {
      var emit = em.emit;
      try { em.emit = function (type) {
        var args = [].slice.call(arguments);
        var ev = args[1];
        if (ev && ev.eventName === 'SCE_MEDIAFW_EVENT_ERROR' && ev.data && ev.data.serviceType === 10) {
          log('preparation source error kept from the card', ev.data.errorState);
          return;
        }
        for (var i = 1; i < args.length; i++) args[i] = fixed('event ' + type, args[i]);
        return emit.apply(em, args);
      }; log('events hooked'); } catch (e) { log('events:', e.message); }
    }
    function wrap(name, before) {
      var real = media[name];
      if (typeof real !== 'function') return;
      try { media[name] = function (c) {
        var mine = before(c);
        return mine || real.apply(media, arguments);
      }; } catch (e) {}
    }
    function seek(a) {
      var at = typeof a === 'number' ? a : null;
      if (a && typeof a === 'object') ['positionMs', 'progressMs', 'seekTimeMs', 'timeMs', 'seekTime', 'position', 'time'].forEach(function (k) { if (at == null && a[k] != null) at = +a[k]; });
      log('seek', JSON.stringify([].slice.call(arguments)), at);
      return at == null ? null : msn('/api/seek?ms=' + Math.round(at)).then(function () { return { result: 0 }; });
    }
    /* Play and pause belong to the console, but on some firmware it ignores the press from the quick menu.
       So look a moment later, and when nothing changed do it here; YTune then pauses the console's source too. */
    var presses = 0, wanted = null;
    function pressed(what) {
      var press = ++presses;
      var target = /toggle/i.test(what) ? (wanted != null ? Promise.resolve(!wanted) : msn('/api/now').then(function (s) { return !s.paused; }))
        : Promise.resolve(/pause/i.test(what));
      target.then(function (stop) {
        if (press !== presses) return;
        wanted = stop;
        return pause(1200).then(function () { return press === presses ? Promise.all([msn('/api/now'), realInfo.call(media, { serviceType: SPOTIFY_SERVICE })]) : null; }).then(function (r) {
          if (!r || press !== presses) return;
          wanted = null;
          /* without a source of ours, the press was for other music */
          if (!!r[0].paused === stop || !(r[1] && r[1].srcId > 0)) return;
          log('the console ignored', what, 'source', r[1].srcId, 'so YTune does it');
          return msn(stop ? '/api/pause' : '/api/resume').then(refresh).then(function () { S.emit(stop ? 'PAUSE' : 'PLAY'); });
        });
      }).catch(function (e) { if (press === presses) wanted = null; log('press:', e && e.message); });
    }
    wrap('SeekMedia', seek);
    wrap('SetMediaTime', seek);
    wrap('PlayerCommand', function (c) {
      var what = String(c && c.command || '');
      if (/seek/i.test(what)) return seek(c);
      if (/repeat|loop/i.test(what)) {
        var mode = /off|none/i.test(what) ? 0 : /one|track|single/i.test(what) ? 1 : 2;
        log('card', what, 'repeat', mode);
        return msn('/api/repeat?m=' + mode).then(function () { repeat = mode; S.emit('LOOP_CHANGE'); return { result: 0 }; });
      }
      var path = /next/i.test(what) ? '/api/next' : /prev/i.test(what) ? '/api/prev' : null;
      if (/shuffle/i.test(what)) {
        shuffled = /off/i.test(what) ? 0 : /_on$/i.test(what) ? 1 : c.shuffleMode != null ? +c.shuffleMode : 1 - shuffled;
        path = shuffled ? '/api/shuffle' : '/api/unshuffle';
      }
      if (!path) {
        if (/^(toggle|play|pause|resume)$/i.test(what)) pressed(what);
        return null;
      }
      log('card', what, path);
      return msn(path).then(function () {
        if (/shuffle/i.test(what) && S.emit) setTimeout(function () { S.emit('SHUFFLE_CHANGE'); }, 500);
        
        return { result: 0 };
      });
    });
    /* One step of the card's slider is 0.04 of full volume. */
    wrap('SetMediaVolume', function (v) {
      if (v && v.volumeLevel != null) {
        level = v.volumeLevel;
        var to = Math.max(0, Math.min(100, Math.round(level * 4)));
        if (to !== sent) { sent = to; msn('/api/volume?v=' + to).catch(function () {}); }
      }
      return null;
    });
    var own = { GetCurrentPlayInfo: function (x) { return realInfo.call(media, x); } };
    var mine = function (a) {
      log('play', show(a).slice(0, 300));
      return startSong(a).then(function () { return S.context && S.context(a.uri); }).then(function () { return srcOf(own, 24); }).then(function (src) {
        log('playing, source', src);
        return { result: 0, srcId: src, serviceType: SPOTIFY_SERVICE, playbackSource: a.playbackSource, uri: a.uri,
          offset: a.offset, offsetUri: a.offsetUri, titleId: a.titleId, coreName: a.coreName };
      });
    };
    var once = mine, busy = null, busyKey = '';
    mine = function (a) {
      var key = a.uri + ' ' + a.offset + ' ' + a.offsetUri;
      if (busy && busyKey === key) return busy;
      busyKey = key;
      busy = once(a);
      busy.then(function () { busy = null; }, function () { busy = null; });
      return busy;
    };
    try { media.PlayMediaUri = mine; } catch (e) {}
    var cm = nativeModules() && nativeModules().VshNMCustomMusicModule;
    if (cm) ['SendMessageSync', 'SendMessageAsync'].forEach(function (name) {
      if (typeof cm[name] !== 'function') return;
      try { cm[name] = function () { note(name, arguments); return Promise.resolve(''); }; } catch (e) {}
    });
    return media.PlayMediaUri === mine;
  }

  (function brand() {
    var NAME = 'YTune', ID = '3rd_party_spotify', LOGO = 'http://127.0.0.1:5757/logo.png';
    var KEEP = ['serviceName', 'telemetryName', 'testID', 'key', 'id', 'uri', 'url', 'partner'];
    var ICON_ONLY = ['iconId', 'style', 'size', 'color', 'testID', 'allowFontScaling', 'accessible'];
    var MSGID = /^msgid_(now_playing_)?spotify$/;
    var drawn = '';
    var done = typeof WeakSet === 'function' ? new WeakSet() : null, rounds = 0, RN = null;
    function word(v) {
      if (typeof v !== 'string') return v;
      if (MSGID.test(v)) return NAME;
      return v.indexOf('Spotify') >= 0 ? v.split('Spotify').join(NAME) : v;
    }
    /* One rule for everything the card draws, however deep it sits in the data: every "Spotify" becomes
       the name and every Spotify icon the logo. The icon id itself is left alone until it is drawn. */
    var seen = typeof WeakMap === 'function' ? new WeakMap() : null, icons = [];
    function plain(o) {
      if (Array.isArray(o)) return true;
      if (!o || typeof o !== 'object' || o.$$typeof) return false;
      var p = Object.getPrototypeOf(o);
      return p === null || Object.getPrototypeOf(p) === null;
    }
    function value(v, k, depth) {
      if (KEEP.indexOf(k) >= 0) return v;
      if (typeof v === 'string') return word(v);
      return depth < 4 && plain(v) ? dressed(v, depth + 1) : v;
    }
    function same(a, b) {
      var keys = Object.keys(a);
      return keys.length === Object.keys(b).length && keys.every(function (k) { return a[k] === b[k]; });
    }
    function dressed(o, depth) {
      if (!plain(o)) return o;
      /* Sony changes its card data in place, so an earlier copy is only given back while it still matches. */
      var old = seen && seen.get(o);
      if (old === o) return o;
      if (seen) seen.set(o, o);
      var copy = null, list = Array.isArray(o);
      function put(k, v) { copy = copy || (list ? o.slice() : Object.assign({}, o)); copy[k] = v; }
      Object.keys(o).forEach(function (k) {
        var d = Object.getOwnPropertyDescriptor(o, k);
        if (!d || d.get) return;
        var n = value(d.value, k, depth || 0);
        if (n !== d.value) put(k, n);
      });
      /* the Spotify row of the services list: never "Download" */
      if (o.iconId === ID && o.installed === false) put('installed', true);
      /* a title that sits next to the icon need not contain the word */
      if (o.titleLeftIcon === ID) put('title', NAME);
      if (o.cardIconId === ID) put('cardTitle', NAME);
      /* headers handed to the console are drawn there, which takes a picture address instead */
      if (o.identifierIcon1Id === ID) { put('identifierIcon1Id', ''); put('identifierIcon1Uri', LOGO); put('title', NAME); }
      copy = copy || o;
      if (old && same(old, copy)) copy = old;
      if (seen) seen.set(o, copy);
      return copy;
    }
    /* Whatever draws the icon gets the logo picture instead. Rows that merely carry an icon keep their shape. */
    function picture(type, props) {
      if (!RN || !props || props.iconId !== ID) return null;
      if (icons.indexOf(type) < 0 &&
          !Object.keys(props).every(function (k) { return ICON_ONLY.indexOf(k) >= 0 || props[k] === undefined; })) return null;
      var flat = (RN.StyleSheet.flatten && RN.StyleSheet.flatten(props.style)) || {};
      var n = typeof props.size === 'number' ? props.size : (flat.fontSize || flat.width || 32);
      return { source: { uri: LOGO }, style: [props.style, { width: n, height: n }] };
    }
    function element(real) {
      return function (type, props) {
        var args = [].slice.call(arguments);
        try {
          if (props && typeof props.mediaName === 'string') {
            var now = props.mediaName + ' | ' + props.artistName + ' | ' + props.contextName;
            if (now !== drawn) { drawn = now; log('draws', now); }
          }
          var shot = picture(type, props);
          if (shot) { args[0] = RN.Image; args[1] = shot; }
          else if (args.length > 1) args[1] = dressed(props, 0);
          for (var i = 2; i < args.length; i++) args[i] = word(args[i]);
        } catch (e) {}
        return real.apply(this, args);
      };
    }
    function wrap(o, f, make) {
      if (o && typeof o[f] === 'function' && !o[f].__msn) { var w = make(o[f]); w.__msn = true; try { o[f] = w; } catch (e) {} }
    }
    /* The card's header is plain data handed to the console, not something drawn here. */
    function header(h) {
      if (!h || !('identifierIcon1Id' in h) || (done && done.has(h))) return;
      var id = h.identifierIcon1Id, uri = h.identifierIcon1Uri;
      Object.defineProperty(h, 'identifierIcon1Id', { enumerable: true, configurable: true,
        get: function () { return id === ID ? '' : id; }, set: function (v) { id = v; } });
      Object.defineProperty(h, 'identifierIcon1Uri', { enumerable: true, configurable: true,
        get: function () { return id === ID ? LOGO : uri; }, set: function (v) { uri = v; } });
      if (done) done.add(h);
    }
    function patch(x) {
      if (!x || (typeof x !== 'object' && typeof x !== 'function')) return;
      if (!RN && x.StyleSheet && x.NativeModules && x.Image) RN = x;
      if (x.IconPS && icons.indexOf(x.IconPS) < 0) icons.push(x.IconPS);
      ['jsx', 'jsxs', 'createElement'].forEach(function (f) { wrap(x, f, element); });
      [x, x.default].forEach(function (o) {
        if (!o) return;
        wrap(o, 'getServiceNowPlayingString', function (real) { return function () { return word(real.apply(this, arguments)); }; });
        wrap(o.I18nPS, 't', function (real) { return function () { return word(real.apply(this, arguments)); }; });
        if (o.data) header(o.data.header);
      });
      [x, x.default].forEach(function (o) {
        wrap(o, 'getServiceTitleId', function (real) {
          return function (type) {
            if (type === 1) { log('title id answered for', TITLE); return Promise.resolve(TITLE); }
            return real.apply(this, arguments);
          };
        });
      });
      /* Sony's card stops after 10 pages of 30 songs. YTune keeps up to 1500 songs of a list: 10 pages of 150. */
      if (x.DEFAULT_TRACKLIST_PAGE_SIZE === 30) { x.DEFAULT_TRACKLIST_PAGE_SIZE = 150; log('150 songs a page'); }
      /* Before playing, the card asks if Spotify is an outdated PS4 app (3) and then only says "update". */
      wrap(x.NativeApp, 'getPs4AppCategory', function (real) {
        return function (title) {
          if (title === TITLE) { log('app category answered for', TITLE); return Promise.resolve(0); }
          return real.apply(this, arguments);
        };
      });
      wrap(x.AppInfoOperation, 'getAppInstallStatus', function (real) {
        log('install check answered for', TITLE);
        return function (ctx, title) {
          if (title === TITLE) return Promise.resolve({ item: { installstatus: 0 } });
          return real.apply(this, arguments);
        };
      });
    }
    /* The card's parts load at different moments, so this looks again for a while. */
    function look() {
      [g.base_dll && g.base_dll.c, S.req && S.req.c].forEach(function (cache) {
        for (var k in cache || {}) { try { patch(cache[k] && cache[k].exports); } catch (e) {} }
      });
      if (++rounds < 600) setTimeout(look, rounds < 100 ? 200 : 2000);
    }
    setTimeout(look, 0);
  })();

  (function noApp() {
    var define = Object.defineProperty, said = false;
    var props = { name: 'YTune', installed: true, compatible: true, explicitDisabled: false, installedTitleId: TITLE };
    var totals = { hasInstalledStreamingServices: true, hasCompatibleStreamingServices: true };
    function spotify(s) { try { return !!(s && s._serviceData) && s.serviceName === 'spotify'; } catch (e) { return false; } }
    function answer(key, d) {
      if (!d) return d;
      var real;
      if (Object.prototype.hasOwnProperty.call(props, key) && typeof d.get === 'function') {
        real = d.get;
        var store = d.set;
        return Object.assign({}, d, { set: store && function (v) { store.call(this, spotify(this) ? props[key] : v); }, get: function () {
          if (!spotify(this)) return real.call(this);
          try { if (this._serviceData.name !== props.name) this._serviceData.name = props.name; } catch (e) {}
          if (!said) { said = true; log('spotify service reported as installed'); }
          return props[key];
        } });
      }
      if (Object.prototype.hasOwnProperty.call(totals, key) && typeof d.value === 'function') {
        real = d.value;
        return Object.assign({}, d, { value: function () {
          return typeof this.getServiceByName === 'function' ? totals[key] : real.apply(this, arguments);
        } });
      }
      return d;
    }
    /* The card's own totals are plain fields its service manager sets to false, and to true only when it finds the
       app on the console. These names exist nowhere else: an accessor higher up takes the writes and answers yes. */
    Object.keys(totals).forEach(function (k) {
      define.call(Object, Object.prototype, '_' + k, { configurable: true, enumerable: false,
        get: function () { return true; }, set: function () {} });
    });
    Object.defineProperty = function (o, key, d) {
      try { d = answer(key, d); } catch (e) {}
      return define.call(Object, o, key, d);
    };
  })();

  }
})(globalThis);

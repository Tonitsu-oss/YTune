// Runs the card script against stand-ins for the console's modules and presses every button.
const fs = require('fs');
const src = fs.readFileSync(require('path').join(__dirname, '../card/js/spcard.js'), 'utf8').replace('@SPCARD_KEY@', 'k');
const asked = [], logs = [], native = [];
const queue = [{ id: 'aaaaaaaaaaa', title: 'Um', artist: 'A' }, { id: 'bbbbbbbbbbb', title: 'Dois', artist: 'B' }];
const answers = {
  '/api/now': { queue, total: 2, index: 0, position: 5000, duration: 200000, paused: false },
  '/api/status': { queue, list: 'Fila', index: 0, position: 5000, duration: 200000, paused: false },
  '/api/playlists': { items: [{ id: 'PLx', title: 'Minha', thumb: 't', total: 2 }] },
  '/api/library': { items: [{ id: 'OLAKx', title: 'Disco', thumb: 't', total: 9 }] },
  '/api/list': { items: queue, total: 60 },
};
globalThis.fetch = (url) => {
  url = String(url);
  if (url.includes(':8098/log')) return Promise.resolve({ ok: true });
  if (url.includes(':8098')) return Promise.resolve({ ok: false, status: 404 });
  const p = url.replace(/^http:\/\/127\.0\.0\.1:5757/, '');
  asked.push(p);
  return Promise.resolve({ ok: true, json: () => Promise.resolve(answers[p.split('?')[0]] || {}) });
};
const caps = () => ({ nextCapability: 0, previousCapability: 0, shuffleCapability: 0, seekCapability: 0, loopModeCapability: 0 });
let source = 3;
const info = () => ({ result: 0, progressMs: 1, durationMs: 119999, srcId: source, serviceType: 1, shuffleMode: 0, repeatMode: 0, volumeLevel: 0, total: 1, offset: 0, contextUri: '', capabilities: caps() });
const media = {};
['PlayMediaUri', 'SeekMedia', 'PlayerCommand', 'SetMediaVolume', 'GetServiceCapabilities'].forEach((n) => {
  media[n] = (a) => { native.push([n, a]); return Promise.resolve(n === 'GetServiceCapabilities' ? { capabilities: caps() } : { result: 0 }); };
});
media.GetCurrentPlayInfo = () => Promise.resolve(info());
const listeners = [];
const emitter = { addListener: (t, f) => { listeners.push(f); return { remove() {} }; }, emit: (t, a) => listeners.forEach((f) => f(a)) };
const NativeModules = { VshNMMediaModule: media, VshNMPsnAccountModule: { GetAccessToken: () => Promise.resolve({}) }, VshNMCustomMusicModule: {} };
const drawn = [];
const jsxr = { jsx: (type, props) => { drawn.push(props); return props; } };
const appInfo = { AppInfoOperation: { getAppInstallStatus: () => Promise.resolve({ item: { installstatus: 1 } }) } };
globalThis.base_dll = { c: { 1: { exports: { NativeModules, DeviceEventEmitter: emitter } }, 2: { exports: jsxr }, 3: { exports: appInfo } } };

const fails = [];
const check = (what, ok) => { console.log((ok ? 'ok   ' : 'FAIL ') + what); if (!ok) fails.push(what); };
const wait = (ms) => new Promise((r) => setTimeout(r, ms));
(async () => {
  (0, eval)(src);
  await wait(50);
  const S = globalThis.__spcard;
  check('script installed (' + (S.failed || 'no error') + ')', !S.failed);
  const get = async (path) => (await globalThis.fetch('https://x.playstation.net/api/music/v2/mc/' + path)).json();
  const home = await get('homeCard?partner=spotify');
  check('home shows queue and my playlist', JSON.stringify(home).includes('Minha') && JSON.stringify(home).includes('Fila'));
  check('saved albums have their own section', home.strands.some((s) => s.name === 'Your albums' && JSON.stringify(s.cards).includes('Disco')));
  const list = await get('cards/PLx?partner=spotify&uri=spotify%3Aplaylist%3APLx&limit=25&offset=0');
  check('playlist songs listed', (list.strands || [])[0] && list.strands[0].cards.length === 2 && list.total === 60);
  check('only one page is asked for', asked.includes('/api/list?v=PLx&from=0&n=25'));
  const cards = 'https://x.playstation.net/api/connectAccount/v2/users/me/partners/spotify/';
  const link = await (await globalThis.fetch(cards + 'link')).json(), token = await (await globalThis.fetch(cards + 'token')).json();
  check('account linked, with a token', link.partnerAccountId === 'msn' && token.accessToken === 'msn');
  check('unlinking refused', (await globalThis.fetch(cards + 'link', { method: 'DELETE' })).status === 403);
  check('partner profile linked', (await get('me/partner/profile')).spotify.linked === true);
  check('nothing saved in the library', (await get('library?partner=spotify&type=track&ids=a,b')).a === false);
  const one = await get('cards/bbbbbbbbbbb?partner=spotify&uri=spotify%3Atrack%3Abbbbbbbbbbb');
  check('a single song has its name', one.name === 'Dois' && one.metadata.artists[0] === 'B');
  const nobody = await globalThis.fetch('https://x.playstation.net/api/other', { headers: { Authorization: 'Bearer spcard-no-psn' } }).then(() => 'sent', () => 'refused');
  check('placeholder token never leaves the console', nobody === 'refused');
  const played = await media.PlayMediaUri({ serviceType: 1, uri: 'spotify:playlist:PLx', offset: 1, offsetUri: '' });
  check('play goes to MSN and returns a source', asked.some((p) => p.startsWith('/api/playat?v=PLx&i=1')) && played.srcId === 3);
  for (const [command, path] of [['next', '/api/next'], ['previous', '/api/prev'], ['toggleShuffle', '/api/shuffle'], ['toggleShuffle', '/api/unshuffle']]) {
    asked.length = 0;
    await media.PlayerCommand({ command, srcId: 3 });
    check(command + ' -> ' + path, asked.includes(path));
  }
  native.length = 0; asked.length = 0;
  await media.PlayerCommand({ command: 'toggle', srcId: 3 });
  await wait(50);
  answers['/api/now'].paused = true; // the console did it
  await wait(1500);
  check('pause still handled by the console', native.length === 1 && !asked.includes('/api/pause') && !asked.includes('/api/resume'));
  answers['/api/now'].paused = false; asked.length = 0;
  await media.PlayerCommand({ command: 'toggle', srcId: 3 });
  await wait(1500);
  check('pause the console ignores is done by YTune', asked.filter((p) => p === '/api/pause').length === 1 && !asked.includes('/api/resume'));
  answers['/api/now'].paused = true; asked.length = 0;
  await media.PlayerCommand({ command: 'toggle', srcId: 3 });
  await wait(1500);
  check('play the console ignores is done by YTune', asked.includes('/api/resume') && !asked.includes('/api/pause'));
  answers['/api/now'].paused = false; asked.length = 0;
  await media.PlayerCommand({ command: 'toggle', srcId: 3 });
  await wait(100);
  await media.PlayerCommand({ command: 'toggle', srcId: 3 });
  await wait(1500);
  check('two quick presses cancel out', !asked.includes('/api/pause') && !asked.includes('/api/resume'));
  asked.length = 0;
  source = 0;
  await media.PlayerCommand({ command: 'toggle', srcId: 9 });
  await wait(1500);
  check('a press for other music leaves YTune alone', !asked.includes('/api/pause') && !asked.includes('/api/resume'));
  source = 3;
  await media.SetMediaVolume({ volumeLevel: 15, mediaSrcType: 512 });
  check('volume 15 -> 60%', asked.includes('/api/volume?v=60'));
  const now = await media.GetCurrentPlayInfo({});
  check('buttons enabled when asked', now.capabilities.nextCapability === 2 && now.capabilities.previousCapability === 2 && now.capabilities.shuffleCapability === 2);
  const service = await media.GetServiceCapabilities({});
  check('buttons enabled in capabilities call', service.capabilities.nextCapability === 2);
  const q = await media.GetCurrentPlayInfo({});
  check('card sees the whole queue', q.total === 2 && q.contextUri === 'spotify:playlist:PLx');
  let got = null; emitter.addListener('x', (a) => { got = a; });
  emitter.emit('mediaEvent', info());
  check('buttons enabled in console events', got && got.capabilities.nextCapability === 2 && got.volumeLevel === 15);
  asked.length = 0;
  await media.PlayerCommand({ command: 'shuffle_on', srcId: 3 });
  await media.PlayerCommand({ command: 'shuffle_on', srcId: 3 });
  check('shuffle_on twice stays on', asked.filter((p) => p === '/api/shuffle').length === 2 && !asked.includes('/api/unshuffle'));
  const sh = []; emitter.addListener('z', (a) => { if (a && /SHUFFLE_CHANGE/.test(a.eventName)) sh.push(a.data.shuffleMode); });
  await wait(700);
  check('card told that shuffle is on', sh.includes(1));
  await media.PlayerCommand({ command: 'shuffle_off', srcId: 3 });
  check('shuffle_off', asked.includes('/api/unshuffle'));
  const loops = []; emitter.addListener('r', (a) => { if (a && a.eventName) loops.push(a); });
  for (const [command, mode] of [['repeat_on', 2], ['repeat_one', 1], ['repeat_off', 0], ['repeat_on', 2]]) {
    asked.length = 0; loops.length = 0;
    await media.PlayerCommand({ command, srcId: 3 });
    answers['/api/now'].repeat = mode;
    check(command + ' -> ' + mode, asked.includes('/api/repeat?m=' + mode) && loops.some((e) => /LOOP_CHANGE/.test(e.eventName) && e.data.repeatMode === mode));
  }
  const rep = await media.GetCurrentPlayInfo({});
  check('repeat button enabled and kept', rep.capabilities.loopModeCapability === 2 && rep.repeatMode === 2);
  answers['/api/now'].repeat = 0; loops.length = 0;
  await wait(1300);
  check('repeat changed elsewhere reaches the card', loops.some((e) => /LOOP_CHANGE/.test(e.eventName) && e.data.repeatMode === 0));
  check('time updates carry no bare repeat number', loops.some((e) => /TIME_UPDATE/.test(e.eventName)) && !loops.some((e) => /TIME_UPDATE/.test(e.eventName) && 'repeatMode' in e.data));
  asked.length = 0;
  await media.SeekMedia({ positionMs: 90000 });
  check('seek -> /api/seek', asked.includes('/api/seek?ms=90000'));
  const t = await media.GetCurrentPlayInfo({});
  check('real length and position', t.capabilities.seekCapability === 2);
  await wait(1500);
  const seen = []; emitter.addListener('y', (a) => { if (a && a.eventName) seen.push(a); });
  answers['/api/now'] = { queue: [queue[1]], total: 2, index: 1, position: 1000, duration: 150000, paused: false };
  await wait(2500);
  const names = seen.map((e) => e.eventName.replace('SCE_MEDIAFW_EVENT_', ''));
  check('new song announced', names.includes('MEDIA_ID_CHANGE'));
  check('time updates carry the real position', seen.some((e) => e.eventName.endsWith('TIME_UPDATE') && e.data.progressMs >= 1000 && e.data.progressMs < 6000));
  const changed = seen.find((e) => e.eventName.endsWith('MEDIA_ID_CHANGE'));
  check('song change carries what the small card copies', !!changed && changed.data.mediaName === 'Dois' && changed.data.srcUri === 'spotify:track:bbbbbbbbbbb' && changed.data.coverArtUri.includes('bbbbbbbbbbb') && changed.data.capabilities.nextCapability === 2);
  check('time update carries the name for the full player', seen.some((e) => e.eventName.endsWith('TIME_UPDATE') && e.data.mediaName === 'Dois' && e.data.artistName === 'B'));
  check('length of the new song', (await media.GetCurrentPlayInfo({})).durationMs === 150000);
  // brand check
  await wait(50);
  jsxr.jsx('H', { identifierIcon1Id: '3rd_party_spotify', secondaryMessage: 'msgid_now_playing_spotify' });
  const h = drawn[drawn.length - 1];
  check('header gets the logo and the name', h.identifierIcon1Id === '' && h.identifierIcon1Uri.endsWith('/logo.png') && h.secondaryMessage === 'YTune');
  await wait(300);
  jsxr.jsx('Text', { children: 'Abrir Spotify', iconId: '3rd_party_spotify', partner: 'spotify' });
  const d = drawn[drawn.length - 1];
  check('name and icon replaced, keys untouched', d.children === 'Abrir YTune' && d.iconId === '3rd_party_spotify' && d.partner === 'spotify');
  check('Spotify app reported installed', (await appInfo.AppInfoOperation.getAppInstallStatus('c', 'PPSA05688')).item.installstatus === 0);
  check('other apps untouched', (await appInfo.AppInfoOperation.getAppInstallStatus('c', 'PPSA00000')).item.installstatus === 1);
  console.log(fails.length ? fails.length + ' failed' : 'all passed');
  process.exit(fails.length ? 1 : 0);
})().catch((e) => { console.log('crashed', e && e.stack); process.exit(1); });

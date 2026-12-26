"""Run the branding block against a fake React runtime."""
import re, subprocess

from pathlib import Path
src = (Path(__file__).parent.parent / "card/js/spcard.js").read_text(encoding="utf-8")
block = re.search(r"  \(function brand\(\) \{.*?\n  \}\)\(\);\n", src, re.S).group(0)
js = r"""
var assert = require('assert');
var made = [];
function jsx(type, props) { made.push([type, props]); return props; }
var IconPS = function () {}, Header = function () {}, Row = function () {};
var rn = { StyleSheet: { flatten: function (s) { return s || {}; } }, NativeModules: {}, Image: function Image() {} };
var runtime = { jsx: jsx }, ui = { IconPS: IconPS };
var app = { NativeApp: { getPs4AppCategory: function () { return 3; } } };
var pages = { DEFAULT_TRACKLIST_PAGE_SIZE: 30 };
var g = { base_dll: { c: { e: { exports: pages }, d: { exports: app }, a: { exports: rn }, b: { exports: runtime }, c: { exports: ui } } } };
var S = {}, TITLE = 'x', log = function () {};
var timers = [];
global.setTimeout = function (f, ms) { if (!ms) timers.push(f); };
""" + block + r"""
timers.forEach(function (f) { f(); });
var ID = '3rd_party_spotify';
var h = runtime.jsx(Header, { title: 'Anything', titleLeftIcon: ID });
assert.strictEqual(h.title, 'YTune'); assert.strictEqual(h.titleLeftIcon, ID);
runtime.jsx(IconPS, { iconId: ID, testID: 'fc-header-icon', style: { width: 40 }, extra: 1 });
var last = made[made.length - 1];
assert.strictEqual(last[0], rn.Image); assert.ok(last[1].source.uri.indexOf('/logo.png') > 0);
runtime.jsx(Row, { iconId: ID, title: 'Spotify', onPress: 1 });
assert.strictEqual(made[made.length - 1][0], Row); assert.strictEqual(made[made.length - 1][1].title, 'YTune');
var data = { header: { title: 'msgid_spotify', identifierIcon1Id: ID }, items: [{ label: 'Open in Spotify', uri: 'spotify:track:1', id: 'spotify' }] };
var a = runtime.jsx(Row, { data: data }), b = runtime.jsx(Row, { data: data });
assert.strictEqual(a.data.header.title, 'YTune'); assert.strictEqual(a.data.header.identifierIcon1Id, '');
assert.strictEqual(a.data.items[0].label, 'Open in YTune'); assert.strictEqual(a.data.items[0].uri, 'spotify:track:1');
assert.strictEqual(a.data, b.data, 'same input, same object');
assert.strictEqual(data.header.title, 'msgid_spotify', 'original untouched');
// Sony's PS menu card is one object, changed in place on every song
var card = { face: { imageUri: 'c1' }, message: { primaryMessage: 'One', secondaryMessage: 'msgid_now_playing_spotify', metaDataDescription1: 'A' } };
runtime.jsx(Row, { data: card });
card.face.imageUri = 'c2'; card.message.primaryMessage = 'Two'; card.message.metaDataDescription1 = 'B';
var c2 = runtime.jsx(Row, { data: card }).data;
assert.strictEqual(c2.face.imageUri, 'c2');
assert.strictEqual(c2.message.primaryMessage, 'Two', 'the title follows the song'); assert.strictEqual(c2.message.metaDataDescription1, 'B');
assert.strictEqual(c2.message.secondaryMessage, 'YTune');
assert.strictEqual(runtime.jsx(Row, { data: card }).data, c2, 'nothing changed, same object');
assert.strictEqual(app.NativeApp.getPs4AppCategory('other'), 3);
assert.notStrictEqual(app.NativeApp.getPs4AppCategory(TITLE), 3); app.NativeApp.getPs4AppCategory(TITLE).then(function (v) { assert.strictEqual(v, 0); });
assert.strictEqual(pages.DEFAULT_TRACKLIST_PAGE_SIZE, 150);
var same = { n: { m: 'x' } }; assert.strictEqual(runtime.jsx(Row, same), same);
console.log('brand ok');
"""
open("/tmp/brandtest.js", "w", encoding="utf-8").write(js)
raise SystemExit(subprocess.call(["node", "/tmp/brandtest.js"]))

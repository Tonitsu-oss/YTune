"""Run the noApp block against classes built the way Babel builds them."""
import re, subprocess

from pathlib import Path
src = (Path(__file__).parent.parent / "card/js/spcard.js").read_text(encoding="utf-8")
block = re.search(r"  \(function noApp\(\) \{.*?\n  \}\)\(\);\n", src, re.S).group(0)
js = r"""
var assert = require('assert');
var TITLE = 'PPSA05688', log = function () {};
""" + block + r"""
function createClass(C, list) {
  list.forEach(function (d) { d.enumerable = false; d.configurable = true; if ('value' in d) d.writable = true; Object.defineProperty(C.prototype, d.key, d); });
  return C;
}
function accessor(k) { return { key: k, get: function () { return this._serviceData[k]; }, set: function (v) { this._serviceData[k] = v; } }; }
var Service = createClass(function (d) { this._serviceData = d; }, ['serviceName', 'installed', 'compatible', 'installedTitleId', 'explicitDisabled'].map(accessor));
var Manager = createClass(function (l) { this.l = l; this._hasInstalledStreamingServices = false; }, [
  { key: 'getServiceByName', value: function (n) { return this.l.filter(function (s) { return s.serviceName === n; })[0]; } },
  { key: 'hasInstalledStreamingServices', value: function () { return this._hasInstalledStreamingServices; } },
  { key: 'isServiceInstalled', value: function (n) { var s = this.getServiceByName(n); return s ? s.installed : false; } }]);
var sp = new Service({ serviceName: 'spotify' }), ap = new Service({ serviceName: 'apple' });
sp.installed = false; ap.installed = false; sp.installedTitleId = null;
var m = new Manager([sp, ap]);
assert.strictEqual(m.isServiceInstalled('spotify'), true);
assert.strictEqual(m.isServiceInstalled('apple'), false);
assert.strictEqual(m.hasInstalledStreamingServices(), true);
assert.strictEqual(sp.installedTitleId, 'PPSA05688');
assert.strictEqual(sp.compatible, true);
assert.strictEqual(sp._serviceData.installed, true, 'stored as installed'); ap.installed = false; assert.strictEqual(ap._serviceData.installed, false);
function Real() { this._hasInstalledStreamingServices = false; this._hasCompatibleStreamingServices = false; }
Real.prototype.hasInstalledStreamingServices = function () { return this._hasInstalledStreamingServices; };
var real = new Real();
assert.strictEqual(real.hasInstalledStreamingServices(), true);
real._hasInstalledStreamingServices = false; assert.strictEqual(real._hasInstalledStreamingServices, true);
assert.deepStrictEqual(Object.keys({ a: 1 }), ['a']); for (var k in {}) assert.fail('enumerable ' + k);
var plain = {}; Object.defineProperty(plain, 'installed', { get: function () { return 7; } });
assert.strictEqual(plain.installed, 7);
console.log('noapp ok');
"""
open("/tmp/noapptest.js", "w", encoding="utf-8").write(js)
raise SystemExit(subprocess.call(["node", "/tmp/noapptest.js"]))

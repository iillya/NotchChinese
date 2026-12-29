"use strict";
const assert = require("node:assert/strict");
const fs = require("node:fs");
const path = require("node:path");
const vm = require("node:vm");

for (const [file, title, routes] of [
  ["embedded-settings.js", "NOTCH Builder - Node Settings", ["/node-settings/index.html"]],
  ["embedded-launcher.js", "NOTCH Builder - Launcher", [
    "/launcher/index.html", "/welcome", "/discover", "/new", "/open_file",
    "/learning", "/licence", "/settings", "/anonymous_mode_loading",
  ]],
]) {
  // Exercise wrappers emitted by the native production loader with a fixture payload.
  const script = fs.readFileSync(path.join(process.argv[2], file), "utf8");
  for (const context of [
    {},
    {document: {title}},
    {document: {title}, location: {protocol: "https:", pathname: routes[0]}},
    {document: {title: "Unrelated"}, location: {protocol: "file:", pathname: routes[0]}},
    {document: {title}, location: {protocol: "file:", pathname: "/other/index.html"}},
    {document: {title}, location: {protocol: "file:", pathname: routes[0]}, notchChineseDisplay: {existing: true}},
  ]) {
    const original = context.notchChineseDisplay;
    vm.runInNewContext(script, context, {timeout: 1000});
    assert.equal(context.notchChineseDisplay, original);
    assert.deepEqual(Object.keys(context.document || {}), context.document ? ["title"] : []);
  }
  for (const pathname of routes) {
    const pending = [];
    const context = {
      document: {title}, location: {protocol: "file:", pathname},
      setTimeout(callback) { pending.push(callback); },
    };
    vm.runInNewContext(script, context, {timeout: 1000});
    assert.equal(pending.length, 1);
    assert.equal(context.__notchChineseDisplayPending, true);
    assert.equal(context.notchChineseDisplay, undefined);
    vm.runInNewContext(script, context, {timeout: 1000});
    assert.equal(pending.length, 1);
    pending[0]();
    assert.ok(context.notchChineseDisplay);
    assert.equal(context.__notchChineseDisplayPending, undefined);
    vm.runInNewContext(script, context, {timeout: 1000});
    assert.equal(pending.length, 1);
    delete context.notchChineseDisplay;
    Object.defineProperty(context, "notchChineseDisplay", {
      configurable: true,
      set() { throw new Error("Document disappeared"); },
    });
    vm.runInNewContext(script, context, {timeout: 1000});
    assert.throws(() => pending[1](), /Document disappeared/);
    assert.equal(context.__notchChineseDisplayPending, undefined);
  }
}
console.log("PASS: production embedded guards cover local routes, deferred initialization, coalescing and failure cleanup");

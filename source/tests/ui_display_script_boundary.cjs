'use strict';

const assert = require('node:assert/strict');
const fs = require('node:fs');
const vm = require('node:vm');

if (process.argv.length !== 3) throw new Error('Expected generated display script path');

const text = {nodeType: 3, data: 'File'};
const attributes = new Map([['title', 'Edit'], ['value', 'File']]);
const element = {
  nodeType: 1,
  getAttribute(name) { return attributes.has(name) ? attributes.get(name) : null; },
  setAttribute(name, value) { attributes.set(name, value); },
};
let mutationCallback;
const styles = [];
let displayChannel;
let keyHandler;
class MutationObserver {
  constructor(callback) { mutationCallback = callback; }
  observe() {}
}
class BroadcastChannel {
  constructor(name) { this.name = name; this.messages = []; displayChannel = this; }
  postMessage(value) { this.messages.push(value); }
}
const document = {
  nodeType: 9,
  readyState: 'complete',
  documentElement: {},
  head: {appendChild(node) { styles.push(node); }},
  createElement() {
    const values = new Map();
    return {
      textContent: '',
      setAttribute(name, value) { values.set(name, value); },
      getAttribute(name) { return values.get(name); },
    };
  },
  createTreeWalker() {
    const nodes = [text, element];
    let index = 0;
    return {nextNode() { return nodes[index++] || null; }};
  },
};
const context = {
  window: {}, document, MutationObserver, BroadcastChannel,
  addEventListener(type, callback) { if (type === 'keydown') keyHandler = callback; },
  NodeFilter: {SHOW_ELEMENT: 1, SHOW_TEXT: 4},
};
context.window = context;
vm.runInNewContext(fs.readFileSync(process.argv[2], 'utf8'), context,
                   {filename: process.argv[2]});

assert.equal(document.documentElement.lang, 'zh-CN');
assert.equal(styles.length, 1);
assert.match(styles[0].textContent, /Microsoft YaHei UI/);
assert.equal(text.data, '文件');
for (const label of ['constructor', 'toString', 'valueOf', 'hasOwnProperty'])
  assert.equal(context.notchChineseDisplay.translate(label), label);
assert.equal(context.notchChineseDisplay.translate('__proto__'), '原型标识');
assert.equal(attributes.get('title'), '编辑');
assert.equal(attributes.get('value'), 'File');
attributes.set('title', 'Render the connected nodes as a video source.');
mutationCallback([{type: 'attributes', attributeName: 'title', target: element}]);
assert.equal(attributes.get('title'), '将连接的节点渲染为视频源。');
const cameraHelp = 'Places a camera designed to be controlled directly by a media server when running as a block.';
attributes.set('title', cameraHelp);
mutationCallback([{type: 'attributes', attributeName: 'title', target: element}]);
assert.equal(attributes.get('title'), '放置一台摄像机，供模块运行时由媒体服务器直接控制。');
context.notchChineseDisplay.setEnabled(false);
assert.equal(attributes.get('title'), cameraHelp);
context.notchChineseDisplay.setEnabled(true);
assert.equal(attributes.get('title'), '放置一台摄像机，供模块运行时由媒体服务器直接控制。');
attributes.set('title', 'Render the connected nodes as a video source.');
mutationCallback([{type: 'attributes', attributeName: 'title', target: element}]);
context.notchChineseDisplay.setEnabled(false);
assert.equal(attributes.get('title'), 'Render the connected nodes as a video source.');
context.notchChineseDisplay.setEnabled(true);
assert.equal(attributes.get('title'), '将连接的节点渲染为视频源。');
attributes.set('title', 'Only calculate collisions on the surface of the object.');
mutationCallback([{type: 'attributes', attributeName: 'title', target: element}]);
assert.equal(attributes.get('title'), '仅计算物体表面的碰撞。');
context.notchChineseDisplay.setEnabled(false);
assert.equal(attributes.get('title'), 'Only calculate collisions on the surface of the object.');
assert.equal(attributes.get('value'), 'File');
context.notchChineseDisplay.setEnabled(true);
assert.equal(attributes.get('title'), '仅计算物体表面的碰撞。');
attributes.set('title', 'Edit');
mutationCallback([{type: 'attributes', attributeName: 'title', target: element}]);
displayChannel.messages.length = 0;
text.data = 'Position X';
mutationCallback([{type: 'characterData', target: text}]);
assert.equal(text.data, '位置 X');
text.data = 'Rotation Heading';
mutationCallback([{type: 'characterData', target: text}]);
assert.equal(text.data, '航向角旋转');
text.data = 'File';
mutationCallback([{type: 'characterData', target: text}]);
assert.equal(context.notchChineseDisplay.translate('  File  '), '  文件  ');
assert.equal(context.notchChineseDisplay.translate('Found '), '找到 ');
assert.equal(context.notchChineseDisplay.translate(' connections...'), ' 个连接…');
assert.equal(context.notchChineseDisplay.translate('Select '), '选择 ');
assert.equal(context.notchChineseDisplay.translate('Ｆｉｌｅ'), '文件');
assert.equal(context.notchChineseDisplay.translate('new_project'), '新建项目');
assert.equal(context.notchChineseDisplay.translate('Resource Inspectr'), '资源检查器');
assert.equal(context.notchChineseDisplay.translate('Duplicate Composition: <Demo>'), '复制合成：<Demo>');
assert.equal(context.notchChineseDisplay.translate('GPU: 1.4 ms'), 'GPU：1.4 毫秒');
assert.equal(context.notchChineseDisplay.translate('GPU'), 'GPU');
assert.equal(context.notchChineseDisplay.translate('Duplicate Composition: <A<B>'),
             'Duplicate Composition: <A<B>');
assert.equal(context.notchChineseDisplay.translate('My File'), 'My File');
assert.equal(displayChannel.name, 'notch-chinese-display-v1');
for (const event of [{key:'F12',isComposing:true},
    {key:'F12',target:{isContentEditable:true}},
    {key:'F12',target:{closest(){return {};}}}]) {
  keyHandler(event);
  assert.equal(context.notchChineseDisplay.enabled(), true);
}
keyHandler({key: 'F12', repeat: false, ctrlKey: false, altKey: false, shiftKey: false, metaKey: false});
assert.equal(text.data, 'File');
assert.deepEqual(displayChannel.messages, [false]);
displayChannel.onmessage({data: true});
assert.equal(text.data, '文件');

text.data = 'View';
mutationCallback([{type: 'characterData', target: text}]);
assert.equal(text.data, '视图');
context.notchChineseDisplay.setEnabled(false);
assert.equal(styles[0].disabled, true);
assert.equal(text.data, 'View');
assert.equal(attributes.get('title'), 'Edit');
assert.equal(attributes.get('value'), 'File');
context.notchChineseDisplay.setEnabled(true);
assert.equal(styles[0].disabled, false);
assert.equal(text.data, '视图');
assert.equal(attributes.get('title'), '编辑');

console.log('PASS: DOM exact, normalized, fuzzy and placeholder translation with toggle and source preservation');

// Attach a bridge after startup, as happens when the host first locks the JS
// context. A native key-up owns the toggle; the DOM key-down must not toggle too.
let nativeEnabled = true;
let nativeKey = 123;
let saveAllowed = true;
let editingLeases = 0;
context.__notchChineseNativeDisplay = (command, key) => {
  if (command === 4) ++editingLeases;
  if (command === 1) nativeEnabled = false;
  if (command === 2) nativeEnabled = true;
  if (command === 3) {
    if (!saveAllowed) return -1;
    nativeKey = key;
  }
  return nativeKey * 2 + Number(nativeEnabled);
};
keyHandler({key: 'F12'});
keyHandler({key:'F12',target:{isContentEditable:true}});
assert.equal(editingLeases, 1);
assert.equal(context.notchChineseDisplay.enabled(), true);
context.notchChineseDisplay.setEnabled(false);
assert.equal(nativeEnabled, false);
assert.equal(text.data, 'View');
assert.equal(document.documentElement.lang, 'en');
assert.equal(context.notchChineseDisplay.setHotkey('F8'), true);
assert.equal(context.notchChineseDisplay.hotkey(), 'F8');
assert.equal(context.notchChineseDisplay.setHotkey('F25'), false);
saveAllowed = false;
assert.equal(context.notchChineseDisplay.setHotkey('F4'), false);
assert.equal(context.notchChineseDisplay.hotkey(), 'F8');
nativeEnabled = true;
displayChannel.onmessage({data: false});
assert.equal(text.data, '视图');
console.log('PASS: native authority, late bridge attachment, configurable keys and save failure');
for (const key of [65, 48, 32, 37, 135]) {
  nativeKey = key;
  nativeEnabled = false;
  displayChannel.onmessage({data: true});
  assert.equal(context.notchChineseDisplay.enabled(), false);
  assert.equal(context.notchChineseDisplay.hotkey(), new Map([[65,'A'],[48,'0'],[32,'Space'],[37,'Left'],[135,'F24']]).get(key));
  nativeEnabled = true;
  displayChannel.onmessage({data: false});
  assert.equal(context.notchChineseDisplay.enabled(), true);
}
nativeKey = 119;
console.log('PASS: native letter, digit, navigation and F24 states retain language authority');
const nativeBridge = context.__notchChineseNativeDisplay;
for (const [code, key] of [[65,'a'], [48,'0'], [32,' '], [13,'Enter'], [37,'ArrowLeft'], [33,'PageUp'], [135,'F24']]) {
  nativeKey = code;
  displayChannel.onmessage({data: false});
  delete context.__notchChineseNativeDisplay;
  keyHandler({key, target:{isContentEditable:true}});
  assert.equal(context.notchChineseDisplay.enabled(), true);
  keyHandler({key});
  assert.equal(context.notchChineseDisplay.enabled(), false);
  keyHandler({key});
  assert.equal(context.notchChineseDisplay.enabled(), true);
  context.__notchChineseNativeDisplay = nativeBridge;
}
nativeKey = 119;
console.log('PASS: temporary native bridge loss preserves letter, digit, navigation and function-key fallback');

// Popup menu documents use the native controls and only synchronize display state.
function uiElement(tag) {
  const attributes = new Map();
  return {tag, children: [], style: {}, textContent: '', value: '',
    setAttribute(name, value) { attributes.set(name, value); },
    appendChild(child) { this.children.push(child); },
  };
}
let poll;
const menuDocument = {nodeType: 9, readyState: 'complete', documentElement: {},
  body: uiElement('body'), head: uiElement('head'), createElement: uiElement,
  createTreeWalker() { return {nextNode() { return null; }}; },
};
const timeContext = {document: {...menuDocument, documentElement: {}, head: uiElement('head')},
  MutationObserver, NodeFilter: context.NodeFilter};
timeContext.window = timeContext;
vm.runInNewContext(fs.readFileSync(process.argv[2], 'utf8').replace(
  'const component = "boundary";', 'const component = "timecode";'), timeContext);
timeContext.notchChineseDisplay.setEnabled(false);
timeContext.notchChineseDisplay.setEnabled(true);
assert.equal(timeContext.document.head.children.length, 0, 'preserve native timecode font metrics');
const menuContext = {document: menuDocument, MutationObserver, NodeFilter: context.NodeFilter,
  setInterval(callback) { poll = callback; },
  __notchChineseNativeDisplay: context.__notchChineseNativeDisplay,
};
menuContext.window = menuContext;
vm.runInNewContext(fs.readFileSync(process.argv[2], 'utf8').replace(
  'const component = "boundary";', 'const component = "menu";'), menuContext);
assert.equal(menuDocument.body.children.length, 0);
assert.equal(menuContext.notchChineseDisplay.setHotkey('F4'), false);
assert.equal(nativeKey, 119);
saveAllowed = true;
assert.equal(menuContext.notchChineseDisplay.setHotkey('F12'), true);
assert.equal(nativeKey, 123);
menuContext.notchChineseDisplay.setEnabled(false);
assert.equal(nativeEnabled, false);
nativeEnabled = true; poll();
assert.equal(menuContext.notchChineseDisplay.enabled(), true);
menuDocument.activeElement = {isContentEditable:true};
const leasesBeforePoll = editingLeases;
poll();
assert.equal(editingLeases, leasesBeforePoll);
// A cached, closed dialog can retain its activeElement. Only actual focus/key
// events may renew input protection, so its polling cannot block all hotkeys.
menuDocument.activeElement = null;
console.log('PASS: popup menu has no duplicate controls; settings API and native synchronization remain correct');

const editableText = {nodeType: 3, data: 'File', parentElement: {closest() { return {}; }}};
mutationCallback([{type: 'characterData', target: editableText}]);
assert.equal(editableText.data, 'File');
assert.equal(context.notchChineseDisplay.translate('Cut\tCtrl+X'), '剪切\tCtrl+X');
assert.equal(context.notchChineseDisplay.translate('Duplicate Composition: <中文名称>\tCtrl+D'),
             '复制合成：<中文名称>\tCtrl+D');
for (const [source, expected] of [['Diameter', '直径'], ['Centre (Zero)', '中心（零点）'], ['Alpha Blend', '透明度混合']]) {
  assert.equal(context.notchChineseDisplay.translate(source), expected);
  const editableOption = {nodeType: 3, data: source, parentElement: {closest() { return {}; }}};
  mutationCallback([{type: 'characterData', target: editableOption}]);
  assert.equal(editableOption.data, source);
}

// Static documents share state through session-authenticated virtual files.
const fileRequests = [];
let filePoll;
let fileKeyHandler;
let fileEnabled = true;
let fileKey = 115;
let fileEditing = 0;
class FileRequest {
  open(method, url, asynchronous) {
    assert.equal(method, 'GET');
    assert.match(url, /^\.\/notch-chinese-display-(state|english|chinese|editing|idle|key-\d+)\.txt\?v=\d+-\d+$/);
    Object.assign(this, {url, asynchronous, status: 200});
  }
  send() {
    fileRequests.push(this);
    if (!this.asynchronous) {
      const match = this.url.match(/-key-(\d+)\./);
      assert.ok(match, 'Only key persistence can use synchronous file requests');
      fileKey = Number(match[1]);
      this.responseText = String(fileKey * 2 + Number(fileEnabled)).padStart(4, '0');
    }
  }
  complete(state) {
    if (this.url.includes('-english.')) fileEnabled = false;
    if (this.url.includes('-chinese.')) fileEnabled = true;
    if (this.url.includes('-editing.')) ++fileEditing;
    if (state === undefined) state = fileKey * 2 + Number(fileEnabled);
    this.responseText = String(state).padStart(4, '0');
    this.onload();
    assert.equal(this.onload, null);
  }
}
const fileDocument = {...menuDocument, documentElement: {}, body: null, head: null};
const fileContext = {document: fileDocument, MutationObserver, NodeFilter: context.NodeFilter,
  XMLHttpRequest: FileRequest, location: {protocol: 'file:'},
  setInterval(callback) { filePoll = callback; },
  addEventListener(type, callback) { if (type === 'keydown') fileKeyHandler = callback; },
};
fileContext.window = fileContext;
vm.runInNewContext(fs.readFileSync(process.argv[2], 'utf8'), fileContext);
assert.equal(fileRequests.length, 1);
filePoll(); filePoll();
assert.equal(fileRequests.length, 1); // At most one asynchronous request.
fileRequests[0].complete(230);
assert.equal(fileContext.notchChineseDisplay.enabled(), false);
assert.equal(fileContext.notchChineseDisplay.hotkey(), 'F4');
filePoll(); filePoll();
const staleRequest = fileRequests.at(-1);
fileContext.notchChineseDisplay.setEnabled(true);
const chineseRequest = fileRequests.at(-1);
assert.equal(chineseRequest.asynchronous, true);
assert.match(chineseRequest.url, /-chinese\./);
staleRequest.complete(230);
assert.equal(fileContext.notchChineseDisplay.enabled(), true);
fileContext.notchChineseDisplay.setEnabled(false);
assert.equal(fileContext.notchChineseDisplay.enabled(), false);
fileContext.notchChineseDisplay.setEnabled(true);
assert.equal(fileContext.notchChineseDisplay.enabled(), true);
fileContext.notchChineseDisplay.setEnabled(false);
assert.equal(fileRequests.at(-1), chineseRequest);
filePoll(); filePoll();
assert.equal(fileRequests.at(-1), chineseRequest);
chineseRequest.complete();
const englishRequest = fileRequests.at(-1);
assert.equal(englishRequest.asynchronous, true);
assert.match(englishRequest.url, /-english\./);
assert.equal(fileContext.notchChineseDisplay.enabled(), false, 'An earlier Chinese acknowledgement cannot roll back English');
englishRequest.complete();
assert.equal(fileEnabled, false);
assert.equal(fileContext.notchChineseDisplay.setHotkey('F8'), true);
assert.equal(fileContext.notchChineseDisplay.hotkey(), 'F8');
fileKeyHandler({key: 'F8', target: {isContentEditable: true}});
assert.equal(fileRequests.at(-1).asynchronous, true);
fileRequests.at(-1).complete(239);
assert.equal(fileEditing, 1);
assert.equal(fileContext.notchChineseDisplay.enabled(), false, 'Focus traffic cannot change the displayed language');
filePoll(); filePoll();
fileContext.__notchChineseNativeDisplay = () => 238;
fileRequests.at(-1).complete(239);
filePoll();
assert.equal(fileContext.notchChineseDisplay.enabled(), false);
assert.equal(fileRequests.at(-1).onload, null);

delete fileContext.__notchChineseNativeDisplay;
fileContext.notchChineseDisplay.setEnabled(true);
const priorFileWrite = fileRequests.at(-1);
fileContext.notchChineseDisplay.setEnabled(false);
const nativeCommands = [];
fileContext.__notchChineseNativeDisplay = (command) => {
  nativeCommands.push(command);
  if (command === 1 || command === 2) fileEnabled = command === 2;
  return 238 + Number(fileEnabled);
};
fileContext.notchChineseDisplay.setEnabled(false);
assert.deepEqual(nativeCommands, [], 'Do not overtake a previously submitted file write during takeover');
priorFileWrite.complete();
assert.deepEqual(nativeCommands, [1]);
assert.equal(fileRequests.at(-1), priorFileWrite, 'No fallback write should remain after native takeover');
assert.equal(fileEnabled, false);

delete fileContext.__notchChineseNativeDisplay;
fileContext.notchChineseDisplay.setEnabled(true);
const timedOutWrite = fileRequests.at(-1);
fileContext.notchChineseDisplay.setEnabled(false);
timedOutWrite.ontimeout();
assert.equal(fileRequests.at(-1), timedOutWrite, 'Do not retry failed writes or overtake a timed-out write');
assert.equal(fileContext.notchChineseDisplay.enabled(), false, 'Keep the optimistic latest state on failure');
fileContext.notchChineseDisplay.setEnabled(true);
const takeoverWrite = fileRequests.at(-1);
fileContext.notchChineseDisplay.setEnabled(false);
const takeoverCommands = [];
fileContext.__notchChineseNativeDisplay = (command) => {
  takeoverCommands.push(command);
  if (command === 1 || command === 2) fileEnabled = command === 2;
  return 238 + Number(fileEnabled);
};
filePoll();
assert.deepEqual(takeoverCommands, [0]);
assert.equal(fileContext.notchChineseDisplay.enabled(), false, 'An attaching native poll cannot revert pending English');
takeoverWrite.complete();
assert.deepEqual(takeoverCommands, [0, 1], 'The latest file intent must survive native takeover even without another click');
assert.equal(fileEnabled, false);
console.log('PASS: async serialized file language writes, coalesced latest intent, stale poll/focus protection and native takeover');

// A single delivery may report both a newly inserted ancestor and its children.
// Visit the final subtree once, preserving its text and presentation attributes.
let nestedMutation;
let nestedVisits = 0;
const nestedNodes = [];
for (let index = 0; index < 100; ++index) {
  nestedNodes.push({
    nodeType: 1, depth: index, parentElement: nestedNodes[index - 1] || null,
    getAttribute() { return null; },
  });
}
const nestedText = {nodeType: 3, depth: 100, parentElement: nestedNodes[99], data: 'Position X'};
const nestedDocument = {
  nodeType: 9, readyState: 'loading', documentElement: {}, addEventListener() {},
  createTreeWalker(root) {
    let index = root.depth + 1;
    return {nextNode() {
      ++nestedVisits;
      if (index < nestedNodes.length) return nestedNodes[index++];
      return index++ === nestedNodes.length ? nestedText : null;
    }};
  },
};
const nestedContext = {
  document: nestedDocument, NodeFilter: {SHOW_ELEMENT: 1, SHOW_TEXT: 4},
  MutationObserver: class { constructor(callback) { nestedMutation = callback; } },
};
nestedContext.window = nestedContext;
vm.runInNewContext(fs.readFileSync(process.argv[2], 'utf8'), nestedContext);
nestedMutation(nestedNodes.map((node) => ({type: 'childList', addedNodes: [node]})));
assert.equal(nestedText.data, '位置 X');
assert.equal(nestedVisits, 101);
nestedText.data = 'Edit';
nestedMutation([{type: 'childList', addedNodes: [nestedText, nestedText]}]);
assert.equal(nestedText.data, '编辑');
assert.equal(nestedVisits, 101);
console.log('PASS: overlapping and repeated added nodes scan once per mutation delivery');

const sparseText = {nodeType: 3, data: 'File'};
const sparseAttributes = new Map([['title', 'Edit']]);
let ordinaryAttributeReads = 0;
const sparseElements = Array.from({length: 2000}, () => ({
  nodeType: 1, matches() { return false; }, getAttribute() { ++ordinaryAttributeReads; return null; },
}));
const sparseElement = {
  nodeType: 1,
  getAttribute(name) { return sparseAttributes.get(name) ?? null; },
  setAttribute(name, value) { sparseAttributes.set(name, value); },
};
const sparseDocument = {
  nodeType: 9, readyState: 'complete', documentElement: {},
  createTreeWalker() {
    const nodes = [...sparseElements, sparseText, sparseElement];
    let index = 0;
    return {nextNode() { return nodes[index++] || null; }};
  },
  querySelectorAll(selector) {
    assert.fail(`Do not scan the entire document in one selector call: ${selector}`);
  },
};
const sparseContext = {
  document: sparseDocument, NodeFilter: {SHOW_ELEMENT: 1, SHOW_TEXT: 4},
  MutationObserver: class { observe() {} },
};
sparseContext.window = sparseContext;
vm.runInNewContext(fs.readFileSync(process.argv[2], 'utf8'), sparseContext);
assert.equal(ordinaryAttributeReads, 0);
assert.equal(sparseText.data, '文件');
assert.equal(sparseAttributes.get('title'), '编辑');
ordinaryAttributeReads = 0;
sparseContext.notchChineseDisplay.setEnabled(false);
assert.equal(sparseText.data, 'File');
assert.equal(sparseAttributes.get('title'), 'Edit');
sparseText.data = 'View';
sparseAttributes.delete('title');
sparseAttributes.set('aria-label', 'File');
sparseContext.notchChineseDisplay.setEnabled(true);
assert.equal(sparseText.data, '视图');
assert.equal(sparseAttributes.has('title'), false);
assert.equal(sparseAttributes.get('aria-label'), '文件');
assert.equal(ordinaryAttributeReads, 0);
console.log('PASS: toggle skips presentation reads on 2000 ordinary elements while preserving new/removed attributes');

let policyMutation;
let policyOptions;
let pendingPolicyRecords = [];
const implicitOption = {
  nodeType: 1,
  closest(selector) { return /(?:^|,)option(?:,|$)/.test(selector) ? this : null; },
  getAttribute() { return null; },
  get value() { return optionLabel.data; },
};
const optionLabel = {nodeType: 3, parentElement: implicitOption, data: 'File'};
let editable = false;
const editableContainer = {
  nodeType: 1,
  closest(selector) { return editable && selector.includes('[contenteditable]') ? this : null; },
  getAttribute() { return null; },
};
const changingText = {nodeType: 3, data: 'File', parentElement: editableContainer};
const detachedText = {nodeType: 3, data: 'File', isConnected: false};
const managedAttributes = new Map([['title', 'Edit']]);
const reusedElement = {
  nodeType: 1,
  getAttribute(name) { return managedAttributes.get(name) ?? null; },
  setAttribute(name, value) { managedAttributes.set(name, value); },
};
const policyDocument = {
  nodeType: 9, readyState: 'complete', documentElement: {},
  createTreeWalker(root) {
    const nodes = root === this ? [implicitOption, optionLabel, editableContainer, changingText, reusedElement]
      : root === editableContainer ? [changingText] : [];
    let index = 0;
    return {nextNode() { return nodes[index++] ?? null; }};
  },
};
const policyContext = {
  document: policyDocument, NodeFilter: {SHOW_ELEMENT: 1, SHOW_TEXT: 4},
  MutationObserver: class {
    constructor(callback) { policyMutation = callback; }
    observe(_root, options) { policyOptions = options; }
    takeRecords() {
      const pending = pendingPolicyRecords;
      pendingPolicyRecords = [];
      return pending;
    }
  },
};
policyContext.window = policyContext;
vm.runInNewContext(fs.readFileSync(process.argv[2], 'utf8'), policyContext);
assert.equal(implicitOption.value, 'File', 'Translating an implicit option label would change its form value');
assert.equal(changingText.data, '文件');
assert.equal(managedAttributes.get('title'), '编辑');
assert.equal(policyOptions.attributeOldValue, true);
assert.ok(policyOptions.attributeFilter.includes('contenteditable'));
editable = true;
policyMutation([{type: 'attributes', attributeName: 'contenteditable', target: editableContainer, oldValue: null}]);
assert.equal(changingText.data, 'File', 'Remove our translation when the text enters an editable region');
changingText.data = 'User draft';
policyContext.notchChineseDisplay.setEnabled(false);
policyContext.notchChineseDisplay.setEnabled(true);
assert.equal(changingText.data, 'User draft');
editable = false;
changingText.data = 'View';
policyMutation([{type: 'attributes', attributeName: 'contenteditable', target: editableContainer, oldValue: 'true'}]);
assert.equal(changingText.data, '视图');
changingText.parentElement = implicitOption;
policyMutation([{type: 'childList', addedNodes: [changingText, detachedText]}]);
assert.equal(changingText.data, 'View');
assert.equal(detachedText.data, 'File');
managedAttributes.delete('title');
managedAttributes.set('title', '编辑');
policyMutation([
  {type: 'attributes', attributeName: 'title', target: reusedElement, oldValue: '编辑'},
  {type: 'attributes', attributeName: 'title', target: reusedElement, oldValue: null},
]);
policyContext.notchChineseDisplay.setEnabled(false);
assert.equal(managedAttributes.get('title'), '编辑', 'A reinserted attribute is new source, even when it equals our last rendering');
managedAttributes.set('title', 'View');
policyMutation([{type: 'attributes', attributeName: 'title', target: reusedElement, oldValue: '编辑'}]);
policyContext.notchChineseDisplay.setEnabled(true);
assert.equal(managedAttributes.get('title'), '视图');
managedAttributes.delete('title');
managedAttributes.set('title', '视图');
pendingPolicyRecords = [
  {type: 'attributes', attributeName: 'title', target: reusedElement, oldValue: '视图'},
  {type: 'attributes', attributeName: 'title', target: reusedElement, oldValue: null},
];
policyContext.notchChineseDisplay.setEnabled(false);
assert.equal(pendingPolicyRecords.length, 0);
assert.equal(managedAttributes.get('title'), '视图', 'Toggle also respects host attributes replaced before observer delivery');
console.log('PASS: implicit option values, editable transitions, detached nodes and reinserted display attributes preserve host data');

const refreshTimers = [];
let refreshPoll;
let refreshMutation;
let nativeChinese = false;
let visits = 0;
let writes = 0;
let unexpectedWrites = 0;
const freshNodes = Array.from({length: 1000}, () => {
  let value = 'File';
  return {nodeType: 3, isConnected: true,
    get data() { return value; },
    set data(next) {
      ++writes;
      if (!nativeChinese && next === '文件') ++unexpectedWrites;
      value = next;
    }};
});
const refreshAttributes = new Map([['title', 'Edit']]);
const refreshArticle = {
  nodeType: 1, isConnected: true,
  getAttribute(name) { return refreshAttributes.get(name) ?? null; },
  setAttribute(name, value) { refreshAttributes.set(name, value); },
};
const refreshNodes = [...freshNodes, refreshArticle];
const refreshDocument = {nodeType: 9, readyState: 'complete', documentElement: {},
  createTreeWalker() {
    let index = 0;
    return {nextNode() { ++visits; return refreshNodes[index++] || null; }};
  },
  querySelectorAll() { assert.fail('A native toggle may not use a synchronous document-wide selector'); },
};
const webDisplayUpdates = [];
const refreshContext = {
  document: refreshDocument, NodeFilter: {SHOW_ELEMENT: 1, SHOW_TEXT: 4},
  performance: {now: () => 0},
  MutationObserver: class {
    constructor(callback) { refreshMutation = callback; }
    observe() {}
  },
  __notchChineseNativeDisplay(command) {
    if (command === 6) webDisplayUpdates.push(refreshDocument.documentElement.lang);
    return 246 + Number(nativeChinese);
  },
  setInterval(callback) { refreshPoll = callback; },
  setTimeout(callback, delay) {
    assert.equal(delay, 0);
    assert.equal(refreshTimers.length, 0, 'Only one document refresh may be queued');
    refreshTimers.push(callback);
  },
};
refreshContext.window = refreshContext;
function drainRefresh() {
  let turns = 0;
  while (refreshTimers.length) {
    assert.ok(++turns < 100, 'Refresh did not converge');
    const before = visits;
    refreshTimers.shift()();
    assert.ok(visits - before <= 192);
  }
  return turns;
}
vm.runInNewContext(fs.readFileSync(process.argv[2], 'utf8'), refreshContext, {timeout: 1000});
assert.equal(visits, 0, 'Startup must also schedule rather than walk from the injection callback');
assert.ok(drainRefresh() > 1);
assert.equal(writes, 0);
assert.equal(refreshDocument.documentElement.lang, 'en');
webDisplayUpdates.length = 0;
nativeChinese = true;
const visitsBeforeNative = visits;
refreshPoll();
assert.equal(refreshContext.notchChineseDisplay.enabled(), true);
assert.equal(visits, visitsBeforeNative, 'Native poll callback only enqueues a refresh');
assert.equal(writes, 0);
assert.equal(refreshDocument.documentElement.lang, 'en');
refreshTimers.shift()();
assert.ok(writes > 0 && writes <= 192);
assert.equal(freshNodes.at(-1).data, 'File');
freshNodes.at(-1).data = 'View';
refreshMutation([{type: 'characterData', target: freshNodes.at(-1)}]);
assert.equal(freshNodes.at(-1).data, 'View', 'Mutation callback only enqueues a refresh');
for (const target of [false, true, false]) {
  nativeChinese = target;
  refreshPoll();
}
assert.equal(refreshTimers.length, 1);
assert.ok(drainRefresh() > 1);
assert.equal(unexpectedWrites, 0);
assert.equal(refreshDocument.documentElement.lang, 'en');
assert.equal(freshNodes[0].data, 'File');
assert.equal(freshNodes.at(-1).data, 'View');
assert.deepEqual(webDisplayUpdates, ['en']);
nativeChinese = true;
refreshPoll();
assert.ok(drainRefresh() > 1);
assert.equal(freshNodes[0].data, '文件');
assert.equal(freshNodes.at(-1).data, '视图');
assert.deepEqual(webDisplayUpdates, ['en', 'zh-CN']);
console.log('PASS: native and mutation callbacks enqueue; 1000-node refresh yields and rapid toggles commit only the latest language');

const churnRecord = {type: 'characterData', target: freshNodes.at(-1)};
const steadyChurn = Array.from({length: 280}, () => churnRecord);
nativeChinese = false;
refreshPoll();
const beforeChurn = visits;
for (let turn = 0; turn < 6; ++turn) {
  refreshMutation(steadyChurn);
  refreshTimers.shift()();
}
assert.ok(visits > beforeChurn + 300, 'Ongoing host mutations may not starve the language walk');
assert.equal(freshNodes[0].data, 'File');
assert.ok(drainRefresh() < 30);
assert.equal(freshNodes.at(-1).data, 'View');

nativeChinese = true;
refreshPoll();
drainRefresh();
assert.equal(refreshAttributes.get('title'), '编辑');
refreshMutation([
  {type: 'attributes', attributeName: 'title', target: refreshArticle, oldValue: '编辑'},
  {type: 'attributes', attributeName: 'title', target: refreshArticle, oldValue: null},
  ...Array.from({length: 10000}, () => churnRecord),
]);
nativeChinese = false;
refreshPoll();
assert.ok(drainRefresh() < 30, 'A mutation burst must become bounded document catch-up, not an unbounded record backlog');
assert.equal(refreshAttributes.get('title'), '编辑', 'Catch-up must retain provenance invalidation across remove/reinsert');
assert.equal(freshNodes.at(-1).data, 'View');
console.log('PASS: sustained mutations yield to language refresh; oversized batches coalesce without losing attribute provenance');

const fuzzyTemplate = fs.readFileSync(require('node:path').join(__dirname, '../tools/notch_chinese_display.js'), 'utf8');
const fuzzyPrefix = 'abcdefghijklmnopqrst'.repeat(5);
const fuzzyInput = fuzzyPrefix + 'z';
const fuzzyDictionary = Object.fromEntries(Array.from({length: 40}, (_, index) => [
  fuzzyPrefix + String.fromCharCode(97 + (index % 20)) + (index < 20 ? '' : 'a'), '模糊匹配',
]));
const fuzzyScript = fuzzyTemplate.replace('__NOTCH_COMPONENT__', '"boundary"')
  .replace('__NOTCH_DICTIONARY__', JSON.stringify(JSON.stringify(fuzzyDictionary)));
const expensiveText = {nodeType: 3, data: fuzzyInput};
let expensiveVisits = 0;
const fuzzyContext = {...refreshContext, document: {...refreshDocument, documentElement: {},
  createTreeWalker() {
    let unvisited = true;
    return {nextNode() {
      if (!unvisited) return null;
      ++expensiveVisits;
      unvisited = false;
      return expensiveText;
    }};
  },
}};
fuzzyContext.window = fuzzyContext;
nativeChinese = true;
vm.runInNewContext(fuzzyScript, fuzzyContext, {timeout: 1000});
assert.equal(expensiveVisits, 0);
refreshTimers.shift()();
assert.equal(expensiveVisits, 1);
assert.equal(expensiveText.data, fuzzyInput, 'A single cold fuzzy candidate search must yield');
assert.equal(refreshTimers.length, 1);
nativeChinese = false;
refreshPoll();
drainRefresh();
assert.equal(expensiveText.data, fuzzyInput, 'An obsolete fuzzy continuation cannot publish Chinese');
nativeChinese = true;
refreshPoll();
assert.ok(drainRefresh() > 1);
assert.equal(expensiveText.data, '模糊匹配');
console.log('PASS: even one cold fuzzy lookup yields and cannot commit after its language generation is superseded');

"use strict";
const assert = require("node:assert/strict");
const fs = require("node:fs");
const path = require("node:path");
const vm = require("node:vm");

const template = fs.readFileSync(path.join(__dirname, "../tools/notch_chinese_display.js"), "utf8");
const script = template.replace("__NOTCH_COMPONENT__", '"launcher"')
  .replace("__NOTCH_DICTIONARY__", JSON.stringify(JSON.stringify(JSON.parse(fs.readFileSync(
    path.join(__dirname, "../../translations/ui_components_zh.json"), "utf8")).components.launcher)));
const body = {};
const navigation = {nodeType: 3, data: "Welcome", parentElement: {parentElement: body}};
const nodes = [navigation];
const newsNodes = [];
function captionFor(type) {
  const image = {querySelector(selector) { return selector === "img" ? {} : null; }};
  const card = {parentElement: body, childElementCount: 2, firstElementChild: image,
    querySelector: image.querySelector};
  const caption = {parentElement: card, childElementCount: 3, firstElementChild: {textContent: type}};
  card.lastElementChild = caption;
  return caption;
}
for (const type of ["MadeWithNotch", "Blog", "Event", "News", "Announcement", "Release"]) {
  const caption = captionFor(type);
  const parent = {parentElement: caption, getAttribute() { return "Welcome"; }};
  const items = [{nodeType: 3, data: "Welcome", parentElement: parent},
    {nodeType: 3, data: "Settings", parentElement: parent}];
  nodes.push(...items);
  newsNodes.push(...items);
}
const learningCaption = captionFor("Course Video");
const learning = {nodeType: 3, data: "Welcome", parentElement: {parentElement: learningCaption}};
nodes.push(learning);
const templateNodes = [];
for (const category of ["Template", "模板"]) {
  const node = {nodeType: 3, data: "Blank", parentElement: {parentElement: captionFor(category)}};
  nodes.push(node);
  templateNodes.push(node);
}
// A two-card row is not a thumbnail/caption pair. Its last template must
// remain translatable when the first card also contains an image.
const pairRow = {parentElement: body, childElementCount: 2,
  firstElementChild: {childElementCount: 2, textContent: "Template Blank",
    querySelector() { return {}; }}};
const lastCard = {parentElement: pairRow, childElementCount: 2,
  firstElementChild: {textContent: "", childElementCount: 1, querySelector() { return {}; }},
  querySelector() { return {}; }};
pairRow.lastElementChild = lastCard;
const lastCaption = {parentElement: lastCard, childElementCount: 3,
  firstElementChild: {textContent: "Template", childElementCount: 0}};
lastCard.lastElementChild = lastCaption;
const lastTemplate = {nodeType: 3, data: "Video FX", parentElement: lastCaption};
nodes.push(lastTemplate);
let unrelatedSubtreeReads = 0;
const unrelatedParent = {parentElement: body, firstElementChild: {
  get textContent() { ++unrelatedSubtreeReads; return ""; },
}};
for (let index = 0; index < 2000; ++index)
  nodes.push({nodeType: 1, parentElement: unrelatedParent, getAttribute() { return null; }});
let mutation;
const document = {
  nodeType: 9, readyState: "complete", body, documentElement: {},
  head: {appendChild() {}},
  createElement() { return {setAttribute() {}, textContent: ""}; },
  createTreeWalker() {
    let index = 0;
    return {nextNode() { return nodes[index++] || null; }};
  },
};
const context = {
  document, NodeFilter: {SHOW_ELEMENT: 1, SHOW_TEXT: 4}, addEventListener() {},
  MutationObserver: class { constructor(callback) { mutation = callback; } observe() {} },
};
context.window = context;
vm.runInNewContext(script, context, {timeout: 1000});
console.log(`Launcher scan of 2000 attribute-free elements reads ancestor text ${unrelatedSubtreeReads} times`);
assert.equal(unrelatedSubtreeReads, 0);
assert.equal(navigation.data, "欢迎");
assert.equal(context.notchChineseDisplay.translate("Notch Trial License (55 days left)"),
  "Notch 试用许可证（剩余 55 天）");
assert.equal(context.notchChineseDisplay.translate("81.70 MB (652 files)"), "81.70 MB（652 个文件）");
assert.equal(context.notchChineseDisplay.translate("0 bytes (0 files)"), "0 字节（0 个文件）");
assert.equal(context.notchChineseDisplay.translate("cache MB (652 files)"), "cache MB (652 files)");
newsNodes.forEach((node, index) => assert.equal(node.data, index % 2 ? "Settings" : "Welcome"));
assert.equal(learning.data, "欢迎");
templateNodes.forEach(node => assert.equal(node.data, "空白"));
assert.equal(lastTemplate.data, "视频特效");
context.notchChineseDisplay.setEnabled(false);
assert.equal(navigation.data, "Welcome");
context.notchChineseDisplay.setEnabled(true);
assert.equal(navigation.data, "欢迎");
nodes[1].data = "Settings";
mutation([{type: "characterData", target: nodes[1]}]);
assert.equal(nodes[1].data, "Settings");
mutation([{type: "attributes", attributeName: "title", target: newsNodes[0].parentElement}]);
learningCaption.firstElementChild.textContent = "课程视频";
learning.data = "Settings";
mutation([{type: "characterData", target: learning}]);
assert.equal(learning.data, "设置");
const licensingNodes = ["Trial", "Active", "License Type", "Software"].map(data => ({
  nodeType: 3, data, parentElement: {parentElement: captionFor("Trial")},
}));
const licensingContext = {...context, location: {pathname: "/licence"}, document: {
  ...document,
  createTreeWalker() {
    let index = 0;
    return {nextNode() { return licensingNodes[index++] || null; }};
  },
}};
licensingContext.window = licensingContext;
vm.runInNewContext(script, licensingContext, {timeout: 1000});
assert.deepEqual(licensingNodes.map(node => node.data), ["试用", "已激活", "许可证类型", "软件许可"]);
const startupMessages = [
  ["Hi!", "你好！"],
  ["Hi Tester!", "你好，Tester！"],
  ["Hi 测试用户!", "你好，测试用户！"],
  ["You'll need to log in to use Notch.", "需要登录后才能使用 Notch。"],
  ["An error occurred during required version check.", "检查必需版本时发生错误。"],
  ["Please ensure your computer is connected to the internet, and restart Notch to retry.",
    "请确保电脑已连接互联网，然后重新启动 Notch 重试。"],
  ["Almost there, we are just logging you in.", "即将完成，正在为你登录。"],
];
const startupNodes = startupMessages.map(([data]) => ({nodeType: 3, data, parentElement: body}));
const startupContext = {...context, location: {pathname: "/launcher/index.html"}, document: {
  ...document,
  createTreeWalker() {
    let index = 0;
    return {nextNode() { return startupNodes[index++] || null; }};
  },
}};
startupContext.window = startupContext;
vm.runInNewContext(script, startupContext, {timeout: 1000});
assert.deepEqual(startupNodes.map(node => node.data), startupMessages.map(([, target]) => target));
assert.equal(startupContext.notchChineseDisplay.translate("Hi <input>!"), "Hi <input>!");
assert.equal(startupContext.notchChineseDisplay.translate("Hi first\nsecond!"), "Hi first\nsecond!");
startupContext.notchChineseDisplay.setEnabled(false);
assert.deepEqual(startupNodes.map(node => node.data), startupMessages.map(([source]) => source));
console.log("PASS: Launcher navigation translates while news collisions, toggles and updates preserve source text");

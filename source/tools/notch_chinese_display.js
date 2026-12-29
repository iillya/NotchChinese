(() => {
  "use strict";

  const component = __NOTCH_COMPONENT__;
  const dictionary = Object.freeze(Object.assign(Object.create(null), JSON.parse(__NOTCH_DICTIONARY__)));
  const textState = new WeakMap();
  const attributeState = new WeakMap();
  const presentationAttributes = ["title", "placeholder", "aria-label"];
  const presentationSelector = presentationAttributes.map((name) => `[${name}]`).join(",");
  const textPolicyAttributes = ["contenteditable", "data-notch-chinese-controls"];
  const protectedTextSelector = 'script,style,title,textarea,input,select,option,output,pre,code,[contenteditable]:not([contenteditable="false"]),[data-notch-chinese-controls]';
  const normalized = new Map();
  const names = new Map();
  const fuzzy = new Map();
  const templates = [];
  const displayCache = new Map();
  const technical = new Set([
    "GPU", "CPU", "RGB", "RGBA", "HSV", "XYZ", "UV", "NDI", "MIDI",
    "OSC", "ASIO", "TCP", "UDP", "JSON", "XML", "FBX", "USD",
  ]);
  const statusTemplates = new Set([
    "GPU: %1 ms", "CPU: %1 ms", "RAM: %1 mb", "VRAM: %1 mb / %2 mb",
    "Resolution: %1", "Refine: %1", "Render Time: %1", "Autosave: %1 ago",
    "Refine: %1, Render Time: %2",
    "Unpin (%1)", "Previewing (%1)", "Composition %1",
  ]);
  const launcherTemplates = new Set([
    "Notch Trial License (%1 days left)",
    "%1 bytes (%2 files)", "%1 KB (%2 files)",
    "%1 MB (%2 files)", "%1 GB (%2 files)",
  ]);
  const critical = new Set([
    "enable", "enabled", "disable", "disabled", "on", "off", "not", "no",
    "with", "without", "true", "false", "input", "output", "minimum",
    "maximum", "min", "max", "left", "right", "up", "down", "before",
    "after", "include", "exclude", "add", "remove", "upper", "lower",
    "high", "low", "front", "back", "forward", "backward", "show", "hide",
    "more", "less", "increase", "decrease", "positive", "negative",
  ]);
  let enabled = true;
  let hotkey = 123;
  let displayStyle = null;
  const namedKeys = new Map([[8, "Backspace"], [9, "Tab"], [13, "Return"], [32, "Space"],
    [33, "Page Up"], [34, "Page Down"], [35, "End"], [36, "Home"],
    [37, "Left"], [38, "Up"], [39, "Right"], [40, "Down"], [45, "Insert"], [46, "Delete"]]);
  function keyName(code) {
    if (code >= 112 && code <= 135) return `F${code - 111}`;
    if ((code >= 65 && code <= 90) || (code >= 48 && code <= 57)) return String.fromCharCode(code);
    return namedKeys.get(code) || "";
  }
  function keyCode(name) {
    if (typeof name !== "string") return 0;
    if (/^F([1-9]|1[0-9]|2[0-4])$/.test(name)) return 111 + Number(name.slice(1));
    if (/^[A-Z0-9]$/.test(name)) return name.charCodeAt(0);
    for (const [code, label] of namedKeys) if (label === name) return code;
    return 0;
  }
  function eventKeyCode(key) {
    if (typeof key !== "string") return 0;
    const aliases = {" ": "Space", Enter: "Return", ArrowLeft: "Left", ArrowRight: "Right",
      ArrowUp: "Up", ArrowDown: "Down", PageUp: "Page Up", PageDown: "Page Down"};
    return keyCode(aliases[key] || (/^[a-z]$/.test(key) ? key.toUpperCase() : key));
  }
  function editingTarget(target) {
    return Boolean(target && (target.isContentEditable ||
      (typeof target.closest === "function" && target.closest("input,textarea,select,[contenteditable]:not([contenteditable=false])"))));
  }
  function renewEditing() {
    if ((typeof document.hasFocus !== "function" || document.hasFocus()) && editingTarget(document.activeElement)) nativeState(4);
  }

  function applyNativeState(state, preserveLanguage = false) {
    if (!Number.isInteger(state) || state < 0 || state > 511) return false;
    const key = Math.floor(state / 2);
    if (!((key >= 65 && key <= 90) || (key >= 48 && key <= 57) ||
          (key >= 112 && key <= 135) ||
          [8, 9, 13, 32, 33, 34, 35, 36, 37, 38, 39, 40, 45, 46].includes(key))) return false;
    hotkey = key;
    const next = Boolean(state % 2);
    if (!preserveLanguage && next !== enabled) setDisplayEnabled(next);
    return true;
  }

  let sharedReady = false;
  let sharedPending = false;
  let sharedSerial = 0;
  let sharedApplied = 0;
  let sharedPoll = 0;
  let sharedLanguageFlight = 0;
  let sharedLanguageWanted = 0;
  let nativeLanguageWanted = 0;

  function sharedState(command, key) {
    if (typeof XMLHttpRequest !== "function" || typeof location === "undefined" || location.protocol !== "file:") return false;
    if (command === 1 || command === 2) {
      nativeLanguageWanted = 0;
      sharedApplied = ++sharedSerial;
      sharedLanguageWanted = command === sharedLanguageFlight ? 0 : command;
      setDisplayEnabled(command === 2);
      dispatchSharedLanguage();
      return true;
    }
    if (command === 0 && (sharedPending || sharedLanguageFlight || sharedPoll++ % 2))
      return sharedReady || sharedLanguageFlight !== 0;
    return requestSharedState(command, key);
  }

  function dispatchSharedLanguage() {
    if (sharedLanguageFlight || !sharedLanguageWanted) return;
    const command = sharedLanguageWanted;
    sharedLanguageWanted = 0;
    sharedLanguageFlight = command;
    requestSharedState(command, undefined, (success) => {
      sharedLanguageFlight = 0;
      if (typeof window.__notchChineseNativeDisplay === "function") {
        sharedLanguageWanted = 0;
        if (nativeLanguageWanted) {
          const next = nativeLanguageWanted;
          nativeLanguageWanted = 0;
          nativeState(next);
        }
      } else if (success) {
        if (nativeLanguageWanted) sharedLanguageWanted = nativeLanguageWanted;
        nativeLanguageWanted = 0;
        dispatchSharedLanguage();
      } else {
        sharedLanguageWanted = nativeLanguageWanted = 0;
        sharedReady = false;
      }
    });
  }

  function requestSharedState(command, key, settled) {
    const names = ["state", "english", "chinese", "key-" + key, "editing", "idle", "updated"];
    if (!names[command]) return false;
    const serial = ++sharedSerial;
    const asynchronous = command !== 3;
    let request;
    const finish = () => {
      const response = request.responseText;
      const available = (request.status === 0 || request.status === 200) && /^\d{4}$/.test(response);
      if (typeof window.__notchChineseNativeDisplay === "function" || serial < sharedApplied) return available;
      if (command >= 4) return available;
      const success = available && applyNativeState(Number(response), command >= 3);
      if (success) {
        sharedApplied = serial;
        sharedReady = true;
      } else if (command === 0) {
        sharedReady = false;
        setDisplayEnabled(false);
      }
      return success;
    };
    const release = (success) => {
      if (command === 0) sharedPending = false;
      if (request) request.onload = request.onerror = request.ontimeout = request.onabort = null;
      if (settled) settled(success);
    };
    try {
      request = new XMLHttpRequest();
      request.open("GET", "./notch-chinese-display-" + names[command] + ".txt?v=" + Date.now() + "-" + serial, asynchronous);
      if (asynchronous) {
        if (command === 0) sharedPending = true;
        request.timeout = 1500;
        request.onload = () => {
          let success = false;
          try { success = finish(); } finally { release(success); }
        };
        request.onerror = request.ontimeout = request.onabort = () => release(false);
      }
      request.send();
      return asynchronous ? sharedReady : finish();
    } catch (_) {
      release(false);
      return false;
    }
  }

  function nativeState(command = 0, key) {
    const bridge = window.__notchChineseNativeDisplay;
    if (typeof bridge !== "function") return sharedState(command, key);
    sharedApplied = sharedSerial + 1;
    if (sharedLanguageFlight) {
      if (sharedLanguageWanted) {
        nativeLanguageWanted = sharedLanguageWanted;
        sharedLanguageWanted = 0;
      }
      if (command === 1 || command === 2) {
        nativeLanguageWanted = command;
        setDisplayEnabled(command === 2);
        return true;
      }
    }
    try {
      return applyNativeState(key === undefined ? bridge(command) : bridge(command, key), nativeLanguageWanted !== 0);
    } catch (_) { return false; }
  }

  function insert(values, key, value) {
    if (!key) return;
    const old = values.get(key);
    if (old === undefined) values.set(key, value);
    else if (old !== value) values.set(key, null);
  }

  function normalize(source) {
    const widthNormalized = source.replace(/[\uff10-\uff19\uff21-\uff3a\uff41-\uff5a]/g,
      (value) => String.fromCharCode(value.charCodeAt(0) - 0xfee0));
    const spaced = widthNormalized.replace(/[\u0009-\u000d\u0020\u0085\u00a0\u1680\u2000-\u200a\u2028\u2029\u202f\u205f\u3000]+/g, " ");
    return spaced.replace(/^ | $/g, "").replace(/[A-Z]/g,
      (value) => String.fromCharCode(value.charCodeAt(0) + 32));
  }

  function nameKey(value) {
    if (value.length > 64 || !/^[a-z _-]+$/.test(value)) return "";
    const key = value.replace(/[ _-]/g, "");
    return key.length >= 3 ? key : "";
  }

  function fuzzyEligible(value) {
    if (value.length <= 5 || value.length > 192 || !/^[a-z0-9 _-]+$/.test(value)) return false;
    return (value.match(/[a-z]/g) || []).length > 5;
  }

  function signature(value) {
    let result = "";
    for (const word of value.split(/[ _-]+/)) {
      if (critical.has(word)) result += `${word}|`;
    }
    for (const match of value.matchAll(/-?\d+/g)) result += `#${match[0]}`;
    return result;
  }

  function splitTemplate(value) {
    const parts = [];
    const counts = new Map();
    const pattern = /%([1-9][0-9]?)/g;
    let offset = 0;
    let match;
    while ((match = pattern.exec(value)) !== null) {
      const end = match.index + match[0].length;
      if (end < value.length && /[0-9]/.test(value[end])) return null;
      const capture = Number(match[1]);
      parts.push({literal: value.slice(offset, match.index), capture});
      counts.set(capture, (counts.get(capture) || 0) + 1);
      offset = end;
    }
    parts.push({literal: value.slice(offset), capture: 0});
    return counts.size ? {parts, counts} : null;
  }

  function sameCounts(left, right) {
    if (left.size !== right.size) return false;
    for (const [key, value] of left) {
      if (right.get(key) !== value) return false;
    }
    return true;
  }

  function addTemplate(source, target) {
    const command = (source === "Undo %1" && target === "撤销 %1") ||
                    (source === "Redo %1" && target === "重做 %1");
    const numeric = component === "launcher" && launcherTemplates.has(source);
    const greeting = component === "launcher" && source === "Hi %1!" && target === "你好，%1！";
    const status = numeric || greeting || statusTemplates.has(source);
    const allowed = [
      "When ", "Show ", "Select ", "Unable to ", "Could not ", "Cannot ",
      "Create ", "Delete ", "Remove ", "File ", "Open in ", "Duplicate ",
      "Resolution: ", "Autosave: ", "GPU: ", "CPU: ", "RAM: ", "VRAM: ",
      "Refine: ", "Render Time: ", "FPS: ",
    ];
    if (!command && !status && !allowed.some((prefix) => source.startsWith(prefix))) return false;
    const left = splitTemplate(source);
    const right = splitTemplate(target);
    if (!left || !right || !sameCounts(left.counts, right.counts) || left.counts.size > 4) return false;
    if (!command && !status && left.parts[0].literal.length < 8) return false;
    let literals = 0;
    for (let index = 0; index < left.parts.length; ++index) {
      literals += left.parts[index].literal.length;
      if (index && left.parts[index].capture && !left.parts[index].literal) return false;
    }
    if (!command && !status && literals < 10) return false;
    templates.push({source: left.parts, target: right.parts, command, status, numeric, greeting});
    return true;
  }

  function captureValid(value, entry) {
    if (!value || value.length > 256 || /[\r\n<>]/.test(value)) return false;
    if (entry.numeric) return /^\d+(?:\.\d+)?$/.test(value);
    if (entry.greeting) return true;
    if (entry.status) return /^[A-Za-z0-9 .:/%+-]+$/.test(value);
    if (!entry.command) return true;
    const words = value.split(" ");
    return words.length <= 6 && words.every((word) => /^[A-Za-z_][A-Za-z0-9_]*$/.test(word));
  }

  function matchTemplate(entry, value, index, offset, captures, state) {
    if (--state.budget < 0) return false;
    const part = entry.source[index];
    if (!value.startsWith(part.literal, offset)) return false;
    offset += part.literal.length;
    if (!part.capture) {
      if (offset !== value.length) return false;
      let candidate = "";
      for (const output of entry.target) {
        candidate += output.literal + (output.capture ? captures.get(output.capture) : "");
      }
      if (state.result && state.result !== candidate) state.ambiguous = true;
      else state.result = candidate;
      return true;
    }
    if (captures.has(part.capture)) {
      const existing = captures.get(part.capture);
      return value.startsWith(existing, offset) &&
        matchTemplate(entry, value, index + 1, offset + existing.length, captures, state);
    }
    const next = entry.source[index + 1].literal;
    let matched = false;
    for (let length = 1; length <= 256 && offset + length <= value.length; ++length) {
      if (--state.budget < 0) return false;
      if (!value.startsWith(next, offset + length)) continue;
      const capture = value.slice(offset, offset + length);
      if (!captureValid(capture, entry)) continue;
      captures.set(part.capture, capture);
      if (matchTemplate(entry, value, index + 1, offset + length, captures, state)) matched = true;
      captures.delete(part.capture);
      if (state.ambiguous || state.budget < 0) break;
    }
    return matched;
  }

  function templateMatch(value) {
    if (value.length > 2048 || templates.length > 32) return "";
    let result = "";
    let budget = 10000;
    for (const entry of templates) {
      if (!value.startsWith(entry.source[0].literal)) continue;
      const state = {budget, result: "", ambiguous: false};
      const found = matchTemplate(entry, value, 0, 0, new Map(), state);
      budget = state.budget;
      if (budget < 0 || state.ambiguous) return "";
      if (found) {
        if (result && result !== state.result) return "";
        result = state.result;
      }
    }
    return result;
  }

  function* editDistance(left, right, limit, state) {
    let previous = Array.from({length: right.length + 1}, (_, index) => index);
    let current = new Array(right.length + 1);
    for (let leftIndex = 1; leftIndex <= left.length; ++leftIndex) {
      current.fill(limit + 1);
      current[0] = leftIndex;
      let minimum = limit + 1;
      for (let rightIndex = Math.max(1, leftIndex - limit);
           rightIndex <= Math.min(right.length, leftIndex + limit); ++rightIndex) {
        if (++state.cells > 1000000) return null;
        if (state.cells % 256 === 0) yield;
        current[rightIndex] = Math.min(
          previous[rightIndex] + 1,
          current[rightIndex - 1] + 1,
          previous[rightIndex - 1] + (left[leftIndex - 1] === right[rightIndex - 1] ? 0 : 1),
        );
        minimum = Math.min(minimum, current[rightIndex]);
      }
      [previous, current] = [current, previous];
      if (minimum > limit) return null;
    }
    return previous[right.length];
  }

  function* fuzzyMatch(key) {
    if (!fuzzyEligible(key)) return "";
    const entries = fuzzy.get(signature(key));
    if (!entries) return "";
    const state = {cells: 0};
    let best = -1;
    let second = -1;
    let winner = "";
    let candidates = 0;
    for (const entry of entries) {
      if (++candidates > 8192) return "";
      if (candidates % 64 === 0) yield;
      const maximum = Math.max(key.length, entry.text.length);
      const limit = Math.floor(15 * maximum / 100);
      if (Math.abs(key.length - entry.text.length) > limit) continue;
      const distance = yield* editDistance(key, entry.text, limit, state);
      if (state.cells > 1000000) return "";
      if (distance === null) continue;
      const score = 100 * (maximum - distance) / maximum;
      if (score > best) {
        if (entry.translation !== winner) second = best;
        best = score;
        winner = entry.translation;
      } else if (entry.translation !== winner) {
        second = Math.max(second, score);
      }
    }
    return best > 90 && (second < 0 || best - second >= 5) ? winner : "";
  }

  for (const [source, target] of Object.entries(dictionary)) {
    if (source.includes("%") && addTemplate(source, target)) continue;
    const key = normalize(source);
    insert(normalized, key, target);
    insert(names, nameKey(key), target);
    if (fuzzyEligible(key)) {
      const guard = signature(key);
      if (!fuzzy.has(guard)) fuzzy.set(guard, []);
      fuzzy.get(guard).push({text: key, translation: target});
    }
  }

  function* resolved(value) {
    if (technical.has(value)) return value;
    const key = normalize(value);
    const equivalent = normalized.get(key);
    if (typeof equivalent === "string") return equivalent;
    const named = names.get(nameKey(key));
    if (typeof named === "string") return named;
    return templateMatch(value) || (yield* fuzzyMatch(key)) || value;
  }

  function* translated(value) {
    if (typeof value !== "string" || value.length > 2048) return value;
    if (displayCache.has(value)) {
      const cached = displayCache.get(value);
      displayCache.delete(value);
      displayCache.set(value, cached);
      return cached;
    }
    const match = /^(\s*)([\s\S]*?)(\s*)$/.exec(value);
    if (!match) return value;
    const caption = match[2];
    let replacement = dictionary[caption] === undefined ? (yield* resolved(caption)) : dictionary[caption];
    // Some host menus send a caption and shortcut in one text node rather
    // than separate columns. Match the caption and preserve the suffix.
    const shortcut = caption.indexOf("\t");
    if (replacement === caption && shortcut > 0 && caption.length - shortcut <= 80 &&
        !/[\r\n]/.test(caption.slice(shortcut))) {
      const label = caption.slice(0, shortcut);
      const labelTranslation = dictionary[label] === undefined ? (yield* resolved(label)) : dictionary[label];
      if (labelTranslation !== label) replacement = labelTranslation + caption.slice(shortcut);
    }
    const result = match[1] + replacement + match[3];
    displayCache.set(value, result);
    if (displayCache.size > 4096) displayCache.delete(displayCache.keys().next().value);
    return result;
  }

  function translate(value) {
    const lookup = translated(value);
    let result;
    do { result = lookup.next(); } while (!result.done);
    return result.value;
  }

  const launcherNewsTypes = new Set(["MadeWithNotch", "Blog", "Event"]);
  const launcherLearningTypes = new Set([
    "Sample", "示例", "Video Tutorial", "视频教程", "Course Video", "课程视频", "Tour", "导览", "Tutorial", "教程", "Template", "模板",
  ]);
  function launcherNews(element) {
    if (component !== "launcher") return false;
    if (typeof location !== "undefined" && ![
      "/launcher/index.html", "/welcome", "/discover", "/learning", "/new",
    ].includes(location.pathname)) return false;
    for (let parent = element; parent && parent !== document.body; parent = parent.parentElement) {
      const first = parent.firstElementChild;
      if (!first || first.childElementCount > 0) continue;
      const category = (first.textContent || "").trim();
      if (!category) continue;
      if (launcherLearningTypes.has(category)) continue;
      const card = parent.parentElement;
      if (!card || typeof card.querySelector !== "function" || !card.querySelector("img")) continue;
      if (launcherNewsTypes.has(category)) return true;
      // Embedded recommendation cards pair a thumbnail with a caption whose
      // first child is the content category. Preserve unrecognized news types.
      if (parent.childElementCount >= 2 && card.childElementCount === 2 &&
          card.lastElementChild === parent && card.firstElementChild !== parent &&
          card.firstElementChild && typeof card.firstElementChild.querySelector === "function" &&
          card.firstElementChild.querySelector("img")) return true;
    }
    return false;
  }

  function* presentationState(current, previous) {
    const cached = previous && current === previous.rendered ? previous : {source: current};
    const chinese = enabled && cached.chinese === undefined ? (yield* translated(cached.source)) : cached.chinese;
    return {source: cached.source, chinese, rendered: enabled ? chinese : cached.source, enabled};
  }

  function* text(node, force) {
    const revision = generation;
    const parent = node.parentElement;
    const current = node.data;
    const previous = textState.get(node);
    if (!force && previous && previous.enabled === enabled && current === previous.rendered) return;
    if (!previous && !current.trim()) return;
    if ((parent && (parent.isContentEditable ||
        (typeof parent.closest === "function" && parent.closest(protectedTextSelector)))) || launcherNews(parent)) {
      textState.delete(node);
      if (previous && current === previous.rendered && current !== previous.source) node.data = previous.source;
      return;
    }
    const next = yield* presentationState(current, previous);
    if (revision !== generation || !stillInDocument(node) || node.parentElement !== parent || node.data !== current) return;
    textState.set(node, next);
    if (current !== next.rendered) node.data = next.rendered;
  }

  function* attribute(element, name, force) {
    const revision = generation;
    const current = element.getAttribute(name);
    const values = attributeState.get(element);
    const previous = values && values.get(name);
    if (!force && previous && previous.enabled === enabled && current === previous.rendered) return;
    if (current === null || launcherNews(element)) {
      if (values) values.delete(name);
      if (current !== null && previous && current === previous.rendered && current !== previous.source)
        element.setAttribute(name, previous.source);
      return;
    }
    const next = yield* presentationState(current, previous);
    const live = attributeState.get(element);
    if (revision !== generation || !stillInDocument(element) || element.getAttribute(name) !== current ||
        (live && live.get(name)) !== previous) return;
    const stored = live || new Map();
    if (!live) attributeState.set(element, stored);
    stored.set(name, next);
    if (current !== next.rendered) element.setAttribute(name, next.rendered);
  }

  function* visit(node, force) {
    if (node.nodeType === 3) yield* text(node, force);
    else if (node.nodeType === 1 &&
        (typeof node.matches !== "function" || node.matches(presentationSelector))) {
      for (const name of presentationAttributes) yield* attribute(node, name, force);
    }
  }

  function* scan(root, force) {
    if (!stillInDocument(root)) return;
    yield* visit(root, force);
    if (root.nodeType !== 1 && root.nodeType !== 9 && root.nodeType !== 11) return;
    const walker = document.createTreeWalker(root, NodeFilter.SHOW_ELEMENT | NodeFilter.SHOW_TEXT);
    let node;
    while (stillInDocument(root) && (node = walker.nextNode()) !== null) {
      const parent = node.parentNode;
      if (stillInDocument(node)) yield* visit(node, force);
      yield;
      if (!stillInDocument(node) || node.parentNode !== parent) {
        if (stillInDocument(root)) roots.add(root);
        return;
      }
    }
  }

  function stillInDocument(node) {
    return node.isConnected !== false && (!node.ownerDocument || node.ownerDocument === document);
  }

  function forgetAddedAttribute(record) {
    if (record.oldValue !== null || !presentationAttributes.includes(record.attributeName)) return;
    const values = attributeState.get(record.target);
    if (values) values.delete(record.attributeName);
  }

  let roots = new Set();
  let rootBatch;
  let rootIterator;
  const changedText = new Set();
  const attributes = new Map();
  const batches = [];
  const mutationLimit = 2048;
  let queuedMutations = 0;
  let rescanNeeded = false;
  let collectNext = false;
  let generation = 0;
  let appliedGeneration = -1;
  let started = false;
  let timerPending = false;
  let cursor;
  let collecting;
  let collectingCost = 0;
  const asynchronous = typeof window.setTimeout === "function";

  function clearMutations() {
    batches.length = queuedMutations = collectingCost = 0;
    collecting = rootBatch = rootIterator = null;
    roots.clear();
    changedText.clear();
    attributes.clear();
  }

  function requireRescan() {
    clearMutations();
    rescanNeeded = true;
  }

  function queueMutations(records) {
    if (!records.length) return;
    let cost = records.length;
    for (const record of records) {
      if (record.type === "attributes") forgetAddedAttribute(record);
      else if (record.type === "childList") cost += record.addedNodes.length;
    }
    if (rescanNeeded) return;
    if (queuedMutations + cost > mutationLimit) {
      requireRescan();
      return;
    }
    queuedMutations += cost;
    batches.push({records, cost});
  }

  function* collect(records) {
    for (const record of records) {
      if (record.type === "characterData") {
        changedText.add(record.target);
      } else if (record.type === "attributes") {
        const {target, attributeName} = record;
        if (textPolicyAttributes.includes(attributeName)) {
          roots.add(target);
        } else if (presentationAttributes.includes(attributeName)) {
          if (!attributes.has(target)) attributes.set(target, new Set());
          attributes.get(target).add(attributeName);
        }
      } else {
        for (const node of record.addedNodes) {
          roots.add(node);
          yield;
        }
      }
      yield;
    }
  }

  function* visitChanges(target, names) {
    if (stillInDocument(target)) {
      for (const name of names) yield* attribute(target, name, false);
    }
  }

  function collectStep() {
    if (!collecting && batches.length) {
      const {records, cost} = batches.shift();
      collecting = collect(records);
      collectingCost = cost;
    }
    if (!collecting) return false;
    if (collecting.next().done) {
      queuedMutations -= collectingCost;
      collecting = null;
      collectingCost = 0;
    }
    if (changedText.size + attributes.size + roots.size + (rootBatch ? rootBatch.size : 0) > mutationLimit)
      requireRescan();
    return true;
  }

  function* scanLanguage(revision) {
    yield* scan(document, true);
    if (revision === 0 || document.visibilityState === "hidden") return;
    const notify = () => {
      if (generation === revision) nativeState(6);
    };
    if (typeof window.requestAnimationFrame === "function") window.requestAnimationFrame(notify);
    else notify();
  }

  function reconcileStep() {
    if (started && appliedGeneration !== generation) {
      appliedGeneration = generation;
      const root = document.documentElement;
      if (root) root.lang = enabled ? "zh-CN" : "en";
      if (displayStyle) displayStyle.disabled = !enabled;
      clearMutations();
      rescanNeeded = false;
      cursor = scanLanguage(generation);
    } else if (!cursor && rescanNeeded && started) {
      rescanNeeded = false;
      cursor = scan(document, true);
    }
    if (cursor) {
      if (cursor.next().done) cursor = null;
      return true;
    }
    if (attributes.size) {
      const [target, names] = attributes.entries().next().value;
      attributes.delete(target);
      cursor = visitChanges(target, names);
      return true;
    }
    if (changedText.size) {
      const node = changedText.values().next().value;
      changedText.delete(node);
      if (stillInDocument(node)) cursor = text(node, false);
      return true;
    }
    if (!rootIterator && !collecting && roots.size) {
      rootBatch = roots;
      rootIterator = rootBatch.values();
      roots = new Set();
    }
    if (rootIterator) {
      const {value: node, done} = rootIterator.next();
      if (done) {
        rootBatch = rootIterator = null;
        return true;
      }
      let parent = node.parentElement;
      while (parent && !rootBatch.has(parent)) parent = parent.parentElement;
      if (!parent) cursor = scan(node, true);
      return true;
    }
    return false;
  }

  function step() {
    collectNext = !collectNext;
    return collectNext ? collectStep() || reconcileStep() : reconcileStep() || collectStep();
  }

  function drain() {
    if (typeof observer.takeRecords === "function") {
      queueMutations(observer.takeRecords());
    }
    if (!asynchronous) {
      while (step()) {}
      timerPending = false;
      return;
    }
    const now = typeof performance !== "undefined" && typeof performance.now === "function"
      ? () => performance.now() : () => Date.now();
    const deadline = now() + 3;
    for (let work = 0; work < 192 && (work === 0 || now() < deadline); ++work) {
      if (!step()) {
        timerPending = false;
        return;
      }
    }
    window.setTimeout(drain, 0);
  }

  function scheduleRefresh() {
    if (timerPending) return;
    timerPending = true;
    if (asynchronous) window.setTimeout(drain, 0);
    else drain();
  }

  const observer = new MutationObserver((records) => {
    if (!records.length) return;
    queueMutations(records);
    scheduleRefresh();
  });

  function installDisplayFont() {
    // Keep the host's numeric font and CJK fallback in the fixed-height timecode strip.
    if (component === "timecode") return;
    if (!document.head || typeof document.createElement !== "function") return;
    const style = document.createElement("style");
    style.setAttribute("data-notch-chinese-display-font", "Microsoft YaHei UI");
    style.textContent = ':root,body,button,input,textarea,select{font-family:"Microsoft YaHei UI","Segoe UI",sans-serif!important}';
    document.head.appendChild(style);
    displayStyle = style;
    style.disabled = !enabled;
  }

  function start() {
    if (started) return;
    started = true;
    installDisplayFont();
    observer.observe(document, {
      subtree: true,
      childList: true,
      characterData: true,
      attributes: true,
      attributeFilter: presentationAttributes.concat(textPolicyAttributes),
      attributeOldValue: true,
    });
    scheduleRefresh();
  }

  function setDisplayEnabled(value) {
    if (enabled === Boolean(value)) return;
    enabled = Boolean(value);
    ++generation;
    cursor = null;
    if (started) scheduleRefresh();
  }

  let channel = null;
  if (typeof BroadcastChannel === "function") {
    try {
      channel = new BroadcastChannel("notch-chinese-display-v1");
      channel.onmessage = (event) => {
        if (nativeState()) return;
        if (event && typeof event.data === "boolean") setDisplayEnabled(event.data);
      };
    } catch (_) {
      channel = null;
    }
  }
  if (typeof window.addEventListener === "function") {
    window.addEventListener("keydown", (event) => {
      if (event.isComposing || editingTarget(event.target || document.activeElement)) {
        nativeState(4);
        return;
      }
      if (nativeState()) return; // native key-up owns toggles; avoid double switching
      if (eventKeyCode(event.key) !== hotkey || event.repeat || event.ctrlKey || event.altKey || event.shiftKey || event.metaKey) return;
      setDisplayEnabled(!enabled);
      if (channel) channel.postMessage(enabled);
    }, true);
  }

  window.notchChineseDisplay = Object.freeze({
    component,
    setEnabled(value) {
      if (nativeState(value ? 2 : 1)) return;
      setDisplayEnabled(value);
      if (channel) channel.postMessage(enabled);
    },
    enabled() { return enabled; },
    hotkey() { return keyName(hotkey); },
    setHotkey(key) {
      if (typeof key !== "string" || !keyCode(key)) return false;
      return nativeState(3, keyCode(key));
    },
    translate,
  });
  nativeState();
  if (typeof window.addEventListener === "function") {
    window.addEventListener("focusin", renewEditing, true);
    window.addEventListener("focus", renewEditing, true);
    window.addEventListener("mousedown", renewEditing, true);
    window.addEventListener("focusout", () => { nativeState(5); }, true);
  }
  if (typeof window.setInterval === "function") window.setInterval(() => { nativeState(); }, 100);
  if (document.readyState === "loading") {
    document.addEventListener("DOMContentLoaded", start, {once: true});
  } else {
    start();
  }
})();

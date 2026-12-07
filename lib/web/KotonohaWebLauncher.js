// Web launch form: turns a per-game launch schema plus typed user choices
// into command-line arguments and engine settings. The HTML shell owns the
// pre-game UI on WASM; the ImGui launcher stays available for desktop,
// Android and diagnostics. Pure functions live in this file so they can be
// tested with Node without a browser.
(function (root, factory) {
  'use strict';
  const api = factory();
  if (typeof module === 'object' && module.exports)
    module.exports = api;
  else
    root.KotonohaWebLauncher = api;
})(typeof globalThis !== 'undefined' ? globalThis : this, function () {
  'use strict';

  function isObject(value) {
    return value !== null && typeof value === 'object' && !Array.isArray(value);
  }

  // Defaults come from the schema only. Stored values are applied later and
  // never invent keys that the schema does not know.
  function defaults(schema) {
    const values = {};
    for (const option of schema?.options || [])
      if (Array.isArray(option.values) && option.values.length)
        values[option.id] = option.values[0];
    for (const setting of schema?.settings || [])
      if (setting.default !== undefined)
        values[setting.id] = setting.default;
    return values;
  }

  function validSetting(setting, value) {
    if (setting.type === 'number' || setting.type === 'range')
      return Number.isFinite(value) &&
        (setting.min === undefined || value >= setting.min) &&
        (setting.max === undefined || value <= setting.max);
    if (setting.type === 'boolean')
      return typeof value === 'boolean';
    if (setting.type === 'color')
      return typeof value === 'string' && /^#[0-9a-f]{6}$/i.test(value);
    if (setting.type === 'select')
      return typeof value === 'string' &&
        (!Array.isArray(setting.values) || setting.values.includes(value));
    return typeof value === 'string' && value.length <= 4096;
  }

  // Rebuild typed values from possibly tampered storage.
  function sanitize(schema, stored) {
    const values = defaults(schema);
    if (!isObject(stored) || !isObject(schema))
      return values;
    for (const option of schema.options || []) {
      const value = stored[option.id];
      if (typeof value === 'string' &&
          (!Array.isArray(option.values) || option.values.includes(value)))
        values[option.id] = value;
    }
    for (const setting of schema.settings || []) {
      const value = stored[setting.id];
      if (value !== undefined && validSetting(setting, value))
        values[setting.id] = value;
    }
    return values;
  }

  // argv additions: the mounted source, mounted files, then option flags.
  // Paths always come from the mount table, never from user text.
  function argumentsFor(schema, values, mounted) {
    const args = [];
    const mounts = isObject(mounted) ? mounted : {};
    if (schema?.source?.arg) {
      const path = mounts[schema.source.id || 'source'] ||
        schema.source.defaultPath;
      if (typeof path === 'string' && path)
        args.push(schema.source.arg, path);
    }
    for (const file of schema?.files || []) {
      const path = mounts[file.id];
      if (typeof path === 'string' && path)
        args.push(file.arg, path);
    }
    for (const option of schema?.options || []) {
      const mapping = option.args && option.args[values?.[option.id]];
      if (Array.isArray(mapping))
        for (const value of mapping)
          if (typeof value === 'string' && value)
            args.push(value);
    }
    return args;
  }

  // Only keys declared by the schema reach settings.json, so a stale or
  // hostile stored value cannot change unrelated engine settings.
  function settingsPatch(schema, values) {
    const patch = {};
    for (const setting of schema?.settings || []) {
      if (!setting.json || values?.[setting.id] === undefined)
        continue;
      if (!validSetting(setting, values[setting.id]))
        continue;
      if (setting.type === 'color') {
        const color = values[setting.id].slice(1);
        patch[setting.json] = [
          Number.parseInt(color.slice(0, 2), 16),
          Number.parseInt(color.slice(2, 4), 16),
          Number.parseInt(color.slice(4, 6), 16),
          255
        ];
      } else {
        patch[setting.json] = values[setting.id];
      }
    }
    return patch;
  }

  function storageKey(schema) {
    return 'kotonoha-launch:' + String(schema?.game || 'game');
  }

  // Writes the files picked in the form into the virtual filesystem and
  // returns the mount table consumed by argumentsFor(). Paths are built from
  // schema ids, never from the user-provided file name.
  async function mountFiles(module, schema, selected, root) {
    const mounts = {};
    const fs = module && module.FS;
    if (!fs || !isObject(selected))
      return mounts;
    const base = root || '/launch/' + String(schema?.game || 'game');
    if (typeof fs.mkdirTree === 'function')
      fs.mkdirTree(base);
    else if (typeof fs.mkdir === 'function')
      try { fs.mkdir(base); } catch (_) { /* already exists */ }
    for (const entry of schema?.files || []) {
      const file = selected[entry.id];
      if (!file || typeof file.arrayBuffer !== 'function')
        continue;
      const name = String(file.name || '');
      const dot = name.lastIndexOf('.');
      const extension = dot > 0 ? name.slice(dot) : '';
      const path = base + '/' + entry.id + extension;
      const bytes = new Uint8Array(await file.arrayBuffer());
      fs.writeFile(path, bytes);
      mounts[entry.id] = path;
    }
    return mounts;
  }

  // Small, typed merge used before the game starts. Unknown keys already in
  // settings.json are preserved.
  function mergeSettings(current, patch) {
    const merged = isObject(current) ? Object.assign({}, current) : {};
    if (isObject(patch))
      for (const [key, value] of Object.entries(patch))
        merged[key] = value;
    return merged;
  }

  function loadStored(storage, schema) {
    try {
      const raw = storage && storage.getItem(storageKey(schema));
      return raw ? sanitize(schema, JSON.parse(raw)) : defaults(schema);
    } catch (_) {
      return defaults(schema);
    }
  }

  function saveStored(storage, schema, values) {
    try {
      if (storage)
        storage.setItem(storageKey(schema),
          JSON.stringify(sanitize(schema, values)));
    } catch (_) { /* private mode or quota: the launch still works */ }
  }

  function writeSettings(module, path, patch) {
    const fs = module && module.FS;
    if (!fs || typeof path !== 'string' || !path ||
        typeof fs.writeFile !== 'function')
      return false;
    const slash = path.lastIndexOf('/');
    const directory = slash > 0 ? path.slice(0, slash) : '/';
    if (typeof fs.mkdirTree === 'function')
      fs.mkdirTree(directory);
    let current = {};
    try {
      current = JSON.parse(new TextDecoder().decode(fs.readFile(path)));
    } catch (_) { /* no settings yet */ }
    fs.writeFile(path,
      new TextEncoder().encode(JSON.stringify(mergeSettings(current, patch))));
    if (typeof globalThis.KotonohaSyncSave === 'function')
      globalThis.KotonohaSyncSave();
    return true;
  }

  // Applies the form to a live Module right before the game starts. The
  // arguments array is mutated, never replaced: Emscripten's programArgs
  // keeps a reference to it. Flags already supplied by the caller (tests,
  // power users) keep their value instead of being duplicated.
  async function prepare(module, schema, state) {
    const result = {args: [], settings: {}};
    if (!module || !Array.isArray(module.arguments))
      return result;
    const args = module.arguments;
    const mounts = await mountFiles(module, schema, state && state.files);
    const wanted = argumentsFor(schema, state && state.values, mounts);
    result.args = wanted;
    for (let index = 0; index < wanted.length;) {
      const token = wanted[index];
      const hasValue = token.startsWith('--') && index + 1 < wanted.length &&
        !wanted[index + 1].startsWith('--');
      const end = hasValue ? index + 2 : index + 1;
      if (!args.includes(token))
        args.push(...wanted.slice(index, end));
      index = end;
    }
    const patch = settingsPatch(schema, state && state.values);
    result.settings = patch;
    if (Object.keys(patch).length && schema?.settingsPath &&
        !args.includes('--config')) {
      if (writeSettings(module, schema.settingsPath, patch))
        args.push('--config', schema.settingsPath);
    }
    return result;
  }

  // Builds the form fields. The returned state is live: values update on
  // change and chosen files stay in memory until prepare() mounts them.
  function createForm(container, schema, document, storage) {
    const doc = document || globalThis.document;
    if (!container || !doc)
      return {values: defaults(schema), files: {}};
    const values = loadStored(storage || globalThis.localStorage, schema);
    const files = {};
    const save = () => saveStored(storage || globalThis.localStorage,
      schema, values);
    const fieldset = doc.createElement('fieldset');
    fieldset.id = 'kotonoha-launch-fields';
    const legend = doc.createElement('legend');
    legend.textContent = schema.title || 'Launch options';
    fieldset.appendChild(legend);
    const add = (entry, input) => {
      const label = doc.createElement('label');
      label.textContent = entry.label || entry.id;
      label.appendChild(input);
      fieldset.appendChild(label);
    };
    for (const option of schema.options || []) {
      const select = doc.createElement('select');
      for (const value of option.values || []) {
        const item = doc.createElement('option');
        item.value = value;
        item.textContent = value;
        select.appendChild(item);
      }
      select.value = values[option.id];
      select.addEventListener('change', () => {
        values[option.id] = select.value;
        save();
      });
      add(option, select);
    }
    for (const setting of schema.settings || []) {
      let input;
      if (setting.type === 'boolean') {
        input = doc.createElement('input');
        input.type = 'checkbox';
        input.checked = Boolean(values[setting.id]);
        input.addEventListener('change', () => {
          values[setting.id] = input.checked;
          save();
        });
      } else if (setting.type === 'color') {
        input = doc.createElement('input');
        input.type = 'color';
        input.value = values[setting.id];
        input.addEventListener('change', () => {
          if (validSetting(setting, input.value)) {
            values[setting.id] = input.value.toLowerCase();
            save();
          }
        });
      } else if (setting.type === 'number' || setting.type === 'range') {
        input = doc.createElement('input');
        input.type = setting.type === 'range' ? 'range' : 'number';
        input.step = setting.step ??
          (setting.type === 'range' ? 'any' : '1');
        if (setting.min !== undefined) input.min = setting.min;
        if (setting.max !== undefined) input.max = setting.max;
        input.value = values[setting.id];
        input.addEventListener('change', () => {
          const number = Number(input.value);
          if (validSetting(setting, number)) {
            values[setting.id] = number;
            save();
          }
        });
      } else {
        input = doc.createElement('select');
        for (const value of setting.values || []) {
          const item = doc.createElement('option');
          item.value = String(value);
          item.textContent = String(value);
          input.appendChild(item);
        }
        input.value = String(values[setting.id] ?? '');
        input.addEventListener('change', () => {
          values[setting.id] = input.value;
          save();
        });
      }
      add(setting, input);
    }
    for (const file of schema.files || []) {
      const input = doc.createElement('input');
      input.type = 'file';
      if (file.accept)
        input.accept = file.accept;
      input.addEventListener('change', () => {
        files[file.id] = input.files && input.files[0] ? input.files[0] : null;
      });
      add(file, input);
    }
    container.appendChild(fieldset);
    return {values, files};
  }

  return {defaults, sanitize, argumentsFor, settingsPatch, storageKey,
    mountFiles, mergeSettings, loadStored, saveStored, writeSettings, prepare,
    createForm};
});

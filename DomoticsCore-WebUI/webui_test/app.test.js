'use strict';
const test = require('node:test');
const assert = require('node:assert');
const { makeApp, settingsContext, closeAll, personEvent, personTypes } = require('./harness');

const live = [];
function boot(options) {
    const e = makeApp(options);
    live.push(e);
    return e;
}

// An exception inside a handler goes to jsdom's console, not to the test.
test.afterEach(() => {
    const errors = live.flatMap(e => e.errors);
    live.length = 0;
    closeAll();
    assert.deepStrictEqual(errors.map(String), []);
});

function mountSettings(env, ctx) {
    const card = env.app.createContextCard(ctx);
    env.document.getElementById('settingsGrid').appendChild(card);
    return card;
}

test('a field renders under the id contextId_name', () => {
    const env = boot();
    const T = env.app.WebUIFieldType;
    const card = mountSettings(env, settingsContext(env.app, 'mqtt_settings', [
        { name: 'broker', label: 'Broker', type: T.Text, value: 'broker.local' },
    ]));
    const input = env.document.getElementById('mqtt_settings_broker');
    assert.ok(input, 'no element under mqtt_settings_broker');
    assert.strictEqual(input.value, 'broker.local');
    assert.ok(card.querySelector('.btn-edit'), 'a settings card has an Edit button');
});

// Cancel used to look fields up by their bare name, which matches nothing.
test('Cancel puts back what the fields held when Edit was pressed', () => {
    const env = boot();
    const T = env.app.WebUIFieldType;
    const card = mountSettings(env, settingsContext(env.app, 'mqtt_settings', [
        { name: 'broker', label: 'Broker', type: T.Text, value: 'broker.local' },
        { name: 'enabled', label: 'Enabled', type: T.Boolean, value: 'true' },
    ]));
    card.querySelector('.btn-edit').click();
    const broker = env.document.getElementById('mqtt_settings_broker');
    const enabled = env.document.getElementById('mqtt_settings_enabled');
    broker.value = 'typo.example';
    enabled.checked = false;

    card.querySelector('.btn-cancel').click();

    assert.strictEqual(broker.value, 'broker.local');
    assert.strictEqual(enabled.checked, true);
    assert.strictEqual(card.dataset.editing, 'false');
});

// A refusal the device names is shown under the field it refused.
test('a refused setting shows the device\'s reason under its field', async () => {
    const env = boot({ routes: {
        '/api/ui/token': { body: { token: 'token-1' } },
        '/api/ui/action': { body: { success: false, error: 'Port must be 1-65535' } },
    } });
    const T = env.app.WebUIFieldType;
    mountSettings(env, settingsContext(env.app, 'mqtt_settings', [
        { name: 'port', label: 'Port', type: T.Number, value: '1883' },
    ]));

    const result = await env.app.sendUICommand('mqtt_settings', 'port', '99999');

    assert.strictEqual(result.success, false);
    const row = env.document.getElementById('mqtt_settings_port').closest('.field-row');
    const msg = row.querySelector('.field-error');
    assert.ok(msg, 'no message under the field');
    assert.strictEqual(msg.textContent, 'Port must be 1-65535');
    const action = env.calls.find(c => c.url.startsWith('/api/ui/action'));
    assert.strictEqual(action.method, 'POST');
    assert.strictEqual(action.headers['X-DC-Token'], 'token-1');
});

test('a refusal with no body names the transport status', async () => {
    const env = boot({ routes: {
        '/api/ui/token': { body: { token: 'token-1' } },
        '/api/ui/action': { status: 401, body: {} },
    } });
    const T = env.app.WebUIFieldType;
    mountSettings(env, settingsContext(env.app, 'mqtt_settings', [
        { name: 'port', label: 'Port', type: T.Number, value: '1883' },
    ]));

    assert.strictEqual(await env.app.sendUICommand('mqtt_settings', 'port', '1884'), null);
    const row = env.document.getElementById('mqtt_settings_port').closest('.field-row');
    assert.strictEqual(row.querySelector('.field-error').textContent, 'Authentication required');
});

// The shipped page boots itself on DOMContentLoaded; under test only the cases do.
test('loading the page starts nothing on its own', async () => {
    const env = boot();
    await new Promise(r => setTimeout(r, 50));
    assert.deepStrictEqual(env.calls, []);
});

// A token gone stale with a reboot: one refetch and one retry, then success.
test('a 403 refetches the token once and retries with the new one', async () => {
    const tokens = [{ body: { token: 'token-1' } }, { body: { token: 'token-2' } }];
    const env = boot({ routes: {
        '/api/ui/token': tokens,
        '/api/ui/action': (url, opts) => opts.headers['X-DC-Token'] === 'token-2'
            ? { body: { success: true } } : { status: 403, body: {} },
    } });
    const T = env.app.WebUIFieldType;
    const card = env.app.createContextCard(settingsContext(env.app, 'mqtt_settings', [
        { name: 'port', label: 'Port', type: T.Number, value: '1883' },
    ]));
    env.document.getElementById('settingsGrid').appendChild(card);

    const result = await env.app.sendUICommand('mqtt_settings', 'port', '1884');

    assert.deepStrictEqual(result, { success: true });
    const actions = env.calls.filter(c => c.url.startsWith('/api/ui/action'));
    assert.deepStrictEqual(actions.map(a => a.headers['X-DC-Token']), ['token-1', 'token-2']);
    assert.strictEqual(card.querySelector('.field-error'), null);
});

// QuickControls was named by the schema and drawn nowhere.
test('a QuickControls context is drawn as a card in the quick-controls area', () => {
    const env = boot();
    const L = env.app.WebUILocation;
    env.app.uiSchema = [
        { contextId: 'qc_id', title: 'Quick', location: L.QuickControls, alwaysInteractive: false, fields: [] },
        { contextId: 'other', title: 'Other', location: L.Dashboard, alwaysInteractive: false, fields: [] },
    ];
    env.app.renderUI();
    const area = env.document.getElementById('quickControlsGrid');
    assert.ok(area, 'the page has no quick-controls area');
    assert.strictEqual(area.children.length, 1);
    assert.ok(area.textContent.includes('Quick'), 'the card of qc_id is not in the area');
    assert.ok(!area.textContent.includes('Other'), 'a Dashboard card leaked into the area');
});

// Issue #142: a refusal message goes when the person starts correcting it,
// and only then.
function refusalCard(env, routes) {
    const T = env.app.WebUIFieldType;
    const ctx = settingsContext(env.app, 'mqtt_settings', [
        { name: 'port', label: 'Port', type: T.Number, value: '1883' },
        { name: 'broker', label: 'Broker', type: T.Text, value: 'broker.local' },
        { name: 'qos', label: 'QoS', type: T.Select, value: '0', options: ['0', '1', '2'] },
        { name: 'enabled', label: 'Enabled', type: T.Boolean, value: 'true' },
    ]);
    env.app.uiSchema = [ctx];
    const card = mountSettings(env, ctx);
    return card;
}
function messageUnder(env, id) {
    const msg = env.document.getElementById(id).closest('.field-row').querySelector('.field-error');
    return msg ? msg.textContent : null;
}

test('typing in a refused field takes its message away at the first character', () => {
    const env = boot();
    const card = refusalCard(env);
    card.querySelector('.btn-edit').click();
    env.app.showActionError('mqtt_settings', 'port', 'Port must be 1-65535');
    const port = env.document.getElementById('mqtt_settings_port');

    port.value = '1';
    personEvent(port, 'input');

    assert.strictEqual(messageUnder(env, 'mqtt_settings_port'), null);
    assert.ok(!port.closest('.field-row').classList.contains('has-error'));
});

test('picking another value in a refused list or switch takes its message away', () => {
    const env = boot();
    const card = refusalCard(env);
    card.querySelector('.btn-edit').click();
    env.app.showActionError('mqtt_settings', 'qos', 'QoS refused');
    env.app.showActionError('mqtt_settings', 'enabled', 'Cannot enable');
    const qos = env.document.getElementById('mqtt_settings_qos');
    const enabled = env.document.getElementById('mqtt_settings_enabled');

    qos.value = '1';
    personEvent(qos, 'change');
    assert.strictEqual(messageUnder(env, 'mqtt_settings_qos'), null);
    assert.strictEqual(messageUnder(env, 'mqtt_settings_enabled'), 'Cannot enable');

    enabled.click();  // jsdom fires the switch's change as a browser does
    assert.strictEqual(messageUnder(env, 'mqtt_settings_enabled'), null);
});

test('correcting one refused field leaves the other field\'s message', () => {
    const env = boot();
    const card = refusalCard(env);
    card.querySelector('.btn-edit').click();
    env.app.showActionError('mqtt_settings', 'port', 'Port must be 1-65535');
    env.app.showActionError('mqtt_settings', 'broker', 'Broker is empty');

    personTypes(env.document.getElementById('mqtt_settings_port'), '1883');

    assert.strictEqual(messageUnder(env, 'mqtt_settings_port'), null);
    assert.strictEqual(messageUnder(env, 'mqtt_settings_broker'), 'Broker is empty');
});

test('a redraw by an update leaves the refusal message where it is', () => {
    const env = boot();
    refusalCard(env);
    env.app.showActionError('mqtt_settings', 'port', 'Port must be 1-65535');
    env.app.showActionError('mqtt_settings', null, 'Settings not saved');

    // The tick writes new values and dispatches its own change events.
    env.app.updateDashboard({ mqtt_settings: { port: '1884', broker: 'other.local', enabled: 'false' } });

    assert.strictEqual(env.document.getElementById('mqtt_settings_port').value, '1884');
    assert.strictEqual(messageUnder(env, 'mqtt_settings_port'), 'Port must be 1-65535');
    assert.strictEqual(env.document.querySelector('.card-error').textContent, 'Settings not saved');
});

test('a corrected field refused again shows the new reason', async () => {
    const env = boot({ routes: {
        '/api/ui/token': { body: { token: 'token-1' } },
        '/api/ui/action': [
            { body: { success: false, error: 'Port must be 1-65535' } },
            { body: { success: false, error: 'Port 1 is reserved' } },
        ],
    } });
    const card = refusalCard(env);
    env.app.startPolling = () => {};
    env.app.stopPolling = () => {};
    const port = env.document.getElementById('mqtt_settings_port');
    const save = async () => {
        card.querySelector('.btn-save').click();
        while (card.dataset.editing === 'true') await new Promise(r => setTimeout(r, 50));
    };

    card.querySelector('.btn-edit').click();
    personTypes(port, '70000');
    await save();
    assert.strictEqual(messageUnder(env, 'mqtt_settings_port'), 'Port must be 1-65535');

    card.querySelector('.btn-edit').click();
    assert.strictEqual(messageUnder(env, 'mqtt_settings_port'), 'Port must be 1-65535');
    personTypes(port, '1');
    assert.strictEqual(messageUnder(env, 'mqtt_settings_port'), null);
    await save();
    assert.strictEqual(messageUnder(env, 'mqtt_settings_port'), 'Port 1 is reserved');
});

// Issue #471: Edit is how the person gets to correct a refused save, so the
// refusals stay through it. Everything here goes through the real Edit and Save.
function refusingDevice() {
    return { routes: {
        '/api/ui/token': { body: { token: 'token-1' } },
        '/api/ui/action': (url) => {
            const field = new URL(url, 'http://device.local/').searchParams.get('field');
            if (field === 'port') return { body: { success: false, error: 'Port must be 1-65535' } };
            if (field === 'broker') return { body: { success: false, error: 'Broker is empty' } };
            return { body: { success: true } };
        },
    } };
}

async function refusedSave(env) {
    const card = refusalCard(env);
    env.app.startPolling = () => {};
    env.app.stopPolling = () => {};
    card.querySelector('.btn-edit').click();
    personTypes(env.document.getElementById('mqtt_settings_port'), '99999');
    personTypes(env.document.getElementById('mqtt_settings_broker'), '');
    card.querySelector('.btn-save').click();
    while (card.dataset.editing === 'true') await new Promise(r => setTimeout(r, 50));
    assert.strictEqual(messageUnder(env, 'mqtt_settings_port'), 'Port must be 1-65535');
    assert.strictEqual(messageUnder(env, 'mqtt_settings_broker'), 'Broker is empty');
    assert.ok(env.document.getElementById('mqtt_settings_port').disabled, 'fields are locked after Save');
    return card;
}

test('pressing Edit after a refused save keeps both messages', async () => {
    const env = boot(refusingDevice());
    const card = await refusedSave(env);

    card.querySelector('.btn-edit').click();

    assert.strictEqual(card.dataset.editing, 'true');
    assert.strictEqual(messageUnder(env, 'mqtt_settings_port'), 'Port must be 1-65535');
    assert.strictEqual(messageUnder(env, 'mqtt_settings_broker'), 'Broker is empty');
    assert.ok(env.document.getElementById('mqtt_settings_port').closest('.field-row').classList.contains('has-error'));
});

test('typing in the port after Edit takes only the port\'s message away', async () => {
    const env = boot(refusingDevice());
    const card = await refusedSave(env);
    card.querySelector('.btn-edit').click();
    const port = env.document.getElementById('mqtt_settings_port');

    port.value = '1';
    personEvent(port, 'input');

    assert.strictEqual(messageUnder(env, 'mqtt_settings_port'), null);
    assert.strictEqual(messageUnder(env, 'mqtt_settings_broker'), 'Broker is empty');
});

test('Cancel after a refused save leaves no message', async () => {
    const env = boot(refusingDevice());
    const card = await refusedSave(env);
    card.querySelector('.btn-edit').click();

    card.querySelector('.btn-cancel').click();

    assert.strictEqual(card.dataset.editing, 'false');
    assert.strictEqual(card.querySelector('.field-error'), null);
});

test('changing any field of a card takes the card\'s own message away', () => {
    const env = boot();
    const card = refusalCard(env);
    card.querySelector('.btn-edit').click();
    env.app.showActionError('mqtt_settings', null, 'Settings not saved');
    env.app.showActionError('mqtt_settings', 'port', 'Port must be 1-65535');
    assert.ok(card.querySelector('.card-error'));

    personTypes(env.document.getElementById('mqtt_settings_broker'), 'b');

    assert.strictEqual(card.querySelector('.card-error'), null);
    assert.strictEqual(messageUnder(env, 'mqtt_settings_port'), 'Port must be 1-65535');
});

// The WiFi card (#465): one Save is one request, its fields together, so the
// device never takes a name without the password, or a save in pieces.
function wifiCard(env, saveTogether) {
    const T = env.app.WebUIFieldType;
    const ctx = settingsContext(env.app, 'wifi_settings', [
        { name: 'wifi_enabled', label: 'Connect to Network', type: T.Boolean, value: 'true' },
        { name: 'ssid', label: 'Network SSID', type: T.Text, value: 'Home' },
        { name: 'sta_password', label: 'Password', type: T.Password, value: '' },
        { name: 'ap_enabled', label: 'Enable Access Point', type: T.Boolean, value: 'false' },
    ]);
    if (saveTogether) ctx.saveTogether = true;
    env.app.uiSchema = [ctx];
    env.app.startPolling = () => {};
    env.app.stopPolling = () => {};
    return mountSettings(env, ctx);
}

async function editAndSave(env, card) {
    card.querySelector('.btn-edit').click();
    personTypes(env.document.getElementById('wifi_settings_ssid'), 'Cafe');
    personTypes(env.document.getElementById('wifi_settings_sta_password'), 'cafe-pass');
    const ap = env.document.getElementById('wifi_settings_ap_enabled');
    ap.checked = true;
    personEvent(ap, 'change');
    card.querySelector('.btn-save').click();
    while (card.dataset.editing === 'true') await new Promise(r => setTimeout(r, 50));
}

function actions(env) {
    return env.calls.filter(c => c.url.startsWith('/api/ui/action'))
        .map(c => new URL(c.url, 'http://device.local/').searchParams);
}

test('a card that saves together sends its whole save in one request', async () => {
    const env = boot({ routes: {
        '/api/ui/token': { body: { token: 'token-1' } },
        '/api/ui/action': { body: { success: true } },
    } });
    const card = wifiCard(env, true);

    await editAndSave(env, card);

    const sent = actions(env);
    assert.strictEqual(sent.length, 1, 'the save went in more than one request');
    assert.strictEqual(sent[0].get('contextId'), 'wifi_settings');
    assert.strictEqual(sent[0].get('field'), 'save');
    assert.deepStrictEqual(JSON.parse(sent[0].get('value')),
        { ssid: 'Cafe', sta_password: 'cafe-pass', ap_enabled: true });
    assert.strictEqual(env.document.getElementById('wifi_settings_ap_enabled').checked, true);
});

test('a save refused whole shows the reason under its field and draws its ticks back', async () => {
    const env = boot({ routes: {
        '/api/ui/token': { body: { token: 'token-1' } },
        '/api/ui/action': { body: { success: false, error: 'SSID required', field: 'ssid' } },
    } });
    const card = wifiCard(env, true);

    await editAndSave(env, card);

    assert.strictEqual(actions(env).length, 1);
    assert.strictEqual(messageUnder(env, 'wifi_settings_ssid'), 'SSID required');
    assert.strictEqual(env.document.getElementById('wifi_settings_ap_enabled').checked, false,
        'a tick of a refused save is still drawn as taken');
});

test('a card without saveTogether still sends one request a field', async () => {
    const env = boot({ routes: {
        '/api/ui/token': { body: { token: 'token-1' } },
        '/api/ui/action': { body: { success: true } },
    } });
    const card = wifiCard(env, false);

    await editAndSave(env, card);

    assert.deepStrictEqual(actions(env).map(p => p.get('field')), ['ssid', 'sta_password', 'ap_enabled']);
});

// jsdom lays nothing out: these read the stylesheet's rules that keep the page
// inside a phone's screen (#525).
const fs = require('node:fs');
const path = require('node:path');
const css = fs.readFileSync(path.join(__dirname, '..', 'webui_src', 'style.css'), 'utf8')
    .replace(/\/\*[\s\S]*?\*\//g, '');

// The rules of the last `@media (max-width: 767px)` block, as `selector -> body`.
function phoneRules() {
    const re = /@media\s*\(max-width:\s*767px\)\s*\{/g;
    let start = -1, m;
    while ((m = re.exec(css))) start = re.lastIndex;
    assert.ok(start >= 0, 'no @media (max-width: 767px) block');
    let depth = 1, i = start;
    for (; i < css.length && depth; i++) {
        if (css[i] === '{') depth++;
        else if (css[i] === '}') depth--;
    }
    const block = css.slice(start, i - 1);
    const rules = {};
    for (const r of block.matchAll(/([^{}]+)\{([^{}]*)\}/g)) {
        for (const sel of r[1].split(',')) rules[sel.trim()] = (rules[sel.trim()] || '') + r[2];
    }
    return rules;
}

test('no card is wider than a 360 px phone', () => {
    const m = css.match(/grid-template-columns:\s*repeat\(auto-fit,\s*minmax\(([^,]+),/);
    assert.ok(m, 'the grids rule was not found');
    assert.doesNotMatch(m[1].trim(), /^\d+px$/, `a card is at least ${m[1].trim()} wide, whatever the screen`);
});

test('under 768 px the header wraps and time and uptime get a line of their own', () => {
    const rules = phoneRules();
    assert.match(rules['.header'] || '', /flex-wrap:\s*wrap/, 'the header does not wrap on a phone');
    assert.match(rules['.header-center'] || '', /flex:\s*0 0 100%/, 'time and uptime share the line of the name');
    assert.match(rules['.header-center'] || '', /order:\s*3/, 'time and uptime are not put after the icons');
    assert.match(rules['.device-name'] || '', /white-space:\s*nowrap/, 'a long name wraps');
    assert.match(rules['.device-name'] || '', /text-overflow:\s*ellipsis/, 'a long name is not cut with an ellipsis');
    assert.match(rules['.header-left'] || '', /min-width:\s*0/, 'the name cannot shrink to leave room for the icons');
    assert.match(rules[':root'] || '', /--header-height:/, 'the header is not made taller for its second line');
});

test('the header height is set once, and the page under it follows it', () => {
    assert.doesNotMatch(css, /\b80px\s*-|(?<![-\w])(top|margin-top|height):\s*80px/,
        'a fixed 80px is left where the header height belongs');
    for (const sel of ['.content-wrapper', '.sidebar']) {
        const body = css.match(new RegExp(`\\n\\${sel}\\s*\\{([^}]*)\\}`));
        assert.ok(body, `no ${sel} rule`);
        assert.match(body[1], /var\(--header-height\)/, `${sel} does not follow the header height`);
    }
});

// Every rule of the stylesheet, with the query of the @media block it sits in
// (null outside one).
function allRules() {
    const rules = [];
    const add = (text, media) => {
        for (const r of text.matchAll(/([^{}]+)\{([^{}]*)\}/g)) {
            rules.push({ media, selectors: r[1].split(',').map(s => s.trim()), body: r[2] });
        }
    };
    let i = 0;
    while (i < css.length) {
        const at = css.indexOf('@media', i);
        if (at < 0) { add(css.slice(i), null); break; }
        add(css.slice(i, at), null);
        const open = css.indexOf('{', at);
        let j = open + 1, depth = 1;
        for (; j < css.length && depth; j++) {
            if (css[j] === '{') depth++;
            else if (css[j] === '}') depth--;
        }
        add(css.slice(open + 1, j - 1), css.slice(at + 6, open).trim());
        i = j;
    }
    return rules;
}

// A rule a screen 768 px wide or more gets: outside @media, or in a block
// whose query has no max-width under 768 px.
function onDesktop(media) {
    if (media === null) return true;
    for (const m of media.matchAll(/max-width:\s*(\d+(?:\.\d+)?)(px|em|rem)/g)) {
        const px = m[2] === 'px' ? Number(m[1]) : Number(m[1]) * 16;
        if (px < 768) return false;
    }
    return true;
}

test('from 768 px up, the rows of a card are laid out as before', () => {
    // `.field-row`, `.card-content .field-row`, `.field-row.x`: the row itself.
    const isRow = s => /\.field-row(?![\w-])[^\s>+~]*$/.test(s);
    // `.field-row input…`, `.card .field-row > select`: a field in the row.
    const isField = s => /\.field-row(?![\w-])[^\s>+~]*[\s>+~].*\b(input|select)\b/.test(s);
    for (const { media, selectors, body } of allRules()) {
        if (!onDesktop(media)) continue;
        const where = media ? ` (in @media ${media})` : '';
        for (const sel of selectors.filter(isRow)) {
            assert.doesNotMatch(body, /(^|[;\s])(column-)?gap:/, `a gap between label and value moves the desktop rows: ${sel}${where}`);
        }
        for (const sel of selectors.filter(isField)) {
            assert.doesNotMatch(body, /(min|max)-width:/, `${sel} is narrowed on the desktop too${where}`);
        }
    }
    const rules = phoneRules();
    assert.match(rules['.field-row'] || '', /gap:/, 'a phone loses the gap between label and value');
    assert.match(rules['.field-row select'] || '', /max-width:\s*60%/, 'a list is not narrowed on a phone');
    assert.match(rules['.field-row input[type="text"]'] || '', /min-width:\s*0/, 'a text box cannot shrink on a phone');
});

test('under 768 px a card\'s slider shrinks with its card', () => {
    const rules = phoneRules();
    const body = rules['.field-row input[type="range"]'] || '';
    assert.match(body, /max-width:\s*\d+%/, 'a slider keeps its 180px and leaves a narrow card');
    assert.match(body, /min-width:\s*0/, 'a slider cannot shrink on a phone');
});

test('at every width a component\'s badge is whole', () => {
    // `.field-value` may break anywhere at every width: the badge's rule must
    // hold at every width too, not only in the phone block.
    const sel = '.components-card .comp-status .field-value';
    const everywhere = allRules().filter(r => r.media === null && r.selectors.includes(sel)).map(r => r.body).join(';');
    assert.match(everywhere, /white-space:\s*nowrap/, 'the Enabled badge is cut over several lines on a desktop or a phone');
    assert.match(everywhere, /overflow-wrap:\s*normal/, 'the Enabled badge may break anywhere, like any .field-value');
    for (const { media, selectors, body } of allRules()) {
        if (media === null || !selectors.includes(sel)) continue;
        assert.doesNotMatch(body, /white-space:\s*normal|overflow-wrap:\s*anywhere/, `the badge is cut again in @media ${media}`);
    }
});

test('at every width a component\'s name gives way to its badge and switch', () => {
    // A long name with no space pushed every badge and switch out of the card
    // on a tablet or a computer (#573): the rules must hold outside @media,
    // and no block may take them back.
    const outside = sel => allRules().filter(r => r.media === null && r.selectors.includes(sel)).map(r => r.body).join(';');
    const row = outside('.components-card .comp-row');
    const name = outside('.components-card .comp-name');
    assert.match(row, /grid-template-columns:\s*minmax\(0,\s*1fr\)\s+auto\s+auto/,
        'the name keeps its whole width and pushes the badge and the switch out of the card');
    assert.match(name, /min-width:\s*0/, 'the name cannot shrink under its width');
    assert.match(name, /overflow-wrap:\s*anywhere/, 'a long name cannot wrap');
    assert.doesNotMatch(name, /text-overflow:\s*ellipsis|white-space:\s*nowrap/, 'a long name is cut, not wrapped');
    for (const { media, selectors, body } of allRules()) {
        if (media === null) continue;
        if (selectors.includes('.components-card .comp-row')) {
            assert.doesNotMatch(body, /grid-template-columns:\s*(?!minmax\(0,\s*1fr\)\s+auto\s+auto)/,
                `the name's column cannot shrink again in @media ${media}`);
        }
        if (selectors.includes('.components-card .comp-name')) {
            assert.doesNotMatch(body, /min-width:\s*(?!0\b)|overflow-wrap:\s*(?!anywhere)|white-space:\s*nowrap|text-overflow:\s*ellipsis/,
                `the name stops wrapping in @media ${media}`);
        }
    }
});

test('under 768 px the file row shrinks with its card', () => {
    const rules = phoneRules();
    assert.match(rules['.file-upload-container'] || '', /min-width:\s*0/, 'the file row cannot be narrower than its button and file name');
    assert.match(rules['.file-name'] || '', /min-width:\s*0/, 'the file name keeps its whole width and pushes the row out of its card');
});

// ---- The page says when the device has stopped answering (#566) ----

const BANNER = 'Device unreachable \u2014 retrying\u2026';

// A page with its schema loaded, polling one held tick at a time. `answer`
// plays the device for /api/ui/updates: a function that throws is no answer.
function pollingPage(answer) {
    const env = boot({ heldTicks: true, routes: {
        '/api/ui/token': { body: { token: 't' } },
        '/api/ui/updates': (url, opts) => answer(url, opts),
    } });
    env.app.uiSchema = [{ contextId: 'x', location: 0, fields: [] }];
    env.app.startPolling();
    return env;
}
const banner = env => env.document.getElementById('connectionBanner');
const shown = env => banner(env).textContent === BANNER && env.document.body.classList.contains('unreachable');
const quiet = env => banner(env).textContent === '' && !env.document.body.classList.contains('unreachable');

test('three updates with no answer: the page says the device is unreachable', async () => {
    let fail = false;
    const env = boot({ routes: {
        '/api/ui/token': { body: { token: 't' } },
        '/api/ui/updates': () => { if (fail) throw new Error('network'); return { body: [] }; },
    } });
    env.app.uiSchema = [{ contextId: 'x', location: 0, fields: [] }];   // schema already loaded
    fail = true;
    env.app.startPolling();
    await new Promise(r => setTimeout(r, 6500));                         // three 2 s ticks
    env.app.stopPolling();
    assert.match(env.document.body.textContent, /unreachable/i);
});

test('device gone: after three missed updates the banner is shown and the cards dimmed', async () => {
    const env = pollingPage(() => { throw new Error('network'); });
    await env.tick();
    await env.tick();
    assert.ok(quiet(env), 'two missed updates already show the banner');
    await env.tick();
    assert.ok(shown(env), 'no banner after three missed updates');
    // The cards are what the dimming rule targets.
    const css = require('node:fs').readFileSync(require('node:path').join(__dirname, '..', 'webui_src', 'style.css'), 'utf8');
    assert.match(css, /body\.unreachable\s+\.main-content\s*\{[^}]*opacity:\s*0\.6/);
    // The banner sits under the header.
    assert.strictEqual(env.document.querySelector('header.header').nextElementSibling, banner(env));
});

test('one lost update followed by one that arrives shows nothing', async () => {
    const replies = [null, { body: [] }, null, null, { body: [] }];
    const env = pollingPage(() => { const r = replies.shift(); if (!r) throw new Error('network'); return r; });
    for (let i = 0; i < 5; i++) {
        await env.tick();
        assert.ok(quiet(env), `banner shown after tick ${i + 1}`);
    }
});

test('device back: the next update takes the banner away and draws the new values', async () => {
    let back = false;
    const env = pollingPage(() => {
        if (!back) throw new Error('network');
        return { body: { system: { uptime: 42 } } };
    });
    let drawn = null;
    env.app.updateSystemInfo = s => { drawn = s; };
    await env.tick(); await env.tick(); await env.tick();
    assert.ok(shown(env));
    back = true;
    await env.tick();
    assert.ok(quiet(env), 'the banner stays after an update arrived');
    assert.deepStrictEqual(drawn, { uptime: 42 });
});

for (const status of [500, 503]) {
    test(`three updates answered ${status}: the banner is shown as for no answer`, async () => {
        const env = pollingPage(() => ({ status, body: {} }));
        await env.tick(); await env.tick();
        assert.ok(quiet(env));
        await env.tick();
        assert.ok(shown(env));
    });
}

test('the schema request of the first ticks counts the same way', async () => {
    const env = boot({ heldTicks: true, routes: {
        '/api/ui/updates': () => { throw new Error('network'); },
    } });
    env.app.startPolling();
    await env.tick(); await env.tick();
    assert.ok(quiet(env));
    await env.tick();
    assert.ok(shown(env));
    assert.ok(env.calls.every(c => c.url.startsWith('/api/ui/updates?schema=1')), 'the schema was not what was asked');
});

test('live stream lost: the page asks every tick again, and three missed show the banner', async () => {
    let fail = false;
    const env = pollingPage(() => {
        if (fail) throw new Error('network');
        return { body: { _sse: '/api/ui/events' } };
    });
    await env.tick();
    assert.strictEqual(env.sources.length, 1, 'no stream opened from the _sse hint');
    const es = env.sources[0];
    es.open();
    const before = env.calls.length;
    await env.tick();
    assert.strictEqual(env.calls.length, before, 'the tick asks while the stream runs');

    fail = true;
    es.fail();
    assert.strictEqual(es.readyState, env.window.EventSource.CLOSED, 'the broken stream is kept to reconnect on its own');
    assert.strictEqual(env.app.sseSource, null);
    await env.tick();
    assert.strictEqual(env.calls.length, before + 1, 'the tick does not ask again after the stream broke');
    await env.tick();
    assert.ok(quiet(env));
    await env.tick();
    assert.ok(shown(env), 'no banner after three missed updates once the stream broke');

    fail = false;
    await env.tick();
    assert.ok(quiet(env));
    assert.strictEqual(env.sources.length, 2, 'the stream is not taken back from the next _sse hint');
});

test('an update on the live stream takes the banner away', async () => {
    const env = pollingPage(() => ({ body: { _sse: '/api/ui/events' } }));
    await env.tick();
    env.app.setUnreachable(true);
    env.app.missedUpdates = 3;
    env.sources[0].open();
    env.sources[0].send({});
    assert.ok(quiet(env));
    assert.strictEqual(env.app.missedUpdates, 0);
});

test('a save that pauses the updates shows no banner', async () => {
    let calls = 0;
    const env = boot({ routes: {
        '/api/ui/token': { body: { token: 't' } },
        '/api/ui/updates': () => { calls++; return { body: [] }; },
        '/api/ui/action': { body: { success: true } },
    } });
    const T = env.app.WebUIFieldType;
    env.app.uiSchema = [{ contextId: 'x', location: 0, fields: [] }];
    const card = mountSettings(env, settingsContext(env.app, 'mqtt_settings', [
        { name: 'broker', label: 'Broker', type: T.Text, value: 'broker.local' },
    ]));
    env.app.startPolling();
    card.querySelector('.btn-edit').click();
    personTypes(env.document.getElementById('mqtt_settings_broker'), 'other.local');
    card.querySelector('.btn-save').click();
    assert.strictEqual(env.app.pollInterval, null, 'the save did not pause the updates');
    await new Promise(r => setTimeout(r, 6500));   // longer than three ticks, paused for ~1 s of it
    env.app.stopPolling();
    assert.ok(calls > 0, 'the updates never resumed');
    assert.ok(quiet(env), 'the pause for the save showed the banner');
});

test('the banner is a status live region, so a screen reader announces it', async () => {
    const env = pollingPage(() => { throw new Error('network'); });
    const el = banner(env);
    assert.strictEqual(el.getAttribute('role'), 'status');
    assert.strictEqual(el.hidden, false, 'a hidden live region is not announced');
    assert.strictEqual(el.textContent, '', 'the banner says something before it is needed');
    await env.tick(); await env.tick(); await env.tick();
    assert.strictEqual(el.textContent, BANNER);
});

// A page on an open live stream, its clock held: `env.later(ms)` moves it.
function streamingPage(answer) {
    const env = pollingPage(answer);
    let now = 1000000;
    env.window.Date.now = () => now;
    env.later = ms => { now += ms; };
    return env;
}
async function onStream(env) {
    await env.tick();                     // the _sse hint opens the stream
    env.sources[0].open();
    return env.sources[0];
}

test('stream open but silent, device unplugged: three ticks show the banner', async () => {
    let gone = false;
    const env = streamingPage(() => {
        if (gone) throw new Error('network');
        return { body: { _sse: '/api/ui/events' } };
    });
    const es = await onStream(env);
    es.send({});
    gone = true;                          // unplugged: the stream breaks nothing
    const before = env.calls.length;
    env.later(2100); await env.tick();
    env.later(2000); await env.tick();
    assert.ok(quiet(env), 'two silent ticks already show the banner');
    assert.strictEqual(env.calls.length, before, 'a silent tick before the third asks the device');
    env.later(2000); await env.tick();
    assert.strictEqual(env.calls.length, before + 1, 'the third silent tick does not ask the device');
    assert.ok(shown(env), 'no banner after three ticks with a silent stream and no answer');
});

test('a stream that speaks every 5 s shows no banner and asks nothing', async () => {
    const env = streamingPage(() => ({ body: { _sse: '/api/ui/events' } }));
    const es = await onStream(env);
    const before = env.calls.length;
    for (let t = 0; t < 30; t++) {        // 60 s of 2 s ticks, a message each 5 s
        env.later(2000);
        if ((t * 2000) % 5000 >= 3000) es.send({});
        await env.tick();
        assert.ok(quiet(env), `banner shown at tick ${t + 1}`);
    }
    assert.strictEqual(env.calls.length, before);
});

test('a stream slower than three ticks: the device answers the third, no banner', async () => {
    const env = streamingPage(() => ({ body: { _sse: '/api/ui/events' } }));
    const es = await onStream(env);
    for (let i = 0; i < 9; i++) {
        env.later(2100);
        await env.tick();
        assert.ok(quiet(env), `banner shown at tick ${i + 1} while the device answers`);
    }
    assert.strictEqual(env.sources.length, 1, 'a working stream was replaced');
    assert.notStrictEqual(es.readyState, env.window.EventSource.CLOSED);
});

test('back after the banner on a silent stream: the stream is replaced from _sse', async () => {
    let gone = false;
    const env = streamingPage(() => {
        if (gone) throw new Error('network');
        return { body: { _sse: '/api/ui/events' } };
    });
    const es = await onStream(env);
    gone = true;
    for (let i = 0; i < 3; i++) { env.later(2100); await env.tick(); }
    assert.ok(shown(env));
    gone = false;
    env.later(2100); await env.tick();
    assert.ok(quiet(env), 'the banner stays after the device answered');
    assert.strictEqual(es.readyState, env.window.EventSource.CLOSED, 'the dead stream is kept');
    assert.strictEqual(env.sources.length, 2, 'no new stream taken from the _sse hint');
});

// ---- Unplugged, a request hangs; after an outage, one stream (#566, round 2) ----

const { hang } = require('./harness');
const wait = ms => new Promise(r => setTimeout(r, ms));
const openStreams = env => env.sources.filter(s => s.readyState !== env.window.EventSource.CLOSED);

test('unplugged: three ticks on one request that never settles show the banner, then it is asked anew', async () => {
    const signals = [];
    const env = pollingPage((url, opts) => { signals.push(opts.signal); return hang(); });
    env.tick();                           // never settles
    await wait(1100);
    env.tick();
    assert.strictEqual(signals.length, 1, 'a second request while the first is in flight');
    assert.ok(!signals[0].aborted, 'the request in flight is dropped at the next tick');
    await wait(1100);
    assert.ok(quiet(env), 'two ticks with no answer already show the banner');
    env.tick();
    await wait(1100);
    assert.ok(shown(env), 'no banner after three ticks that got no answer');
    assert.strictEqual(signals.length, 1);
    env.tick();                           // 6 s old: dropped, asked anew
    assert.ok(signals[0].aborted, 'a request 6 s old is kept');
    assert.strictEqual(signals.length, 2, 'the tick after its limit asks nothing');
    env.app.stopPolling();
    assert.ok(signals[1].aborted, 'stopping the updates leaves the request hanging');
});

test('unplugged with the real 2 s tick: the banner shows by 7 s', async () => {
    const env = boot({ routes: {
        '/api/ui/token': { body: { token: 't' } },
        '/api/ui/updates': () => hang(),
    } });
    env.app.uiSchema = [{ contextId: 'x', location: 0, fields: [] }];
    env.app.startPolling();
    await wait(7200);                     // ticks at 2, 4, 6 s, each judged 1 s later
    env.app.stopPolling();
    assert.ok(shown(env), 'an unplugged device is not shown unreachable after 7 s');
});

test('a slow answer that does come is no outage', async () => {
    const env = pollingPage(() => new Promise(r => setTimeout(() => r({ body: [] }), 1300)));
    for (let i = 0; i < 4; i++) {
        await env.tick();
        assert.ok(quiet(env), `banner shown after slow answer ${i + 1}`);
    }
    assert.strictEqual(env.app.missedUpdates, 0);
});

test('an answer slower than the tick is drawn: no banner, the new values shown', async () => {
    const signals = [];
    let n = 0;
    const env = pollingPage((url, opts) => {
        signals.push(opts.signal);
        const body = { system_info: { uptime: `${++n}0s` } };
        return new Promise(r => setTimeout(() => r({ body }), 2500));
    });
    const seen = [];
    env.app.handleWebSocketMessage = data => seen.push(data.system_info.uptime);
    for (let i = 0; i < 6; i++) {         // 12 s of ticks, each answer 2.5 s late
        env.tick();
        await wait(2000);
        assert.ok(quiet(env), `banner shown at tick ${i + 1} while the device answers`);
    }
    await wait(600);
    env.app.stopPolling();
    assert.deepStrictEqual(seen, ['10s', '20s', '30s'], 'a slow answer was thrown away');
    assert.strictEqual(signals.filter(s => s.aborted).length, 0, 'a request answered later was dropped');
    assert.strictEqual(env.app.missedUpdates, 0);
});

test('a schema slower than the tick still loads and draws the page', async () => {
    const env = boot({ heldTicks: true, routes: {
        '/api/ui/updates': () => new Promise(r => setTimeout(() => r({ body: [{ contextId: 'x', location: 0, fields: [] }] }), 4500)),
    } });
    env.app.startPolling();
    for (let i = 0; i < 3; i++) { env.tick(); await wait(2000); }
    await wait(600);
    env.app.stopPolling();
    assert.strictEqual(env.app.uiSchema.length, 1, 'a schema answer 4.5 s late was dropped');
    assert.strictEqual(env.calls.filter(c => c.url.includes('schema=1')).length, 1, 'the schema was asked again while its answer was on the way');
    assert.ok(quiet(env));
});

test('the schema request is kept 10 ticks, then asked anew', async () => {
    const signals = [];
    const env = boot({ heldTicks: true, routes: { '/api/ui/updates': (url, opts) => { signals.push(opts.signal); return hang(); } } });
    env.app.startPolling();
    for (let i = 0; i < 10; i++) env.tick();
    assert.strictEqual(signals.length, 1);
    assert.ok(!signals[0].aborted, 'the schema request was dropped before 20 s');
    env.tick();
    assert.ok(signals[0].aborted);
    assert.strictEqual(signals.length, 2);
    env.app.stopPolling();
});

test('the schema request that never settles counts the same way', async () => {
    const env = boot({ heldTicks: true, routes: { '/api/ui/updates': () => hang() } });
    env.app.startPolling();
    for (let i = 0; i < 3; i++) { env.tick(); await wait(1100); }
    assert.ok(shown(env));
    env.app.stopPolling();
});

test('stream open but silent, the request of the third tick never settles: the banner shows', async () => {
    let gone = false;
    const env = streamingPage(() => gone ? hang() : { body: { _sse: '/api/ui/events' } });
    await onStream(env);
    gone = true;
    env.later(2100); await env.tick();
    env.later(2000); await env.tick();
    env.later(2000); env.tick();
    await wait(1100);
    assert.ok(shown(env), 'a silent stream and a hanging request show no banner');
    env.app.stopPolling();
});

test('a save while a request hangs counts nothing for it', async () => {
    const env = pollingPage(() => hang());
    env.app.missedUpdates = 2;
    env.tick();
    env.app.stopPolling();                // what a save does
    await wait(1100);
    assert.ok(quiet(env), 'the request dropped for the save was counted as missed');
    assert.strictEqual(env.app.missedUpdates, 2);
});

test('two answers before the stream is open: one stream', async () => {
    const env = pollingPage(() => ({ body: { _sse: '/api/ui/events' } }));
    await env.tick();
    await env.tick();
    env.app.connectSSE('/api/ui/events');
    assert.strictEqual(env.sources.length, 1, 'each _sse hint opened its own stream');
    env.sources[0].open();
    await env.tick();
    assert.strictEqual(env.sources.length, 1);
    assert.strictEqual(env.app.sseSource, env.sources[0]);
});

test('a stream that fails while opening lets the next hint open one', async () => {
    const env = pollingPage(() => ({ body: { _sse: '/api/ui/events' } }));
    await env.tick();
    env.sources[0].fail();
    await env.tick();
    assert.strictEqual(env.sources.length, 2);
    assert.strictEqual(openStreams(env).length, 1);
});

test('after three outages the page holds one stream, and it is the one in use', async () => {
    let gone = false;
    // The device restarted: the request left hanging on the dead connection
    // is reset when it is back.
    let resets = [];
    const env = streamingPage(() => gone
        ? new Promise((_, reject) => resets.push(() => reject(new Error('reset'))))
        : { body: { _sse: '/api/ui/events' } });
    await onStream(env);
    for (let outage = 0; outage < 3; outage++) {
        gone = true;
        env.later(2100); await env.tick();
        env.later(2100); await env.tick();
        env.later(2100); env.tick();
        await wait(1100);
        assert.ok(shown(env), `no banner in outage ${outage + 1}`);
        gone = false;
        resets.forEach(r => r()); resets = [];
        await wait(0);
        env.later(2100); await env.tick();     // answers; the dead stream is dropped
        env.later(100); await env.tick();      // a second answer before the new one opens
        assert.ok(quiet(env));
        assert.strictEqual(openStreams(env).length, 1, `${openStreams(env).length} streams after outage ${outage + 1}`);
        openStreams(env)[0].open();
        assert.strictEqual(env.app.sseSource, openStreams(env)[0]);
    }
});

test('the banner hides neither the section title nor the menu', () => {
    const css = require('node:fs').readFileSync(require('node:path').join(__dirname, '..', 'webui_src', 'style.css'), 'utf8');
    const rule = sel => (css.match(new RegExp(`\\n${sel.replace(/\./g, '\\.')}\\s*\\{([^}]*)\\}`)) || [])[1] || '';
    assert.match(css, /:root\s*\{[^}]*--banner-height:\s*0(px)?;/, 'the banner takes room when hidden');
    assert.match(rule('body.unreachable'), /--banner-height:\s*[\d.]+rem/, 'the banner takes no room while it shows');
    assert.match(rule('.connection-banner'), /height:\s*var\(--banner-height\)/, 'the banner is not as tall as the room made for it');
    assert.match(rule('.connection-banner'), /white-space:\s*nowrap/, 'the banner can wrap past its room');
    assert.match(rule('.content-wrapper'), /margin-top:\s*calc\(var\(--header-height\)\s*\+\s*var\(--banner-height\)\)/, 'the page does not move down under the banner');
    assert.match(rule('.sidebar'), /top:\s*calc\(var\(--header-height\)\s*\+\s*var\(--banner-height\)\)/, 'the menu does not move down under the banner');
});

// The page as the firmware serves it: embed_webui.py minifies style.css into
// it, and a calc() whose '+' or '-' lost its spaces is dropped by a browser.
function servedPage() {
    const { spawnSync } = require('node:child_process');
    const run = spawnSync('python3', ['-I', require('node:path').join(__dirname, 'embedded_page.py')], { encoding: 'utf8' });
    if (run.error) throw run.error;
    assert.strictEqual(run.status, 0, run.stderr);
    return run.stdout;
}

function calcs(css) {
    const out = [];
    for (let i = css.indexOf('calc('); i !== -1; i = css.indexOf('calc(', i + 1)) {
        let depth = 0, j = i + 4;
        do { if (css[j] === '(') depth++; else if (css[j] === ')') depth--; j++; } while (depth && j < css.length);
        out.push(css.slice(i, j));
    }
    return out;
}

test('in the page the firmware serves, the banner hides neither the section title nor the menu', () => {
    const page = servedPage();
    const css = (page.match(/<style>([\s\S]*?)<\/style>/) || [])[1];
    assert.ok(css, 'the served page has no inline style');
    const found = calcs(css);
    assert.ok(found.length >= 4, `${found.length} calc() in the served style`);
    for (const c of found) {
        const ops = c.replace(/var\(--[\w-]+\)/g, 'V');
        // A binary + or - needs a space on each side; a sign sits after '(' or a space.
        assert.doesNotMatch(ops, /[^\s(][+-]|\s[+-][V(]/, `a browser drops ${c}`);
    }
    const rule = sel => (css.match(new RegExp(`(?:^|\\})${sel.replace(/\./g, '\\.')}\\{([^}]*)\\}`)) || [])[1] || '';
    assert.match(rule('.content-wrapper'), /margin-top:calc\(var\(--header-height\) \+ var\(--banner-height\)\)/, 'the page loses its top margin');
    assert.match(rule('.sidebar'), /top:calc\(var\(--header-height\) \+ var\(--banner-height\)\)/, 'the menu loses its top');
});

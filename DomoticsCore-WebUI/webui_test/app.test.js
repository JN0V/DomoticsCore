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

// Loads index.html and app.js into jsdom with a scripted fetch. The app's own
// init() is replaced and its DOMContentLoaded bootstrap removed, so nothing
// polls: a test builds what it needs and drives it.
//
// Limits: scripts are run from outside (runScripts 'outside-only'), so the
// custom JavaScript a component injects as a <script> element is not executed.
'use strict';
const fs = require('node:fs');
const path = require('node:path');
const { JSDOM, VirtualConsole } = require('jsdom');

const SRC = path.join(__dirname, '..', 'webui_src');
const BOOTSTRAP = /document\.addEventListener\('DOMContentLoaded',\s*\(\)\s*=>\s*\{\s*new DomoticsApp\(\);\s*\}\);\s*$/;
const open = [];

// jsdom windows keep the process alive; a suite closes them after each case.
function closeAll() {
    while (open.length) open.pop().close();
}

function appSource() {
    const src = fs.readFileSync(path.join(SRC, 'app.js'), 'utf8');
    if (!BOOTSTRAP.test(src)) throw new Error('app.js bootstrap not found: update the harness');
    return src.replace(BOOTSTRAP, '');
}

function pageHtml() {
    const html = fs.readFileSync(path.join(SRC, 'index.html'), 'utf8');
    const scripts = html.match(/<script\b[\s\S]*?<\/script>/gi) || [];
    if (scripts.length !== 1) throw new Error(`index.html has ${scripts.length} scripts: update the harness`);
    return html.replace(scripts[0], '');
}

// A stand-in for the browser's EventSource, which jsdom lacks: a test opens,
// sends on and breaks the stream by hand.
function fakeEventSource(sources) {
    return class FakeEventSource {
        static CONNECTING = 0; static OPEN = 1; static CLOSED = 2;
        constructor(url) {
            this.url = String(url);
            this.readyState = FakeEventSource.CONNECTING;
            this.listeners = {};
            sources.push(this);
        }
        addEventListener(type, fn) { (this.listeners[type] ||= []).push(fn); }
        close() { this.readyState = FakeEventSource.CLOSED; }
        emit(type, event = {}) { (this.listeners[type] || []).forEach(fn => fn(event)); }
        open() { this.readyState = FakeEventSource.OPEN; this.emit('open'); }
        send(data) { this.emit('message', { data: JSON.stringify(data) }); }
        // A browser reports a dropped stream as an error and, unless closed,
        // tries again on its own: readyState goes back to CONNECTING.
        fail() { this.readyState = FakeEventSource.CONNECTING; this.emit('error'); }
    };
}

// routes: { prefix: reply | [reply, ...] | (url, opts) => reply }, longest prefix
// wins; an array is consumed one reply per call. reply: { status, body }; a
// function that throws plays a device that refuses the connection, and a
// reply that is a promise is waited on: `hang()`, one that never settles,
// plays a device unplugged. A request aborted by its `signal` rejects with an
// AbortError, as in a browser.
// heldTicks: setInterval only records its callback; env.tick() runs it once
// and waits for it, so a test steps the 2 s poll without waiting 2 s.
function makeApp({ routes = {}, heldTicks = false } = {}) {
    const errors = [];
    const vc = new VirtualConsole();
    vc.on('jsdomError', e => errors.push(e));
    const dom = new JSDOM(pageHtml(), { runScripts: 'outside-only', url: 'http://device.local/', virtualConsole: vc });
    const { window } = dom;
    open.push(window);

    const calls = [];
    window.fetch = async (url, opts = {}) => {
        url = String(url);
        calls.push({ url, method: opts.method || 'GET', headers: opts.headers || {} });
        const key = Object.keys(routes).filter(p => url.startsWith(p)).sort((a, b) => b.length - a.length)[0];
        let reply = key ? routes[key] : { status: 404, body: {} };
        if (typeof reply === 'function') reply = reply(url, opts);
        else if (Array.isArray(reply)) reply = reply.length > 1 ? reply.shift() : reply[0];
        if (reply && typeof reply.then === 'function') {
            const signal = opts.signal;
            reply = await new Promise((resolve, reject) => {
                const abort = () => reject(new window.DOMException('aborted', 'AbortError'));
                if (signal && signal.aborted) return abort();
                if (signal) signal.addEventListener('abort', abort, { once: true });
                reply.then(resolve, reject);
            });
        }
        const status = reply.status || 200;
        const body = reply.body === undefined ? {} : reply.body;
        return {
            ok: status >= 200 && status < 300, status,
            headers: new window.Headers(reply.headers || {}),
            json: async () => body,
            text: async () => JSON.stringify(body),
        };
    };
    const sources = [];
    window.EventSource = fakeEventSource(sources);
    let held = null;
    if (heldTicks) {
        window.setInterval = fn => { held = fn; return 1; };
        window.clearInterval = () => { held = null; };
    }
    const tick = async () => {
        if (!held) throw new Error('no poll tick running');
        await held();
    };
    window.console.log = () => {};
    window.console.warn = () => {};

    window.eval(appSource() + '\nwindow.TestApp = class extends DomoticsApp { init() {} };');
    const app = new window.TestApp();
    return { app, window, document: window.document, calls, errors, sources, tick };
}

// A settings context the way the device serializes one.
function settingsContext(app, contextId, fields) {
    return {
        contextId, title: contextId, location: app.WebUILocation.Settings,
        alwaysInteractive: false, fields,
    };
}

// What a person's keystroke or pick dispatches: a trusted event, which a
// script's own dispatchEvent can never make. jsdom fires its own the same way.
const { fireAnEvent } = require('jsdom/lib/jsdom/living/helpers/events');
const { implForWrapper } = require('jsdom/lib/jsdom/living/generated/utils');
function personEvent(el, type) {
    fireAnEvent(type, implForWrapper(el), undefined, { bubbles: true });
}

// A person types `text` into a field: one input event per character, a change
// at the end, the way a browser reports typing.
function personTypes(el, text) {
    el.value = '';
    for (const ch of text) {
        el.value += ch;
        personEvent(el, 'input');
    }
    personEvent(el, 'change');
}

// A device that accepts the request and never answers.
const hang = () => new Promise(() => {});

module.exports = { hang, makeApp, settingsContext, closeAll, personEvent, personTypes };

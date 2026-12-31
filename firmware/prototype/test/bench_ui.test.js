'use strict';

const test = require('node:test');
const assert = require('node:assert/strict');
const fs = require('node:fs');
const path = require('node:path');
const vm = require('node:vm');

function createUi() {
    const elements = new Map();
    const commandButtons = [];
    class Element {
        constructor(tagName = 'DIV') {
            this.tagName = tagName;
            this.dataset = {};
            this.handlers = {};
            this.classList = { toggle() {} };
            this.value = '50';
            this.disabled = false;
        }
        set id(value) { elements.set(value, this); }
        addEventListener(name, handler) { this.handlers[name] = handler; }
        setAttribute(name, value) { this[name] = value; }
        appendChild() {}
        click(event = {}) { return this.handlers.click?.(event); }
    }

    for (const id of ['connect', 'disconnect', 'back', 'connection', 'sensor', 'storage',
        'armed', 'driveCurrent', 'driveSaved', 'driveValue', 'driveSelected', 'driveApply',
        'driveSave', 'calibrate', 'arm', 'disarm', 'message', 'tuningMessage', 'servos']) {
        elements.set(id, new Element(id === 'back' ? 'BUTTON' : 'DIV'));
    }
    const document = {
        getElementById: id => elements.get(id),
        createElement(tag) {
            const element = new Element(tag.toUpperCase());
            if (tag === 'button') commandButtons.push(element);
            return element;
        },
        querySelectorAll: () => commandButtons,
        addEventListener() {}
    };
    const status = {
        sensor: 'ready', storage: 'ready', armed: false, testing: false,
        drive: 50, savedDrive: -1, inverted: [false, false, false, false],
        id: -1, result: 'boot'
    };
    class FakeClient {
        constructor(ble, onStatus, onDisconnect) {
            this.onStatus = onStatus;
            this.onDisconnect = onDisconnect;
        }
        async connect() {
            this.deviceId = 'fake';
            this.ready = true;
            this.onStatus(status);
        }
        async stop() {
            this.deviceId = null;
            this.ready = false;
            this.onDisconnect('Disconnected.');
        }
        async send() { throw new Error('Command rejected.'); }
    }
    let exits = 0;
    const window = {
        Capacitor: { Plugins: { BluetoothLe: {} } },
        exitPrototypeMode() { exits++; }
    };
    const source = fs.readFileSync(path.join(__dirname, '../../../www/js/bench.js'), 'utf8');
    vm.runInNewContext(source, { document, window, BenchClient: FakeClient });
    return { elements, get exits() { return exits; } };
}

test('prototype mode cannot be exited while connected', async () => {
    const ui = createUi();
    const back = ui.elements.get('back');
    await ui.elements.get('connect').click();
    assert.equal(back.disabled, true);
    let prevented = false;
    back.click({ preventDefault() { prevented = true; } });
    assert.equal(prevented, true);
    assert.equal(ui.exits, 0);
    await ui.elements.get('disconnect').click();
    assert.equal(back.disabled, false);
    back.click({ preventDefault() {} });
    assert.equal(ui.exits, 1);
});

test('command failures are visible on both prototype pages', async () => {
    const ui = createUi();
    await ui.elements.get('connect').click();
    await ui.elements.get('arm').click();
    assert.equal(ui.elements.get('message').textContent, 'Command rejected.');
    assert.equal(ui.elements.get('tuningMessage').textContent, 'Command rejected.');
});

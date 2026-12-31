'use strict';

const test = require('node:test');
const assert = require('node:assert/strict');
const fs = require('node:fs');
const path = require('node:path');
const vm = require('node:vm');

function createUi(withGarage = false, initialStorage = {}) {
    const elements = new Map();
    const commandButtons = [];
    const connectCalls = [];
    const storage = new Map(Object.entries(initialStorage));
    class Element {
        constructor(tagName = 'DIV') {
            this.tagName = tagName;
            this.dataset = {};
            this.handlers = {};
            this.children = [];
            this.classList = { toggle() {} };
            this.value = '50';
            this.disabled = false;
        }
        set id(value) { elements.set(value, this); }
        addEventListener(name, handler) { this.handlers[name] = handler; }
        setAttribute(name, value) { this[name] = value; }
        appendChild(child) { this.children.push(child); }
        replaceChildren() { this.children = []; }
        click(event = {}) { return this.handlers.click?.(event); }
    }

    for (const id of ['connect', 'disconnect', 'back', 'connection', 'sensor', 'storage',
        'armed', 'driveCurrent', 'driveSaved', 'driveValue', 'driveSelected', 'driveApply',
        'driveSave', 'calibrate', 'arm', 'disarm', 'message', 'tuningMessage', 'servos']) {
        elements.set(id, new Element(id === 'back' ? 'BUTTON' : 'DIV'));
    }
    if (withGarage) {
        elements.set('prototypeGarageList', new Element());
        elements.set('prototypeGarageMessage', new Element());
    }
    const document = {
        getElementById: id => elements.get(id),
        createElement(tag) {
            const element = new Element(tag.toUpperCase());
            if (tag === 'button') commandButtons.push(element);
            return element;
        },
        querySelectorAll: () => commandButtons.filter(button => button.dataset.command),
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
        async connect(savedDevice) {
            connectCalls.push(savedDevice);
            this.deviceId = savedDevice?.deviceId || 'fake';
            this.deviceName = savedDevice?.name || 'RCDCC-Bench-123456';
            this.ready = true;
            this.hasInitialStatus = true;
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
        localStorage: {
            getItem(key) { return storage.has(key) ? storage.get(key) : null; },
            setItem(key, value) { storage.set(key, value); }
        },
        confirm() { return true; },
        exitPrototypeMode() { exits++; }
    };
    const source = fs.readFileSync(path.join(__dirname, '../../../www/js/bench.js'), 'utf8');
    vm.runInNewContext(source, { document, window, BenchClient: FakeClient });
    return { elements, storage, connectCalls, get exits() { return exits; } };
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

test('prototype Garage remembers, renames, reconnects and removes independently of legacy data', async () => {
    const legacy = '[{"id":"legacy","name":"Truck"}]';
    const ui = createUi(true, { rcdcc_garage_vehicles: legacy });
    const list = ui.elements.get('prototypeGarageList');
    await ui.elements.get('connect').click();
    const key = 'rcdcc_prototype_boards_v1';
    assert.equal(JSON.parse(ui.storage.get(key))[0].id, 'fake');
    assert.equal(list.children[0].children[1].children[0].disabled, true);
    const name = list.children[0].children[0].children[0];
    name.value = 'My truck';
    list.children[0].children[1].children[1].click();
    assert.equal(JSON.parse(ui.storage.get(key))[0].name, 'My truck');
    await ui.elements.get('disconnect').click();
    await list.children[0].children[1].children[0].click();
    assert.equal(ui.connectCalls[1].deviceId, 'fake');
    assert.equal(ui.connectCalls[1].name, 'RCDCC-Bench-123456');
    list.children[0].children[1].children[2].click();
    assert.deepEqual(JSON.parse(ui.storage.get(key)), []);
    assert.equal(ui.storage.get('rcdcc_garage_vehicles'), legacy);
});

test('invalid prototype Garage data is reported and not overwritten', async () => {
    const key = 'rcdcc_prototype_boards_v1';
    const ui = createUi(true, { [key]: '{"broken":true}' });
    await ui.elements.get('connect').click();
    assert.equal(ui.storage.get(key), '{"broken":true}');
    assert.match(ui.elements.get('prototypeGarageMessage').textContent, /Invalid prototype Garage data/);
});

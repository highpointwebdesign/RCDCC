'use strict';

const test = require('node:test');
const assert = require('node:assert/strict');
const fs = require('node:fs');
const path = require('node:path');
const vm = require('node:vm');

function createUi(withGarage = false, initialStorage = {}, extraStatus = {}) {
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
            this.hidden = false;
            this.disabled = false;
        }
        set id(value) { elements.set(value, this); }
        addEventListener(name, handler) { this.handlers[name] = handler; }
        setAttribute(name, value) { this[name] = value; }
        appendChild(child) { this.children.push(child); }
        replaceChildren() { this.children = []; }
        click(event = {}) { return this.handlers.click?.(event); }
    }

    const driveIds = ['driveUnsupported', 'driveCurrent', 'driveSaved', 'driveModeAuto',
        'driveModeCustom', 'driveAutoGroup', 'driveFeel', 'driveFeelSelected', 'driveFeelLabel',
        'driveCustomGroup', 'driveSpeed', 'driveSpeedSelected', 'driveDamping', 'driveDampingSelected',
        'driveAmount', 'driveAmountSelected', 'driveRange', 'driveRangeSelected',
        'driveBalance', 'driveBalanceSelected',
        'driveApply', 'driveSave'];
    for (const id of ['connect', 'disconnect', 'back', 'connection', 'sensor', 'storage',
        'armed', ...driveIds, 'calibrate', 'arm', 'disarm', 'tuningArm', 'tuningDisarm', 'message', 'tuningMessage', 'servos',
        'diagnosticFront', 'diagnosticRight', 'diagnosticAngles', 'diagnosticStart', 'diagnosticStop',
        'diagnosticSelect', 'diagnosticState', 'diagnosticLog']) {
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
        inverted: [false, false, false, false],
        id: -1, result: 'boot', ...extraStatus
    };
    const sent = [];
    const commands = [];
    let activeClient;
    if (extraStatus.trim) elements.set('trims', new Element());
    class FakeClient {
        constructor(ble, onStatus, onDisconnect) {
            this.onStatus = onStatus;
            this.onDisconnect = onDisconnect;
            activeClient = this;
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
        async send(command, fields) {
            commands.push(command);
            if (command === 'disarm') {
                status.armed = false;
                this.onStatus(status);
                return status;
            }
            if (command === 'drive') {
                sent.push(fields);
                status.model = [fields.feel, fields.speed, fields.decay, fields.amount,
                    fields.range, fields.balance];
                status.modelSaved = false;
                this.onStatus(status);
                return { ...status };
            }
            if (command === 'save_drive') {
                status.modelSaved = true;
                this.onStatus(status);
                return { ...status };
            }
            if (command !== 'trim') throw new Error('Command rejected.');
            sent.push(fields);
            const trim = [...status.trim];
            trim[fields.corner] = fields.value;
            return { ...status, trim };
        }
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
    return { elements, storage, connectCalls, sent, commands,
        notify(value) { Object.assign(status, value); activeClient.onStatus(status); },
        get exits() { return exits; },
        get trimButtons() {
            return commandButtons.filter(button => button['aria-label']?.endsWith('trim'));
        } };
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

test('tuning disarm uses the dashboard command and follows its state', async () => {
    const ui = createUi(false, {}, { armed: true });
    const dashboard = ui.elements.get('disarm');
    const tuning = ui.elements.get('tuningDisarm');
    assert.equal(tuning.disabled, true);
    await ui.elements.get('connect').click();
    assert.equal(tuning.disabled, false);
    assert.equal(dashboard.disabled, false);
    await tuning.click();
    assert.deepEqual(ui.commands, ['disarm']);
    assert.equal(tuning.disabled, true);
    assert.equal(dashboard.disabled, true);
    ui.notify({ armed: true });
    await ui.elements.get('disconnect').click();
    assert.equal(tuning.disabled, true);
    assert.equal(dashboard.disabled, true);
});

test('tuning arm sends the arm command only when the board can be armed', async () => {
    const ui = createUi(false, {}, { armed: false });
    const arm = ui.elements.get('tuningArm');
    await ui.elements.get('connect').click();
    assert.equal(arm.disabled, false);
    await arm.click();
    assert.deepEqual(ui.commands, ['arm']);
    ui.notify({ armed: true });
    assert.equal(arm.disabled, true);
    ui.notify({ armed: false, sensor: 'calibrating' });
    assert.equal(arm.disabled, true);
});

test('diagnostics show live values and preserve recorded readings on disconnect', async () => {
    const ui = createUi(false, {}, { armed: true, front: 2.4, right: -1.2, angles: [91, 89, 92, 88],
        model: [75, 760, 21, 280, 45, 50], modelSaved: true });
    await ui.elements.get('connect').click();
    assert.equal(ui.elements.get('diagnosticFront').textContent, '2.4°');
    assert.equal(ui.elements.get('diagnosticRight').textContent, '-1.2°');
    assert.equal(ui.elements.get('diagnosticAngles').textContent, '91.0°, 89.0°, 92.0°, 88.0°');
    ui.elements.get('diagnosticStart').click();
    ui.notify({ front: -3, right: 0, angles: [80, 100, 79, 101] });
    ui.notify({ armed: false });
    const log = ui.elements.get('diagnosticLog').value;
    assert.match(log, /front_down_deg,right_down_deg,front_left_cmd/);
    assert.match(log, /,75,7\.6,0\.79,2\.8,45,50,,-3,0,80,100,79,101/);
    assert.match(log, /,false,false,75,7\.6,0\.79,2\.8,45,50,,-3,0,,,,/);
    await ui.elements.get('disconnect').click();
    assert.equal(ui.elements.get('diagnosticLog').value, log);
    assert.equal(ui.elements.get('diagnosticAngles').textContent, 'Unknown');
    assert.equal(ui.elements.get('diagnosticState').textContent, 'Recording stopped: disconnected.');
    assert.equal(ui.elements.get('diagnosticSelect').disabled, false);
});

test('diagnostics stop after 120 readings and hide unavailable values', async () => {
    const ui = createUi(false, {}, { armed: true, front: null, right: 1, angles: [1, 2] });
    await ui.elements.get('connect').click();
    assert.equal(ui.elements.get('diagnosticFront').textContent, 'Unknown');
    assert.equal(ui.elements.get('diagnosticAngles').textContent, 'Unknown');
    ui.elements.get('diagnosticStart').click();
    for (let i = 0; i < 121; i++) ui.notify({ front: i });
    assert.equal(ui.elements.get('diagnosticLog').value.split('\n').length, 121);
    assert.equal(ui.elements.get('diagnosticState').textContent, 'Recording stopped at 120 readings.');
    assert.equal(ui.elements.get('diagnosticStop').disabled, true);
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

test('ride height is disabled for boards with older firmware', async () => {
    const ui = createUi();
    for (const id of ['rideValue', 'rideApply', 'rideSave', 'rideCurrent', 'rideStored',
        'rideSelected', 'rideUnsupported']) {
        ui.elements.set(id, { value: '50', addEventListener() {} });
    }
    await ui.elements.get('connect').click();
    assert.equal(ui.elements.get('rideUnsupported').hidden, false);
    assert.equal(ui.elements.get('rideValue').disabled, true);
    assert.equal(ui.elements.get('rideApply').disabled, true);
    assert.equal(ui.elements.get('rideSave').disabled, true);
});

test('Auto slider sends the original mapping and saves only when disarmed', async () => {
    const ui = createUi(false, {}, { model: [75, 760, 21, 280, 30, 60], modelSaved: true });
    await ui.elements.get('connect').click();
    assert.equal(ui.elements.get('driveApply').disabled, true);
    assert.equal(ui.elements.get('driveCustomGroup').hidden, true);
    const feel = ui.elements.get('driveFeel');
    feel.value = '100';
    feel.handlers.input();
    assert.equal(ui.elements.get('driveSave').disabled, true);
    await ui.elements.get('driveApply').click();
    assert.deepEqual({ ...ui.sent[0] },
        { feel: 100, speed: 950, decay: 10, amount: 340, range: 30, balance: 60 });
    assert.equal(ui.elements.get('driveCurrent').textContent, 'Auto 100 (Loose)');
    ui.notify({ armed: true });
    assert.equal(ui.elements.get('driveSave').disabled, true);
    ui.notify({ armed: false });
    await ui.elements.get('driveSave').click();
    assert.equal(ui.elements.get('driveSaved').textContent, 'Saved');
});

test('Custom starts from the Auto values and sends damping reversed as decay', async () => {
    const ui = createUi(false, {}, { model: [75, 760, 21, 280, 45, 50], modelSaved: true });
    await ui.elements.get('connect').click();
    ui.elements.get('driveModeCustom').click();
    assert.equal(ui.elements.get('driveCustomGroup').hidden, false);
    assert.equal(ui.elements.get('driveSpeed').value, '760');
    ui.elements.get('driveSpeed').value = '890';
    ui.elements.get('driveSpeed').handlers.input();
    assert.equal(ui.elements.get('driveDamping').value, '79');
    ui.elements.get('driveDamping').value = '90';
    ui.elements.get('driveDamping').handlers.input();
    await ui.elements.get('driveApply').click();
    assert.deepEqual({ ...ui.sent[0] },
        { feel: -1, speed: 890, decay: 10, amount: 280, range: 45, balance: 50 });
    assert.equal(ui.elements.get('driveCurrent').textContent, 'Custom');
});

test('Drive Mode stays disabled for older firmware', async () => {
    const ui = createUi();
    await ui.elements.get('connect').click();
    assert.equal(ui.elements.get('driveFeel').disabled, true);
    assert.equal(ui.elements.get('driveApply').disabled, true);
    assert.equal(ui.elements.get('driveUnsupported').hidden, false);
});

test('trim buttons move in 3 degree steps and stop at 15', async () => {
    const ui = createUi(false, {}, { ride: 50, trim: [1, 15, -12, 0], rideSaved: true });
    for (const id of ['rideValue', 'rideApply', 'rideSave', 'rideCurrent', 'rideStored',
        'rideSelected', 'rideUnsupported']) {
        ui.elements.set(id, { value: '50', addEventListener() {} });
    }
    await ui.elements.get('connect').click();
    for (const button of ui.trimButtons) {
        if (!button.disabled) await button.click();
    }
    assert.deepEqual(ui.sent.map(({ corner, value }) => [corner, value]),
        [[0, 0], [0, 3], [1, 12], [2, -15], [2, -9], [3, -3], [3, 3]]);
});

test('invalid prototype Garage data is reported and not overwritten', async () => {
    const key = 'rcdcc_prototype_boards_v1';
    const ui = createUi(true, { [key]: '{"broken":true}' });
    await ui.elements.get('connect').click();
    assert.equal(ui.storage.get(key), '{"broken":true}');
    assert.match(ui.elements.get('prototypeGarageMessage').textContent, /Invalid prototype Garage data/);
});

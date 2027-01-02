'use strict';

const test = require('node:test');
const assert = require('node:assert/strict');
const BenchClient = require('../../../www/js/bench-client.js');

function fakeBle(mtu = 247) {
    const listeners = new Map();
    return {
        listeners,
        writes: [],
        disconnected: false,
        async initialize() {},
        async requestDevice() { return { deviceId: 'device', name: 'RCDCC-Bench-123456' }; },
        async addListener(key, callback) {
            listeners.set(key, callback);
            return { async remove() { listeners.delete(key); } };
        },
        async connect() {},
        async getMtu() { return { value: mtu }; },
        async startNotifications() {},
        async disconnect() { this.disconnected = true; },
        async write(options) { this.writes.push(JSON.parse(Buffer.from(options.value, 'hex').toString())); },
        notify(status) {
            const key = [...listeners.keys()].find(value => value.startsWith('notification|'));
            listeners.get(key)({ value: Buffer.from(JSON.stringify(status)).toString('hex') });
        }
    };
}

const status = (id = -1, result = 'calibrating') => ({
    sensor: 'ready', armed: false, testing: false, storage: 'ready',
    inverted: [false, false, false, false], id, result
});

test('waits for the matching command acknowledgement, not the GATT write', async () => {
    const ble = fakeBle();
    const client = new BenchClient(ble, () => {}, () => {});
    await client.connect();
    ble.notify(status(7, 'ok'));
    let resolved = false;
    const command = client.send('arm').then(() => { resolved = true; });
    await Promise.resolve();
    assert.deepEqual(ble.writes[0], { id: 8, command: 'arm' });
    ble.notify(status(7, 'ok'));
    await Promise.resolve();
    assert.equal(resolved, false);
    ble.notify({ ...status(8, 'ok'), armed: true });
    await command;
    await client.stop();
    assert.equal(ble.disconnected, true);
});

test('surfaces command rejection and prevents concurrent commands', async () => {
    const ble = fakeBle();
    const client = new BenchClient(ble, () => {}, () => {});
    await client.connect();
    ble.notify(status());
    const first = client.send('arm');
    await assert.rejects(client.send('test'), /in progress/);
    ble.notify(status(1, 'sensor_not_ready'));
    await assert.rejects(first, /sensor_not_ready/);
    await client.stop();
});

test('disconnects on invalid status and rejects a pending command', async () => {
    const ble = fakeBle();
    let reason = '';
    const client = new BenchClient(ble, () => {}, message => { reason = message; });
    await client.connect();
    ble.notify(status());
    const command = client.send('arm');
    ble.notify({ sensor: 'ready' });
    await assert.rejects(command, /Invalid status/);
    assert.equal(client.ready, false);
    assert.equal(ble.disconnected, true);
    assert.match(reason, /Invalid status/);
});

test('rejects a connection with an insufficient MTU', async () => {
    const ble = fakeBle(23);
    const client = new BenchClient(ble, () => {}, () => {});
    await assert.rejects(client.connect(), /MTU is too small/);
    assert.equal(ble.disconnected, true);
    assert.equal(client.ready, false);
});

test('reconnects to a saved prototype board without scanning or writing commands', async () => {
    const ble = fakeBle();
    ble.requestDevice = async () => { throw new Error('Unexpected scan'); };
    let connectedId;
    ble.connect = async ({ deviceId }) => { connectedId = deviceId; };
    const client = new BenchClient(ble, () => {}, () => {});
    await client.connect({ deviceId: 'saved-board', name: 'RCDCC-Bench-ABCDEF' });
    assert.equal(connectedId, 'saved-board');
    assert.equal(client.deviceName, 'RCDCC-Bench-ABCDEF');
    assert.deepEqual(ble.writes, []);
    await client.stop();
});

test('rejects a saved device that is not a prototype board', async () => {
    const ble = fakeBle();
    const client = new BenchClient(ble, () => {}, () => {});
    await assert.rejects(client.connect({ deviceId: 'legacy', name: 'RCDCC-legacy' }), /Select an RCDCC-Bench/);
    assert.equal(client.deviceId, null);
});

test('disconnects and reports write failures', async () => {
    const ble = fakeBle();
    ble.write = async () => { throw new Error('write failed'); };
    const client = new BenchClient(ble, () => {}, () => {});
    await client.connect();
    ble.notify(status());
    await assert.rejects(client.send('arm'), /Bluetooth write failed/);
    assert.equal(ble.disconnected, true);
});

test('requires complete inversion settings or an explicit storage fault', async () => {
    const ble = fakeBle();
    const received = [];
    const client = new BenchClient(ble, value => received.push(value), () => {});
    await client.connect();
    ble.notify({ ...status(), storage: 'fault', inverted: undefined });
    assert.equal(received[0].storage, 'fault');
    ble.notify({ ...status(), inverted: [true, false] });
    assert.equal(client.ready, false);
    assert.equal(ble.disconnected, true);
});

test('validates the motion model when a board reports one', async () => {
    const model = [75, 760, 21, 280, 45, 50];
    for (const bad of [{ model }, { model: [101, 760, 21, 280, 45, 50], modelSaved: true },
        { model: [75, 760, 21, 280, 46, 50], modelSaved: true }, { model: [75, 760], modelSaved: true }]) {
        const ble = fakeBle();
        const client = new BenchClient(ble, () => {}, () => {});
        await client.connect();
        ble.notify({ ...status(), ...bad });
        assert.equal(client.ready, false);
    }
    const ble = fakeBle();
    const client = new BenchClient(ble, () => {}, () => {});
    await client.connect();
    ble.notify({ ...status(), model: [-1, 890, 22, 280, 0, 100], modelSaved: false });
    assert.equal(client.ready, true);
    // A board still on the five-value firmware stays connected.
    ble.notify({ ...status(), model: [75, 760, 21, 280, 77], modelSaved: true });
    assert.equal(client.ready, true);
    await client.stop();
});

test('disconnects again if a stopped connection completes late', async () => {
    const ble = fakeBle();
    let finishConnect;
    let connectStarted;
    const started = new Promise(resolve => { connectStarted = resolve; });
    ble.connect = () => {
        connectStarted();
        return new Promise(resolve => { finishConnect = resolve; });
    };
    let disconnects = 0;
    ble.disconnect = async () => { disconnects++; };
    const client = new BenchClient(ble, () => {}, () => {});
    const connecting = client.connect();
    await started;
    await client.stop();
    finishConnect();
    await assert.rejects(connecting, /Connection was stopped/);
    assert.equal(disconnects, 2);
    assert.equal(client.ready, false);
});

test('disconnects if command acknowledgement never arrives', async () => {
    const ble = fakeBle();
    const client = new BenchClient(ble, () => {}, () => {});
    await client.connect();
    ble.notify(status());
    await assert.rejects(client.send('arm'), /No command confirmation/);
    assert.equal(client.ready, false);
    assert.equal(ble.disconnected, true);
});

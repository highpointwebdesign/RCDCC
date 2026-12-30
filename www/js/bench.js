'use strict';

const $ = id => document.getElementById(id);
let client = null;
let status = null;
let busy = false;
let connecting = false;

const corners = ['Front Left', 'Front Right', 'Rear Left', 'Rear Right'];
corners.forEach((name, corner) => {
    const row = document.createElement('div');
    row.className = 'servo';
    const title = document.createElement('h3');
    title.textContent = name;
    row.appendChild(title);
    const setting = document.createElement('p');
    setting.id = `inversion-${corner}`;
    setting.textContent = 'Inversion: Unknown';
    row.appendChild(setting);
    const actions = document.createElement('div');
    actions.className = 'actions';
    [['Lower', 'test', 'lower'], ['Raise', 'test', 'raise'],
        ['Normal', 'invert', false], ['Inverted', 'invert', true]].forEach(([label, command, value]) => {
        const button = document.createElement('button');
        button.textContent = label;
        button.className = 'btn btn-outline-light';
        button.dataset.command = command;
        button.disabled = true;
        button.addEventListener('click', () => run(command,
            command === 'test' ? { corner, direction: value } : { corner, value }));
        actions.appendChild(button);
    });
    row.appendChild(actions);
    $('servos').appendChild(row);
});

function render() {
    const connected = !!(client && client.ready);
    $('connect').disabled = connected || connecting || !!(client && client.closing);
    $('disconnect').disabled = !client || !client.deviceId;
    const leavingBlocked = connected || connecting || !!(client && client.closing);
    $('back').classList.toggle('disabled', leavingBlocked);
    $('back').setAttribute('aria-disabled', String(leavingBlocked));
    $('connection').textContent = connecting ? 'Connecting' : connected ? 'Connected' : 'Disconnected';
    $('sensor').textContent = status ? status.sensor : 'Unknown';
    $('storage').textContent = status ? status.storage : 'Unknown';
    $('armed').textContent = status ? (status.armed ? 'Armed' : 'Disarmed') : 'Unknown';
    $('calibrate').disabled = !connected || busy || !status;
    $('arm').disabled = !connected || busy || !status || status.sensor !== 'ready' ||
        status.storage !== 'ready' || status.armed;
    $('disarm').disabled = !connected || busy || !status || !status.armed;
    document.querySelectorAll('[data-command]').forEach(button => {
        button.disabled = !connected || busy || !status ||
            (button.dataset.command === 'test' ? !status.armed || status.testing :
                status.armed || status.storage !== 'ready');
    });
    corners.forEach((name, corner) => {
        $(`inversion-${corner}`).textContent = `Inversion: ${
            status && status.storage === 'ready' ? (status.inverted[corner] ? 'Inverted' : 'Normal') : 'Unknown'
        }`;
    });
}

function message(text) {
    $('message').textContent = text;
}

async function run(command, fields) {
    busy = true;
    render();
    try {
        await client.send(command, fields);
        message(command === 'invert' ? 'Inversion setting saved.' : '');
    } catch (error) {
        message(error.message);
    } finally {
        busy = false;
        render();
    }
}

$('connect').addEventListener('click', async () => {
    const ble = window.Capacitor && window.Capacitor.Plugins && window.Capacitor.Plugins.BluetoothLe;
    if (!ble) {
        message('Bluetooth is available in the Android app, not this browser.');
        return;
    }
    connecting = true;
    message('');
    client = new BenchClient(ble, value => {
        status = value;
        if (value.storage === 'fault') {
            message('Settings storage error. Arming is disabled; restart the ESP32 and check the connection.');
        }
        if (value.id === -1 && !['boot', 'calibrating', 'disconnected'].includes(value.result)) {
            message(`Device error: ${value.result}`);
        }
        render();
    }, reason => {
        status = null;
        message(reason);
        render();
    });
    render();
    try {
        await client.connect();
    } catch (error) {
        status = null;
        message(`Connection failed: ${error.message}`);
    } finally {
        connecting = false;
        render();
    }
});

$('disconnect').addEventListener('click', () => client.stop());
$('calibrate').addEventListener('click', () => run('calibrate'));
$('arm').addEventListener('click', () => run('arm'));
$('disarm').addEventListener('click', () => run('disarm'));
$('back').addEventListener('click', event => {
    if ((client && (client.deviceId || client.closing)) || connecting) event.preventDefault();
});
document.addEventListener('visibilitychange', () => {
    if (document.hidden && client && client.deviceId) {
        client.stop('App backgrounded. Disconnected; check servo power.');
    }
});
render();

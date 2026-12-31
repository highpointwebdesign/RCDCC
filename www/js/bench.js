'use strict';

(() => {
const $ = id => document.getElementById(id);
let client = null;
let status = null;
let busy = false;
let connecting = false;
let driveDirty = false;
let remembered = false;
let garageRenderKey = null;
const garageStorageKey = 'rcdcc_prototype_boards_v1';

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
    if ($('back').tagName === 'BUTTON') $('back').disabled = leavingBlocked;
    $('connection').textContent = connecting ? 'Connecting' : connected ? 'Connected' : 'Disconnected';
    $('sensor').textContent = status ? status.sensor : 'Unknown';
    $('storage').textContent = status ? status.storage : 'Unknown';
    $('armed').textContent = status ? (status.armed ? 'Armed' : 'Disarmed') : 'Unknown';
    $('driveCurrent').textContent = status ? String(status.drive) : 'Unknown';
    $('driveSaved').textContent = !status || status.storage !== 'ready' ? 'Unknown' :
        status.savedDrive === -1 ? 'Not saved' : String(status.savedDrive);
    if (status && !driveDirty) $('driveValue').value = String(status.drive);
    $('driveSelected').textContent = $('driveValue').value;
    $('driveValue').disabled = !connected || busy || !status;
    $('driveApply').disabled = !connected || busy || !status ||
        status.testing || Number($('driveValue').value) === status.drive;
    $('driveSave').disabled = !connected || busy || !status || status.armed ||
        status.storage !== 'ready' || status.drive === status.savedDrive ||
        Number($('driveValue').value) !== status.drive;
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
    renderGarage();
}

function message(text) {
    $('message').textContent = text;
    const tuningMessage = $('tuningMessage');
    if (tuningMessage) tuningMessage.textContent = text;
    const garageMessage = $('prototypeGarageMessage');
    if (garageMessage) garageMessage.textContent = text;
}

function getBoards() {
    const raw = window.localStorage.getItem(garageStorageKey);
    if (raw === null) return [];
    const boards = JSON.parse(raw);
    if (!Array.isArray(boards) || boards.some(board => !board ||
        typeof board.id !== 'string' || !board.id ||
        typeof board.bleName !== 'string' || !board.bleName.startsWith('RCDCC-Bench-') ||
        typeof board.name !== 'string' || !board.name.trim())) {
        throw new Error('Invalid prototype Garage data.');
    }
    return boards;
}

function saveBoards(boards) {
    window.localStorage.setItem(garageStorageKey, JSON.stringify(boards));
    garageRenderKey = null;
}

function garageError(error) {
    console.error('Prototype Garage error:', error);
    message(`Prototype Garage: ${error.message}`);
}

function rememberBoard() {
    if (!$('prototypeGarageList') || remembered || !client || !client.ready ||
        !client.hasInitialStatus || !client.deviceId) return;
    remembered = true;
    try {
        const boards = getBoards();
        if (!boards.some(board => board.id === client.deviceId)) {
            boards.push({ id: client.deviceId, bleName: client.deviceName, name: client.deviceName });
            saveBoards(boards);
        }
    } catch (error) {
        garageError(error);
    }
}

function renderGarage() {
    const list = $('prototypeGarageList');
    if (!list) return;
    try {
        const boards = getBoards();
        const unavailable = connecting || !!(client && (client.deviceId || client.closing));
        const key = JSON.stringify([boards, unavailable, client && client.deviceId]);
        if (key === garageRenderKey) return;
        garageRenderKey = key;
        list.replaceChildren();
        if (!boards.length) {
            list.textContent = 'No prototype boards saved yet.';
            return;
        }
        boards.forEach(board => {
            const card = document.createElement('div');
            card.className = 'border rounded p-3 mb-3';
            const label = document.createElement('label');
            label.className = 'form-label';
            label.textContent = `Board name (${board.bleName})`;
            const input = document.createElement('input');
            input.className = 'form-control mb-2';
            input.maxLength = 40;
            input.value = board.name;
            label.appendChild(input);
            card.appendChild(label);
            const actions = document.createElement('div');
            actions.className = 'prototype-actions';
            const addButton = (text, handler, disabled = false) => {
                const button = document.createElement('button');
                button.type = 'button';
                button.className = 'btn btn-outline-light';
                button.textContent = text;
                button.disabled = disabled;
                button.addEventListener('click', handler);
                actions.appendChild(button);
            };
            addButton(client && client.deviceId === board.id ? 'Connected' : 'Connect',
                () => connect({ deviceId: board.id, name: board.bleName }), unavailable);
            addButton('Save name', () => {
                const name = input.value.trim();
                if (!name) {
                    message('Enter a board name.');
                    return;
                }
                try {
                    const current = getBoards();
                    const existing = current.find(item => item.id === board.id);
                    if (!existing) throw new Error('Board is no longer in Garage.');
                    existing.name = name;
                    saveBoards(current);
                    message('Board name saved on this device.');
                    renderGarage();
                } catch (error) { garageError(error); }
            });
            addButton('Remove', () => {
                if (!window.confirm(`Remove ${board.name} from prototype Garage? Board settings will not change.`)) return;
                try {
                    saveBoards(getBoards().filter(item => item.id !== board.id));
                    message('Board removed from prototype Garage.');
                    renderGarage();
                } catch (error) { garageError(error); }
            });
            card.appendChild(actions);
            list.appendChild(card);
        });
    } catch (error) {
        garageRenderKey = null;
        garageError(error);
    }
}

async function run(command, fields) {
    busy = true;
    render();
    try {
        const reply = await client.send(command, fields);
        if (command === 'drive' && reply.drive !== fields.value) {
            throw new Error('ESP32 reported a different Drive Mode value.');
        }
        if (command === 'save_drive' && reply.savedDrive !== fields.value) {
            throw new Error('ESP32 did not confirm the saved Drive Mode value.');
        }
        if (command === 'drive') driveDirty = false;
        message(command === 'invert' ? 'Inversion setting saved.' :
            command === 'drive' ? 'Drive Mode applied.' :
            command === 'save_drive' ? 'Drive Mode saved.' : '');
    } catch (error) {
        message(error.message);
    } finally {
        busy = false;
        render();
    }
}

async function connect(savedDevice = null) {
    const ble = window.Capacitor && window.Capacitor.Plugins && window.Capacitor.Plugins.BluetoothLe;
    if (!ble) {
        message('Bluetooth is available in the Android app, not this browser.');
        return;
    }
    connecting = true;
    remembered = false;
    message('');
    client = new BenchClient(ble, value => {
        status = value;
        rememberBoard();
        if (value.storage === 'fault') {
            message('Settings storage error. Arming is disabled; restart the ESP32 and check the connection.');
        }
        if (value.id === -1 && !['boot', 'calibrating', 'disconnected'].includes(value.result)) {
            message(`Device error: ${value.result}`);
        }
        render();
    }, reason => {
        status = null;
        driveDirty = false;
        message(reason);
        render();
    });
    render();
    try {
        await client.connect(savedDevice);
        rememberBoard();
    } catch (error) {
        status = null;
        message(`Connection failed: ${error.message}`);
    } finally {
        connecting = false;
        render();
    }
}
$('connect').addEventListener('click', () => connect());

$('disconnect').addEventListener('click', () => client.stop());
$('calibrate').addEventListener('click', () => run('calibrate'));
$('arm').addEventListener('click', () => run('arm'));
$('disarm').addEventListener('click', () => run('disarm'));
$('driveValue').addEventListener('input', () => {
    driveDirty = true;
    render();
});
$('driveApply').addEventListener('click', () => run('drive', { value: Number($('driveValue').value) }));
$('driveSave').addEventListener('click', () => run('save_drive', { value: status.drive }));
$('back').addEventListener('click', event => {
    if ((client && (client.deviceId || client.closing)) || connecting) {
        event.preventDefault();
    } else if (window.exitPrototypeMode) {
        event.preventDefault();
        window.exitPrototypeMode();
    }
});
document.addEventListener('visibilitychange', () => {
    if (document.hidden && client && client.deviceId) {
        client.stop('App backgrounded. Disconnected; check servo power.');
    }
});
render();
})();

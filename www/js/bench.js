'use strict';

(() => {
const $ = id => document.getElementById(id);
let client = null;
let status = null;
let busy = false;
let connecting = false;
let driveDirty = false;
let driveMode = 'auto';
// Order matches the model array in the board's status.
// Damping is shown the SuperScale way (higher sways more), so it is the reverse of decay.
const modelSliders = [
    { id: 'driveSpeed', key: 'speed', scale: 100, digits: 1 },
    { id: 'driveDamping', key: 'decay', scale: 100, digits: 2, reversed: true },
    { id: 'driveAmount', key: 'amount', scale: 100, digits: 1 },
    { id: 'driveRange', key: 'range', scale: 1, digits: 0 },
    { id: 'driveBalance', key: 'balance', scale: 1, digits: 0 }
];
const flip = (reversed, value) => reversed ? 100 - value : value;
const feelLabels = [[16, 'Firm'], [33, 'Sport'], [50, 'Balanced'], [66, 'Touring'], [83, 'Relaxed']];
const feelLabel = feel => (feelLabels.find(([limit]) => feel < limit) || [0, 'Loose'])[1];

// The original Auto mapping, in hundredths.
function autoModel(feel) {
    const t = feel / 100;
    const lerp = (a, b) => a + (b - a) * t;
    return {
        speed: Math.round(lerp(2.0, 9.5) * 10) * 10,
        decay: Math.round(lerp(0.55, 0.10) * 100),
        amount: Math.round(lerp(0.8, 3.4) * 10) * 10
    };
}

const driveName = feel => feel < 0 ? 'Custom' : `Auto ${feel} (${feelLabel(feel)})`;

let rideDirty = false;
let recording = false;
let recordingStarted = 0;
let recordingRows = [];
const recordingLimit = 120;
const recordingHeader = 'seconds,sensor,armed,testing,auto_position,speed,damping,amount,range,balance,ride_height,front_down_deg,right_down_deg,front_left_cmd,front_right_cmd,rear_left_cmd,rear_right_cmd';
const trimButtons = [];
const trimStep = 3;
// Move to the next multiple of 3, so older values like 1 still reach 0 and 15.
const nextTrim = (value, direction) => direction > 0 ?
    (Math.floor(value / trimStep) + 1) * trimStep : (Math.ceil(value / trimStep) - 1) * trimStep;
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

if ($('trims')) {
    corners.forEach((name, corner) => {
        const row = document.createElement('div');
        row.className = 'trim-row';
        const label = document.createElement('span');
        label.textContent = name;
        const value = document.createElement('strong');
        value.id = `trim-${corner}`;
        value.textContent = 'Unknown';
        row.appendChild(label);
        [[-1, '−'], [1, '+']].forEach(([step, text]) => {
            const button = document.createElement('button');
            button.type = 'button';
            button.textContent = text;
            button.className = 'btn btn-outline-light';
            button.disabled = true;
            button.setAttribute('aria-label', `${step > 0 ? 'Raise' : 'Lower'} ${name} trim`);
            button.addEventListener('click', () => run('trim', { corner, value: nextTrim(status.trim[corner], step) }));
            trimButtons.push({ button, corner, step });
            row.appendChild(button);
            if (step < 0) row.appendChild(value);
        });
        $('trims').appendChild(row);
    });
}

function renderRide(connected) {
    if (!$('rideValue')) return;
    const supported = !!status && status.ride !== undefined;
    $('rideUnsupported').hidden = !status || supported;
    $('rideCurrent').textContent = supported ? String(status.ride) : 'Unknown';
    $('rideStored').textContent = supported ? (status.rideSaved ? 'Saved' : 'Not saved') : 'Unknown';
    if (supported && !rideDirty) $('rideValue').value = String(status.ride);
    $('rideSelected').textContent = $('rideValue').value;
    const unavailable = !connected || busy || !supported;
    $('rideValue').disabled = unavailable;
    $('rideApply').disabled = unavailable || Number($('rideValue').value) === status.ride;
    $('rideSave').disabled = unavailable || status.armed || status.storage !== 'ready' || status.rideSaved;
    trimButtons.forEach(({ button, corner, step }) => {
        button.disabled = unavailable || Math.abs(nextTrim(status.trim[corner], step)) > 15;
    });
    corners.forEach((name, corner) => {
        const value = $(`trim-${corner}`);
        if (value) value.textContent = supported ?
            `${status.trim[corner] > 0 ? '+' : ''}${status.trim[corner]}°` : 'Unknown';
    });
}

function diagnosticValue(value) {
    return typeof value === 'number' && Number.isFinite(value) ? value : null;
}

function diagnosticAngles(value) {
    return Array.isArray(value) && value.length === 4 && value.every(item => diagnosticValue(item) !== null) ?
        value : null;
}

function renderDiagnostics(connected) {
    if (!$('diagnosticFront')) return;
    const ready = connected && status && status.sensor === 'ready';
    const front = ready ? diagnosticValue(status.front) : null;
    const right = ready ? diagnosticValue(status.right) : null;
    const angles = ready && status.armed ? diagnosticAngles(status.angles) : null;
    $('diagnosticFront').textContent = front === null ? 'Unknown' : `${front.toFixed(1)}°`;
    $('diagnosticRight').textContent = right === null ? 'Unknown' : `${right.toFixed(1)}°`;
    $('diagnosticAngles').textContent = angles ? angles.map(value => `${value.toFixed(1)}°`).join(', ') : 'Unknown';
    $('diagnosticStart').disabled = !connected || !status || recording;
    $('diagnosticStop').disabled = !recording;
    $('diagnosticSelect').disabled = recordingRows.length === 0;
}

function recordStatus(value) {
    if (!recording) return;
    const angles = value.armed ? diagnosticAngles(value.angles) : null;
    const ready = value.sensor === 'ready';
    const model = value.model?.length === 6 ?
        [value.model[0], ...modelSliders.map(({ scale, reversed }, index) =>
            flip(reversed, value.model[index + 1]) / scale)] : [null, null, null, null, null, null];
    const row = [
        ((Date.now() - recordingStarted) / 1000).toFixed(2), value.sensor, value.armed, value.testing,
        ...model, value.ride,
        ready ? diagnosticValue(value.front) : null, ready ? diagnosticValue(value.right) : null,
        ...(ready && angles ? angles : [null, null, null, null])
    ];
    recordingRows.push(row.map(item => item == null ? '' : item).join(','));
    $('diagnosticLog').value = [recordingHeader, ...recordingRows].join('\n');
    if (recordingRows.length >= recordingLimit) {
        recording = false;
        $('diagnosticState').textContent = `Recording stopped at ${recordingLimit} readings.`;
    } else {
        $('diagnosticState').textContent = `Recording: ${recordingRows.length} readings.`;
    }
}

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
    renderDrive(connected);
    $('calibrate').disabled = !connected || busy || !status;
    $('arm').disabled = !connected || busy || !status || status.sensor !== 'ready' ||
        status.storage !== 'ready' || status.armed;
    $('disarm').disabled = !connected || busy || !status || !status.armed;
    if ($('tuningArm')) $('tuningArm').disabled = $('arm').disabled;
    if ($('tuningDisarm')) $('tuningDisarm').disabled = $('disarm').disabled;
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
    renderRide(connected);
    renderDiagnostics(connected);
    renderGarage();
}

function selectedModel() {
    return [driveMode === 'auto' ? Number($('driveFeel').value) : -1,
        ...modelSliders.map(({ id, reversed }) => flip(reversed, Number($(id).value)))];
}

// Range and balance are setup values, so Auto leaves them alone.
function useAutoValues() {
    const values = autoModel(Number($('driveFeel').value));
    modelSliders.forEach(({ id, key, reversed }) => {
        if (key in values) $(id).value = String(flip(reversed, values[key]));
    });
}

function renderDrive(connected) {
    const supported = status?.model?.length === 6;
    $('driveUnsupported').hidden = !status || supported;
    $('driveCurrent').textContent = supported ? driveName(status.model[0]) : 'Unknown';
    $('driveSaved').textContent = !supported || status.storage !== 'ready' ? 'Unknown' :
        status.modelSaved ? 'Saved' : 'Not saved';
    if (supported && !driveDirty) {
        const [feel, ...values] = status.model;
        driveMode = feel < 0 ? 'custom' : 'auto';
        if (feel >= 0) $('driveFeel').value = String(feel);
        modelSliders.forEach(({ id, reversed }, index) => {
            $(id).value = String(flip(reversed, values[index]));
        });
    }
    const unavailable = !connected || busy || !supported;
    for (const [id, mode] of [['driveModeAuto', 'auto'], ['driveModeCustom', 'custom']]) {
        $(id).disabled = unavailable;
        $(id).classList.toggle('btn-warning', driveMode === mode);
        $(id).classList.toggle('btn-outline-light', driveMode !== mode);
        $(id).setAttribute('aria-pressed', String(driveMode === mode));
    }
    $('driveAutoGroup').hidden = driveMode !== 'auto';
    $('driveCustomGroup').hidden = driveMode !== 'custom';
    $('driveFeel').disabled = unavailable;
    $('driveFeelSelected').textContent = $('driveFeel').value;
    $('driveFeelLabel').textContent = feelLabel(Number($('driveFeel').value));
    modelSliders.forEach(({ id, scale, digits }) => {
        $(id).disabled = unavailable;
        $(`${id}Selected`).textContent = (Number($(id).value) / scale).toFixed(digits);
    });
    const changed = supported && selectedModel().some((value, index) => value !== status.model[index]);
    $('driveApply').disabled = unavailable || status.testing || !changed;
    $('driveSave').disabled = unavailable || status.armed || status.storage !== 'ready' ||
        status.modelSaved || changed;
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
        if (command === 'drive' && (!reply.model || [fields.feel,
            ...modelSliders.map(({ key }) => fields[key])].some((value, index) => reply.model[index] !== value))) {
            throw new Error('ESP32 reported a different Drive Mode value.');
        }
        if (command === 'save_drive' && reply.modelSaved !== true) {
            throw new Error('ESP32 did not confirm the saved Drive Mode value.');
        }
        if (command === 'drive') driveDirty = false;
        if (command === 'height' && reply.ride !== fields.value) {
            throw new Error('ESP32 reported a different ride height.');
        }
        if (command === 'trim' && reply.trim[fields.corner] !== fields.value) {
            throw new Error('ESP32 reported a different trim value.');
        }
        if (command === 'save_ride' && reply.rideSaved !== true) {
            throw new Error('ESP32 did not confirm the saved ride height.');
        }
        if (command === 'height') rideDirty = false;
        message(command === 'invert' ? 'Inversion setting saved.' :
            command === 'height' ? 'Ride height applied.' :
            command === 'trim' ? 'Trim applied.' :
            command === 'save_ride' ? 'Ride height and trim saved.' :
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
        recordStatus(value);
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
        if (recording) {
            recording = false;
            $('diagnosticState').textContent = 'Recording stopped: disconnected.';
        }
        driveDirty = false;
        rideDirty = false;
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
if ($('tuningArm')) $('tuningArm').addEventListener('click', () => run('arm'));
if ($('tuningDisarm')) $('tuningDisarm').addEventListener('click', () => run('disarm'));
if ($('diagnosticStart')) {
    $('diagnosticStart').addEventListener('click', () => {
        recordingRows = [];
        recordingStarted = Date.now();
        recording = true;
        $('diagnosticLog').value = recordingHeader;
        $('diagnosticState').textContent = 'Recording: waiting for readings.';
        render();
    });
    $('diagnosticStop').addEventListener('click', () => {
        recording = false;
        $('diagnosticState').textContent = `Recording stopped: ${recordingRows.length} readings.`;
        render();
    });
    $('diagnosticSelect').addEventListener('click', () => {
        $('diagnosticLog').focus();
        $('diagnosticLog').select();
    });
}
$('driveFeel').addEventListener('input', () => {
    driveDirty = true;
    useAutoValues();
    render();
});
for (const { id } of modelSliders) {
    $(id).addEventListener('input', () => {
        driveDirty = true;
        render();
    });
}
$('driveModeAuto').addEventListener('click', () => {
    driveDirty = true;
    driveMode = 'auto';
    useAutoValues();
    render();
});
// Custom starts from whatever Auto was showing.
$('driveModeCustom').addEventListener('click', () => {
    driveDirty = true;
    driveMode = 'custom';
    render();
});
$('driveApply').addEventListener('click', () => {
    const [feel, ...values] = selectedModel();
    const fields = { feel };
    modelSliders.forEach(({ key }, index) => { fields[key] = values[index]; });
    run('drive', fields);
});
$('driveSave').addEventListener('click', () => run('save_drive'));
if ($('rideValue')) {
    $('rideValue').addEventListener('input', () => {
        rideDirty = true;
        render();
    });
    $('rideApply').addEventListener('click', () => run('height', { value: Number($('rideValue').value) }));
    $('rideSave').addEventListener('click', () => run('save_ride'));
}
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

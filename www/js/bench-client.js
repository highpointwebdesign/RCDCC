'use strict';

class BenchClient {
    constructor(ble, onStatus, onDisconnect) {
        this.ble = ble;
        this.onStatus = onStatus;
        this.onDisconnect = onDisconnect;
        this.service = '4fafc202-1fb5-459e-8fcc-c5c9c331914b';
        this.commandUuid = '4fafc203-1fb5-459e-8fcc-c5c9c331914b';
        this.statusUuid = '4fafc204-1fb5-459e-8fcc-c5c9c331914b';
        this.deviceId = null;
        this.deviceName = null;
        this.pending = null;
        this.listeners = [];
        this.nextId = 0;
        this.hasInitialStatus = false;
        this.ready = false;
        this.closing = false;
        this.lastStatus = 0;
        this.watchdog = null;
    }

    async connect(savedDevice = null) {
        await this.ble.initialize();
        const device = savedDevice || await this.ble.requestDevice({
            namePrefix: 'RCDCC-Bench-',
            optionalServices: [this.service]
        });
        if (!device || !device.deviceId || !String(device.name || '').startsWith('RCDCC-Bench-')) {
            throw new Error('Select an RCDCC-Bench device.');
        }
        this.deviceId = device.deviceId;
        this.deviceName = device.name;
        const deviceId = this.deviceId;
        const checkConnection = () => {
            if (this.deviceId !== deviceId) throw new Error('Connection was stopped.');
        };
        const listen = async (key, callback) => {
            const listener = await this.ble.addListener(key, callback);
            if (this.deviceId !== deviceId) {
                await listener.remove();
                throw new Error('Connection was stopped.');
            }
            this.listeners.push(listener);
        };
        let connected = false;
        try {
            await listen(`disconnected|${deviceId}`, () => {
                this.lostConnection('Bluetooth disconnected. Servo signals should be off.');
            });
            await this.ble.connect({ deviceId });
            connected = true;
            checkConnection();
            const mtu = await this.ble.getMtu({ deviceId: this.deviceId });
            checkConnection();
            if (!mtu || mtu.value < 247) throw new Error('Bluetooth MTU is too small for prototype status.');
            const key = `notification|${this.deviceId}|${this.service}|${this.statusUuid}`;
            await listen(key, event => this.receive(event));
            checkConnection();
            await this.ble.startNotifications({
                deviceId: this.deviceId, service: this.service, characteristic: this.statusUuid
            });
            checkConnection();
            this.ready = true;
            this.lastStatus = Date.now();
            this.watchdog = setInterval(() => {
                if (Date.now() - this.lastStatus > 5000) {
                    this.stop('Status updates stopped. Disconnecting; check servo power.');
                }
            }, 1000);
        } catch (error) {
            if (this.deviceId === deviceId) {
                await this.stop();
            } else if (connected) {
                try {
                    await this.ble.disconnect({ deviceId });
                } catch (disconnectError) {
                    throw new Error(`Could not confirm disconnection: ${disconnectError.message}. Check servo power.`);
                }
            }
            throw error;
        }
    }

    receive(event) {
        if (!this.deviceId) return;
        try {
            const hex = event && event.value;
            if (typeof hex !== 'string' || hex.length % 2 || !/^[0-9a-f]+$/i.test(hex)) {
                throw new Error('Invalid Bluetooth status payload.');
            }
            const bytes = new Uint8Array(hex.match(/../g).map(value => parseInt(value, 16)));
            const status = JSON.parse(new TextDecoder().decode(bytes));
            if (!['ready', 'calibrating', 'fault'].includes(status.sensor) ||
                typeof status.armed !== 'boolean' || typeof status.testing !== 'boolean' ||
                !['ready', 'fault'].includes(status.storage) ||
                (status.storage === 'ready' &&
                    (!Array.isArray(status.inverted) || status.inverted.length !== 4 ||
                    !status.inverted.every(value => typeof value === 'boolean'))) ||
                // Model: [auto position, speed, decay, amount, range, balance].
                // Older firmware sends none, or five values that the app no longer edits.
                (status.model !== undefined &&
                    (!Array.isArray(status.model) || ![5, 6].includes(status.model.length) ||
                    !status.model.every(value => Number.isInteger(value)) ||
                    (status.model.length === 6 &&
                        ![[-1, 100], [50, 1500], [5, 95], [10, 400], [0, 45], [0, 100]].every(([min, max], index) =>
                            status.model[index] >= min && status.model[index] <= max)) ||
                    typeof status.modelSaved !== 'boolean')) ||
                // Older firmware sends no ride height fields.
                (status.ride !== undefined &&
                    (!Number.isInteger(status.ride) || status.ride < 0 || status.ride > 100 ||
                    !Array.isArray(status.trim) || status.trim.length !== 4 ||
                    !status.trim.every(value => Number.isInteger(value) && Math.abs(value) <= 15) ||
                    typeof status.rideSaved !== 'boolean')) ||
                !Number.isInteger(status.id) || typeof status.result !== 'string') {
                throw new Error('Incomplete prototype status.');
            }
            if (!this.hasInitialStatus) {
                this.nextId = Math.max(0, status.id);
                this.hasInitialStatus = true;
            }
            this.lastStatus = Date.now();
            this.onStatus(status);
            if (this.pending && status.id === this.pending.id) {
                const pending = this.pending;
                this.pending = null;
                clearTimeout(pending.timer);
                if (status.result === 'ok' || (pending.command === 'calibrate' && status.result === 'calibrating')) {
                    pending.resolve(status);
                } else {
                    pending.reject(new Error(`Command rejected: ${status.result}`));
                }
            }
        } catch (error) {
            this.stop(`Invalid status: ${error.message}. Disconnecting; check servo power.`);
        }
    }

    send(command, fields = {}) {
        if (!this.ready || !this.deviceId) return Promise.reject(new Error('Not connected.'));
        if (this.pending) return Promise.reject(new Error('Another command is in progress.'));
        const id = this.nextId = (this.nextId + 1) % 2147483648;
        const bytes = new TextEncoder().encode(JSON.stringify({ id, command, ...fields }));
        const value = Array.from(bytes, byte => byte.toString(16).padStart(2, '0')).join('');
        const result = new Promise((resolve, reject) => {
            const timer = setTimeout(() => {
                this.pending = null;
                reject(new Error('No command confirmation. Disconnecting; check servo power.'));
                this.stop();
            }, 5000);
            this.pending = { id, command, resolve, reject, timer };
        });
        this.ble.write({
            deviceId: this.deviceId, service: this.service, characteristic: this.commandUuid, value
        }).catch(error => this.stop(`Bluetooth write failed: ${error.message}. Check servo power.`));
        return result;
    }

    lostConnection(message) {
        if (!this.deviceId) return;
        this.ready = false;
        this.deviceId = null;
        clearInterval(this.watchdog);
        if (this.pending) {
            clearTimeout(this.pending.timer);
            this.pending.reject(new Error(message));
            this.pending = null;
        }
        const listeners = this.listeners.splice(0);
        listeners.forEach(listener => listener.remove().catch(error => console.error('Listener cleanup failed:', error)));
        this.onDisconnect(message);
    }

    async stop(message = 'Disconnected. Servo signals should be off.') {
        const deviceId = this.deviceId;
        if (!deviceId) return;
        this.closing = true;
        this.lostConnection(message);
        try {
            await this.ble.disconnect({ deviceId });
        } catch (error) {
            message = `Disconnect failed: ${error.message}. Check servo power.`;
        } finally {
            this.closing = false;
            this.onDisconnect(message);
        }
    }
}

if (typeof module !== 'undefined') module.exports = BenchClient;

const ABSENCE = 1000;
const INTERVAL = 30000;

// Starts an engine again that left the bus: calls `revive` after a second, but not twice within half a minute.
// `revive` returns whether it did anything. `clock`: {now() -> ms, after(ms, done) -> function that cancels}.
export class Reviver {
    constructor(revive, clock) {
        this._revive = revive;
        this._clock = clock;
        this._running = false;
        this._last = -Infinity;
        this._cancel = null;
    }

    running(isRunning) {
        if (isRunning === this._running)
            return;
        this._running = isRunning;
        this.destroy();
        if (!isRunning) {
            const wait = Math.max(ABSENCE, this._last + INTERVAL - this._clock.now());
            this._cancel = this._clock.after(wait, () => this._expired());
        }
    }

    // Ends the wait.
    destroy() {
        this._cancel?.();
        this._cancel = null;
    }

    _expired() {
        this._cancel = null;
        if (this._revive())
            this._last = this._clock.now();
    }
}

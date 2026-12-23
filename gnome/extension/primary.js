// The longest text the engine takes, in bytes of UTF-8.
const MAX_BYTES = 3900;

// Reads the primary selection when the engine asks for it, and only then. Of its changes only the time is kept.
export class PrimaryReader {
    // read(done) calls done(text or null) once; mayRead() -> whether a source of Punto is current;
    // answer(request, changed, tooLong, text).
    constructor({read, mayRead, answer}) {
        this._read = read;
        this._mayRead = mayRead;
        this._answer = answer;
        this._changed = 0;
    }

    // The selection changed at `time`, microseconds of the monotonic clock.
    changed(time) {
        this._changed = time;
    }

    asked(request) {
        if (!this._mayRead()) {
            this._answer?.(request, 0, false, '');
            return;
        }
        // From before the reading: the text may be newer than this time, but never older.
        const changed = this._changed;
        this._read(text => {
            const tooLong = new TextEncoder().encode(text ?? '').length > MAX_BYTES;
            this._answer?.(request, changed, tooLong, tooLong ? '' : text ?? '');
        });
    }

    // Nothing is answered any more.
    destroy() {
        this._answer = null;
    }
}

export class Forwarder {
    constructor(_shell) {}
    forward(_code, _state, _press) {}
    commit(_text) {}
    filter(_code, _press, _own) {
        return false;
    }
    drop() {}
    destroy() {}
}

export function attach(_inputMethod, _forwarder, _mayWork) {
    return () => {};
}

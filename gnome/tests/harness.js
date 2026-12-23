// A small test runner for plain gjs: tests are run one after another, checks throw.
import GLib from 'gi://GLib';

const tests = [];

export function test(name, body) {
    tests.push({name, body});
}

export function equal(actual, expected, what = 'value') {
    const [a, e] = [JSON.stringify(actual), JSON.stringify(expected)];
    if (a !== e)
        throw new Error(`${what}: got ${a}, expected ${e}`);
}

export function sleep(ms) {
    return new Promise(resolve => GLib.timeout_add(GLib.PRIORITY_DEFAULT, ms, () => {
        resolve();
        return GLib.SOURCE_REMOVE;
    }));
}

// Waits until `done` holds, at most `limit` ms; false when it does not.
export async function until(done, limit = 3000) {
    const end = GLib.get_monotonic_time() + limit * 1000;
    while (!done()) {
        if (GLib.get_monotonic_time() > end)
            return false;
        await sleep(5);
    }
    return true;
}

// Runs the tests with the names in `filter` (joined with `,`, empty: all); the exit code of the program.
export async function run(filter = '') {
    if (filter === '--list-tests') {
        tests.forEach(({name}) => print(name));
        return 0;
    }
    const names = filter.split(',').map(name => name.trim()).filter(name => name);
    const unknown = names.filter(name => !tests.some(each => each.name === name));
    if (unknown.length || !tests.length) {
        printerr(`no such test: ${unknown.join(', ')}`);
        return 2;
    }
    let failed = 0;
    for (const {name, body} of tests.filter(each => !names.length || names.includes(each.name))) {
        try {
            await body();
            print(`PASS  ${name}`);
        } catch (error) {
            failed++;
            print(`FAIL  ${name}\n      ${error}\n${error.stack}`);
        }
    }
    print(failed ? `${failed} failed` : 'all passed');
    return failed ? 1 : 0;
}

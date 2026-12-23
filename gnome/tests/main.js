// gjs -m main.js <test file>... -- [names joined with `,` | --list-tests]
import GLib from 'gi://GLib';
import System from 'system';

import {run} from './harness.js';

const end = ARGV.indexOf('--');
const loop = new GLib.MainLoop(null, false);
let result = 1;

async function main() {
    for (const file of ARGV.slice(0, end))
        await import(`./${file}`);
    result = await run(ARGV[end + 1]);
}

main().catch(error => printerr(`${error}\n${error.stack}`)).finally(() => loop.quit());
loop.run();
System.exit(result);

// Node 22.2+ | node scripts/sw-probe.mjs part.sldprt [new-output-directory]
// Verify directory entries against their local records before inflating.
import * as z from 'node:zlib';
import * as fs from 'node:fs';
import { join } from 'node:path';
const argv = globalThis.process?.argv ?? [];
import { pathToFileURL } from 'node:url';

export function scan(b){
    if (b.readUInt32BE(4) !== 4) throw Error('Unsupported container');
    const streams = [];
    let budget = 256 * 1024 * 1024;
    const marker = Buffer.from('0000140006000800', 'hex');
    const seen = new Set();
    for (let cursor = 12; cursor < b.length;) {
        const hit = b.indexOf(marker, cursor);
        if (hit < 0 || hit + 42 > b.length) break;
        cursor = hit + 1;
        const dir = hit - 4;
        const p = 8 + b.readUInt32LE(dir + 42);
        const len = b.readUInt16LE(dir + 28);
        if (seen.has(p) || !len || p + 30 + len > dir || dir + 46 + len > b.length) continue;
        if (!b.subarray(p + 4, p + 28).equals(b.subarray(dir + 6, dir + 30)) ||
            !b.subarray(p + 30, p + 30 + len).equals(b.subarray(dir + 46, dir + 46 + len))) continue;
        seen.add(p);
        const packed = b.readUInt32LE(p + 18);
        const size = b.readUInt32LE(p + 22);
        const start = p + 30 + b.readUInt16LE(p + 26);
        const end = start + b.readUInt16LE(p + 28) + packed;
        if (end > dir || (budget -= size) < 0) throw Error('Invalid length or budget exceeded');
        const name = b.subarray(p + 30, start).map(x => (x >> 4) | (x << 4)).toString();
        const raw = b.subarray(end - packed, end);
        const data = b.readUInt16LE(p + 8) === 8 ? z.inflateRawSync(raw, {maxOutputLength: size || 1}) : raw;
        if (data.length !== size || z.crc32(data) !== b.readUInt32LE(p + 14)) throw Error('Invalid stream ' + name);
        streams.push({name, data});
        cursor = dir + 46 + len;
    }
    if (!streams.length) throw Error('No supported streams');
    return streams;
}

if (argv[1] && import.meta.url === pathToFileURL(argv[1]).href) {
    const [, , file, out] = argv;
    if (!file) throw Error('Expected part.sldprt [new-output-directory]');
    const records = scan(fs.readFileSync(file));
    if (out) fs.mkdirSync(out);
    records.forEach(({name, data}, i) => {
        const ext = name === 'PreviewPNG' ? '.png' : '.bin';
        const id = String(i).padStart(4, '0') + ext;
        console.log(id, data.length, JSON.stringify(name));
        if (out) fs.writeFileSync(join(out, id), data, {flag: 'wx'});
    });
}

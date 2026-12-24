// Experimental SW2022 nonperiodic bicubic support surface probe.
// node scripts/sw-surface.mjs part.SLDPRT > poles.txt (ASCII)
import fs from 'node:fs';
import { inflateSync } from 'node:zlib';
import { scan } from './sw-probe.mjs';

const partition = scan(fs.readFileSync(process.argv[2]))
    .find(x => x.name === 'Contents/Config-0-Partition')?.data;
if (!partition) throw Error('Missing default partition');
const end = partition.readUInt32LE(0) - 4;
if (end > partition.length) throw Error('Truncated partition');
let remaining = 128 * 1024 * 1024;
const chunks = [];
for (let p = 20; p < end;) {
    const size = partition.readUInt32LE(p + 4);
    p += 8;
    if (p + size > end) throw Error('Truncated chunk');
    const data = inflateSync(partition.subarray(p, p + size), {maxOutputLength: remaining});
    chunks.push(data);
    remaining -= data.length;
    p += size;
}
const b = Buffer.concat(chunks);
if (!b.includes('SCH_3301247_33103_13006')) throw Error('Unsupported XT schema');

// Resolve only unique, typed array references. No face ownership inferred.
function array(type, count, id) {
    const header = Buffer.alloc(8);
    header.writeUInt16BE(type);
    header.writeUInt32BE(count, 2);
    header.writeUInt16BE(id, 6);
    const at = b.indexOf(header);
    if (!id || at < 0 || b.indexOf(header, at + 1) >= 0) throw Error('Invalid array reference');
    const p = at + 8;
    return Array.from({length: count}, (_, i) => type === 127
        ? b.readUInt16BE(p + 2*i) : b.readDoubleBE(p + 8*i));
}
const tag = Buffer.from([0, 126, 255]);
for (let i = b.indexOf(tag); i >= 0; i = b.indexOf(tag, i+1)) {
    const p = i + 5;
    if (p + 40 > b.length || b.readUInt16BE(p) || b.readUInt32BE(p+2) !== 0x30003
        || b.readUInt32BE(p+24) !== 0x00010001 || b.readUInt16BE(p+28) !== 3) continue;
    const u = b.readUInt32BE(p+6), v = b.readUInt32BE(p+10);
    const ku = b.readUInt32BE(p+16), kv = b.readUInt32BE(p+20);
    if (u < 4 || v < 4 || u*v > 100000 || ku < 2 || kv < 2 || ku > u || kv > v) continue;
    const ids = Array.from({length:5}, (_, j) => b.readUInt16BE(p+30+j*2));
    const xyz = array(45, 3*u*v, ids[0]).map(x => x*1000);
    if (!xyz.every(Number.isFinite)) throw Error('Invalid poles');
    function direction(n, k, j) {
        const m = array(127, k, ids[j]), t = array(128, k, ids[j+2]);
        if (m.reduce((a,x) => a+x,0) !== n+4 ||
            !m.every((x,i) => i && i < k-1 ? x >= 1 && x <= 3 : x === 4) ||
            !t.every((x,i) => Number.isFinite(x) && (!i || x > t[i-1]))) throw Error('Invalid knots');
        return [...m, ...t];
    }
    console.log([u,v,ku,kv,...direction(u,ku,1),...direction(v,kv,2),...xyz].join(' '));
    process.exitCode = 0;
    break;
}
if (process.exitCode !== 0) throw Error('No supported type 126 record');

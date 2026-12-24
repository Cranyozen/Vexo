// Node 22.2+  node scripts/sw-mesh.mjs part.sldprt new-file.stl
// Saved display tessellation only. Layout reference:
// https://github.com/blussyya/sldprt-format-research/blob/main/format/2-display-mesh.md
import fs from 'node:fs';
import { pathToFileURL } from 'node:url';
import { scan } from './sw-probe.mjs';

const marker = Buffer.from('040000000800000002000000', 'hex');

function faceAt(d, offset) {
    let p = offset;
    function array(width, kind, count) {
        if (p + 16 > d.length || d.readUInt32LE(p) !== width ||
            d.readUInt32LE(p+4) !== kind || d.readUInt32LE(p+8) !== 2 ||
            d.readUInt32LE(p+12) !== count) return null;
        const start = p + 16;
        p = start + width * count;
        return p <= d.length ? d.subarray(start, p) : null;
    }
    const s = d.readUInt32LE(p+12);
    const lengths = array(4, 8, s);
    if (!s || !lengths || p+16 > d.length || d.readUInt32LE(p) !== 12) return;
    let v = 0;
    for (let i = 0; i < s; ++i) {
        const n = lengths.readUInt32LE(i*4);
        if (n < 3) return;
        v += n;
    }
    const xyz = array(12, 100, v);
    const normals = array(12, 100, v);
    const edges = 2*(v-s);
    if (!xyz || !normals || !array(4, 8, edges)) return;
    const sections = array(4, 8, s);
    if (!sections || !array(1, 8, edges)) return;
    for (let i = 0; i < s; ++i)
        if (sections.readUInt32LE(i*4) !== 2*lengths.readUInt32LE(i*4)-2) return;
    return {lengths, xyz, normals, end:p, count:v-2*s};
}

const vec = (data,i) => [0,4,8].map(k => data.readFloatLE(i*12+k));
// Canonicalize roundoff at coordinate planes so matching seams share STL vertices.
const mm = x => Math.abs(x) < 1e-12 ? 0 : Math.fround(x * 1000);
const diff = (a,b) => a.map((x,i) => x-b[i]);
const dot = (a,b) => a.reduce((sum,x,i) => sum+x*b[i],0);

export function mesh(d) {
    const faces = [];
    let count = 0;
    for (let p = 0; (p = d.indexOf(marker,p)) >= 0 && p+16 <= d.length;) {
        const face = faceAt(d,p);
        if (!face) { ++p; continue; }
        faces.push(face);
        count += face.count;
        p = face.end;
    }
    if (!count) throw Error('No supported display faces');
    const stl = Buffer.alloc(84 + 50*count);
    stl.write('SolidWorks display mesh (mm)');
    let written = 0;
    for (const {lengths,xyz,normals} of faces) {
        let start = 0;
        for (let i = 0; i < lengths.length; i += 4) {
            const end = start + lengths.readUInt32LE(i);
            for (let j = start+2; j < end; ++j) {
                let a = vec(xyz,j-2).map(mm), b = vec(xyz,j-1).map(mm);
                const c = vec(xyz,j).map(mm);
                if ((j-start)%2) [a,b] = [b,a];
                const u = diff(b,a), v = diff(c,a);
                let n = [0,1,2].map(k => u[(k+1)%3]*v[(k+2)%3]-u[(k+2)%3]*v[(k+1)%3]);
                const len = Math.hypot(...n);
                if (!Number.isFinite(len)) throw Error('Invalid coordinates');
                if (!len) continue;
                if (dot(n,vec(normals,j)) < 0) {
                    [a,b] = [b,a];
                    n = n.map(x => -x);
                }
                let pos = 84 + 50*written++;
                for (const x of [...n.map(x => x/len), ...a,...b,...c]) {
                    if (!Number.isFinite(Math.fround(x))) throw Error('STL overflow');
                    stl.writeFloatLE(x,pos);
                    pos += 4;
                }
            }
            start = end;
        }
    }
    if (!written) throw Error('Only degenerate triangles');
    stl.writeUInt32LE(written,80);
    return {faces:faces.length, triangles:written, skipped:count-written, stl:stl.subarray(0,84+50*written)};
}

export function convert(bytes) {
    const lists = scan(bytes).filter(r => r.name === 'Contents/DisplayLists');
    if (lists.length !== 1) throw Error('Expected one DisplayLists stream');
    return mesh(lists[0].data);
}

const argv = globalThis.process?.argv ?? [];
if (argv[1] && import.meta.url === pathToFileURL(argv[1]).href) {
    if (argv.length !== 4) throw Error('Expected input.sldprt output.stl');
    const {stl,...stats} = convert(fs.readFileSync(argv[2]));
    fs.writeFileSync(argv[3],stl,{flag:'wx'});
    console.log(stats);
}

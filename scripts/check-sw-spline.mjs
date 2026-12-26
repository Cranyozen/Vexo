// node scripts/check-sw-spline.mjs build/Release/vexo-conv.exe path/to/servo.SLDPRT
import assert from 'node:assert/strict';
import { execFileSync } from 'node:child_process';
import { mkdtempSync, readFileSync, rmSync } from 'node:fs';
import { tmpdir } from 'node:os';
import { join, resolve } from 'node:path';

const [, , exe, part] = process.argv;
if (!part) throw Error('Expected vexo-conv and the SW2022 servo sample');
const dir = mkdtempSync(join(tmpdir(), 'vexo-spline-'));
try {
    const closed = join(dir, 'solid.step');
    execFileSync(resolve(exe), [resolve(part), '-e', closed], {
        env: {...process.env, VEXO_SW_SPLINE_PREVIEW: '0'}
    });
    const solid = readFileSync(closed, 'ascii').replace(/\s+/g, '');
    for (const [type, count] of Object.entries({
        MANIFOLD_SOLID_BREP: 1, CLOSED_SHELL: 1, OPEN_SHELL: 0, ADVANCED_FACE: 86,
        PLANE: 42, CYLINDRICAL_SURFACE: 35, SPHERICAL_SURFACE: 4, CONICAL_SURFACE: 5
    })) assert.equal(solid.split('=' + type + '(').length - 1, count, type);
    const boundaries = new Map();
    for (const [, id] of solid.matchAll(/#(\d+)=EDGE_CURVE\(/g)) boundaries.set(id, 0);
    for (const [, id] of solid.matchAll(/=ORIENTED_EDGE\('',\*,\*,#(\d+),/g)) {
        assert.ok(boundaries.has(id));
        boundaries.set(id, boundaries.get(id) + 1);
    }
    assert.ok(boundaries.size > 0);
    for (const count of boundaries.values()) assert.equal(count, 2);
    console.log('Verified closed servo solid with 86 faces and', boundaries.size, 'paired edges');

    const file = join(dir, 'patches.step');
    execFileSync(resolve(exe), [resolve(part), '-e', file], {
        env: {...process.env, VEXO_SW_SPLINE_PREVIEW: '1'}
    });
    const step = readFileSync(file, 'ascii').replace(/\s+/g, '');
    for (const [type, count] of Object.entries({
        OPEN_SHELL: 1, ADVANCED_FACE: 4, B_SPLINE_SURFACE_WITH_KNOTS: 4,
        EDGE_CURVE: 12, VERTEX_POINT: 8, MANIFOLD_SOLID_BREP: 0
    })) assert.equal(step.split('=' + type + '(').length - 1, count, type);

    const uses = new Map();
    for (const [, id, sense] of step.matchAll(/=ORIENTED_EDGE\('',\*,\*,#(\d+),\.([TF])\.\)/g))
        uses.set(id, (uses.get(id) ?? '') + sense);
    assert.equal(uses.size, 12);
    const edges = [...uses.values()];
    assert.equal(edges.filter(s => s.length === 1).length, 8);
    assert.equal(edges.filter(s => s === 'TF' || s === 'FT').length, 4);
    console.log('Verified four spline faces with four shared and eight boundary edges');
}
finally {
    rmSync(dir, {recursive:true, force:true});
}

// The colors of `ctx.createRadialGradient()` fills against what desktop Qt 6.12 gives (read with getImageData on a 100 x 100 canvas,
// renderTarget Image): two circles with the same centre, an inner circle with a radius, three stops, a focus that is not the centre,
// and a stop with alpha (getImageData gives the color without the alpha applied). The API is compared with Qt in
// test/jqml/Canvas_008_radial_gradient.
// `node test/canvas-radial-gradient.mjs`
import { CanvasContext } from '../src/canvas.js';

let failures = 0;
function check(name, actual, expected, tolerance = 3) {
	const same = actual.length === expected.length && actual.every((v, i) => Math.abs(v - expected[i]) <= tolerance);
	if (!same) failures++;
	console.log(`${same ? '[+]' : '[-]'} ${name}${same ? '' : `: got ${JSON.stringify(actual.map((v) => Math.round(v)))}, expected ${JSON.stringify(expected)}`}`);
}

// The color [r, g, b, a] of the drawn commands at the centre of pixel (x, y): the last piece that covers it, interpolated over its
// triangles; the alpha as 0..255 and the color channels as they are (not multiplied by the alpha).
function pixel(commands, x, y) {
	const px = x + 0.5;
	const py = y + 0.5;
	let found = null;
	for (const c of commands) {
		if (c.k !== 'gpoly') continue;
		const m = c.m;
		const det = m[0] * m[3] - m[1] * m[2];
		const lx = (m[3] * (px - m[4]) - m[2] * (py - m[5])) / det;
		const ly = (-m[1] * (px - m[4]) + m[0] * (py - m[5])) / det;
		const n = c.points.length / 2;
		for (let i = 1; i + 1 < n; i++) {
			const [ax, ay, bx, by, cx, cy] = [c.points[0], c.points[1], c.points[2 * i], c.points[2 * i + 1], c.points[2 * i + 2], c.points[2 * i + 3]];
			const d = (by - cy) * (ax - cx) + (cx - bx) * (ay - cy);
			if (d === 0) continue;
			const u = ((by - cy) * (lx - cx) + (cx - bx) * (ly - cy)) / d;
			const v = ((cy - ay) * (lx - cx) + (ax - cx) * (ly - cy)) / d;
			const w = 1 - u - v;
			if (u < -1e-9 || v < -1e-9 || w < -1e-9) continue;
			const [ca, cb, cc] = [c.colors[0], c.colors[i], c.colors[i + 1]];
			found = ['R', 'G', 'B'].map((k) => u * ca[k] + v * cb[k] + w * cc[k]).concat(Math.round((u * ca.a + v * cb.a + w * cc.a) * 255));
		}
	}
	return found === null ? [0, 0, 0, 0] : found;
}

const stops = (g, list) => list.forEach(([p, color]) => g.addColorStop(p, color));
const fill = (make, list) => {
	const commands = [];
	const ctx = new CanvasContext(100, 100, commands);
	const g = make(ctx);
	stops(g, list);
	ctx.fillStyle = g;
	ctx.fillRect(0, 0, 100, 100);
	return commands;
};

{
	const commands = fill((ctx) => ctx.createRadialGradient(50, 50, 0, 50, 50, 40), [[0, '#ff0000'], [1, '#0000ff']]);
	check('same centre, at the centre', pixel(commands, 50, 50), [251, 0, 4, 255]);
	check('same centre, a quarter out', pixel(commands, 60, 50), [188, 0, 67, 255]);
	check('same centre, half way', pixel(commands, 70, 50), [124, 0, 131, 255]);
	check('same centre, three quarters', pixel(commands, 80, 50), [61, 0, 194, 255]);
	check('same centre, at the edge', pixel(commands, 89, 50), [3, 0, 252, 255]);
	check('same centre, outside: the last stop', pixel(commands, 95, 50), [0, 0, 255, 255]);
	check('same centre, above', pixel(commands, 50, 20), [67, 0, 188, 255]);
	check('same centre, in the corner', pixel(commands, 0, 0), [0, 0, 255, 255]);
}
{
	const commands = fill((ctx) => ctx.createRadialGradient(50, 50, 10, 50, 50, 30), [[0, '#000000'], [1, '#ffffff']]);
	check('inner radius, inside it: the first stop', pixel(commands, 50, 50), [0, 0, 0, 255]);
	check('inner radius, at it', pixel(commands, 60, 50), [6, 6, 6, 255]);
	check('inner radius, a quarter', pixel(commands, 65, 50), [70, 70, 70, 255]);
	check('inner radius, half way', pixel(commands, 70, 50), [134, 134, 134, 255]);
	check('inner radius, at the outer circle', pixel(commands, 79, 50), [249, 249, 249, 255]);
	check('inner radius, outside', pixel(commands, 90, 50), [255, 255, 255, 255]);
}
{
	const commands = fill((ctx) => ctx.createRadialGradient(50, 50, 0, 50, 50, 50), [[0, '#ff0000'], [0.5, '#00ff00'], [1, '#0000ff']]);
	check('three stops, at the centre', pixel(commands, 50, 50), [248, 7, 0, 255]);
	check('three stops, between the first two', pixel(commands, 62, 50), [127, 127, 0, 255]);
	check('three stops, at the middle one', pixel(commands, 75, 50), [0, 250, 5, 255]);
	check('three stops, between the last two', pixel(commands, 87, 50), [0, 127, 127, 255]);
	check('three stops, at the edge', pixel(commands, 99, 50), [0, 5, 250, 255]);
}
{
	const commands = fill((ctx) => ctx.createRadialGradient(40, 50, 0, 50, 50, 40), [[0, '#ffffff'], [1, '#000000']]);
	check('focus, at the focus', pixel(commands, 40, 50), [251, 251, 251, 255]);
	check('focus, behind it', pixel(commands, 30, 50), [174, 174, 174, 255]);
	check('focus, further behind', pixel(commands, 20, 50), [89, 89, 89, 255]);
	check('focus, past the centre', pixel(commands, 60, 50), [150, 150, 150, 255]);
	check('focus, near the far edge', pixel(commands, 80, 50), [48, 48, 48, 255]);
	check('focus, above the centre', pixel(commands, 50, 30), [126, 126, 126, 255]);
}
{
	const commands = fill((ctx) => ctx.createRadialGradient(50, 50, 0, 50, 50, 40), [[0, 'rgba(255,0,0,1)'], [1, 'rgba(255,0,0,0)']]);
	check('alpha, at the centre', pixel(commands, 50, 50), [255, 0, 0, 251]);
	check('alpha, a quarter out', pixel(commands, 60, 50), [255, 0, 0, 188]);
	check('alpha, half way', pixel(commands, 70, 50), [255, 0, 0, 124]);
	check('alpha, three quarters', pixel(commands, 80, 50), [255, 0, 0, 61]);
}

console.log(failures === 0 ? 'All good' : `${failures} failed`);
process.exit(failures === 0 ? 0 : 1);

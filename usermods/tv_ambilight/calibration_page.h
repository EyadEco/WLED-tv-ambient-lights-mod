// Calibration page served at /ambilight. Uses WLED's style.css; no external resources.
#ifndef WLED_TVAMB_CALIBRATION_PAGE_H
#define WLED_TVAMB_CALIBRATION_PAGE_H

static const char TVAMB_CALIBRATION_PAGE[] PROGMEM = R"TVAMB(<!DOCTYPE html>
<html lang="en"><head>
<meta charset="utf-8"><meta name="viewport" content="width=device-width,initial-scale=1">
<title>TV Ambilight calibration</title>
<link rel="stylesheet" href="style.css">
<style>
	body{text-align:center}
	#wrap{max-width:660px;margin:0 auto}
	canvas{width:100%;max-width:640px;touch-action:none;background:#111;border:1px solid #444;cursor:crosshair}
	#zones{display:inline-grid;gap:2px;margin:8px 0}
	#zones div{width:34px;height:22px;border:1px solid #333}
	.row{margin:6px 0}
	#msg{min-height:1.4em;color:#fa0}
	small{color:#aaa}
</style>
</head><body>
<div id="wrap">
<h2>TV Ambilight calibration</h2>
<div class="row"><a href="/">Back</a> &middot; <a href="/settings/um">Usermod settings</a></div>
<div class="row" id="stat">loading...</div>
<canvas id="cv" width="640" height="480"></canvas>
<div class="row"><small>Drag the four handles onto the corners of the TV picture. Labels are the configured corners
(TL, TR, BR, BL); grid rotation/mirroring from the settings page apply on top.</small></div>
<div class="row">
	<button type="button" id="save">Save corners</button>
	<button type="button" id="reset">Full image</button>
	<button type="button" id="restart">Restart camera</button>
</div>
<div id="msg"></div>
<h3>Zone colours</h3>
<div id="zones"></div>
<div class="row"><small id="diag"></small></div>
</div>
<script>
	const d = document, cv = d.getElementById('cv'), cx = cv.getContext('2d');
	const LBL = ['TL', 'TR', 'BR', 'BL'];
	let corners = [[0, 0], [1, 0], [1, 1], [0, 1]], grid = [4, 4], img = null, drag = -1, dirty = false;

	function msg(t) { d.getElementById('msg').textContent = t; }

	// projective map unit square -> quad (Heckbert), same as the firmware's ZoneGrid
	function homog(q) {
		const [x0, y0] = q[0], [x1, y1] = q[1], [x2, y2] = q[2], [x3, y3] = q[3];
		const dx1 = x1 - x2, dx2 = x3 - x2, dx3 = x0 - x1 + x2 - x3, dy1 = y1 - y2, dy2 = y3 - y2, dy3 = y0 - y1 + y2 - y3;
		let g = 0, h = 0;
		if (Math.abs(dx3) > 1e-12 || Math.abs(dy3) > 1e-12) {
			const det = dx1 * dy2 - dx2 * dy1;
			if (Math.abs(det) < 1e-12) return null;
			g = (dx3 * dy2 - dx2 * dy3) / det; h = (dx1 * dy3 - dx3 * dy1) / det;
		}
		return [x1 - x0 + g * x1, x3 - x0 + h * x3, x0, y1 - y0 + g * y1, y3 - y0 + h * y3, y0, g, h];
	}
	function mapPt(H, u, v) {
		const w = H[6] * u + H[7] * v + 1;
		return [(H[0] * u + H[1] * v + H[2]) / w * cv.width, (H[3] * u + H[4] * v + H[5]) / w * cv.height];
	}
	function line(H, u0, v0, u1, v1) {
		cx.beginPath();
		for (let i = 0; i <= 16; i++) {
			const t = i / 16, p = mapPt(H, u0 + (u1 - u0) * t, v0 + (v1 - v0) * t);
			i ? cx.lineTo(p[0], p[1]) : cx.moveTo(p[0], p[1]);
		}
		cx.stroke();
	}
	function draw() {
		cx.clearRect(0, 0, cv.width, cv.height);
		if (img) cx.drawImage(img, 0, 0, cv.width, cv.height);
		const H = homog(corners);
		if (H) {
			cx.strokeStyle = 'rgba(255,255,0,.6)'; cx.lineWidth = 1;
			for (let i = 1; i < grid[0]; i++) line(H, i / grid[0], 0, i / grid[0], 1);
			for (let j = 1; j < grid[1]; j++) line(H, 0, j / grid[1], 1, j / grid[1]);
			cx.strokeStyle = '#ff0'; cx.lineWidth = 2;
			line(H, 0, 0, 1, 0); line(H, 1, 0, 1, 1); line(H, 1, 1, 0, 1); line(H, 0, 1, 0, 0);
		}
		cx.font = '14px sans-serif';
		corners.forEach((c, i) => {
			const x = c[0] * cv.width, y = c[1] * cv.height;
			cx.fillStyle = drag === i ? '#f80' : '#0af';
			cx.beginPath(); cx.arc(x, y, 9, 0, 2 * Math.PI); cx.fill();
			// label on the side facing the image centre so it stays visible at the image edges
			cx.fillStyle = '#fff'; cx.fillText(LBL[i], x + (c[0] < 0.5 ? 12 : -32), y + (c[1] < 0.5 ? 22 : -12));
		});
	}
	function pos(e) {
		const r = cv.getBoundingClientRect();
		return [(e.clientX - r.left) / r.width, (e.clientY - r.top) / r.height];
	}
	cv.addEventListener('pointerdown', e => {
		const p = pos(e), r = cv.getBoundingClientRect();
		let best = -1, bd = 1e9;
		corners.forEach((c, i) => {
			const dd = Math.hypot((c[0] - p[0]) * r.width, (c[1] - p[1]) * r.height);
			if (dd < bd) { bd = dd; best = i; }
		});
		if (bd < 30) { drag = best; cv.setPointerCapture(e.pointerId); draw(); }
	});
	cv.addEventListener('pointermove', e => {
		if (drag < 0) return;
		const p = pos(e);
		corners[drag] = [Math.min(1.5, Math.max(-0.5, p[0])), Math.min(1.5, Math.max(-0.5, p[1]))];
		dirty = true; draw();
	});
	cv.addEventListener('pointerup', () => { drag = -1; draw(); });

	async function post(url, body) {
		const r = await fetch(url, { method: 'POST', body: body });
		if (r.status === 401) { msg('Settings are PIN protected: unlock them in WLED settings first.'); return false; }
		if (!r.ok) { msg('Error ' + r.status + ': ' + await r.text()); return false; }
		return true;
	}
	d.getElementById('save').onclick = async () => {
		const p = new URLSearchParams();
		['tl', 'tr', 'br', 'bl'].forEach((k, i) => {
			p.append(k + '-x', Math.round(corners[i][0] * 1000));
			p.append(k + '-y', Math.round(corners[i][1] * 1000));
		});
		if (await post('/ambilight-corners', p)) { dirty = false; msg('Corners saved.'); }
	};
	d.getElementById('reset').onclick = () => { corners = [[0, 0], [1, 0], [1, 1], [0, 1]]; dirty = true; draw(); msg('Not saved yet.'); };
	d.getElementById('restart').onclick = async () => { if (await post('/ambilight-restart', '')) msg('Camera restarting...'); };

	function zones(list, cols) {
		const z = d.getElementById('zones');
		z.style.gridTemplateColumns = 'repeat(' + cols + ',34px)';
		z.replaceChildren(...list.map(h => {
			const e = d.createElement('div');
			if (/^[0-9A-F]{6}$/.test(h)) e.style.background = '#' + h; // only accept plain hex colours
			e.title = h;
			return e;
		}));
	}
	async function status() {
		try {
			const s = await (await fetch('/ambilight-status', { cache: 'no-store' })).json();
			d.getElementById('stat').textContent = 'Camera: ' + s.state + (s.state === 'running' ? ' • ' + s.fps + ' fps • decode ' + s.dec + ' ms • image ' + s.w + 'x' + s.h : '');
			d.getElementById('diag').textContent = 'LEDs mapped: ' + s.leds + ' • free heap ' + s.heap + ' KB (min ' + s.minheap + ' KB)' + (s.psram >= 0 ? ' • free PSRAM ' + s.psram + ' KB' : '');
			grid = [s.cols, s.rows];
			if (!dirty && drag < 0 && Array.isArray(s.corners) && s.corners.length === 4) corners = s.corners.map(c => [c[0] / 1000, c[1] / 1000]);
			zones(Array.isArray(s.zones) ? s.zones : [], s.cols);
		} catch (e) { d.getElementById('stat').textContent = 'no connection'; }
		draw();
	}
	async function frame() {
		try {
			const r = await fetch('/ambilight-frame.jpg', { cache: 'no-store' });
			if (r.ok) { img = await createImageBitmap(await r.blob()); draw(); }
			else if (r.status === 401 || r.status === 403) msg('The camera picture needs local network access and the settings PIN (unlock WLED settings first).');
		} catch (e) { /* camera not delivering yet */ }
	}
	status(); frame();
	setInterval(status, 1000);
	setInterval(frame, 1000);
</script>
</body></html>)TVAMB";

#endif // WLED_TVAMB_CALIBRATION_PAGE_H

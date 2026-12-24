// SPDX-License-Identifier: GPL-3.0-or-later
// Launcher artwork. All positions in the landscape refer to its 796 x 448 grid.
const W = 796,
  H = 448,
  T = Math.PI * 2;
const stage = document.querySelector("#sheet"),
  ctx = stage.getContext("2d");
let g = ctx,
  seed = 318;
const errors = [],
  accent = "#81ffeb",
  muted = "#badcfb",
  ink = "#041833";
const white = "#f6faff",
  mint = "#81ffe3",
  red = "#ff385f",
  dark = "#040924";
function rnd() {
  return (seed = (Math.imul(seed, 1664525) + 1013904223) >>> 0) / 4294967296;
}
function box(x, y, w, h, c) {
  g.fillStyle = c;
  g.fillRect(x, y, w, h);
}
function grad(x, y, a, b, ...colors) {
  let v = g.createLinearGradient(x, y, a, b);
  colors.forEach((c, i) => v.addColorStop(i / (colors.length - 1), c));
  return v;
}
function fade(y, h, ...c) {
  return grad(0, y, 0, y + h, ...c);
}
function path(p, c, w = 0, closed = true) {
  g.beginPath();
  for (let i = 0; i < p.length; i += 2) g.lineTo(p[i], p[i + 1]);
  if (closed) g.closePath();
  if (w) {
    g.strokeStyle = c;
    g.lineWidth = w;
    g.stroke();
  } else {
    g.fillStyle = c;
    g.fill();
  }
}
function line(x, y, x2, y2, c, w = 1) {
  path([x, y, x2, y2], c, w, false);
}
function disk(x, y, r, c) {
  g.beginPath();
  g.arc(x, y, r, 0, T);
  g.fillStyle = c;
  g.fill();
}
function halo(x, y, r, c) {
  let v = g.createRadialGradient(x, y, 0, x, y, r);
  v.addColorStop(0, c);
  v.addColorStop(1, c.slice(0, 7) + "00");
  disk(x, y, r, v);
}
function flare(x, y, s, c) {
  halo(x, y, s * 2, c + "60");
  box(x - s, y, 2 * s + 1, 1, c);
  box(x, y - s, 1, s * 2 + 1, c);
  box(x - 1, y - 1, 3, 3, c);
  box(x, y, 1, 1, white);
}
function stars(n, h) {
  for (let i = 0; i < n; i++) {
    let x = ~~(rnd() * W),
      y = ~~(rnd() * h),
      c = [white, "#c4cbff", "#98d6ff", "#ffc3fb"][i % 4];
    if (rnd() < 0.02) flare(x, y, 2 + ~~(rnd() * 3), c);
    else {
      g.globalAlpha = rnd() * 0.8 + 0.18;
      box(x, y, 1, 1, c);
      g.globalAlpha = 1;
    }
  }
}
function meteor(x, y, len) {
  let e = x + len,
    d = y - len * 0.33;
  line(x, y, e, d, grad(x, y, e, d, white, "#88ccff00"), 1);
  halo(x, y, 5, "#77bfff");
  box(x, y, 2, 1, white);
}
let ns = Array.from({ length: 65536 }, (_, i) => {
  let n = Math.sin(i * 452.72) * 43758.5453;
  return n - Math.floor(n);
});
function noise(x, y) {
  let a = Math.floor(x),
    b = Math.floor(y),
    u = x - a,
    v = y - b,
    i = a + 256 * b;
  u = u * u * (3 - 2 * u);
  v = v * v * (3 - 2 * v);
  return (
    (ns[i & 65535] * (1 - u) + ns[(i + 1) & 65535] * u) * (1 - v) +
    (ns[(i + 256) & 65535] * (1 - u) + ns[(i + 257) & 65535] * u) * v
  );
}
function fbm(x, y, N = 6) {
  let n = 0,
    q = 0.52;
  for (let j = 0; j < N; j++) {
    n += q * noise(x, y);
    x *= 2.06;
    y *= 2.06;
    q *= 0.52;
  }
  return n;
}
const bayer = [0, 8, 2, 10, 12, 4, 14, 6, 3, 11, 1, 9, 15, 7, 13, 5];
function palette(ramp) {
  let a = ramp.map((t) => parseInt(t, 16));
  return (f, x, y) => {
    let index = Math.floor(f * (a.length - 1) + bayer[(y & 3) * 4 + (x & 3)] / 16);
    return a[Math.max(0, Math.min(index, a.length - 1))];
  };
}
function put(d, i, p) {
  d[i] = p >> 16;
  d[i + 1] = (p >> 8) & 255;
  d[i + 2] = p & 255;
  d[i + 3] = 255;
}
function cloudBand() {
  let im = g.getImageData(0, 0, W, H),
    d = im.data;
  for (let y = 0; y < 310; y++)
    for (let x = 0; x < W; x++) {
      let n = fbm(x / 100 + 20, y / 59),
        a = (y - 262 + 0.28 * x + 60 * n - 40 * Math.sin(x / 106)) / 95,
        b = Math.max(0, 1 - Math.abs(a));
      if (b > 0) {
        let i = 4 * (y * W + x),
          s = b * b * Math.max(0, n - 0.32) * 1.28 * (0.11 + (0.89 * x) / W);
        d[i] += s * 75;
        d[i + 1] += s * 104;
        d[i + 2] += s * 225;
      }
    }
  g.putImageData(im, 0, 0);
}
const oceans = [
  "020923",
  "062245",
  "0d3465",
  "134889",
  "2262a5",
  "218eba",
  "36bdd4",
  "6de0e8",
  "a4efff",
  "e5ffff",
  "ffffff",
];
const verdant = [
  "030e25",
  "00203e",
  "003f56",
  "006a79",
  "128f82",
  "1bba98",
  "63deb4",
  "a5f4e6",
  "e4ffff",
  "ffffff",
];
const luna = ["0d0e32", "221959", "3c3276", "6654a6", "7292cb", "9ac7ec", "d5e5ff", "ffffff"];
function globe(cx, cy, r, ramp, angle, phase = 0, kind = 0) {
  let im = g.getImageData(0, 0, W, H),
    d = im.data,
    pick = palette(ramp);
  for (let y = Math.max(cy - r, 0); y <= Math.min(H - 1, cy + r); y++)
    for (let x = Math.max(cx - r, 0); x <= Math.min(cx + r, W - 1); x++) {
      let u = (x - cx) / r,
        v = (y - cy) / r,
        z2 = 1 - u * u - v * v;
      if (z2 < 0) continue;
      let z = Math.sqrt(z2),
        a = 4 * Math.atan2(u, z) + 8.6,
        b = Math.asin(v) * 6 - a * 0.31 + 6;
      let n = fbm(a, b),
        m = fbm(a * 0.85 + 44, b * 2.9 + n * 4),
        c = fbm(a * 2 + 2 * m, b * 5 + 3 * n, 4);
      let l = u * Math.cos(angle) + v * Math.sin(angle) + phase * z,
        lux = Math.max(0, l),
        edge = Math.pow(1 - z, 3.5);
      let f =
        0.035 +
        n * 0.078 +
        lux * (0.26 + n * 0.4 + 0.4 * m) +
        Math.max(0, c + m * 0.4 - 0.75) * 1.7 * lux +
        edge * (0.17 + lux * 0.88);
      if (kind === 1)
        f =
          0.022 +
          0.045 * n +
          0.095 * m +
          0.04 * u +
          0.022 * v +
          Math.pow(1 - z, 9) * (0.22 + 1.1 * lux) +
          Math.pow(lux, 9) * 0.22;
      if (kind === 2)
        f =
          0.075 +
          0.8 * lux * (0.8 + 0.36 * n) +
          0.12 * Math.sin((b + 2 * m) * 1.72) +
          0.12 * c +
          0.22 * edge;
      put(d, (y * W + x) * 4, pick(f, x, y));
    }
  g.putImageData(im, 0, 0);
}
function floor(hz, vanish, top, base, wire, shine) {
  box(0, hz, W, H - hz, fade(hz, H - hz, top, base, base));
  for (let i = -17; i <= 17; i++) line(vanish, hz, vanish + i * 123, H, wire, 0.86);
  for (let j = 0; j < 13; j++) {
    let y = hz + Math.floor((H - hz) * Math.pow(0.702, j));
    box(0, y, W, 1, wire);
  }
  box(0, hz, W, 2, shine);
  box(0, hz + 2, W, 18, fade(hz, 18, shine + "64", shine + "00"));
}
function rings(cx, cy, r, front) {
  g.save();
  g.translate(cx, cy);
  g.rotate(-0.315);
  for (let i = 0; i < 76; i++) {
    let h = r * 1.18 + i * 0.91,
      s = ~~(rnd() * 4);
    if (i === 9 || i === 10 || (i > 52 && i < 58) || (i > 64 && i < 74)) continue;
    g.globalAlpha = (i < 14 ? 0.18 : 0.36) + rnd() * 0.36;
    g.strokeStyle = ["#50a2f4", "#8fe8ff", "#a89bfb", "#d4efff"][s];
    g.lineWidth = i === 63 ? 2 : 1;
    g.beginPath();
    g.ellipse(0, 0, h, h * 0.175, 0, front ? 0 : Math.PI, front ? Math.PI : T);
    g.stroke();
  }
  g.restore();
}
function hills(y, scale, c, edge) {
  let last = 0;
  for (let x = 0; x < W; x++) {
    let j = ~~(y - scale * (fbm(x / 77, y) - 0.24));
    box(x, j, 1, H - j, c);
    if (j > last) box(x, j, 1, 2, edge);
    last = j;
  }
}
function skyline(base, range, c, high, lit) {
  for (let x = -8; x < W;) {
    let w = 5 + ~~(rnd() * 16),
      y = base - ~~(rnd() * range) - 9;
    box(x, y, w, base - y, c);
    box(x + 2, y - 3, w - 5, 5, c);
    box(x, y, 1, base - y, high);
    if (rnd() > 0.68) {
      box(x + 4, y - 12, 1, 10, c);
      box(x + 4, y - 13, 1, 1, "#ff95c5");
    }
    for (let k = x + 2; k < x + w - 1; k += 3)
      for (let a = y + 3; a < base; a += 5) if (rnd() > 0.72) box(k, a, 1, 2, lit);
    x += w - 1;
  }
}
function tower(x, y, w, b, col, lit) {
  let side = "#080e32";
  for (let [a, t, h] of [
    [-1, -29, 2],
    [-0.14 * w, -4, 0.28 * w],
    [-0.25 * w, 7, 0.5 * w],
    [-0.36 * w, 24, 0.72 * w],
    [-0.5 * w, 37, w],
  ]) {
    let xx = Math.round(x + a),
      yy = y + t,
      d = Math.round(h);
    box(xx, yy, d, b - yy, side);
    box(xx, yy, Math.max(1, ~~(d * 0.27)), b - yy, col);
    box(xx, yy, 1, b - yy, lit);
    box(xx, yy, d, 1, col);
  }
  box(x - 1, y - 31, 2, 2, "#ff4686");
  halo(x, y - 30, 5, "#ff3172ba");
  for (let j = y + 40; j < b; j += 6) {
    box(x - ~~(w * 0.35), j, ~~(w * 0.6), 2, col);
    if (rnd() > 0.55) box(x - ~~(w * 0.15), j, ~~(w * 0.37), 1, lit);
  }
  for (let j of [y + 17, y + 33]) {
    box(x - ~~(w * 0.48), j, w, 3, col);
    box(x - ~~(w * 0.48), j, w, 1, lit);
  }
}
function background() {
  box(0, 0, W, H, fade(0, 290, "#040c2c", "#111954", "#3165a3", "#a3e8fa"));
  cloudBand();
  stars(700, 228);
  halo(566, 157, 224, "#21cae4");
  rings(562, 147, 110, false);
  globe(562, 147, 110, oceans, -2.26, 0.28);
  rings(562, 147, 110, true);
  globe(702, 75, 29, verdant, -2.4, 0.14);
  globe(438, 47, 13, luna, -2, 0.45);
  flare(505, 53, 9, white);
  meteor(375, 149, 136);
  hills(321, 140, "#385293", "#8be5fc");
  hills(336, 105, "#203576", "#56b2f3");
  for (let i = 0; i < 55; i++) {
    let x = ~~(rnd() * W),
      y = ~~(rnd() * 73) + 231;
    box(x, y, ~~(rnd() * 95), 1, "#acf4ff80");
  }
  skyline(339, 42, "#1e3572", "#87ccfa", "#83e8ff");
  tower(662, 243, 17, 353, "#1f5191", "#9bffff");
  tower(706, 175, 29, 354, "#164982", "#95ffff");
  tower(738, 246, 26, 355, "#234f8f", "#8efcff");
  tower(415, 254, 12, 347, "#214892", "#76eaff");
  tower(447, 222, 18, 343, "#254b8c", "#7deeff");
  skyline(353, 33, "#0d1d52", "#254a81", "#86ffff");
  hills(363, 44, "#071339", "#4079aa");
  floor(352, 552, "#0b2454", "#030a23", "#2657af", "#7eeefe");
}
function text(t, x, y, size, font, col = white, max = W, align = "left", ls = 0) {
  g.font = size + "px " + font;
  g.letterSpacing = ls + "px";
  g.textAlign = align;
  g.textBaseline = "alphabetic";
  let m = g.measureText(t),
    n = g.measureText("H"),
    width = m.width;
  if (width > max + 0.6 || x - m.actualBoundingBoxLeft < 0 || x + m.actualBoundingBoxRight > W)
    errors.push([t, x, y, Math.round(width), max]);
  g.fillStyle = col;
  g.fillText(t, x, Math.round(y + n.actualBoundingBoxAscent / 2));
  g.letterSpacing = "0px";
  return width;
}
function jewel(x, y, s, c) {
  for (let [a, k] of [
    [s + 1, ink],
    [s, c],
    [s - 1, ink],
    [s - 2, c],
  ])
    if (a > 0) path([x - a, y, x, y - a, x + a, y, x, y + a], k);
}
function lamp(x, y, active) {
  box(x - 1, y - 5, 16, 10, "#010323");
  box(x, y - 4, 14, 8, fade(y - 4, 8, "#ffffff", "#bec9e8", "#5b72a7"));
  box(x + 2, y - 2, 10, 4, active ? "#f70c46" : "#030737");
  if (active) {
    box(x + 3, y - 2, 4, 1, "#ffe1fa");
    box(x + 3, y - 1, 1, 2, "#ff91ab");
    box(x + 2, y + 1, 10, 1, "#bb0339");
  }
}
function boxpanel(x, y, w, h, cut, fill, edge, sz = 1) {
  let r = x + w,
    b = y + h,
    p = [
      x + cut,
      y,
      r - cut,
      y,
      r,
      y + cut,
      r,
      b - cut,
      r - cut,
      b,
      x + cut,
      b,
      x,
      b - cut,
      x,
      y + cut,
    ];
  path(p, fill);
  if (edge) path(p, edge, sz);
}
function icon(x, y, id, c) {
  let entries = [
    "00100000000/00100000100/11111001110/00100000100/00100000000/00000010000/00001111100/00000010000/00000010000",
    "11111111111/10000000001/10000000001/10000000001/10000000001/10000000001/11111111111/00000100000/00011111000",
    "00001000100/00011000010/00101010010/11101001001/10101001001/11101001001/00101010010/00011000010/00001000100",
    "01110001110/11111111111/10000000001/10100000101/11110010001/10100000001/10001110001/11110001111",
    "000111000/010111010/111111111/011000110/111000111/011000110/111111111/010111010/000111000",
  ];
  entries.push(
    "00111111100/01111111110/01000000010/01000000010/01000000010/01111111110/01010101010/01111111110",
    "11111000000/10001111111/10000000001/10000000001/10000000001/10000000001/10000000001/11111111111",
    "00000100000/00100100100/01000100010/10000100001/10000100001/10000000001/01000000010/00100000100/00011111000",
  );
  entries[id].split("/").forEach((r, j) =>
    [...r].forEach((v, i) => {
      if (v === "1") box(x + i, y + j - 4, 1, 1, c);
    }),
  );
}
function cart(x, y) {
  boxpanel(x, y, 45, 35, 4, "#010414", "#7481aa");
  box(x + 3, y + 3, 39, 28, "#222e54");
  box(x + 6, y + 4, 33, 21, fade(y + 4, 20, "#606bd6", "#0c2146"));
  disk(x + 29, y + 13, 7, "#5aceff");
  disk(x + 32, y + 15, 7, "#14356a");
  text("II", x + 9, y + 15, 16, "cin", white);
  box(x + 6, y + 26, 33, 2, red);
  for (let i = 0; i < 6; i++) box(x + 9 + i * 5, y + 32, 3, 2, "#b2d7ef");
}
function mark(x, y) {
  const a = 47,
    t = "PSIIModern",
    f = "deco",
    k = 1;
  let gradient = g.createLinearGradient(0, y - a * 0.43, 0, y + a * 0.48);
  [
    [0, white],
    [0.27, white],
    [0.53, "#b1ddff"],
    [0.542, "#6397d9"],
    [0.82, accent],
    [1, white],
  ].forEach(([p, c]) => gradient.addColorStop(p, c));
  text(t, x + 1, y + 3, a, f, "#081947", 398, "left", k);
  let w = text(t, x, y, a, f, gradient, 398, "left", k);
  const s = "P H A N T A S Y   S T A R   I I";
  let Y = y + 40;
  text(s, x + 2, Y, 11, "mono", muted, 260, "left", 1.3);
  let left = x + 242;
  line(left, Y, x + w - 5, Y, accent, 1);
  jewel(x + w - 5, Y, 4, accent);
  flare(x + 49, y - 19, 7, white);
}
function saturn(x, y) {
  g.save();
  g.beginPath();
  g.rect(x - 72, y - 58, 144, 116);
  g.clip();
  g.globalAlpha = 0.8;
  halo(x, y + 35, 75, "#1279bf");
  rings(x, y, 31, false);
  disk(x, y, 31, fade(y - 31, 61, "#8edfff", "#215398", "#041c4b"));
  rings(x, y, 31, true);
  g.restore();
}

function sheetBitmap() {
  // Windows BITMAPV4HEADER, 32-bit BGRA, bottom row first.
  const width = stage.width,
    height = stage.height,
    data = ctx.getImageData(0, 0, width, height).data;
  const buffer = new ArrayBuffer(122 + data.length),
    view = new DataView(buffer);
  view.setUint16(0, 0x4d42, true);
  const header = [
    buffer.byteLength,
    0,
    122,
    108,
    width,
    height,
    0x200001,
    3,
    data.length,
    0,
    0,
    0,
    0,
    0xff0000,
    0xff00,
    0xff,
    0xff000000,
    0x73524742,
  ];
  header.forEach((v, i) => view.setUint32(2 + 4 * i, v, true));
  for (let y = 0; y < height; y++)
    for (let x = 0; x < width; x++) {
      const a = (y * width + x) * 4,
        z = 122 + ((height - y - 1) * width + x) * 4;
      view.setUint8(z, data[a + 2]);
      view.setUint8(z + 1, data[a + 1]);
      view.setUint8(z + 2, data[a]);
      view.setUint8(z + 3, data[a + 3]);
    }
  return new Blob([buffer], { type: "image/bmp" });
}

function download(blob, name) {
  const link = document.createElement("a");
  link.href = URL.createObjectURL(blob);
  link.download = name;
  link.click();
  setTimeout(() => URL.revokeObjectURL(link.href), 2000);
}

async function render() {
  for (const name of ["jersey", "deco", "mono", "cin"]) {
    if (!(await document.fonts.load("40px " + name)).length) throw Error("Missing font " + name);
  }
  g.save();
  g.beginPath();
  g.rect(0, 0, W, H);
  g.clip();
  background();
  g.restore();
  g.save();
  g.translate(0, 448);
  g.scale(2, 2);
  mark(5, 34);
  g.restore();
  g.save();
  g.translate(0, 616);
  g.scale(2, 2);
  saturn(72, 58);
  cart(150, 5);
  lamp(210, 12, true);
  lamp(210, 28, false);
  [0, 1, 4, 5, 7].forEach((n, i) => icon(234 + 20 * i, 20, n, muted));
  g.restore();
  const widths = [];
  g.font = "40px jersey";
  g.fillStyle = "#fff";
  g.textAlign = "left";
  g.textBaseline = "alphabetic";
  for (let i = 0; i < 192; i++) {
    const c = String.fromCharCode(i < 96 ? 32 + i : 160 + i - 96);
    widths.push(Math.round(g.measureText(c).width));
    const x = i < 90 ? 296 + (i % 15) * 33 : ((i - 90) % 24) * 33;
    const y = i < 90 ? 704 + Math.floor(i / 15) * 44 : 968 + Math.floor((i - 90) / 24) * 44;
    g.fillText(c, x + 1, y + 31);
  }
  document.querySelector("#widths").textContent = widths.join(", ");
  const banner = document.querySelector("#banner");
  g = banner.getContext("2d");
  g.imageSmoothingEnabled = false;
  g.drawImage(stage, 0, 0, W, 274, 0, 0, 1592, 548);
  const shade = g.createLinearGradient(0, 0, 860, 0);
  shade.addColorStop(0, "#020a2bd9");
  shade.addColorStop(0.7, "#030b32a8");
  shade.addColorStop(1, "#030b3200");
  box(0, 0, 860, 548, shade);
  g.drawImage(stage, 0, 448, 758, 161, 56, 185, 758, 161);
  const icons = androidIcon.files();
  for (const [folder, name, picture] of icons) {
    picture.title = folder + "/" + name;
    document.querySelector("#icons").append(picture);
  }
  for (const [id, action] of [
    ["icon", () => icons.forEach(([, name, c]) => c.toBlob((b) => download(b, name)))],
    ["bmp", () => download(sheetBitmap(), "r4.bmp")],
    ["png", () => banner.toBlob((b) => download(b, "PSIIModern.png"))],
  ]) {
    const button = document.getElementById(id);
    button.disabled = false;
    button.onclick = action;
  }
  document.querySelector("#status").textContent = "Ready";
}
render().catch((e) => {
  document.querySelector("#status").textContent = e.message;
  console.error(e);
});

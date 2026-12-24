// SPDX-License-Identifier: GPL-3.0-or-later
// The Android icon: the number of the game over the planet of the launcher.
// Android cuts its own shape out of a square of 108 units. Only the middle 72
// are always visible. The planet and the number are separate layers, so the
// system can move them against each other.
const androidIcon = {
  planet(g) {
    g.imageSmoothingEnabled = false;
    g.drawImage(stage, 386, 0, 362, 329, 0, 9.845, 108, 98.155);
    g.drawImage(stage, 386, 0, 362, 1, 0, 0, 108, 9.9);
    const shade = g.createLinearGradient(0, 40, 0, 96);
    shade.addColorStop(0, "#040c2c00");
    shade.addColorStop(1, "#040c2cf0");
    g.fillStyle = shade;
    g.fillRect(0, 0, 108, 108);
  },
  number(g) {
    const size = 41;
    g.font = size + "px deco";
    g.textAlign = "center";
    g.textBaseline = "alphabetic";
    const tall = g.measureText("I").actualBoundingBoxAscent,
      base = 63 + tall / 2;
    g.fillStyle = "#04102e";
    g.fillText("II", 54 + size * 0.035, base + size * 0.06);
    const metal = g.createLinearGradient(0, base - tall, 0, base);
    for (const [at, color] of [
      [0, "#ffffff"],
      [0.3, "#f6faff"],
      [0.53, "#b1ddff"],
      [0.545, "#6397d9"],
      [0.84, "#81ffeb"],
      [1, "#ffffff"],
    ])
      metal.addColorStop(at, color);
    g.lineWidth = size * 0.05;
    g.strokeStyle = "#04102e";
    g.lineJoin = "round";
    g.strokeText("II", 54, base);
    g.fillStyle = metal;
    g.fillText("II", 54, base);
  },
  // One picture of the given size, cut to a rounded square when `round` is set.
  // Phones before Android 8 use that one as it is.
  draw(size, layers, round) {
    const canvas = document.createElement("canvas"),
      g = canvas.getContext("2d");
    canvas.width = canvas.height = size;
    if (round) {
      g.beginPath();
      g.roundRect(size / 24, size / 24, (size * 11) / 12, (size * 11) / 12, size / 5);
      g.clip();
      g.scale(size / 72, size / 72);
      g.translate(-18, -18);
    } else g.scale(size / 108, size / 108);
    for (const layer of layers) this[layer](g);
    return canvas;
  },
  // Where each one belongs under android/src/main/res.
  files() {
    return [
      ["drawable-nodpi", "icon_planet.png", this.draw(432, ["planet"])],
      ["drawable-nodpi", "icon_number.png", this.draw(432, ["number"])],
      ["mipmap-xxxhdpi", "icon.png", this.draw(192, ["planet", "number"], true)],
    ];
  },
};

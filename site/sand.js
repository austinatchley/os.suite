// The sand plate of os.particle-bus (particle-bus/plugin/Source/view/SandPlate.h): the same movement and the same
// numbers, on a plate of any size, drawn with WebGL. Lengths are in the plugin's pixels, two for each of its points.
{
const FRAME = 1000 / 30;
const CLEAR = 124, RAISED = -14;        // the knob's foot, and the middle of the pattern above the knob's
const GRAINS_PER_AREA = 7500 / (700 * 660 - Math.PI * CLEAR * CLEAR);
const WAVE = Math.PI / 350;             // per pixel
const STILL = 0.012;                    // the least drive that moves a grain
const FROM = 1.25 * Math.PI, TURN = 1.5 * Math.PI;  // the knob's first angle and its whole way
const COLOURS = [[240, 178, 90], [111, 227, 198], [206, 217, 225], [223, 231, 234], [185, 196, 201]];  // low, mid, high, flying, resting

const vertexPlate = `attribute vec2 p; varying vec2 at; uniform vec2 size;
  void main() { at = (p * .5 + .5) * size; at.y = size.y - at.y; gl_Position = vec4(p, 0., 1.); }`;
const light = `
  uniform vec2 middle; uniform float titles;
  float shade(vec2 d, vec2 r) { d /= r; float q = dot(d, d); return 1. - titles * .9 * exp(-1.5 * q * q); }
  float light(vec2 at) { return shade(at - middle + vec2(0., 272.), vec2(116., 34.)) * shade(at - middle - vec2(0., 256.), vec2(132., 44.)); }`;
const fragmentPlate = `precision highp float; varying vec2 at; uniform sampler2D metal; uniform vec2 size;
  uniform vec4 wave; uniform float shine; ${light}
  void main() {
    vec2 d = (at - middle) * ${WAVE.toFixed(8)};
    float swing = cos(d.x * wave.x) * cos(d.y * wave.y) + wave.z * cos(d.x * wave.y) * cos(d.y * wave.x);
    vec3 below = texture2D(metal, at / size).rgb + min(.18, shine * swing * swing);
    gl_FragColor = vec4(below * light(at), 1.);
  }`;
const vertexGrain = `attribute vec4 grain; attribute vec3 colour; uniform vec2 size; uniform float scale, shadow;
  varying vec4 ink; ${light}
  void main() {
    vec2 at = grain.xy + shadow * (vec2(1.) + vec2(.5, .35) * grain.z) - (1. - shadow) * vec2(0., grain.z);
    gl_Position = vec4(at.x / size.x * 2. - 1., 1. - at.y / size.y * 2., 0., 1.);
    gl_PointSize = max(1.2, grain.w * scale);
    ink = shadow > .5 ? vec4(0., 0., 0., .6) : vec4(colour * light(at), .9);
  }`;
const fragmentGrain = `precision mediump float; varying vec4 ink; void main() { gl_FragColor = ink; }`;

function program(gl, vertex, fragment) {
  const made = gl.createProgram();
  for (const [type, source] of [[gl.VERTEX_SHADER, vertex], [gl.FRAGMENT_SHADER, fragment]]) {
    const shader = gl.createShader(type);
    gl.shaderSource(shader, source);
    gl.compileShader(shader);
    gl.attachShader(made, shader);
  }
  gl.linkProgram(made);
  const places = {};
  return {made, at: name => places[name] ??= gl.getUniformLocation(made, name)};
}

// Brushed metal, darker away from the light
function metalPicture(width, height) {
  const c = document.createElement("canvas");
  c.width = Math.min(2048, width); c.height = Math.min(1024, height);
  const g = c.getContext("2d");
  const sheen = g.createLinearGradient(0, 0, c.width, c.height);
  sheen.addColorStop(0, "#2d343a"); sheen.addColorStop(.5, "#171b1f"); sheen.addColorStop(1, "#262c31");
  g.fillStyle = sheen;
  g.fillRect(0, 0, c.width, c.height);
  for (let i = 0; i < c.width * c.height / 308; i++) {
    g.fillStyle = Math.random() < .5 ? "rgba(255,255,255,.027)" : "rgba(0,0,0,.11)";
    g.fillRect(Math.random() * (c.width + 200) - 200, Math.floor(Math.random() * c.height), 100 + 400 * Math.random(), 1);
  }
  return c;
}

const knobPicture = new Image();
knobPicture.src = "img/knob.webp";

// `holder` contains a canvas for the sand and one for the knob. `middle` gives the knob's place as shares of the
// holder's size, `reach` the radius of the knob's scale in CSS pixels, both from CSS.
class SandPlate {
  constructor(holder, {titles = false} = {}) {
    [this.canvas, this.face] = holder.querySelectorAll("canvas");
    this.holder = holder;
    this.titles = titles;
    this.amount = this.shownAmount = 1;    // 0 to 2
    this.average = [0, 0, 0]; this.hits = [0, 0, 0]; this.hum = [0, 0, 0];
    this.turning = 0;
    this.flying = false;
    this.grains = [];
    const gl = this.gl = this.canvas.getContext("webgl", {alpha: false, antialias: false});
    if (gl) this.setUp();
    new ResizeObserver(() => this.resize()).observe(holder);
    if (!knobPicture.complete) knobPicture.addEventListener("load", () => this.drawKnob());
    this.canvas.addEventListener("webglcontextlost", event => { event.preventDefault(); this.gl = null; });
    this.canvas.addEventListener("webglcontextrestored", () => { this.gl = gl; this.setUp(); this.width = 0; this.resize(); });
  }

  setUp() {
    const gl = this.gl;
    this.plate = program(gl, vertexPlate, fragmentPlate);
    this.sand = program(gl, vertexGrain, fragmentGrain);
    this.corners = gl.createBuffer();
    gl.bindBuffer(gl.ARRAY_BUFFER, this.corners);
    gl.bufferData(gl.ARRAY_BUFFER, new Float32Array([-1, -1, 3, -1, -1, 3]), gl.STATIC_DRAW);
    this.points = gl.createBuffer();
    gl.bindTexture(gl.TEXTURE_2D, gl.createTexture());
    for (const [name, value] of [[gl.TEXTURE_WRAP_S, gl.CLAMP_TO_EDGE], [gl.TEXTURE_WRAP_T, gl.CLAMP_TO_EDGE], [gl.TEXTURE_MIN_FILTER, gl.LINEAR]])
      gl.texParameteri(gl.TEXTURE_2D, name, value);
    gl.blendFunc(gl.SRC_ALPHA, gl.ONE_MINUS_SRC_ALPHA);
  }

  resize() {
    const w = this.holder.clientWidth, h = this.holder.clientHeight;
    if (!w || !h) return;
    const style = getComputedStyle(this.holder), css = name => parseFloat(style.getPropertyValue(name));
    this.density = Math.min(2, devicePixelRatio || 1);
    for (const c of [this.canvas, this.face]) { c.width = w * this.density; c.height = h * this.density; }
    this.scale = this.density * (css("--reach") || 150) / 192;  // screen pixels for each of the plugin's
    const width = Math.round(this.canvas.width / this.scale), height = Math.round(this.canvas.height / this.scale);
    this.knobX = css("--x") * width; this.knobY = css("--y") * height;
    this.middleX = this.knobX; this.middleY = this.knobY + RAISED;
    if (width !== this.width || height !== this.height) {
      this.width = width; this.height = height;
      const count = Math.min(42000, Math.max(0, Math.round(GRAINS_PER_AREA * (width * height - Math.PI * CLEAR * CLEAR))));
      this.grains = Array.from({length: count}, () => {
        const size = Math.random();
        return this.place({x: 0, y: 0, height: 0, rising: 0, size: size < .35 ? 1 : size < .92 ? 2 : 3, colour: 3});
      });
      this.data = new Float32Array(count * 7);
      if (this.gl) this.gl.texImage2D(this.gl.TEXTURE_2D, 0, this.gl.RGB, this.gl.RGB, this.gl.UNSIGNED_BYTE, metalPicture(width, height));
      this.settle();
    }
    this.render(0);
    this.drawKnob();
  }

  // The sand already in its lines, without showing how it got there
  settle() {
    this.shownAmount = this.amount;
    this.turning = 1;
    for (let i = 0; i < 50; i++) this.move(1);
    for (const p of this.grains) p.height = p.rising = 0;
    this.turning = 0;
  }

  place(p) {
    do {
      p.x = Math.random() * (this.width - 1);
      p.y = Math.random() * (this.height - 1);
    } while (Math.hypot(p.x - this.middleX, p.y - this.middleY) < CLEAR);
    return p;
  }

  // One frame, 30 of them a second. `bands`: level (0 to 1) and reduction (dB) of the lows, mids and highs, or null.
  advance(bands) {
    let music = 0;
    for (let i = 0; i < 3; i++) {
      const level = bands ? bands[2 * i] : 0, strength = 1 + .12 * Math.min(8, bands ? bands[2 * i + 1] : 0);
      const jump = Math.max(0, level - this.average[i]);
      this.average[i] += .2 * (level - this.average[i]);
      this.hits[i] = Math.max(.84 * this.hits[i], 2.2 * jump * strength);
      if (this.hits[i] < .01) this.hits[i] = 0;
      this.hum[i] = .16 * level * strength;
      music += this.hits[i] + this.hum[i];
    }
    this.turning = .86 * this.turning + .35 * Math.min(1, 11 * Math.abs(this.amount - this.shownAmount));
    this.shownAmount += .3 * (this.amount - this.shownAmount);
    const drive = Math.min(2.2, music * Math.sqrt(.5 * this.shownAmount) + 1.5 * this.turning);
    if (drive < STILL && !this.flying) return false;
    this.move(drive < STILL ? 0 : drive);
    this.render(drive);
    return true;
  }

  shape() {
    const amount = Math.min(1, Math.max(0, .5 * this.shownAmount)), [low, mid] = this.hits;
    return [.55 + 3.1 * amount + .07 * low * amount,
            1.5 + (5.2 + 1.3 * amount) * amount + (.12 * low + .05 * mid) * amount,
            .58 + .38 * Math.cos(amount * (9 + 7 * amount))];
  }

  move(drive) {
    const {width, height, middleX, middleY, hits, turning} = this;
    const amount = Math.min(1, Math.max(0, .5 * this.shownAmount));
    const [slow, fast, mix] = this.shape();
    const axis = (length, middle, rate) => {
      const wave = new Float32Array(length + 1), slope = new Float32Array(length + 1);
      for (let i = 0; i <= length; i++) {
        const phase = rate * WAVE * (i - middle);
        wave[i] = Math.cos(phase); slope[i] = -rate * WAVE * Math.sin(phase);
      }
      return [wave, slope];
    };
    const [xs, xsSlope] = axis(width, middleX, slow), [xf, xfSlope] = axis(width, middleX, fast);
    const [ys, ysSlope] = axis(height, middleY, slow), [yf, yfSlope] = axis(height, middleY, fast);
    const strongest = hits.indexOf(Math.max(...hits)), colour = hits[strongest] > .12 ? strongest : 3;
    const pull = .085 * Math.min(1, 3.2 * amount) * Math.min(1.3, drive + .1);
    this.flying = false;
    for (const p of this.grains) {
      if (drive > 0) {
        const x = p.x | 0, y = p.y | 0;
        const swing = xs[x] * yf[y] + mix * xf[x] * ys[y];
        const slopeX = xsSlope[x] * yf[y] + mix * xfSlope[x] * ys[y];
        const slopeY = xs[x] * yfSlope[y] + mix * xf[x] * ysSlope[y];
        // Towards the nearest line that stands still...
        const step = -swing * pull / (slopeX * slopeX + slopeY * slopeY + .00006);
        let dx = step * slopeX, dy = step * slopeY;
        const length = Math.sqrt(dx * dx + dy * dy);
        if (length > 5.5) { dx *= 5.5 / length; dy *= 5.5 / length; }
        // ...while it trembles: a little on the lines, a lot between them
        const force = Math.min(1.4, Math.abs(swing)), tremble = (3.4 + 7 * force) * Math.min(1.6, drive + .12);
        p.x += dx + (Math.random() - .5) * tremble;
        p.y += dy + (Math.random() - .5) * tremble;
        if (p.height <= 0 && Math.random() < (.07 + .5 * force) * drive) {
          p.rising = (.7 + 2.6 * force + 1.6 * Math.random()) * Math.min(1.5, drive);
          p.colour = Math.random() < .75 ? colour : 3;
        }
        // A few land elsewhere, which keeps every line filled. At zero they all do, and the lines are gone.
        if (Math.random() < .0035 * drive + (amount < .03 ? .3 * turning : 0)) this.place(p).height = 14 * Math.random();
        if (p.x < 0 || p.y < 0 || p.x > width - 1 || p.y > height - 1) this.place(p);
        const ox = p.x - middleX, oy = p.y - middleY, away = Math.sqrt(ox * ox + oy * oy);
        if (away < CLEAR) {
          p.x = middleX + (away > 0 ? ox / away : 1) * (CLEAR + 1);
          p.y = middleY + (away > 0 ? oy / away : 0) * (CLEAR + 1);
        }
      }
      if (p.height > 0 || p.rising > 0) {
        p.height += p.rising;
        p.rising -= .62;
        if (p.height <= 0) p.height = p.rising = 0;
        else this.flying = true;
      }
    }
  }

  render(drive) {
    const {gl, plate, sand, data} = this;
    if (!gl || !data) return;
    let i = 0;
    for (const p of this.grains) {
      const up = p.height > 1.2, colour = COLOURS[up ? p.colour : 4];
      data[i++] = p.x; data[i++] = p.y; data[i++] = p.height; data[i++] = p.size;
      data[i++] = colour[0] / 255; data[i++] = colour[1] / 255; data[i++] = colour[2] / 255;
    }
    gl.viewport(0, 0, this.canvas.width, this.canvas.height);
    const common = program => {
      gl.useProgram(program.made);
      gl.uniform2f(program.at("size"), this.width, this.height);
      gl.uniform2f(program.at("middle"), this.middleX, this.middleY);
      gl.uniform1f(program.at("titles"), this.titles ? 1 : 0);
    };
    const feed = (program, buffer, parts, stride) => {
      gl.bindBuffer(gl.ARRAY_BUFFER, buffer);
      for (const [name, count, offset] of parts) {
        const place = gl.getAttribLocation(program.made, name);
        gl.enableVertexAttribArray(place);
        gl.vertexAttribPointer(place, count, gl.FLOAT, false, stride, offset);
      }
    };
    gl.disable(gl.BLEND);
    common(plate);
    gl.uniform4f(plate.at("wave"), ...this.shape(), 0);
    gl.uniform1f(plate.at("shine"), 24 / 255 * drive);
    feed(plate, this.corners, [["p", 2, 0]], 8);
    gl.drawArrays(gl.TRIANGLES, 0, 3);
    gl.enable(gl.BLEND);
    common(sand);
    gl.uniform1f(sand.at("scale"), this.scale);
    gl.bindBuffer(gl.ARRAY_BUFFER, this.points);
    gl.bufferData(gl.ARRAY_BUFFER, data, gl.DYNAMIC_DRAW);
    feed(sand, this.points, [["grain", 4, 0], ["colour", 3, 16]], 28);
    for (const shadow of [1, 0]) {
      gl.uniform1f(sand.at("shadow"), shadow);
      gl.drawArrays(gl.POINTS, 0, this.grains.length);
    }
  }

  // The knob as the plugins draw it (shared/ui/Hardware.h). It follows the hand at once; the sand takes a moment.
  drawKnob() {
    if (!this.width) return;
    const g = this.face.getContext("2d"), s = this.scale, x = this.knobX, y = this.knobY;
    const angle = FROM + TURN * this.amount / 2, reach = 192, ring = .88 * reach, foot = .7 * reach;
    const point = (from, radius, turn) => [from[0] + radius * Math.sin(turn), from[1] - radius * Math.cos(turn)];
    const line = (width, style, draw) => { g.beginPath(); draw(); g.lineWidth = width; g.strokeStyle = style; g.stroke(); };
    g.setTransform(s, 0, 0, s, 0, 0);
    g.clearRect(0, 0, this.width, this.height);
    g.lineCap = "round";
    for (let i = 0; i < 21; i++) {
      const turn = FROM + TURN * i / 20, major = i % 5 === 0;
      line(major ? 2.6 : 1.8, `rgba(238,241,243,${major ? .6 : .3})`, () => { g.moveTo(...point([x, y], reach * (major ? .95 : .965), turn)); g.lineTo(...point([x, y], reach, turn)); });
    }
    const glow = (width, draw) => {
      line(4.2 * width, "rgba(111,227,198,.07)", draw);
      line(2.6 * width, "rgba(111,227,198,.16)", draw);
      line(width, "rgba(111,227,198,.95)", draw);
      line(.4 * width, "rgba(200,255,240,.75)", draw);
    };
    const arc = to => () => g.arc(x, y, ring, FROM - Math.PI / 2, to - Math.PI / 2);
    line(7.2, "#050607", arc(FROM + TURN));
    if (this.amount > 0) glow(4.8, arc(angle));
    const teeth = angle / (2 * Math.PI) * 64, turn = Math.floor((teeth - Math.floor(teeth)) * 8) % 8;
    const rise = .34 * .5 * foot, footY = y + .35 * rise, side = 2.9 * foot;
    if (knobPicture.complete && knobPicture.naturalWidth) {
      const frame = knobPicture.naturalHeight;
      g.drawImage(knobPicture, turn * frame, 0, frame, frame, x - side / 2, footY - .12 * foot - side / 2, side, side);
    }
    const slot = () => { g.moveTo(...point([x, footY - rise], .4 * foot, angle)); g.lineTo(...point([x, footY - rise], .7 * foot, angle)); };
    line(.105 * foot, "rgba(0,0,0,.75)", slot);
    glow(.055 * foot, slot);
  }

  turn(amount) {
    this.amount = amount;
    this.drawKnob();
  }
}
window.SandPlate = SandPlate;
window.SAND_FRAME = FRAME;
}

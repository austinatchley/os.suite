// Everything drawn here comes from data/suite.json: renders of the real engines.
{
const $ = id => document.getElementById(id);
const CEILING = 10 ** (-0.6 / 20);
const minus = text => String(text).replace(/-/g, "−");
const calm = matchMedia("(prefers-reduced-motion: reduce)");

// ---- the sand ----

function runPlate(plate, holder, listen) {
  let visible = false, last = 0;
  const frame = now => {
    if (!visible) return;
    requestAnimationFrame(frame);
    if (now - last < SAND_FRAME - 4) return;
    last = now;
    plate.advance(listen(now));
  };
  new IntersectionObserver(([entry]) => {
    const was = visible;
    visible = entry.isIntersecting;
    if (visible && !was) requestAnimationFrame(frame);
  }).observe(holder);
}
// The six numbers of a track at a time: level and reduction of the lows, mids and highs, as the plugin shows them
function bandsAt(track, seconds) {
  const start = 6 * (Math.floor(seconds * 30) % (track.bands.length / 6));
  return track.bands.slice(start, start + 6).map((v, i) => v / (i % 2 ? 10 : 100));
}

function setUpAmount(track) {
  const holder = $("plate"), knob = $("amount"), still = $("still"), grip = $("grip");
  const plate = new SandPlate(holder);
  let paused = calm.matches;
  runPlate(plate, holder, now => paused ? null : bandsAt(track, now / 1000));
  const show = () => {
    $("amountValue").value = `${knob.value} %`;
    knob.setAttribute("aria-valuetext", `${knob.value} percent`);
    plate.turn(knob.value / 100);
    if (calm.matches && plate.grains.length) { plate.settle(); plate.render(0); }  // no movement: only the new lines
  };
  const set = value => { knob.value = value; show(); };
  knob.addEventListener("input", show);
  // Dragged as in the plugin: up or right for more. A finger turns it sideways, so that the page still scrolls.
  let drag = null;
  grip.addEventListener("pointerdown", event => {
    if (event.button) return;
    event.preventDefault();
    knob.focus({focusVisible: false});
    grip.setPointerCapture(event.pointerId);
    drag = {x: event.clientX, y: event.clientY, value: +knob.value};
  });
  grip.addEventListener("pointermove", event => {
    if (!drag) return;
    const up = event.pointerType === "touch" ? 0 : drag.y - event.clientY;
    drag.value = Math.min(200, Math.max(0, drag.value + (event.clientX - drag.x + up) * 200 / 260 * (event.shiftKey ? .2 : 1)));
    drag.x = event.clientX; drag.y = event.clientY;
    set(Math.round(drag.value));
  });
  for (const end of ["pointerup", "pointercancel"]) grip.addEventListener(end, () => drag = null);
  grip.addEventListener("dblclick", () => set(100));
  const name = () => still.textContent = paused ? "move the sand" : "pause the sand";
  still.addEventListener("click", () => { paused = !paused; name(); });
  name();
  show();
}

// ---- peaks before and after os.limiter ----

function drawPeaks({before, after, ms}) {
  const canvas = $("peaks");
  const gl = canvas.getContext("webgl", {alpha: false, antialias: false});
  if (!gl) return;
  // One light for each measured peak, and fainter ones below it that give the column its body
  const points = [];
  const below = matchMedia("(max-width:700px)").matches ? 6 : 12;
  before.forEach((level, i) => {
    points.push(i / before.length, level, after[i], 1, Math.random());
    for (let k = 0; k < below; k++)
      points.push((i + Math.random()) / before.length, level, after[i], Math.random() ** 1.3 * 0.97, Math.random());
  });
  const shader = (type, source) => {
    const s = gl.createShader(type);
    gl.shaderSource(s, source);
    gl.compileShader(s);
    return s;
  };
  const program = gl.createProgram();
  gl.attachShader(program, shader(gl.VERTEX_SHADER, `
    attribute vec4 p; attribute float seed;
    uniform float time, scale, span; uniform vec2 view;
    varying vec3 colour;
    void main() {
      float x = fract(p.x + time);              // 0..1 of the loop; "span" of it is on screen
      float across = x / span;
      float done = smoothstep(.552, .562, across);
      float level = mix(p.y, p.z, done) * p.w;
      float bottom = .12, ceiling = .46;        // from the bottom of the canvas; the CSS label uses the same
      float y = bottom + level / ${CEILING.toFixed(5)} * (ceiling - bottom);
      float top = step(.999, p.w);
      float over = step(${CEILING.toFixed(5)}, level);
      vec3 warm = mix(vec3(.94, .66, .30), vec3(1., .45, .32), over);
      colour = mix(warm, vec3(.44, .89, .78), done);
      float twinkle = .75 + .25 * sin(seed * 40. + time * 400.);
      float near = 1. + 1.1 * exp(-pow((across - .557) * 26., 2.));
      colour *= mix(.07 + .24 * seed * seed, .80, top) * twinkle * near;
      gl_Position = vec4(across * 2. - 1., y * 2. - 1., 0., across > 1.02 ? 0. : 1.);
      gl_PointSize = scale * mix(3. + 9. * seed * seed * seed, 10. + 7. * seed, top);
    }`));
  gl.attachShader(program, shader(gl.FRAGMENT_SHADER, `
    precision mediump float; varying vec3 colour;
    void main() {
      float r = length(gl_PointCoord * 2. - 1.);
      float glow = max(0., 1. - r);
      gl_FragColor = vec4(colour * (glow * glow * .8 + 1.3 * exp(-14. * r * r)), 1.);
    }`));
  gl.linkProgram(program);
  gl.useProgram(program);
  gl.bindBuffer(gl.ARRAY_BUFFER, gl.createBuffer());
  gl.bufferData(gl.ARRAY_BUFFER, new Float32Array(points), gl.STATIC_DRAW);
  const p = gl.getAttribLocation(program, "p"), seed = gl.getAttribLocation(program, "seed");
  gl.enableVertexAttribArray(p);
  gl.vertexAttribPointer(p, 4, gl.FLOAT, false, 20, 0);
  gl.enableVertexAttribArray(seed);
  gl.vertexAttribPointer(seed, 1, gl.FLOAT, false, 20, 16);
  gl.enable(gl.BLEND);
  gl.blendFunc(gl.ONE, gl.ONE);
  const uniform = name => gl.getUniformLocation(program, name);
  const loopSeconds = before.length * ms / 1000;
  let visible = true, wanted = 0, clock = 1.2, last = 0;

  function frame(now) {
    wanted = 0;
    clock += Math.min(0.05, (now - last) / 1000 || 0) * 0.35;  // slowed down, so that hits can be followed
    last = now;
    const scale = Math.min(2, devicePixelRatio || 1);
    const w = Math.round(canvas.clientWidth * scale), h = Math.round(canvas.clientHeight * scale);
    if (canvas.width !== w || canvas.height !== h) { canvas.width = w; canvas.height = h; }
    gl.viewport(0, 0, w, h);
    gl.clearColor(0, 0, 0, 1);
    gl.clear(gl.COLOR_BUFFER_BIT);
    // the ceiling, and the limiter's place
    gl.enable(gl.SCISSOR_TEST);
    gl.scissor(0, Math.round(h * 0.46), Math.round(w * 0.56), 1);
    gl.clearColor(0.13, 0.27, 0.24, 1);
    gl.clear(gl.COLOR_BUFFER_BIT);
    gl.scissor(Math.round(w * 0.56), Math.round(h * 0.46), w, Math.max(1, Math.round(scale)));
    gl.clearColor(0.44, 0.89, 0.78, 1);
    gl.clear(gl.COLOR_BUFFER_BIT);
    gl.scissor(Math.round(w * 0.56), Math.round(h * 0.1), Math.max(1, Math.round(scale)), Math.round(h * 0.78));
    gl.clearColor(0.42, 0.47, 0.5, 1);
    gl.clear(gl.COLOR_BUFFER_BIT);
    gl.disable(gl.SCISSOR_TEST);
    gl.uniform1f(uniform("time"), clock / loopSeconds % 1);
    gl.uniform1f(uniform("scale"), scale);
    gl.uniform1f(uniform("span"), Math.min(0.6, Math.max(0.2, canvas.clientWidth / 2600)));
    gl.drawArrays(gl.POINTS, 0, points.length / 5);
    if (visible && !calm.matches) ask();
  }
  const ask = () => { if (!wanted) wanted = requestAnimationFrame(frame); };
  const watcher = new IntersectionObserver(([entry]) => { visible = entry.isIntersecting; if (visible) ask(); });
  watcher.observe(canvas);
  addEventListener("resize", ask);
  calm.addEventListener("change", ask);
  ask();
}

// ---- the limiter figure ----

function drawDrive({drives, seconds}) {
  const svg = $("wave"), slider = $("drive");
  const db = thousandths => 20 * Math.log10(Math.max(thousandths, 1) / 1000);
  const highest = 13, lowest = -30;
  function draw() {
    const now = drives[slider.value];
    const w = svg.clientWidth, h = svg.clientHeight, left = 8, right = 46, bottom = 24;
    const x = i => left + i / (now.out.length - 1) * (w - left - right);
    const y = level => (highest - Math.max(lowest, level)) / (highest - lowest) * (h - bottom);
    const line = (values, map) => values.map((v, i) => `${i ? "L" : "M"}${x(i).toFixed(1)} ${map(v).toFixed(1)}`).join("");
    const area = values => `${line(values, v => y(db(v)))}L${x(values.length - 1)} ${h - bottom}L${left} ${h - bottom}Z`;
    const top = y(-0.6);
    const marks = [0, -12, -24].map(v => `<line x1="${left}" x2="${w - right}" y1="${y(v)}" y2="${y(v)}" stroke="#1c2024"/><text x="${w - right + 9}" y="${y(v) + 4}">${minus(v)}</text>`).join("");
    const times = Array.from({length: Math.floor(seconds) - 0}, (_, s) => s + 1).filter(s => s < seconds).map(s =>
      `<text x="${left + s / seconds * (w - left - right)}" y="${h - 7}" text-anchor="middle">${s} s</text>`).join("");
    svg.innerHTML = `<defs><clipPath id="over"><rect width="${w}" height="${top}"/></clipPath>
      <linearGradient id="fill" x1="0" y1="0" x2="0" y2="1"><stop stop-color="#6fe3c6" stop-opacity=".75"/><stop offset="1" stop-color="#6fe3c6" stop-opacity=".12"/></linearGradient></defs>
      ${marks}${times}
      <path d="${area(now.inp)}" fill="#ff7a59" fill-opacity=".42" clip-path="url(#over)"/>
      <path d="${area(now.out)}" fill="url(#fill)"/>
      <line x1="${left}" x2="${w - right}" y1="${top}" y2="${top}" stroke="#6fe3c6" stroke-width="1.5"/>
      <path d="${line(now.gr, v => y(-0.6 - v))}" fill="none" stroke="#f0b25a" stroke-width="1.8" stroke-linejoin="round"/>
      <g paint-order="stroke" stroke="#070809" stroke-width="5" stroke-linejoin="round">
      <text x="${left + 8}" y="18" style="fill:#ff9a80">what went in, above the ceiling</text>
      <text x="${left + 8}" y="${h - bottom - 32}" style="fill:#f0b25a">gain reduction${w > 520 ? ", down from the ceiling" : ""}</text>
      <text x="${left + 8}" y="${h - bottom - 12}" style="fill:#a5f5e0">what comes out</text></g>`;
    $("driveValue").value = `+${now.gain} dB`;
    slider.setAttribute("aria-valuetext", `plus ${now.gain} dB`);
    slider.style.setProperty("--at", `${slider.value / slider.max * 100}%`);
    $("lufs").textContent = `${minus(now.lufs.toFixed(1))} LUFS`;
    $("tp").textContent = `${minus(now.tp.toFixed(2))} dBTP`;
    $("gr").textContent = `${Math.max(0, now.maxgr).toFixed(1)} dB`;
  }
  slider.addEventListener("input", draw);
  const size = new ResizeObserver(draw);
  size.observe(svg);
}

// ---- all the true-peak results ----

function drawDots(results) {
  const svg = $("dots");
  const gains = [...new Set(results.map(r => r[0]))];
  function draw() {
    const w = svg.clientWidth, h = svg.clientHeight, left = 4, right = 4, top = 50, bottom = 34;
    const y = db => top + (-0.6 - db) / 0.9 * (h - top - bottom);
    const column = (w - left - right) / gains.length;
    const each = Math.min(5.5, (column - 14) / 33);
    const dots = gains.map((gain, g) => {
      const mine = results.filter(r => r[0] === gain), start = left + g * column;
      return `<text x="${start}" y="${h - 8}">+${+gain.toFixed(1)}${w > 620 ? " dB" : ""}</text>` + mine.map((r, i) =>
        `<circle cx="${(start + 4 + i * each).toFixed(1)}" cy="${y(r[1]).toFixed(1)}" r="${w > 620 ? 3.2 : 2}" fill="#6fe3c6" fill-opacity=".8"/>`).join("");
    }).join("");
    svg.innerHTML = `<rect width="${w}" height="${y(-0.6)}" fill="#ff7a59" fill-opacity=".10"/>
      <line x2="${w}" y1="${y(-0.6)}" y2="${y(-0.6)}" stroke="#ff7a59" stroke-width="1.5"/>
      <text x="8" y="20" style="fill:#ff9a80">over the ceiling: none</text><text x="${w - 8}" y="${y(-0.6) - 9}" text-anchor="end">−0.6 dBTP</text>
      <line x2="${w}" y1="${y(-1.4)}" y2="${y(-1.4)}" stroke="#1c2024"/><text x="${w - 8}" y="${y(-1.4) - 8}" text-anchor="end">−1.4</text>${dots}`;
  }
  const size = new ResizeObserver(draw);
  size.observe(svg);
}

// ---- the player: three versions in sync, at equal loudness ----

function setUpPlayer(tracks) {
  const versions = [["bypass", "bypass"], ["bus", "particle-bus"], ["limiter", "+ limiter"]];
  let track = tracks[0], version = "bypass", context, playing = null, position = 0, request = 0;
  const loaded = {};
  const strip = $("strip"), seek = $("seek");
  const plate = new SandPlate($("playerPlate"), {titles: true});
  runPlate(plate, $("playerPlate"), () => playing && !calm.matches ? bandsAt(track, now()) : null);

  const buttons = (holder, items, choose) => {
    holder.innerHTML = items.map(([id, name]) => `<button data-id="${id}">${name}</button>`).join("");
    holder.addEventListener("click", event => { const id = event.target.dataset.id; if (id) choose(id); });
  };
  const quietest = () => Math.min(...Object.values(track.versions).map(v => v.lufs));
  const gainDb = id => $("match").checked ? quietest() - track.versions[id].lufs : 0;
  const now = () => playing ? (playing.offset + context.currentTime - playing.start + track.seconds) % track.seconds : position;

  function show() {
    for (const [holder, current] of [["tracks", track.id], ["versions", version]])
      for (const button of $(holder).children) button.setAttribute("aria-pressed", button.dataset.id === current);
    const v = track.versions[version], change = gainDb(version), amount = version === "bypass" ? 0 : 1;
    if (plate.amount !== amount) {
      plate.turn(amount);
      if (calm.matches && plate.grains.length) { plate.settle(); plate.render(0); }
    }
    $("playerAmount").value = `${100 * amount} %`;
    $("status").textContent = minus(`${v.lufs.toFixed(1)} LUFS, peak ${v.tp.toFixed(1)} dBTP`) + (change < -0.05 ? `, played ${(-change).toFixed(1)} dB quieter to match` : "");
    if (playing) for (const [id] of versions)
      playing.gains[id].gain.setTargetAtTime(id === version ? 10 ** (gainDb(id) / 20) : 0, context.currentTime, 0.008);
  }
  function draw() {
    const scale = Math.min(2, devicePixelRatio || 1), w = strip.clientWidth, h = strip.clientHeight;
    strip.width = w * scale; strip.height = h * scale;
    const c = strip.getContext("2d"), at = now() / track.seconds, most = Math.max(...track.wave), count = Math.floor(w / 4);
    c.scale(scale, scale);
    for (let i = 0; i < count; i++) {
      const from = Math.floor(i / count * track.wave.length), to = Math.max(from + 1, Math.floor((i + 1) / count * track.wave.length));
      const level = Math.max(...track.wave.slice(from, to)) / most;
      c.fillStyle = i / count <= at ? "#6fe3c6" : "#47515a";
      c.fillRect(i * 4 + 1, h / 2 - level * (h / 2 - 10), 2.4, Math.max(2, level * (h - 20)));
    }
    seek.value = at;
    seek.setAttribute("aria-valuetext", `${now().toFixed(1)} of ${track.seconds.toFixed(0)} seconds`);
    if (playing) requestAnimationFrame(draw);
  }
  function stop() {
    if (!playing) return;
    position = now();
    playing.sources.forEach(s => s.stop());
    playing = null;
    icon();
  }
  const icon = () => {
    $("playIcon").setAttribute("d", playing ? "M6 4h4v16H6zM14 4h4v16h-4z" : "M7 4l13 8-13 8z");
    $("play").setAttribute("aria-label", playing ? "Pause" : "Play");
  };
  async function start() {
    const mine = ++request, wanted = track;
    context ??= new AudioContext();
    context.resume();
    if (!loaded[wanted.id]) {
      $("status").textContent = "Loading audio…";
      loaded[wanted.id] = await Promise.all(versions.map(async ([id]) => {
        const reply = await fetch(wanted.versions[id].file);
        if (!reply.ok) throw new Error(reply.status);
        return context.decodeAudioData(await reply.arrayBuffer());
      })).catch(() => null);
    }
    if (mine !== request) return;
    if (!loaded[wanted.id]) { delete loaded[wanted.id]; $("status").textContent = "The audio didn't load. Press play to try again."; return; }
    const begin = context.currentTime + 0.03, gains = {};
    const sources = versions.map(([id], i) => {
      const source = new AudioBufferSourceNode(context, {buffer: loaded[wanted.id][i], loop: true, loopEnd: wanted.seconds});
      gains[id] = new GainNode(context, {gain: id === version ? 10 ** (gainDb(id) / 20) : 0});
      source.connect(gains[id]).connect(context.destination);
      source.start(begin, position);
      return source;
    });
    playing = {sources, gains, start: begin, offset: position};
    icon(); show(); draw();
  }
  buttons($("tracks"), tracks.map(t => [t.id, t.name]), id => {
    const was = playing;
    stop(); ++request; track = tracks.find(t => t.id === id); position = 0; show(); draw();
    if (was) start();
  });
  buttons($("versions"), versions, id => { version = id; show(); });
  $("match").addEventListener("change", show);
  $("play").addEventListener("click", () => { if (playing) { stop(); draw(); } else start(); });
  seek.addEventListener("input", () => {
    const was = playing, target = seek.value * track.seconds * 0.999;
    stop(); position = target; draw();
    if (was) start();
  });
  const size = new ResizeObserver(draw);
  size.observe(strip);
  show();
}

fetch("data/suite.json").then(reply => reply.json()).then(data => {
  setUpAmount(data.tracks.find(t => t.id === "edm"));
  drawPeaks(data.hero);
  drawDrive(data.limiter);
  drawDots(data.ceiling);
  setUpPlayer(data.tracks);
}).catch(error => {
  console.error(error);
  $("status").textContent = "The measurements didn't load. Reload the page to try again.";
});
}

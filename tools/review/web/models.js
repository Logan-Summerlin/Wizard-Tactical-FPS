// The weapon and character pages. data.json (tools/review/catalogue.py) says what there is: entries with views, views
// with clips. A view is drawn live from the game's model files (viewer.js) or plays a recording of the game.
"use strict";

const $ = (id) => document.getElementById(id);
const VIDEO_FPS = 32;                         // recordings show every second tick of 64
const CLIP_WAIT = "Loading the model";

let data, stage, notes;
const now = { entry: null, view: null, clip: null, held: null, request: 0 };

const entry_of = (id) => data.groups.flatMap((g) => g.entries).find((e) => e.id === id);
const slug = (id) => id.replace(/_/g, "-");
const is_video = () => now.view.kind === "video";
const fps = () => is_video() ? VIDEO_FPS : FPS;

function fill(parent, items, make) {
  parent.replaceChildren(...items.map(make));
}

function button(text, on_click, pressed) {
  const b = document.createElement("button");
  b.textContent = text;
  if (pressed !== undefined) b.setAttribute("aria-pressed", pressed);
  b.addEventListener("click", on_click);
  return b;
}

// --- time: the same few calls for a model's clip and for a recording --------------------------------------------------

function moment() { return is_video() ? [$("video").currentTime, $("video").duration || now.clip.seconds] : [stage.time, stage.length]; }
function seek(seconds) {
  if (is_video()) $("video").currentTime = Math.max(0, Math.min(seconds, moment()[1])); else stage.seek(seconds);
  show_moment();
}
function set_playing(on) {
  stage.playing = on;
  if (is_video()) { if (on) $("video").play().catch(() => set_playing(false)); else $("video").pause(); }
  $("play").textContent = on ? "Pause" : "Play";
}
function step(frames) {
  set_playing(false);
  seek((Math.round(moment()[0] * fps()) + frames) / fps() + 1e-4);
}
function show_moment() {
  const [time, length] = moment();
  if (document.activeElement !== $("scrub") || stage.playing) $("scrub").value = length ? time / length : 0;
  $("clock").textContent = length ? `Frame ${Math.round(time * fps())}/${Math.round(length * fps())}, ${time.toFixed(2)} s` : "";
}

// --- what is on the stage --------------------------------------------------------------------------------------------

function draw_list() {
  fill($("list"), data.groups.flatMap((g) => [g.name, g.entries]), (part) => {
    if (typeof part === "string") return Object.assign(document.createElement("h2"), { textContent: part });
    const box = document.createElement("div");
    fill(box, part, (e) => {
      const b = button("", () => { location.hash = slug(e.id); });
      const img = Object.assign(new Image(), { src: e.thumb, alt: "", loading: "lazy" });
      b.dataset.id = e.id;
      b.append(img, e.name);
      return b;
    });
    return box;
  });
}

function count_notes() {
  for (const b of $("list").querySelectorAll("button")) {
    b.querySelector("b")?.remove();
    b.setAttribute("aria-current", b.dataset.id === now.entry?.id);
    const n = notes.notes.filter((x) => x.status !== "done" && x.target.split("/")[0] === b.dataset.id).length;
    if (n) b.append(Object.assign(document.createElement("b"), { textContent: n, title: `${n} open notes` }));
  }
}

function draw_clips() {
  const groups = [...new Set(now.view.clips.map((c) => c.group || ""))];
  fill($("clips"), groups, (group) => {
    const row = Object.assign(document.createElement("div"), { className: "row" });
    if (group) row.append(Object.assign(document.createElement("span"), { textContent: group }));
    row.append(...now.view.clips.filter((c) => (c.group || "") === group)
      .map((c) => button(c.label, () => play(c.name), c === now.clip)));
    return row;
  });
  const { events = [], seconds } = now.clip || {};
  fill($("marks"), events, ([frame, name]) => {
    const share = frame / FPS / seconds;
    const mark = Object.assign(document.createElement("span"), { textContent: name, className: share > 0.7 ? "left" : "" });
    mark.style.insetInlineStart = `${share * 100}%`;
    return mark;
  });
  $("clips").hidden = !now.view.clips.length;
  $("timeline").hidden = !now.view.clips.length;
  $("stage").classList.toggle("many", now.view.clips.length > 10);
  $("orbit").hidden = $("hint").hidden = is_video() || now.view.kind === "first";
  $("backdrop").hidden = is_video();
  $("screen").classList.toggle("framed", is_video() || now.view.kind === "first");
  $("held-box").hidden = !data.held;
  $("canvas").hidden = is_video();
  $("video").hidden = !is_video();
}

function play(name, at = 0) {
  now.clip = now.view.clips.find((c) => c.name === name) || now.view.clips[0] || null;
  if (is_video()) {
    const video = $("video");
    if (!video.src.endsWith(now.clip.video)) video.src = now.clip.video;
    video.loop = stage.loop;
    video.playbackRate = Number($("speed").value);
    video.currentTime = at;
    if (!at) stage.playing = true;
  } else {
    stage.play(now.clip?.name, at);
  }
  set_playing(stage.playing);
  draw_clips();
  show_moment();
  notes.refresh();
}

async function show(entry, view_id, { clip, at = 0, camera, held } = {}) {
  const request = ++now.request, same = now.entry === entry;
  now.entry = entry;
  now.view = entry.views.find((v) => v.id === view_id) || entry.views[0];
  now.clip = now.view.clips.find((c) => c.name === clip) || now.view.clips[0] || null;
  if (held !== undefined || !same) now.held = held ?? entry.holds ?? null;
  $("held").value = now.held || "";
  $("name").textContent = entry.name;
  $("about").textContent = entry.about;
  fill($("facts"), entry.facts.flat(), (text, i) => Object.assign(document.createElement(i % 2 ? "dd" : "dt"), { textContent: text }));
  fill($("views"), entry.views.length > 1 ? entry.views : [], (v) => button(v.name, () => show(entry, v.id), v === now.view));
  count_notes();
  draw_clips();
  notes.refresh();
  $("video").pause();
  if (is_video()) { $("wait").textContent = ""; stage.length = 0; play(now.clip.name, at); return; }

  const { view } = now;
  $("wait").textContent = `${CLIP_WAIT}…`;
  const progress = (bytes) => { if (request === now.request) $("wait").textContent = `${CLIP_WAIT}, ${(bytes / 1e6).toFixed(1)} MB`; };
  const item = view.held || (data.held?.find((h) => h.id === now.held) ?? null);
  try {
    const [gltf, item_gltf] = await Promise.all([stage.load(view.model, progress), item && stage.load(item.model)]);
    if (request !== now.request) return;          // something else was chosen meanwhile
    const usual = view.kind === "model" ? "fit" : same && view.camera_keep ? null : view.camera;
    now.camera = stage.show(gltf, { team: view.team, first_person: view.kind === "first", view: usual, held: item_gltf && { gltf: item_gltf, bone: data.hand.bone, offset: data.hand.offset } }) || view.camera;
    if (camera) stage.look(camera);
    $("wait").textContent = "";
    play(now.clip?.name, at);
  } catch (e) {
    if (request === now.request) $("wait").textContent = `${e.message}. Choose it again to retry.`;
  }
}

// --- notes ------------------------------------------------------------------------------------------------------------

function camera_now() {
  const p = stage.orbit_camera.position, t = stage.controls.target, r = (v) => Math.round(v / UNIT * 10) / 10;
  return { angle: Math.round(Math.atan2(p.x - t.x, p.z - t.z) * 180 / Math.PI), distance: r(Math.hypot(p.x - t.x, p.z - t.z)),
    height: r(p.y), target: r(t.y) };
}

function about_now() {
  const { entry, view, clip } = now;
  if (!entry) return { target: "", label: "", context: {} };
  const frame = clip ? Math.round(moment()[0] * fps()) : 0;
  const context = { view: view.id };
  if (clip) Object.assign(context, { clip: clip.name, frame, seconds: Math.round(moment()[0] * 1000) / 1000 });
  if (["held", "model", "character"].includes(view.kind)) context.camera = camera_now();
  if (data.held && now.held) context.held = now.held;
  return { target: [entry.id, view.id, clip?.name].filter(Boolean).join("/"),
    label: [entry.name, entry.views.length > 1 && view.name.toLowerCase(), clip && `${clip.label} frame ${frame}`].filter(Boolean).join(", "),
    context };
}

function open_note(note) {
  const entry = entry_of(note.target.split("/")[0]);
  if (!entry) { notes.say("What this note is about is no longer on the page."); return; }
  stage.playing = false;
  const { view, clip, seconds, camera, held } = note.context;
  now.entry = null;
  history.replaceState(null, "", `#${slug(entry.id)}`);
  show(entry, view, { clip, at: seconds || 0.0001, camera, held });
}

// --- start ------------------------------------------------------------------------------------------------------------

function route() {
  const all = data.groups.flatMap((g) => g.entries);
  const entry = all.find((e) => slug(e.id) === location.hash.slice(1)) || all[0];
  if (entry !== now.entry) show(entry, now.view?.id, { clip: now.clip?.name });
}

async function start() {
  data = await (await fetch("data.json")).json();
  stage = new Stage($("canvas"), data.teams, show_moment);
  stage.on_end = () => set_playing(false);
  notes = new Notes({ form: $("form"), list: $("notes"), page: data.page, now: about_now, open: open_note, changed: () => now.entry && count_notes() });
  if (data.held) fill($("held"), [{ id: "", name: "nothing" }, ...data.held], (h) => new Option(h.name, h.id));
  draw_list();

  $("play").addEventListener("click", () => {
    const [time, length] = moment();
    if (!stage.playing && time >= length - 0.01) seek(0);
    set_playing(!stage.playing);
  });
  $("back").addEventListener("click", () => step(-1));
  $("ahead").addEventListener("click", () => step(1));
  $("speed").addEventListener("change", () => { stage.speed = $("video").playbackRate = Number($("speed").value); });
  $("loop").addEventListener("click", () => {
    stage.loop = $("video").loop = !stage.loop;
    $("loop").setAttribute("aria-pressed", stage.loop);
  });
  $("scrub").addEventListener("input", () => { set_playing(false); seek($("scrub").value * moment()[1]); });
  $("backdrop").addEventListener("change", () => stage.backdrop($("backdrop").value));
  $("held").addEventListener("change", () => show(now.entry, now.view.id, { clip: now.clip?.name, held: $("held").value, camera: camera_now() }));
  for (const [id, angle] of [["front", 0], ["side-view", 90], ["rear", 180]]) {
    $(id).addEventListener("click", () => stage.look({ ...now.camera, angle }));
  }
  $("turn").addEventListener("click", () => {
    stage.turntable = !stage.turntable;
    $("turn").setAttribute("aria-pressed", stage.turntable);
  });
  $("video").addEventListener("ended", () => set_playing(false));
  addEventListener("keydown", (e) => {
    if (e.target.closest("input, textarea, select, button")) return;
    if (e.key === " ") { e.preventDefault(); $("play").click(); }
    if (e.key === "ArrowLeft") step(-1);
    if (e.key === "ArrowRight") step(1);
  });
  const tick = () => { if (now.view && is_video()) show_moment(); notes.refresh(); requestAnimationFrame(tick); };
  addEventListener("hashchange", route);
  route();
  keep_draft(notes);
  tick();
}

start().catch((e) => { $("wait").textContent = `The page did not start: ${e.message}`; });

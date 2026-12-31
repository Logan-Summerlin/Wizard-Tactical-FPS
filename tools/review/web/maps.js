// The map walkthrough. data.json (tools/review/build.py) lists the maps, their rooms in walking order and the pictures
// taken in each. pictures/<map>-<n>.webp hold several pictures below each other: a shot is row `row` of `rows`.
"use strict";

const $ = (id) => document.getElementById(id);
const FIELD = 53;                             // half the field of view of a 16:9 picture, degrees
let data, notes, map, at = 0, pin = null;     // at: index in map.shots; pin: [x, y] of a new note, shares of the picture
const place = {};                             // where one was in each map

const slug = (shot) => shot.id.replace(/[/_]/g, "-");
const el = (tag, props = {}, ...children) => { const e = Object.assign(document.createElement(tag), props); e.append(...children); return e; };
const svg = (tag, attributes) => {
  const e = document.createElementNS("http://www.w3.org/2000/svg", tag);
  for (const [k, v] of Object.entries(attributes)) e.setAttribute(k, v);
  return e;
};
const room_of = (shot) => map.rooms.find((r) => r.id === shot.room);
const open_notes = (test) => notes.notes.filter((n) => n.status !== "done" && test(n.target));

function choose_map(id, shot = place[id] || 0) {
  map = data.maps.find((m) => m.id === id);
  $("maps").replaceChildren(...data.maps.map((m) => {
    const b = el("button", { textContent: m.title });
    b.setAttribute("aria-pressed", m === map);
    b.addEventListener("click", () => choose_map(m.id));
    return b;
  }));
  draw_plan();
  go(shot);
}

function go(index) {
  at = place[map.id] = (index + map.shots.length) % map.shots.length;
  pin = null;
  const shot = map.shots[at], room = room_of(shot);
  if (!$("img").src.endsWith(shot.picture)) $("img").src = shot.picture;
  $("img").style.height = `${shot.rows * 100}%`;
  $("img").style.top = `${-shot.row * 100}%`;
  $("img").alt = `${map.title}, ${room.name}`;
  $("name").textContent = [room.name, ...room.tags].join(", ");
  $("count").textContent = `View ${at + 1} of ${map.shots.length}`;
  $("about").textContent = map.about;
  const facts = [["Room in the layout", room.id], ["Size", room.size.join(" × ")], ["Floor height", room.floor],
    ["Camera in the game", `setviewpos ${shot.eye.join(" ")} ${shot.pitch} ${shot.yaw}`], ["Layout", map.source]];
  $("facts").replaceChildren(...facts.flatMap(([k, v]) => [el("dt", { textContent: k }), el("dd", { textContent: v })]));
  new Image().src = map.shots[(at + 3) % map.shots.length].picture;
  history.replaceState(null, "", `#${slug(shot)}`);
  refresh();
}

// What depends on the notes and the place: list, view buttons, pins, plan.
function refresh() {
  if (!map) return;
  const shot = map.shots[at], prefix = (room) => `${map.id}/${room}-`;
  $("list").replaceChildren(el("h2", { textContent: "Rooms, in walking order" }), el("div", {}, ...map.rooms.map((r) => {
    const b = el("button", {}, r.name);
    b.setAttribute("aria-current", r.id === shot.room);
    const n = open_notes((t) => t.startsWith(prefix(r.id))).length;
    if (n) b.append(el("b", { textContent: n, title: `${n} open notes` }));
    b.addEventListener("click", () => go(map.shots.findIndex((s) => s.room === r.id)));
    return b;
  })));
  const views = map.shots.filter((s) => s.room === shot.room);
  $("views").replaceChildren(...(views.length > 1 ? views : []).map((s, i) => {
    const b = el("button", { textContent: `View ${i + 1}` });
    b.setAttribute("aria-pressed", s === shot);
    b.addEventListener("click", () => go(map.shots.indexOf(s)));
    return b;
  }));
  const pins = open_notes((t) => t === shot.id).filter((n) => n.context.pin).map((n, i) => put_pin(n.context.pin, i + 1, n.text));
  if (pin) pins.push(put_pin(pin, "+", "New note", "pin new"));
  $("shot").replaceChildren($("img"), ...pins);
  place_eye(shot);
  notes.refresh();
}

function put_pin([x, y], text, title, className = "pin") {
  const b = el("button", { className, textContent: text, title });
  b.style.left = `${x * 100}%`;
  b.style.top = `${y * 100}%`;
  return b;
}

// --- the plan: +X right, +Y up, as in the layouts ----------------------------------------------------------------------

function draw_plan() {
  const boxes = [...map.air].sort((a, b) => a.z - b.z);
  const x0 = Math.min(...boxes.map((b) => b.x)) - 60, x1 = Math.max(...boxes.map((b) => b.x + b.w)) + 60;
  const y0 = Math.min(...boxes.map((b) => b.y)) - 60, y1 = Math.max(...boxes.map((b) => b.y + b.h)) + 60;
  const plan = $("plan");
  plan.setAttribute("viewBox", `${x0} ${-y1} ${x1 - x0} ${y1 - y0}`);
  plan.replaceChildren(...boxes.map((b) => {
    const known = map.rooms.find((r) => r.id === b.id);
    const box = svg("rect", { x: b.x, y: -b.y - b.h, width: b.w, height: b.h, class: `${known ? "room" : "way"}${b.z < 0 ? " low" : ""}` });
    box.dataset.room = b.id;
    if (known) {
      box.append(Object.assign(svg("title", {}), { textContent: known.name }));
      box.addEventListener("click", () => go(map.shots.findIndex((s) => s.room === b.id)));
    }
    return box;
  }), ...map.shots.map((s, i) => {
    const spot = svg("circle", { cx: s.eye[0], cy: -s.eye[1], r: 20, class: "spot" });
    spot.addEventListener("click", () => go(i));
    return spot;
  }), svg("path", { class: "cone" }), svg("circle", { class: "eye", r: 38 }), ...map.marks.map((m) =>
    Object.assign(svg("text", { x: m.x, y: -m.y, "font-size": (y1 - y0) * 0.055 }), { textContent: m.text })));
}

function place_eye(shot) {
  const [x, y] = shot.eye, plan = $("plan");
  const edge = (turn) => {
    const a = (shot.yaw + turn) * Math.PI / 180;
    return `${x + 420 * Math.cos(a)} ${-(y + 420 * Math.sin(a))}`;
  };
  plan.querySelector(".cone").setAttribute("d", `M${x} ${-y} L${edge(FIELD)} A420 420 0 0 1 ${edge(-FIELD)} Z`);
  plan.querySelector(".eye").setAttribute("cx", x);
  plan.querySelector(".eye").setAttribute("cy", -y);
  for (const r of plan.querySelectorAll("rect")) r.classList.toggle("here", r.dataset.room === shot.room);
  plan.querySelectorAll(".spot").forEach((c, i) => c.classList.toggle("noted", open_notes((t) => t === map.shots[i].id).length > 0));
}

// --- notes and start ----------------------------------------------------------------------------------------------------

function about_now() {
  if (!map) return { target: "", label: "", context: {} };
  const shot = map.shots[at], view = map.shots.filter((s) => s.room === shot.room).indexOf(shot) + 1;
  const context = { eye: shot.eye, pitch: shot.pitch, yaw: shot.yaw };
  if (pin) context.pin = pin;
  return { target: shot.id, label: `${map.title}, ${room_of(shot).name}, view ${view}${pin ? ", pinned spot" : ""}`, context };
}

function open_note(note) {
  const owner = data.maps.find((m) => m.shots.some((s) => s.id === note.target));
  if (!owner) { notes.say("That view is no longer part of the walk."); return; }
  choose_map(owner.id, owner.shots.findIndex((s) => s.id === note.target));
}

function route() {
  const key = location.hash.slice(1);
  const owner = data.maps.find((m) => m.shots.some((s) => slug(s) === key));
  if (owner) choose_map(owner.id, owner.shots.findIndex((s) => slug(s) === key)); else if (!map) choose_map(data.maps[0].id);
}

async function start() {
  data = await (await fetch("data.json")).json();
  notes = new Notes({ form: $("form"), list: $("notes"), page: "maps", now: about_now, open: open_note,
    changed: refresh, saved: () => { pin = null; refresh(); } });
  $("back").addEventListener("click", () => go(at - 1));
  $("ahead").addEventListener("click", () => go(at + 1));
  $("shot").addEventListener("click", (e) => {
    if (e.target !== $("img")) return;
    const r = $("shot").getBoundingClientRect(), share = (v) => Math.round(v * 1000) / 1000;
    pin = [share((e.clientX - r.left) / r.width), share((e.clientY - r.top) / r.height)];
    refresh();
    $("note-text").focus();
  });
  addEventListener("keydown", (e) => {
    if (e.target.closest("input, textarea, select")) return;
    if (e.key === "ArrowLeft") go(at - 1);
    if (e.key === "ArrowRight") go(at + 1);
  });
  addEventListener("hashchange", route);
  route();
  keep_draft(notes);
}

start().catch((e) => { $("name").textContent = `The page did not start: ${e.message}`; });

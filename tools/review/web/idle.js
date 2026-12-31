// The page of idle pictures. data.json (catalogue.idle) lists the weapons and the screenshot of each.
"use strict";

const $ = (id) => document.getElementById(id);
const slug = (id) => id.replace(/_/g, "-");
let data, notes, now;

const entries = () => data.groups.flatMap((g) => g.entries);

function draw() {
  $("gallery").replaceChildren(...data.groups.flatMap((g) => {
    const box = document.createElement("div");
    box.append(...g.entries.map((e) => {
      const card = document.createElement("button"), line = document.createElement("span");
      card.id = e.id;
      card.setAttribute("aria-pressed", false);
      card.append(Object.assign(new Image(), { src: e.picture, alt: `${e.name}, held at idle`, loading: "lazy" }), line);
      line.append(e.name);
      card.addEventListener("click", () => choose(e, true));
      return card;
    }));
    return [Object.assign(document.createElement("h2"), { textContent: g.name }), box];
  }));
}

// `enlarge`: across the whole width; a second click makes it small again.
function choose(entry, enlarge) {
  const card = $(entry.id), large = enlarge && card.getAttribute("aria-pressed") !== "true";
  now = entry;
  for (const c of $("gallery").querySelectorAll("[aria-pressed]")) c.setAttribute("aria-pressed", c === card && large);
  // In one column the panel is far below: the form stands under the picture then.
  if (large && matchMedia("(max-width: 1000px)").matches) card.after($("form")); else $("side").prepend($("form"));
  $("about").textContent = entry.about;
  $("source").textContent = `Source: ${entry.source}`;
  if (large) card.scrollIntoView({ block: "nearest" });
  if (enlarge) history.replaceState(null, "", `#${slug(entry.id)}`);
  notes.refresh();
}

function count_notes() {
  for (const e of entries()) {
    const line = $(e.id).querySelector("span"), n = notes.notes.filter((x) => x.status !== "done" && x.target === e.id).length;
    line.querySelector("b")?.remove();
    if (n) line.append(Object.assign(document.createElement("b"), { textContent: n, title: `${n} open notes` }));
  }
}

function open_note(note) {
  const entry = entries().find((e) => e.id === note.target);
  if (!entry) { notes.say("This weapon is no longer on the page."); return; }
  $(entry.id).setAttribute("aria-pressed", false);
  choose(entry, true);
}

async function start() {
  data = await (await fetch("data.json")).json();
  draw();
  const linked = entries().find((e) => slug(e.id) === location.hash.slice(1));
  now = linked || entries()[0];
  notes = new Notes({ form: $("form"), list: $("notes"), page: data.page, open: open_note, changed: () => notes && count_notes(),
    now: () => ({ target: now.id, label: `${now.name}, idle in first person`, context: { view: "first", clip: "idle" } }) });
  count_notes();
  choose(now, Boolean(linked));
  keep_draft(notes);
}

start().catch((e) => { $("gallery").textContent = `The page did not start: ${e.message}`; });

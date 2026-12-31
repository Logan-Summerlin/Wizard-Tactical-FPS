// Notes on what a review page shows, one per suggested edit. On claude.ai they are saved with the page (its `db`
// capability, collection "notes"), where Claude can read them; anywhere else in this browser. A note:
//   { page, target, label, text, status: "open" | "done", at, context }
// `target` and `context` say exactly what was on the screen (docs/review.md lists them).
"use strict";

class Notes {
  // form, list: elements to fill. page: "maps" | "weapons" | "characters". now(): {target, label, context} of what is
  // shown. open(note): shows it again. changed(): called when the notes change. saved(): after a new note.
  constructor({ form, list, page, now, open, changed, saved }) {
    Object.assign(this, { list, page, now, open, changed, saved, notes: [], db: null, key: `spellstrike-review-${page}` });
    form.innerHTML = `
      <label for="note-text">Suggest an edit</label>
      <textarea id="note-text" rows="3" placeholder="What should change here?"></textarea>
      <p id="note-target" class="quiet"></p>
      <button id="note-save" class="strong">Save note</button>
      <p id="note-state" class="quiet" role="status"></p>`;
    this.text = form.querySelector("#note-text");
    this.target = form.querySelector("#note-target");
    this.state = form.querySelector("#note-state");
    form.querySelector("#note-save").addEventListener("click", () => this.save());
    this.text.addEventListener("keydown", (e) => { if (e.key === "Enter" && (e.ctrlKey || e.metaKey)) this.save(); });
    this.list.addEventListener("click", (e) => this.click(e));
    this.notes = this.read_local();
    this.connect();
  }

  read_local() {
    try { return JSON.parse(localStorage.getItem(this.key)) || []; } catch { return []; }
  }
  write_local(notes) {
    try { localStorage.setItem(this.key, JSON.stringify(notes)); return true; } catch { return false; }
  }

  async connect() {
    this.say(window.claude ? "Connecting to saved notes…" : "Notes stay in this browser. Use Copy all notes to share them.");
    this.draw();
    const db = await window.claude?.use("db").catch(() => null);
    if (!db) {
      if (window.claude) this.say("Notes stay in this browser: sign in to save them with the page.");
      return;
    }
    const slow = setTimeout(() => this.say("The saved notes can't be reached yet."), 10000);
    db.collection("notes").onSnapshot((snap) => {
      this.db = db;
      this.notes = snap.docs.map((d) => ({ id: d.id, ...d.data() }));
      if (!snap.metadata.fromCache) { clearTimeout(slow); this.say(""); this.upload(); }
      this.draw();
    }, () => { clearTimeout(slow); this.db = null; this.say("The saved notes are out of reach. Reload to try again."); });
  }

  // Notes written before the database answered.
  async upload() {
    const waiting = this.read_local();
    if (!waiting.length) return;
    this.write_local([]);
    for (const note of waiting) await this.put(note);
  }

  say(text) { this.state.textContent = text; }

  async put({ id, ...note }) {
    if (!this.db) {
      const at = this.notes.findIndex((n) => n.id === id);
      if (at < 0) this.notes.push({ id, ...note }); else this.notes[at] = { id, ...note };
      if (!this.write_local(this.notes)) this.say("This browser does not keep notes. Copy them before you leave.");
      this.draw();
      return true;
    }
    try {
      await this.db.doc(`notes/${id}`).set(note);
      return true;
    } catch (e) {
      this.say(e.code === "invalid_argument" ? "You can read these notes but not change them." : "Not saved. Try again.");
      return false;
    }
  }

  async save() {
    const text = this.text.value.trim();
    if (!text) { this.say("Write what should change first."); this.text.focus(); return; }
    const id = this.editing?.id || `${Date.now().toString(36)}${Math.random().toString(36).slice(2, 6)}`;
    const note = this.editing ? { ...this.editing, text } :
      { id, page: this.page, ...this.now(), text, status: "open", at: new Date().toISOString() };
    this.say("Saving…");
    if (!await this.put(note)) return;
    this.text.value = "";
    this.editing = null;
    this.saved?.();
    this.say(this.db ? "Saved with the page." : "Saved in this browser.");
    this.refresh();
  }

  async remove(note) {
    if (!this.db) {
      this.notes = this.notes.filter((n) => n !== note);
      this.write_local(this.notes);
    } else {
      try { await this.db.doc(`notes/${note.id}`).delete(); } catch { this.say("Not deleted. Try again."); return; }
    }
    this.removed = note;
    this.draw();
  }

  click(e) {
    const act = e.target.closest("button")?.dataset.act;
    const note = this.notes.find((n) => n.id === e.target.closest("li")?.dataset.id);
    if (act === "copy") this.copy(e.target);
    if (act === "undo") { const back = this.removed; this.removed = null; this.put(back); }
    if (!note) return;
    if (act === "open") this.open(note);
    if (act === "done") this.put({ ...note, status: note.status === "done" ? "open" : "done" });
    if (act === "delete") this.remove(note);
    if (act === "edit") {
      this.open(note);
      this.editing = note;
      this.text.value = note.text;
      this.refresh();
      this.text.focus();
    }
  }

  // Says what a new note will be about. Call when the page shows something else.
  refresh() {
    const text = this.editing ? `Editing the note on ${this.editing.label}` : `About: ${this.now().label}`;
    if (this.target.textContent !== text) this.target.textContent = text;
  }

  as_text() {
    return [...this.notes].sort((a, b) => a.label.localeCompare(b.label))
      .map((n) => `- [${n.status === "done" ? "x" : " "}] ${n.label}: ${n.text}  (${n.target} ${JSON.stringify(n.context)})`)
      .join("\n");
  }

  async copy(button) {
    try {
      await navigator.clipboard.writeText(`Notes on the ${this.page} of SPELLSTRIKE\n${this.as_text()}\n`);
      button.textContent = "Copied";
    } catch { button.textContent = "Copy was refused"; }
    setTimeout(() => { button.textContent = "Copy all notes"; }, 2000);
  }

  draw() {
    const make = (tag, props = {}, ...children) => {
      const el = Object.assign(document.createElement(tag), props);
      el.append(...children);
      return el;
    };
    const button = (act, text) => { const b = make("button", { textContent: text }); b.dataset.act = act; return b; };
    const open = this.notes.filter((n) => n.status !== "done").length;
    const rows = [...this.notes].sort((a, b) => (a.status === "done") - (b.status === "done") || b.at.localeCompare(a.at))
      .map((n) => {
        const li = make("li", { className: n.status === "done" ? "done" : "" });
        li.dataset.id = n.id;
        const where = button("open", n.label);
        where.className = "link";
        li.append(where, make("p", { textContent: n.text }), make("div", { className: "row" },
          button("done", n.status === "done" ? "Open again" : "Mark done"), button("edit", "Edit"), button("delete", "Delete")));
        return li;
      });
    const parts = [make("h2", { textContent: open ? `${open} open note${open > 1 ? "s" : ""}` : "No open notes" })];
    if (this.removed) parts.push(make("p", { className: "quiet" }, "Note deleted. ", button("undo", "Undo")));
    if (rows.length) parts.push(make("ul", {}, ...rows), button("copy", "Copy all notes"));
    this.list.replaceChildren(...parts);
    this.changed?.();
    this.refresh();
  }
}

// Keeps an unsent note when a new version of the page replaces it.
function keep_draft(notes) {
  const hot = window.claude?.hot;
  hot?.snapshot?.(() => ({ draft: notes.text.value, editing: notes.editing || null }));
  const restore = (d) => { if (d?.draft) { notes.text.value = d.draft; notes.editing = d.editing; notes.refresh(); } };
  if (hot?.ready) hot.ready(restore); else restore(hot?.data);
}

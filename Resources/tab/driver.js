/* StageRig's side of drawing a Guitar Pro tab. alphaTab (Resources/alphatab) does the reading and the
   drawing; it is JavaScript, so it runs in the small engine compiled into StageRig (QuickJS, see
   Source/TabEngine.cpp), with no browser anywhere. This file is run before alphaTab (the part down to
   "after alphaTab") and after it: it gives alphaTab the few things of a browser it asks for, moves the
   tab to the song's key, and hands back each part as pieces of SVG for StageRig to lay out in pages. */

var module = { exports: {} }, exports = module.exports;
var stagerigLog = [];
var console = {};
for (const k of ["log", "error", "warn", "debug", "info", "trace"])
  console[k] = (...a) => { if (k === "error" || k === "warn") stagerigLog.push(a.map((x) => String(x)).join(" ")); };
/* alphaTab asks whether it is in a browser by looking for Node's "process"; there is no window here. */
globalThis.process = { [Symbol.toStringTag]: "process", versions: {}, env: {} };
globalThis.TextDecoder = class {
  constructor(enc) { this.encoding = String(enc || 'utf-8').toLowerCase(); }
  decode(input) {
    const b = input instanceof Uint8Array ? input : new Uint8Array(input.buffer || input);
    let s = '';
    if (this.encoding === 'utf-16le' || this.encoding === 'utf-16') { for (let i = 0; i + 1 < b.length; i += 2) s += String.fromCharCode(b[i] | (b[i + 1] << 8)); return s; }
    if (this.encoding !== 'utf-8' && this.encoding !== 'utf8') { for (let i = 0; i < b.length; ++i) s += String.fromCharCode(b[i]); return s; }
    for (let i = 0; i < b.length;) {
      const c = b[i++]; let cp = 0xFFFD, n = 0;
      if (c < 0x80) { cp = c; } else if (c >= 0xC2 && c < 0xE0) { cp = c & 0x1F; n = 1; } else if (c >= 0xE0 && c < 0xF0) { cp = c & 0x0F; n = 2; } else if (c >= 0xF0 && c < 0xF5) { cp = c & 0x07; n = 3; }
      for (; n > 0 && i < b.length && (b[i] & 0xC0) === 0x80; --n) cp = (cp << 6) | (b[i++] & 0x3F);
      if (n > 0) cp = 0xFFFD;
      s += String.fromCodePoint(cp);
    }
    return s;
  }
};
globalThis.TextEncoder = class {
  encode(s) { const out = []; for (const ch of String(s)) { const c = ch.codePointAt(0);
    if (c < 0x80) out.push(c); else if (c < 0x800) out.push(0xC0 | (c >> 6), 0x80 | (c & 63));
    else if (c < 0x10000) out.push(0xE0 | (c >> 12), 0x80 | ((c >> 6) & 63), 0x80 | (c & 63));
    else out.push(0xF0 | (c >> 18), 0x80 | ((c >> 12) & 63), 0x80 | ((c >> 6) & 63), 0x80 | (c & 63)); }
    return new Uint8Array(out); }
};
/* ---- alphaTab goes here ---- */

/* ---- after alphaTab ---- */
function stagerigAfter() {
const alphaTab = module.exports;
globalThis.alphaTab = alphaTab;
/* A Guitar Pro score moved to another key, in place, before alphaTab draws it.
   alphaTab's own transposition moves the notes and the fret numbers but leaves the key signature and the chord
   names as they were, so this does the whole job on the score itself:
     - the key signature of every bar, and the chord names, always move;
     - a part with no frets (a piano, a voice) has its notes moved;
     - going up, a fretted part keeps its frets and gets a capo: what a guitarist does;
     - going down, its frets come down, a note moving to the next string when it would fall below the nut.
       When a note would fall below the lowest open string that cannot be done, and the part keeps its frets
       instead: with a capo the rest of the way up the octave when that is the seventh fret or lower, and
       otherwise with every string tuned down, which the page then says at its head. */
const gpNames = { sharps: ["C","C#","D","D#","E","F","F#","G","G#","A","A#","B"], flats: ["C","Db","D","Eb","E","F","Gb","G","Ab","A","Bb","B"] };
function gpPitchClass(name) {
  const m = /^([A-G])([#b♯♭]?)/.exec(name); if (!m) return null;
  const pc = { C:0, D:2, E:4, F:5, G:7, A:9, B:11 }[m[1]] + (m[2] === "#" || m[2] === "♯" ? 1 : m[2] === "b" || m[2] === "♭" ? -1 : 0);
  return { pc: (pc + 12) % 12, length: m[0].length };
}
function gpMoveChordName(name, by, flats) {
  const one = (text) => { const p = gpPitchClass(text); return p ? gpNames[flats ? "flats" : "sharps"][((p.pc + by) % 12 + 12) % 12] + text.slice(p.length) : text; };
  const slash = name.lastIndexOf("/");
  return slash > 0 && gpPitchClass(name.slice(slash + 1)) ? one(name.slice(0, slash)) + "/" + one(name.slice(slash + 1)) : one(name);
}
function gpFirstBar(score) {
  for (const t of score.tracks) for (const s of t.staves) if (!s.isPercussion && s.bars.length) return s.bars[0];
  return null;
}
/* The player has said what key the tab is written in (`fromPc`, the major key with its signature, 0 = C): its
   key signatures are put right by that, keeping any change of key along the way. Tab files often name none. */
function gpWrittenIn(score, fromPc) {
  const first = gpFirstBar(score); if (!first || !(fromPc >= 0)) return;
  let want = (fromPc * 7) % 12; if (want > 6) want -= 12;
  const off = want - first.keySignature; if (!off) return;
  for (const t of score.tracks) for (const s of t.staves) if (!s.isPercussion) for (const bar of s.bars) {
    let k = bar.keySignature + off;
    while (k > 6) k -= 12; while (k < -6) k += 12;
    bar.keySignature = k;
  }
}
/* How far to move so the tab's key becomes the major key `toPc` (0 = C): the shorter way, -5..+6. Its key is
   `fromPc` when the player has said it, or else its first key signature -- and a tab with no signature and
   no key said is left as written, as it is more often a file that names no key than a tune in C. */
function gpShiftFor(score, toPc, fromPc) {
  if (toPc < 0) return 0;
  const first = gpFirstBar(score);
  if (!first) return 0;
  if (!(fromPc >= 0) && first.keySignature === 0) return 0;
  const from = fromPc >= 0 ? fromPc : ((first.keySignature * 7) % 12 + 12) % 12;
  let by = ((toPc - from) % 12 + 12) % 12; if (by > 6) by -= 12;
  return by;
}
/* Where each note of a beat goes when a fretted part comes down by `by` (negative): [note, string, fret] for each,
   or null when one of them cannot be placed. */
function gpLowered(beat, by, open) {
  const taken = new Set(), out = [];
  for (const n of [...beat.notes].sort((a, b) => a.string - b.string)) {
    const pitch = open(n.string) + n.fret + by;
    let placed = false;
    for (let s = n.string; s >= 1 && !placed; --s) {
      const fret = pitch - open(s);
      if (fret >= 0 && !taken.has(s)) { out.push([n, s, fret]); taken.add(s); placed = true; }
    }
    if (!placed) return null;
  }
  // Notes played together must stay within a hand's reach, and none may jump far up the neck to find a free
  // string (an open chord with one note at the 13th fret is no chord), or the part keeps its frets another way.
  const held = out.map((m) => m[2]).filter((f) => f > 0);
  if (held.length > 1 && Math.max(...held) - Math.min(...held) > 4) return null;
  const highest = Math.max(...beat.notes.map((n) => n.fret));
  if (out.some((m) => m[2] > highest + 5 || m[2] > 24)) return null;
  return out;
}
function gpMove(score, by, flats, moveFrets) {
  if (!by) return;
  for (const track of score.tracks) for (const staff of track.staves) {
    if (staff.isPercussion) continue;
    for (const bar of staff.bars) {
      let k = bar.keySignature + by * 7;
      while (k > 6) k -= 12; while (k < -6) k += 12;
      if (k === 6 && flats) k = -6; if (k === -6 && !flats) k = 6;
      bar.keySignature = k;
    }
    if (staff.chords) staff.chords.forEach((c) => { c.name = gpMoveChordName(c.name, by, flats); });
    const tuning = staff.stringTuning && staff.stringTuning.tunings, strings = tuning ? tuning.length : 0;
    const open = (s) => tuning[strings - s];             // string 1 is the lowest
    const beats = [];
    for (const bar of staff.bars) for (const voice of bar.voices) for (const beat of voice.beats) beats.push(beat);
    if (strings === 0) {
      for (const beat of beats) for (const n of beat.notes) { const v = n.octave * 12 + n.tone + by; n.octave = Math.floor(v / 12); n.tone = ((v % 12) + 12) % 12; }
    } else if (by > 0) {
      /* Up: a capo, the frets as written -- or, when the player would rather, the fret numbers themselves, each
         note on its own string (an open string becomes fret `by`). A part that would run off the neck keeps the capo. */
      const all = beats.flatMap((b) => b.notes);
      if (moveFrets && all.every((n) => n.fret + by <= 24)) {
        for (const n of all) n.fret += by;
        if (staff.chords) staff.chords.forEach((c) => { c.showDiagram = false; });     // the shapes drawn are the old key's
      } else {
        staff.capo += by;
      }
    } else {
      const moves = beats.map((b) => gpLowered(b, by, open));
      if (moves.every((m) => m !== null)) {
        for (const m of moves) for (const [n, s, fret] of m) { n.string = s; n.fret = fret; }
        if (staff.chords) staff.chords.forEach((c) => { c.showDiagram = false; });     // the shapes drawn are the old key's
      } else if (12 + by <= 7) {
        staff.capo += 12 + by;
      } else {
        // A tuning of its own: the one it had is alphaTab's shared "standard tuning", not this score's to change.
        const lower = tuning.map((t) => t + by);
        const names = [...lower].reverse().map((t) => gpNames[flats ? "flats" : "sharps"][((t % 12) + 12) % 12]).join(" ");
        staff.stringTuning = new alphaTab.model.Tuning("Tuned down " + (-by) + ": " + names, lower, false);
      }
    }
  }
}

/* The tab in `buffer`, moved to the key asked for, every part drawn `width` wide.
   options: { to: the major key to end in (0 = C .. 11, -1 as written), from: the key it is written in
   as the player has said (-1: what the file says), frets: going up moves the fret numbers (no capo), flats: name notes with flats, width, scale }.
   Returns JSON: { title, artist, width, glyph (the music signs' size at scale 1), parts: [ { name, height, pieces: [ { x, y, w, h, svg } ] } ] }. */
globalThis.stagerigTab = function (buffer, optionsJson) {
  const o = JSON.parse(optionsJson);
  const settings = new alphaTab.Settings();
  settings.core.engine = "svg"; settings.core.enableLazyLoading = false; settings.core.useWorkers = false;
  settings.player.enablePlayer = false;
  settings.display.scale = o.scale || 1;
  const score = alphaTab.importer.ScoreLoader.loadScoreFromBytes(new Uint8Array(buffer), settings);
  const by = gpShiftFor(score, o.to, o.from);
  gpWrittenIn(score, o.from);
  gpMove(score, by, !!o.flats, !!o.frets);
  const engraving = settings.display.resources.engravingSettings;
  const out = { title: score.title || "", artist: score.artist || "", width: o.width, moved: by,
                glyph: (engraving && engraving.musicFontSize) || 34, parts: [] };
  score.tracks.forEach((track, i) => {
    const r = new alphaTab.rendering.ScoreRenderer(settings);
    r.width = o.width;
    const part = { name: track.name || ("Part " + (i + 1)), height: 0, pieces: [] };
    let failed = null;
    r.partialLayoutFinished.on((p) => r.renderResult(p.id));
    r.partialRenderFinished.on((p) => { if (typeof p.renderResult === "string") part.pieces.push({ x: p.x, y: p.y, w: p.width, h: p.height, svg: p.renderResult }); });
    r.renderFinished.on((t) => { part.height = t.totalHeight; });
    r.error.on((e) => { failed = e; });
    r.renderScore(score, [i]);
    if (failed) throw failed;
    out.parts.push(part);
  });
  return JSON.stringify(out);
};
}
stagerigAfter();

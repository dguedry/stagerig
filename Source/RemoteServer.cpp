#include "RemoteServer.h"
#include "I18n.h"
#include "Surfaces.h"
#include "PanelParams.h"
#include "MidiEditor.h"
#include "GmMixer.h"
#include "GmSynth.h"
#include "MappingSuggestions.h"
#include "PluginView.h"
#include "Charts.h"
#include "Notation.h"
#include "MidiFx.h"
#include <thread>
#include <fcntl.h>
#include "BinaryData.h"
#include "Theme.h"
#include <juce_graphics/juce_graphics.h>

#if JUCE_LINUX || JUCE_MAC
 #include <ifaddrs.h>
 #include <net/if.h>
 #include <netinet/in.h>
 #include <arpa/inet.h>
#endif

using namespace juce;

namespace perf
{

//==============================================================================
/* The code and the one way to call the computer, pasted into every page that
   polls (the main page and the chart) so a wrong code means the same thing on
   each: the stored code is forgotten and the call throws an error marked
   `gate`, which the page answers by asking for the code. A macro rather than
   a served script so each page is still one request. */
#define STAGERIG_REMOTE_API_JS R"JS(
/* The code is remembered on this device: add the page to the home screen once
   and type the six characters StageRig shows, rather than re-scanning a link
   every time the app restarts. */
let token = new URLSearchParams(location.search).get("t") || localStorage.getItem("t") || "";
if (token) localStorage.setItem("t", token);
/* Which stand this tablet is (Cello, Trumpet): its chart page opens that stand's charts. Said on the chart page,
   or in the address (&stand=Cello), so a link or a code handed out with a tablet sets it. */
{ const st = new URLSearchParams(location.search).get("stand"); if (st !== null) { try { localStorage.setItem("stand", st.trim()); } catch (e) {} } }
async function api(path, opts) {
  let r;
  try { r = await fetch(path + (path.includes("?") ? "&" : "?") + "t=" + encodeURIComponent(token), opts); }
  catch (e) { throw new Error("Can't reach StageRig on the computer. Is this tablet on the same wifi?"); }
  if (r.status === 403) { localStorage.removeItem("t"); const e = new Error("gate"); e.gate = true; throw e; }
  if (!r.ok) {
    let text = "";
    try { const j = await r.json(); text = j && j.error ? j.error : ""; } catch (e) {}
    throw new Error(text || T("StageRig answered with an error ({status}). Try again.", { status: r.status }));
  }
  return r.json();
}
/* Words in the rig's language (I18n.h): T(english) is the translation, or
   the English when the language has none; T(english, { name: value }) fills in
   a {name} place. An element marked data-tr has its English text translated once the
   words are here. The test language shows every word it reaches longer and
   accented, as on the computer. Asked for without the code: the code's own
   prompt is in the language too. */
let STR = {}, PSEUDO = false, LANG = "";
function pseudoText(s) {
  const plain = "aceinorsuyACEINORSUY", acc = "åçéîñöŕšüýÅÇÉÎÑÖŔŠÜÝ";
  let out = "", depth = 0, letters = 0;
  for (const c of s) {
    if (c === "{") depth++;
    if (depth === 0 && /\p{L}/u.test(c)) letters++;
    const k = depth === 0 ? plain.indexOf(c) : -1;
    out += k >= 0 ? acc[k] : c;
    if (c === "}" && depth > 0) depth--;
  }
  return "[" + out + " " + "~".repeat(Math.max(1, Math.floor(letters / 3))) + "]";
}
function T(s, places) {
  let t = Object.prototype.hasOwnProperty.call(STR, s) ? STR[s] : s;
  if (PSEUDO) t = pseudoText(t);
  if (places) for (const k in places) t = t.split("{" + k + "}").join(String(places[k]));
  return t;
}
function translatePage(root) {
  (root || document).querySelectorAll("[data-tr]").forEach(el => {
    if (el.dataset.en === undefined) el.dataset.en = el.textContent;
    el.textContent = T(el.dataset.en);
  });
  // A title or a placeholder: marked data-trtitle, data-trph, each once.
  (root || document).querySelectorAll("[data-trtitle]").forEach(el => { el.title = T(el.title); el.removeAttribute("data-trtitle"); });
  (root || document).querySelectorAll("[data-trph]").forEach(el => { el.placeholder = T(el.placeholder); el.removeAttribute("data-trph"); });
}
// Another language chosen on the computer: this page is loaded again, in it.
function languageMoved(s) { if (!LANG || !s.language || s.language === LANG) return false; location.reload(); return true; }
const stringsReady = fetch("/api/strings").then(r => r.ok ? r.json() : null).then(j => {
  if (j) { STR = j.strings || {}; PSEUDO = !!j.pseudo; document.documentElement.lang = LANG = j.language || "en"; }
  translatePage();
}).catch(() => {});
)JS"

// Both the main page and the chart page carry the bookmarks, after the API.
#define STAGERIG_BOOKMARKS_JS R"JS(
/* Bookmarks: pages a tap opens over StageRig -- the mixer's, where each player
   sets their own in-ears mid-song -- and one tap on "StageRig" comes back. A page
   stays loaded while hidden, so a mixer does not reconnect every time, and
   StageRig goes on underneath: the song and the chart are where they were.
   The tablet's own back gesture comes back too. */
const marks = (() => {
  const st = document.createElement("style");
  st.textContent = `
    .bms { display:flex; gap:6px; flex-wrap:wrap; min-width:0; }
    .bms:empty { display:none; }
    .bmBtn { background:#0d1c33; color:#faf4eb; border:0; border-radius:8px; padding:9px 14px; font:800 13px system-ui,sans-serif;
             letter-spacing:.02em; white-space:nowrap; max-width:11em; overflow:hidden; text-overflow:ellipsis; }
    .bmBtn:active { background:#0087fc; color:#000712; }
    #bmLayer { display:none; position:fixed; inset:0; z-index:1000; background:#000712; }
    /* A bar of its own above the page, not a button floating on it: a mixer has
       controls in every corner, and nothing of it may be covered. */
    #bmLayer .bar { position:absolute; top:0; left:0; right:0; display:flex; align-items:center; gap:8px;
                    padding:calc(env(safe-area-inset-top) + 5px) calc(env(safe-area-inset-right) + 8px) 5px calc(env(safe-area-inset-left) + 8px);
                    background:#001025; border-bottom:1px solid #10233d; }
    #bmLayer .bar button { border:0; border-radius:10px; padding:10px 18px; font:700 16px system-ui,sans-serif;
                           background:#0087fc; color:#000712; }
    #bmLayer .bar span { flex:1; min-width:0; color:#9aa9bc; font:600 14px system-ui,sans-serif;
                         white-space:nowrap; overflow:hidden; text-overflow:ellipsis; }
    #bmLayer .bar button.ext { background:#0d1c33; color:#faf4eb; padding:10px 14px; font-size:14px; }
    #bmLayer iframe { position:absolute; left:0; right:0; bottom:0; top:calc(env(safe-area-inset-top) + 51px);
                      width:100%; height:calc(100% - env(safe-area-inset-top) - 51px); border:0; background:#fff; display:none; }`;
  document.head.appendChild(st);
  let layer = null, label = null, key = "", pushed = false, current = null;
  const frames = new Map();
  function build() {
    if (layer) return;
    layer = document.createElement("div"); layer.id = "bmLayer";
    const bar = document.createElement("div"); bar.className = "bar";
    const back = document.createElement("button"); back.textContent = "◀ StageRig"; back.onclick = close;
    label = document.createElement("span");
    const ext = document.createElement("button"); ext.className = "ext"; ext.textContent = T("Open in a tab");
    ext.title = T("For a page that stays blank here");
    ext.onclick = () => { if (current) window.open(current, "_blank"); };
    bar.append(back, label, ext); layer.appendChild(bar); document.body.appendChild(layer);
    window.addEventListener("popstate", () => { pushed = false; hide(); });
  }
  function hide() { if (layer) layer.style.display = "none"; current = null; }
  function close() { if (pushed) { pushed = false; history.back(); } else hide(); }    // the popstate hides it
  function open(b) {
    if (b.tab) { window.open(b.url, "stagerig-bookmark-" + b.url); return; }
    build();
    let f = frames.get(b.url);
    if (!f) {
      f = document.createElement("iframe"); f.src = b.url; f.setAttribute("allow", "fullscreen; autoplay");
      frames.set(b.url, f); layer.appendChild(f);
    }
    frames.forEach(x => { x.style.display = x === f ? "block" : "none"; });
    current = b.url;
    label.textContent = b.name;
    layer.style.display = "block";
    if (!pushed) { history.pushState({ bookmark: 1 }, ""); pushed = true; }
  }
  function render(host, list) {
    if (!host) return;
    list = list || [];
    const k = JSON.stringify(list);
    if (k === key) return;
    key = k;
    host.replaceChildren(...list.map(b => {
      const x = document.createElement("button"); x.className = "bmBtn"; x.textContent = b.name; x.title = b.url;
      x.onclick = () => open(b); return x;
    }));
    // A page no longer bookmarked is let go.
    for (const [u, f] of [...frames]) if (!list.some(b => b.url === u && !b.tab)) { if (current === u) close(); f.remove(); frames.delete(u); }
  }
  return { render };
})();
)JS"

// The page. Kept in one string so the app is a single binary with nothing to install.
// Big touch targets, current program first: this is read at arm's length on a stand.
static const char* kIndexHtml = R"HTML(<!DOCTYPE html>
<html lang="en"><head>
<meta charset="utf-8">
<meta name="viewport" content="width=device-width,initial-scale=1,viewport-fit=cover">
<meta name="theme-color" content="#000712">
<meta name="mobile-web-app-capable" content="yes">
<meta name="apple-mobile-web-app-capable" content="yes">
<meta name="apple-mobile-web-app-status-bar-style" content="black-translucent">
<link rel="icon" type="image/png" sizes="32x32" href="/icon-32.png">
<link rel="icon" type="image/png" sizes="192x192" href="/icon-192.png">
<link rel="apple-touch-icon" href="/icon-192.png">
<link rel="manifest" href="/manifest.webmanifest">
<title>StageRig</title>
<style>
  /* The page's colours, by job. One look for "on" everywhere: the accent. */
  /* StageRig's colours, from its wallpaper and colour guide, as the desktop uses them (Theme.h):
     a stage nearly black, lit in blue and amber. Blue for what you work; amber for what is live now. */
  :root { --bg:#000712; --panel:#001025; --row:#0d1c33; --raise:#00224b; --line:#10233d; --border:#1a3555;
          --accent:#0087fc; --on-accent:#000712; --text:#faf4eb; --dim:#9aa9bc; --faint:#5d7391;
          --amber:#f08a14; --on-amber:#000712; --gold:#cea04a;
          --ok:#2fbf71; --on-ok:#06180d; --warn:#e0a030; --on-warn:#1a1204; --danger:#c4363c; --note:#cea04a; --track:#2a4a75;
          --glow-a:#0087fc3d; --glow-b:#f08a1433; }
  /*LOOK*/
  * { box-sizing:border-box; -webkit-tap-highlight-color:transparent; }
  body { margin:0; background:radial-gradient(700px 360px at 12% -140px, var(--glow-a), transparent 70%) no-repeat, radial-gradient(700px 360px at 88% -140px, var(--glow-b), transparent 70%) no-repeat, var(--bg); color:var(--text); font:16px/1.4 system-ui,sans-serif;
         padding:env(safe-area-inset-top) env(safe-area-inset-right) env(safe-area-inset-bottom) env(safe-area-inset-left); }
  header { display:flex; align-items:center; gap:12px; padding:12px 16px; background:linear-gradient(var(--row), var(--panel)); border-bottom:1px solid var(--line); position:sticky; top:0; z-index:2; }
  header h1 { font-size:15px; margin:0; flex:1; min-width:0; color:var(--dim); font-weight:600; letter-spacing:.06em; }
  /* The title is the setup's name, and the way to its file: save it, open another. */
  #setupBtn { font:inherit; color:inherit; letter-spacing:inherit; background:none; border:0; padding:8px 0; max-width:100%;
              display:flex; align-items:baseline; gap:5px; text-align:left; }
  #setupBtn span { overflow:hidden; text-overflow:ellipsis; white-space:nowrap; min-width:0; }
  #setupBtn::after { content:"\25BE"; color:var(--amber); flex:none; }
  @media (max-width:480px) { header { gap:8px; padding:12px; } #tap i { display:none; } }
  /* A phone: the bookmarks get a row of their own under the name, scrolled
     sideways when there are many, rather than squeezing the name out. */
  @media (max-width:640px) { header { flex-wrap:wrap; row-gap:8px; }
                             header #bmHost { order:3; flex:1 0 100%; flex-wrap:nowrap; overflow-x:auto; } }
  .dlg { display:none; position:fixed; inset:0; z-index:5; background:rgba(0,0,0,.6); align-items:flex-start; justify-content:center; padding:60px 14px 14px; }
  .dlg .box { background:var(--panel); border-radius:14px; width:100%; max-width:460px; max-height:calc(100vh - 80px); overflow:auto; padding:16px; scrollbar-color:var(--border) transparent; }
  .dlg h2 { font-size:12px; color:var(--dim); letter-spacing:.08em; margin:0 0 4px; }
  .dlg .cur { font-size:19px; font-weight:700; margin:0 0 12px; overflow-wrap:anywhere; }
  .dlg .acts { display:flex; gap:8px; margin-bottom:16px; }
  .dlg .acts button { flex:1; border:0; border-radius:10px; padding:14px 8px; font-size:16px; font-weight:700; background:var(--row); color:var(--text); }
  .dlg .acts button.go { background:var(--accent); color:var(--on-accent); }
  .dlg .acts button:disabled { opacity:.4; }
  .dlg .list { background:var(--row); border-radius:12px; overflow:hidden; }
  .dlg .list:empty { display:none; }
  .dlg .file { display:flex; align-items:baseline; gap:10px; width:100%; text-align:left; border:0; border-top:1px solid var(--line); background:none; color:var(--text);
                 padding:14px 14px; font-size:16px; }
  .dlg .list > .file:first-child, .dlg .ghead + .file { border-top:0; }
  .dlg .file b { flex:1; font-weight:500; overflow-wrap:anywhere; }
  .dlg .file i { font-style:normal; color:var(--dim); font-size:12px; white-space:nowrap; }
  .dlg .file.on { background:color-mix(in srgb, var(--accent) 12%, transparent); box-shadow:inset 4px 0 0 var(--accent); }
  .dlg .file.on b { color:var(--accent); font-weight:700; }
  .dlg .ghead { color:var(--dim); font-size:11px; font-weight:700; letter-spacing:.06em; text-transform:uppercase; padding:14px 14px 6px; background:var(--panel); }
  .dlg .list > .ghead:first-child { padding-top:4px; }
  .dlg .bmHead { margin-top:22px; }
  .dlg .bmAbout { margin:0 0 10px; }
  .dlg .bmRow { display:flex; align-items:center; gap:8px; border-top:1px solid var(--line); padding:8px 8px 8px 14px; }
  .dlg .bmRow:first-child { border-top:0; }
  .dlg .bmRow .who { flex:1; min-width:0; text-align:left; background:none; border:0; color:var(--text); padding:6px 0; }
  .dlg .bmRow .who b { display:block; font-size:16px; font-weight:600; overflow-wrap:anywhere; }
  .dlg .bmRow .who i { display:block; font-style:normal; color:var(--dim); font-size:12px; overflow-wrap:anywhere; }
  .dlg .bmRow button.mini { flex:none; border:0; border-radius:8px; background:var(--bg); color:var(--text); padding:10px 12px; font-size:14px; font-weight:700; }
  .dlg .bmForm { margin-top:10px; }
  .dlg .bmTab { display:flex; gap:8px; align-items:center; color:var(--dim); font-size:14px; margin:2px 0 12px; }
  .dlg .file.grp i { font-size:14px; }
  .dlg .file.out { color:var(--dim); }
  .dlg .file.out b { font-weight:400; }
  .dlg .where { color:var(--dim); font-size:12px; margin:0 0 8px; overflow-wrap:anywhere; }
  .dlg .where:empty { display:none; }
  .dlg .note { color:var(--dim); font-size:13px; margin:10px 0 0; }
  .dlg .file { flex-wrap:wrap; }
  .dlg .file small { flex-basis:100%; color:var(--dim); font-size:12px; font-weight:400; margin-top:2px; }
  .dlg .sndtop { display:flex; gap:8px; align-items:flex-start; }
  .dlg .sndtop .find { flex:1; }
  .dlg #sndFav { flex:none; padding:11px 12px; border-radius:10px; border:1px solid var(--border); background:var(--bg); color:var(--dim); font-size:15px; }
  .dlg #sndFav.on { color:#f5b301; border-color:#f5b301; background:color-mix(in srgb, #f5b301 15%, transparent); }
  .dlg .file .star { flex:none; align-self:center; font-style:normal; font-size:22px; line-height:1; padding:2px 4px 2px 10px; color:var(--dim); opacity:.45; }
  .dlg .file .star.lit { color:#f5b301; opacity:1; }
  .dlg .find { width:100%; font-size:16px; padding:11px 12px; border-radius:10px; border:1px solid var(--border); background:var(--bg); color:var(--text); margin-bottom:8px; }
  .dlg .head { display:flex; align-items:center; gap:10px; margin-bottom:10px; }
  .dlg .head .cur { flex:1; margin:0; }
  .dlg .head button { border:0; border-radius:10px; padding:11px 16px; font-size:15px; font-weight:700; background:var(--row); color:var(--text); }
  #panic { background:linear-gradient(#e2474e, #b92b32); box-shadow:0 2px 12px #c4363c66; color:var(--text); border:0; border-radius:8px; padding:10px 16px; font-weight:800; font-size:14px; letter-spacing:.04em; }
  .input { margin:14px 12px 22px; }
  /* Each keyboard has a colour of its own (--accent, set on its .input): its
     number, its program in play, its sliders and buttons all wear it, so the
     eye knows whose controls a thumb is on. color-mix is the newer browsers'
     way to a tint; the plain colour before it is what an old tablet gets. */
  .now { background:var(--panel); background:linear-gradient(115deg, color-mix(in srgb, var(--accent) 24%, var(--panel)), var(--panel) 60%);
         border-left:5px solid var(--accent); border-radius:14px; padding:16px 18px; margin-bottom:10px; }
  .now .name { font-size:12px; color:var(--accent); letter-spacing:.14em; font-weight:800; }
  .now .prog { display:flex; align-items:baseline; gap:12px; margin-top:4px; }
  .now .num { font-size:46px; line-height:1; font-weight:800; color:var(--accent); font-variant-numeric:tabular-nums;
              text-shadow:0 0 24px color-mix(in srgb, var(--accent) 50%, transparent); }
  .now .title { font-size:22px; font-weight:700; overflow:hidden; text-overflow:ellipsis; white-space:nowrap;
                flex:1; min-width:0; }
  /* The plugin's interface, reachable from the header rather than from the slot
     rows further down: this is the one you want mid-set. Pushed to the right so
     it never crowds the program name, which is what the eye comes here for. */
  .now .gui { margin-left:auto; flex:none; background:var(--row); color:var(--text); border:0;
              border-radius:10px; padding:10px 16px; font-size:13px; font-weight:800;
              letter-spacing:.04em; align-self:center; }
  .now .gui:active { background:var(--accent); color:var(--on-accent); }
  .now .gui:disabled { opacity:.6; }
  .now .title { font-size:26px; font-weight:800; }
  .now .gui { background:var(--raise); border:1px solid var(--border); }
  /* Panel folds the keyboard's front panel away, so four keyboards fit on one
     screen; lit while the panel shows. Big enough to hit while playing. */
  .now .fold + .gui { margin-left:8px; }
  .now .gui.fold.on { background:var(--accent); color:var(--on-accent); border-color:var(--accent); }
  .now .gui.mute { margin-left:8px; }
  .now .gui.mute.on { background:#b3261e; color:#fff; border-color:#b3261e; }
  /* The sound's instruments, each a switch: lit is playing, dim is off. Big
     enough to hit while playing; a tap changes what plays now, not the sound. */
  .layers { display:flex; flex-wrap:wrap; gap:8px; margin-top:12px; }
  .layers button { font:inherit; font-size:15px; font-weight:800; padding:12px 18px; min-width:96px; border-radius:10px;
                   border:2px solid var(--accent); background:var(--accent); color:var(--on-accent); }
  .layers button.off { background:transparent; color:var(--dim); border-color:var(--border); opacity:.75; text-decoration:line-through; }
  /* An audio input's meter: two bars on a dB scale, and a clip mark that stays
     lit a moment, so a hot microphone is seen from the stand. */
  .meter { display:flex; align-items:center; gap:6px; margin-top:10px; }
  .meter .bars { flex:1; display:flex; flex-direction:column; gap:3px; }
  .meter i { display:block; height:6px; background:var(--bg); border-radius:3px; overflow:hidden; }
  .meter i span { display:block; height:100%; width:0; border-radius:3px;
                  background:linear-gradient(to right, #4fb86a 0 80%, var(--note) 80% 95%, #e04a4a 95%); background-size:100% 100%; }
  .meter b { flex:none; width:10px; height:15px; border-radius:3px; background:var(--border); }
  .meter.clip b { background:#ff3b3b; }
  /* The output's level: two thin lines along the bottom of the top bar, in
     every view and taking no room. All red for a moment when it clips. */
  .dlg .mine { display:flex; flex-wrap:wrap; gap:8px 18px; margin:0 0 12px; }
  .dlg .mine label { display:flex; gap:8px; align-items:center; font-size:15px; }
  .outlvl { position:absolute; left:0; right:0; bottom:0; height:7px; display:none; flex-direction:column; gap:1px; pointer-events:none; }
  .outlvl.on { display:flex; }
  .outlvl i { display:block; flex:1; background:var(--bg); overflow:hidden; }
  .outlvl i span { display:block; height:100%; width:0;
                   background:linear-gradient(to right, #4fb86a 0 80%, var(--note) 80% 95%, #e04a4a 95%); background-size:100% 100%; }
  .outlvl.clip i span { background:#ff3b3b; }

  /* Choosing between the instruments of a split. A sheet, not a dropdown: this
     is hit with a thumb on a stand. */
  .sheet { position:fixed; inset:0; background:#000a; display:flex; align-items:flex-end;
           justify-content:center; z-index:10; padding:16px;
           padding-bottom:calc(16px + env(safe-area-inset-bottom)); }
  .sheet .card { background:var(--panel); border-radius:16px; padding:14px; width:100%;
                 max-width:420px; display:flex; flex-direction:column; gap:8px;
                 max-height:100%; overflow-y:auto; overscroll-behavior:contain;
                 scrollbar-width:thin; scrollbar-color:var(--border) transparent; }
  .sheet .sheet-title { color:var(--dim); font-size:12px; font-weight:700;
                        letter-spacing:.08em; text-transform:uppercase; padding:4px 4px 6px; }
  .sheet button { background:var(--row); color:var(--text); border:0; border-radius:12px;
                  padding:16px; font-size:16px; font-weight:700; text-align:left; }
  .sheet button.cancel { background:none; color:var(--dim); text-align:center; font-size:15px; }
  .sheet .part { display:flex; align-items:center; gap:8px; background:var(--row); border-radius:12px; padding:10px 12px; }
  .sheet .part .who { flex:1; min-width:0; }
  .sheet .part .who b { display:block; font-size:16px; }
  .sheet .part .who span { display:block; color:var(--dim); font-size:13px; white-space:nowrap; overflow:hidden; text-overflow:ellipsis; }
  .sheet .part button { flex:none; padding:10px 14px; font-size:14px; background:var(--bg); }
  .sheet .part button.on { background:var(--danger); }
  .sheet .part.muted .who { opacity:.45; }
  .loading { color:var(--note); font-size:14px; }
  .grid { display:grid; grid-template-columns:repeat(auto-fill,minmax(150px,1fr)); gap:8px; }
  button.p { background:var(--row); color:var(--text); border:0; border-radius:10px; padding:14px 12px; text-align:left;
             font-size:15px; display:flex; gap:10px; align-items:baseline; min-height:56px; }
  button.p .n { color:var(--dim); font-variant-numeric:tabular-nums; font-weight:700; font-size:13px; }
  button.p.on { background:var(--accent); background:linear-gradient(160deg, color-mix(in srgb, var(--accent) 78%, var(--text)), var(--accent));
                box-shadow:0 4px 18px color-mix(in srgb, var(--accent) 42%, transparent); color:var(--on-accent); font-weight:700; }
  button.p:active { transform:scale(.97); }
  button.p.on .n { color:var(--on-accent); }
  .knobs { padding:0; }
  .knobs:empty { display:none; }
  /* The instrument in play: its name, its sound, its buttons and its knobs in one card. */
  .kslot { margin-top:10px; background:var(--panel); border-radius:14px; padding:12px 16px 14px;
           border-top:2px solid var(--accent); border-top-color:color-mix(in srgb, var(--accent) 60%, transparent); }
  .kname { color:var(--text); font-size:16px; font-weight:800; margin:0 0 10px; }
  /* A knob is its whole name over its slider, and as many side by side as the
     screen has room for: one row each was a name cut to a few letters beside
     a slider the width of a tablet. */
  .kgrid { display:grid; grid-template-columns:repeat(auto-fill,minmax(160px,1fr)); gap:4px 22px; }
  .kgrid .kgroup { grid-column:1/-1; color:var(--dim); font:inherit; font-size:11px; font-weight:800; letter-spacing:.1em; text-transform:uppercase; margin:12px 0 2px;
                   background:none; border:0; padding:8px 0; text-align:left; cursor:pointer; }
  .kgrid .kgroup.warn { color:var(--accent); }
  .knob { display:grid; grid-template-columns:1fr auto; grid-template-areas:"n v" "s s"; align-items:end; gap:0 10px; padding:6px 0 2px; min-width:0; }
  .knob .kn { grid-area:n; color:var(--text); font-size:14px; font-weight:600; line-height:1.2; overflow-wrap:anywhere;
              display:-webkit-box; -webkit-line-clamp:2; -webkit-box-orient:vertical; overflow:hidden; }
  .knob .kv { grid-area:v; color:var(--accent); font-size:13px; font-weight:700; text-align:right; font-variant-numeric:tabular-nums; white-space:nowrap; }
  .knob input[type=range], .knob .ksw { grid-area:s; }
  .knob.off { opacity:.4; }
  /* The instrument's buttons: on or off, each big enough for a thumb, above the knobs. */
  .kbtns { display:flex; flex-wrap:wrap; gap:8px; margin:6px 0 10px; }
  .kbtns button { font:inherit; font-size:15px; font-weight:600; padding:12px 14px; min-width:96px; border-radius:10px;
                  border:1px solid var(--border); background:var(--raise); color:var(--text); }
  .kbtns button.on { background:var(--accent); border-color:var(--accent); color:var(--on-accent); }
  .knob .ksw { font:inherit; font-size:15px; font-weight:600; padding:6px 0; margin:3px 0; border-radius:8px; border:1px solid var(--border); background:var(--raise); color:var(--text); width:100%; }
  .knob .ksw.on { background:var(--accent); border-color:var(--accent); color:var(--on-accent); }
  .kname { display:flex; align-items:center; gap:8px; flex-wrap:wrap; }
  .kinst { font:inherit; font-size:13px; text-transform:none; letter-spacing:0; padding:9px 14px; border-radius:8px; border:1px solid var(--border); background:var(--raise); color:var(--text); }
  .kinst.on { background:var(--accent); border-color:var(--accent); color:var(--on-accent); }
  .kinst:disabled { opacity:.4; }
  .kinst.snd { border-radius:999px; padding:9px 16px; font-weight:800; color:var(--accent); border-color:var(--accent);
               background:var(--raise); background:color-mix(in srgb, var(--accent) 16%, var(--raise)); }
  .kinst.snd { max-width:100%; overflow:hidden; text-overflow:ellipsis; white-space:nowrap; }
  .kinst.snd:active { background:var(--accent); color:var(--on-accent); }
  .kpage { margin-left:auto; display:flex; align-items:center; gap:6px; font-size:13px; font-weight:600; color:var(--dim); }
  .kpage button { font:inherit; font-size:15px; padding:8px 16px; border-radius:8px; border:1px solid var(--border); background:var(--raise); color:var(--text); }
  .kpage button:disabled { opacity:.3; }
  /* A slider drawn for a thumb: a thick track filled to where it is (--p, kept
     by the script), and a thumb that can be found without looking twice. */
  .knob input[type=range] { -webkit-appearance:none; appearance:none; width:100%; height:36px; margin:0; background:none; touch-action:pan-y; --p:0%; }
  .knob input[type=range]::-webkit-slider-runnable-track { height:10px; border-radius:5px; background:linear-gradient(to right, var(--accent) var(--p), var(--raise) var(--p)); }
  .knob input[type=range]::-moz-range-track { height:10px; border-radius:5px; background:var(--raise); }
  .knob input[type=range]::-moz-range-progress { height:10px; border-radius:5px; background:var(--accent); }
  .knob input[type=range]::-webkit-slider-thumb { -webkit-appearance:none; width:24px; height:24px; margin-top:-7px; border-radius:50%; background:var(--text); border:0;
                                                   box-shadow:0 0 0 4px var(--accent), 0 2px 6px #0009; box-shadow:0 0 0 4px color-mix(in srgb, var(--accent) 45%, transparent), 0 2px 6px #0009; }
  .knob input[type=range]::-moz-range-thumb { width:24px; height:24px; border-radius:50%; background:var(--text); border:0;
                                              box-shadow:0 0 0 4px var(--accent), 0 2px 6px #0009; box-shadow:0 0 0 4px color-mix(in srgb, var(--accent) 45%, transparent), 0 2px 6px #0009; }
  .knob input[type=range]:disabled { opacity:.5; }
  /* Tempo lives in the header beside PANIC: it is worth a glance and a tap, not
     a band across the top of the screen. */
  .hdr { display:flex; align-items:center; gap:8px; }
  .hdr .bpm { font-size:15px; font-weight:800; color:var(--amber);
              font-variant-numeric:tabular-nums; white-space:nowrap; }
  .hdr .bpm i { font-size:10px; color:var(--dim); font-style:normal; font-weight:600; margin-left:2px; }
  #tap { background:var(--row); color:var(--text); border:0; border-radius:8px;
         padding:9px 14px; font-size:13px; font-weight:800; letter-spacing:.04em; }
  #tap:active { background:var(--accent); color:var(--on-accent); }

  /* Tabs: the set list is what you look at during a gig, the programs are
     what you look at while building one. */
  .tabs { display:flex; margin:10px 12px 0; padding:4px; background:var(--panel); border-radius:12px; }
  .tabs button { flex:1; background:none; color:var(--dim); border:0; border-radius:9px;
                 padding:11px; font-size:14px; font-weight:800; letter-spacing:.04em; }
  .tabs button.on { background:var(--raise); color:var(--text); box-shadow:inset 0 -3px 0 var(--amber); }
  #controls { padding:8px 12px 24px; }
  /* The mixer: a desk. Strips side by side, each upright as on a console, the
     page moved sideways by everything but the faders and knobs themselves. */
  #mixer { padding:8px 12px 10px; }
  #desk { display:flex; gap:12px; overflow-x:auto; scrollbar-width:thin; scrollbar-color:var(--border) transparent; padding-bottom:6px; box-sizing:border-box; -webkit-overflow-scrolling:touch; }
  #desk .grp { flex:none; display:flex; flex-direction:column; min-height:0; }
  #desk h3 { margin:0 0 5px; padding:6px 9px; border-radius:8px; background:var(--panel); font-size:13px; color:var(--text); white-space:nowrap; overflow:hidden; text-overflow:ellipsis; width:0; min-width:100%; box-sizing:border-box; flex:none; }
  #desk .row { display:flex; gap:5px; flex:1; min-height:0; }
  #desk .st { width:108px; box-sizing:border-box; flex:none; display:flex; flex-direction:column; gap:6px; padding:6px 7px; border-radius:10px; background:var(--panel); border-top:3px solid transparent; }
  #desk .st.lead { background:var(--row); }
  #desk .nm { font-size:14px; font-weight:700; line-height:1.2; height:2.4em; text-align:center; overflow:hidden; overflow-wrap:anywhere; }
  #desk button { background:var(--raise); color:var(--text); border:0; border-radius:8px; padding:8px 2px; font-size:12px; font-weight:700; width:100%; overflow:hidden; text-overflow:ellipsis; white-space:nowrap; }
  #desk .cap { font-size:10px; font-weight:800; letter-spacing:.06em; color:var(--dim); margin:2px 0 -3px; }
  #desk .cap i { display:block; font-style:normal; font-weight:400; letter-spacing:0; }
  #desk .fx { text-align:left; padding:8px 5px; color:var(--dim); }
  #desk .fx::before { content:""; display:inline-block; width:8px; height:8px; border-radius:50%; margin-right:5px; border:1px solid var(--dim); }
  #desk .fx.lit { color:var(--text); }
  #desk .kind { font-size:11px; line-height:1.2; color:var(--dim); text-align:center; overflow:hidden; }
  #desk .kind.shares { color:var(--amber); }
  #desk .fx.lit::before { background:var(--accent); }
  #desk .kn { display:flex; align-items:center; gap:5px; }
  #desk .kn.none div { white-space:normal; line-height:1.2; padding:3px 0; }
  #desk .kn svg { width:38px; height:38px; flex:none; touch-action:none; cursor:ns-resize; }
  #desk .kn div { min-width:0; font-size:11px; line-height:1.3; color:var(--dim); overflow:hidden; }
  #desk .kn div b { display:block; font-size:12px; color:var(--text); overflow:hidden; text-overflow:ellipsis; white-space:nowrap; }
  #desk .st > * { flex:none; }
  #desk .tops { display:none; flex-direction:column; gap:6px; flex:1 1 0; min-height:0; overflow-y:auto; overflow-x:hidden; }
  #desk .tops > * { flex:none; }
  #desk.knobs .tops { display:flex; }
  #desk.knobs .fd, #desk.knobs .db { display:none; }
  #desk.whole .tops { display:flex; }
  #desk.whole .fd { display:flex; flex:0 0 38%; } #desk.whole .db { display:block; }
  #desk .slot { height:32px; }
  #desk .fd { display:flex; justify-content:center; gap:7px; flex:1 1 0; min-height:120px; }
  #desk .tr { position:relative; width:46px; touch-action:none; cursor:ns-resize; }
  #desk .tr::before { content:""; position:absolute; left:50%; top:16px; bottom:16px; width:6px; margin-left:-3px; border-radius:3px; background:var(--bg); }
  #desk .tr u { position:absolute; left:6px; right:6px; height:1px; background:var(--dim); opacity:.6; }
  #desk .tr s { position:absolute; left:0; right:0; height:32px; margin-bottom:-16px; border-radius:7px; background:var(--raise); border:1px solid var(--dim); box-shadow:0 2px 6px rgba(0,0,0,.5); }
  #desk .tr s::after { content:""; position:absolute; left:5px; right:5px; top:50%; height:3px; margin-top:-1.5px; border-radius:2px; background:var(--amber); }
  #desk .mt { position:relative; width:12px; margin:16px 0; background:var(--bg); border-radius:3px; overflow:hidden; }
  #desk .mt i { position:absolute; left:0; right:0; bottom:0; height:0; background:var(--accent); }
  #desk .mt i.hot { background:var(--amber); }
  #desk .mt i.clip { background:#e5484d; }
  #desk .mt b { position:absolute; left:0; right:0; height:3px; background:var(--text); display:none; }
  #desk .mt.clipped { box-shadow:0 0 0 2px #e5484d; }
  #desk .db { font-size:13px; text-align:center; font-variant-numeric:tabular-nums; }
  #desk .pair { display:grid; grid-template-columns:1fr 1fr; gap:4px; min-height:36px; }
  #desk .pair button { padding:10px 0; }
  #desk .to { min-height:36px; line-height:36px; font-size:12px; text-align:center; color:var(--dim); white-space:nowrap; overflow:hidden; text-overflow:ellipsis; }
  #desk .pair button:only-child { grid-column:1 / 3; }
  #desk .on { color:var(--dim); }
  #desk .on.lit { background:var(--accent); color:var(--on-accent); }
  #desk .on.muted { background:#e5484d; color:#fff; }
  #desk .on.solo { background:var(--amber); color:var(--on-amber); }
  #mixsay { font-size:14px; color:var(--dim); }
  #mixfb { display:flex; flex-direction:column; gap:8px; margin-bottom:8px; }
  #mixfb .bar { display:flex; gap:8px; overflow-x:auto; scrollbar-width:none; }
  #mixfb .bar::-webkit-scrollbar { display:none; }
  #mixfb:empty { display:none; }
  #mixfb button { flex:none; white-space:nowrap; background:var(--row); color:var(--text); border:0; border-radius:8px; padding:10px 14px; font-size:14px; font-weight:800; }
  #mixfb button.lit { background:var(--accent); color:var(--on-accent); }
  #mixfb button.ring { background:#e5484d; color:#fff; }
  #mixfb button.cut { color:var(--dim); font-weight:700; }
  #tunNote { font-size:96px; font-weight:800; text-align:center; color:var(--amber); line-height:1.1; margin:6px 0 10px; }
  #tunNote.ok { color:#3fca6b; }
  #tunScale { position:relative; height:44px; background:var(--row); border-radius:8px; margin:0 0 8px; }
  #tunScale i { position:absolute; left:50%; top:0; bottom:0; width:2px; background:var(--dim); }
  #tunScale b { position:absolute; top:4px; bottom:4px; width:6px; margin-left:-3px; border-radius:3px; background:var(--amber); left:50%; display:none; }
  #tunScale b.ok { background:#3fca6b; }
  /* Lists -- the controls, a plugin's sounds, the setup files -- are one panel
     per group with hairlines between rows, not a stack of separate boxes. */
  #controls .csec { background:var(--panel); border-radius:14px; margin-top:14px; overflow:hidden; }
  #controls .cname { color:var(--dim); font-size:11px; font-weight:700; letter-spacing:.06em; text-transform:uppercase; padding:12px 16px 8px; }
  #controls .crow { display:grid; grid-template-columns:1fr auto; gap:12px; padding:13px 16px; border-top:1px solid var(--line); font-size:15px; }
  #controls .crow .what { color:var(--accent); font-weight:600; text-align:right; }
  #controls .crow.unset { color:var(--dim); }
  #controls .crow.unset .what { color:var(--faint); font-weight:400; }
  #controls .crow:not(.unset):not(button) { box-shadow:inset 4px 0 0 var(--accent); font-weight:600; }
  #controls button.crow { width:100%; background:none; border-left:0; border-right:0; border-bottom:0; color:var(--dim); font:inherit; font-size:15px; text-align:left; }
  #controls button.crow .what { color:var(--dim); font-weight:400; }
  #controls .hint { color:var(--dim); font-size:12px; margin:12px 4px 0; }

  /* The set list. The current song is the thing you must be able to read at a
     glance from a stand, so it is the one that is big. */
  .setwrap { margin:10px 12px 22px; }
  /* The backing track of the song in play. One word says what it is doing --
     STOPPED, COUNT-IN, PLAYING, REPEATING -- in that state's colour, beside
     the song's name; the big button says what a tap will do; the bar shows
     where it is among its sections. Nothing moves while it plays: a button
     that shifts under a finger mid-song is the wrong one pressed. */
  .transport { background:var(--panel); border-radius:12px; padding:10px 12px; margin-bottom:10px;
               border-left:6px solid var(--track); }
  .transport.playing  { border-left-color:var(--ok); }
  .transport.counting, .transport.vamping { border-left-color:var(--warn); }
  .transport .trow { display:flex; align-items:center; gap:12px; }
  .transport button { flex:none; border:0; border-radius:10px; padding:12px 18px; font-size:16px; font-weight:800;
                      background:var(--row); color:var(--text); }
  .transport button.play { min-width:118px; padding:16px 18px; font-size:18px; background:var(--ok); color:var(--on-ok); }
  .transport button.play.running { background:var(--danger); color:var(--text); }
  .transport button.play:disabled { opacity:.4; }
  .transport button.vampgo { background:var(--warn); color:var(--on-warn); }
  .transport button.click { font-weight:700; color:var(--dim); }
  .transport button.click.on { color:var(--text); box-shadow:inset 0 0 0 2px var(--ok); }
  .transport button.parts { font-weight:700; }
  .transport .tt { flex:1; min-width:0; font-variant-numeric:tabular-nums; }
  .transport .tstate { display:flex; align-items:baseline; gap:8px; white-space:nowrap; overflow:hidden; }
  .transport .tstate b { font-size:12px; letter-spacing:.1em; color:var(--dim); flex:none; }
  .transport.playing .tstate b { color:var(--ok); }
  .transport.counting .tstate b, .transport.vamping .tstate b { color:var(--warn); }
  .transport .tsong { font-size:17px; font-weight:800; color:var(--text); overflow:hidden; text-overflow:ellipsis; }
  .transport .tpos { font-size:15px; color:var(--dim); margin-top:2px; white-space:nowrap; overflow:hidden; text-overflow:ellipsis; }
  .transport .tpos em { font-style:normal; color:var(--warn); font-weight:700; }
  .tbar { position:relative; height:8px; background:var(--row); border-radius:4px; margin-top:10px; overflow:hidden; }
  .tbar .fill { position:absolute; left:0; top:0; bottom:0; background:var(--track); }
  .transport.playing .tbar .fill { background:var(--ok); }
  .transport.vamping .tbar .fill { background:var(--warn); }
  .tbar .tick { position:absolute; top:0; bottom:0; width:2px; background:var(--panel); }
  .tbar .tick.next { background:var(--warn); width:3px; }
  .sections { display:flex; flex-wrap:wrap; gap:8px; margin:0 0 6px; }
  .sections button { background:var(--row); color:var(--text); border:2px solid transparent; border-radius:10px;
                     padding:10px 14px; font-size:15px; font-weight:700; }
  .sections button.past { color:var(--dim); }
  .sections button.cue { border-color:var(--text); }
  .sections button.on { background:var(--ok); color:var(--on-ok); }
  .sections button.on.vamp { background:var(--warn); color:var(--on-warn); }
  .sections button.queued { border-color:var(--warn); }
  .sections button.go { background:var(--row); border-color:var(--accent); }
  .sections-help { color:var(--dim); font-size:13px; padding:0 4px 12px; }
  .setpick { display:flex; flex-wrap:wrap; gap:8px; margin-bottom:12px; }
  .setpick button { background:var(--row); color:var(--dim); border:0; border-radius:999px;
                    padding:10px 18px; font-size:13px; font-weight:700; }
  .setpick button.on { background:var(--amber); color:var(--on-amber); }

  .song { display:flex; align-items:baseline; gap:12px; background:var(--panel);
          border-radius:12px; padding:14px 16px; margin-bottom:8px; width:100%;
          border:0; text-align:left; color:var(--text); }
  .song .n { color:var(--dim); font-variant-numeric:tabular-nums; font-weight:700;
             font-size:14px; min-width:24px; }
  /* Two lines for a long title before it is cut: on a phone one line holds four words. */
  .song .t { font-size:18px; font-weight:700; flex:1; overflow:hidden;
             display:-webkit-box; -webkit-line-clamp:2; -webkit-box-orient:vertical; }
  .song .bpm { color:var(--dim); font-size:13px; font-weight:700; }

  /* The one you are on. */
  .song.on { background:var(--amber); background:linear-gradient(135deg, color-mix(in srgb, var(--amber) 72%, #fff), var(--amber)); box-shadow:0 6px 26px color-mix(in srgb, var(--amber) 33%, transparent); color:var(--on-amber); padding:18px 16px; }
  .song.on .n, .song.on .bpm { color:var(--on-accent); }
  .song.on .t { font-size:26px; font-weight:800; }
  .song.on .parts { color:var(--on-accent); }
  .find { width:100%; box-sizing:border-box; margin:0 0 12px; padding:14px 16px;
          font-size:16px; border-radius:12px; border:1px solid var(--border);
          background:var(--panel); color:var(--text); }
  .find:focus { outline:none; border-color:var(--accent); }
  .findrow { display:flex; gap:8px; align-items:stretch; margin-bottom:12px; }
  .findrow .find { margin:0; flex:1; }
  .findrow .editmode { flex:0 0 auto; background:var(--row); color:var(--dim); border:1px solid var(--border);
                       border-radius:12px; padding:0 18px; font-size:15px; font-weight:700; }
  .findrow .editmode.on { background:var(--accent); color:var(--on-accent); border-color:var(--accent); }
  .setpick button.new { border:1px dashed var(--border); background:none; }
  .editbar { display:flex; gap:8px; margin-bottom:12px; }
  .editbar button { flex:1; background:var(--row); color:var(--text); border:0; border-radius:12px; padding:12px; font-size:15px; font-weight:700; }
  .song .ctl { display:flex; gap:6px; flex:0 0 auto; align-self:center; }
  .song .ctl span { padding:10px 14px; border-radius:10px; background:var(--raise); color:var(--text); font-size:15px; font-weight:700; }
  .song .ctl span.off { opacity:.3; }
  .song.on .ctl span { background:var(--on-accent); color:var(--text); }
  .otherhead { color:var(--dim); font-size:11px; font-weight:800; letter-spacing:.1em;
               margin:18px 0 8px; }
  .parts { font-size:13px; color:var(--dim); margin-top:4px; }
  .parts b { font-weight:700; }
  .song.on .parts b { color:inherit !important; }
  .notes { font-size:14px; color:var(--note); margin-top:4px; font-style:italic; }
  .notes .key { font-style:normal; font-weight:700; padding:3px 9px; border-radius:8px; background:color-mix(in srgb, var(--gold) 13%, transparent);
                border:1px solid color-mix(in srgb, var(--gold) 40%, transparent); cursor:pointer; }
  .song.on .notes .key { background:color-mix(in srgb, var(--on-amber) 10%, transparent); border-color:color-mix(in srgb, var(--on-amber) 40%, transparent); }
  .sheet .keys { display:grid; grid-template-columns:repeat(7, 1fr); gap:6px; }
  .sheet .keys button { padding:12px 6px; text-align:center; font-size:15px; }
  .sheet .keys button.none { grid-column: span 2; }
  .sheet .keys button.on { background:var(--accent); color:var(--on-accent); }
  .sheet .scalepick { width:100%; margin-top:6px; padding:12px 40px 12px 14px; font-size:16px; font-weight:700; font-family:inherit;
                      color:var(--text); background:var(--row); border:1px solid var(--border); border-radius:10px; appearance:none;
                      background-image:linear-gradient(45deg, transparent 50%, var(--dim) 50%), linear-gradient(135deg, var(--dim) 50%, transparent 50%);
                      background-position:calc(100% - 20px) 50%, calc(100% - 14px) 50%; background-size:6px 6px; background-repeat:no-repeat; }
  .sheet .scalepick { text-align:left; }
  .sheet .scalepick.open { border-color:var(--accent); background-image:linear-gradient(135deg, transparent 50%, var(--dim) 50%), linear-gradient(45deg, var(--dim) 50%, transparent 50%); }
  .sheet .scalelist { display:flex; flex-direction:column; gap:4px; max-height:240px; overflow-y:auto; overscroll-behavior:contain; margin-top:6px;
                      padding:4px; border:1px solid var(--border); border-radius:10px; scrollbar-width:thin; scrollbar-color:var(--border) transparent; }
  .sheet .scalelist button { text-align:left; padding:12px 14px; font-size:15px; }
  .sheet .scalelist button.on { background:var(--accent); color:var(--on-accent); }
  .sheet .keyhead { color:var(--dim); font-size:11px; font-weight:800; letter-spacing:.1em; margin:14px 0 6px; }
  .sheet .keyhead:first-of-type { margin-top:4px; }
  .sheet .keys button.written { box-shadow:inset 0 0 0 2px var(--dim); }
  .sheet .shiftrow { display:flex; gap:6px; align-items:stretch; margin-top:6px; }
  .sheet .shiftrow button { padding:12px 18px; font-size:18px; font-weight:800; }
  .sheet .shiftrow .amt { flex:1; display:flex; align-items:center; justify-content:center; font-size:16px; font-weight:700; }
  .sheet .shiftrow button.back { font-size:14px; font-weight:700; }
  .sheet .moves { display:grid; grid-template-columns:1fr 1fr; gap:6px; }
  .sheet .moves button { padding:12px 6px; text-align:center; font-size:15px; }
  .sheet .moves button.on { background:var(--accent); color:var(--on-accent); }
  .sheet .keyhint { color:var(--dim); font-size:13px; margin-top:8px; line-height:1.35; }
  .song .chart { margin-left:10px; padding:8px 14px; border-radius:10px; background:var(--raise); color:var(--text);
                 font-size:14px; font-weight:600; flex:0 0 auto; }
  .song.on .chart { background:var(--on-accent); color:var(--text); }
  .song.on .notes { color:var(--on-accent); }
  .songbody { flex:1; min-width:0; }

  /* Step buttons: big, far apart, hard to hit the wrong one. */
  .step { display:flex; gap:10px; margin-top:14px; }
  .step button { flex:1; background:var(--row); color:var(--text); border:0; border-radius:12px;
                 padding:20px; font-size:17px; font-weight:800; letter-spacing:.04em; }
  .step button:active { background:var(--accent); color:var(--on-accent); }
  .step button:disabled { opacity:.35; }
  .step button { border:1px solid var(--border); background:linear-gradient(var(--raise), var(--row)); }

  .empty { color:var(--dim); font-size:15px; padding:20px 4px; line-height:1.5; }

  .groups { display:flex; flex-wrap:wrap; gap:8px; margin:0 0 10px; }
  .groups button { background:var(--row); color:var(--dim); border:0; border-radius:999px;
                   padding:9px 16px; font-size:13px; font-weight:700; letter-spacing:.02em; }
  .groups button.on { background:var(--accent); color:var(--on-accent); }

  #err { display:none; background:var(--danger); padding:10px 16px; font-size:14px; }
  #gate { display:none; align-items:center; justify-content:center; min-height:70vh; padding:20px; }
  #gate form { text-align:center; max-width:320px; width:100%; }
  #gate p { color:var(--dim); font-size:15px; margin:0 0 14px; }
  #gate .hint { font-size:13px; color:var(--note); margin-top:14px; min-height:18px; }
  #code { width:100%; font-size:34px; text-align:center; letter-spacing:.25em; text-transform:uppercase;
          padding:14px; border-radius:12px; border:2px solid var(--border); background:var(--panel); color:var(--text); }
  #code:focus { outline:none; border-color:var(--accent); }
  #gate button { margin-top:14px; width:100%; background:var(--accent); color:var(--on-accent); border:0;
                 border-radius:12px; padding:16px; font-size:17px; font-weight:700; }
</style></head>
<body>
<header>
  <h1><button id="setupBtn" title="Save this setup, or open another" data-trtitle><span id="setupName">STAGERIG</span></button></h1>
  <div class="bms" id="bmHost"></div>
  <div class="hdr">
    <span class="bpm" id="bpm">…<i>bpm</i></span>
    <button id="tap"><span data-tr>TAP</span><i style="font-style:normal"> <span data-tr>TEMPO</span></i></button>
    <button id="panic" data-tr>PANIC</button>
  </div>
  <div class="outlvl" id="outLvl"><i><span></span></i><i><span></span></i></div>
</header>
<div id="err"></div>
<div id="sheet" class="dlg"><div class="box">
  <h2 data-tr>SETUP</h2>
  <p class="cur" id="sheetName"></p>
  <div class="acts"><button class="go" id="sheetSave" data-tr>Save</button><button id="sheetSaveAs" data-tr>Save as...</button><button id="sheetClose" data-tr>Close</button></div>
  <h2 data-tr>THIS TABLET</h2>
  <label class="bmTab"><input type="checkbox" id="outLvlShow"> <span data-tr>Show the output's level along the top bar</span></label>
  <div id="mineBox">
    <p class="note" data-tr>Whose tablet is this? Tick your inputs and it shows only those, under Sounds and in the mixer. None ticked: all of them.</p>
    <div id="mineList" class="mine"></div>
  </div>
  <div id="myMixBox">
    <p class="note" data-tr>Your monitor mix: the mixer then opens with your own level for every input, and the bar along the top shows what you hear.</p>
    <select id="myMixSel" class="find"></select>
  </div>
  <h2 id="sheetOpenHead" data-tr>OPEN ANOTHER</h2>
  <div id="sheetFiles" class="list"></div>
  <p class="note" id="sheetNote"></p>
  <h2 class="bmHead" data-tr>BOOKMARKS</h2>
  <p class="note bmAbout" data-tr>Pages a tap opens over StageRig, such as the mixer's for your in-ears. ◀ StageRig comes back. Every tablet has them: they are saved with this setup.</p>
  <div id="bmList" class="list"></div>
  <div id="bmForm" class="bmForm">
    <input class="find" id="bmName" placeholder="Name: My in-ears" data-trph autocomplete="off">
    <input class="find" id="bmUrl" placeholder="Address: http://10.10.1.1" data-trph inputmode="url" autocapitalize="off" autocomplete="off" spellcheck="false">
    <label class="bmTab"><input type="checkbox" id="bmTab"> <span data-tr>Opens in a tab of its own (for a page that stays blank over StageRig)</span></label>
    <div class="acts"><button class="go" id="bmAdd" data-tr>Add bookmark</button></div>
  </div>
  <p class="note" id="bmNote"></p>
</div></div>
<div id="snd" class="dlg"><div class="box">
  <h2 data-tr>SOUNDS</h2>
  <div class="head"><p class="cur" id="sndName"></p><button id="sndClose" data-tr>Close</button></div>
  <div class="sndtop"><input class="find" id="sndFind" placeholder="Search every group (pad warm)" data-trph autocomplete="off" spellcheck="false"><button id="sndFav" title="Only your favorites, from every group" data-trtitle data-tr>★ Favorites</button></div>
  <p class="where" id="sndWhere"></p>
  <div id="sndList" class="list"></div>
  <p class="note" id="sndNote"></p>
</div></div>
<div id="gate">
  <form id="codeform">
    <p data-tr>Enter the 6-character code from the Tablets window on the computer</p>
    <input id="code" inputmode="latin" autocapitalize="characters" autocomplete="off" spellcheck="false" maxlength="6" placeholder="6 characters" data-trph>
    <button type="submit" data-tr>Connect to StageRig</button>
    <p class="hint" id="gatemsg"></p>
  </form>
</div>
<div class="tabs">
  <button id="tabSongs" class="on" data-tr>Set list</button>
  <button id="tabProgs" data-tr>Sounds</button>
  <button id="tabCtrl" data-tr>Controls</button>
  <button id="tabMix" data-tr>Mixer</button>
</div>
<div id="setview"></div>
<div id="inputs"></div>
<div id="controls"></div>
<div id="mixer"></div>
<div id="tun" class="dlg"><div class="box">
  <h2 data-tr>TUNER</h2>
  <div class="head"><p class="cur" id="tunName"></p><button id="tunClose" data-tr>Done</button></div>
  <div id="tunNote">--</div>
  <div id="tunScale"><i></i><b id="tunNeedle"></b></div>
  <p class="where" id="tunCents" data-tr>Play one string</p>
  <p class="note" data-tr>This input is silent while the tuner is open.</p>
</div></div>
<script>
/* Tapping is timed on the server, where the tempo lives: a few milliseconds of
   network on a local wifi is far below the precision of a finger, and doing the
   averaging in two places would let them disagree. */
document.getElementById("tap").onclick = async () => {
  try {
    const r = await api("/api/tap", { method: "POST" });
    if (r && r.tempo) showTempo(r.tempo);
  } catch (e) { if (!e.gate) show(e.message); }
};

function showTempo(bpm) {
  document.getElementById("bpm").innerHTML =
    (Math.round(bpm * 10) / 10).toFixed(1) + '<i>bpm</i>';
}

)HTML" STAGERIG_REMOTE_API_JS STAGERIG_BOOKMARKS_JS R"HTML(
let rev = -1;

// Asking for the code beats putting it in the URL: you can add this page to the home
// screen once and type the six characters shown by StageRig, rather than re-scanning
// a link every time the app restarts.
function askForCode(message) {
  document.getElementById("gate").style.display = "flex";
  document.getElementById("gatemsg").textContent = message || "";
  for (const id of ["inputs", "setview", "mixer"]) document.getElementById(id).style.display = "none";
  document.querySelector(".tabs").style.display = "none";
  document.querySelector(".hdr").style.display = "none";
  const f = document.getElementById("codeform");
  f.onsubmit = (e) => {
    e.preventDefault();
    const v = document.getElementById("code").value.trim().toUpperCase();
    if (!v) return;
    token = v; localStorage.setItem("t", v);
    document.getElementById("gate").style.display = "none";
    document.querySelector(".tabs").style.display = "";
    document.querySelector(".hdr").style.display = "";
    syncTabs();
    refresh(true);
  };
  document.getElementById("code").focus();
}

/* A message stays long enough to be read -- an error six seconds, a
   confirmation two -- rather than being wiped by the next poll. */
let showTimer = null;
function show(msg, ms) {
  const e = document.getElementById("err"); e.textContent = msg; e.style.display = msg ? "block" : "none";
  if (showTimer) { clearTimeout(showTimer); showTimer = null; }
  if (msg) showTimer = setTimeout(() => { e.style.display = "none"; showTimer = null; }, ms || 6000);
}

/* The setup's file, from the stand: its name is the page's title, and a tap on
   it saves it, saves it under a new name, or opens another one from the same
   folder on the computer. */
const sheet = document.getElementById("sheet");
function setupTitle(name) { document.getElementById("setupName").textContent = name || T("Unsaved setup"); }
async function openSheet() {
  let d;
  try { d = await api("/api/setup"); } catch (e) { if (!e.gate) show(e.message); return; }
  setupTitle(d.name);
  document.getElementById("sheetName").textContent = d.name || T("Unsaved setup");
  drawMine();
  document.getElementById("sheetSave").disabled = false;
  const host = document.getElementById("sheetFiles"); host.innerHTML = "";
  const others = (d.files || []);
  document.getElementById("sheetOpenHead").style.display = others.length ? "" : "none";
  others.forEach(f => {
    const b = document.createElement("button"); b.className = "file" + (f.current ? " on" : "");
    const n = document.createElement("b"); n.textContent = f.name; b.appendChild(n);
    const w = document.createElement("i"); w.textContent = f.current ? T("open now") : f.when; b.appendChild(w);
    b.onclick = async () => {
      if (!confirm((f.current ? T("Open “{name}” again, as it was last saved?", { name: f.name }) : T("Open “{name}”?", { name: f.name }))
                   + " " + T("The sound stops while its plugins load.") + (d.name ? "" : " " + T("This setup has never been saved: save it first to keep it.")))) return;
      note(T("Opening {name}...", { name: f.name }));
      try { await api("/api/setup?do=open&name=" + encodeURIComponent(f.name), { method: "POST" }); sheet.style.display = "none"; setupTitle(f.name); show(T("Opened {name}", { name: f.name }), 3000); refresh(true); }
      catch (e) { if (!e.gate) note(e.message); }
    };
    host.appendChild(b);
  });
  note(d.canOpen === false ? T("Opening another setup from the tablet is off (Tablets window on the computer).") : others.length ? "" : T("No other setups are saved beside this one."));
  host.style.display = d.canOpen === false ? "none" : "";
  if (d.canOpen === false) document.getElementById("sheetOpenHead").style.display = "none";
  drawMarks();
  sheet.style.display = "flex";
}
function note(t) { document.getElementById("sheetNote").textContent = t || ""; }

/* The bookmarks in the Setup sheet: tap one to change it, arrows to order the
   header's buttons, X to remove. Editing follows the computer's "Allow editing
   from the tablet", as set lists do. */
function bmNote(t) { document.getElementById("bmNote").textContent = t || ""; }
async function bmDo(q) {
  try { await api("/api/bookmarks?" + q, { method: "POST" }); bmNote(""); await refresh(true); drawMarks(); return true; }
  catch (e) { if (!e.gate) bmNote(e.message); return false; }
}
function drawMarks() {
  const list = (lastState && lastState.bookmarks) || [], can = !lastState || lastState.canEdit !== false;
  const host = document.getElementById("bmList"); host.innerHTML = "";
  list.forEach((b, i) => {
    const row = document.createElement("div"); row.className = "bmRow";
    const who = document.createElement("button"); who.className = "who";
    const n = document.createElement("b"); n.textContent = b.name; who.appendChild(n);
    const u = document.createElement("i"); u.textContent = b.url + (b.tab ? "  " + T("(its own tab)") : ""); who.appendChild(u);
    who.onclick = () => {
      if (!can) return;
      const name = prompt(T("Name"), b.name); if (name === null) return;
      const url = prompt(T("Address"), b.url); if (url === null) return;
      bmDo("do=edit&index=" + i + "&name=" + encodeURIComponent(name.trim()) + "&url=" + encodeURIComponent(url.trim()) + (b.tab ? "&tab=1" : ""));
    };
    row.appendChild(who);
    if (can) {
      const mk = (t, title, q) => { const x = document.createElement("button"); x.className = "mini"; x.textContent = t; x.title = title; x.onclick = () => bmDo(q); row.appendChild(x); };
      if (i > 0) mk("\u2191", T("Earlier in the header"), "do=move&index=" + i + "&delta=-1");
      mk("\u2715", T("Remove"), "do=remove&index=" + i);
    }
    host.appendChild(row);
  });
  document.getElementById("bmForm").style.display = can ? "" : "none";
  bmNote(can ? "" : list.length ? "" : T("No bookmarks yet. Editing from the tablet is off (Tablets window on the computer)."));
}
document.getElementById("bmAdd").onclick = async () => {
  const name = document.getElementById("bmName"), url = document.getElementById("bmUrl"), tab = document.getElementById("bmTab");
  if (!url.value.trim()) { bmNote(T("Type the page's address, as its browser shows it: such as http://10.10.1.1")); return; }
  if (await bmDo("do=add&name=" + encodeURIComponent(name.value.trim()) + "&url=" + encodeURIComponent(url.value.trim()) + (tab.checked ? "&tab=1" : ""))) {
    name.value = ""; url.value = ""; tab.checked = false;
  }
};
async function saveSetup(name, over) {
  note(T("Saving..."));
  try {
    const r = await api("/api/setup?do=save" + (name ? "&name=" + encodeURIComponent(name) : "") + (over ? "&over=1" : ""), { method: "POST" });
    if (r.need === "name") { note(""); return saveAs(); }
    if (r.need === "over") { note(""); if (confirm(T("“{name}” is already there. Save over it?", { name: name }))) return saveSetup(name, true); return; }
    sheet.style.display = "none"; setupTitle(r.name); show(T("Saved {name}", { name: r.name }), 3000);
  } catch (e) { if (!e.gate) note(e.message); }
}
function saveAs() {
  const cur = document.getElementById("sheetName").textContent;
  const name = prompt(T("A name for this setup"), cur === T("Unsaved setup") ? T("My setup") : T("{name} copy", { name: cur }));
  if (name !== null && name.trim()) saveSetup(name.trim(), false);
}
document.getElementById("setupBtn").onclick = openSheet;
document.getElementById("sheetClose").onclick = () => { sheet.style.display = "none"; };
document.getElementById("sheetSave").onclick = () => saveSetup("", false);
document.getElementById("sheetSaveAs").onclick = saveAs;
sheet.onclick = (e) => { if (e.target === sheet) sheet.style.display = "none"; };

/* A plugin's sounds, from the stand: the list Sounds... shows on the computer.
   A tap gives the instrument that sound at once, to hear while you play; the
   program keeps the last one tapped. */
const snd = document.getElementById("snd");
let sndCtx = null;
const under = (g, path) => g.length >= path.length && path.every((x, i) => g[i] === x);
/* The groups straight under a path, in the order they first come, and whether sounds sit there too. */
function sndGroups(path) {
  const names = []; let here = false;
  for (const c of sndCtx.sounds) {
    if (!under(c.group, path)) continue;
    if (c.group.length > path.length) { if (!names.includes(c.group[path.length])) names.push(c.group[path.length]); }
    else here = true;
  }
  return { names: names, here: here };
}
const sndThrough = (path) => { const g = sndGroups(path); return g.names.length === 1 && !g.here; };
function sndGo(path) { sndCtx.at = path; document.getElementById("sndFind").value = ""; drawSounds(); document.querySelector("#snd .box").scrollTop = 0; }
function drawSounds() {
  if (!sndCtx) return;
  const words = document.getElementById("sndFind").value.toLowerCase().split(/\s+/).filter(w => w);
  const host = document.getElementById("sndList"); host.innerHTML = "";
  // A short list is shown whole; a long one a group at a time, as its maker groups it.
  const grouped = sndCtx.sounds.length > 24 && sndGroups([]).names.length > 0;
  let floor = [];
  if (grouped) while (sndThrough(floor)) floor = floor.concat(sndGroups(floor).names[0]);
  let at = grouped ? sndCtx.at : [];
  if (grouped) {
    if (!under(at, floor)) at = floor;
    while (sndThrough(at)) at = at.concat(sndGroups(at).names[0]);
  }
  sndCtx.at = at;
  const favs = sndCtx.favs;
  document.getElementById("sndFav").classList.toggle("on", favs);
  const browsing = grouped && !words.length && !favs;
  const row = (cls, name, small, side) => {
    const b = document.createElement("button"); b.className = "file " + cls;
    const n = document.createElement("b"); n.textContent = name; b.appendChild(n);
    if (side) { const i = document.createElement("i"); i.textContent = side; b.appendChild(i); }
    if (small) { const d = document.createElement("small"); d.textContent = small; b.appendChild(d); }
    host.appendChild(b); return b;
  };
  if (browsing) {
    if (at.length > floor.length) {
      let above = at.slice(0, -1);
      while (above.length > floor.length && sndThrough(above)) above = above.slice(0, -1);
      row("out", "‹  " + (above.length > floor.length ? above[above.length - 1] : T("All sounds")), "", "").onclick = () => sndGo(above);
    }
    for (const name of sndGroups(at).names) {
      const path = at.concat(name);
      const count = sndCtx.sounds.filter(c => under(c.group, path)).length;
      row("grp", name, "", count + "  ›").onclick = () => sndGo(path);
    }
  }
  let shown = 0, more = 0, heading = null;
  sndCtx.sounds.forEach((c, idx) => {
    if (browsing) { if (c.group.length !== at.length || !under(c.group, at)) return; }
    else {
      if (favs && !c.favorite) return;
      const text = (c.name + " " + c.group.join(" ") + " " + (c.detail || "")).toLowerCase();
      if (!words.every(w => text.includes(w))) return;
    }
    if (shown >= 150) { ++more; return; }
    ++shown;
    // Outside a group, the group is said once, as a heading where it changes.
    const where = c.group.join(" › ");
    if (!browsing && where !== heading) {
      heading = where;
      if (where) { const h = document.createElement("div"); h.className = "ghead"; h.textContent = where; host.appendChild(h); }
    }
    const b = row(c.name === sndCtx.current ? "on" : "", c.name, c.detail, "");
    // The star: a tap on it makes the sound a favorite (or no longer), without choosing it.
    const star = document.createElement("i"); star.className = "star" + (c.favorite ? " lit" : "");
    star.textContent = c.favorite ? "\u2605" : "\u2606"; star.title = c.favorite ? T("Favorite: tap to take it out") : T("Make it a favorite");
    b.insertBefore(star, b.querySelector("small"));
    star.onclick = async (ev) => {
      ev.stopPropagation();
      const on = !c.favorite;
      try {
        await api("/api/sounds/favorite?input=" + sndCtx.input + "&program=" + sndCtx.program + "&slot=" + sndCtx.slot + "&index=" + idx + "&name=" + encodeURIComponent(c.name) + "&on=" + (on ? 1 : 0), { method: "POST" });
        c.favorite = on; drawSounds();
      } catch (e) { if (!e.gate) document.getElementById("sndNote").textContent = e.message; }
    };
    b.onclick = async () => {
      const note = document.getElementById("sndNote"); note.textContent = T("Loading {name}...", { name: c.name });
      const input = sndCtx.input;
      try {
        await api("/api/sounds?input=" + sndCtx.input + "&program=" + sndCtx.program + "&slot=" + sndCtx.slot + "&index=" + idx + "&name=" + encodeURIComponent(c.name), { method: "POST" });
        // Chosen: the list closes, and the instrument's button and knobs are redrawn for the new sound.
        note.textContent = ""; snd.style.display = "none"; sndCtx = null;
        const strip = document.querySelector('.knobs[data-input="' + input + '"]'); if (strip) strip.dataset.key = "";
        loadPanel(input);
      } catch (e) { if (!e.gate) note.textContent = e.message; }
    };
  });
  document.getElementById("sndWhere").textContent = browsing && at.length ? at.join(" › ") : "";
  document.getElementById("sndNote").textContent = !sndCtx.sounds.length ? T("No sounds were found to list for {name}. Choose one in its own window (GUI).", { name: sndCtx.plugin })
    : more ? T("{n} more: type to narrow the list.", { n: more }) : browsing || shown ? ""
    : favs && !words.length ? T("No favorites yet: tap the ☆ at the end of a sound to make it one.") : T("Nothing matches.");
}
async function openSounds(input, slot) {
  let d;
  try { d = await api("/api/sounds?input=" + input + "&slot=" + slot); } catch (e) { if (!e.gate) show(e.message); return; }
  if (!d.plugin) { show(T("That instrument has no sounds to list.")); return; }
  sndCtx = { input: input, slot: slot, program: d.program, plugin: d.plugin, current: d.current || "", sounds: (d.sounds || []).map(c => Object.assign(c, { group: c.group || [], favorite: !!c.favorite })), at: [], favs: false };
  const now = sndCtx.sounds.find(c => c.name === sndCtx.current); if (now) sndCtx.at = now.group;     // opens where the sound playing now is
  document.getElementById("sndName").textContent = d.plugin;
  snd.style.setProperty("--accent", hue(input));
  document.getElementById("sndFind").value = "";
  drawSounds();
  snd.style.display = "flex";
}
document.getElementById("sndFind").oninput = drawSounds;
document.getElementById("sndFav").onclick = () => { if (!sndCtx) return; sndCtx.favs = !sndCtx.favs; drawSounds(); document.querySelector("#snd .box").scrollTop = 0; };
document.getElementById("sndClose").onclick = () => { snd.style.display = "none"; sndCtx = null; };
snd.onclick = (e) => { if (e.target === snd) { snd.style.display = "none"; sndCtx = null; } };

let lastState = null;
let editMode = false;        // the Set list tab in its editing dress: build and reorder set lists from the stand
const filters = {};          // input index -> chosen group, "" for all
/* A colour per keyboard, in the order the setup lists them: whose program,
   whose sliders, whose line in a song, known by colour before it is read. */
// The first two keyboards take the look's own blue and amber; the rest keep fixed colours.
const lookColour = (name, fallback) => getComputedStyle(document.documentElement).getPropertyValue(name).trim() || fallback;
const HUES = [lookColour("--accent", "#0087fc"), lookColour("--amber", "#f08a14"), "#35d0b5", "#b78cff", "#ff7aa8", "#9bd35a"];
const hue = i => HUES[(i >= 0 ? i : 0) % HUES.length];

/* Which tab is showing. Remembered per device: someone building a set works in
   Programs, someone playing a gig works in the set list, and neither should
   have to re-pick it every time the page reloads. */
let tab = localStorage.getItem("tab") || "songs";
/* ?tab=songs or ?tab=programs opens on that page: a home-screen shortcut
   straight to the one a player always wants. */
{ const want = new URLSearchParams(location.search).get("tab"); if (want === "songs" || want === "programs" || want === "controls" || want === "mixer") { tab = want; localStorage.setItem("tab", tab); } }
if (tab !== "songs" && tab !== "programs" && tab !== "controls" && tab !== "mixer") tab = "songs";
let songFilter = "";          // what is typed in the song search, if anything

function syncTabs() {
  const t = tab;
  document.getElementById("tabSongs").className = t === "songs" ? "on" : "";
  document.getElementById("tabProgs").className = t === "programs" ? "on" : "";
  document.getElementById("tabCtrl").className = t === "controls" ? "on" : "";
  document.getElementById("setview").style.display = t === "songs" ? "" : "none";
  document.getElementById("inputs").style.display  = t === "programs" ? "" : "none";
  document.getElementById("controls").style.display = t === "controls" ? "" : "none";
  document.getElementById("tabMix").className = t === "mixer" ? "on" : "";
  document.getElementById("mixer").style.display = t === "mixer" ? "" : "none";
  if (t === "controls") loadControls();
  syncMixerPolling();
}

/* The mixer: the computer's desk -- a channel for each input with its effects,
   sends and pan, its sound's instruments when they are wanted, the groups, the
   send effects and the outputs, each with its meter -- and the
   tuner for an audio input. Asked for eight times a second, only while it
   is the page on show. A fader being dragged is left alone by the poll. */
let mixTimer = null, mixKey = "", tunerOpen = -1;
const mixEls = [];
function syncMixerPolling() {
  const want = !!token && (tab === "mixer" || tunerOpen >= 0) && document.visibilityState === "visible";
  if (want && !mixTimer) { mixTimer = setInterval(pollMixer, 125); pollMixer(); }
  if (!want && mixTimer) { clearInterval(mixTimer); mixTimer = null; }
}
document.addEventListener("visibilitychange", syncMixerPolling);
function mixDb(v) { return v <= -59.9 ? T("Off") : (v > 0 ? "+" : "") + v.toFixed(1) + " dB"; }
function mixSet(st, what) {
  api("/api/mixset?k=" + st.k + "&a=" + st.a + "&b=" + st.b + "&c=" + st.c + "&" + what, { method: "POST" }).catch(e => { if (!e.gate) show(e.message); });
}
/* Finding feedback: a bar over the mixer. Listening or not; what rings now, as
   one button that cuts it; and the cuts made, each to tap away again. */
let fbKey = "", viewMix = -1;
function hzText(hz) { return hz >= 1000 ? (hz / 1000).toFixed(2) + " kHz" : Math.round(hz) + " Hz"; }
function showFeedback(d) {
  const box = document.getElementById("mixfb"); if (!box) return;
  const key = JSON.stringify([d.finding, d.ring ? [d.ring.input, Math.round(d.ring.hz)] : 0, d.cuts, d.viewMix, d.mixes, d.sendPicks, d.song]);
  if (key === fbKey) return;
  fbKey = key; box.textContent = "";
  const bar = () => { const b = document.createElement("div"); b.className = "bar"; box.appendChild(b); return b; };
  const picks = bar();
  const post = q => api("/api/feedback?" + q, { method: "POST" }).catch(e => { if (!e.gate) show(e.message); });
  if ((d.mixes || []).length || d.viewMix >= 1000) {
    // Which mix the page is: the main one, or a monitor mix; or, with one shared effect on the faders, the way back
    const pick = (label, o) => { const b = document.createElement("button"); b.textContent = label; b.className = d.viewMix === o ? "lit" : ""; b.onclick = () => { viewMix = o; mixKey = ""; pollMixer(); }; picks.appendChild(b); };
    const main = d.main || T("Main mix");
    if (d.viewMix >= 1000) pick(T("Back to {name}", { name: main }), -1);
    else { pick(main, -1); d.mixes.forEach(m => pick(m.name, m.output)); }
  }
  {
    // What the faders are now, in a line, as over the computer's
    const say = document.createElement("div"); say.id = "mixsay";
    const mix = (d.mixes || []).find(m => m.output === d.viewMix);
    say.textContent = d.viewMix >= 1000 ? T("How much {name} each input gets. The same for every sound and song.", { name: (d.sendPicks || [])[d.viewMix - 1000] || "" })
                    : mix ? T("What {name} hears. The main mix does not change. The same for every sound and song.", { name: mix.name })
                    : d.song && d.song.own ? T("What the audience hears, in {song} only.", { song: d.song.name })
                    : T("What the audience hears. The same for every sound and song.");
    box.appendChild(say);
  }
  const acts = bar();
  if (d.ring) {
    const cut = document.createElement("button"); cut.className = "ring"; cut.textContent = T("{name} rings at {hz}: cut it", { name: d.ring.name, hz: hzText(d.ring.hz) });
    cut.onclick = () => post("input=" + d.ring.input + "&hz=" + d.ring.hz);
    acts.appendChild(cut);
  }
  if (d.song && d.viewMix === -1 && !d.myMix) {
    // The song that is up may keep the house faders and mutes for itself
    const own = document.createElement("button"); own.className = d.song.own ? "lit" : "";
    own.textContent = d.song.own ? T("{name}: its own mix", { name: d.song.name }) : T("Give {name} its own mix", { name: d.song.name });
    own.onclick = () => api("/api/mixset?k=y&on=" + (d.song.own ? 0 : 1), { method: "POST" }).then(() => { fbKey = ""; pollMixer(); }).catch(e => { if (!e.gate) show(e.message); });
    acts.appendChild(own);
  }
  const find = document.createElement("button"); find.className = d.finding ? "lit" : ""; find.textContent = d.finding ? T("Finding feedback") : T("Find feedback");
  find.onclick = () => post("on=" + (d.finding ? 0 : 1));
  acts.appendChild(find);
  (d.cuts || []).forEach(c => {
    const b = document.createElement("button"); b.className = "cut"; b.textContent = c.name + " " + hzText(c.hz) + " " + Math.round(c.db) + " dB  \u00d7";
    b.onclick = () => post("input=" + c.input + "&remove=" + c.k);
    acts.appendChild(b);
  });
  fitDesk();
}
/* The desk is as tall as what is left of the screen, so its faders are always on
   it. A tall screen has everything at once; on a shorter one the effects and
   sends take the faders' place while their button is lit. */
let deskKnobs = false; try { deskKnobs = localStorage.getItem("deskKnobs") === "1"; } catch (e) {}
function fitDesk() {
  const desk = document.getElementById("desk"); if (!desk) return;
  const tops = Array.from(desk.querySelectorAll(".tops")), some = tops.some(x => x.childElementCount);
  let btn = document.getElementById("deskKnobs"); const fb = document.getElementById("mixfb");
  const measure = () => Math.max(330, window.innerHeight - desk.getBoundingClientRect().top - window.scrollY - 12);
  const whole = some && measure() > 760;
  if (btn && (!some || whole)) { btn.remove(); btn = null; }
  if (!btn && some && !whole) {
    let bar = fb.querySelectorAll(".bar"); bar = bar[bar.length - 1];
    if (!bar) { bar = document.createElement("div"); bar.className = "bar"; fb.appendChild(bar); }
    btn = document.createElement("button"); btn.id = "deskKnobs"; btn.textContent = T("Effects");
    btn.onclick = () => { deskKnobs = !deskKnobs; try { localStorage.setItem("deskKnobs", deskKnobs ? "1" : "0"); } catch (e) {} fitDesk(); };
    bar.insertBefore(btn, bar.firstChild);
  }
  if (btn) btn.className = deskKnobs ? "lit" : "";
  desk.className = whole ? "whole" : some && deskKnobs ? "knobs" : "";
  desk.style.height = measure() + "px";
}
window.addEventListener("resize", fitDesk);
/* A plugin's name without its maker's, which would be all there is room for. */
function shortFx(name) { return name.replace(/^(Calf|LSP|x42) (?=\S)/, ""); }
/* A send effect's colour, the same on every knob that feeds it and on its
   strip; and as at the computer (sendColour in MainComponent.cpp). */
function sendColour(k) { return ["#2fc4a8", "#b08cf0", "#e884b4", "#9ccc5a", "#5cc8e8", "#d8c06a"][k % 6]; }
/* Where a level sits on a fader or a knob, 0 to 1: -12 dB half way, as at the computer. */
const DB_BEND = Math.log(0.5) / Math.log(48 / 72);
function dbToPos(v) { return Math.pow(Math.max(0, Math.min(1, (v + 60) / 72)), DB_BEND); }
function posToDb(p) { return Math.round((Math.pow(Math.max(0, Math.min(1, p)), 1 / DB_BEND) * 72 - 60) * 2) / 2; }
/* Dragging, for a fader and a knob alike: it moves by as much as the finger
   does and never jumps to it; two taps put it back. `pos` reads and sets its
   place, 0 to 1; `span` is how many pixels the whole way is. */
function dragged(el, span, pos, set, reset, done) {
  let from = 0, at = 0, tapped = 0, moved = false, id = null;
  el.addEventListener("pointerdown", e => { if (id !== null) return; id = e.pointerId; el.setPointerCapture(id); from = e.clientY; at = pos(); moved = false; e.preventDefault(); });
  el.addEventListener("pointermove", e => {
    if (e.pointerId !== id) return;
    if (!moved && Math.abs(e.clientY - from) < 4) return;
    moved = true; set(Math.max(0, Math.min(1, at + (from - e.clientY) / span())));
  });
  const up = e => {
    if (e.pointerId !== id) return;
    id = null;
    if (moved) { tapped = 0; done(); return; }
    const now = Date.now();
    if (now - tapped < 400) { tapped = 0; reset(); done(); } else tapped = now;
  };
  el.addEventListener("pointerup", up); el.addEventListener("pointercancel", up);
}
/* A knob with its name and value: for a send, or (from the middle) the pan. */
function deskKnob(name, colour, middle, pos, text, send, home) {
  const box = document.createElement("div"); box.className = "kn";
  const NS = "http://www.w3.org/2000/svg", svg = document.createElementNS(NS, "svg"); svg.setAttribute("viewBox", "0 0 40 40");
  const arc = (a, b) => { const p = t => { const r = (t * 275 - 137.5) * Math.PI / 180; return (20 + 15 * Math.sin(r)).toFixed(2) + " " + (20 - 15 * Math.cos(r)).toFixed(2); }; return "M" + p(a) + "A15 15 0 " + (b - a > 0.655 ? 1 : 0) + " 1 " + p(b); };
  const path = (d, c) => { const e = document.createElementNS(NS, "path"); e.setAttribute("d", d); e.setAttribute("fill", "none"); e.setAttribute("stroke", c); e.setAttribute("stroke-width", 4); e.setAttribute("stroke-linecap", "round"); svg.appendChild(e); return e; };
  path(arc(0, 1), "var(--bg)");
  const lit = path("", colour), hand = path("", "var(--text)"); hand.setAttribute("stroke-width", 2.5);
  const words = document.createElement("div"), nm = document.createElement("b"), val = document.createElement("span"); nm.textContent = name; words.appendChild(nm); words.appendChild(val);
  box.appendChild(svg); box.appendChild(words);
  const k = { box, held: false, at: 0, sent: 0, show(p, said) {
    k.at = p; val.textContent = said;
    const a = middle ? Math.min(0.5, p) : 0, b = middle ? Math.max(0.5, p) : p;
    lit.setAttribute("d", b - a > 0.01 ? arc(a, b) : "");
    const r = (p * 275 - 137.5) * Math.PI / 180;
    hand.setAttribute("d", "M" + (20 + 4 * Math.sin(r)) + " " + (20 - 4 * Math.cos(r)) + "L" + (20 + 10 * Math.sin(r)) + " " + (20 - 10 * Math.cos(r)));
  } };
  const move = (p, last) => { k.held = true; k.show(p, text(p)); const now = Date.now(); if (last || now - k.sent > 60) { k.sent = now; send(p); } };
  dragged(svg, () => 160, () => k.at, p => move(p, false), () => move(home, true), () => { send(k.at); setTimeout(() => { k.held = false; }, 400); });
  k.show(pos, text(pos));
  return k;
}
/* A send with no effect on it yet: what to do about it, in place of a knob that would do nothing. */
function emptySend() {
  const box = document.createElement("div"); box.className = "kn none";
  const words = document.createElement("div");
  words.appendChild(document.createTextNode(T("Empty: choose an effect at the computer"))); box.appendChild(words);
  return box;
}
function panSay(v) { const n = Math.round(Math.abs(v) * 100); return !n ? T("Centre") : v < 0 ? T("L {n}", { n: n }) : T("R {n}", { n: n }); }
/* The inputs whose sound's instruments are beside their channel. Kept on the tablet. */
let unfolded = []; try { unfolded = JSON.parse(localStorage.getItem("openSounds") || "[]") || []; } catch (e) {}
function soundOpen(name) { return myInputs.length ? !unfolded.includes("-" + name) : unfolded.includes(name); }      // a player's own page starts with them out
function flipSound(name) {
  const key = myInputs.length ? "-" + name : name;
  unfolded = unfolded.includes(key) ? unfolded.filter(x => x !== key) : unfolded.concat([key]);
  try { localStorage.setItem("openSounds", JSON.stringify(unfolded)); } catch (e) {}
  mixKey = ""; pollMixer();
}
/* The groups as the desk stands: the channels together, except one whose sound is open, which has its instruments beside it. */
function deskGroups(d) {
  const out = []; let run = null;
  d.groups.forEach(g => {
    if (!g.input || !g.strips.some(s => s.k === "c")) { run = null; out.push(g); return; }
    const chan = g.strips.filter(s => s.k === "c").map(s => Object.assign({}, s, { name: g.input, of: g.input, sound: g.sound || "", tuner: g.tuner }));
    if (soundOpen(g.input)) { run = null; out.push(Object.assign({}, g, { strips: chan.concat(g.strips.filter(s => s.k !== "c")) })); return; }
    if (!run) { run = { title: T("Inputs"), strips: [] }; out.push(run); }
    run.strips = run.strips.concat(chan);
  });
  return out;
}
function buildMixer(d) {
  const root = document.getElementById("mixer"), before = document.getElementById("desk"), scrolled = before ? before.scrollLeft : 0;
  root.textContent = ""; mixEls.length = 0; fbKey = "";
  const make = (tag, cls, words) => { const e = document.createElement(tag); if (cls) e.className = cls; if (words !== undefined) e.textContent = words; return e; };
  const fb = make("div"); fb.id = "mixfb"; root.appendChild(fb);
  const desk = make("div"); desk.id = "desk"; root.appendChild(desk);
  const strips = d.groups.reduce((all, g) => all.concat(g.strips), []);
  const sounds = strips.some(s => s.k === "c"), tuners = strips.some(s => s.tuner !== undefined);
  const eachRow = d.viewMix === -1 && (d.sendPicks || []).length > 0 && strips.some(s => s.k === "s" && !(d.busEmpty || [])[s.a]);
  d.groups.forEach(g => {
    const box = make("div", "grp"), row = make("div", "row");
    box.appendChild(make("h3", "", g.title)); box.appendChild(row);
    g.strips.forEach(st => {
      const el = { st, held: false, shown: 0, sent: 0, top: 0, topAt: 0, sends: [], fx: [], soundFx: [] };
      const strip = make("div", "st" + (st.k === "c" || st.k === "g" ? " lead" : ""));
      strip.appendChild(make("div", "nm", st.name));
      if (st.k === "s") strip.style.borderTopColor = sendColour(st.a);
      if (st.k === "x") strip.style.borderTopColor = sendColour(st.b);
      if (st.k === "m" && st.b <= -100) strip.style.borderTopColor = sendColour(-100 - st.b);       // a send effect in a monitor mix
      // A row each for the sound and the tuner on every strip, used or not: the faders stand level
      const slot = (want, words, act) => { if (!want && !words) return; const s = make(words ? "button" : "div", "slot", words || undefined); if (words) s.onclick = act; strip.appendChild(s); };
      slot(sounds, st.k === "c" ? (soundOpen(st.of) ? "\u25c2 " : "\u25b8 ") + (st.sound || T("Sound")) : "", () => flipSound(st.of));
      if (st.kind) {
        const was = sounds ? strip.lastChild : strip.appendChild(make("div", "slot"));       // what an output is for, where a channel has its sound
        was.textContent = st.kind; was.className = "slot kind" + (st.shares ? " shares" : "");
        if (st.shares) { was.title = st.shares; was.onclick = () => show(st.shares); }
        else if (st.k === "s") { was.title = st.kind; was.onclick = () => show(st.kind); }       // every channel, where the strip has room for a few
      }
      // On a shared effect, in the tuner's row: the faders become how much of it each input gets
      const each = st.k === "s" && !(d.busEmpty || [])[st.a];
      slot(tuners || eachRow, st.tuner !== undefined ? T("Tuner") : each && eachRow ? T("Each input...") : "", () => { if (each) { viewMix = 1000 + st.a; mixKey = ""; pollMixer(); } else openTuner(st.tuner); });
      const tops = make("div", "tops");
      const effects = (list, title, when, into, at) => {
        if (!(list || []).length) return;
        const cap = tops.appendChild(make("div", "cap", title)); if (when) cap.appendChild(make("i", "", when));
        list.forEach((f, k) => {
          const b = make("button", "fx" + (f.on ? " lit" : ""), shortFx(f.name)); b.title = f.name;
          b.onclick = () => { const next = !b.classList.contains("lit"), to = at(f, k); b.classList.toggle("lit", next); mixSet(to[0], "fx=" + to[1] + "&on=" + (next ? 1 : 0)); };
          into.push(b); tops.appendChild(b);
        });
      };
      const own = () => effects(st.fx, st.k === "c" ? T("INPUT EFFECTS") : T("EFFECTS"), st.k === "c" ? T("every sound") : "", el.fx, (f, k) => [st, k]);
      own();
      effects(st.soundFx, st.k === "c" || st.only ? T("SOUND EFFECTS") : T("INSTRUMENT EFFECTS"), st.k === "c" || st.only ? T("this sound") : T("this one only"), el.soundFx, f => [{ k: "e", a: st.a, b: f.p, c: f.s }, f.n]);
      if ((st.sends || []).length) {
        if (st.sends.some((sd, k) => !(d.busEmpty || [])[k])) tops.appendChild(make("div", "cap", T("SHARED EFFECTS")));
        st.sends.forEach((sd, k) => {
          if ((d.busEmpty || [])[k]) { el.sends.push(null); return; }
          const text = p => mixDb(posToDb(p)).replace(" dB", "") + (st.sends[k].pre ? " " + T("(fixed)") : "");
          const kn = deskKnob(shortFx((d.buses || [])[k] || ""), sendColour(k), false, dbToPos(sd.db), text, p => mixSet({ k: "x", a: st.a, b: k, c: 0 }, "db=" + posToDb(p)), 0);
          kn.text = text; el.sends.push(kn); tops.appendChild(kn.box);
        });
      }
      const bare = st.k === "s" && (d.busEmpty || [])[st.a];       // no effect on it: it says so, and has no fader
      if (bare) strip.appendChild(emptySend());
      strip.appendChild(tops);
      if (st.k === "c") {
        el.pan = deskKnob(T("Pan"), "var(--dim)", true, (st.pan + 1) / 2, p => panSay(p * 2 - 1), p => mixSet(st, "pan=" + (p * 2 - 1).toFixed(2)), 0.5);
        strip.appendChild(el.pan.box);
      } else if (sounds) { const gap = make("div", "kn"); gap.style.height = "38px"; strip.appendChild(gap); }
      const fd = make("div", "fd"), tr = make("div", "tr"), zero = make("u"), cap = make("s"), mt = make("div", "mt"), bar = make("i"), hold = make("b"), db = make("div", "db");
      const place = p => "calc(16px + (100% - 32px) * " + p.toFixed(4) + ")";
      zero.style.bottom = place(dbToPos(0)); tr.appendChild(zero); tr.appendChild(cap); mt.appendChild(bar); mt.appendChild(hold); fd.appendChild(tr); fd.appendChild(mt);
      mt.onclick = () => { mt.classList.remove("clipped"); };
      el.at = 0; el.bar = bar; el.hold = hold; el.mt = mt;
      el.level = v => { el.at = dbToPos(v); cap.style.bottom = place(el.at); db.textContent = mixDb(v); };
      const move = (p, last) => {
        el.held = true; const v = posToDb(p); el.at = p; cap.style.bottom = place(p); db.textContent = mixDb(v);
        const now = Date.now(); if (last || now - el.sent > 60) { el.sent = now; mixSet(st, "db=" + v); }        // as it moves, but not a flood
      };
      dragged(tr, () => Math.max(60, tr.clientHeight - 32), () => el.at, p => move(p, false), () => move(dbToPos(0), true), () => { mixSet(st, "db=" + posToDb(el.at)); setTimeout(() => { el.held = false; }, 400); });
      el.level(st.db);
      strip.appendChild(fd); strip.appendChild(db);
      if (bare) fd.style.visibility = db.style.visibility = "hidden";
      const pair = make("div", "pair");
      const flip = (words, lit, was, what) => { const b = make("button", "on" + (was ? " " + lit : ""), words); b.onclick = () => { const next = !b.classList.contains(lit); b.classList.toggle(lit, next); mixSet(st, what + "=" + (next ? 1 : 0)); }; pair.appendChild(b); return b; };
      if (st.k === "i") el.on = flip(T("On"), "lit", st.on, "on");
      if (st.k === "c" || st.k === "g") el.mute = flip(T("Mute"), "muted", st.mute, "mute");
      if (st.k === "c") el.solo = flip(T("Solo"), "solo", st.solo, "solo");
      if (st.k === "x") {
        el.pre = flip(st.pre ? T("Fixed") : T("Follows"), "lit", st.pre, "pre");
        el.pre.addEventListener("click", () => { el.pre.textContent = el.pre.classList.contains("lit") ? T("Fixed") : T("Follows"); });
      }
      if (st.k === "o" && d.myMix === st.a && d.viewMix < 0) {
        // This tablet's ears on the house, to check it from the stage
        const b = make("button", "on" + (d.hearsHouse ? " solo" : ""), T("Hear the main mix")); b.id = "hearHouse"; b.style.whiteSpace = "normal";
        b.onclick = () => { const next = !b.classList.contains("solo"); b.classList.toggle("solo", next); mixSet({ k: "h", a: d.myMix, b: 0, c: 0 }, "on=" + (next ? 1 : 0)); };
        pair.appendChild(b);
      }
      if (st.to) { pair.className = "to"; pair.textContent = st.to; }       // where it goes, under its fader
      strip.appendChild(pair); row.appendChild(strip); mixEls.push(el);
    });
    desk.appendChild(box);
  });
  fitDesk();
  desk.scrollLeft = scrolled;
}
async function pollMixer() {
  let d;
  const mine = myMixOutput();
  /* A tablet with no mix of its own (the engineer's) can look at any of them:
     then the page is that mix and nothing else, and the house is one tap back. */
  const engineer = mine < 0 && !myInputs.length;
  if (!engineer || (viewMix < 1000 && !(lastState && (lastState.mixes || []).some(x => x.output === viewMix)))) viewMix = -1;
  const asked = mine >= 0 ? mine : viewMix;
  try { d = await api("/api/mixer" + (asked >= 0 ? "?mix=" + asked : "")); } catch (e) { return; }
  d.viewMix = viewMix; d.mixes = engineer && lastState ? (lastState.mixes || []) : [];
  d.sendPicks = engineer ? (d.buses || []) : [];
  if (viewMix >= 1000 && (viewMix - 1000 >= (d.buses || []).length || (d.busEmpty || [])[viewMix - 1000])) { viewMix = d.viewMix = -1; return; }       // that send effect was removed
  if (viewMix >= 0 && viewMix < 1000) {
    d.groups = d.groups.filter(g => g.strips.some(s => s.k === "m"));
    const mix = d.mixes.find(x => x.output === viewMix);
    if (mix) d.groups.forEach(g => { g.title = T("Monitor mix: {name}", { name: mix.name }); g.strips.forEach(s => { if (s.k === "o") s.name = T("{name} level", { name: mix.name }); }); });      // theirs, not "My level"
  }
  /* Only this tablet's: its own inputs when it chose some, and not the house's
     sends and outputs once it has a mix of its own. */
  d.groups = d.groups.filter(g => (!g.input || isMine(g.input)) && !(g.house && (mine >= 0 || myInputs.length)));
  if (myInputs.length) d.groups.forEach(g => {        // in a mix of its own, this tablet's inputs come first: more me
    if (g.strips.some(s => s.k === "m")) g.strips = g.strips.filter(s => s.k !== "m").concat(g.strips.filter(s => s.k === "m" && s.input && isMine(s.input)), g.strips.filter(s => s.k === "m" && !(s.input && isMine(s.input))));
  });
  if (tab === "mixer") {
    d.groups = deskGroups(d);
    const key = JSON.stringify([d.buses, d.busEmpty, d.groups.map(g => [g.title, g.strips.map(s => [s.k, s.a, s.b, s.c, s.name, s.sound, s.tuner, s.kind, s.to, s.shares, (s.fx || []).map(f => f.name), (s.soundFx || []).map(f => [f.name, f.p, f.s, f.n])])])]);
    if (key !== mixKey) { mixKey = key; buildMixer(d); }
    if (!(mine >= 0 || myInputs.length)) showFeedback(d);        // the whole band's: not on a player's own page
    { const hh = document.getElementById("hearHouse"); if (hh) hh.classList.toggle("solo", !!d.hearsHouse); }
    let n = 0;
    d.groups.forEach(g => g.strips.forEach(s => {
      const el = mixEls[n++]; if (!el) return;
      if (!el.held) el.level(s.db);
      if (el.on) el.on.classList.toggle("lit", !!s.on);
      if (el.pan && !el.pan.held) el.pan.show((s.pan + 1) / 2, panSay(s.pan));
      el.sends.forEach((k, i) => { const sd = (s.sends || [])[i]; if (sd && k) { el.st.sends[i].pre = sd.pre; if (!k.held) k.show(dbToPos(sd.db), k.text(dbToPos(sd.db))); } });
      el.fx.forEach((b, i) => { const f = (s.fx || [])[i]; if (f) b.classList.toggle("lit", !!f.on); });
      el.soundFx.forEach((b, i) => { const f = (s.soundFx || [])[i]; if (f) b.classList.toggle("lit", !!f.on); });
      if (el.mute) el.mute.classList.toggle("muted", !!s.mute);
      if (el.solo) el.solo.classList.toggle("solo", !!s.solo);
      if (el.pre) { el.pre.classList.toggle("lit", !!s.pre); el.pre.textContent = s.pre ? T("Fixed") : T("Follows"); }
      const pct = meterPct(s.peak);
      el.shown = Math.max(pct, el.shown - 4);                    // falls back gently, like the computer's
      el.bar.style.height = el.shown + "%";
      el.bar.className = el.shown > 98 ? "clip" : el.shown > 85 ? "hot" : "";
      // The loudest lately, held as a mark for a second and a half; at the top, the meter stays red-edged until tapped
      const t = Date.now();
      if (pct >= el.top) { el.top = pct; el.topAt = t; } else if (t - el.topAt > 1500) el.top = Math.max(0, el.top - 4);
      el.hold.style.bottom = "min(" + el.top + "%, 100% - 3px)"; el.hold.style.display = el.top > 1 ? "block" : "none";
      if (pct > 98) el.mt.classList.add("clipped");
    }));
  }
  showTuner(d.tuner);
}
function openTuner(input) {
  tunerOpen = input;
  document.getElementById("tunName").textContent = "";
  document.getElementById("tun").style.display = "flex";
  api("/api/tuner?input=" + input, { method: "POST" }).catch(e => { if (!e.gate) show(e.message); });
  syncMixerPolling();
}
function closeTuner() {
  if (tunerOpen < 0) return;
  tunerOpen = -1;
  document.getElementById("tun").style.display = "none";
  api("/api/tuner?input=-1", { method: "POST" }).catch(() => {});
  syncMixerPolling();
}
function showTuner(t) {
  if (tunerOpen < 0) return;
  const note = document.getElementById("tunNote"), needle = document.getElementById("tunNeedle"), cents = document.getElementById("tunCents");
  if (!t) return;                                  // not open yet: the next poll says
  document.getElementById("tunName").textContent = t.name;
  if (!t.note) { note.textContent = "--"; note.className = ""; needle.style.display = "none"; cents.textContent = T("Play one string"); return; }
  const ok = Math.abs(t.cents) < 3;
  note.textContent = t.note; note.className = ok ? "ok" : "";
  needle.style.display = "block"; needle.className = ok ? "ok" : "";
  needle.style.left = (50 + Math.max(-50, Math.min(50, t.cents))) + "%";
  cents.textContent = (ok ? T("In tune") : t.cents < 0 ? T("{n} cents flat", { n: -t.cents }) : T("{n} cents sharp", { n: t.cents })) + "   " + t.hz.toFixed(1) + " Hz";
}
document.getElementById("tunClose").onclick = closeTuner;
window.addEventListener("pagehide", closeTuner);
document.getElementById("tabMix").onclick = () => { tab = "mixer"; localStorage.setItem("tab", tab); syncTabs(); };

/* The Controls panel, to read from the stand: what every pedal, knob and
   button does, in the laptop's sections. Read-only: Learn needs a hand on
   the keyboard, which is at the laptop. */
/* What is taught is the news; the jobs nothing is taught for fold into one
   row per section, a tap away for anyone looking for something to teach. */
let controlsKey = "", controlsData = null;
const controlsOpen = new Set();
async function loadControls() {
  let data;
  try { data = await api("/api/controls"); } catch (e) { return; }
  const key = JSON.stringify(data);
  if (key === controlsKey) return;
  controlsKey = key; controlsData = data;
  drawControls();
}
function drawControls() {
  const data = controlsData; if (!data) return;
  const host = document.getElementById("controls");
  host.innerHTML = "";
  (data.sections || []).forEach(sec => {
    const d = document.createElement("div"); d.className = "csec";
    const n = document.createElement("div"); n.className = "cname"; n.textContent = sec.name; d.appendChild(n);
    const taught = r => r.what && r.what !== "-";            // "-": a note, like "No mappings in this sound"
    const rows = sec.rows || [], unset = rows.filter(r => !taught(r)), open = controlsOpen.has(sec.name);
    const line = r => {
      const row = document.createElement("div"); row.className = "crow" + (taught(r) ? "" : " unset");
      const job = document.createElement("span"); job.textContent = r.job;
      const what = document.createElement("span"); what.className = "what"; what.textContent = r.what === "-" ? "" : r.what || T("not taught");
      row.appendChild(job); row.appendChild(what); d.appendChild(row);
    };
    rows.filter(taught).forEach(line);
    if (unset.length && (open || unset.length === 1)) unset.forEach(line);
    if (unset.length > 1) {
      const t = document.createElement("button"); t.className = "crow";
      const job = document.createElement("span");
      job.textContent = open ? T("Hide the ones not taught") : unset.length === rows.length ? T("{n} jobs, none taught yet", { n: unset.length }) : T("{n} more, not taught", { n: unset.length });
      const what = document.createElement("span"); what.className = "what"; what.textContent = open ? "\u2303" : "\u203A";
      t.appendChild(job); t.appendChild(what);
      t.onclick = () => { if (open) controlsOpen.delete(sec.name); else controlsOpen.add(sec.name); drawControls(); };
      d.appendChild(t);
    }
    host.appendChild(d);
  });
  const h = document.createElement("p"); h.className = "hint"; h.textContent = T("To teach or change one: the Controls panel on the computer, under the instruments.");
  host.appendChild(h);
}

document.getElementById("tabSongs").onclick = () => { tab = "songs";    localStorage.setItem("tab", tab); syncTabs(); };
document.getElementById("tabProgs").onclick = () => { tab = "programs"; localStorage.setItem("tab", tab); syncTabs(); };
document.getElementById("tabCtrl").onclick  = () => { tab = "controls"; localStorage.setItem("tab", tab); syncTabs(); };

/* The backing track's button and clock, kept current twice a second while the
   song in play has a track and the page is showing. */
let transportUi = null, transportTimer = null;
const mmss = s => { s = Math.max(0, Math.floor(s || 0)); return Math.floor(s / 60) + ":" + String(s % 60).padStart(2, "0"); };
function showTransport(t) {
  if (!transportUi || !t) return;
  const ui = transportUi, list = t.sections || [], sec = list[t.section];

  /* One state, said once, in its colour. */
  const state = t.scenes ? "scenes" : !t.ready ? "loading" : t.countIn ? "counting" : t.vamping ? "vamping" : t.running ? "playing" : "stopped";
  ui.bar.className = "transport " + state;
  ui.word.textContent = { scenes: T("PARTS"), loading: T("LOADING"), counting: T("COUNT-IN"), vamping: T("REPEATING"), playing: T("PLAYING"), stopped: T("STOPPED") }[state];
  ui.song.textContent = t.name || "";

  /* The big button says what a tap does. For a song played by hand it
     steps to the next scene, as the laptop's Next scene does. */
  if (t.scenes) {
    ui.button.textContent = T("Next part") + " ▸"; ui.button.dataset.next = "1";
    ui.button.classList.remove("running");
    ui.button.disabled = !(t.section + 1 < list.length);
  } else {
    delete ui.button.dataset.next; ui.button.textContent = t.running ? "■ " + T("Stop") : "▶ " + T("Play");
    ui.button.classList.toggle("running", !!t.running);
    ui.button.disabled = !t.ready && !t.running;
  }

  /* Where it is. */
  let pos;
  if (t.scenes) pos = sec ? T("{name} — part {part} of {parts}", { name: sec.name, part: t.section + 1, parts: list.length }) : T("No part chosen yet");
  else if (!t.ready) pos = T("Getting the track ready… {percent}%", { percent: Math.round((t.loading || 0) * 100) });
  else if (t.countIn) pos = T("Counting in — the track starts after the count");
  else {
    const where = list.length > 1 && sec ? sec.name + " · " : "";
    pos = where + (t.metronome ? T("click {time}", { time: mmss(t.pos) }) : mmss(t.pos) + " / " + mmss(t.len));
  }
  ui.pos.textContent = pos;
  if (!t.scenes && t.running && t.queued >= 0 && list[t.queued] && t.queued !== t.section) {
    const em = document.createElement("em"); em.textContent = "  " + T("then {name}", { name: list[t.queued].name });
    ui.pos.appendChild(em);
  }

  /* The bar: how far through, and where each section begins. */
  const showBar = !t.scenes && !t.metronome && t.len > 0;
  ui.track.style.display = showBar ? "" : "none";
  if (showBar) {
    ui.fill.style.width = Math.min(100, 100 * (t.pos || 0) / t.len) + "%";
    const tickKey = JSON.stringify([list.map(x => x.start), t.len, t.queued]);
    if (tickKey !== ui.tickKey) {
      ui.tickKey = tickKey;
      ui.track.querySelectorAll(".tick").forEach(x => x.remove());
      list.forEach((x, i) => {
        if (!(x.start > 0)) return;
        const k = document.createElement("div"); k.className = "tick" + (i === t.queued ? " next" : "");
        k.style.left = (100 * x.start / t.len) + "%";
        ui.track.appendChild(k);
      });
    }
  }

  /* A repeating section is let go from a button that is always in the same
     place for a song that has one -- shown when it can be pressed. */
  const hasVamp = !t.scenes && list.some(x => x.vamp);
  ui.vampGo.style.display = hasVamp ? "" : "none";
  ui.vampGo.style.visibility = t.vamping ? "visible" : "hidden";

  if (ui.clickBtn) {
    ui.clickBtn.style.display = t.scenes ? "none" : "";
    ui.clickBtn.classList.toggle("on", !!t.click);
    ui.clickBtn.textContent = t.click ? T("Click: on") : T("Click: off");
  }
  ui.parts = t.parts || [];
  ui.partsBtn.style.display = ui.parts.length ? "" : "none";
  if (partsSheet) partsSheet.refresh();

  /* What tapping a section will do, in words, for the state it is in. */
  ui.caption.textContent = t.scenes ? T("Tap a part and the keyboards change at once.")
    : !t.running ? (sec ? T("Play starts from {name}. Tap another part to start there instead.", { name: sec.name }) : "")
    : t.vamping && t.jumpAt === "end" ? (sec ? T("{name} repeats until you tap End vamp.", { name: sec.name }) : "")
    : t.jumpAt === "bar" ? T("Tap a part to go there on the next bar.")
    : t.jumpAt === "beat" ? T("Tap a part to go there on the next beat.")
    : T("Tap a part to go there when this one ends.");
  ui.caption.style.display = list.length < (t.scenes ? 1 : 2) || !ui.caption.textContent ? "none" : "";

  /* Section buttons, in song order and never moved: redrawn only when
     something about them changes. */
  const key = JSON.stringify([list.map(x => x.name + x.vamp), t.section, t.queued, t.vamping, t.running, t.scenes && editMode]);
  if (key === ui.key) return;
  ui.key = key;
  const host = ui.sections;
  host.innerHTML = "";
  if (t.scenes && editMode && lastState && lastState.canEdit !== false) {
    /* Building a song from the stand: set the sounds, add a scene; set them
       again, add another. Capture refreshes the scene in play. */
    const add = document.createElement("button"); add.className = "go"; add.textContent = T("+ Add part");
    add.onclick = async () => { try { showTransport(await api("/api/scene?do=add", { method: "POST" })); await refresh(true); } catch (e) { if (!e.gate) show(e.message); } };
    host.appendChild(add);
    if (list.length) {
      const cap = document.createElement("button"); cap.className = "go"; cap.textContent = T("Capture this part");
      cap.onclick = async () => { try { showTransport(await api("/api/scene?do=capture", { method: "POST" })); show(T("Part captured: it now holds what is playing."), 2000); } catch (e) { if (!e.gate) show(e.message); } };
      host.appendChild(cap);
    }
  }
  if (list.length < (t.scenes ? 1 : 2)) return;
  list.forEach((x, i) => {
    const b = document.createElement("button");
    const here = i === t.section, next = i === t.queued && !here;
    b.textContent = (x.vamp ? "↻ " : "") + x.name + (next ? " · " + T("next") : "");
    if (t.scenes) b.className = here ? "on" : "";
    else if (!t.running) b.className = here ? "cue" : "";
    else b.className = here ? "on" + (x.vamp && t.vamping ? " vamp" : "") : next ? "queued" : i < t.section ? "past" : "";
    b.onclick = async () => {
      try { showTransport(await api("/api/transport?do=section&index=" + i, { method: "POST" })); }
      catch (e) { if (!e.gate) show(e.message); }
    };
    host.appendChild(b);
  });
}
/* The MIDI files' parts, from the stand: mute one, or open the plugin that
   plays it. What plays each part is chosen in StageRig; here it is read. */
let partsSheet = null;
function showParts() {
  if (!transportUi || !transportUi.parts.length) return;
  const back = document.createElement("div"); back.className = "sheet";
  const card = document.createElement("div"); card.className = "card";
  const t = document.createElement("div"); t.className = "sheet-title"; t.textContent = T("Backing track parts — mute one to play it yourself");
  card.appendChild(t);
  const rows = document.createElement("div"); rows.style.display = "flex"; rows.style.flexDirection = "column"; rows.style.gap = "8px";
  card.appendChild(rows);
  const cancel = document.createElement("button"); cancel.className = "cancel"; cancel.textContent = T("Done");
  cancel.onclick = () => { back.remove(); partsSheet = null; };
  card.appendChild(cancel);
  back.appendChild(card);
  back.onclick = e => { if (e.target === back) { back.remove(); partsSheet = null; } };
  document.body.appendChild(back);

  const refresh = () => {
    rows.innerHTML = "";
    (transportUi ? transportUi.parts : []).forEach(p => {
      const row = document.createElement("div"); row.className = "part" + (p.muted ? " muted" : "");
      const who = document.createElement("div"); who.className = "who";
      who.innerHTML = "<b></b><span></span>";
      who.querySelector("b").textContent = p.name;
      who.querySelector("span").textContent = p.plays && p.plays !== "Nothing" ? T("Plays on: {name}", { name: p.plays }) : T("Plays on: nothing yet (choose it in the song's window (Parts and backing track...) on the computer)");
      row.appendChild(who);
      if (p.slot >= 0) {
        const g = document.createElement("button"); g.textContent = "GUI";
        g.onclick = () => openPluginWindow(p.input, p.slot, -1, p.name, g, "GUI", -1);
        row.appendChild(g);
      }
      const m = document.createElement("button"); m.textContent = p.muted ? T("Unmute") : T("Mute"); if (p.muted) m.className = "on";
      m.onclick = async () => {
        try { showTransport(await api("/api/part?ch=" + p.ch + "&muted=" + (p.muted ? 0 : 1), { method: "POST" })); }
        catch (e) { if (!e.gate) show(e.message); }
      };
      row.appendChild(m);
      rows.appendChild(row);
    });
  };
  partsSheet = { refresh };
  refresh();
}

/* The song's key, picked with a thumb. Two of them: the key it is written
   in -- the chart's, the one the parts were made in -- and the key the band
   plays it in tonight, a number of semitones away. The shift moves either the
   keyboards (the chart stays as written; the same hands sound higher) or, for
   a song with a chord chart that names its key, the chart (shown in the key
   played; the keyboards play as they are). A song with no key can still be
   moved by semitones. Each tap is saved at once and the sheet redraws from
   the state that comes back. */
let keySheet = null;
function semis(n) { return T(Math.abs(n) === 1 ? "{n} semitone" : "{n} semitones", { n: (n > 0 ? "+" : n < 0 ? "−" : "") + Math.abs(n) }); }
function showKeyPicker(songIndex) {
  if (keySheet) { keySheet.back.remove(); keySheet = null; }
  const back = document.createElement("div"); back.className = "sheet";
  const card = document.createElement("div"); card.className = "card";
  const t = document.createElement("div"); t.className = "sheet-title";
  card.appendChild(t);
  const body = document.createElement("div");
  card.appendChild(body);
  const cancel = document.createElement("button"); cancel.className = "cancel"; cancel.textContent = T("Done");
  const close = () => { back.remove(); keySheet = null; };
  cancel.onclick = close;
  card.appendChild(cancel);
  back.appendChild(card);
  back.onclick = e => { if (e.target === back) close(); };
  document.body.appendChild(back);

  const call = async (url) => {
    try { await api(url, { method: "POST" }); await refresh(true); }
    catch (e) { if (!e.gate) show(e.message); }
  };
  const setKey = (root, mode) => call("/api/songkey?song=" + songIndex + "&root=" + root + "&mode=" + mode);
  const setShift = (st, chart) => call("/api/songshift?song=" + songIndex + "&st=" + Math.max(-24, Math.min(24, st)) + "&chart=" + (chart ? 1 : 0));
  let scalesOpen = false;
  const head = (text) => { const h = document.createElement("div"); h.className = "keyhead"; h.textContent = text; body.appendChild(h); };
  const draw = () => {
    const s = lastState; const sg = s && s.songs && s.songs[songIndex];
    if (!sg) { close(); return; }
    const root = sg.key ? sg.keyRoot : -1, mode = sg.key ? sg.keyMode : 0;
    const shift = sg.shift || 0, chart = !!sg.movesChart;
    t.textContent = (sg.name || T("This song")) + (sg.key ? " — " + (shift ? T("plays in {key}", { key: sg.playKey }) : sg.key) : "");
    const oldList = body.querySelector(".scalelist"), keepTop = oldList ? oldList.scrollTop : 0;
    body.innerHTML = "";

    head(sg.key ? T("WRITTEN IN") : T("WRITTEN IN — NOT SET"));
    const roots = document.createElement("div"); roots.className = "keys";
    (s.roots || []).forEach((name, i) => {
      const b = document.createElement("button"); b.textContent = name; if (i === root) b.className = "on";
      b.onclick = () => setKey(i, mode);
      roots.appendChild(b);
    });
    const none = document.createElement("button"); none.textContent = T("None"); none.className = "none" + (root < 0 ? " on" : "");
    none.title = T("Each Scale and Run keeps its own key; a chart is shown as written");
    none.onclick = () => setKey(-1, mode);
    roots.appendChild(none);
    body.appendChild(roots);
    if (root >= 0) {
      /* The scale: one line that opens a list in the sheet -- too many for a
         grid of buttons. Not a <select>: the sheet is redrawn whenever the
         state moves, which shuts a native list under the player's finger.
         This one stays open across a redraw, scrolled where it was. */
      const pick = document.createElement("button"); pick.className = "scalepick" + (scalesOpen ? " open" : "");
      pick.textContent = (s.scales || [])[mode] || T("Scale");
      pick.onclick = () => { scalesOpen = !scalesOpen; draw(); };
      body.appendChild(pick);
      if (scalesOpen) {
        const list = document.createElement("div"); list.className = "scalelist";
        (s.scales || []).forEach((name, i) => {
          const b = document.createElement("button"); b.textContent = name; if (i === mode) b.className = "on";
          b.onclick = () => { scalesOpen = false; setKey(root, i); };
          list.appendChild(b);
        });
        body.appendChild(list);
        list.scrollTop = keepTop;
      }
      const note = document.createElement("div"); note.className = "keyhint"; note.style.marginTop = "4px";
      note.textContent = T("The scale is for the MIDI effects that follow the song's key: Scale, Run and Big band.");
      body.appendChild(note);
    }

    head(T("PLAY IN"));
    if (root >= 0) {
      const play = document.createElement("div"); play.className = "keys";
      const playRoot = ((root + shift) % 12 + 12) % 12;
      (s.roots || []).forEach((name, i) => {
        const b = document.createElement("button"); b.textContent = name;
        b.className = (i === playRoot ? "on" : "") + (i === root && i !== playRoot ? " written" : "");
        // The nearest way there: never more than a tritone up or down.
        b.onclick = () => setShift((((i - root) % 12 + 18) % 12) - 6, chart);
        play.appendChild(b);
      });
      body.appendChild(play);
    }
    const row = document.createElement("div"); row.className = "shiftrow";
    const down = document.createElement("button"); down.textContent = "−"; down.onclick = () => setShift(shift - 1, chart);
    const amt = document.createElement("div"); amt.className = "amt"; amt.textContent = shift ? semis(shift) : T("As written");
    const up = document.createElement("button"); up.textContent = "+"; up.onclick = () => setShift(shift + 1, chart);
    row.appendChild(down); row.appendChild(amt); row.appendChild(up);
    if (shift) { const bk = document.createElement("button"); bk.className = "back"; bk.textContent = root >= 0 ? T("Back to written") : T("No shift"); bk.onclick = () => setShift(0, chart); row.appendChild(bk); }
    body.appendChild(row);

    if (root >= 0 && (sg.chartCanMove || chart)) {
      head(T("THE SHIFT MOVES"));
      const mv = document.createElement("div"); mv.className = "moves";
      [[T("The keyboards"), false], [T("The chart"), true]].forEach(([label, c]) => {
        const b = document.createElement("button"); b.textContent = label; if (c === chart) b.className = "on";
        b.onclick = () => setShift(shift, c);
        mv.appendChild(b);
      });
      body.appendChild(mv);
    }
    const hint = document.createElement("div"); hint.className = "keyhint";
    hint.textContent = root < 0
      ? T("The keyboards sound this many semitones away from what is played. Set the written key to pick the key to play in by name.")
      : chart ? T("The chart is shown in the key played; the keyboards play as they are.")
      : sg.chartCanMove ? T("The chart stays as written; the keyboards sound in the key played.")
      : T("The keyboards sound in the key played. A chord chart with a {key:} line can move instead.");
    body.appendChild(hint);
  };
  keySheet = { back, draw };
  draw();
}

async function pollTransport() {
  try { showTransport(await api("/api/transport")); } catch (e) { /* the next poll is half a second away */ }
}
function syncTransportPolling() {
  const want = token && lastState && (lastState.track || lastState.scenes) && document.visibilityState === "visible";
  if (want && !transportTimer) { transportTimer = setInterval(pollTransport, 500); pollTransport(); }
  if (!want && transportTimer) { clearInterval(transportTimer); transportTimer = null; }
}
document.addEventListener("visibilitychange", syncTransportPolling);

/* The set list. Drawn from the state the page already polls, so it follows a
   footswitch press or a change made on the laptop without doing anything. */
/* The rows of `fresh` take the place of the rows of `live` -- except a row
   that is the same as one already there, which stays where it stands (and is
   only moved if its place changed). Stepping to the next song changes two
   rows and a line of text; the rest of the list is not touched. A row is the
   same when it was built to the same HTML: its handlers hold nothing else. */
function settle(live, fresh) {
  const have = new Map();
  Array.from(live.children).forEach(n => { const k = n._made || ""; if (!have.has(k)) have.set(k, []); have.get(k).push(n); });
  let at = live.firstChild;
  Array.from(fresh.children).forEach(n => {
    if (!n._made) n._made = n.outerHTML;
    const same = have.get(n._made);
    const use = same && same.length ? same.shift() : n;
    if (use === at) at = at.nextSibling; else live.insertBefore(use, at);
  });
  have.forEach(list => list.forEach(n => n.remove()));
}

function renderSets(s) {
  const host = document.getElementById("setview");
  {
    // Only when the set list, its songs or where the show is in it changed: a program picked or a knob turned leaves it alone.
    const { inputs, tempo, revision, setup, ...rest } = s;
    const made = JSON.stringify([rest, editMode, songFilter]);
    if (made === setsKey) return;
    setsKey = made;
  }
  const sets = s.sets || [], songs = s.songs || [];
  if (!sets.length && !songs.length) {
    host.innerHTML = "";
    const e = document.createElement("div"); e.className = "empty";
    e.textContent = T("No songs yet. On the computer, set your sounds and tempo and press + New song in the songs panel. Your songs appear here, and can be put in a set list from here.");
    host.appendChild(e);
    return;
  }

  const wrap = document.createElement("div"); wrap.className = "setwrap";
  const liveWrap = host.querySelector(":scope > .setwrap");
  /* Into the page: the first time as it is, after that row by row. */
  const commit = () => {
    if (!liveWrap) { for (const n of wrap.children) n._made = n.outerHTML; host.innerHTML = ""; host.appendChild(wrap); }
    else {
      settle(liveWrap, wrap);
      for (const n of Array.from(host.children)) if (n !== liveWrap) n.remove();
    }
    const box = host.querySelector("input.find");
    if (box && songFilter && document.activeElement !== box) { box.focus(); box.setSelectionRange(box.value.length, box.value.length); }
  };

  const tKind = s.scenes ? "scenes" : s.track ? "track" : "";
  if (tKind && liveWrap && transportUi && transportUi.kind === tKind && transportUi.bar.parentNode === liveWrap) {
    // The transport that is there stays, with what it is showing: the next poll puts the new song in it.
    wrap.appendChild(transportUi.bar); wrap.appendChild(transportUi.sections); wrap.appendChild(transportUi.caption);
    transportUi.key = ""; transportUi.tickKey = "";
  } else if (s.track || s.scenes) {
    const bar = document.createElement("div"); bar.className = "transport stopped";
    const row = document.createElement("div"); row.className = "trow";
    const b = document.createElement("button"); b.className = "play"; b.textContent = s.scenes ? T("Next part") + " ▸" : "▶ " + T("Play");
    b.onclick = async () => {
      try { showTransport(await api(transportUi && transportUi.button.dataset.next ? "/api/transport?do=next" : "/api/transport?do=toggle", { method: "POST" })); }
      catch (e) { if (!e.gate) show(e.message); }
    };
    const tt = document.createElement("div"); tt.className = "tt";
    const st = document.createElement("div"); st.className = "tstate";
    const word = document.createElement("b"); word.textContent = s.scenes ? T("PARTS") : T("STOPPED");
    const song = document.createElement("span"); song.className = "tsong";
    st.appendChild(word); st.appendChild(song);
    const pos = document.createElement("div"); pos.className = "tpos";
    tt.appendChild(st); tt.appendChild(pos);
    const vampGo = document.createElement("button"); vampGo.className = "vampgo"; vampGo.textContent = T("End vamp") + " ▸";
    vampGo.style.display = "none";
    vampGo.onclick = async () => { try { showTransport(await api("/api/transport?do=next", { method: "POST" })); } catch (e) { if (!e.gate) show(e.message); } };
    const click = document.createElement("button"); click.className = "click"; click.textContent = T("Click: off");
    click.title = T("The metronome in the in-ears, through the song");
    click.onclick = async () => {
      try { showTransport(await api("/api/transport?do=click", { method: "POST" })); }
      catch (e) { if (!e.gate) show(e.message); }
    };
    if (s.scenes) click.style.display = "none";
    const parts = document.createElement("button"); parts.className = "parts"; parts.textContent = T("Track instruments");
    parts.title = T("The backing track's MIDI parts: mute one to play it yourself");
    parts.style.display = "none";
    parts.onclick = showParts;
    row.appendChild(b); row.appendChild(tt); row.appendChild(vampGo); row.appendChild(click); row.appendChild(parts);
    bar.appendChild(row);
    const track = document.createElement("div"); track.className = "tbar"; track.style.display = "none";
    const fill = document.createElement("div"); fill.className = "fill";
    track.appendChild(fill);
    bar.appendChild(track);
    wrap.appendChild(bar);
    const secs = document.createElement("div"); secs.className = "sections";
    wrap.appendChild(secs);
    const cap = document.createElement("div"); cap.className = "sections-help";
    wrap.appendChild(cap);
    transportUi = { bar, button: b, word, song, pos, track, fill, vampGo, sections: secs, partsBtn: parts, clickBtn: click,
                    parts: [], key: "", tickKey: "", caption: cap, kind: tKind };
  } else {
    transportUi = null;
  }

  /* Search, whenever there is more than one song. It used to appear only past
     eight, which meant a five-song setup had a feature it could not discover --
     and a set list you cannot find a song in is the one case where you need to.
     Kept across redraws, because the page repaints every second and a filter
     that cleared itself while you were reading would be worse than none. */
  {
    const row = document.createElement("div"); row.className = "findrow";
    if (songs.length > 1) {
      const box = document.createElement("input");
      box.className = "find"; box.type = "search";
      box.placeholder = editMode ? T("Find a song to add") : T("Find a song");
      box.value = songFilter;
      box.oninput = () => { songFilter = box.value; renderSets(lastState); };
      row.appendChild(box);
    }
    /* Editing the set lists from the stand: add, take out, reorder, make and
       name them. A mode rather than buttons on every row, so a row tapped in
       the heat of a gig only ever starts a song. */
    if (s.canEdit === false) editMode = false;                 // the computer keeps the stand from editing
    const ed = document.createElement("button"); ed.className = "editmode" + (editMode ? " on" : "");
    ed.textContent = editMode ? T("Done") : T("Edit");
    ed.title = editMode ? T("Back to playing") : T("Build or change set lists and parts");
    ed.onclick = () => { editMode = !editMode; renderSets(lastState); if (transportUi) pollTransport(); };
    if (s.canEdit === false) ed.style.display = "none";
    row.appendChild(ed);
    wrap.appendChild(row);
  }

  const matches = (sg) => {
    const q = songFilter.trim().toLowerCase();
    if (!q) return true;
    if ((sg.name || "").toLowerCase().includes(q)) return true;
    if ((sg.notes || "").toLowerCase().includes(q)) return true;
    // The programs too: "kontakt" or "002" is how you find a song you cannot name.
    return (sg.parts || []).some(x =>
      (x.name || "").toLowerCase().includes(q)
      || String(x.program).padStart(3, "0").includes(q)
      || (x.input || "").toLowerCase().includes(q));
  };

  const post = async (path) => {
    try { await api(path, { method: "POST" }); await refresh(true); }
    catch (e) { if (!e.gate) show(e.message); }
  };
  const setEdit = (q) => post("/api/setedit?" + q);

  /* Which set list: a row of them when there is more than one, or none is
     chosen yet, or the lists are being edited. Editing lives here too: a new
     list, and for the one chosen a rename, a copy and a delete. */
  if (editMode || sets.length > 1 || !sets[s.currentSet]) {
    const pick = document.createElement("div"); pick.className = "setpick";
    pick.dataset.k = String(sets.length);
    sets.forEach((st, i) => {
      const b = document.createElement("button");
      b.textContent = st.name || T("Set list {n}", { n: i + 1 });
      if (i === s.currentSet) b.className = "on";
      b.onclick = () => post("/api/setlist?index=" + i);
      pick.appendChild(b);
    });
    if (editMode) {
      const nb = document.createElement("button"); nb.className = "new"; nb.textContent = T("+ New set list");
      nb.onclick = () => { const name = prompt(T("Name for the new set list"), T("Set list {n}", { n: sets.length + 1 })); if (name !== null) setEdit("do=new&name=" + encodeURIComponent(name.trim())); };
      pick.appendChild(nb);
    }
    wrap.appendChild(pick);
  }
  if (editMode && sets[s.currentSet]) {
    const cur = sets[s.currentSet], i = s.currentSet, curName = cur.name || T("Set list {n}", { n: i + 1 });
    const bar = document.createElement("div"); bar.className = "editbar";
    bar.dataset.k = i + ":" + curName + ":" + sets.length;       // what its buttons act on: a row is only kept when that is the same
    const mk = (label, fn) => { const b = document.createElement("button"); b.textContent = label; b.onclick = fn; bar.appendChild(b); };
    mk(T("Rename"), () => { const name = prompt(T("Name for this set list"), curName); if (name !== null && name.trim()) setEdit("do=rename&index=" + i + "&name=" + encodeURIComponent(name.trim())); });
    mk(T("Duplicate"), () => { const name = prompt(T("Name for the copy"), T("{name} copy", { name: curName })); if (name !== null) setEdit("do=duplicate&index=" + i + "&name=" + encodeURIComponent(name.trim())); });
    mk(T("Delete"), () => { if (confirm(T("Delete the set list “{name}”? The songs themselves are kept.", { name: curName }))) setEdit("do=delete&index=" + i); });
    if (s.canAddScene && !s.scenes)
      mk(T("+ First part"), async () => {           // a hand-played song with none yet: its first scene, holding what is loaded now
        try { await api("/api/scene?do=add", { method: "POST" }); await refresh(true); show(T("Part 1 added: it holds what is playing now."), 2000); }
        catch (e) { if (!e.gate) show(e.message); }
      });
    wrap.appendChild(bar);
  }

  const cur = sets[s.currentSet];

  /* One row, used for the set and for the songs outside it. `pos` is the
     position within the set, or -1 for a song that is not in it. */
  const songRow = (sg, songIndex, pos) => {
    const b = document.createElement("button");
    /* The song in play lights up wherever it is: at its position in the set,
       or among the songs outside it when it was tapped there. */
    const playing = songIndex === s.playingSong && (pos < 0 || pos === s.currentSong || !cur || cur.songs[s.currentSong] !== s.playingSong);
    b.className = "song" + (playing ? " on" : "");
    b.dataset.k = songIndex + ":" + pos + ":" + s.currentSet;    // what a tap on it does: a row is only kept when that is the same

    if (pos >= 0) {
      const n = document.createElement("span"); n.className = "n";
      n.textContent = String(pos + 1);
      b.appendChild(n);
    }

    const body = document.createElement("div"); body.className = "songbody";
    const t = document.createElement("div"); t.className = "t";
    t.textContent = sg.name || T("Untitled");
    body.appendChild(t);

    /* What each keyboard plays: on the song being played, and on any song not
       in the set -- there the programs are the only way to tell two songs with
       the same name apart, which a list of captures tends to produce. */
    const named = (sg.parts || []).filter(x => x.name);           // a microphone's empty sound: its number says nothing
    if (named.length) {
      const pl = document.createElement("div"); pl.className = "parts";
      named.forEach((x, n) => {
        if (n) pl.appendChild(document.createTextNode("  \u00b7  "));
        const who = document.createElement("b"); who.textContent = x.input;
        who.style.color = hue(s.inputs.findIndex(inp => inp.name === x.input));
        pl.appendChild(who);
        pl.appendChild(document.createTextNode(": " + String(x.program).padStart(3, "0") + (x.name ? " " + x.name : "")));
      });
      body.appendChild(pl);
    }
    /* The key, and the stage notes. The key is a chip: tap it to change the
       song's key from the stand -- the Scale and Run effects and the chart
       follow at once -- without picking the song again. */
    if (playing) {
      const nt = document.createElement("div"); nt.className = "notes";
      const k = document.createElement("span"); k.className = "key";
      k.textContent = sg.key ? (sg.shift ? sg.playKey + " (" + sg.key + " " + (sg.shift > 0 ? "+" : "\u2212") + Math.abs(sg.shift) + ")" : sg.key)
                             : sg.shift ? semis(sg.shift) : T("Set the key");
      k.title = T("The song's key, and the key it is played in: the Scale and Run effects play in it, a chord chart is shown in it");
      k.onclick = (ev) => { ev.stopPropagation(); showKeyPicker(songIndex); };
      nt.appendChild(k);
      if (sg.notes) nt.appendChild(document.createTextNode("  \u00b7  " + sg.notes));
      body.appendChild(nt);
    }

    b.appendChild(body);
    if (editMode) {
      /* Up, down and out for a song in the set; Add for one outside it. Each
         is one call, saved at once, so there is nothing to confirm or lose. */
      const ctl = document.createElement("span"); ctl.className = "ctl";
      const mk = (label, title, q, off) => {
        const c = document.createElement("span"); c.textContent = label; c.title = title;
        if (off) c.className = "off"; else c.onclick = (ev) => { ev.stopPropagation(); setEdit(q); };
        ctl.appendChild(c);
      };
      const i = s.currentSet;
      if (pos >= 0) {
        mk("\u25b2", T("Earlier"), "do=move&index=" + i + "&pos=" + pos + "&delta=-1", pos === 0);
        mk("\u25bc", T("Later"), "do=move&index=" + i + "&pos=" + pos + "&delta=1", pos >= cur.songs.length - 1);
        mk("\u2715", T("Take out of the set list (the song is kept)"), "do=remove&index=" + i + "&pos=" + pos, false);
      } else {
        mk(T("+ Add"), T("Put it on the end of the set list"), "do=add&index=" + i + "&song=" + songIndex, !sets[i]);
      }
      b.appendChild(ctl);
      b.onclick = null;
      return b;
    }
    if (sg.tempo) {
      const bpm = document.createElement("span"); bpm.className = "bpm";
      bpm.textContent = Math.round(sg.tempo) + " bpm";
      b.appendChild(bpm);
    }
    /* Sheet music, in its own tab that follows the set from then on. A tap
       here must not also pick the song: that is the row's job. */
    if (sg.charts && sg.charts.length) {
      const ch = document.createElement("span"); ch.className = "chart";
      ch.textContent = T("Chart");
      ch.onclick = (ev) => {
        ev.stopPropagation();
        const w = window.open("/chart.html?song=" + songIndex + "&t=" + encodeURIComponent(token), "stagerig-chart");
        if (w) w.focus();
      };
      b.appendChild(ch);
    }

    b.onclick = async () => {
      // A stray tap on the song being played must not start its track over in the middle of it.
      if (playing && s.trackRunning) { show(T("{name} is playing already. Press Stop first to start it over.", { name: sg.name || T("Untitled") }), 2500); return; }
      /* In the set, start there, so the footswitches step from here. Outside
         it, just load the song. */
      const path = pos >= 0 ? "/api/setsong?pos=" + pos : "/api/song?index=" + songIndex;
      try { await api(path, { method: "POST" }); await refresh(true); }
      catch (e) { if (!e.gate) show(e.message); }
    };
    return b;
  };

  if (!cur) {
    const e = document.createElement("div"); e.className = "empty";
    e.textContent = !sets.length ? T("No set list yet: these are all your songs. Edit makes one.")
                  : editMode ? T("Make a set list above, or choose one.") : T("Choose a set list above.");
    wrap.appendChild(e);
    if (!sets.length) {
      songs.map((sg, i) => [sg, i]).filter(([sg]) => matches(sg)).forEach(([sg, i]) => wrap.appendChild(songRow(sg, i, -1)));
    }
    commit(); return;
  }

  let shownInSet = 0;
  cur.songs.forEach((songIndex, pos) => {
    const sg = songs[songIndex];
    if (!sg) return;                       // a set pointing at a song that has gone
    if (!matches(sg)) return;
    wrap.appendChild(songRow(sg, songIndex, pos));
    ++shownInSet;
  });
  if (!shownInSet && songFilter.trim()) {
    const e = document.createElement("div"); e.className = "empty";
    e.textContent = T("No song in this set list matches “{text}”.", { text: songFilter.trim() });
    wrap.appendChild(e);
  }

  // Step buttons, matching the footswitches.
  const step = document.createElement("div"); step.className = "step";
  const mk = (label, dir, disabled) => {
    const b = document.createElement("button");
    b.textContent = label; b.disabled = disabled;
    b.onclick = async () => {
      try { await api("/api/step?dir=" + dir, { method: "POST" }); await refresh(true); }
      catch (e) { if (!e.gate) show(e.message); }
    };
    return b;
  };
  step.appendChild(mk("← " + T("PREV SONG"), -1, s.currentSong < 0 ? s.nextSong <= 0 : s.currentSong === 0));
  step.appendChild(mk(T("NEXT SONG") + " →", 1, s.nextSong < 0));
  if (!editMode) wrap.appendChild(step);

  /* Everything not in this set, underneath. A song you have captured but not
     put in a set is still a song you may want to play -- and before this it
     was invisible from the stand, which looked like the app had lost it. */
  const inSet = new Set(cur.songs);
  const others = songs.map((sg, i) => [sg, i])
                      .filter(([sg, i]) => !inSet.has(i) && matches(sg))
                      .sort((a, b) => (a[0].name || "").localeCompare(b[0].name || "", undefined, { sensitivity: "base" }));
  if (others.length) {
    const h = document.createElement("div"); h.className = "otherhead";
    h.textContent = editMode ? T("SONGS TO ADD  ({n}, A TO Z)", { n: others.length }) : T("SONGS NOT IN THIS SET LIST");
    wrap.appendChild(h);
    others.forEach(([sg, i]) => wrap.appendChild(songRow(sg, i, -1)));
  }

  const where = document.createElement("div"); where.className = "empty";
  where.style.padding = "12px 4px 0";
  const outside = s.playingSong >= 0 && !inSet.has(s.playingSong) && songs[s.playingSong];
  where.textContent = outside
      ? T("Playing “{name}”, outside the set list", { name: songs[s.playingSong].name || T("Untitled") })
        + (s.nextSong >= 0 ? " — " + T("Next goes to song {n}", { n: s.nextSong + 1 }) : "")
      : s.currentSong >= 0
      ? T("Song {n} of {songs}", { n: s.currentSong + 1, songs: cur.songs.length })
      : T(cur.songs.length === 1 ? "{n} song in this set list — tap one to start" : "{n} songs in this set list — tap one to start", { n: cur.songs.length });
  wrap.appendChild(where);

  commit();
  /* The song in play is kept in view: when another comes up -- a tap here, a footswitch, another tablet -- the
     list moves to it. Only then, so that scrolling the list to look ahead is not undone a moment later. */
  const lit = s.playingSong + ":" + s.currentSong + ":" + s.currentSet;
  if (lit !== renderSets.lit) {
    const row = document.querySelector("button.song.on");
    if (!row || row.offsetParent !== null) renderSets.lit = lit;        // (on another tab now: moved to when the list is next drawn in view)
    if (row && row.offsetParent !== null) row.scrollIntoView({ block: "nearest", behavior: "smooth" });
  }
}

/* The audio inputs' meters. Polled only while the page is showing one, ten
   times a second: a meter that lags is no meter, and a page in the background
   has nothing to show it to. The bar's gradient is fixed to the full width,
   so the colour at the end is the colour of that level. */
const meters = {};
let levelTimer = null;
function syncLevelPolling() {
  const want = token && lastState && lastState.inputs && (outLvlShown() || lastState.inputs.some(x => x.audio))
            && document.visibilityState === "visible";
  if (want && !levelTimer) levelTimer = setInterval(pollLevels, 100);
  if (!want && levelTimer) { clearInterval(levelTimer); levelTimer = null; }
}
function meterPct(v) {
  if (!(v > 0.001)) return 0;
  const db = 20 * Math.log10(v);
  return Math.max(0, Math.min(100, (db + 60) / 60 * 100));
}
/* Whose tablet this is: its inputs (by name; none chosen is all of them) and
   its monitor mix (a monitor output, by name). Kept on the tablet, so each
   player's shows their own. */
/* A link can say it too, as it can say the stand: ?mine=Upper,Vocal mic and ?mix=Ears. */
{ const q = new URLSearchParams(location.search);
  try {
    if (q.get("mine") !== null) localStorage.setItem("myInputs", JSON.stringify(q.get("mine").split(",").map(x => x.trim()).filter(x => x)));
    if (q.get("mix") !== null) localStorage.setItem("myMix", q.get("mix").trim());
  } catch (e) {} }
let myInputs = []; try { myInputs = JSON.parse(localStorage.getItem("myInputs") || "[]") || []; } catch (e) {}
let myMixName = ""; try { myMixName = localStorage.getItem("myMix") || ""; } catch (e) {}
function isMine(name) { return !myInputs.length || myInputs.includes(name); }
function myMixOutput() {
  if (!myMixName || !lastState) return -1;
  const m = (lastState.mixes || []).find(x => x.name === myMixName);
  return m ? m.output : -1;
}
function drawMine() {
  const s = lastState; if (!s) return;
  const list = document.getElementById("mineList"); list.textContent = "";
  const names = s.inputs.filter(x => !x.track && !x.stageHidden).map(x => x.name);
  document.getElementById("mineBox").style.display = names.length > 1 ? "" : "none";
  names.forEach(n => {
    const l = document.createElement("label"), c = document.createElement("input");
    c.type = "checkbox"; c.checked = myInputs.includes(n);
    c.onchange = () => {
      myInputs = myInputs.filter(x => x !== n && names.includes(x)); if (c.checked) myInputs.push(n);
      try { localStorage.setItem("myInputs", JSON.stringify(myInputs)); } catch (e) {}
      mixKey = ""; refresh(true);
    };
    l.appendChild(c); l.appendChild(document.createTextNode(n)); list.appendChild(l);
  });
  const sel = document.getElementById("myMixSel"), mixes = s.mixes || [];
  document.getElementById("myMixBox").style.display = mixes.length ? "" : "none";
  sel.textContent = "";
  [{ name: "" }].concat(mixes).forEach(m => { const o = document.createElement("option"); o.value = m.name; o.textContent = m.name || T("No mix of my own"); sel.appendChild(o); });
  sel.value = mixes.some(m => m.name === myMixName) ? myMixName : "";
  sel.onchange = () => { myMixName = sel.value; try { localStorage.setItem("myMix", myMixName); } catch (e) {} mixKey = ""; if (mixTimer) pollMixer(); };
}
/* The output's level along the top bar: shown unless this tablet hid it (the
   tick is in the sheet under the setup's name). */
function outLvlShown() { try { return localStorage.getItem("outLevel") !== "0"; } catch (e) { return true; } }
const outLvl = document.getElementById("outLvl"), outLvlBars = outLvl.querySelectorAll("span");
{ const box = document.getElementById("outLvlShow");
  box.checked = outLvlShown(); outLvl.classList.toggle("on", box.checked);
  box.onchange = () => { try { localStorage.setItem("outLevel", box.checked ? "1" : "0"); } catch (e) {}
                         outLvl.classList.toggle("on", box.checked); syncLevelPolling(); }; }
async function pollLevels() {
  try {
    const r = await api("/api/levels");
    const mine = myMixOutput(), lv = mine >= 0 && r.outs && r.outs[mine] ? r.outs[mine] : r.out;
    if (lv && outLvlShown()) { r.out = lv;
      [r.out.left, r.out.right].forEach((v, k) => { const p = meterPct(v);
        outLvlBars[k].style.width = p + "%"; outLvlBars[k].style.backgroundSize = (p > 0 ? 10000 / p : 100) + "% 100%"; });
      outLvl.classList.toggle("clip", !!r.out.clip);
    }
    (r.levels || []).forEach(l => {
      const m = meters[l.input]; if (!m) return;
      const lp = meterPct(l.left), rp = meterPct(l.right);
      m.l.style.width = lp + "%"; m.l.style.backgroundSize = (lp > 0 ? 10000 / lp : 100) + "% 100%";
      m.r.style.width = rp + "%"; m.r.style.backgroundSize = (rp > 0 ? 10000 / rp : 100) + "% 100%";
      m.root.classList.toggle("clip", !!l.clip);
    });
  } catch (e) { /* a missed poll is nothing; the next one is 100 ms away */ }
}
document.addEventListener("visibilitychange", syncLevelPolling);

/* What changed is what is redrawn. A program picked, a song stepped to, a
   tempo tapped: the number, the name and the lit button change where they
   stand, and nothing else moves -- the page is only built again when what it
   is made of changes (a program named, an input added, a group chosen). */
let progKey = "", setsKey = "";
const progEls = {};
/* The sound's instruments as switches under the keyboard's name. Drawn again on
   every poll that moved: a tap elsewhere, a part change, another tablet. */
function drawLayers(host, i, inp) {
  const layers = inp.layers || [];
  const key = JSON.stringify(layers);
  if (host.dataset.key === key) return;
  host.dataset.key = key;
  host.innerHTML = "";
  host.style.display = layers.length ? "" : "none";
  layers.forEach(l => {
    const b = document.createElement("button");
    b.textContent = l.name;
    b.className = l.on ? "" : "off";
    b.title = l.on ? T("Playing: tap to switch it off") : T("Off: tap to switch it on");
    b.onclick = async () => {
      b.disabled = true;
      try {
        const r = await api("/api/layer?input=" + i + "&slot=" + l.slot, { method: "POST" });
        if (r.error) show(r.error);
        else { b.className = r.on ? "" : "off"; await refresh(true); }
      } catch (e) { if (!e.gate) show(e.message); }
      finally { b.disabled = false; }
    };
    host.appendChild(b);
  });
}

function render(s) {
  lastState = s;
  s.inputs.forEach(inp => { inp.stageHidden = !!inp.hidden; if (!isMine(inp.name)) inp.hidden = true; });
  setupTitle(s.setup);
  marks.render(document.getElementById("bmHost"), s.bookmarks);
  if (s.tempo) showTempo(s.tempo);
  const root = document.getElementById("inputs");
  const made = JSON.stringify([s.inputs.map(inp => [inp.name, !!inp.track, !!inp.hidden, !!inp.audio, inp.programs.map(p => [p.index, p.name, p.what || "", p.group || ""])]), filters]);
  if (made === progKey) {
    s.inputs.forEach((inp, i) => {
      const e = progEls[i];
      if (!e) return;
      e.num.textContent = String(inp.current).padStart(3, "0");
      e.title.textContent = inp.currentName || inp.currentWhat || (inp.audio ? T("Audio passes straight through (no effects)") : T("Empty sound — nothing loaded"));
      e.loading.style.display = inp.loading ? "" : "none";
      if (e.mute) e.mute.show(!!inp.muted);
      e.buttons.forEach((b, index) => b.classList.toggle("on", index === inp.current));
      drawLayers(e.layers, i, inp);
      loadSlots(i);
      loadPanel(i);
    });
    renderSets(s);
    syncTabs();
    return;
  }
  progKey = made;
  for (const k in meters) delete meters[k];
  for (const k in progEls) delete progEls[k];
  // The knob strips are kept as they are: built again, each would blink out until its values came back.
  const oldKnobs = {};
  root.querySelectorAll(".knobs").forEach(k => { oldKnobs[k.dataset.input] = k; });
  root.innerHTML = "";
  {
    const cap = document.createElement("div"); cap.className = "empty"; cap.style.padding = "10px 16px 0"; cap.style.fontSize = "13px";
    cap.textContent = T("Each keyboard's current sound is highlighted. Tap another to switch to it now; the number is its program change. A sound with several instruments shows each under its name: lit plays, dim is off, and a tap switches it for now (the saved sound stays as it is). GUI opens the plugin's own window on this tablet.");
    root.appendChild(cap);
  }
  if (!s.inputs.some(inp => !inp.track && !inp.hidden)) {
    const e = document.createElement("div"); e.className = "empty";
    e.textContent = T("No keyboards or audio inputs are set up on the computer yet.");
    root.appendChild(e);
  }
  s.inputs.forEach((inp, i) => {
    if (inp.track || inp.hidden) return;
    const wrap = document.createElement("div"); wrap.className = "input";
    wrap.style.setProperty("--accent", hue(i));
    const now = document.createElement("div"); now.className = "now";
    now.innerHTML = '<div class="name"></div><div class="prog"><span class="num"></span><span class="title"></span></div>';
    now.querySelector(".name").textContent = inp.name.toUpperCase();
    now.querySelector(".num").textContent = String(inp.current).padStart(3, "0");
    /* An audio input with nothing in the program is not empty: the signal goes straight through. */
    now.querySelector(".title").textContent = inp.currentName || inp.currentWhat || (inp.audio ? T("Audio passes straight through (no effects)") : T("Empty sound — nothing loaded"));

    /* Straight to the plugin's interface from the input's own header. This is
       the thing you reach for mid-set -- the slot rows below are further down
       the page, and on a tablet on a stand that is a scroll you do not want to
       be doing between songs.

       One slot opens it directly; several offer a choice, because a split with
       an organ over a pad has two interfaces and only you know which one you
       meant. Hidden entirely when the program has no plugins to show. */
    const gui = document.createElement("button");
    gui.className = "gui"; gui.textContent = "GUI";
    gui.style.display = "none";
    gui.onclick = () => {
      const list = slotCache[i] || [];
      if (!list.length) return;
      if (list.length === 1) { openPluginWindow(i, list[0].slot, list[0].effect, list[0].name, gui, "GUI", list[0].bus); return; }
      pickSlot(i, list, gui);
    };
    /* Panel: the front panel shown or folded away, remembered on this tablet
       for this keyboard. Folded, every keyboard fits on one screen. */
    const fold = document.createElement("button");
    fold.className = "gui fold";
    fold.textContent = T("Panel");
    fold.title = T("Show or hide this keyboard's front panel");
    const syncFold = () => {
      const shown = !panelFolded(inp.name);
      fold.classList.toggle("on", shown);
      const k = root.querySelector('.knobs[data-input="' + i + '"]');
      if (k) k.style.display = shown ? "" : "none";
    };
    fold.onclick = () => {
      const folding = !panelFolded(inp.name);
      try { localStorage.setItem("panelFolded:" + inp.name, folding ? "1" : ""); } catch (e) {}
      syncFold();
      if (!folding) loadPanel(i);
    };
    now.querySelector(".prog").appendChild(fold);
    now.querySelector(".prog").appendChild(gui);
    /* Mute: a keyboard's notes not played, for when its own sounds are in use.
       Red and "Muted" while it is on, so a silent keyboard explains itself. */
    let mute = null;
    if (!inp.audio && !inp.track) {
      mute = document.createElement("button");
      mute.className = "gui mute";
      mute.show = on => { mute.classList.toggle("on", on); mute.textContent = on ? T("Muted") : T("Mute");
                          mute.title = on ? T("This keyboard's notes are not played: tap to play them again") : T("Stop playing this keyboard's notes (its pedals, knobs and program changes go on working)"); };
      mute.show(!!inp.muted);
      mute.onclick = async () => {
        mute.disabled = true;
        try {
          const r = await api("/api/mute?input=" + i, { method: "POST" });
          if (r.error) show(r.error); else { mute.show(!!r.muted); await refresh(true); }
        } catch (e) { if (!e.gate) show(e.message); }
        finally { mute.disabled = false; }
      };
      now.querySelector(".prog").appendChild(mute);
    }
    guiButtons[i] = gui;
    syncGuiButton(i);

    const loadingEl = document.createElement("div"); loadingEl.className = "loading"; loadingEl.textContent = T("Loading plugins…");
    loadingEl.style.display = inp.loading ? "" : "none"; now.appendChild(loadingEl);
    const layersEl = document.createElement("div"); layersEl.className = "layers"; now.appendChild(layersEl);
    drawLayers(layersEl, i, inp);
    progEls[i] = { num: now.querySelector(".num"), title: now.querySelector(".title"), loading: loadingEl, buttons: new Map(), layers: layersEl, mute: mute };
    if (inp.audio) {
      const m = document.createElement("div"); m.className = "meter";
      m.innerHTML = '<div class="bars"><i><span></span></i><i><span></span></i></div><b></b>';
      now.appendChild(m);
      meters[i] = { root: m, l: m.querySelectorAll("span")[0], r: m.querySelectorAll("span")[1] };
    }
    wrap.appendChild(now);
    /* Which group is being shown, per input. Kept across refreshes so a poll
       does not throw you back to "All" while you are looking for a sound. */
    const groups = [];
    inp.programs.forEach(p => { if (p.group && !groups.includes(p.group)) groups.push(p.group); });

    if (groups.length) {
      const bar = document.createElement("div"); bar.className = "groups";
      const mk = (label, value) => {
        const b = document.createElement("button");
        b.textContent = label;
        if ((filters[i] || "") === value) b.className = "on";
        b.onclick = () => { filters[i] = value; render(lastState); };
        bar.appendChild(b);
      };
      mk(T("All"), "");
      groups.forEach(gname => mk(gname, gname));
      if (inp.programs.some(p => !p.group)) mk(T("Ungrouped"), "\u0000other");
      wrap.appendChild(bar);
    }

    const active = filters[i] || "";
    const grid = document.createElement("div"); grid.className = "grid";
    inp.programs.forEach(p => {
      if (active === "\u0000other") { if (p.group) return; }
      else if (active && p.group !== active) return;
      const b = document.createElement("button");
      b.className = "p" + (p.index === inp.current ? " on" : "");
      b.innerHTML = '<span class="n"></span><span class="t"></span>';
      b.querySelector(".n").textContent = String(p.index).padStart(3, "0");
      b.querySelector(".t").textContent = p.name || p.what || T("Untitled");
      progEls[i].buttons.set(p.index, b);
      b.onclick = async () => {
        try { await api("/api/select?input=" + i + "&program=" + p.index, { method: "POST" }); await refresh(true); show(""); }
        catch (e) { show(e.message); }
      };
      grid.appendChild(b);
    });
    wrap.appendChild(grid);

    let knobs = oldKnobs[i];
    if (!knobs) { knobs = document.createElement("div"); knobs.className = "knobs"; knobs.dataset.input = i; }
    wrap.appendChild(knobs);
    root.appendChild(wrap);
    syncFold();
    loadSlots(i);
    if (!panelFolded(inp.name)) loadPanel(i);
  });
  /* The send effects' own knobs, once for the band, under every input: there
     only when a send's panel is ticked "Show these knobs on the tablet". */
  let sendKnobs = oldKnobs["sends"];
  if (!sendKnobs) { sendKnobs = document.createElement("div"); sendKnobs.className = "knobs"; sendKnobs.dataset.input = "sends"; }
  const sendWrap = document.createElement("div"); sendWrap.className = "input";      // boxed and spaced as an input's is
  sendWrap.appendChild(sendKnobs); root.appendChild(sendWrap);
  loadPanel("sends");

  renderSets(s);
  syncTabs();
}

/* The front panel, as the Stage view on the computer shows it: each
   instrument's level and pan, then the plugin's cutoff, resonance, envelope
   and effects. Horizontal sliders, because a thumb on glass is not a finger
   on a knob. Values follow the plugin once a second unless a thumb is on
   them; a move is sent as it happens, a few times a second at most. */
const knobTouch = {}, panelBusy = {};
async function loadPanel(i) {
  const host = document.querySelector('.knobs[data-input="' + i + '"]');
  if (!host) return;
  if (panelBusy[i]) return;                       // the last one is still on its way: no pile-up behind a busy computer
  panelBusy[i] = true;
  let data;
  try { data = await api("/api/panel?input=" + i); } catch (e) { return; } finally { panelBusy[i] = false; }
  const knobs = data.knobs || [], instruments = data.instruments || [];
  const btns = data.buttons || [];
  const key = JSON.stringify([data.slot, !!data.sounds, data.sound || "", btns.map(b => b.name), instruments.map(s => s.name), data.page, data.pageCount, data.pageName, knobs.map(k => k.id + k.name)]);
  if (host.dataset.key !== key) {
    host.dataset.key = key;
    host.innerHTML = "";
    for (const k in knobTouch) if (k.startsWith(i + "/")) delete knobTouch[k];     // a strip redrawn mid-drag never hears its pointerup
    if (!knobs.length) return;
    const sec = document.createElement("div"); sec.className = "kslot";
    // The instrument the knobs are on -- buttons when the program has more than one -- and the page they are on, with its arrows.
    const title = document.createElement("div"); title.className = "kname";
    if (instruments.length > 1) {
      instruments.forEach(s => {
        const b = document.createElement("button"); b.className = "kinst" + (s.slot === data.slot ? " on" : "");
        b.textContent = s.name; b.disabled = !s.plugin;
        b.onclick = () => api("/api/instrument?input=" + i + "&slot=" + s.slot, { method: "POST" }).then(() => { host.dataset.key = ""; loadPanel(i); }).catch(e => { if (!e.gate) show(e.message); });
        title.appendChild(b);
      });
    } else title.textContent = data.instrument || "";
    if (data.sounds) {
      const sb = document.createElement("button"); sb.className = "kinst snd";
      // The button says which sound is on, so it shows without opening the list.
      sb.textContent = "\u266A " + (data.sound || T("Sounds…"));
      sb.title = T("Choose one of this instrument's sounds");
      sb.onclick = () => openSounds(i, data.slot);
      title.appendChild(sb);
    }
    if (data.pageCount > 0) {
      const pg = document.createElement("span"); pg.className = "kpage";
      const mk = (txt, dir) => { const b = document.createElement("button"); b.textContent = txt; b.disabled = data.pageCount < 2;
        b.onclick = () => api("/api/page?input=" + i + "&dir=" + dir, { method: "POST" }).then(() => { host.dataset.key = ""; loadPanel(i); }).catch(e => { if (!e.gate) show(e.message); }); return b; };
      pg.appendChild(mk("‹", -1));
      const lbl = document.createElement("span"); lbl.textContent = (data.pageCount > 1 ? T("Page {page}/{pages}", { page: data.page + 1, pages: data.pageCount }) + ": " : "") + data.pageName; pg.appendChild(lbl);
      pg.appendChild(mk("›", 1));
      title.appendChild(pg);
    }
    sec.appendChild(title);
    if (btns.length) {
      const row = document.createElement("div"); row.className = "kbtns";
      btns.forEach((bt, n) => {
        const b = document.createElement("button"); b.textContent = bt.name; b.dataset.btn = n;
        b.classList.toggle("on", !!bt.on);
        b.onclick = () => {
          const on = !b.classList.contains("on");
          b.classList.toggle("on", on); b.dataset.at = Date.now();          // at once; the poll confirms it
          api("/api/knob?input=" + i + "&program=" + data.program + "&slot=" + data.slot + "&id=b:" + n + "&value=" + (on ? "1" : "0"), { method: "POST" })
            .catch(e => { b.classList.toggle("on", !on); if (!e.gate) show(e.message); });
        };
        row.appendChild(b);
      });
      sec.appendChild(row);
    }
    const grid = document.createElement("div"); grid.className = "kgrid"; sec.appendChild(grid);
    let group = "";
    knobs.forEach(k => {
      if (!k.name && k.value < 0) return;                 // a knob that turns nothing: a place on the keyboard, nothing to show here
      if (k.group && k.group !== group) {                 // an effect chain's own knobs, under its name: tap the name to fold them away
        group = k.group;
        const g = group;
        const h = document.createElement("button"); h.className = "kgroup"; h.dataset.group = g;
        h.onclick = () => {
          try { localStorage.setItem(groupKey(i, g), groupFolded(i, g) ? "0" : "1"); } catch (e) {}
          host.dataset.key = ""; loadPanel(i);
        };
        grid.appendChild(h);
      }
      const row = document.createElement("label"); row.className = "knob" + (k.value < 0 ? " off" : "");
      if (group && groupFolded(i, group)) row.style.display = "none";
      if (k.switch) {
        // A two-state parameter (a Leslie's slow/fast) is a button, not a slider: one tap flips it.
        row.innerHTML = '<span class="kn"></span><button class="ksw"></button><span class="kv"></span>';
        row.querySelector(".kn").textContent = k.name || "-";
        const b = row.querySelector(".ksw"); b.dataset.id = k.id;
        b.onclick = (e) => { e.preventDefault(); const on = b.classList.contains("on");
          api("/api/knob?input=" + i + "&program=" + data.program + "&slot=" + data.slot + "&id=" + encodeURIComponent(k.id) + "&value=" + (on ? "0" : "1"), { method: "POST" })
            .then(() => { b.classList.toggle("on", !on); b.textContent = on ? T("Off") : T("On"); }).catch(e => { if (!e.gate) show(e.message); }); };
        grid.appendChild(row); return;
      }
      row.innerHTML = '<span class="kn"></span><input type="range" min="0" max="1000"><span class="kv"></span>';
      row.querySelector(".kn").textContent = k.name || "-";
      const r = row.querySelector("input");
      r.dataset.id = k.id; r.disabled = k.value < 0;
      const tkey = i + "/" + k.id;
      let timer = null, pending = null;
      const send = () => {
        const v = pending; pending = null; timer = null;
        api("/api/knob?input=" + i + "&program=" + data.program + "&slot=" + data.slot + "&id=" + encodeURIComponent(k.id) + "&value=" + v, { method: "POST" }).catch(e => { if (!e.gate) show(e.message); });
      };
      r.oninput = () => {
        pending = (r.value / 1000).toFixed(3);
        row.querySelector(".kv").textContent = k.id === "level" || k.id.startsWith("s:") ? dbText(r.value / 1000) : k.id === "pan" ? panText(r.value / 1000) : Math.round(r.value / 10) + "%";
        r.style.setProperty("--p", r.value / 10 + "%");
        if (!timer) timer = setTimeout(send, 60);
      };
      r.onpointerdown = () => { knobTouch[tkey] = true; };
      r.onpointerup = r.onpointercancel = () => { setTimeout(() => { delete knobTouch[tkey]; }, 300); };
      grid.appendChild(row);
    });
    host.appendChild(sec);
  }
  /* Each group's name, with how it stands: folded or open, and -- folded --
     how many of its switches are off, so nothing switched off hides unseen. */
  host.querySelectorAll("button.kgroup").forEach(h => {
    const g = h.dataset.group, folded = groupFolded(i, g);
    const off = knobs.filter(k => k.group === g && k.switch && k.value >= 0 && k.value < 0.5).length;
    h.textContent = (folded ? "\u25B8 " : "\u25BE ") + g + (folded && off ? " · " + T("{n} off", { n: off }) : "");
    h.classList.toggle("warn", folded && off > 0);
  });
  btns.forEach((bt, n) => {
    const b = host.querySelector('button[data-btn="' + n + '"]');
    if (b && !(b.dataset.at && Date.now() - b.dataset.at < 1500)) b.classList.toggle("on", !!bt.on);     // not while a tap is on its way
  });
  knobs.forEach(k => {
    const tkey = i + "/" + k.id;
    if (knobTouch[tkey] || k.value < 0) return;
    if (k.switch) {
      const b = host.querySelector('button[data-id="' + k.id + '"]');
      if (b) { b.classList.toggle("on", k.value >= 0.5); b.textContent = k.text || (k.value >= 0.5 ? T("On") : T("Off")); }
      return;
    }
    const r = host.querySelector('input[data-id="' + k.id + '"]');
    if (!r) return;
    r.value = Math.round(k.value * 1000);
    r.style.setProperty("--p", r.value / 10 + "%");
    r.parentElement.querySelector(".kv").textContent = k.text;
  });
}
const dbText = v => { const db = -60 + v * 72; return db <= -59.9 ? "off" : (db >= 0 ? "+" : "") + db.toFixed(1) + " dB"; };
const panText = v => { const p = Math.round((v * 2 - 1) * 50); return p === 0 ? "C" : p < 0 ? "L " + (-p) : "R " + p; };
/* Whether this tablet keeps a keyboard's front panel folded away, by the
   keyboard's name so it survives a reload and another setup's order. */
function panelFolded(name) {
  try { return localStorage.getItem("panelFolded:" + name) === "1"; } catch (e) { return false; }
}
/* A group of knobs within a panel, folded or open on this tablet. An input's
   own effects and the send effects start folded: set at the soundcheck, then
   left alone. */
function groupKey(i, g) {
  const who = i === "sends" ? "sends" : (lastState && lastState.inputs[i] ? lastState.inputs[i].name : i);
  return "groupFolded:" + who + ":" + g;
}
function groupFolded(i, g) {
  let v = null;
  try { v = localStorage.getItem(groupKey(i, g)); } catch (e) {}
  return v === null || v === "" ? (g === T("Input effects") || i === "sends") : v === "1";
}
function pollPanels() {
  if (tab !== "programs" || document.visibilityState !== "visible" || !lastState) return;
  lastState.inputs.forEach((inp, i) => { if (!inp.track && !inp.hidden && !panelFolded(inp.name)) loadPanel(i); });
  loadPanel("sends");
}

// ---- controls ---------------------------------------------------------------
// Fetched separately from the sound list: the programs change rarely, the
// parameter values change while you are touching them.
/* What each input's current program has in it, so the header button knows
   whether to open a window, offer a choice, or stay hidden. Filled by
   loadSlots, which the page already calls for every input on each render. */
const slotCache = {};
const guiButtons = {};

function syncGuiButton(i) {
  const b = guiButtons[i];
  if (!b) return;
  const n = (slotCache[i] || []).length;
  b.style.display = n ? "" : "none";
  b.textContent = "GUI";
}

/* Which instrument's window, when a program has more than one. A small sheet
   rather than a dropdown: it is chosen with a thumb, at arm's length. */
function pickSlot(i, list, btn) {
  const back = document.createElement("div"); back.className = "sheet";
  const card = document.createElement("div"); card.className = "card";
  const t = document.createElement("div"); t.className = "sheet-title";
  t.textContent = T("Open which plugin's window?");
  card.appendChild(t);

  list.forEach(sl => {
    const b = document.createElement("button");
    b.textContent = sl.name;
    b.onclick = () => { back.remove(); openPluginWindow(i, sl.slot, sl.effect, sl.name, btn, "GUI", sl.bus); };
    card.appendChild(b);
  });

  const cancel = document.createElement("button");
  cancel.className = "cancel"; cancel.textContent = T("Cancel");
  cancel.onclick = () => back.remove();
  card.appendChild(cancel);

  back.appendChild(card);
  back.onclick = e => { if (e.target === back) back.remove(); };
  document.body.appendChild(back);
}

/* Opens a plugin's own window, mirrored. Some plugins cannot be followed any
   other way -- Kontakt reports nothing when you move a drawbar in it -- so this
   shows the real thing rather than a guess at its state.

   Shared by the button in each input's header and the one on each slot, so both
   land on the same tab for the same plugin. */
async function openPluginWindow(i, slot, effect, fallbackName, btn, restore, bus) {
  const was = btn.textContent;
  btn.textContent = "...";
  btn.disabled = true;
  if (effect === undefined || effect === null) effect = -1;
  if (bus === undefined || bus === null) bus = -1;
  try {
    const r = await api("/api/pluginview?input=" + i + "&slot=" + slot + "&effect=" + effect + "&bus=" + bus, { method: "POST" });
    if (r.error) { show(r.error); return; }
    /* This browser is on the computer itself: the plugin's real window has
       just come up on this screen, above the browser. No tab to open. */
    if (r.local) { show(T("Opened on this screen. Close its window when you are done."), 4000); return; }
    /* Through this same port: a stream on a port of its own would need its own
       hole in the firewall, which is precisely what left the tab loading
       forever the first time. */
    /* Name the tab after the sound, not the plugin: on a tablet the tab strip
       shows a few characters, and "Oye Como" says which one this is where
       "Kontakt 8" does not when three programs all use Kontakt.

       The name is also the window target, so pressing it again for the same
       slot brings that tab forward instead of opening another one. Browsers key
       window targets by name, so this costs nothing. */
    const state = lastState && lastState.inputs && lastState.inputs[i];
    const label = state ? (state.currentName || state.currentWhat || T("Sound {n}", { n: state.current })) : fallbackName;
    const target = bus >= 0 ? "stagerig-output-" + bus + "-fx" + effect
                            : "stagerig-plugin-" + i + "-" + slot + (effect >= 0 ? "-fx" + effect : "");

    const base = "/view/" + r.port;
    const url = base + "/plugin.html?path="
              + encodeURIComponent(base.slice(1) + "/websockify")
              + "&title=" + encodeURIComponent(label)
              + "&t=" + encodeURIComponent(token);

    const tab = window.open(url, target);
    if (tab) tab.focus();
  } catch (e) {
    if (!e.gate) show(e.message);
  } finally {
    btn.textContent = restore || was;
    btn.disabled = false;
  }
}

/* What this input's current program has loaded. Nothing is drawn for it: the
   only thing that needs to know is the GUI button in the header, which uses it
   to decide between opening a window, asking which instrument, and hiding. */
async function loadSlots(i) {
  try {
    const data = await api("/api/slots?input=" + i);
    slotCache[i] = data.slots;
  } catch (e) {
    if (e.gate) throw e;
    slotCache[i] = [];
  }
  syncGuiButton(i);
}

/* The poll: once a second, redrawn only when the revision moved. The meters,
   the transport and the knobs have their own timers, started and stopped here. */
async function refresh(force) {
  try {
    const s = await api("/api/state");
    if (languageMoved(s)) return;
    if (force || s.revision !== rev) { rev = s.revision; render(s); if (keySheet) keySheet.draw(); }
    syncLevelPolling();
    syncTransportPolling();
    pollPanels();
    if (tab === "controls") loadControls();
  } catch (e) {
    if (e.gate) askForCode(T("That code did not match the one in the Tablets window on the computer. Try again."));
    else show(e.message);
  }
}
document.getElementById("panic").onclick = async () => {
  try { await api("/api/panic", { method: "POST" }); show(T("PANIC sent: every note stopped, and the backing track."), 2000); }
  catch (e) { if (!e.gate) show(e.message); }
};
stringsReady.then(() => { if (token) refresh(true); else askForCode(""); });
setInterval(() => { if (token) refresh(false); }, 1000);

// Registering this is what makes a browser offer "install" / "Add to Home
// Screen" as a prompt rather than something buried in a menu.
if ('serviceWorker' in navigator)
  addEventListener('load', () => navigator.serviceWorker.register('/sw.js').catch(() => {}));
</script></body></html>)HTML";

static const char* kManifest = R"JSON({
  "name": "StageRig", "short_name": "StageRig",
  "start_url": ".", "display": "standalone",
  "background_color": "#000712", "theme_color": "#000712",
  "icons": [
    { "src": "/icon-192.png", "sizes": "192x192", "type": "image/png", "purpose": "any" },
    { "src": "/icon.png", "sizes": "256x256", "type": "image/png", "purpose": "any" },
    { "src": "/icon-512.png", "sizes": "512x512", "type": "image/png", "purpose": "any" },
    { "src": "/icon-512.png", "sizes": "512x512", "type": "image/png", "purpose": "maskable" }
  ]
})JSON";

/** The chosen look (Theme.h) as the tablet page's variables. */
/** What to call a program nobody has named: the instruments in it, or its
    effects when it has no instrument (an audio input's program). */
static String whatIsIn (const ProgramDef& program)
{
    StringArray names;
    for (const auto& slot : program.slots) names.add (slot.displayName());
    if (names.isEmpty())
        for (const auto& effect : program.effects) names.add (effect.displayName());
    names.removeEmptyStrings();
    names.removeDuplicates (false);      // two of the same instrument are still that instrument
    return names.joinIntoString (" + ");
}

static String lookCss (PropertiesFile& settings)
{
    const auto l = perf::theme::findLook (settings.getFile().getParentDirectory(), settings.getValue ("look"));
    auto hex = [] (Colour c) { return "#" + c.toDisplayString (false).toLowerCase(); };
    auto faint = [&hex] (Colour c, float alpha) { return hex (c) + String::toHexString ((int) (alpha * 255.0f)).paddedLeft ('0', 2); };
    return ":root { --bg:" + hex (l.bgDark) + "; --panel:" + hex (l.bgPanel) + "; --row:" + hex (l.bgRow) + "; --raise:" + hex (l.bgRaised)
         + "; --line:" + hex (l.bgPanel.interpolatedWith (l.border, 0.5f)) + "; --border:" + hex (l.border)
         + "; --accent:" + hex (l.accent) + "; --on-accent:" + hex (l.bgDark) + "; --text:" + hex (l.text) + "; --dim:" + hex (l.textDim)
         + "; --faint:" + hex (l.textDim.interpolatedWith (l.bgRow, 0.45f)) + "; --amber:" + hex (l.amber) + "; --on-amber:" + hex (l.bgDark)
         + "; --gold:" + hex (l.gold) + "; --note:" + hex (l.gold) + "; --track:" + hex (l.accentDim.interpolatedWith (l.border, 0.4f))
         + "; --glow-a:" + (l.glow ? faint (l.accent, 0.24f) : String ("transparent"))
         + "; --glow-b:" + (l.glow ? faint (l.amber, 0.20f) : String ("transparent")) + "; }";
}

//==============================================================================
RemoteServer::RemoteServer (Engine& e, PropertiesFile& s)
    : Thread ("stagerig-remote"), engine (e), settings (s)
{
    engine.addListener (this);
}

RemoteServer::~RemoteServer()
{
    alive->store (false);
    engine.removeListener (this);
    stop();
}

/* The stand. One song's chart, full screen, following the set: when the
   song changes -- footswitch, tablet, program change -- this page moves to
   the new song's chart by itself, like a stand that turns its own pages.
   A PDF that has been rendered is shown a page at a time (tap the right
   third or swipe for the next page, the left third for the previous); one
   that has not is handed to the browser. Images stretch to the width and
   pinch to zoom. Text is monospace; ChordPro gets its chords set above
   the words. */
static const char* kChartHtml = R"HTML(<!DOCTYPE html>
<html lang="en"><head>
<meta charset="utf-8">
<meta name="viewport" content="width=device-width,initial-scale=1,maximum-scale=5,user-scalable=yes,viewport-fit=cover">
<meta name="theme-color" content="#000712">
<meta name="mobile-web-app-capable" content="yes">
<meta name="apple-mobile-web-app-capable" content="yes">
<link rel="icon" type="image/png" sizes="32x32" href="/icon-32.png">
<link rel="icon" type="image/png" sizes="192x192" href="/icon-192.png">
<link rel="apple-touch-icon" href="/icon-192.png">
<title>Chart</title>
<style>
  :root { color-scheme: dark; }
  html,body { margin:0; padding:0; background:#000712; color:#e9e4dc;
              font-family:system-ui,-apple-system,"Segoe UI",Roboto,sans-serif; }
  #bar { position:sticky; top:0; z-index:5; display:flex; align-items:center; gap:10px; padding:8px 12px;
         background:#001025; border-bottom:1px solid #0d1c33; }
  #bar a, #bar button { background:#0d1c33; color:#e9e4dc; border:0; border-radius:10px; padding:8px 14px;
                        font-size:15px; font-weight:600; text-decoration:none; }
  #bar button.on { background:#0087fc; color:#000712; }
  #title { flex:1; font-size:17px; font-weight:700; white-space:nowrap; overflow:hidden; text-overflow:ellipsis; }
  #tabs { display:flex; gap:6px; padding:8px 12px; flex-wrap:wrap; }
  #tabs:empty { display:none; }
  #tabs button { background:#0d1c33; color:#9aa9bc; border:0; border-radius:8px; padding:6px 12px; font-size:14px; }
  #tabs button.on { background:#1a3555; color:#faf4eb; }
  #page { min-height:70vh; overflow-x:auto; }
  /* A page that is a picture is as wide as the screen times the zoom chosen on this tablet (the - and + in the bar). */
  #page img { display:block; width:calc(100% * var(--zoom, 1)); max-width:none; height:auto; margin:0 auto; background:#faf4eb; }
  #bar button.zoom { padding:8px 13px; font-size:17px; line-height:1; display:none; }
  #bar select { background:#0d1c33; color:#e9e4dc; border:0; border-radius:10px; padding:8px 8px; font-size:15px; font-weight:600;
                max-width:9.5em; display:none; }
  #page iframe { display:block; width:100%; height:calc(100vh - 60px); border:0; background:#faf4eb; }
  #page pre { margin:0; padding:16px; font:15px/1.45 ui-monospace,Menlo,Consolas,monospace; white-space:pre-wrap;
              background:#fbf8f1; color:#1b1b1b; min-height:70vh; }
  #page pre .c { color:#9b2d2d; font-weight:700; }
  #page pre .d { color:#6b5e3c; font-style:italic; }
  #gpParts { display:flex; flex-wrap:wrap; gap:6px; padding:8px 10px 0; background:#faf4eb; }
  #gpParts:empty { display:none; }
  #gpParts button { background:#e6dccb; color:#0d1c33; border:0; border-radius:9px; padding:7px 12px; font-size:14px; font-weight:600; }
  #gpParts button.on { background:#0d1c33; color:#faf4eb; }
  #gpParts label { margin-left:auto; color:#0d1c33; font-size:14px; font-weight:600; display:flex; align-items:center; gap:6px; }
  #gpParts select { background:#e6dccb; color:#0d1c33; border:0; border-radius:9px; padding:7px 8px; font-size:14px; font-weight:600; }
  #empty { padding:40px 20px; text-align:center; color:#9aa9bc; font-size:18px; }
  #nav { position:fixed; left:0; right:0; bottom:0; display:flex; justify-content:space-between; padding:10px 12px;
         pointer-events:none; }
  #nav button { pointer-events:auto; background:#0d1c33cc; color:#faf4eb; border:0; border-radius:12px; padding:12px 18px;
                font-size:16px; font-weight:700; }
  #nav span { align-self:center; background:#0d1c33cc; border-radius:10px; padding:6px 12px; font-size:14px; }
</style></head>
<body>
<div id="bar">
  <a id="back" href="/">&#8592; StageRig</a>
  <div id="title"></div>
  <span class="bms" id="bmHost"></span>
  <select id="stand" title="Which stand this tablet is: its charts open by themselves, song after song" data-trtitle></select>
  <button id="zoomOut" class="zoom" title="Smaller" data-trtitle>&#8722;</button>
  <button id="zoomIn" class="zoom" title="Larger" data-trtitle>+</button>
  <button id="follow" class="on" title="Move to each song's chart as the set moves" data-trtitle data-tr>Follow</button>
</div>
<div id="tabs"></div>
<div id="page"></div>
<div id="nav" style="display:none"><button id="prev">&#8249; <span data-tr>Prev</span></button><span id="where"></span><button id="next"><span data-tr>Next</span> &#8250;</button></div>
<script>
)HTML" STAGERIG_REMOTE_API_JS STAGERIG_BOOKMARKS_JS R"HTML(
document.getElementById("back").href = "/?t=" + encodeURIComponent(token);
const withToken = (u) => u + "?t=" + encodeURIComponent(token);
const esc = (t) => t.replace(/[&<>"']/g, (ch) => ({"&":"&amp;","<":"&lt;",">":"&gt;","\"":"&quot;","'":"&#39;"}[ch]));

let follow = true;
let song = parseInt(new URLSearchParams(location.search).get("song") || "-1", 10);
let chart = parseInt(new URLSearchParams(location.search).get("c") || "0", 10);
let pageNo = 1, state = null, shownKey = "";

/* This tablet's stand: the chart that is for it is the one opened, here and each time the set moves to another
   song. A chart is for a stand because StageRig was told so ("For" in the chart window), or failing that because
   its name says so; a tab is for it when one of its parts is. A tab tapped by hand stays until the song changes. */
let myStand = ""; try { myStand = localStorage.getItem("stand") || ""; } catch (e) {}
let pick = new URLSearchParams(location.search).get("c") === null;      // the chart is still to be chosen for the stand
const norm = (t) => " " + String(t || "").toLowerCase().replace(/[^a-z0-9]+/g, " ").trim() + " ";
function standPart(c) {
  if (!myStand || !(c.kind === "guitarpro" || c.kind === "musicxml")) return -1;
  const me = norm(myStand), whose = c.partStands || [];
  const given = whose.findIndex((x) => x && norm(x) === me);
  return given >= 0 ? given : (c.parts || []).findIndex((n, k) => !whose[k] && norm(n) === me);
}
function standChart(sg) {
  if (!myStand) return -1;
  const me = norm(myStand);
  let i = sg.charts.findIndex((c) => c.stand && norm(c.stand) === me);
  if (i < 0) i = sg.charts.findIndex((c) => standPart(c) >= 0);
  if (i < 0) i = sg.charts.findIndex((c) => !c.stand && norm(c.title).includes(me));
  return i;
}
function showStands(s) {
  const sel = document.getElementById("stand"), names = (s.stands || []).slice();
  if (myStand && !names.some((n) => norm(n) === norm(myStand))) names.push(myStand);
  const sig = names.join("\n") + "\n\n" + myStand;
  if (sel.dataset.sig === sig) return;
  sel.dataset.sig = sig;
  sel.innerHTML = "";
  [["", T("I play…")], ...names.map((n) => [n, n])].forEach(([v, name]) => { const o = document.createElement("option"); o.value = v; o.textContent = name; sel.appendChild(o); });
  sel.value = names.find((n) => norm(n) === norm(myStand)) || "";
  sel.style.display = names.length ? "block" : "none";
}
document.getElementById("stand").onchange = (ev) => {
  myStand = ev.target.value;
  try { localStorage.setItem("stand", myStand); } catch (e) {}
  pick = true; pageNo = 1; shownKey = ""; showChart().then(zoomShown);
};

/* Zoom, for a chart that is a picture: a PDF's pages, written music, a tab, an image. Kept on this tablet, since
   it is this tablet's screen and this player's eyes; the page scrolls sideways when it is wider than the screen. */
let zoom = parseFloat(localStorage.getItem("chartZoom") || "1");
if (!(zoom >= 0.5 && zoom <= 4)) zoom = 1;
function setZoom(z) {
  zoom = Math.min(4, Math.max(0.5, Math.abs(z - 1) < 0.06 ? 1 : z));
  localStorage.setItem("chartZoom", String(zoom));
  document.getElementById("page").style.setProperty("--zoom", String(zoom));
}
setZoom(zoom);
document.getElementById("zoomOut").onclick = () => setZoom(zoom / 1.25);
document.getElementById("zoomIn").onclick = () => setZoom(zoom * 1.25);
// The buttons are there while there is a picture to zoom.
function zoomShown() {
  const yes = !!document.querySelector("#page img");
  for (const id of ["zoomOut", "zoomIn"]) document.getElementById(id).style.display = yes ? "inline-block" : "none";
}

document.getElementById("follow").onclick = () => {
  follow = !follow;
  document.getElementById("follow").className = follow ? "on" : "";
};

/* ChordPro: [C]chords inside the words become a line of chords above them,
   placed by character so a monospace face lines them up. Directives in
   braces become a title, a subtitle or a comment; the rest are dropped. */
function renderChordPro(text) {
  const out = [];
  for (const raw of text.split(/\r?\n/)) {
    const line = raw.replace(/\s+$/, "");
    const m = line.match(/^\{\s*([a-z_]+)\s*:?\s*(.*?)\s*\}$/i);
    if (m) {
      const k = m[1].toLowerCase(), v = esc(m[2]);
      if (k === "title" || k === "t") out.push('<span class="d" style="font-size:20px;font-weight:700;font-style:normal">' + v + "</span>");
      else if (k === "subtitle" || k === "st" || k === "artist") out.push('<span class="d">' + v + "</span>");
      else if (k === "comment" || k === "c" || k === "ci" || k === "cb") out.push('<span class="d">(' + v + ")</span>");
      continue;
    }
    if (line.indexOf("[") < 0) { out.push(esc(line)); continue; }
    let chords = "", words = "";
    const re = /\[([^\]]*)\]/g; let last = 0, mm;
    while ((mm = re.exec(line)) !== null) {
      words += line.slice(last, mm.index);
      while (chords.length < words.length) chords += " ";
      chords += mm[1] + " ";
      last = re.lastIndex;
    }
    words += line.slice(last);
    out.push('<span class="c">' + esc(chords.replace(/\s+$/, "")) + "</span>");
    out.push(esc(words));
  }
  return out.join("\n");
}

async function showChart() {
  const s = state; if (!s) return;
  const sg = (s.songs || [])[song];
  const page = document.getElementById("page"), tabs = document.getElementById("tabs"), nav = document.getElementById("nav");
  document.getElementById("title").textContent = sg ? (sg.name || T("Untitled")) : "";
  if (!sg || !sg.charts || !sg.charts.length) {
    tabs.innerHTML = ""; nav.style.display = "none";
    page.innerHTML = '<div id="empty">' + esc(sg ? T("No chart for this song") : T("No song is playing")) + "</div>";
    shownKey = ""; return;
  }
  let mine = standChart(sg);
  if (pick) {
    /* A tab's parts are known once it is drawn: until then a part that is the stand's by its name cannot be
       found, so the choice is made again when they arrive. */
    const waiting = mine < 0 && sg.charts.some((cc) => cc.kind === "guitarpro" && !cc.parts && !cc.error);     // (a score's are known at once)
    if (mine >= 0) chart = mine;
    pick = !!myStand && waiting;
  }
  if (chart < 0 || chart >= sg.charts.length) chart = 0;
  if (myStand && mine < 0) document.getElementById("title").textContent = T("{name} – no chart for {stand}", { name: sg.name || T("Untitled"), stand: myStand });
  const c = sg.charts[chart];
  const key = song + "/" + chart + "/" + (c.pages || 0) + "/" + pageNo + "/" + (c["in"] || "") + "/" + (c.error || "") + "/" + (c.from === undefined ? "" : c.from)
              + "/" + (c.pagesBy || []).join(",") + "/" + (c.parts ? gpPart(c) + (c.frets ? "m" : "") : "") + "/" + (c.errorBy || []).join(",");
  if (key === shownKey) return;          // nothing new to draw
  shownKey = key;

  tabs.innerHTML = ""; nav.style.display = "none";
  if (sg.charts.length > 1) {
    sg.charts.forEach((cc, i) => {
      const b = document.createElement("button"); b.textContent = cc.title; b.className = i === chart ? "on" : "";
      b.onclick = () => { chart = i; pick = false; pageNo = 1; shownKey = ""; showChart().then(zoomShown); };
      tabs.appendChild(b);
    });
  }

  if (c.kind === "pdf" && c.pages > 0) {
    if (pageNo > c.pages) pageNo = c.pages;
    page.innerHTML = '<img src="' + withToken(c.url + "/page/" + pageNo) + '" alt="page ' + pageNo + '">';
    if (c.pages > 1) {
      nav.style.display = "flex";
      document.getElementById("where").textContent = pageNo + " / " + c.pages;
      if (pageNo < c.pages) new Image().src = withToken(c.url + "/page/" + (pageNo + 1));   // have the next ready
    }
  } else if (c.kind === "musicxml" && c.parts && c.parts.length) {
    showScore(c);
  } else if (c.kind === "musicxml" && c.pages > 0) {
    // Written music, drawn in the song's key: the key is in the address so a page kept by the browser is never the old key's.
    const at = (n) => withToken(c.url + "/page/" + n) + "&in=" + encodeURIComponent(c["in"] || "");
    if (pageNo > c.pages) pageNo = c.pages;
    page.innerHTML = '<img src="' + at(pageNo) + '" alt="page ' + pageNo + '">';
    if (c.pages > 1) {
      nav.style.display = "flex";
      document.getElementById("where").textContent = pageNo + " / " + c.pages;
      if (pageNo < c.pages) new Image().src = at(pageNo + 1);
    }
  } else if (c.kind === "musicxml") {
    page.innerHTML = '<div id="empty">' + esc(c.error ? T("This chart could not be drawn: {error}", { error: c.error }) : T("Drawing the pages…")) + "</div>";
  } else if (c.kind === "guitarpro" && c.parts && c.parts.length) {
    showTab(c);
  } else if (c.kind === "guitarpro") {
    page.innerHTML = '<div id="empty">' + esc(c.error ? T("This tab could not be drawn: {error}", { error: c.error }) : T("Drawing the tab…")) + "</div>";
  } else if (c.kind === "pdf") {
    page.innerHTML = '<iframe src="' + withToken(c.url) + '"></iframe>'
                   + '<div id="empty"><a style="color:#0087fc" href="' + withToken(c.url) + '" target="_blank">' + esc(T("Open the PDF")) + '</a></div>';
  } else if (c.kind === "image") {
    page.innerHTML = '<img src="' + withToken(c.url) + '" alt="' + esc(c.title) + '">';
  } else {
    try {
      const r = await fetch(withToken(c.url)); const text = await r.text();
      page.innerHTML = "<pre>" + (c.kind === "chordpro" ? renderChordPro(text) : esc(text)) + "</pre>";
    } catch (e) { page.innerHTML = '<div id="empty">' + esc(T("Could not load the chart")) + '</div>'; }
  }
}

/* A Guitar Pro tab: pages StageRig has drawn in the song's key, like written music, but a set for each part -- a
   file often holds the whole band. The part is chosen with the buttons above the page and remembered on this
   tablet; the key the tab is written in is chosen beside them, for everyone (tab files often name none). */
const gpKeys = ["C / Am", "D\u266d / B\u266dm", "D / Bm", "E\u266d / Cm", "E / C\u266fm", "F / Dm", "F\u266f / D\u266fm", "G / Em", "A\u266d / Fm", "A / F\u266fm", "B\u266d / Gm", "B / G\u266fm"];
/* The part chosen by hand is remembered for the stand it was chosen as, so saying "I play Bass" afterwards
   still opens the bass part. */
const gpRemembered = (c) => "gpPart:" + c.title + ":" + (c.parts || []).length + (myStand ? ":" + myStand : "");
function gpPart(c) {
  const kept = localStorage.getItem(gpRemembered(c));
  const p = kept !== null ? parseInt(kept, 10) : standPart(c);
  return p >= 0 && p < (c.parts || []).length ? p : 0;
}
function pagesOf(c) { return c && c.pagesBy ? (c.pagesBy[gpPart(c)] || 0) : (c ? c.pages : 0); }
/* A score of several instruments: the whole of it, or one player's part alone, chosen with the buttons like a
   tab's. A part is drawn the first time a tablet asks for a page of it. */
function showScore(c) {
  const page = document.getElementById("page"), nav = document.getElementById("nav");
  const part = gpPart(c), pages = pagesOf(c), why = (c.errorBy || [])[part] || (part === 0 ? c.error : "");
  if (pageNo > pages) pageNo = Math.max(1, pages);
  const at = (n) => withToken(c.url + "/page/" + n) + "&part=" + part + "&in=" + encodeURIComponent(c["in"] || "");
  page.innerHTML = '<div id="gpParts"></div>'
                 + (pages > 0 ? '<img src="' + at(pageNo) + '" alt="page ' + pageNo + '">'
                              : '<div id="empty">' + esc(why ? T("This part could not be drawn: {error}", { error: why }) : T("Drawing the pages…")) + "</div>");
  if (!(pages > 0) && !why) fetch(at(1)).catch(() => {});          // asking is what has it drawn
  const host = document.getElementById("gpParts");
  c.parts.forEach((name, i) => {
    const b = document.createElement("button"); b.textContent = name; b.className = i === part ? "on" : "";
    b.onclick = (ev) => { ev.stopPropagation(); localStorage.setItem(gpRemembered(c), String(i)); pageNo = 1; shownKey = ""; showChart(); };
    host.appendChild(b);
  });
  if (pages > 1) {
    nav.style.display = "flex";
    document.getElementById("where").textContent = pageNo + " / " + pages;
    if (pageNo < pages) new Image().src = at(pageNo + 1);
  }
}
function showTab(c) {
  const page = document.getElementById("page"), nav = document.getElementById("nav");
  const part = gpPart(c), pages = pagesOf(c), from = c.from === undefined ? -1 : c.from;
  if (pageNo > pages) pageNo = Math.max(1, pages);
  // What it was drawn from is in the address, so a page the browser kept is never another key's or another part's.
  const at = (n) => withToken(c.url + "/page/" + n) + "&part=" + part + "&in=" + encodeURIComponent(c["in"] || "") + "&from=" + from + "&frets=" + (c.frets ? 1 : 0);
  page.innerHTML = '<div id="gpParts"></div>' + (pages > 0 ? '<img src="' + at(pageNo) + '" alt="page ' + pageNo + '">' : '<div id="empty">' + esc(T("This part has nothing to show")) + '</div>');
  const host = document.getElementById("gpParts");
  if (c.parts.length > 1) c.parts.forEach((name, i) => {
    const b = document.createElement("button"); b.textContent = name; b.className = i === part ? "on" : "";
    b.onclick = (ev) => { ev.stopPropagation(); localStorage.setItem(gpRemembered(c), String(i)); pageNo = 1; shownKey = ""; showChart(); };
    host.appendChild(b);
  });
  const lab = document.createElement("label"); lab.textContent = T("Written in") + " ";
  const sel = document.createElement("select");
  [T("What the file says"), ...gpKeys].forEach((name, i) => { const o = document.createElement("option"); o.value = String(i - 1); o.textContent = name; sel.appendChild(o); });
  sel.value = String(from);
  lab.onclick = (ev) => ev.stopPropagation();
  sel.onchange = async () => {
    try { await api("/api/chartkey?song=" + song + "&c=" + chart + "&from=" + sel.value, { method: "POST" }); refresh(); }
    catch (e) { if (!e.gate) document.getElementById("title").textContent = e.message; }
  };
  lab.appendChild(sel); host.appendChild(lab);
  /* Going up to the song's key: a capo and the frets as written, or the fret numbers themselves. For everyone, too. */
  const upLab = document.createElement("label"); upLab.textContent = T("Going up") + " "; upLab.style.marginLeft = "0";
  const up = document.createElement("select");
  [["0", T("Capo")], ["1", T("Move the frets")]].forEach(([v, name]) => { const o = document.createElement("option"); o.value = v; o.textContent = name; up.appendChild(o); });
  up.value = c.frets ? "1" : "0";
  upLab.onclick = (ev) => ev.stopPropagation();
  up.onchange = async () => {
    try { await api("/api/chartfrets?song=" + song + "&c=" + chart + "&on=" + up.value, { method: "POST" }); refresh(); }
    catch (e) { if (!e.gate) document.getElementById("title").textContent = e.message; }
  };
  upLab.appendChild(up); host.appendChild(upLab);
  if (pages > 1) {
    nav.style.display = "flex";
    document.getElementById("where").textContent = pageNo + " / " + pages;
    if (pageNo < pages) new Image().src = at(pageNo + 1);
  }
}

function turn(delta) {
  const sg = state && state.songs[song]; const c = sg && sg.charts && sg.charts[chart];
  if (!c || !(pagesOf(c) > 1)) return;
  const n = Math.min(pagesOf(c), Math.max(1, pageNo + delta));
  if (n !== pageNo) { pageNo = n; shownKey = ""; showChart(); window.scrollTo(0, 0); }
}
document.getElementById("prev").onclick = () => turn(-1);
document.getElementById("next").onclick = () => turn(+1);
/* Tap the right third for the next page, the left third for the previous;
   the middle is left alone so a pinch or a scroll does not turn pages. */
document.getElementById("page").addEventListener("click", (ev) => {
  const w = window.innerWidth;
  if (ev.clientX > w * 2 / 3) turn(+1); else if (ev.clientX < w / 3) turn(-1);
});
let touchX = null;
document.addEventListener("touchstart", (e) => { touchX = e.touches.length === 1 ? e.touches[0].clientX : null; }, { passive: true });
document.addEventListener("touchend", (e) => {
  if (touchX === null) return;
  const dx = e.changedTouches[0].clientX - touchX; touchX = null;
  if (zoom > 1) return;                 // zoomed in, a sideways drag moves the page; the taps and buttons turn it
  if (Math.abs(dx) > 80) turn(dx < 0 ? +1 : -1);
}, { passive: true });

let rev = null, lastPlaying = null;
async function refresh() {
  try {
    const s = await api("/api/state");
    const first = state === null;
    state = s;
    if (languageMoved(s)) return;
    marks.render(document.getElementById("bmHost"), s.bookmarks);
    /* Follow moves with the set, it does not override a choice: the song
       named in the URL stays until the set actually changes song. Opened
       without one, the playing song is shown. */
    const now = s.playingSong >= 0 ? s.playingSong : -1;    // the rig's answer, in or outside the set list
    if (song < 0) song = now;
    else if (follow && lastPlaying !== null && now >= 0 && now !== lastPlaying && now !== song)
    { song = now; chart = 0; pick = true; pageNo = 1; shownKey = ""; }
    lastPlaying = now;
    showStands(s);
    if (first || s.revision !== rev) { rev = s.revision; shownKey = ""; }
    await showChart();
    zoomShown();
  } catch (e) {
    /* A wrong code: back to the main page, which asks for it. */
    if (e.gate) { location.replace("/"); return; }
    document.getElementById("title").textContent = e.message;
  }
}
stringsReady.then(() => refresh());
setInterval(refresh, 1000);
</script>
</body></html>
)HTML";

/* Our own page for a plugin window, rather than noVNC's.

   Its vnc_lite has no viewport meta tag, so a tablet lays the page out at
   desktop width and pinch does nothing; and it can only scale-to-fit, which
   makes a 1010px Kontakt window unreadable on a tablet. This sets the viewport
   so the browser's own pinch-zoom works, and shows the plugin at full size in a
   scrollable box so there is something to zoom into.

   Served from here rather than patched into /usr/share/novnc, which belongs to
   the distribution and would be overwritten by an update. */
static const char* kPluginViewHtml = R"HTML(<!DOCTYPE html>
<html lang="en"><head>
<meta charset="utf-8">
<meta name="viewport" content="width=device-width,initial-scale=1,minimum-scale=0.2,maximum-scale=6,user-scalable=yes,viewport-fit=cover">
<meta name="theme-color" content="#000712">
<meta name="mobile-web-app-capable" content="yes">
<meta name="apple-mobile-web-app-capable" content="yes">
<meta name="apple-mobile-web-app-status-bar-style" content="black-translucent">
<link rel="icon" type="image/png" sizes="32x32" href="/icon-32.png">
<link rel="icon" type="image/png" sizes="192x192" href="/icon-192.png">
<link rel="apple-touch-icon" href="/icon-192.png">
<link rel="manifest" href="/manifest.webmanifest">
<title>Plugin</title>
<style>
  :root { color-scheme: dark; }
  html,body { margin:0; padding:0; background:#000712; color:#e9e4dc;
              font-family:system-ui,-apple-system,"Segoe UI",Roboto,sans-serif; }
  /* Dynamic viewport height: 100vh is the height with the browser's chrome
     hidden, so on a tablet it puts the bottom of the plugin permanently under
     the address bar. 100dvh follows the bar as it comes and goes. The 100vh
     line is the fallback for browsers that do not know dvh. */
  #screen { width:100%; height:100vh; height:100dvh; overflow:auto; -webkit-overflow-scrolling:touch; }

  /* A plugin window is a control surface, not a document. Without this the
     browser treats a press-and-hold as the start of a text selection: the
     cursor turns into an I-beam, a long press pops up the selection handles,
     and the drag never reaches the plugin as a held note. */
  #screen, #screen * {
    -webkit-user-select:none; -moz-user-select:none; -ms-user-select:none; user-select:none;
    -webkit-touch-callout:none;
  }
  /* A finger, because everything under it is something to press. !important
     because noVNC sets the cursor as an inline style on the canvas -- the
     remote pointer's shape, or 'none' -- and inline beats a plain rule. With
     a Wine-bridged plugin that shape is whatever Wine reports, which is how an
     I-beam ended up over an organ. */
  #screen canvas { cursor:pointer !important; }

  /* noVNC needs the raw touches, so the browser must not claim them for
     scrolling or zooming first. */
  #screen { touch-action:none; overscroll-behavior:contain; }
  #msg { position:fixed; left:0; right:0; top:0; padding:10px 14px; font-size:14px;
         background:#0d1c33; border-bottom:1px solid #0d1c33; }
  #bar { position:fixed; right:10px; bottom:10px; display:flex; gap:8px;
         bottom:calc(10px + env(safe-area-inset-bottom)); }
  #bar button { background:#0d1c33dd; color:#e9e4dc; border:1px solid #1a3555;
                border-radius:10px; padding:10px 14px; font-size:13px; font-weight:700; }
  #bar button.on { background:#0087fc; color:#000712; border-color:#0087fc; }
</style>
</head><body>
<div id="msg" data-tr>Connecting to the plugin window on the computer…</div>
<script>
  /* Words in the rig's language, as on the main page (I18n.h). This page is served
     by the plugin window's relay, so it asks StageRig for them itself. */
  let STR = {};
  function T(s) { return Object.prototype.hasOwnProperty.call(STR, s) ? STR[s] : s; }
  function translatePage() {
    document.querySelectorAll('[data-tr]').forEach(el => {
      if (el.dataset.en === undefined) el.dataset.en = el.textContent;
      if (el.textContent === el.dataset.en) el.textContent = T(el.dataset.en);      // one that has said something else since is left
    });
    if (window.relabel) window.relabel();
  }
  fetch('/api/strings', { cache: 'no-store' }).then(r => r.ok ? r.json() : null).then(j => { if (j) { STR = j.strings || {}; translatePage(); } }).catch(() => {});
  /* Is this window still being mirrored? The relay answers 404 for a mirror
     StageRig no longer has (the window was closed on the computer, or its
     program swapped out). Asked before anything else, from this plain script:
     the module below imports noVNC from under the mirror, and on a window that
     has gone the import 404s and the module never runs. Asked again by the
     module before each connection, so a reconnect into nothing says so instead
     of retrying for two minutes. */
  const closedMessage = () => T("The plugin window was closed. Go back to the StageRig tab and press GUI again.");
  async function windowClosed() {
    try { return (await fetch(location.pathname.replace(/plugin\.html$/, 'vnc.html'), { cache: 'no-store' })).status === 404; }
    catch (e) { return false; }           // no answer at all: let the connection find out
  }
  function sayClosed() { const m = document.getElementById('msg'); m.style.display = 'block'; m.textContent = closedMessage(); }
  windowClosed().then(gone => { if (gone) sayClosed(); });
</script>
<div id="screen"></div>
<div id="bar"><button id="move" data-tr>Move view</button><button id="zoomout">-</button><button id="zoomin">+</button><button id="full" data-tr>Full screen</button><button id="fit" data-tr>Fit to screen</button></div>
<script type="module">
  import RFB from './core/rfb.js';

  const q = new URLSearchParams(location.search);
  const path = q.get('path') || 'websockify';
  const title = q.get('title');
  if (title) document.title = title;
  const url = (location.protocol === 'https:' ? 'wss' : 'ws') + '://'
            + location.hostname + (location.port ? ':' + location.port : '') + '/' + path;

  const msg = document.getElementById('msg');
  let rfb = null;              // the current connection; replaced on reconnect

  /* Input is noVNC's job. It has a tested path for mouse, touch and its own
     gestures; the hand-rolled one here sent press and release from our own
     pointer handlers, bypassed the viewport offset and captured the pointer --
     which between them put clicks somewhere other than where they were aimed.
     If touch needs tuning again, tune noVNC's gesture handler rather than
     going around it. */
  const screen = document.getElementById('screen');
  const fit = document.getElementById('fit');
  let zoom = 1;
  let fitting = false;
  let playing = true;               // false = Move: drag pans instead of clicking

  function syncFit() {
    fit.className = fitting ? 'on' : '';
    fit.textContent = fitting ? T("Actual size") : T("Fit to screen");
  }

  const canvasOf = () => screen.querySelector('canvas');

  /* Zoom through noVNC's own Display scale rather than a CSS transform. absX
     and absY divide by that scale, so a touch or a mouse click at a scaled
     pixel lands on the right framebuffer pixel with no arithmetic here -- a
     transform would scale the canvas without telling noVNC, and every click
     would miss by the zoom factor. The canvas grows in layout too, so the
     scroll box grows with it and the far side stays reachable.

     noVNC resets this scale to 1 whenever the container resizes (its own
     ResizeObserver, one animation frame later), which happens each time the
     address bar hides or the screen turns. So it is re-applied after that. */
  function applyZoom() {
    if (fitting) return;
    /* Re-applying the scale resizes the canvas, and shrinking a scrolled
       element makes the browser clamp its scroll position -- so without this,
       every resize throws you back to the top of the plugin. A tablet resizes
       whenever the address bar hides or shows, which is constantly. */
    const c = canvasOf();
    const box = c ? c.parentElement : null;
    const sl = box ? box.scrollLeft : 0, st = box ? box.scrollTop : 0;
    try { rfb._display.scale = zoom; } catch (e) {}
    if (box && (box.scrollLeft !== sl || box.scrollTop !== st)) {
      box.scrollLeft = sl; box.scrollTop = st;
    }
  }
  function reapplyZoomLater() {
    requestAnimationFrame(() => requestAnimationFrame(applyZoom));
  }
  new ResizeObserver(reapplyZoomLater).observe(screen);

  function setZoom(z) {
    zoom = Math.min(6, Math.max(0.25, z));
    if (fitting) { fitting = false; rfb.scaleViewport = false; syncFit(); }
    applyZoom();
  }

  document.getElementById('zoomin').onclick = () => setZoom(zoom * 1.25);
  document.getElementById('zoomout').onclick = () => setZoom(zoom / 1.25);

  /* Move: hands the touches back to the browser so the plugin can be panned and
     pinched, and stops sending them to the plugin. Two modes rather than one
     clever one, because guessing wrong mid-song is worse than pressing a
     button. */
  const move = document.getElementById('move');
  function syncMode() {
    document.body.classList.toggle('playing', playing);
    move.className = playing ? '' : 'on';
    move.textContent = playing ? T("Move view") : T("Done moving");
    move.title = playing ? T("Drag to pan the plugin instead of operating it")
                         : T("Back to operating the plugin");
    try { rfb.dragViewport = !playing; } catch (e) {}
  }
  move.onclick = () => { playing = !playing; syncMode(); };
  syncMode();
  window.relabel = () => { syncFit(); syncMode(); };

  /* Fullscreen: the address bar is a real cost on a small screen, and a plugin
     window is exactly the thing you want the whole screen for. Only offered
     where the browser has the API -- iOS Safari does not, and there the way to
     lose the bar is the home-screen shortcut, which the manual explains. */
  const full = document.getElementById('full');
  if (document.fullscreenEnabled) {
    full.onclick = () => {
      if (document.fullscreenElement) document.exitFullscreen();
      else document.documentElement.requestFullscreen({ navigationUI: 'hide' }).catch(() => {});
    };
    document.addEventListener('fullscreenchange', () => {
      const on = !!document.fullscreenElement;
      full.className = on ? 'on' : '';
      full.textContent = on ? T("Exit full screen") : T("Full screen");
    });
  } else {
    full.style.display = 'none';
  }

  fit.onclick = () => {
    fitting = !fitting;
    /* Fit is noVNC's own scaling, which keeps the whole window on screen. It
       and the +/- zoom are two ways of doing one thing, so turning on either
       turns off the other. */
    if (fitting) zoom = 1;
    rfb.scaleViewport = fitting;
    syncFit();
    applyZoom();
  };

  /* Connect, and keep connecting. A wifi blip on a stand must not leave the
     page saying "lost the connection" until someone walks over and presses
     GUI again; it retries by itself, backing off to five seconds, and only
     gives up after a couple of minutes -- by which point the window really has
     gone, and the main page's GUI button is the way back. */
  let retries = 0;
  async function connect() {
    if (await windowClosed()) { sayClosed(); return; }
    /* noVNC's own viewport, which is what its input path expects: with
       clipping on it sizes the canvas to the container and keeps a viewport
       offset, and absX/absY add that offset to turn a click into a framebuffer
       position. Turning it off left the offset at zero and the canvas bigger
       than its box, which is how clicks stopped landing where they were
       aimed -- Move pans it now, so the far side is still reachable. */
    screen.innerHTML = '';                 // a previous connection's canvas
    rfb = new RFB(screen, url, {});
    rfb.clipViewport = true;
    rfb.scaleViewport = fitting;
    rfb.resizeSession = false;
    /* noVNC focuses the canvas on every click, which scrolls it into view and
       throws the plugin window back to the top. We focus it ourselves, without
       the scroll. */
    rfb.focusOnClick = false;

    rfb.addEventListener('connect', () => { retries = 0; msg.style.display = 'none'; reapplyZoomLater(); });
    rfb.addEventListener('disconnect', e => {
      msg.style.display = 'block';
      if (retries < 30) {
        retries++;
        msg.textContent = T("Connection dropped, reconnecting…");
        setTimeout(connect, Math.min(5000, 1000 * retries));
      } else {
        msg.textContent = (e.detail && e.detail.clean)
          ? closedMessage()
          : T("Lost the connection to the plugin window. Go back to the StageRig tab and press GUI again.");
      }
    });
  }
  connect();
</script>
</body></html>)HTML";

/** Copies bytes both ways until one end goes quiet.

    A websocket is long-lived and either side may speak at any time, so this
    cannot be request-then-response like the rest of the server: it has to sit
    on the connection and pump. One thread per open plugin window is acceptable
    -- there is one window, occasionally two. */

/* All of it, or false. A socket that has been read without waiting no longer
   waits to write either (JUCE switches it for the read), and one write is one
   send(): whatever the kernel's buffer cannot take -- on wifi, the rest of a
   chart image or a long sounds list -- would be dropped with the answer's
   length still promising it. So: write what fits, wait until there is room,
   go on; given up on a tablet that takes nothing for ten seconds. */
static bool writeAll (StreamingSocket& s, const void* data, int len)
{
    const char* p = static_cast<const char*> (data);
    const auto giveUpAt = Time::getMillisecondCounter() + 10000;
    while (len > 0)
    {
        const int n = s.write (p, len);
        if (n > 0) { p += n; len -= n; continue; }
        if (! s.isConnected() || Time::getMillisecondCounter() > giveUpAt) return false;
        if (s.waitUntilReady (false, 250) < 0) return false;
    }
    return true;
}

bool RemoteServer::relayToPluginView (StreamingSocket& client, const String& firstChunk, int webPort)
{
    StreamingSocket upstream;
    if (! upstream.connect ("127.0.0.1", webPort, 3000))
        return false;

    /* One request per connection. The browser would otherwise send several down
       the same socket, and only the first carries a prefix this relay has
       already stripped -- the rest reached the bridge as /view/6910/core/... and
       404'd, which looked like a flaky module loader.

       Asking the browser to close each connection sidesteps rewriting a stream
       that turns into websocket frames partway through. It costs a connection
       per file, on loopback, once per window opened. */
    auto request = firstChunk;
    if (! request.containsIgnoreCase ("upgrade: websocket"))
        request = request.replace ("\r\nConnection: keep-alive", "\r\nConnection: close")
                         .replace ("\r\nConnection: Keep-Alive", "\r\nConnection: close");

    const auto utf8 = request.toRawUTF8();
    if (! writeAll (upstream, utf8, (int) strlen (utf8)))
        return false;

    char buf[16384];
    for (;;)
    {
        bool moved = false;

        if (upstream.waitUntilReady (true, 20) == 1)
        {
            const int n = upstream.read (buf, sizeof (buf), false);
            if (n <= 0) break;
            if (! writeAll (client, buf, n)) break;
            moved = true;
        }

        if (client.waitUntilReady (true, 20) == 1)
        {
            const int n = client.read (buf, sizeof (buf), false);
            if (n <= 0) break;
            if (! writeAll (upstream, buf, n)) break;
            moved = true;
        }

        if (! moved && (! client.isConnected() || ! upstream.isConnected()))
            break;
    }

    upstream.close();
    return true;
}

bool RemoteServer::start (int p)
{
    /* Anything of ours left over from a crash. x11vnc runs with -forever and
       websockify never exits on its own, so after StageRig dies they keep the
       ports, and every GUI press on the tablet would fail until someone found
       and killed them by hand. That must not be the state of things on stage
       after a relaunch. */
    PluginView::sweepStrays();

    stop();
    // A short code you can read off the screen and type on a tablet, kept across
    // restarts so a home-screen shortcut keeps working: a token regenerated every
    // run would break the bookmark exactly when you least want to re-pair, on stage.
    // Letters that misread (O/0, I/1/l) are excluded.
    token = settings.getValue ("remoteCode");
    if (token.length() != 6)
    {
        static const char* alphabet = "ABCDEFGHJKMNPQRSTUVWXYZ23456789";
        auto& rng = Random::getSystemRandom();
        token.clear();
        for (int i = 0; i < 6; ++i) token << alphabet[rng.nextInt (31)];
        settings.setValue ("remoteCode", token);
        settings.saveIfNeeded();
    }
    listener = std::make_unique<StreamingSocket>();
    /* Close this on exec, or every child we start inherits it. An orphaned
       websockify held port 7777 open after StageRig had gone, so the next
       start could not bind and the tablet was unreachable until the stray
       process was found by hand. */
    if (! listener->createListener (p))
    {
        listener.reset();
        return false;
    }
    if (const int fd = listener->getRawSocketHandle(); fd >= 0)
        ::fcntl (fd, F_SETFD, FD_CLOEXEC);

    port = p;
    running = true;
    startThread();
    return true;
}

/* Set while a server is being stopped, from the message thread: a request
   waiting for the message thread just then would never be answered, and the
   stop, waiting two seconds for the request thread, then killed that thread
   outright -- with whatever it held. The wait gives up at once instead. */
static std::atomic<int> serversStopping { 0 };

void RemoteServer::stop()
{
    PluginView::stopAll();      // no orphan x11vnc or websockify left behind
    running = false;
    if (listener != nullptr) listener->close();
    ++serversStopping;          // a request waiting for this thread gives up (produceOnMessageThread)
    stopThread (4000);
    --serversStopping;
    listener.reset();
    port = 0;
}

/** Which address should we print for the tablet to type?

    A developer machine can easily have a dozen IPv4 addresses -- Docker and LXD
    bridges, libvirt networks, one per container network -- and a tablet can reach
    none of them. Picking the first non-loopback address, as this used to, hands
    the user something like 172.17.0.1 and looks like the feature is broken.

    So rank by interface instead: a wireless interface first (on stage that is
    either the venue's network or our own hotspot), then wired, then anything
    else we do not recognise as virtual, and only then give up. Within wireless
    we prefer a hotspot-shaped address, because if the laptop is serving its own
    network that is certainly the one the tablet is on. */
static int addressRank (const String& iface, const String& addr)
{
    // Virtual interfaces: nothing external is ever on the other side of these.
    if (iface.startsWith ("docker") || iface.startsWith ("br-") || iface.startsWith ("virbr")
        || iface.startsWith ("lxdbr") || iface.startsWith ("veth") || iface.startsWith ("vnet")
        || iface.startsWith ("tun") || iface.startsWith ("tap") || iface.startsWith ("vmnet")
        || iface.startsWith ("zt") || iface.startsWith ("wg"))
        return 0;

    const auto wireless = iface.startsWith ("wl") || iface.startsWith ("wlan") || iface.startsWith ("ath");
    const auto wired    = iface.startsWith ("en") || iface.startsWith ("eth");

    // NetworkManager's shared mode always uses 10.42.x: that is our own hotspot.
    if (wireless && addr.startsWith ("10.42.")) return 4;
    if (wireless) return 3;
    if (wired)    return 2;
    return 1;
}

String RemoteServer::getUrl() const
{
    if (! running.load()) return {};
    return "http://" + getHostAddress() + ":" + String (port) + "/";
}

String RemoteServer::getHostAddress()
{
    String best = "127.0.0.1";
    int bestRank = -1;

   #if JUCE_LINUX || JUCE_MAC
    struct ifaddrs* list = nullptr;
    if (::getifaddrs (&list) == 0)
    {
        for (auto* i = list; i != nullptr; i = i->ifa_next)
        {
            if (i->ifa_addr == nullptr || i->ifa_addr->sa_family != AF_INET) continue;
            if ((i->ifa_flags & IFF_UP) == 0 || (i->ifa_flags & IFF_LOOPBACK) != 0) continue;

            char buf[INET_ADDRSTRLEN] = {};
            auto* in = reinterpret_cast<struct sockaddr_in*> (i->ifa_addr);
            if (::inet_ntop (AF_INET, &in->sin_addr, buf, sizeof (buf)) == nullptr) continue;

            const String iface (i->ifa_name), addr (buf);
            if (addr.startsWith ("127.") || addr.startsWith ("169.254.")) continue;

            if (const auto rank = addressRank (iface, addr); rank > bestRank)
            {
                bestRank = rank;
                best = addr;
            }
        }
        ::freeifaddrs (list);
    }
   #endif

    if (bestRank < 0)
        for (auto& ip : IPAddress::getAllAddresses())
            if (! ip.isNull() && ! ip.toString().startsWith ("127.") && ip.toString().containsChar ('.'))
                { best = ip.toString(); break; }

    return best;
}

/** True when a connection came from this computer rather than from a tablet:
    its own loopback, or any address the computer itself answers to (a browser
    here that was pointed at the address printed for the tablet). */
static bool isThisComputer (const String& peer)
{
    if (peer.startsWith ("127.")) return true;
    for (auto& ip : IPAddress::getAllAddresses())
        if (! ip.isNull() && ip.toString() == peer) return true;
    return false;
}

//==============================================================================
bool RemoteServer::authorised (const String& request) const
{
    // Matched case-insensitively: the code is shown in capitals but a tablet keyboard
    // will happily offer lower case, and being fussy about that on stage is unkind.
    return token.isNotEmpty() && request.containsIgnoreCase ("t=" + token);
}

//==============================================================================
/* Produces a string on the message thread and waits for it. The setup is
   edited there -- a name being typed, a group changed, a file opened -- and
   reading it from a request thread at the same moment is a race with a torn
   String at the end of it. The tablet polls once a second, so any edit on the
   laptop mid-set would be rolling that dice.

   Results travel in shared_ptrs rather than stack references: if the wait
   times out (a modal dialog holding the message thread, say) the lambda still
   runs later, and must not write into a frame that has gone. */
static bool produceOnMessageThread (std::function<String()> produce, String& out, int timeoutMs)
{
    if (MessageManager::getInstance()->isThisTheMessageThread()) { out = produce(); return true; }

    /* Given up on, it must not act after all: the tablet was told "busy",
       and a second tap would then toggle twice. 0 waiting, 1 running, 2
       given up. One already running is waited for a little longer instead. */
    auto result = std::make_shared<String>();
    auto done   = std::make_shared<WaitableEvent>();
    auto stage  = std::make_shared<std::atomic<int>> (0);
    MessageManager::callAsync ([produce, result, done, stage]
    {
        int waiting = 0;
        if (! stage->compare_exchange_strong (waiting, 1)) return;
        *result = produce();
        done->signal();
    });
    bool arrived = false;
    for (int waited = 0; ! arrived && waited < timeoutMs && serversStopping.load() == 0; waited += 50)
        arrived = done->wait (jmin (50, timeoutMs - waited));
    if (! arrived)
    {
        int waiting = 0;
        if (stage->compare_exchange_strong (waiting, 2)) return false;
        if (! done->wait (timeoutMs)) return false;
    }
    out = *result;
    return true;
}

String RemoteServer::stateJson() const
{
    const auto& setup = engine.getSetup();
    DynamicObject::Ptr root (new DynamicObject());
    root->setProperty ("revision", revision.load());
    root->setProperty ("language", perf::i18n::current());
    // Whether the song in play has a backing track; the page polls /api/transport for where it is.
    root->setProperty ("track", engine.hasTrack());
    // Or scenes: a song played by hand, its sections stepped from the stand.
    root->setProperty ("scenes", ! engine.hasTrack() && engine.songHasScenes (engine.currentSongIndex()));
    // Whether the stand may build set lists and scenes (Tablets window on the computer).
    root->setProperty ("canEdit", settings.getBoolValue ("remoteEditing", true));
    // The setup's name, the page's title: a tap on it saves it or opens another.
    if (onSetupName) root->setProperty ("setup", onSetupName());
    {
        // A song in play with no track and no click can have scenes added, its first included.
        const int sp = engine.currentSongIndex();
        const auto& sgs = engine.getSongs();
        root->setProperty ("canAddScene", ! engine.hasTrack() && sp >= 0 && sp < (int) sgs.size() && sgs[(size_t) sp].stems.empty() && ! sgs[(size_t) sp].click);
    }
    root->setProperty ("tempo", engine.getTempoBpm());
    {
        // The pages a tap opens over StageRig: the mixer's, for each player's in-ears.
        Array<var> marks;
        for (const auto& b : setup.bookmarks)
        {
            DynamicObject::Ptr bo (new DynamicObject());
            bo->setProperty ("name", b.name);
            bo->setProperty ("url", b.url);
            bo->setProperty ("tab", b.ownTab);
            marks.add (var (bo.get()));
        }
        root->setProperty ("bookmarks", marks);
    }
    {
        // The names a song's key is picked from on the tablet, the same words as on the laptop.
        Array<var> roots, scales;
        for (int i = 0; i < 12; ++i) roots.add (MidiFx::noteNames[i]);
        for (int i = 0; i < MidiFx::numScaleModes(); ++i) scales.add (MidiFx::scaleName (i));
        root->setProperty ("roots", roots);
        root->setProperty ("scales", scales);
    }
    Array<var> inputs;
    for (int i = 0; i < (int) setup.inputs.size(); ++i)
    {
        const auto& in = setup.inputs[(size_t) i];
        DynamicObject::Ptr o (new DynamicObject());
        o->setProperty ("name", in.name);
        o->setProperty ("current", in.currentProgram);
        const auto& cur = in.programs[(size_t) in.currentProgram];
        o->setProperty ("currentName", cur.name);
        if (cur.name.isEmpty() && ! cur.isEmpty()) o->setProperty ("currentWhat", whatIsIn (cur));
        bool loading = false;
        for (int s = 0; s < (int) cur.slots.size() && ! loading; ++s)
            loading = engine.isPluginLoading (i, in.currentProgram, s);
        for (int e = 0; e < (int) cur.effects.size() && ! loading; ++e)
            loading = engine.isPluginLoading (i, in.currentProgram, -1, e);
        o->setProperty ("loading", loading);
        if (in.isAudio()) o->setProperty ("audio", true);
        if (in.isTrack()) o->setProperty ("track", true);     // its program follows the song: nothing to pick
        if (in.hiddenOnStage) o->setProperty ("hidden", true);   // only passes something on: not shown
        if (in.notesMuted) o->setProperty ("muted", true);       // a keyboard's notes are not played
        /* The sound's instruments, when it has more than one: each a switch on
           the tablet, lit while it plays (as the song part or a tap left it). */
        if (cur.slots.size() > 1)
        {
            Array<var> layers;
            for (int s = 0; s < (int) cur.slots.size(); ++s)
            {
                DynamicObject::Ptr lo (new DynamicObject());
                lo->setProperty ("slot", s);
                lo->setProperty ("name", cur.slots[(size_t) s].displayName());
                lo->setProperty ("on", engine.slotEnabledNow (i, in.currentProgram, s));
                layers.add (var (lo.get()));
            }
            o->setProperty ("layers", layers);
        }
        Array<var> progs;
        for (int p = 0; p < InputDef::numPrograms; ++p)
        {
            const auto& def = in.programs[(size_t) p];
            if (def.isEmpty() && def.name.isEmpty()) continue;   // only what you have set up
            DynamicObject::Ptr pd (new DynamicObject());
            pd->setProperty ("index", p);
            pd->setProperty ("name", def.name);
            if (def.name.isEmpty()) pd->setProperty ("what", whatIsIn (def));
            if (def.group.isNotEmpty()) pd->setProperty ("group", def.group);
            progs.add (var (pd.get()));
        }
        o->setProperty ("programs", progs);
        inputs.add (var (o.get()));
    }
    root->setProperty ("inputs", inputs);

    /* Songs and sets. Sent whole rather than on demand: the list is small --
       a gig is tens of songs, not thousands -- and the page already polls once
       a second, so this costs nothing and means the set list is never a
       request behind what the rig is doing. */
    const auto& songs = engine.getSongs();
    const auto& sets  = engine.getSets();
    if (! songs.empty() || ! sets.empty())
    {
        Array<var> songArr;
        for (const auto& sg : songs)
        {
            DynamicObject::Ptr so (new DynamicObject());
            so->setProperty ("name", sg.name);
            if (sg.tempoBpm > 0.0)     so->setProperty ("tempo", sg.tempoBpm);
            if (sg.notes.isNotEmpty()) so->setProperty ("notes", sg.notes);
            if (sg.hasKey())
            {
                so->setProperty ("key", MidiFx::keyName (sg.keyRoot, sg.keyMode));
                so->setProperty ("keyRoot", sg.keyRoot);
                so->setProperty ("keyMode", sg.keyMode);
                if (sg.transpose != 0) so->setProperty ("playKey", MidiFx::keyName (sg.playRoot(), sg.keyMode));
            }
            if (sg.transpose != 0)        so->setProperty ("shift", sg.transpose);
            if (sg.transposeMovesChart)  so->setProperty ("movesChart", true);
            if (sg.hasKey() && ! sg.charts.empty() && engine.songChartCanMove ((int) (&sg - songs.data())))
                so->setProperty ("chartCanMove", true);

            /* Charts, by index: the page asks for /chart/<song>/<n>, never for
               a file name, so nothing a tablet sends can name a path. A PDF
               that has been rendered says how many pages it has. */
            if (! sg.charts.empty())
            {
                const int songIndex = (int) (&sg - songs.data());
                const auto folder = engine.getChartsFolder();
                Array<var> chartArr;
                for (int c = 0; c < (int) sg.charts.size(); ++c)
                {
                    const auto& ref = sg.charts[(size_t) c];
                    const auto file = folder.getChildFile (ref.file);
                    DynamicObject::Ptr co (new DynamicObject());
                    co->setProperty ("title", ref.displayName());
                    co->setProperty ("kind", chartKindFor (file));
                    co->setProperty ("url", "/chart/" + String (songIndex) + "/" + String (c));
                    // Whose it is: a tablet that has said its stand opens that stand's chart (a tab: that stand's part)
                    if (ref.stand.isNotEmpty()) co->setProperty ("stand", ref.stand);
                    if (! ref.partStands.isEmpty())
                    {
                        Array<var> whose;
                        for (const auto& name : ref.partStands) whose.add (name);
                        co->setProperty ("partStands", whose);
                    }
                    if (chartKindFor (file) == "pdf")
                        co->setProperty ("pages", chartPages (file).size());
                    if (chartKindFor (file) == "guitarpro")
                    {
                        /* A tab, drawn in the song's key from the key it is written in: pages for each of its
                           parts, made the first time they are asked for, as written music's are. A tablet shows
                           the part chosen on it. */
                        const auto key = notationKeyFor (sg.hasKey() ? sg.chartRoot() : -1, MidiFx::keyIsMinor (sg.keyMode));
                        co->setProperty ("in", key.isEmpty() ? String ("written") : key);
                        if (ref.writtenIn >= 0) co->setProperty ("from", ref.writtenIn);      // the key the tab is in, said by the player
                        if (ref.moveFrets) co->setProperty ("frets", true);                    // going up, its fret numbers move: no capo
                        const TabHow how (ref.writtenIn, ref.moveFrets);
                        const auto parts = tabParts (file, key, how);
                        if (parts.isEmpty())
                        {
                            if (const auto why = tabError (file, key, how); why.isNotEmpty()) co->setProperty ("error", why);
                            else                                                             makeTabPagesAsync (file, key, how);
                        }
                        else
                        {
                            Array<var> names, counts;
                            for (int p = 0; p < parts.size(); ++p)
                            {
                                names.add (parts[p]);
                                counts.add (tabPages (file, key, how, p).size());
                            }
                            co->setProperty ("parts", names);
                            co->setProperty ("pagesBy", counts);
                        }
                    }
                    if (chartKindFor (file) == "musicxml")
                    {
                        /* Written music, drawn in the song's key. The pages
                           are made the first time they are asked for; until
                           then there are none, and the page asks again. "in"
                           names the key, so a tablet draws again when it moves. */
                        const auto key = notationKeyFor (sg.hasKey() ? sg.chartRoot() : -1, MidiFx::keyIsMinor (sg.keyMode));
                        const int pages = notationPages (file, key).size();
                        co->setProperty ("pages", pages);
                        co->setProperty ("in", key.isEmpty() ? String ("written") : key);
                        if (pages == 0)
                        {
                            if (const auto why = notationError (file, key); why.isNotEmpty()) co->setProperty ("error", why);
                            else                                                             makeNotationPagesAsync (file, key);
                        }
                        /* A score of several instruments: each can be shown alone, as a player's own part. The
                           whole score is the first of them. A part's pages are drawn when a tablet first asks
                           for one (the page route), so a twenty-piece score is not drawn twenty times unasked;
                           until then it has none. */
                        if (const auto scoreParts = notationParts (file); ! scoreParts.isEmpty())
                        {
                            Array<var> names, counts, whose, errors;
                            names.add (tr ("Score")); counts.add (pages); whose.add (String()); errors.add (String());
                            bool anyError = false;
                            for (int p = 0; p < scoreParts.size(); ++p)
                            {
                                names.add (scoreParts[p]);
                                counts.add (notationPages (file, key, p).size());
                                whose.add (ref.partStands[p]);
                                errors.add (notationError (file, key, p));
                                anyError = anyError || errors.getLast().toString().isNotEmpty();
                            }
                            co->setProperty ("parts", names);
                            co->setProperty ("pagesBy", counts);
                            co->setProperty ("partStands", whose);          // in step with "parts": the score first
                            if (anyError) co->setProperty ("errorBy", errors);
                        }
                    }
                    chartArr.add (var (co.get()));
                }
                so->setProperty ("charts", chartArr);
            }

            /* What each keyboard plays, named rather than numbered: "B3" is
               what you are looking for on a stand, not "002". */
            Array<var> parts;
            for (int i = 0; i < (int) setup.inputs.size(); ++i)
            {
                const int prog = sg.programFor (i);
                if (setup.inputs[(size_t) i].isTrack() || setup.inputs[(size_t) i].hiddenOnStage) continue;     // the track's program is the song itself; a hidden input is not shown
                if (prog < 0) continue;
                DynamicObject::Ptr pd (new DynamicObject());
                pd->setProperty ("input", setup.inputs[(size_t) i].name);
                pd->setProperty ("program", prog);
                pd->setProperty ("name", setup.inputs[(size_t) i].programs[(size_t) prog].name);
                parts.add (var (pd.get()));
            }
            so->setProperty ("parts", parts);
            songArr.add (var (so.get()));
        }
        root->setProperty ("songs", songArr);

        Array<var> setArr;
        for (const auto& st : sets)
        {
            DynamicObject::Ptr to (new DynamicObject());
            to->setProperty ("name", st.name);
            Array<var> idx;
            for (int i : st.songs) idx.add (i);
            to->setProperty ("songs", idx);
            setArr.add (var (to.get()));
        }
        root->setProperty ("sets", setArr);
        root->setProperty ("currentSet", engine.getCurrentSet());
        root->setProperty ("currentSong", engine.getCurrentSongInSet());
        root->setProperty ("nextSong", engine.nextInSet());                  // where Next goes: -1 at the end
        root->setProperty ("trackRunning", engine.isTrackRunning());
        root->setProperty ("playingSong", engine.currentSongIndex());        // the song in play, in or outside the set list
        if (const auto stands = chartStands (songs); ! stands.isEmpty())
        {
            Array<var> names;
            for (const auto& name : stands) names.add (name);
            root->setProperty ("stands", names);                             // who the charts are for: a tablet says which it is
        }
    }
    {
        // The monitor mixes, for a tablet to say which is its own
        Array<var> mixes;
        for (int k = 1; k < (int) setup.outputs.size(); ++k)
        {
            if (! setup.outputs[(size_t) k].monitor) continue;
            DynamicObject::Ptr m (new DynamicObject());
            m->setProperty ("output", k); m->setProperty ("name", setup.outputs[(size_t) k].name);
            mixes.add (var (m.get()));
        }
        if (! mixes.isEmpty()) root->setProperty ("mixes", mixes);
    }
    return JSON::toString (var (root.get()), true);
}

const std::vector<RemoteServer::FilePart>& RemoteServer::partsOf (const File& f) const
{
    const auto key = f.getFullPathName() + "|" + String (f.getLastModificationTime().toMilliseconds());
    auto it = partCache.find (key);
    if (it != partCache.end()) return it->second;
    std::vector<FilePart> parts;
    MidiDoc doc;
    String err;
    if (doc.load (f, err))
        for (int ch = 1; ch <= 16; ++ch)
            if (doc.channelUsed (ch))
            {
                const auto name = doc.partName (ch);
                parts.push_back ({ ch, name.isNotEmpty() ? name : (ch == 10 ? tr ("Drums") : String (GmSynth::programName (doc.firstProgram (ch)))), doc.firstProgram (ch) });
            }
    if (partCache.size() > 64) partCache.clear();
    return partCache[key] = std::move (parts);
}

String RemoteServer::controlsJson() const
{
    /* The Controls panel, to read from the stand: what every pedal, knob and
       button does, in the same sections the laptop shows. Read-only here --
       Learn needs a hand on the keyboard, which is at the laptop. */
    DynamicObject::Ptr o (new DynamicObject());
    const auto& setup = engine.getSetup();
    auto section = [] (const String& name)
    {
        DynamicObject::Ptr sec (new DynamicObject());
        sec->setProperty ("name", name);
        sec->setProperty ("rows", Array<var>());
        return sec;
    };
    auto row = [] (DynamicObject::Ptr& sec, const String& job, const String& what)
    {
        DynamicObject::Ptr r (new DynamicObject());
        r->setProperty ("job", job); r->setProperty ("what", what);
        auto rows = sec->getProperty ("rows");
        rows.getArray()->add (var (r.get()));
        sec->setProperty ("rows", rows);
    };
    Array<var> sections;
    {
        // The rig's pedals and each output's volume: from any keyboard, in every program.
        auto sec = section (tr ("Everywhere"));
        for (int p = 0; p < Engine::numPedals; ++p)
        {
            const int cc = engine.getPedalCC ((Engine::Pedal) p);
            row (sec, Engine::pedalName ((Engine::Pedal) p), cc > 0 ? "CC " + String (cc) : String());
        }
        for (const auto& out : setup.outputs)
            row (sec, tr ("{name} volume", { { "name", out.name } }), out.volumeCC > 0 ? "CC " + String (out.volumeCC) : String());
        sections.add (var (sec.get()));
    }
    for (int i = 0; i < (int) setup.inputs.size(); ++i)
    {
        const auto& in = setup.inputs[(size_t) i];
        if (in.kind != InputDef::Kind::midi) continue;
        // Its own jobs and taught knobs, then this program's mappings.
        auto sec = section (tr ("On {name}", { { "name", in.name } }) + (in.midiDeviceName.isNotEmpty() ? "  (" + in.midiDeviceName + ")" : String()));
        for (int k = 0; k < SurfaceControls::numKnobs; ++k)
            if (in.controls.knobCC[(size_t) k] > 0) row (sec, tr ("Knob {n}", { { "n", String (k + 1) } }), "CC " + String (in.controls.knobCC[(size_t) k]));
        for (int a = 0; a < SurfaceControls::numActions; ++a)
        {
            const auto& id = in.controls.buttons[(size_t) a];
            row (sec, SurfaceControls::actionName (a), id.isNotEmpty() ? SurfaceHub::describeControl (id) : String());
        }
        sections.add (var (sec.get()));
        const auto& prog = in.programs[(size_t) in.currentProgram];
        auto mapped = section (tr ("In {name}'s sound {sound}", { { "name", in.name }, { "sound", String (in.currentProgram).paddedLeft ('0', 3) } }) + (prog.name.isNotEmpty() ? "  " + prog.name : String()));
        for (const auto& m : prog.mappings)
        {
            String target;
            if (m.slot < 0) target = tr ("effect {n} on the whole sound", { { "n", String (m.effect + 1) } });
            else if (m.slot < (int) prog.slots.size())
            {
                target = prog.slots[(size_t) m.slot].displayName();
                if (m.effect >= 0) target << " > " << tr ("effect {n}", { { "n", String (m.effect + 1) } });
            }
            row (mapped, m.sourceDescription(), (m.paramName.isNotEmpty() ? m.paramName : m.paramId) + (target.isNotEmpty() ? "  " + tr ("on {target}", { { "target", target } }) : String()));
        }
        if (prog.mappings.empty()) row (mapped, tr ("No mappings in this sound"), "-");
        sections.add (var (mapped.get()));
    }
    o->setProperty ("sections", sections);
    return JSON::toString (var (o.get()), true);
}

String RemoteServer::panelJson (int input) const
{
    /* The front panel of an input's current program, as the Stage view shows
       it: the instrument the keyboard's knobs are on, its level and pan, and
       the page of eight knobs they are on -- the same names and values the
       keyboard's screens show, from the one layout (SurfaceHub). Values as
       the plugin last reported them: no round trip here. */
    DynamicObject::Ptr o (new DynamicObject());
    const auto& inputs = engine.getSetup().inputs;
    if (input < 0 || input >= (int) inputs.size()) return JSON::toString (var (o.get()), true);
    const auto& in = inputs[(size_t) input];
    const int program = in.currentProgram;
    const auto& prog = in.programs[(size_t) program];
    o->setProperty ("input", input);
    o->setProperty ("program", program);
    /* A microphone's sound may have no instrument at all: its effects' knobs,
       its sends and its input's effects are still shown. */
    const bool hasSlot = ! prog.slots.empty();
    static const SlotDef noSlot;
    int slot = hub != nullptr ? hub->getFocusSlot (input) : 0;      // no keyboard knobs to follow: the first instrument
    if (slot < 0) slot = 0;
    slot = jlimit (0, jmax (0, (int) prog.slots.size() - 1), slot);
    const auto& sd = hasSlot ? prog.slots[(size_t) slot] : noSlot;
    const auto view = hub != nullptr ? hub->viewFor (input) : SurfaceView();
    auto slotName = [] (const SlotDef& s) { return s.kind == SlotDef::Kind::plugin ? s.plugin.name : s.kind == SlotDef::Kind::gm ? String ("General MIDI")
                                                 : s.kind == SlotDef::Kind::shared ? tr ("{name} (shared)", { { "name", s.sharedName } })
                                                 : s.kind == SlotDef::Kind::external ? tr ("MIDI device") : s.targetInputName; };
    o->setProperty ("slot", slot);
    o->setProperty ("instrument", hasSlot ? slotName (sd) : String());
    Array<var> instruments;
    for (int si = 0; si < (int) prog.slots.size(); ++si)
    {
        DynamicObject::Ptr so (new DynamicObject());
        so->setProperty ("slot", si);
        so->setProperty ("name", slotName (prog.slots[(size_t) si]));
        so->setProperty ("plugin", prog.slots[(size_t) si].isPlugin());
        instruments.add (var (so.get()));
    }
    o->setProperty ("instruments", instruments);
    o->setProperty ("sounds", hasSlot && (sd.isPlugin() || sd.isGm()) && onSoundList != nullptr);     // Sounds... is offered for it
    const auto gmNow = hasSlot && sd.isGm() ? gmSlotSoundName (sd) : String();
    o->setProperty ("sound", ! hasSlot ? String() : sd.isGm() ? gmNow.substring (0, 1).toUpperCase() + gmNow.substring (1)
                                       : sd.isPlugin() ? sd.soundName : String());         // the one it was given, shown on that button
    const bool hasPage = hasSlot && sd.isPlugin() && view.knobLevels != SurfaceView().knobLevels;
    o->setProperty ("page", hasPage ? view.page : -1);
    o->setProperty ("pageCount", hasPage ? view.pageCount : 0);
    o->setProperty ("pageName", hasPage ? view.pageName : String());
    Array<var> knobs;
    auto knob = [&knobs] (const String& id, const String& name, double value, const String& text, bool isSwitch = false, const String& group = {})
    {
        DynamicObject::Ptr k (new DynamicObject());
        k->setProperty ("id", id); k->setProperty ("name", name); k->setProperty ("value", value); k->setProperty ("text", text);
        if (isSwitch) k->setProperty ("switch", true);
        if (group.isNotEmpty()) k->setProperty ("group", group);
        knobs.add (var (k.get()));
    };
    if (hasSlot && ! sd.isShared())    // a shared instrument's level and pan are its own, set in its window
    {
        const float levelDb = engine.slotGainDbNow (input, program, slot);        // as it is now: a scene may have it for itself
        knob ("level", tr ("Level"), (levelDb + 60.0) / 72.0, levelDb <= -59.9f ? tr ("off") : (levelDb >= 0.0f ? "+" : "") + String (levelDb, 1) + " dB");
        const int pan = roundToInt (sd.pan * 50.0f);
        knob ("pan", tr ("Pan"), (sd.pan + 1.0) / 2.0, pan == 0 ? String ("C") : pan < 0 ? "L " + String (-pan) : "R " + String (pan));
    }
    /* How much of this sound goes to each send effect (the singer's "more
       reverb"): one slider a send, id s:<send>, the same scale as a level. */
    const bool sounds = hasSlot || ! prog.effects.empty() || in.isAudio();      // an empty sound sends nothing: no slider for it
    for (int k = 0; sounds && k < (int) engine.getSetup().sends.size(); ++k)
    {
        if (engine.getSetup().sends[(size_t) k].chain.effects.empty()) continue;        // nothing on it yet: a slider that does nothing
        const auto sl = prog.sendLevel (k);
        knob ("s:" + String (k), tr ("{name} amount", { { "name", engine.getSetup().sends[(size_t) k].name } }), (sl.gainDb + 60.0) / 72.0,
              sl.gainDb <= -59.9f ? tr ("off") : (sl.gainDb >= 0.0f ? "+" : "") + String (sl.gainDb, 1) + " dB");
    }
    if (hasPage)
        for (int k = 0; k < SurfaceView::numKnobs; ++k)
            knob ("k:" + String (k), view.knobNames[(size_t) k], view.knobLevels[(size_t) k], view.knobValues[(size_t) k], view.knobSwitches[(size_t) k]);
    /* The effect chains' own knobs and switches (PanelKnob), as the Stage view
       draws them under each chain: the program's chain, then each instrument's,
       whichever instrument the page above is on. Turned with id c:<chain>:<n>,
       n its place among that chain's knobs. */
    {
        std::map<int, int> placeInChain;
        for (const auto& pk : prog.panel)
        {
            const int n = placeInChain[pk.slot]++;
            if (! prog.panelShownOnTablet (true)) continue;      // "Show these knobs on the tablet", unticked
            if (ProgramDef::isMidiChain (pk.slot) || prog.chainFor (pk.slot) == nullptr) continue;
            const String group = pk.slot < 0 ? tr ("Effects") : tr ("{name} effects", { { "name", slotName (prog.slots[(size_t) pk.slot]) } });
            auto text = engine.panelTextNow (input, program, pk);
            if (text.isEmpty()) text = String (roundToInt (pk.value * 100.0f)) + "%";
            knob ("c:" + String (pk.slot) + ":" + String (n), pk.name, engine.panelValueNow (input, program, pk), text, pk.isSwitch, group);
        }
    }
    /* The input's own effects (its rack: the same whatever the sound), id
       r:<n>. Last, and folded away on the stand until asked for: knobs set at
       the soundcheck. */
    if (in.rack.panelShownOnTablet (true))
    {
        const int rackAt = Engine::inputRackAddress (input);
        int n = 0;
        for (const auto& pk : in.rack.panel)
        {
            if (pk.slot != -1) continue;
            const int at = n++;                                 // its place among the chain's own
            auto text = engine.panelTextNow (rackAt, 0, pk);
            if (text.isEmpty()) text = String (roundToInt (pk.value * 100.0f)) + "%";
            knob ("r:" + String (at), pk.name, engine.panelValueNow (rackAt, 0, pk), text, pk.isSwitch, tr ("Input effects"));
        }
    }
    o->setProperty ("knobs", knobs);
    // The instrument's buttons (its on/off controls), in their order: pressed with id b:<n>.
    Array<var> buttons;
    if (hasSlot && sd.isPlugin())
        for (int b = 0; b < view.buttonNames.size() && b < (int) view.buttonOn.size(); ++b)
        {
            DynamicObject::Ptr bo (new DynamicObject());
            bo->setProperty ("name", view.buttonNames[b]);
            bo->setProperty ("on", (bool) view.buttonOn[(size_t) b]);
            buttons.add (var (bo.get()));
        }
    o->setProperty ("buttons", buttons);
    return JSON::toString (var (o.get()), true);
}

String RemoteServer::sendPanelsJson() const
{
    /* The send effects' own knobs (a reverb's length), once for the band and
       only those ticked "Show these knobs on the tablet": the same shape as
       panelJson, each knob x:<send>:<n> under "<send> effects". */
    DynamicObject::Ptr o (new DynamicObject());
    o->setProperty ("program", -1);
    o->setProperty ("slot", 0);
    Array<var> knobs;
    const auto& sends = engine.getSetup().sends;
    for (int k = 0; k < (int) sends.size(); ++k)
    {
        if (! sends[(size_t) k].chain.panelShownOnTablet (false)) continue;
        const int at = Engine::sendAddress (k);
        int n = 0;
        for (const auto& pk : sends[(size_t) k].chain.panel)
        {
            if (pk.slot != -1) continue;
            const int place = n++;
            auto text = engine.panelTextNow (at, 0, pk);
            if (text.isEmpty()) text = String (roundToInt (pk.value * 100.0f)) + "%";
            DynamicObject::Ptr ko (new DynamicObject());
            ko->setProperty ("id", "x:" + String (k) + ":" + String (place)); ko->setProperty ("name", pk.name);
            ko->setProperty ("value", engine.panelValueNow (at, 0, pk)); ko->setProperty ("text", text);
            if (pk.isSwitch) ko->setProperty ("switch", true);
            ko->setProperty ("group", tr ("{name} effects", { { "name", sends[(size_t) k].name } }));
            knobs.add (var (ko.get()));
        }
    }
    o->setProperty ("knobs", knobs);
    return JSON::toString (var (o.get()), true);
}

String RemoteServer::transportJson() const
{
    DynamicObject::Ptr o (new DynamicObject());
    const auto& songs = engine.getSongs();
    if (! engine.hasTrack() && engine.songHasScenes (engine.currentSongIndex()))
    {
        // Scenes stand in for sections: the one in play, and the list to tap.
        const int sc = engine.currentSongIndex();
        o->setProperty ("has", true);
        o->setProperty ("scenes", true);
        o->setProperty ("song", sc);
        o->setProperty ("name", songs[(size_t) sc].name);
        o->setProperty ("running", false);
        o->setProperty ("ready", true);
        o->setProperty ("section", engine.getScene());
        o->setProperty ("queued", -1);
        o->setProperty ("vamping", false);
        Array<var> scenes;
        for (const auto& m : songs[(size_t) sc].markers)
        {
            DynamicObject::Ptr sec (new DynamicObject());
            sec->setProperty ("name", m.name);
            sec->setProperty ("vamp", false);
            scenes.add (var (sec.get()));
        }
        o->setProperty ("sections", scenes);
        return JSON::toString (var (o.get()), true);
    }
    const int song = engine.getTrackSong();
    o->setProperty ("has", engine.hasTrack());
    o->setProperty ("song", song);
    o->setProperty ("name", song >= 0 && song < (int) songs.size() ? songs[(size_t) song].name : String());
    o->setProperty ("running", engine.isTrackRunning());
    o->setProperty ("countIn", engine.isTrackCountingIn());
    o->setProperty ("pos", engine.getTrackPosition());
    o->setProperty ("len", engine.getTrackLength());
    o->setProperty ("ready", engine.isTrackReady());
    o->setProperty ("loading", engine.getTrackLoadProgress());
    o->setProperty ("section", engine.getTrackSection());
    o->setProperty ("queued", engine.getQueuedTrackSection());
    o->setProperty ("vamping", engine.isTrackVamping());
    {
        const auto j = song >= 0 && song < (int) songs.size() ? songs[(size_t) song].jumpAt : SongDef::JumpAt::endOfPart;
        o->setProperty ("jumpAt", j == SongDef::JumpAt::nextBar ? "bar" : j == SongDef::JumpAt::nextBeat ? "beat" : "end");
    }
    o->setProperty ("click", song >= 0 && song < (int) songs.size() && songs[(size_t) song].click);
    o->setProperty ("metronome", song >= 0 && song < (int) songs.size() && songs[(size_t) song].stems.empty());
    Array<var> sections;
    for (int i = 0; i < engine.getTrackSectionCount(); ++i)
    {
        DynamicObject::Ptr sec (new DynamicObject());
        sec->setProperty ("name", engine.getTrackSectionName (i));
        sec->setProperty ("vamp", engine.isTrackSectionVamp (i));
        sec->setProperty ("start", engine.getTrackSectionStart (i));
        sections.add (var (sec.get()));
    }
    o->setProperty ("sections", sections);

    /* The MIDI files' parts: what each plays, whether it is muted, and the
       plugin to look at when one plays it -- so a part can be muted from the
       stand ("I'll play the piano myself tonight") and its sound opened. */
    Array<var> parts;
    const int track = engine.getTrackInput();
    if (song >= 0 && song < (int) songs.size() && track >= 0)
    {
        const int prog = songs[(size_t) song].programFor (track);
        const auto& setup = engine.getSetup();
        for (const auto& st : songs[(size_t) song].stems)
        {
            if (! st.isMidi() || prog < 0) continue;
            for (const auto& fp : partsOf (engine.getChartsFolder().getChildFile (st.file)))
            {
                DynamicObject::Ptr p (new DynamicObject());
                p->setProperty ("ch", fp.channel);
                p->setProperty ("name", fp.name);
                p->setProperty ("plays", partInstrumentName (engine, track, prog, fp.channel, fp.program));
                p->setProperty ("muted", engine.isPartMuted (track, prog, fp.channel));
                const int sl = engine.partInstrument (track, prog, fp.channel);
                const bool plugin = sl >= 0 && setup.inputs[(size_t) track].programs[(size_t) prog].slots[(size_t) sl].isPlugin();
                p->setProperty ("input", track);
                p->setProperty ("slot", plugin ? sl : -1);
                parts.add (var (p.get()));
            }
        }
    }
    o->setProperty ("parts", parts);
    return JSON::toString (var (o.get()), true);
}

String RemoteServer::levelsJson() const
{
    DynamicObject::Ptr root (new DynamicObject());
    Array<var> out;
    const auto& setup = engine.getSetup();
    for (int i = 0; i < (int) setup.inputs.size(); ++i)
    {
        if (! setup.inputs[(size_t) i].isAudio()) continue;
        const auto l = engine.getInputLevel (i);
        DynamicObject::Ptr o (new DynamicObject());
        o->setProperty ("input", i);
        o->setProperty ("left", l.left);
        o->setProperty ("right", l.right);
        o->setProperty ("clip", l.clipped);
        out.add (var (o.get()));
    }
    root->setProperty ("levels", out);
    {
        // What goes out of the first output: the bar along the top of every tablet
        const auto l = engine.getOutputLevel (0);
        DynamicObject::Ptr o (new DynamicObject());
        o->setProperty ("left", l.left);
        o->setProperty ("right", l.right);
        o->setProperty ("clip", l.clipped);
        root->setProperty ("out", var (o.get()));
        // ...and of every output, for a tablet whose own mix is another
        Array<var> outs;
        for (int k = 0; k < (int) setup.outputs.size(); ++k)
        {
            const auto lk = engine.getOutputLevel (k);
            DynamicObject::Ptr ok (new DynamicObject());
            ok->setProperty ("left", lk.left); ok->setProperty ("right", lk.right); ok->setProperty ("clip", lk.clipped);
            outs.add (var (ok.get()));
        }
        root->setProperty ("outs", outs);
    }
    return JSON::toString (var (root.get()), true);
}

String RemoteServer::mixerJson (int myMix)
{
    DynamicObject::Ptr root (new DynamicObject());
    const auto& setup = engine.getSetup();
    Array<var> groups;
    const int toSend = myMix >= 1000 && myMix - 1000 < (int) setup.sends.size() ? myMix - 1000 : -1;     // one send effect on the faders
    if (myMix <= 0 || myMix >= (int) setup.outputs.size() || ! setup.outputs[(size_t) myMix].monitor) myMix = -1;
    auto strip = [] (const char* kind, int a, int b, int c, const String& name, float dB, float peak) -> DynamicObject::Ptr
    {
        DynamicObject::Ptr o (new DynamicObject());
        o->setProperty ("k", kind); o->setProperty ("a", a); o->setProperty ("b", b); o->setProperty ("c", c);
        o->setProperty ("name", name); o->setProperty ("db", dB); o->setProperty ("peak", peak);
        return o;
    };
    // A chain's effects as the desk's slots: their names, and which are on
    auto effectsOf = [this] (int address)
    {
        Array<var> list;
        if (const auto* d = engine.programAt (address, 0))
            for (const auto& e : d->effects)
            {
                DynamicObject::Ptr o (new DynamicObject());
                o->setProperty ("name", e.displayName()); o->setProperty ("on", ! e.bypassed);
                list.add (var (o.get()));
            }
        return list;
    };
    /* A sound's, or one instrument's in it: each with where it is (program, chain and
       place), as the list may run over several instruments before the whole sound's. */
    auto soundEffects = [this] (int input, int program, int from, int to)
    {
        Array<var> list;
        const auto* d = engine.programAt (input, program);
        for (int slot = from; d != nullptr && slot <= to; ++slot)
        {
            const int chain = slot < (int) d->slots.size() ? slot : -1;          // past the last instrument: the whole sound's
            const auto* effects = d->chainFor (chain);
            for (int e = 0; effects != nullptr && e < (int) effects->size(); ++e)
            {
                DynamicObject::Ptr o (new DynamicObject());
                o->setProperty ("name", (*effects)[(size_t) e].displayName()); o->setProperty ("on", ! engine.effectBypassedNow (input, program, chain, e));
                o->setProperty ("p", program); o->setProperty ("s", chain); o->setProperty ("n", e);
                list.add (var (o.get()));
            }
        }
        return list;
    };
    auto group = [&groups] (const String& title, const Array<var>& strips, int tunerInput, const String& inputName = {}, bool house = false)
    {
        DynamicObject::Ptr g (new DynamicObject());
        g->setProperty ("title", title); g->setProperty ("strips", strips);
        if (tunerInput >= 0) g->setProperty ("tuner", tunerInput);
        if (inputName.isNotEmpty()) g->setProperty ("input", inputName);     // whose it is: a tablet may show only its own
        if (house) g->setProperty ("house", true);                           // the whole band's: not shown beside a tablet's own mix
        groups.add (var (g.get()));
    };
    if (myMix > 0)
    {
        /* This tablet's own mix (a monitor output, for in-ears): its level, then
           every input, the backing track and each send effect as they are heard
           there. Nothing here changes what the house hears. */
        const auto& out = setup.outputs[(size_t) myMix];
        Array<var> strips;
        strips.add (var (strip ("o", myMix, 0, 0, tr ("My level"), out.gainDb, engine.takeOutputPeak (myMix)).get()));
        bool anyTrack = false;
        for (int i = 0; i < (int) setup.inputs.size(); ++i)
        {
            const auto& in = setup.inputs[(size_t) i];
            if (in.isTrack()) { anyTrack = true; continue; }
            auto o = strip ("m", myMix, i, 0, in.name, engine.getMonitorLevel (myMix, i),
                            engine.takeInputPrePeak (i) * Decibels::decibelsToGain (engine.getMonitorLevel (myMix, i), -59.9f));
            o->setProperty ("input", in.name);
            strips.add (var (o.get()));
        }
        if (anyTrack || ! setup.shared.empty() || engine.hasTrack())
            strips.add (var (strip ("m", myMix, Engine::monitorTrack, 0, tr ("Backing track"), out.monitorTrackDb, 0.0f).get()));
        for (int k = 0; k < (int) setup.sends.size(); ++k)
            if (! setup.sends[(size_t) k].chain.effects.empty())
                strips.add (var (strip ("m", myMix, Engine::monitorSend (k), 0, setup.sends[(size_t) k].name, setup.monitorSendDb (myMix, k), 0.0f).get()));
        strips.add (var (strip ("m", myMix, Engine::monitorClick, 0, tr ("Click"), out.monitorClickDb, 0.0f).get()));
        group (tr ("My mix: {name}", { { "name", out.name } }), strips, -1);
        root->setProperty ("hearsHouse", engine.outputHearsHouse (myMix));
        root->setProperty ("myMix", myMix);
    }
    {
        Array<var> buses, empty;
        for (const auto& sd : setup.sends) { buses.add (sd.name); empty.add (sd.chain.effects.empty()); }
        root->setProperty ("buses", buses);
        if (! setup.outputs.empty()) root->setProperty ("main", setup.outputs[0].name);
        root->setProperty ("busEmpty", empty);          // no effect on it yet: words, not a knob that does nothing
    }
    if (toSend >= 0)
    {
        // How much of every channel goes to it, whatever sound each is on; and what comes back
        Array<var> strips;
        strips.add (var (strip ("s", toSend, 0, 0, tr ("{name} level", { { "name", setup.sends[(size_t) toSend].name } }), setup.sends[(size_t) toSend].returnDb, engine.takeSendPeak (toSend)).get()));
        for (int i = 0; i < (int) setup.inputs.size(); ++i)
        {
            const auto cs = setup.inputs[(size_t) i].channelSend (toSend);
            const float pre = engine.takeInputPrePeak (i), post = engine.takeInputPeak (i);
            auto o = strip ("x", i, toSend, 0, setup.inputs[(size_t) i].name, cs.db, cs.isUsed() ? (cs.pre ? pre : post) * Decibels::decibelsToGain (cs.db, -59.9f) : 0.0f);
            o->setProperty ("pre", cs.pre);
            strips.add (var (o.get()));
        }
        group (tr ("{name} on each input", { { "name", setup.sends[(size_t) toSend].name } }), strips, -1);
    }
    float groupPeak[Setup::maxMixGroups] = {};     // a group's meter: the loudest of its channels
    for (int i = 0; toSend < 0 && i < (int) setup.inputs.size(); ++i)
    {
        const auto& in = setup.inputs[(size_t) i];
        const int p = in.currentProgram;
        if (p < 0 || p >= (int) in.programs.size()) continue;
        const auto& prog = in.programs[(size_t) p];
        Array<var> strips;
        {
            // The channel first: the input's own fader and mute on the desk, whatever sound it is on
            const float peak = engine.takeInputPeak (i);
            for (int k = 0; k < Setup::maxMixGroups; ++k)
                if ((in.groups >> k) & 1) groupPeak[k] = jmax (groupPeak[k], peak);
            auto o = strip ("c", i, 0, 0, tr ("Channel"), in.levelDb, peak);
            o->setProperty ("mute", in.muted);
            o->setProperty ("solo", engine.isInputSolo (i));
            o->setProperty ("pan", in.pan);
            // Its two kinds, shown the input's first
            o->setProperty ("fx", effectsOf (Engine::inputRackAddress (i)));
            o->setProperty ("soundFx", soundEffects (i, p, 0, (int) prog.slots.size()));
            Array<var> sends;
            for (int k = 0; k < (int) setup.sends.size(); ++k)
            {
                const auto cs = in.channelSend (k);
                DynamicObject::Ptr one (new DynamicObject());
                one->setProperty ("db", cs.db); one->setProperty ("pre", cs.pre);
                sends.add (var (one.get()));
            }
            o->setProperty ("sends", sends);
            strips.add (var (o.get()));
        }
        if (in.isAudio())
        {
            const auto l = engine.getInputLevel (i);
            strips.add (var (strip ("t", i, p, 0, tr ("Input level"), prog.inputGainDb, jmax (l.left, l.right)).get()));
        }
        const auto instruments = std::count_if (prog.slots.begin(), prog.slots.end(), [] (const SlotDef& sl) { return ! sl.isInput(); });
        for (int k = 0; k < (int) prog.slots.size(); ++k)
        {
            if (prog.slots[(size_t) k].isInput()) continue;
            auto o = strip ("i", i, p, k, prog.slots[(size_t) k].displayName(), engine.slotGainDbNow (i, p, k), engine.takeSlotPeak (i, p, k));
            o->setProperty ("on", engine.slotEnabledNow (i, p, k));
            // A sound's one instrument has all the sound's; of several, each what is on it alone
            o->setProperty ("soundFx", instruments == 1 ? soundEffects (i, p, 0, (int) prog.slots.size()) : soundEffects (i, p, k, k));
            o->setProperty ("only", instruments == 1);
            strips.add (var (o.get()));
        }
        group (in.name + (prog.name.isNotEmpty() ? ": " + prog.name : String()), strips, in.isAudio() ? i : -1, in.name);
        groups.getReference (groups.size() - 1).getDynamicObject()->setProperty ("sound", prog.name);
    }
    if (toSend < 0 && ! setup.mixGroups.empty())
    {
        Array<var> strips;
        for (int k = 0; k < (int) setup.mixGroups.size(); ++k)
        {
            auto o = strip ("g", k, 0, 0, setup.mixGroups[(size_t) k].name, setup.mixGroups[(size_t) k].levelDb, groupPeak[k]);
            o->setProperty ("mute", setup.mixGroups[(size_t) k].muted);
            StringArray in;                 // who is in it, as on the computer's strip
            for (const auto& input : setup.inputs) if ((input.groups >> k) & 1) in.add (input.name);
            o->setProperty ("kind", in.isEmpty() ? tr ("No inputs yet") : in.joinIntoString (", "));
            strips.add (var (o.get()));
        }
        group (tr ("Groups"), strips, -1, {}, true);
    }
    if (toSend < 0)
    {
        Array<var> strips;
        strips.add (var (strip ("k", 0, 0, 0, tr ("Click and count-in"), setup.clickDb, 0.0f).get()));
        group (tr ("Click"), strips, -1, {}, true);
    }
    if (toSend < 0 && ! setup.sends.empty())
    {
        Array<var> strips;
        for (int k = 0; k < (int) setup.sends.size(); ++k)
        {
            auto o = strip ("s", k, 0, 0, setup.sends[(size_t) k].name, setup.sends[(size_t) k].returnDb, engine.takeSendPeak (k));
            o->setProperty ("fx", effectsOf (Engine::sendAddress (k)));
            const int out = setup.sends[(size_t) k].output;
            if (setup.sends[(size_t) k].chain.effects.empty()) { strips.add (var (o.get())); continue; }
            // What feeds it, and where it comes back: above its effect and under its fader, as the sound goes
            const auto from = setup.feeding (k).joinIntoString (", ");
            o->setProperty ("kind", from.isEmpty() ? tr ("Used by: nothing yet") : tr ("Used by: {names}", { { "names", from } }));
            o->setProperty ("to", tr ("To {name}", { { "name", out < (int) setup.outputs.size() ? setup.outputs[(size_t) out].name : String() } }));
            strips.add (var (o.get()));
        }
        group (tr ("Shared effects"), strips, -1, {}, true);
    }
    if (toSend < 0)
    {
        Array<var> strips;
        for (int k = 0; k < (int) setup.outputs.size(); ++k)
        {
            auto o = strip ("o", k, 0, 0, setup.outputs[(size_t) k].name, setup.outputs[(size_t) k].gainDb, engine.takeOutputPeak (k));
            o->setProperty ("fx", effectsOf (Engine::outputAddress (k)));
            const auto& out = setup.outputs[(size_t) k];
            o->setProperty ("kind", (k == 0 ? tr ("Main mix") : out.monitor ? tr ("Monitor mix") : tr ("Extra output")) + ", " + String (out.left + 1) + (out.right >= 0 ? "+" + String (out.right + 1) : String()));
            if (const auto same = setup.outputsSharing (k); ! same.empty())
            {
                StringArray names;
                for (int other : same) names.add (setup.outputs[(size_t) other].name);
                o->setProperty ("shares", tr ("{names} plays on these channels too, so the two are heard together. Choose other channels to keep them apart.", { { "names", names.joinIntoString (", ") } }));
            }
            strips.add (var (o.get()));
        }
        group (tr ("Outputs"), strips, -1, {}, true);
    }
    root->setProperty ("groups", groups);
    {
        // Finding feedback: whether it is on, what rings now, and the cuts made so far
        if (const int song = engine.currentSongIndex(); song >= 0)
        {
            DynamicObject::Ptr o (new DynamicObject());
            o->setProperty ("name", setup.songs[(size_t) song].name);
            o->setProperty ("own", engine.songHasOwnMix (song));
            root->setProperty ("song", var (o.get()));
        }
        root->setProperty ("finding", engine.isFindingFeedback());
        if (const auto r = engine.ringing(); r.input >= 0 && r.input < (int) setup.inputs.size())
        {
            DynamicObject::Ptr o (new DynamicObject());
            o->setProperty ("input", r.input);
            o->setProperty ("name", setup.inputs[(size_t) r.input].name);
            o->setProperty ("hz", r.hz);
            root->setProperty ("ring", var (o.get()));
        }
        Array<var> cuts;
        for (int i = 0; i < (int) setup.inputs.size(); ++i)
            for (int k = 0; k < (int) setup.inputs[(size_t) i].notches.size(); ++k)
            {
                DynamicObject::Ptr o (new DynamicObject());
                o->setProperty ("input", i); o->setProperty ("k", k);
                o->setProperty ("name", setup.inputs[(size_t) i].name);
                o->setProperty ("hz", setup.inputs[(size_t) i].notches[(size_t) k].hz);
                o->setProperty ("db", setup.inputs[(size_t) i].notches[(size_t) k].db);
                cuts.add (var (o.get()));
            }
        root->setProperty ("cuts", cuts);
    }

    if (const int t = engine.getTunerInput(); t >= 0 && t < (int) setup.inputs.size())
    {
        const auto r = engine.readTuner();
        DynamicObject::Ptr o (new DynamicObject());
        o->setProperty ("input", t);
        o->setProperty ("name", setup.inputs[(size_t) t].name);
        o->setProperty ("note", r.name());
        o->setProperty ("cents", roundToInt (r.cents));
        o->setProperty ("hz", r.hz);
        root->setProperty ("tuner", var (o.get()));
    }
    return JSON::toString (var (root.get()), true);
}

void RemoteServer::watchTabletTuner()
{
    Timer::callAfterDelay (1000, [this, stillHere = alive]
    {
        if (! stillHere->load() || ! tabletTuner.load()) return;
        if (engine.getTunerInput() < 0) { tabletTuner = false; return; }       // put away at the computer
        if (Time::currentTimeMillis() - tunerAskedMs.load() > 3000)
        {
            tabletTuner = false;
            engine.setTuner (-1, false);
            return;
        }
        watchTabletTuner();
    });
}

String RemoteServer::slotsJson (int inputIndex) const
{
    const auto dash = String::fromUTF8 (" \xe2\x80\x94 ");
    DynamicObject::Ptr root (new DynamicObject());
    Array<var> out;

    const auto& setup = engine.getSetup();
    if (inputIndex >= 0 && inputIndex < (int) setup.inputs.size())
    {
        const auto& in = setup.inputs[(size_t) inputIndex];
        const int prog = in.currentProgram;
        const auto& def = in.programs[(size_t) prog];

        if (in.isAudio())
        {
            // An audio input has no instruments; its windows are the chain's effects.
            for (int e = 0; e < (int) def.effects.size(); ++e)
            {
                const auto& fx = def.effects[(size_t) e];
                if (fx.plugin.name.isEmpty()) continue;
                DynamicObject::Ptr so (new DynamicObject());
                so->setProperty ("slot", -1);
                so->setProperty ("effect", e);
                so->setProperty ("name", fx.plugin.name + " \xe2\x80\x94 effect on this input");
                so->setProperty ("enabled", ! fx.bypassed);
                out.add (var (so.get()));
            }
        }
        else
        {
            /* Each instrument, then its insert effects, then the program's own
               chain: the order the desktop shows them in, so "1 > FX2" means
               the same thing on both. */
            auto add = [&out] (int slot, int effect, const String& name, bool enabled)
            {
                DynamicObject::Ptr so (new DynamicObject());
                so->setProperty ("slot", slot);
                so->setProperty ("effect", effect);
                so->setProperty ("name", name);
                so->setProperty ("enabled", enabled);
                out.add (var (so.get()));
            };
            for (int sIdx = 0; sIdx < (int) def.slots.size(); ++sIdx)
            {
                const auto& slot = def.slots[(size_t) sIdx];
                // In the slot's signal order: its MIDI processors (a send has no window), the sound, its effects.
                for (int e = 0; e < (int) slot.midiEffects.size(); ++e)
                    if (const auto& md = slot.midiEffects[(size_t) e]; ! md.isSend() && md.plugin.name.isNotEmpty())
                        add (ProgramDef::midiChainOf (sIdx), e, md.plugin.name + dash + tr ("MIDI chain of {name}", { { "name", slot.displayName() } }), ! engine.effectBypassedNow (inputIndex, prog, ProgramDef::midiChainOf (sIdx), e));
                // An external instrument has no window of its own; its effects still do.
                if (slot.plugin.name.isNotEmpty() && slot.isPlugin())
                    add (sIdx, -1, slot.plugin.name + " (" + tr ("instrument {n}", { { "n", String (sIdx + 1) } }) + ")", engine.slotEnabledNow (inputIndex, prog, sIdx));
                for (int e = 0; e < (int) slot.effects.size(); ++e)
                    if (slot.effects[(size_t) e].plugin.name.isNotEmpty())
                        add (sIdx, e, slot.effects[(size_t) e].plugin.name + dash + tr ("effect on {name}", { { "name", slot.displayName() } }),
                             ! engine.effectBypassedNow (inputIndex, prog, sIdx, e));
            }
            for (int e = 0; e < (int) def.effects.size(); ++e)
                if (def.effects[(size_t) e].plugin.name.isNotEmpty())
                    add (-1, e, def.effects[(size_t) e].plugin.name + dash + tr ("effect on the whole sound"), ! engine.effectBypassedNow (inputIndex, prog, -1, e));
        }
        /* The input's own effects, and the send effects its sound sends to:
           addressed, like an output's, by a "bus" number (1000 + the input,
           2000 + the send) that /api/pluginview reads back. */
        auto addChain = [&out] (int bus, int e, const EffectDef& fx, const String& what)
        {
            if (fx.plugin.name.isEmpty()) return;
            DynamicObject::Ptr so (new DynamicObject());
            so->setProperty ("slot", -1);
            so->setProperty ("effect", e);
            so->setProperty ("bus", bus);
            so->setProperty ("name", fx.plugin.name + String::fromUTF8 (" \xe2\x80\x94 ") + what);
            so->setProperty ("enabled", ! fx.bypassed);
            out.add (var (so.get()));
        };
        for (int e = 0; e < (int) in.rack.effects.size(); ++e)
            addChain (1000 + inputIndex, e, in.rack.effects[(size_t) e], tr ("effect on {name}, whatever the sound", { { "name", in.name } }));
        for (int k = 0; k < (int) setup.sends.size(); ++k)
            if (const auto sl = def.sendLevel (k); sl.isUsed() && sl.on)
                for (int e = 0; e < (int) setup.sends[(size_t) k].chain.effects.size(); ++e)
                    addChain (2000 + k, e, setup.sends[(size_t) k].chain.effects[(size_t) e], tr ("shared effect {name}", { { "name", setup.sends[(size_t) k].name } }));
        // And the master chain of the output this input lands on.
        if (in.output >= 0 && in.output < (int) setup.outputs.size())
        {
            const auto& od = setup.outputs[(size_t) in.output];
            for (int e = 0; e < (int) od.chain.effects.size(); ++e)
                if (od.chain.effects[(size_t) e].plugin.name.isNotEmpty())
                {
                    DynamicObject::Ptr so (new DynamicObject());
                    so->setProperty ("slot", -1);
                    so->setProperty ("effect", e);
                    so->setProperty ("bus", in.output);
                    so->setProperty ("name", od.chain.effects[(size_t) e].plugin.name + dash + tr ("effect on output {name}", { { "name", od.name } }));
                    so->setProperty ("enabled", ! od.chain.effects[(size_t) e].bypassed);
                    out.add (var (so.get()));
                }
        }
    }

    root->setProperty ("slots", out);
    return JSON::toString (var (root.get()), true);
}

//==============================================================================
/** The one writer of an answer. The body goes out as the bytes it already is --
    a page literal, a file, the UTF-8 of a String -- and Content-Length counts
    those bytes, not characters: going through juce::String here once mangled an
    em-dash in the page, because the literal was reinterpreted rather than
    passed through. Every answer closes the connection and is never cached. */
static void send (StreamingSocket& s, const String& status, const String& contentType,
                  const void* body, int len)
{
    String head;
    head << "HTTP/1.1 " << status << "\r\n"
         << "Content-Type: " << contentType << "\r\n"
         << "Content-Length: " << len << "\r\n"
         << "Cache-Control: no-store\r\n"
         << "Connection: close\r\n\r\n";
    const auto h = head.toRawUTF8();
    if (writeAll (s, h, (int) strlen (h)) && len > 0) writeAll (s, body, len);
}

static void sendText (StreamingSocket& s, const String& status, const String& contentType, const String& body)
{
    const auto utf8 = body.toRawUTF8();
    send (s, status, contentType, utf8, (int) strlen (utf8));
}

/** {"error": what went wrong}, as the tablet's page reads it. */
static String errorJson (const String& what)
{
    auto* o = new DynamicObject();
    o->setProperty ("error", what);
    return JSON::toString (var (o), true);
}

static void sendJson (StreamingSocket& s, const String& status, const String& body)
{
    sendText (s, status, "application/json", body);
}

/* The message thread did not answer in time -- a modal dialog, a plugin
   loading. The page shows this and asks again on its next poll. */
static void sendBusy (StreamingSocket& s)
{
    sendJson (s, "503 Service Unavailable", errorJson (tr ("StageRig is busy; try again.")));
}

/** The request's query, decoded: /api/x?do=rename&name=Set+1 gives do and name.
    The one reader of a route's arguments, so a value that is missing, escaped
    or given twice means the same thing on every route (absent, decoded, the
    first one). A missing key reads as an empty string, which is 0 as a number;
    a route that wants a different default asks `count` first. */
static std::map<String, String> parseQuery (const String& path)
{
    std::map<String, String> query;
    for (const auto& kv : StringArray::fromTokens (path.fromFirstOccurrenceOf ("?", false, false), "&", {}))
    {
        if (kv.isEmpty()) continue;
        const auto key   = kv.upToFirstOccurrenceOf ("=", false, false);
        const auto value = URL::removeEscapeChars (kv.fromFirstOccurrenceOf ("=", false, false).replace ("+", " "));
        query.emplace (key, value);
    }
    return query;
}

/* Chrome refuses to offer "install" unless the page registers a service worker
   with a fetch handler, so there has to be one -- but caching a stage tool's
   pages would be actively harmful: a tablet showing a stale program list is worse
   than one showing none. This worker therefore always goes to the network and
   only falls back to a cached shell when the network is gone, which is the
   honest behaviour for something whose whole job is to reflect live state. */
static const char* kServiceWorker = R"JS(
const SHELL = 'stagerig-shell-v1';

self.addEventListener('install', e => {
  e.waitUntil(caches.open(SHELL).then(c => c.addAll(['./'])).then(() => self.skipWaiting()));
});

self.addEventListener('activate', e => {
  e.waitUntil(caches.keys()
    .then(ks => Promise.all(ks.filter(k => k !== SHELL).map(k => caches.delete(k))))
    .then(() => self.clients.claim()));
});

self.addEventListener('fetch', e => {
  const url = new URL(e.request.url);
  // Never serve state or commands from a cache: stale is worse than absent.
  if (url.pathname.startsWith('/api/')) return;

  e.respondWith(
    fetch(e.request)
      .then(r => {
        if (r && r.ok && e.request.method === 'GET' && url.pathname === '/')
          caches.open(SHELL).then(c => c.put('./', r.clone()));
        return r;
      })
      .catch(() => caches.match(e.request).then(hit => hit || caches.match('./')))
  );
});
)JS";

bool RemoteServer::isEditingRoute (const String& path)
{
    /* Building the show: off when the computer says the stand may not edit.
       Everything else -- songs, programs, keys, scenes chosen, knobs, the
       track, tempo, panic -- is playing it, and always allowed. */
    static const char* const editing[] = { "/api/setedit", "/api/scene?", "/api/setup?do=open", "/api/bookmarks" };
    const auto route = path.upToFirstOccurrenceOf ("&", false, false);
    for (const char* e : editing)
        if (route.startsWith (e) || route == String (e).trimCharactersAtEnd ("?")) return true;
    // Wherever in the address "do=open" comes: the page puts it first, a hand-made address need not.
    if (path.startsWith ("/api/setup") && parseQuery (path)["do"] == "open") return true;
    return false;
}

void RemoteServer::handle (StreamingSocket& sock, bool& takeOver)
{
    takeOver = false;
    char buf[4096] = {};
    const int got = sock.read (buf, sizeof (buf) - 1, false);
    if (got <= 0) return;
    const String request (CharPointer_UTF8 (buf), (size_t) got);
    const String line = request.upToFirstOccurrenceOf ("\r\n", false, false);
    const String path = line.fromFirstOccurrenceOf (" ", false, false).upToFirstOccurrenceOf (" ", false, false);
    auto query = parseQuery (path);
    auto arg = [&query] (const char* key, int fallback = 0) { const auto it = query.find (key); return it == query.end() ? fallback : it->second.getIntValue(); };
    // The editing lock, in one place for every route that edits (isEditingRoute).
    if (isEditingRoute (path) && authorised (path) && ! settings.getBoolValue ("remoteEditing", true))
    {
        sendJson (sock, "409 Conflict", errorJson (tr ("Editing from the tablet is off (Tablets window on the computer)."))); return;
    }

    if (path.startsWith ("/manifest.webmanifest")) { send (sock, "200 OK", "application/manifest+json", kManifest, (int) strlen (kManifest)); return; }
    if (path.startsWith ("/sw.js"))
    {
        send (sock, "200 OK", "text/javascript; charset=utf-8",
                   kServiceWorker, (int) strlen (kServiceWorker));
        return;
    }

    // The app icon, so an installed web app has one. Chrome wants at least 192
    // before it will offer to install, and 512 for the splash screen.
    // /favicon.ico is what a browser asks for by itself, on any page that names
    // no icon; a PNG under that name is taken by all of them.
    if (path.startsWith ("/icon") || path.startsWith ("/favicon"))
    {
        const void* src = BinaryData::stagerig256_png;
        int srcSize = BinaryData::stagerig256_pngSize;
        int resize = 0;

        if (path.startsWith ("/icon-512"))
        {
            src = BinaryData::stagerig512_png;
            srcSize = BinaryData::stagerig512_pngSize;
        }
        else if (path.startsWith ("/icon-32") || path.startsWith ("/favicon"))
        {
            // Drawn at this size, not scaled: a browser tab shows it at 16 or 32.
            src = BinaryData::stagerig32_png;
            srcSize = BinaryData::stagerig32_pngSize;
        }
        else if (path.startsWith ("/icon-192"))
        {
            // No 192 asset: scale the 512 down, which is sharper than scaling up.
            src = BinaryData::stagerig512_png;
            srcSize = BinaryData::stagerig512_pngSize;
            resize = 192;
        }

        MemoryOutputStream png;
        if (auto img = ImageCache::getFromMemory (src, srcSize); img.isValid())
        {
            if (resize > 0)
                img = img.rescaled (resize, resize, Graphics::highResamplingQuality);
            PNGImageFormat().writeImageToStream (img, png);
        }
        send (sock, "200 OK", "image/png", png.getData(), (int) png.getDataSize());
        return;
    }

    // The words in the rig's language: no secret, and the code's own prompt needs them.
    if (path.startsWith ("/api/strings")) { sendJson (sock, "200 OK", JSON::toString (perf::i18n::forTablet(), true)); return; }

    if (! authorised (path))
    {
        // The page itself is harmless without a token; the API is not.
        if (path.startsWith ("/api/")) { sendJson (sock, "403 Forbidden", errorJson (tr ("That code is not valid."))); return; }
    }

    /* A plugin window's stream, relayed so it uses this port rather than one of
       its own. The port is in the path because the tablet has no other way to
       say which window it wants. */
    if (path.startsWith ("/view/"))
    {
        const auto rest = path.fromFirstOccurrenceOf ("/view/", false, false);
        const int wanted = rest.upToFirstOccurrenceOf ("/", false, false).getIntValue();

        /* Our own page, served whether or not the window is still shown: a
           tablet that reloads it after the window closed should see the page
           say so, not a bare 404. The page asks for a file under the mirror
           to learn whether it is alive. Everything else goes to the bridge. */
        /* The code guards the window as it guards everything else: a plugin's
           window shown on a tablet can be clicked, so it is not for anyone on
           the network who guesses the address. The page arrives with the code
           in its address; what it then fetches (the viewer's scripts, the
           stream) cannot carry it there, so the page's answer sets it as a
           cookie for this path and those are let in by that. */
        const bool hasCode = authorised (path) || (token.isNotEmpty() && request.containsIgnoreCase ("sr_view=" + token));
        if (rest.fromFirstOccurrenceOf ("/", false, false).startsWith ("plugin.html"))
        {
            String head;
            head << "HTTP/1.1 200 OK\r\nContent-Type: text/html; charset=utf-8\r\n"
                 << "Content-Length: " << (int) strlen (kPluginViewHtml) << "\r\n";
            if (authorised (path)) head << "Set-Cookie: sr_view=" << token << "; Path=/view/; SameSite=Strict; HttpOnly\r\n";
            head << "Cache-Control: no-store\r\nConnection: close\r\n\r\n";
            const auto h = head.toRawUTF8();
            if (writeAll (sock, h, (int) strlen (h))) writeAll (sock, kPluginViewHtml, (int) strlen (kPluginViewHtml));
            return;
        }
        if (! hasCode)
        {
            sendText (sock, "403 Forbidden", "text/plain; charset=utf-8", tr ("Open this plugin window from the StageRig page: press GUI there again."));
            return;
        }

        bool known = false;
        for (const auto& s : PluginView::active())
            if (s.webPort == wanted) known = true;

        if (! known)
        {
            sendText (sock, "404 Not Found", "text/plain; charset=utf-8", tr ("This plugin window is no longer being shown. Go back to the StageRig tab and press GUI again."));
            return;
        }

        // Strip the /view/<port> prefix so the bridge sees the path it expects.
        auto forwarded = request;
        const auto prefix = "/view/" + String (wanted);
        forwarded = forwarded.replaceFirstOccurrenceOf (prefix, String());

        /* Hand the socket to its own thread. A websocket stays open for as long
           as someone is looking at the plugin, and this server accepts one
           connection at a time: relaying inline wedged everything, the page's
           own polling included, the moment a window was opened. */
        takeOver = true;
        std::thread ([this, sockPtr = &sock, forwarded, wanted]
        {
            relayToPluginView (*sockPtr, forwarded, wanted);
            sockPtr->close();
            delete sockPtr;
        }).detach();
        return;
    }

    if (path.startsWith ("/api/mixer"))
    {
        if (tabletTuner.load()) tunerAskedMs = Time::currentTimeMillis();
        String body;
        const int myMix = arg ("mix", -1);
        if (produceOnMessageThread ([this, myMix] { return mixerJson (myMix); }, body, 500))
            sendJson (sock, "200 OK", body);
        else
            sendBusy (sock);
        return;
    }
    if (path.startsWith ("/api/mixset"))
    {
        /* One fader or switch: an instrument's level or on and off (for the
           part, when a song with parts is up, as at the computer), an audio
           input's trim, a send effect's return, an output's volume. */
        const String kind = query.count ("k") ? query["k"] : String();
        const int a = arg ("a"), b = arg ("b"), c = arg ("c");
        const bool hasDb = query.count ("db") > 0, hasOn = query.count ("on") > 0, hasMute = query.count ("mute") > 0, hasSolo = query.count ("solo") > 0;
        const bool hasPre = query.count ("pre") > 0, pre = arg ("pre") != 0;
        const bool mute = arg ("mute") != 0, solo = arg ("solo") != 0;
        const bool hasPan = query.count ("pan") > 0;
        const float pan = hasPan ? jlimit (-1.0f, 1.0f, query["pan"].getFloatValue()) : 0.0f;
        const int fx = arg ("fx", -1);          // with on=: one of a channel's, a send effect's or an output's effects
        const float dB = hasDb ? jlimit (-60.0f, 12.0f, query["db"].getFloatValue()) : 0.0f;
        const bool on = arg ("on") != 0;
        MessageManager::callAsync ([this, stillHere = alive, kind, a, b, c, hasDb, hasOn, dB, on, hasMute, mute, hasSolo, solo, hasPre, pre, hasPan, pan, fx]
        {
            if (! stillHere->load()) return;
            if (onEdited) onEdited();
            if (fx >= 0 && kind == "e")          // one of a sound's: input a, program b, chain c
            {
                const auto* d = a >= 0 && a < (int) engine.getSetup().inputs.size() && b >= 0 ? engine.programAt (a, b) : nullptr;
                const auto* chain = d != nullptr && c < (int) d->slots.size() ? d->chainFor (jmax (-1, c)) : nullptr;
                if (hasOn && chain != nullptr && fx < (int) chain->size()) engine.setEffectBypassed (a, b, jmax (-1, c), fx, ! on);
                return;
            }
            if (fx >= 0)
            {
                const bool known = kind == "c" ? a >= 0 && a < (int) engine.getSetup().inputs.size()
                                 : kind == "s" ? a >= 0 && a < (int) engine.getSetup().sends.size()
                                 : kind == "o" ? a >= 0 && a < (int) engine.getSetup().outputs.size() : false;
                const int address = kind == "c" ? Engine::inputRackAddress (a) : kind == "s" ? Engine::sendAddress (a) : Engine::outputAddress (a);
                const auto* d = known ? engine.programAt (address, 0) : nullptr;
                if (hasOn && d != nullptr && fx < (int) d->effects.size()) engine.setEffectBypassed (address, 0, -1, fx, ! on);
                return;
            }
            if (kind == "i")      { if (hasDb) engine.setSlotGainDb (a, b, c, dB); if (hasOn) engine.setSlotEnabled (a, b, c, on); }
            else if (kind == "c") { if (hasDb) engine.setInputLevelDb (a, dB); if (hasMute) engine.setInputMuted (a, mute); if (hasSolo) engine.setInputSolo (a, solo); if (hasPan) engine.setInputPan (a, pan); }      // an input's channel on the desk
            else if (kind == "g") { if (hasDb) engine.setMixGroupLevelDb (a, dB); if (hasMute) engine.setMixGroupMuted (a, mute); }
            else if (kind == "k") { if (hasDb) engine.setClickDb (dB); }
            else if (kind == "y") { if (hasOn) engine.setSongOwnMix (engine.currentSongIndex(), on); }       // the song that is up keeps its own mix
            else if (kind == "h") { if (hasOn) engine.setOutputHearsHouse (a, on); }      // a monitor mix on the house, for now
            else if (kind == "t") { if (hasDb) engine.setProgramInputGainDb (a, b, dB); }
            else if (kind == "s") { if (hasDb) engine.setSendReturnDb (a, dB); }
            else if (kind == "x") { if (hasDb) engine.setInputSendDb (a, b, dB); if (hasPre) engine.setInputSendPre (a, b, pre); }      // a channel's own send
            else if (kind == "o") { if (hasDb) engine.setOutputGainDb (a, dB); }
            else if (kind == "m") { if (hasDb) engine.setMonitorLevel (a, b, dB); }       // a source's level in a monitor mix
        });
        sendJson (sock, "200 OK", "{\"ok\":true}");
        return;
    }
    if (path.startsWith ("/api/feedback"))
    {
        /* Finding feedback from the stand: on=1/0 listens or stops; cut=1 with an
           input and a frequency cuts there; remove=k with an input takes a cut out. */
        const bool hasOn = query.count ("on") > 0, on = arg ("on") != 0;
        const int input = arg ("input", -1), remove = arg ("remove", -1);
        const float hz = query.count ("hz") ? query["hz"].getFloatValue() : 0.0f;
        MessageManager::callAsync ([this, stillHere = alive, hasOn, on, input, remove, hz]
        {
            if (! stillHere->load()) return;
            if (hasOn) engine.setFindFeedback (on);
            if (remove >= 0)    { engine.removeInputNotch (input, remove); if (onEdited) onEdited(); }
            else if (hz > 0.0f) { engine.addInputNotch (input, hz); if (onEdited) onEdited(); }
        });
        sendJson (sock, "200 OK", "{\"ok\":true}");
        return;
    }
    if (path.startsWith ("/api/tuner"))
    {
        // input=N opens the tuner on that audio input, silencing it; input=-1 puts it away.
        const int input = arg ("input", -1);
        tunerAskedMs = Time::currentTimeMillis();
        tabletTuner = input >= 0;
        MessageManager::callAsync ([this, stillHere = alive, input]
        {
            if (! stillHere->load()) return;
            const auto& inputs = engine.getSetup().inputs;
            if (input >= 0 && (input >= (int) inputs.size() || ! inputs[(size_t) input].isAudio())) return;
            engine.setTuner (input, input >= 0);
            if (input >= 0) watchTabletTuner();
        });
        sendJson (sock, "200 OK", "{\"ok\":true}");
        return;
    }

    /* How the rig is holding up, in numbers since it started: for a rehearsal
       left running, or a test, to read. Only reads. */
    if (path.startsWith ("/api/health"))
    {
        String body;
        if (produceOnMessageThread ([this]
            {
                DynamicObject::Ptr o = new DynamicObject();
                o->setProperty ("callbacks", engine.getAudioCallbackCount());
                o->setProperty ("dropouts", engine.getLateBlockCount());
                o->setProperty ("badBlocks", engine.getBadBlockCount());
                o->setProperty ("lockWaitMaxUs", engine.getLockWaitMaxUs());
                o->setProperty ("underruns", engine.getDeviceXrunCount());
                o->setProperty ("pluginDeaths", engine.getPluginDeathCount());
                o->setProperty ("limited", engine.getGuardLimitedBlocks());
                o->setProperty ("silenced", engine.getGuardSilencedBlocks());
                o->setProperty ("cpu", engine.getCpuUsage());
                o->setProperty ("realtime", engine.isAudioThreadRealtime());
                o->setProperty ("loading", engine.hasPendingLoads());
                o->setProperty ("late", engine.getLatePlugins());
                return JSON::toString (var (o.get()), true);
            }, body, 500))
            sendJson (sock, "200 OK", body);
        else
            sendBusy (sock);
        return;
    }

    if (path.startsWith ("/api/levels"))
    {
        String body;
        if (produceOnMessageThread ([this] { return levelsJson(); }, body, 500))
            sendJson (sock, "200 OK", body);
        else
            sendBusy (sock);
        return;
    }

    if (path.startsWith ("/api/state"))
    {
        String body;
        if (produceOnMessageThread ([this] { return stateJson(); }, body, 2000))
            sendJson (sock, "200 OK", body);
        else
            sendBusy (sock);
        return;
    }
    if (path.startsWith ("/api/layer"))
    {
        /* POST /api/layer?input=&slot=   an instrument of the keyboard's current sound on or off, for now:
           what plays changes, the saved sound does not -- as a song part's switch, so a
           mis-tap on stage is undone by choosing the sound again. Answers with its new state. */
        const int input = arg ("input"), slot = arg ("slot", -1);
        String body;
        if (produceOnMessageThread ([this, input, slot]() -> String
            {
                const auto& inputs = engine.getSetup().inputs;
                if (input < 0 || input >= (int) inputs.size()) return errorJson (tr ("No such keyboard."));
                const int prog = inputs[(size_t) input].currentProgram;
                if (slot < 0 || slot >= (int) inputs[(size_t) input].programs[(size_t) prog].slots.size()) return errorJson (tr ("No such instrument."));
                const bool on = ! engine.slotEnabledNow (input, prog, slot);
                engine.setSlotLive (input, prog, slot, on, engine.slotGainDbNow (input, prog, slot));
                ++revision;
                return on ? "{\"on\":true}" : "{\"on\":false}";
            }, body, 2000))
            sendJson (sock, "200 OK", body);
        else
            sendBusy (sock);
        return;
    }
    if (path.startsWith ("/api/mute"))
    {
        /* POST /api/mute?input=   a keyboard's notes muted or played again (InputDef::notesMuted): the same
           switch as "Mute its notes" under the input on the computer, kept with the setup. Answers with its new state. */
        const int input = arg ("input");
        String body;
        if (produceOnMessageThread ([this, input]() -> String
            {
                const auto& inputs = engine.getSetup().inputs;
                if (input < 0 || input >= (int) inputs.size() || inputs[(size_t) input].isAudio() || inputs[(size_t) input].isTrack())
                    return errorJson (tr ("No such keyboard."));
                const bool muted = ! inputs[(size_t) input].notesMuted;
                engine.setInputNotesMuted (input, muted);
                if (onEdited) onEdited();
                ++revision;
                return muted ? "{\"muted\":true}" : "{\"muted\":false}";
            }, body, 2000))
            sendJson (sock, "200 OK", body);
        else
            sendBusy (sock);
        return;
    }
    if (path.startsWith ("/api/select"))
    {
        const int input = arg ("input"), prog = arg ("program");
        // the engine is not thread-safe for this: do it on the message thread
        MessageManager::callAsync ([this, stillHere = alive, input, prog] { if (! stillHere->load()) return; engine.selectProgram (input, prog); });
        sendJson (sock, "200 OK", "{\"ok\":true}");
        return;
    }
    /* Songs and sets. Each one nudges the revision so every other tablet
       redraws on its next poll rather than showing a stale set list. */
    if (path.startsWith ("/api/setup"))
    {
        /* GET                          the open setup's name and the setups saved beside it
           POST ...?do=save             the open file; {"need":"name"} when it has none yet
                 do=save&name=[&over=1] under a name, beside the open one; {"need":"over"} when that is another file
                 do=open&name=          one of the listed setups
           The setup's file, from the stand. Saving reads every plugin's sound, so it is given time. */
        const String what = query["do"], name = query["name"].trim();
        const bool over = arg ("over") != 0;
        String out;
        const bool answered = produceOnMessageThread ([this, what, name, over]() -> String
        {
            DynamicObject::Ptr o (new DynamicObject());
            if (what.isEmpty())
            {
                if (! onSetupList) return "{}";
                auto v = onSetupList();
                if (auto* d = v.getDynamicObject()) d->setProperty ("canOpen", settings.getBoolValue ("remoteEditing", true));
                return JSON::toString (v, true);
            }
            String wrong = tr ("The computer cannot do that.");
            /* With editing off, the stand may save the open setup and save it
               under a new name -- never over another setup's file, which is
               somebody's work gone. */
            const bool locked = ! settings.getBoolValue ("remoteEditing", true);
            if (what == "save" && onSetupSave)
            {
                wrong = onSetupSave (name, over && ! locked);
                if (locked && wrong == "exists") wrong = tr ("There is a setup of that name already, and editing from the tablet is off: choose another name.");
            }
            else if (what == "open" && onSetupOpen) wrong = onSetupOpen (name);
            if (wrong == "name")        o->setProperty ("need", "name");
            else if (wrong == "exists") o->setProperty ("need", "over");
            else if (wrong.isNotEmpty()) o->setProperty ("error", wrong);
            else
            {
                o->setProperty ("ok", true);
                if (onSetupName) o->setProperty ("name", onSetupName());
            }
            return JSON::toString (var (o.get()), true);
        }, out, 30000);
        if (! answered) { sendBusy (sock); return; }
        ++revision;
        // By the answer's own "error", not the word anywhere in it: a setup may be called "error".
        sendJson (sock, JSON::parse (out).hasProperty ("error") ? "409 Conflict" : "200 OK", out);
        return;
    }
    if (path.startsWith ("/api/setedit"))
    {
        /* POST ...?do=new&name=        a set list, made current, to fill
                 do=duplicate&index=&name=   a copy, made current
                 do=rename&index=&name=
                 do=delete&index=
                 do=add&index=&song=      the song on the end
                 do=remove&index=&pos=
                 do=move&index=&pos=&delta=
           Set lists built from the stand, each step saved at once. */
        const String what = query["do"], name = query["name"].trim();
        const int index = arg ("index", -1), song = arg ("song", -1), pos = arg ("pos", -1), delta = arg ("delta");
        MessageManager::callAsync ([this, stillHere = alive, what, name, index, song, pos, delta]
        { if (! stillHere->load()) return;
            if (what == "new")            engine.selectSet (engine.addSet (name));
            else if (what == "duplicate") { if (const int n = engine.duplicateSet (index, name); n >= 0) engine.selectSet (n); }
            else if (what == "rename")    engine.setSetName (index, name);
            else if (what == "delete")    engine.removeSet (index);
            else if (what == "add")       engine.addSongToSet (index, song);
            else if (what == "remove")    engine.removeFromSet (index, pos);
            else if (what == "move")      engine.moveInSet (index, pos, delta);
        });
        ++revision;
        sendJson (sock, "200 OK", "{\"ok\":true}");
        return;
    }
    if (path.startsWith ("/api/bookmarks"))
    {
        /* POST ...?do=add&name=&url=[&tab=1]     on the end
                 do=edit&index=&name=&url=[&tab=1]
                 do=remove&index=
                 do=move&index=&delta=
           The tablets' bookmarks, saved with the setup. An address a tablet
           could not open is refused here, with what to type instead. */
        const String what = query["do"], name = query["name"].trim();
        const int index = arg ("index", -1), delta = arg ("delta");
        const bool tab = arg ("tab") != 0;
        const auto url = Setup::cleanBookmarkUrl (query["url"]);
        if ((what == "add" || what == "edit") && url.isEmpty())
        {
            sendJson (sock, "400 Bad Request", errorJson (tr ("That is not a web page's address. Type it as the browser shows it, such as http://10.10.1.1")));
            return;
        }
        String wrong;
        const bool answered = produceOnMessageThread ([this, what, name, url, index, delta, tab]() -> String
        {
            auto list = engine.getSetup().bookmarks;
            const bool at = index >= 0 && index < (int) list.size();
            if (what == "add")
            {
                if ((int) list.size() >= Setup::maxBookmarks)
                    return tr ("There can be {n} bookmarks at most. Remove one first.", { { "n", String (Setup::maxBookmarks) } });
                list.push_back ({ name, url, tab });
            }
            else if (what == "edit" && at)    list[(size_t) index] = { name, url, tab };
            else if (what == "remove" && at)  list.erase (list.begin() + index);
            else if (what == "move" && at)
            {
                const int to = jlimit (0, (int) list.size() - 1, index + delta);
                auto b = list[(size_t) index];
                list.erase (list.begin() + index);
                list.insert (list.begin() + to, b);
            }
            else return tr ("That bookmark is not there any more.");
            engine.setBookmarks (std::move (list));
            return {};
        }, wrong, 2000);
        if (! answered) { sendBusy (sock); return; }
        if (wrong.isNotEmpty())
        {
            DynamicObject::Ptr e (new DynamicObject());
            e->setProperty ("error", wrong);
            sendJson (sock, "409 Conflict", JSON::toString (var (e.get()), true));
            return;
        }
        ++revision;
        sendJson (sock, "200 OK", "{\"ok\":true}");
        return;
    }
    if (path.startsWith ("/api/songkey"))
    {
        // POST ...?song=<index>&root=<0..11, -1 for none>&mode=<scale>: the song's key, changed from the stand.
        const int song = arg ("song", -1), root = arg ("root", -1), mode = arg ("mode");
        MessageManager::callAsync ([this, stillHere = alive, song, root, mode] { if (! stillHere->load()) return; engine.setSongKey (song, root, mode); });
        ++revision;
        sendJson (sock, "200 OK", "{\"ok\":true}");
        return;
    }
    if (path.startsWith ("/api/chartkey"))
    {
        // POST ...?song=<index>&c=<chart>&from=<0..11, -1 for what the file says>: the key a Guitar Pro tab is written in.
        const int song = arg ("song", -1), chart = arg ("c", -1), from = arg ("from", -1);
        MessageManager::callAsync ([this, stillHere = alive, song, chart, from] { if (! stillHere->load()) return; engine.setSongChartWrittenIn (song, chart, from); });
        ++revision;
        sendJson (sock, "200 OK", "{\"ok\":true}");
        return;
    }
    if (path.startsWith ("/api/chartfrets"))
    {
        // POST ...?song=<index>&c=<chart>&on=<1: going up, the fret numbers move; 0: a capo>: how a Guitar Pro tab goes up.
        const int song = arg ("song", -1), chart = arg ("c", -1), on = arg ("on");
        MessageManager::callAsync ([this, stillHere = alive, song, chart, on] { if (! stillHere->load()) return; engine.setSongChartMoveFrets (song, chart, on != 0); });
        ++revision;
        sendJson (sock, "200 OK", "{\"ok\":true}");
        return;
    }
    if (path.startsWith ("/api/songshift"))
    {
        // POST ...?song=<index>&st=<-24..24>&chart=<1: the chart moves, 0: the keyboards>: the key played tonight, from the stand.
        const int song = arg ("song", -1), st = arg ("st"), chart = arg ("chart");
        MessageManager::callAsync ([this, stillHere = alive, song, st, chart] { if (! stillHere->load()) return; engine.setSongShift (song, st, chart != 0); });
        ++revision;
        sendJson (sock, "200 OK", "{\"ok\":true}");
        return;
    }
    if (path.startsWith ("/api/song"))
    {
        const int song = arg ("index");
        MessageManager::callAsync ([this, stillHere = alive, song] { if (! stillHere->load()) return; engine.selectSong (song); });
        ++revision;
        sendJson (sock, "200 OK", "{\"ok\":true}");
        return;
    }
    if (path.startsWith ("/api/controls"))
    {
        // GET  what every pedal, knob and button does, to read from the stand.
        String body;
        if (produceOnMessageThread ([this] { return controlsJson(); }, body, 2000)) sendJson (sock, "200 OK", body);
        else sendBusy (sock);
        return;
    }
    if (path.startsWith ("/api/sounds/favorite"))
    {
        // POST ...?input=&program=&slot=&index=&name=&on=1|0   a sound starred, or no longer: the computer's favorites
        const int input = arg ("input"), program = arg ("program", -1), slot = arg ("slot"), index = arg ("index", -1);
        const bool on = arg ("on") != 0;
        const String name = query["name"];
        String out;
        const bool answered = produceOnMessageThread ([this, input, program, slot, index, name, on]() -> String
        {
            DynamicObject::Ptr o (new DynamicObject());
            const auto wrong = onSoundFavorite ? onSoundFavorite (input, program, slot, index, name, on) : String (tr ("The computer cannot do that."));
            if (wrong.isNotEmpty()) o->setProperty ("error", wrong); else o->setProperty ("ok", true);
            return JSON::toString (var (o.get()), true);
        }, out, 20000);
        if (! answered) { sendBusy (sock); return; }
        sendJson (sock, JSON::parse (out).hasProperty ("error") ? "409 Conflict" : "200 OK", out);
        return;
    }
    if (path.startsWith ("/api/sounds"))
    {
        /* GET  ...?input=&slot=                    the sounds that instrument's plugin can be given (the Sounds... list)
           POST ...?input=&program=&slot=&index=&name=   one of them, given to it now and kept with the program */
        const int input = arg ("input"), slot = arg ("slot"), program = arg ("program", -1), index = arg ("index", -1);
        const String name = query["name"];
        const bool choose = line.startsWith ("POST");
        String out;
        const bool answered = produceOnMessageThread ([this, input, slot, program, index, name, choose]() -> String
        {
            if (! choose) return onSoundList ? JSON::toString (onSoundList (input, slot), true) : String ("{}");
            DynamicObject::Ptr o (new DynamicObject());
            const auto wrong = onSoundChoose ? onSoundChoose (input, program, slot, index, name) : String (tr ("The computer cannot do that."));
            if (wrong.isNotEmpty()) o->setProperty ("error", wrong); else o->setProperty ("ok", true);
            return JSON::toString (var (o.get()), true);
        }, out, 20000);
        if (! answered) { sendBusy (sock); return; }
        if (choose) { ++revision; if (onEdited) MessageManager::callAsync ([this, stillHere = alive] { if (! stillHere->load()) return; if (onEdited) onEdited(); }); }
        sendJson (sock, choose && JSON::parse (out).hasProperty ("error") ? "409 Conflict" : "200 OK", out);
        return;
    }
    if (path.startsWith ("/api/panel"))
    {
        // GET ...?input=  the knobs of that input's current program, with their values now.
        // GET ...?input=sends  the send effects' own knobs, once for the band.
        if (query["input"] == "sends")
        {
            String body;
            if (produceOnMessageThread ([this] { return sendPanelsJson(); }, body, 2000)) sendJson (sock, "200 OK", body);
            else sendBusy (sock);
            return;
        }
        const int input = arg ("input");
        String body;
        if (produceOnMessageThread ([this, input] { return panelJson (input); }, body, 2000))
            sendJson (sock, "200 OK", body);
        else
            sendBusy (sock);
        return;
    }
    if (path.startsWith ("/api/knob"))
    {
        /* POST ...?input=&slot=&id=&value=   a knob turned on the stand: level, pan, or p:<index> a plugin parameter, value 0..1.
           The parameter is set with a short timeout, like the Stage view's knobs: a plugin that has stopped answering costs a moment. */
        const int input = arg ("input"), slot = arg ("slot"), forProgram = arg ("program", -1);
        const String id = query["id"];
        const double value = jlimit (0.0, 1.0, query["value"].getDoubleValue());
        MessageManager::callAsync ([this, stillHere = alive, input, slot, id, value, forProgram]
        { if (! stillHere->load()) return;
            if (id.startsWith ("x:"))
            {
                // A send effect's own knob: x:<send>:<its place among that send's knobs>. The band's, whatever the input.
                const auto parts = StringArray::fromTokens (id.substring (2), ":", "");
                const int k = parts.size() == 2 ? parts[0].getIntValue() : -1;
                const auto& sends = engine.getSetup().sends;
                if (k < 0 || k >= (int) sends.size() || ! sends[(size_t) k].chain.panelShownOnTablet (false)) return;
                if (onEdited) onEdited();
                engine.setPanelKnob (Engine::sendAddress (k), 0, -1, parts[1].getIntValue(), (float) value);
                engine.panelKnobsMoved (Engine::sendAddress (k), 0);
                return;
            }
            const auto& inputs = engine.getSetup().inputs;
            if (input < 0 || input >= (int) inputs.size()) return;
            const int program = inputs[(size_t) input].currentProgram;
            // A slider still moving as the program changed belongs to the old one: it must not turn a knob on the new.
            if (forProgram >= 0 && forProgram != program) return;
            if (onEdited) onEdited();
            if (id.startsWith ("s:"))
            {
                // How much of this sound goes to a send: s:<send>, on a level's scale. Switched off and on elsewhere, it stays so.
                const int k = id.substring (2).getIntValue();
                if (k < 0 || k >= (int) engine.getSetup().sends.size()) return;
                auto sl = inputs[(size_t) input].programs[(size_t) program].sendLevel (k);
                sl.gainDb = (float) (-60.0 + value * 72.0);
                engine.setProgramSend (input, program, k, sl);
                return;
            }
            if (id.startsWith ("r:"))
            {
                // A knob of the input's own effects: r:<its place among them>.
                if (! inputs[(size_t) input].rack.panelShownOnTablet (true)) return;
                engine.setPanelKnob (Engine::inputRackAddress (input), 0, -1, id.substring (2).getIntValue(), (float) value);
                engine.panelKnobsMoved (Engine::inputRackAddress (input), 0);
                return;
            }
            if (id == "level")    engine.setSlotGainDb (input, program, slot, (float) (-60.0 + value * 72.0));
            else if (id == "pan") engine.setSlotPan (input, program, slot, (float) (value * 2.0 - 1.0));
            else if (id.startsWith ("k:") && hub != nullptr)
                hub->setKnob (input, id.substring (2).getIntValue(), (float) value);     // the page's knob: the same the keyboard turns
            else if (id.startsWith ("b:") && hub != nullptr)
                hub->setButton (input, id.substring (2).getIntValue(), value >= 0.5);    // one of the instrument's buttons
            else if (id.startsWith ("c:"))
            {
                // A knob or switch of an effect chain's own panel: c:<chain>:<its place among that chain's knobs>.
                const auto parts = StringArray::fromTokens (id.substring (2), ":", "");
                if (parts.size() == 2)
                {
                    engine.setPanelKnob (input, program, parts[0].getIntValue(), parts[1].getIntValue(), (float) value);
                    engine.panelKnobsMoved (input, program);     // the knob on the laptop's screen goes with it
                }
            }
        });
        sendJson (sock, "200 OK", "{\"ok\":true}");
        return;
    }
    if (path.startsWith ("/api/page") || path.startsWith ("/api/instrument"))
    {
        /* POST /api/page?input=&dir=-1|1        the keyboard's knobs go to the previous or next page
           POST /api/instrument?input=&slot=     ...to this instrument of the program: the Stage view's buttons, on the stand */
        const int input = arg ("input"), dir = arg ("dir", 0), slot = arg ("slot", -1);
        const bool page = path.startsWith ("/api/page");
        MessageManager::callAsync ([this, stillHere = alive, input, dir, slot, page]
        { if (! stillHere->load()) return;
            if (hub == nullptr) return;
            if (page) hub->doAction (input, dir < 0 ? SurfaceControls::pageDown : SurfaceControls::pageUp);
            else      hub->setFocusSlot (input, slot);
        });
        sendJson (sock, "200 OK", "{\"ok\":true}");
        return;
    }
    // Exactly this route: the editing lock (isEditingRoute) knows it by this name and no other.
    if (path == "/api/scene" || path.startsWith ("/api/scene?"))
    {
        /* POST ...?do=add        a new scene on the song in play, holding what is loaded now
                 do=capture     the scene in play takes what is loaded now
           Only while the computer allows editing from the tablet. */
        const String what = query["do"];
        String body;
        if (produceOnMessageThread ([this, what]
            {
                const int song = engine.currentSongIndex();
                if (what == "add") engine.addScene (song, {});
                else if (what == "capture") engine.captureScene (song, engine.getScene());
                if (onEdited) onEdited();
                return transportJson();
            }, body, 3000))
        {
            ++revision;
            sendJson (sock, "200 OK", body);
        }
        else
            sendBusy (sock);
        return;
    }
    if (path.startsWith ("/api/transport"))
    {
        /* POST ...?do=toggle          play or stop
                 do=next            let a vamp through, or the next scene
                 do=section&index=  start from, or go on to, that section
                 do=click           the song's metronome on or off
           Any request answers with where it is. */
        const String what = query["do"];
        const int sectionIndex = arg ("index");
        String body;
        if (produceOnMessageThread ([this, what, sectionIndex]
            {
                if (what == "toggle")       engine.toggleTrack();
                else if (what == "next")    engine.advanceTrack();
                else if (what == "section") engine.queueTrackSection (sectionIndex);
                else if (what == "click")
                {
                    const int song = engine.getTrackSong();
                    if (song >= 0 && song < (int) engine.getSongs().size())
                        engine.setSongClick (song, ! engine.getSongs()[(size_t) song].click, engine.getSongs()[(size_t) song].beatsPerBar);
                }
                return transportJson();
            }, body, 3000))
            sendJson (sock, "200 OK", body);
        else
            sendBusy (sock);
        return;
    }

    if (path.startsWith ("/api/part"))
    {
        // POST ...?ch=N&muted=0|1 mutes a part of the armed song's MIDI files; answers with the transport.
        const int ch = arg ("ch");
        const bool muted = arg ("muted") != 0;
        String body;
        if (produceOnMessageThread ([this, ch, muted]
            {
                const int track = engine.getTrackInput(), song = engine.getTrackSong();
                if (track >= 0 && song >= 0 && song < (int) engine.getSongs().size())
                    if (const int prog = engine.getSongs()[(size_t) song].programFor (track); prog >= 0)
                        engine.setPartMuted (track, prog, ch, muted);
                return transportJson();
            }, body, 3000))
            sendJson (sock, "200 OK", body);
        else
            sendBusy (sock);
        return;
    }

    if (path.startsWith ("/api/setlist"))
    {
        const int set = arg ("index");
        MessageManager::callAsync ([this, stillHere = alive, set] { if (! stillHere->load()) return; engine.selectSet (set); });
        ++revision;
        sendJson (sock, "200 OK", "{\"ok\":true}");
        return;
    }
    if (path.startsWith ("/api/setsong"))
    {
        const int pos = arg ("pos");
        MessageManager::callAsync ([this, stillHere = alive, pos] { if (! stillHere->load()) return; engine.selectSongInSet (pos); });
        ++revision;
        sendJson (sock, "200 OK", "{\"ok\":true}");
        return;
    }
    if (path.startsWith ("/api/step"))
    {
        const bool back = arg ("dir", 1) < 0;
        MessageManager::callAsync ([this, stillHere = alive, back] { if (! stillHere->load()) return; if (back) engine.previousSong(); else engine.nextSong(); });
        ++revision;
        sendJson (sock, "200 OK", "{\"ok\":true}");
        return;
    }
    if (path.startsWith ("/api/slots"))
    {
        const int input = arg ("input");
        String body;
        if (produceOnMessageThread ([this, input] { return slotsJson (input); }, body, 2000))
            sendJson (sock, "200 OK", body);
        else
            sendBusy (sock);
        return;
    }
    if (path.startsWith ("/api/tap"))
    {

        /* Tapped on the tablet. The tap has to be timed where it happens, and it
           happens here: the round trip from a music stand is a few milliseconds
           on a local network, far below the precision of a human finger. What
           would ruin it is waiting for the next poll, so this answers with the
           new tempo rather than making the page wait a second to see it. */
        auto bpm  = std::make_shared<double> (0.0);
        auto done = std::make_shared<WaitableEvent>();
        MessageManager::callAsync ([this, stillHere = alive, bpm, done]
        { if (! stillHere->load()) return;
            *bpm = engine.tapTempo();
            if (*bpm <= 0.0) *bpm = engine.getTempoBpm();
            done->signal();
        });
        if (! done->wait (500))
        {
            sendBusy (sock);
            return;
        }
        ++revision;

        DynamicObject::Ptr o (new DynamicObject());
        o->setProperty ("tempo", *bpm);
        sendJson (sock, "200 OK", JSON::toString (var (o.get()), true));
        return;
    }
    if (path.startsWith ("/api/pluginview"))
    {
        const int input = arg ("input"), slot = arg ("slot"), effect = arg ("effect", -1), bus = arg ("bus", -1);

        /* Mirrors the plugin's own window. Needed because some plugins cannot be
           followed any other way: Kontakt's host-visible parameters are MIDI
           controller inputs, so reading one back gives what was last written to
           it, never where the drawbar actually is. */
        auto title = std::make_shared<String>();
        auto error = std::make_shared<String>();
        auto ready = std::make_shared<WaitableEvent>();
        MessageManager::callAsync ([this, stillHere = alive, input, slot, effect, bus, title, error, ready]
        { if (! stillHere->load()) return;
            const auto& setup = engine.getSetup();
            if (bus >= 1000)
            {
                // An input's own effects (1000 + the input) or a send effect's (2000 + the send): see slotsJson.
                const int address = bus >= 2000 ? Engine::sendAddress (bus - 2000) : Engine::inputRackAddress (bus - 1000);
                const auto* chainDef = engine.findDef (address, 0);
                if (chainDef == nullptr || effect < 0 || effect >= (int) chainDef->effects.size())
                    *error = tr ("That plugin is not loaded on the computer.");
                else if (const auto problem = engine.openPluginWindow (address, 0, -1, effect, title.get()); problem.isNotEmpty())
                    *error = problem;
                else if (auto* plugin = engine.getPlugin (address, 0, -1, effect))
                    plugin->keepEditorOnTop (true);
            }
            else if (bus >= 0 && bus < (int) setup.outputs.size())
            {
                // An output's master chain, reached from any input that lands on it.
                const auto& od = setup.outputs[(size_t) bus];
                if (effect < 0 || effect >= (int) od.chain.effects.size())
                    *error = tr ("That plugin is not loaded on the computer.");
                else if (const auto problem = engine.openPluginWindow (Engine::outputAddress (bus), 0, -1, effect, title.get()); problem.isNotEmpty())
                    *error = problem;
                else if (auto* shown = engine.getPlugin (Engine::outputAddress (bus), 0, -1, effect))
                    shown->keepEditorOnTop (true);
            }
            else if (input >= 0 && input < (int) setup.inputs.size())
            {
                const auto& in = setup.inputs[(size_t) input];
                const int prog = in.currentProgram;
                const auto& def = in.programs[(size_t) prog];
                // An instrument (effect -1), one of its insert effects, or (slot -1) a program effect.
                const auto* chain = def.chainFor (slot);
                const bool valid = effect < 0 ? slot >= 0 && slot < (int) def.slots.size()
                                              : chain != nullptr && effect < (int) chain->size();
                if (valid)
                {
                    if (const auto problem = engine.openPluginWindow (input, prog, slot, effect, title.get()); problem.isNotEmpty())
                        *error = problem;
                    else if (auto* shown = engine.getPlugin (input, prog, slot, effect))
                        /* Whether just opened or already open: from now on a
                           tablet is looking at it, and taps only land if it is
                           not covered. See keepEditorOnTop in the host. (None
                           for a shared instrument's row: its plugin is the
                           shared one's, not this row's.) */
                        shown->keepEditorOnTop (true);
                }
            }
            ready->signal();
        });
        const bool got = ready->wait (20000);

        DynamicObject::Ptr o (new DynamicObject());
        if (! got)
        {
            o->setProperty ("error", "StageRig is busy; try again.");
        }
        else if (error->isNotEmpty() || title->isEmpty())
        {
            o->setProperty ("error", error->isNotEmpty() ? *error : tr ("That instrument has no plugin window."));
        }
        else if (isThisComputer (sock.getHostName()))
        {
            /* The browser is on the computer itself, so there is nothing to
               mirror: the real window is on the same screen. A mirror here
               cannot work anyway -- its tab covers the window it is showing,
               so the picture is of the browser and every click lands on the
               browser. The window is open and kept above everything, which is
               the whole job; say where it is and open no tab. */
            for (int i = 0; i < 20 && PluginView::findWindow (*title) == 0; ++i)
                Thread::sleep (100);
            PluginView::bringToFront (*title);
            o->setProperty ("local", true);
        }
        else
        {
            String startError;
            // Give the window a moment to appear before looking for it.
            for (int i = 0; i < 20 && PluginView::findWindow (*title) == 0; ++i)
                Thread::sleep (100);

            const auto session = PluginView::start (*title, startError);
            if (! session.isValid()) o->setProperty ("error", startError);
            else                     o->setProperty ("port", session.webPort);
        }
        sendJson (sock, "200 OK", JSON::toString (var (o.get()), true));
        return;
    }
    if (path.startsWith ("/chart.html"))
    {
        send (sock, "200 OK", "text/html; charset=utf-8", kChartHtml, (int) strlen (kChartHtml));
        return;
    }
    if (path.startsWith ("/chart/"))
    {
        /* /chart/<song>/<n>            the file itself
           /chart/<song>/<n>/page/<p>   one rendered page of a PDF, or of written music in the song's key, from 1
           Everything is resolved through the model by index; the only file
           name used is the one the setup recorded, inside the charts folder. */
        if (! authorised (path)) { sendText (sock, "403 Forbidden", "text/plain", "bad token"); return; }
        const auto parts = StringArray::fromTokens (path.upToFirstOccurrenceOf ("?", false, false).fromFirstOccurrenceOf ("/chart/", false, false), "/", {});
        const int song = parts.size() > 0 ? parts[0].getIntValue() : -1;
        const int n    = parts.size() > 1 ? parts[1].getIntValue() : -1;
        const int page = (parts.size() > 3 && parts[2] == "page") ? parts[3].getIntValue() : 0;

        /* The model is the message thread's: what this needs of it -- the
           chart's file name, the folder, the song's key -- is read there and
           brought back, never read from this thread while a song is edited. */
        String facts;
        if (! produceOnMessageThread ([this, song, n]() -> String
            {
                const auto& songs = engine.getSongs();
                if (song < 0 || song >= (int) songs.size() || n < 0 || n >= (int) songs[(size_t) song].charts.size()) return {};
                const auto& sg = songs[(size_t) song];
                return engine.getChartsFolder().getFullPathName() + "\n" + sg.charts[(size_t) n].file + "\n"
                         + String (sg.hasKey() ? sg.chartRoot() : -1) + "\n"
                         + String (sg.hasKey() && MidiFx::keyPrefersFlats (sg.chartRoot(), sg.keyMode) ? 1 : 0) + "\n"
                         + notationKeyFor (sg.hasKey() ? sg.chartRoot() : -1, MidiFx::keyIsMinor (sg.keyMode)) + "\n"
                         + String (sg.charts[(size_t) n].writtenIn) + "\n" + String (sg.charts[(size_t) n].moveFrets ? 1 : 0) + "\n"
                         + String (sg.hasKey() ? (MidiFx::keyIsMinor (sg.keyMode) ? 1 : 0) : -1);
            }, facts, 2000))
        {
            sendBusy (sock);
            return;
        }
        const auto fact = StringArray::fromLines (facts);
        File file;
        if (fact.size() >= 4)
        {
            const auto folder = fact[0].isNotEmpty() ? File (fact[0]) : File();
            const auto name = fact[1];
            if (folder != File() && name.isNotEmpty() && ! name.containsAnyOf ("/\\") && ! name.startsWith ("."))
            {
                file = folder.getChildFile (name);
                if (page > 0)
                {
                    // A PDF's page images, or written music's pages in the song's key, or those of one part of a tab.
                    const auto inKey = fact.size() > 4 ? fact[4] : String();
                    const auto kind = chartKindFor (file);
                    /* One part of a score (part 1 up; 0 is the whole score) is drawn when it is first asked for. */
                    const int scorePart = kind == "musicxml" ? jlimit (0, 64, arg ("part")) - 1 : -1;
                    if (scorePart >= 0 && notationPages (file, inKey, scorePart).isEmpty() && notationError (file, inKey, scorePart).isEmpty()
                         && scorePart < notationParts (file).size())
                        makeNotationPagesAsync (file, inKey, {}, scorePart);
                    const auto pages = kind == "musicxml"  ? notationPages (file, inKey, scorePart)
                                     : kind == "guitarpro" ? tabPages (file, inKey, TabHow (fact.size() > 5 ? fact[5].getIntValue() : -1, fact.size() > 6 && fact[6].getIntValue() != 0), jmax (0, arg ("part")))
                                                           : chartPages (file);
                    file = page <= pages.size() ? pages[page - 1] : File();
                }
                if (file != File() && ! file.isAChildOf (folder)) file = File();
            }
        }
        if (file == File() || ! file.existsAsFile())
        {
            sendText (sock, "404 Not Found", "text/plain; charset=utf-8", tr ("No such chart."));
            return;
        }
        // A chord chart that names its key is shown in the song's -- the key played, when the transpose moves the chart.
        if (const int root = fact[2].getIntValue(); page == 0 && root >= 0 && chartKindFor (file) == "chordpro")
        {
            sendText (sock, "200 OK", chartContentTypeFor (file), transposeChordPro (file.loadFileAsString(), root, fact[3].getIntValue() != 0,
                                                                                  fact.size() > 7 ? fact[7].getIntValue() : -1));      // a chart in F#m is where a song in A is
            return;
        }
        MemoryBlock data;
        if (! file.loadFileAsData (data)) { sendText (sock, "500 Internal Server Error", "text/plain; charset=utf-8", tr ("Could not read the chart.")); return; }
        send (sock, "200 OK", chartContentTypeFor (file), static_cast<const char*> (data.getData()), (int) data.getSize());
        return;
    }
    if (path.startsWith ("/api/panic"))
    {
        // Everything stops: every note, and the backing track -- a song stopped mid-way needs both at once.
        MessageManager::callAsync ([this, stillHere = alive] { if (! stillHere->load()) return; engine.panic(); engine.stopTrack(); });
        sendJson (sock, "200 OK", "{\"ok\":true}");
        return;
    }
    {
        /* The page in the look chosen on the computer (Options): the same
           colours, written over the page's own where the mark is. */
        const auto page = String (CharPointer_UTF8 (kIndexHtml)).replace ("/*LOOK*/", lookCss (settings));
        send (sock, "200 OK", "text/html; charset=utf-8", page.toRawUTF8(), (int) page.getNumBytesAsUTF8());
    }
}

void RemoteServer::run()
{
    /* Whoever has connected and not yet said anything waits here, and nobody
       waits for them. A browser opens connections ahead of need and leaves
       them silent; so does anything else on the network that cares to. Served
       one at a time with a two-second wait for each, a handful of silent
       connections held every tablet up -- a tap on stage answered seconds
       later, or not at all for as long as they kept coming. */
    struct Caller { std::unique_ptr<StreamingSocket> sock; uint32 since; };
    std::vector<Caller> callers;
    constexpr size_t maxCallers = 48;
    constexpr uint32 silentForMs = 5000;

    while (! threadShouldExit() && running.load())
    {
        if (listener == nullptr) break;

        // Someone new: taken in at once. With callers waiting to speak the look is a short one.
        const int ready = listener->waitUntilReady (true, callers.empty() ? 250 : 15);
        if (ready < 0)
        {
            /* The listener failed (or is being closed). Without a pause this
               would spin a whole core if, say, file descriptors ran out --
               mid-set, with the audio thread competing for the machine. */
            Thread::sleep (50);
        }
        else if (ready == 1)
        {
            if (std::unique_ptr<StreamingSocket> conn { listener->waitForNextConnection() })
            {
                // Too many silent ones: the one that has said nothing longest makes room.
                if (callers.size() >= maxCallers) callers.erase (callers.begin());
                callers.push_back ({ std::move (conn), Time::getMillisecondCounter() });
            }
            else
                Thread::sleep (50);
        }

        // Whoever has sent their request is answered; whoever has gone, or said nothing for too long, is let go.
        const auto now = Time::getMillisecondCounter();
        for (size_t i = 0; i < callers.size();)
        {
            auto& c = callers[i];
            const int said = c.sock->waitUntilReady (true, 0);
            if (said == 0 && now - c.since < silentForMs) { ++i; continue; }
            if (said == 1)
            {
                // A relayed plugin stream takes the socket with it and closes it itself.
                bool takenOver = false;
                handle (*c.sock, takenOver);
                if (takenOver) (void) c.sock.release();
            }
            callers.erase (callers.begin() + (std::ptrdiff_t) i);      // the socket closes with it, unless taken over
        }
    }
}

} // namespace perf

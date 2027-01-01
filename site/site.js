// The language, the decade switch, and the newest release from GitHub: its installer behind the buttons, its notes under "What's new".
const INSTALLER = "DangerToManifold-Setup.exe"; // the same file name in every release
const REPO = "dangertomanifold/danger-to-manifold";

const WORDS = { // what this script itself writes
  en: { decade: "Decade", gauges: "Gauges of a car from the %", switches: "Switches of a car from the %", decades: ["1960s", "1970s", "1980s", "1990s"],
    none: "Read the release notes on GitHub", more: "All notes on GitHub", version: "Version" },
  pl: { decade: "Dekada", gauges: "Zegary auta z dekady: %", switches: "Przełączniki auta z dekady: %", decades: ["Lata 60.", "Lata 70.", "Lata 80.", "Lata 90."],
    none: "Zobacz opisy wydań na GitHubie (po angielsku)", more: "Wszystkie opisy na GitHubie (po angielsku)", version: "Wersja" },
};
const texts = [...document.querySelectorAll("[data-t]")], english = new Map(texts.map(e => [e, e.innerHTML]));
let lang = "en", releases = [];

function speak(to, keep) {
  lang = to;
  document.documentElement.lang = to;
  for (const e of texts) e.innerHTML = to === "pl" ? PL[e.dataset.t] : english.get(e); // our own words only
  for (const b of document.querySelectorAll("[data-lang]")) b.setAttribute("aria-pressed", b.dataset.lang === to);
  document.querySelector('[role="tablist"]').setAttribute("aria-label", WORDS[to].decade);
  tabs.forEach((t, i) => t.textContent = WORDS[to].decades[i]);
  choose(tabs.find(t => t.getAttribute("aria-selected") === "true"));
  news();
  version();
  if (keep) try { localStorage.setItem("lang", to); } catch {}
}

const tabs = [...document.querySelectorAll('[role="tab"]')];
function choose(tab, focus) {
  for (const t of tabs) {
    t.setAttribute("aria-selected", t === tab);
    t.tabIndex = t === tab ? 0 : -1;
  }
  const decade = tab.dataset.d, name = tab.textContent;
  for (const what of ["gauges", "switches"]) {
    const img = document.getElementById(what);
    img.src = `img/${what}-${decade}.webp`;
    img.alt = WORDS[lang][what].replace("%", name);
  }
  document.getElementById("dash").setAttribute("aria-labelledby", tab.id);
  if (focus) tab.focus();
}
tabs.forEach((tab, i) => {
  tab.addEventListener("click", () => choose(tab));
  tab.addEventListener("keydown", e => {
    const step = { ArrowRight: 1, ArrowLeft: -1 }[e.key];
    if (step) e.preventDefault(), choose(tabs[(i + step + tabs.length) % tabs.length], true);
  });
});

// The version behind the download buttons, always read from GitHub, so that it cannot be out of date.
function version() {
  const r = releases.find(r => !r.prerelease), file = r?.assets.find(a => a.name === INSTALLER);
  if (!file) return;
  const date = new Date(r.published_at).toLocaleDateString(lang === "pl" ? "pl-PL" : "en-GB", { day: "numeric", month: "long", year: "numeric" });
  for (const p of document.querySelectorAll("[data-version]"))
    p.textContent = `${WORDS[lang].version} ${r.tag_name.replace(/^v/, "")}, ${date}, ${Math.round(file.size / 1e6)} MB`;
}

// A release's notes: the list of what is new, or of what is in it, or all of its text. Always as plain text, whatever is in it.
function notes(body) {
  const parts = body.split(/^## /m), part = parts.find(p => p.startsWith("New in")) || parts.find(p => p.startsWith("What is in it")) || body;
  const items = part.split("\n").filter(l => /^[-*] /.test(l)).map(l => l.slice(2));
  const box = document.createElement(items.length ? "ul" : "p");
  if (items.length) for (const i of items) box.append(Object.assign(document.createElement("li"), { textContent: i.replaceAll("**", "") }));
  else box.textContent = body;
  box.lang = "en";
  return box;
}

// The newest release is open, the older ones are folded. In Polish from release/changes-pl.txt of that release, one change in each line.
const polish = new Map();
function news() {
  const box = document.getElementById("news"), make = (tag, text) => Object.assign(document.createElement(tag), { textContent: text });
  const all = make("a", WORDS[lang][releases.length ? "more" : "none"]), last = make("p", "");
  all.href = `https://github.com/${REPO}/releases`;
  last.append(all);
  box.replaceChildren(...releases.flatMap((r, i) => {
    let what = notes(r.body || "");
    if (lang === "pl" && polish.get(r.tag_name)) {
      what = document.createElement("ul");
      for (const line of polish.get(r.tag_name)) what.append(make("li", line));
    }
    const name = make("h3", r.name || r.tag_name);
    if (!i) return [name, what];
    const old = document.createElement("details"), head = document.createElement("summary");
    head.append(name);
    old.append(head, what);
    return [old];
  }), last);
  if (lang === "pl") for (const r of releases) if (!polish.has(r.tag_name)) {
    polish.set(r.tag_name, null);
    fetch(`https://raw.githubusercontent.com/${REPO}/${encodeURIComponent(r.tag_name)}/release/changes-pl.txt`)
      .then(a => (a.ok ? a.text() : ""))
      .then(t => { if (t.trim()) polish.set(r.tag_name, t.trim().split("\n")), news(); })
      .catch(() => {}); // the English notes stay
  }
}

// The map: the sign of the place you are reading about is lit, and a sign lights its place.
const signs = new Map([...document.querySelectorAll("[data-place]")].map(a => [a.dataset.place, a]));
const items = [...document.querySelectorAll(".list li")], wide = matchMedia("(min-width: 901px)");
function light(id) {
  for (const [p, a] of signs) a.classList.toggle("on", p === id);
  for (const li of items) li.classList.toggle("on", li.id === id);
}
for (const li of items) li.addEventListener("pointerenter", () => light(li.id));
for (const [p, a] of signs) a.addEventListener("click", () => light(p));
const reading = new IntersectionObserver(seen => {
  const now = seen.find(s => s.isIntersecting);
  if (now && wide.matches) light(now.target.id);
}, { rootMargin: "-8% 0px -91% 0px" });
for (const li of items) reading.observe(li);

// Photos from the game. A place for a photo stays hidden until img/photo-1.webp, -2, -3 or -4 is there and is named here.
const PHOTOS = ["photo-1", "photo-2", "photo-3", "photo-4"];
for (const f of document.querySelectorAll("[data-photo]")) if (PHOTOS.includes(f.dataset.photo)) {
  f.querySelector("img").src = `img/${f.dataset.photo}.webp`;
  f.querySelector(".slot").remove();
  f.hidden = false;
}

for (const b of document.querySelectorAll("[data-lang]")) b.addEventListener("click", () => speak(b.dataset.lang, true));
let saved = null;
try { saved = localStorage.getItem("lang"); } catch {}
speak(["en", "pl"].includes(saved) ? saved : /^pl\b/i.test(navigator.language) ? "pl" : "en");

fetch(`https://api.github.com/repos/${REPO}/releases?per_page=3`)
  .then(r => (r.ok ? r.json() : []))
  .then(list => {
    if (!list.length) return;
    if (list[0].assets.some(a => a.name === INSTALLER))
      for (const a of document.querySelectorAll("[data-download]")) a.href = `https://github.com/${REPO}/releases/latest/download/${INSTALLER}`;
    releases = list;
    news();
    version();
  })
  .catch(() => {}); // offline or over GitHub's limit: the page's own words stay

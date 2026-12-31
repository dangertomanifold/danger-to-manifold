// The language, the decade switch, and the newest release from GitHub: its installer behind the buttons, its notes under "What's new".
const INSTALLER = "DangerToManifold-Setup.exe"; // the same file name in every release
const REPO = "dangertomanifold/danger-to-manifold";

const WORDS = { // what this script itself writes
  en: { decade: "Decade", gauges: "Gauges of a car from the %", switches: "Switches of a car from the %", decades: ["1960s", "1970s", "1980s", "1990s"],
    none: "The first release is not out yet. Its notes will appear here.", more: "All notes on GitHub" },
  pl: { decade: "Dekada", gauges: "Zegary auta z dekady: %", switches: "Przełączniki auta z dekady: %", decades: ["Lata 60.", "Lata 70.", "Lata 80.", "Lata 90."],
    none: "Pierwszego wydania jeszcze nie ma. Jego opis pojawi się tutaj.", more: "Wszystkie opisy na GitHubie (po angielsku)" },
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

// A release's notes: the list under "What is in it", or all of its text. Always as plain text, whatever is in it.
function notes(body) {
  const part = body.split(/^## /m).find(p => p.startsWith("What is in it")) || body;
  const items = part.split("\n").filter(l => /^[-*] /.test(l)).map(l => l.slice(2));
  const box = document.createElement(items.length ? "ul" : "p");
  if (items.length) for (const i of items) box.append(Object.assign(document.createElement("li"), { textContent: i.replaceAll("**", "") }));
  else box.textContent = body;
  box.lang = "en";
  return box;
}

function news() {
  const box = document.getElementById("news"), make = (tag, text) => Object.assign(document.createElement(tag), { textContent: text });
  if (!releases.length) return box.replaceChildren(make("p", WORDS[lang].none));
  const all = make("a", WORDS[lang].more), p = make("p", "");
  all.href = `https://github.com/${REPO}/releases`;
  p.append(all);
  box.replaceChildren(...releases.flatMap(r => [make("h3", r.name || r.tag_name), notes(r.body || "")]), p);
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
  })
  .catch(() => {}); // offline or over GitHub's limit: the page's own words stay

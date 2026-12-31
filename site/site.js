// The decade switch, and the newest release from GitHub: its installer behind the buttons, its notes under "What's new".
const INSTALLER = "DangerToManifold-Setup.exe"; // the same file name in every release
const REPO = "dangertomanifold/danger-to-manifold";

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
    img.alt = `${what[0].toUpperCase()}${what.slice(1)} of a ${name} car`;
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

fetch(`https://api.github.com/repos/${REPO}/releases?per_page=3`)
  .then(r => (r.ok ? r.json() : []))
  .then(list => {
    if (!list.length) return;
    if (list[0].assets.some(a => a.name === INSTALLER))
      for (const a of document.querySelectorAll("[data-download]")) a.href = `https://github.com/${REPO}/releases/latest/download/${INSTALLER}`;
    const news = document.getElementById("news");
    news.replaceChildren(...list.flatMap(r => {
      const h = document.createElement("h3"), p = document.createElement("pre");
      h.textContent = r.name || r.tag_name, p.textContent = r.body || "";
      return [h, p];
    }));
  })
  .catch(() => {}); // offline or over GitHub's limit: the page's own words stay

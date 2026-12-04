const scrim = document.querySelector("#scrim");
const launcher = document.querySelector("#launcher");
const settings = document.querySelector("#settings");
const search = document.querySelector("#app-search");
const toast = document.querySelector("#toast");
let toastTimer;

function closeSurfaces() {
  scrim.hidden = true;
  launcher.hidden = true;
  settings.hidden = true;
  document.title = "Field HTML Prototype";
}

function openSurface(surface) {
  closeSurfaces();
  scrim.hidden = false;
  surface.hidden = false;
  document.title = surface === launcher
    ? "Field HTML Prototype - Applications"
    : "Field HTML Prototype - Settings";
  if (surface === launcher) {
    search.value = "";
    filterApps();
    search.focus();
  }
}

function filterApps() {
  const query = search.value.trim().toLocaleLowerCase();
  let visible = 0;
  document.querySelectorAll(".app-tile").forEach((tile) => {
    const text = `${tile.dataset.app} ${tile.dataset.search}`.toLocaleLowerCase();
    tile.hidden = !text.includes(query);
    visible += tile.hidden ? 0 : 1;
  });
  document.querySelector("#empty-state").hidden = visible !== 0;
}

function showToast(message) {
  toast.textContent = message;
  toast.classList.add("is-visible");
  clearTimeout(toastTimer);
  toastTimer = setTimeout(() => toast.classList.remove("is-visible"), 1800);
}

document.addEventListener("click", (event) => {
  const action = event.target.closest("[data-action]")?.dataset.action;
  if (action === "launcher") openSurface(launcher);
  if (action === "settings") openSurface(settings);
  if (action === "close") closeSurfaces();
  if (action === "home") closeSurfaces();

  const app = event.target.closest("[data-app]")?.dataset.app;
  if (app) {
    closeSurfaces();
    if (app === "Settings") openSurface(settings);
    else showToast(`${app} launch is not connected in this UI prototype`);
  }

  const tab = event.target.closest("[data-tab]")?.dataset.tab;
  if (tab) {
    document.querySelectorAll("[data-tab]").forEach((button) => {
      button.classList.toggle("is-active", button.dataset.tab === tab);
    });
    document.querySelectorAll("[data-page]").forEach((page) => {
      page.hidden = page.dataset.page !== tab;
    });
  }

  const accent = event.target.closest("[data-accent]")?.dataset.accent;
  if (accent) {
    document.querySelectorAll("[data-accent]").forEach((button) => {
      button.classList.toggle("is-selected", button.dataset.accent === accent);
    });
    const colors = {
      mint: ["#9ee3bd", "#347d5b"],
      coral: ["#e9967d", "#a84f42"],
      gold: ["#d7ae5e", "#8b681f"],
      blue: ["#75b8d3", "#28637b"],
    };
    document.documentElement.style.setProperty("--accent", colors[accent][0]);
    document.documentElement.style.setProperty("--accent-strong", colors[accent][1]);
  }
});

scrim.addEventListener("click", closeSurfaces);
search.addEventListener("input", filterApps);
document.addEventListener("keydown", (event) => {
  if (event.key === "Escape") closeSurfaces();
  if (event.key === "/" && !["INPUT", "TEXTAREA"].includes(document.activeElement.tagName)) {
    event.preventDefault();
    openSurface(launcher);
  }
});

document.querySelector("#show-shortcuts").addEventListener("change", (event) => {
  document.querySelector(".desktop-shortcuts").hidden = !event.target.checked;
});
document.querySelector("#show-panel").addEventListener("change", (event) => {
  document.querySelector(".panel").hidden = !event.target.checked;
});
document.querySelector("#reduce-motion").addEventListener("change", (event) => {
  document.body.classList.toggle("reduce-motion", event.target.checked);
});

function updateClock() {
  document.querySelector("#clock").textContent = new Intl.DateTimeFormat([], {
    hour: "2-digit", minute: "2-digit", hour12: false,
  }).format(new Date());
}
updateClock();
setInterval(updateClock, 30000);
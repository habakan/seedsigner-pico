<script setup lang="ts">
import { onBeforeUnmount, onMounted, ref, useTemplateRef, watch } from "vue";
import { useData, withBase } from "vitepress";

// The device page (pico/web/index.html) in its narrow layout, scaled as a whole to fit the column
const { isDark, frontmatter } = useData();
const src = withBase("/device/index.html?embed");
const [width, height] = [340, 456];
const figure = useTemplateRef<HTMLElement>("figure");
const frame = useTemplateRef<HTMLIFrameElement>("frame");
const scale = ref(1);
const fit = () => {
  const nav = parseFloat(getComputedStyle(document.documentElement).getPropertyValue("--vp-nav-height")) || 64;
  const aside = figure.value?.closest<HTMLElement>(".aside");
  const room = aside ? aside.clientWidth - parseFloat(getComputedStyle(aside).paddingLeft) : figure.value?.parentElement?.clientWidth ?? width;
  scale.value = Math.min(1, (innerHeight - nav - 160) / height, room / width);
};

type Device = { screen: string; home(): void; tap(gp: number): void };
const device = () => (frame.value?.contentWindow as (Window & { seedsigner?: Device }) | null)?.seedsigner;
const KEYS: Record<string, number> = { up: 20, down: 22, left: 17, right: 13, press: 26, "1": 27, "2": 28, "3": 1 };
const sleep = (ms: number) => new Promise((r) => setTimeout(r, ms));

// `demo:` maps section ids to a scene played from Home: a key name taps that key, "@View" waits for that screen.
// A screen is reported as its view starts, before it reads the keys, hence the pause after each wait
let run = 0;
let played: string[] | null = null;  // the steps since Home; null once the reader has used the device
const until = async (ok: () => boolean, ms = 30000) => {
  const mine = run;
  for (const end = performance.now() + ms; performance.now() < end; await sleep(50)) {
    if (mine !== run) return false;
    if (ok()) return true;
  }
  return false;
};
const play = async (steps: string[]) => {
  const mine = ++run;
  if (!(await until(() => !!device()?.screen, 60000))) return;
  const d = device()!;
  // A scene that goes on from the one played goes on from where it is; any other starts again from Home
  if (!played?.every((step, i) => step === steps[i]) || (!played.length && d.screen !== "MainMenuView")) {
    played = [];
    d.screen = "";
    d.home();
    if (!(await until(() => d.screen === "MainMenuView"))) return;
    await sleep(400);
  }
  for (const step of steps.slice(played.length)) {
    if (mine !== run) return;
    // Recorded before the pause, so a scene started meanwhile knows where the device is
    if (step.startsWith("@")) {
      if (!(await until(() => d.screen === step.slice(1)))) return;
      played.push(step);
      await sleep(600);
    } else {
      d.tap(KEYS[step]);
      played.push(step);
      await sleep(500);
    }
  }
};

// A section counts once its heading nears the top; at the page end the last visible one wins
let section = "-";
const current = () => {
  const scenes = frontmatter.value.demo ?? {};
  const end = innerHeight + scrollY >= document.documentElement.scrollHeight - 2;
  let id = "";
  for (const heading of document.querySelectorAll<HTMLElement>(".vp-doc :is(h2, h3)[id]"))
    if (scenes[heading.id] && heading.getBoundingClientRect().top < (end ? innerHeight : 140)) id = heading.id;
  return id;
};
// "docs": scrolling the text moves the device. "app": using the device moves the text
const mode = ref<"docs" | "app">("docs");
const sync = () => {
  if (mode.value === "app") return;
  const id = current();
  if (id === section) return;
  section = id;
  void play(id ? frontmatter.value.demo[id] : []);
};
watch(mode, (now) => { if (now === "docs") { section = "-"; sync(); } });

// In "app", each screen scrolls the text to the first section whose scene ends on it
const onView = (event: Event) => {
  if (mode.value !== "app") return;
  const scenes: Record<string, string[]> = frontmatter.value.demo ?? {};
  const id = Object.keys(scenes).find((k) => scenes[k].at(-1) === `@${(event as CustomEvent).detail}`);
  const heading = id && document.getElementById(id);
  if (!heading) return;
  const nav = parseFloat(getComputedStyle(document.documentElement).getPropertyValue("--vp-nav-height")) || 64;
  scrollTo({ top: heading.getBoundingClientRect().top + scrollY - nav - 24, behavior: "smooth" });
};
// Touching the device stops the scene; the next one starts again from Home
const touched = () => { run++; played = null; };
const applyTheme = () => {
  const root = frame.value?.contentDocument?.documentElement;
  if (root) root.dataset.theme = isDark.value ? "dark" : "light";
};
watch(isDark, applyTheme);
const loaded = () => {
  const win = frame.value?.contentWindow;
  applyTheme();
  win?.addEventListener("seedsigner:view", onView);
  win?.addEventListener("pointerdown", touched, true);
  win?.addEventListener("keydown", touched, true);
  section = "-";
  sync();
};
const reset = () => {
  played = null;
  if (mode.value === "app") void play([]);
  else { section = "-"; sync(); }
};

onMounted(() => { fit(); addEventListener("resize", fit); addEventListener("scroll", sync, { passive: true }); });
onBeforeUnmount(() => { run++; removeEventListener("resize", fit); removeEventListener("scroll", sync); });
</script>

<template>
  <figure ref="figure" class="demo" :style="{ width: `${width * scale}px` }">
    <div class="modes" role="group" aria-label="Demo mode">
      <button type="button" :aria-pressed="mode === 'docs'" @click="mode = 'docs'">Follow docs</button>
      <button type="button" :aria-pressed="mode === 'app'" @click="mode = 'app'">Follow device</button>
    </div>
    <div class="mode-note">
      <p :class="{ off: mode !== 'docs' }">The device follows your scrolling</p>
      <p :class="{ off: mode !== 'app' }">The text follows the device's screens</p>
    </div>
    <div class="screen" :style="{ height: `${height * scale}px` }">
      <iframe ref="frame" :src="src" title="SeedSigner in the browser" @load="loaded" :style="{ transform: `scale(${scale})` }"></iframe>
    </div>
    <figcaption>
      <button type="button" @click="reset">{{ mode === "app" ? "Back to Home" : "Reset this screen" }}</button>
      <a :href="withBase('/device/index.html')" target="_blank" rel="noopener">Open in a new tab</a>
    </figcaption>
  </figure>
</template>

<style scoped>
.demo { margin: 0 auto 24px; }
.demo .modes { display: flex; padding: 3px; border-radius: 999px; background: var(--vp-c-default-soft); }
.demo .modes button { flex: 1; padding: 6px 0; border-radius: 999px; color: var(--vp-c-text-2); font-size: 14px; font-weight: 600; }
.demo .modes button[aria-pressed="true"] { background: var(--vp-c-brand-1); color: var(--vp-c-white); }
.demo .mode-note { display: grid; margin: 6px 0 12px; color: var(--vp-c-text-2); font-size: 13px; line-height: 20px; text-align: center; }
.demo .mode-note p { grid-area: 1 / 1; margin: 0; }
.demo .mode-note .off { visibility: hidden; }
.demo .screen { position: relative; }
.demo iframe { position: absolute; top: 0; left: 0; width: 340px; height: 456px; border: 0; transform-origin: 0 0; }
.demo figcaption { display: flex; justify-content: space-between; margin-top: 8px; font-size: 14px; }
.demo figcaption :is(button, a) { color: var(--vp-c-brand-1); }
/* Room after the last section, so each heading can reach the top and play its scene */
:global(.VPDoc:has(.demo) .vp-doc) { padding-bottom: 50vh; }
:global(.aside .demo) { margin: 0; }
:global(.VPDoc:has(.demo) .aside) { max-width: 372px; }
:global(.VPDoc:has(.demo) :is(.aside-container, .aside-curtain)) { width: 340px; }
</style>

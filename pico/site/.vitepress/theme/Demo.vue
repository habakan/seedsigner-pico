<script setup lang="ts">
import { onBeforeUnmount, onMounted, ref, useTemplateRef, watch } from "vue";
import { useData, withBase } from "vitepress";

// The device page (pico/web/index.html), the case at 10 px to the mm, scaled as a whole to fit the column
const { isDark, frontmatter } = useData();
const src = withBase("/device/index.html?embed");
const [width, height] = [940, 434];
const figure = useTemplateRef<HTMLElement>("figure");
const frame = useTemplateRef<HTMLIFrameElement>("frame");
const scale = ref(1);
const fit = () => {
  const room = aside()?.clientWidth ?? figure.value?.clientWidth ?? width;
  // Above the text it stays while the text scrolls under it, so there it takes at most half the window
  scale.value = Math.min(1, (room - (aside() ? 32 : 0)) / width, (innerHeight - nav()) * (aside() ? 0.8 : 0.45) / height);
};

// Where a heading counts as read: under the nav beside the right column, or under the device pinned above the text
const nav = () => parseFloat(getComputedStyle(document.documentElement).getPropertyValue("--vp-nav-height")) || 64;
const aside = () => figure.value?.closest<HTMLElement>(".aside");
const pinned = () => nav() + (aside() ? 0 : figure.value?.offsetHeight ?? 0);

type Device = { screen: string; home(): void; tap(gp: number): void };
const device = () => (frame.value?.contentWindow as (Window & { seedsigner?: Device }) | null)?.seedsigner;
const KEYS: Record<string, number> = { up: 13, down: 17, left: 20, right: 22, press: 26, "1": 27, "2": 28, "3": 1 };
const sleep = (ms: number) => new Promise((r) => setTimeout(r, ms));

// `demo:` maps section ids to a scene played from Home: a key name taps that key, "@View" waits for that screen.
// A screen is reported as its view starts, before it reads the keys, hence the pause after each wait
let run = 0;
let played: string[] | null = null;  // the steps since Home; null once the reader has used the device
let ready = 0;  // when the device can take the next step, kept across scenes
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
    ready = performance.now() + 400;
  }
  for (const step of steps.slice(played.length)) {
    await sleep(ready - performance.now());
    if (mine !== run) return;
    if (step.startsWith("@")) {
      if (!(await until(() => d.screen === step.slice(1)))) return;
      ready = performance.now() + 600;
    } else {
      d.tap(KEYS[step]);
      ready = performance.now() + 500;
    }
    played.push(step);
  }
};

// A section counts once its heading nears the device; at the page end the last visible one wins
let section = "-";
const current = () => {
  const scenes = frontmatter.value.demo ?? {};
  const end = innerHeight + scrollY >= document.documentElement.scrollHeight - 2;
  const top = pinned() + (aside() ? 140 : 40);
  let id = "";
  for (const heading of document.querySelectorAll<HTMLElement>(".vp-doc :is(h2, h3)[id]"))
    if (scenes[heading.id] && heading.getBoundingClientRect().top < (end ? innerHeight : top)) id = heading.id;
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
  scrollTo({ top: heading.getBoundingClientRect().top + scrollY - pinned() - 16, behavior: "smooth" });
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

// The column's width settles after mount and changes with the window, so the scale follows it
let resized: ResizeObserver | undefined;  // made on mount: the build renders this page in Node, which has none
onMounted(() => { fit(); (resized = new ResizeObserver(fit)).observe(aside() ?? figure.value!); addEventListener("resize", fit); addEventListener("scroll", sync, { passive: true }); });
onBeforeUnmount(() => { run++; resized?.disconnect(); removeEventListener("resize", fit); removeEventListener("scroll", sync); });
</script>

<template>
  <figure ref="figure" class="demo">
    <div class="screen" :style="{ width: `${width * scale}px`, height: `${height * scale}px` }">
      <iframe ref="frame" :src="src" title="SeedSigner in the browser" @load="loaded" :style="{ transform: `scale(${scale})` }"></iframe>
    </div>
    <figcaption :style="{ width: `${width * scale}px` }">
      <div class="modes" role="group" aria-label="Demo mode">
        <button type="button" :aria-pressed="mode === 'docs'" title="The device follows your scrolling" @click="mode = 'docs'">Follow docs</button>
        <button type="button" :aria-pressed="mode === 'app'" title="The text follows the device's screens" @click="mode = 'app'">Follow device</button>
      </div>
      <button type="button" @click="reset">{{ mode === "app" ? "Back to Home" : "Reset this screen" }}</button>
      <a :href="withBase('/device/index.html')" target="_blank" rel="noopener">Open in a new tab</a>
    </figcaption>
  </figure>
</template>

<style scoped>
/* Above the text, pinned under the nav with the text scrolling beneath it */
.demo { position: sticky; top: var(--vp-nav-height); z-index: 10; margin: 0 auto 24px; padding: 8px 0 10px; background: var(--vp-c-bg); }
/* Beside it, a right column as wide as the text leaves, kept in view */
:global(.aside .demo) { position: static; margin: 0; padding: 0; }
:global(.VPDoc:not(.has-sidebar):has(.demo) .content) { flex: 1 1 580px; min-width: 0; max-width: 760px; }
:global(.VPDoc:has(.demo) .aside) { flex: 0 1 632px; min-width: 0; max-width: 632px; }
:global(.VPDoc:has(.demo) .aside-container) { position: sticky; width: auto; height: auto; }
:global(.VPDoc:has(.demo) .aside-curtain) { display: none; }
:global(.VPDoc:not(.has-sidebar):has(.demo) .container) { max-width: 1600px; }
.demo :is(.screen, figcaption) { position: relative; margin: 0 auto; }
.demo iframe { position: absolute; top: 0; left: 0; width: 940px; height: 434px; border: 0; transform-origin: 0 0; }
.demo figcaption { display: flex; align-items: center; gap: 16px; font-size: 14px; white-space: nowrap; }
.demo figcaption > :is(button, a) { color: var(--vp-c-brand-1); }
.demo figcaption > a { margin-left: auto; }
.demo .modes { display: flex; padding: 3px; border-radius: 999px; background: var(--vp-c-default-soft); }
.demo .modes button { padding: 4px 14px; border-radius: 999px; color: var(--vp-c-text-2); font-weight: 600; }
.demo .modes button[aria-pressed="true"] { background: var(--vp-c-brand-1); color: var(--vp-c-white); }
/* Room after the last section, so each heading can reach the device and play its scene */
:global(.VPDoc:has(.demo) .vp-doc) { padding-bottom: 50vh; }
</style>

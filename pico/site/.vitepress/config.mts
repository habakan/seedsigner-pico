import { fileURLToPath } from "node:url";
import { defineConfig } from "vitepress";

const repo = "https://github.com/habakan/seedsigner-pico";

// The device page comes from `make -C pico web`, which puts it in build/pico/web/public/device/
export default defineConfig({
  title: "SeedSigner on the Pico",
  description: "SeedSigner's own Python on a Raspberry Pi Pico 2, and in your browser",
  base: "/seedsigner-pico/",
  outDir: "../../build/pico/docs",
  vite: { publicDir: fileURLToPath(new URL("../../../build/pico/web/public", import.meta.url)) },
  themeConfig: {
    nav: [
      { text: "Guide", link: "/" },
      { text: "Device in a tab", link: "/device/index.html", target: "_blank" },
    ],
    sidebar: [{ text: "Guide", items: [{ text: "Signing a PSBT", link: "/" }] }],
    socialLinks: [{ icon: "github", link: repo }],
    outline: false,
  },
});

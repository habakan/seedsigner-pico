<script setup lang="ts">
import { useData } from "vitepress";
import DefaultTheme from "vitepress/theme";
import Demo from "./Demo.vue";

// The device is as wide as the case, so it sits above the text rather than in the right column
const { frontmatter } = useData();
</script>

<template>
  <DefaultTheme.Layout>
    <template #doc-before><Demo v-if="frontmatter.demo" /></template>
  </DefaultTheme.Layout>
</template>

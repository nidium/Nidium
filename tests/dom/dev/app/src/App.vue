<script setup lang="ts">
import { ref } from "vue";

/* Kept when the template or the style changes */
const count = ref(0);

setTimeout(() => { count.value = 7; }, 50);
</script>

<template>
    <h1 id="title">first</h1>
    <p id="count">{{ count }}</p>
</template>

<style scoped>
#count { padding-left: 10px; }
</style>

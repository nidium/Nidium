<script setup lang="ts">
import type { Todo } from "./types.ts";

const props = defineProps<{ todo: Todo }>();
const emit = defineEmits<{
    toggle: [id: number];
    remove: [id: number];
}>();
</script>

<template>
    <li :class="['todo', { done: props.todo.done }]" :data-id="props.todo.id" :style="{ opacity: props.todo.done ? 0.5 : 1 }">
        <span class="label" @click="emit('toggle', props.todo.id)">{{ props.todo.text }}</span>
        <button class="remove" @click="emit('remove', props.todo.id)">x</button>
    </li>
</template>

<style scoped>
.label { flex: 1; }
.remove { color: #b91c1c; }
</style>

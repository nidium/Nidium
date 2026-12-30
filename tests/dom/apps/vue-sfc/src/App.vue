<script setup lang="ts">
import { computed, ref, watchEffect } from "vue";

import TodoItem from "./TodoItem.vue";
import type { Todo } from "./types.ts";

const todos = ref<Todo[]>([
    { id: 1, text: "milk", done: false },
    { id: 2, text: "bread", done: true },
    { id: 3, text: "eggs", done: false }
]);
const text = ref("");
const left = computed(() => todos.value.filter((todo) => !todo.done).length);

watchEffect(() => {
    document.title = left.value + " left";
});

function toggle(id: number) {
    const todo = todos.value.find((todo) => todo.id == id);

    if (todo) {
        todo.done = !todo.done;
    }
}

function remove(id: number) {
    todos.value = todos.value.filter((todo) => todo.id != id);
}

function add() {
    todos.value.push({ id: Date.now(), text: text.value, done: false });
    text.value = "";
}
</script>

<template>
    <h1>todos</h1>
    <div class="new">
        <input v-model="text" placeholder="what?">
        <button class="add" @click="add">add</button>
        <button class="reverse" @click="todos.reverse()">reverse</button>
    </div>
    <ul v-if="todos.length">
        <TodoItem v-for="todo in todos" :key="todo.id" :todo="todo" @toggle="toggle" @remove="remove"/>
    </ul>
    <p v-else class="empty">nothing to do</p>
    <p class="count">{{ left }} left</p>
    <!-- Static markup: the compiler of Vue would write it as HTML for innerHTML (see @nidium/vite-plugin) -->
    <footer class="help">
        <p>Click a todo to mark it done,<br>click <b>x</b> to remove it.</p>
        <hr>
        <dl class="keys">
            <dt><kbd>Enter</kbd></dt><dd>adds</dd>
            <dt><kbd>Tab</kbd></dt><dd>moves</dd>
            <dt><input type="checkbox" disabled></dt><dd>done</dd>
        </dl>
        <p class="small">A <i>single file component</i> &mdash; <code>&lt;script setup lang="ts"&gt;</code></p>
        <p class="small">Built by <b>Vite</b>, run by <b>nidium</b>.</p>
    </footer>
</template>

<style scoped>
h1 { margin: 0 0 8px 0; }
.new { display: flex; gap: 6px; }
.help { margin-top: 16px; color: #64748b; font-size: 12px; }
</style>

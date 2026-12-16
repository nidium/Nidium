// What Onde costs while it plays (given to it by bench.py): the frames of 12 seconds on a page, with the deck
// that moves. MARKS is when these 12 seconds start and end, for the processor time bench.py samples.
// BUSY_ROUTE: the page; BUSY_SCREEN: the screen of the deck (scope, bars, words, milk).
const raf = () => new Promise(requestAnimationFrame);
const was = ui.screen;
if (globalThis.BUSY_SCREEN) ui.screen = globalThis.BUSY_SCREEN;
player.play(library.tracks.slice(0, 4), 0, { label: "Keepers", to: "/keepers" });
await wait(3000);
await router.push(globalThis.BUSY_ROUTE ?? "/"); await wait(5000);
console.log(`PROBE busy starts: ${player.playing ? "playing" : "not playing"}, screen ${ui.screen}`);
const markStart = Date.now();
const gaps = [];
let t = await raf();
for (const end = t + 12000; t < end;) { const now = await raf(); gaps.push(now - t); t = now; }
const sorted = gaps.slice().sort((a, b) => a - b), sum = gaps.reduce((a, b) => a + b, 0);
console.log(`MARKS ${markStart} ${Date.now()} ${player.playing ? "playing" : "not playing"} at ${Math.round(player.position)}`);
console.log(`PROBE busy: ${(1000 * gaps.length / sum).toFixed(1)} frames a second, median ${sorted[gaps.length >> 1].toFixed(1)} ms, 99 in 100 under ${sorted[Math.floor(gaps.length * 0.99)].toFixed(1)}, ` +
            `worst ${sorted[gaps.length - 1].toFixed(0)}, ${gaps.filter((g) => g > 25).length} over 25 ms`);
ui.screen = was;
console.log("PROBE done");

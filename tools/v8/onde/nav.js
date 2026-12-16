// What going to each page of Onde costs (given to it by bench.py). From the records to the page and back,
// several times:
//   vue:    from router.push() until it's done: Vue made the page and told the DOM (which is JS too)
//   script: until the loop is free again; the frame that lays the page out and paints it may be in it
//   frame:  the frame that follows
//   shown:  from the push to the end of that frame;  settled: to the end of the last frame of more than 25 ms
// NAV_WAIT: what is waited between two pages. 30 for a sampling (perf) that is of the pages, not of what waits
const ROUNDS = globalThis.NAV_ROUNDS ?? 5, LONG = 25, WAIT = globalThis.NAV_WAIT ?? 700;
const raf = () => new Promise(requestAnimationFrame);
const idle = () => new Promise((done) => setTimeout(done, 0));
const profile = typeof process == "object" && !!process.env?.NIDIUM_NATIVE_PROFILE;

async function go(path, short = false) {
    const t0 = performance.now();
    await router.push(path);
    const vue = performance.now() - t0;
    await idle();
    const script = performance.now() - t0;
    const frames = [await raf()];
    // Until a second went by, or half a second without a long frame
    for (let quiet = 0; frames.length < 90 && quiet < (short ? 2 : 30);) {
        frames.push(await raf());
        quiet = frames[frames.length - 1] - frames[frames.length - 2] > LONG ? 0 : quiet + 1;
    }
    const gaps = frames.slice(1).map((t, i) => t - frames[i]);
    let last = -1;
    gaps.forEach((gap, i) => { if (gap > LONG) last = i; });
    return { vue, script, wait: frames[0] - t0 - script, frame: gaps[0], shown: frames[1] - t0,
             settled: (last < 0 ? frames[1] : frames[last + 1]) - t0,
             long: gaps.filter((gap, i) => i > 0 && gap > LONG).map((gap) => Math.round(gap)) };
}

const median = (list) => list.slice().sort((a, b) => a - b)[Math.floor(list.length / 2)];
const ms = (n) => String(Math.round(n)).padStart(4);
const line = (label, r) => `${label.padEnd(28)} vue ${ms(r.vue)}  script ${ms(r.script)}  frame ${ms(r.frame)}  shown ${ms(r.shown)}  settled ${ms(r.settled)}` +
    (r.long.length ? `  then long frames: ${r.long.join(" ")}` : "");

const records = library.records.length > 5 ? library.records : library.counter;
const record = records[0], artist = library.artists[0], tape = library.tapes[0];
const pages = [["artists", "/artists"], ["playlists", "/tapes"], ["keepers", "/keepers"], ["mix", "/mix"],
               ["search", "/search"], ["settings", "/settings"], ["a record", `/record/${record.id}`],
               ["an artist", `/artist/${artist.id}`], ["a playlist", `/tape/${tape.id}`],
               // Another one at each visit: a page that is kept is only made once
               ["another record", (i) => `/record/${records[(i + 1) % records.length].id}`],
               ["another artist", (i) => `/artist/${library.artists[(i + 1) % library.artists.length].id}`]];
const only = globalThis.NAV_ONLY;

await router.push("/"); await wait(2500);
console.log(`PROBE nav: ${ROUNDS} times each, ms${profile ? ", with the profile on" : ""}`);

for (const [name, path] of pages) {
    if (only && !only.includes(name)) continue;
    const there = [], back = [];
    if (profile) { await wait(2300); console.log(`PROBE phase ${name} starts`); await wait(2300); }
    for (let i = 0; i < ROUNDS; i++) {
        there.push(await go(typeof path == "function" ? path(i) : path, WAIT < 700)); await wait(WAIT);
        back.push(await go("/", WAIT < 700)); await wait(WAIT);
    }
    if (profile) { await wait(2300); console.log(`PROBE phase ${name} ends`); }
    console.log("PROBE " + line(`to ${name}, first time`, there[0]));
    const later = there.slice(1), pick = (key) => median(later.map((r) => r[key]));
    if (later.length) console.log("PROBE " + line(`to ${name}, after`, { vue: pick("vue"), script: pick("script"), frame: pick("frame"), shown: pick("shown"), settled: pick("settled"),
                                                         long: later[Math.floor(later.length / 2)].long }));
    const b = (key) => median(back.map((r) => r[key]));
    console.log("PROBE " + line(`back to the records`, { vue: b("vue"), script: b("script"), frame: b("frame"), shown: b("shown"), settled: b("settled"), long: back[back.length >> 1].long }));
}
console.log("PROBE done");

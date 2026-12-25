/*
   Copyright 2026 Nidium Inc. All rights reserved.
   Use of this source code is governed by a MIT license
   that can be found in the LICENSE file.
*/

/*
    What moves without a script : the tables "CSS transitions" and "Moving a large panel" of
    docs/guide/concepts/performance.md.

        --what=elements  --n=1000 elements with a transition each (240 points in 1.9 s : they move at each frame), --property=transform | opacity | left
                         --look=plain | round | border | shadow | clip | all, what each one is drawn with (plain by default)
        --what=panel     a panel with 1,000 elements in it, --property=translate | scale | rotate | opacity

    How it's measured : ../probe/run.py
*/
const arg = (name, value) => {
    const found = process.argv.find((v) => v.startsWith(`--${name}=`));

    return found ? found.split("=")[1] : value;
};
const root = document.getElementById("root"), property = arg("property", "transform");

if (arg("what", "elements") === "panel") {
    const boxes = Array.from({ length: 1000 }, (_, i) => `<div style="position:absolute;left:${(i % 25) * 39 + 5}px;top:${Math.floor(i / 25) * 19 + 5}px;width:36px;height:16px;border-radius:4px;background:rgb(250,${100 + (i % 150)},120);font:10px Helvetica">n ${i}</div>`);
    const frames = {
        translate: [{ transform: "translateX(0px)" }, { transform: "translateX(60px)" }],
        scale: [{ transform: "scale(1)" }, { transform: "scale(0.8)" }],
        rotate: [{ transform: "rotate(0deg)" }, { transform: "rotate(20deg)" }],
        opacity: [{ opacity: 1 }, { opacity: 0.2 }],
    };

    root.innerHTML = `<div id="panel" style="position:absolute;left:0;top:0;width:990px;height:800px;background:rgb(240,240,250)">${boxes.join("")}</div>`;
    document.getElementById("panel").animate(frames[property], { duration: 2000, iterations: Infinity, direction: "alternate" });
} else {
    const x = (i) => (i % 50) * 20;
    const value = {
        transform: (i, on) => `translateX(${on * 240}px)`,
        opacity: (i, on) => (on ? "0.2" : "1"),
        left: (i, on) => `${x(i) + on * 240}px`,
    }[property];
    const looks = {
        plain: "",
        round: "border-radius:5px",
        border: "border-radius:5px;border:1px solid rgb(20,20,60)",
        shadow: "border-radius:5px;box-shadow:0 2px 6px rgba(0,0,0,0.4)",
        clip: "border-radius:5px;overflow:hidden",
        all: "border-radius:5px;border:1px solid rgb(20,20,60);box-shadow:0 2px 6px rgba(0,0,0,0.4)",
    };
    const look = looks[arg("look", "plain")], inside = arg("look", "plain") === "clip" ? '<div style="width:30px;height:12px;background:gold"></div>' : "";
    const elements = Array.from({ length: parseInt(arg("n", "1000")) }, (_, i) => {
        const e = document.createElement("div");

        e.style.cssText = `position:absolute;left:${x(i)}px;top:${(Math.floor(i / 50) * 40) % 800}px;width:15px;height:30px;background:rgb(${i % 255},80,120);transition:${property} 1900ms linear;${look}`;
        e.innerHTML = inside;
        root.appendChild(e);
        return e;
    });
    let on = 0;
    const flip = () => {
        on = 1 - on;
        elements.forEach((e, i) => { e.style[property] = value(i, on); });
    };

    setTimeout(flip, 300);
    setInterval(flip, 2000);
}

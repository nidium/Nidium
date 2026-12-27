/*
    For checking the showcase from a script, as the other demos have : options given after the NML file.

        --size=440x956      the size of the window (a phone held upright, to see its layout on a desktop)
        --page=motion       the page to open (on a phone, pushed over the list)
        --home              on a phone, back to the list of the pages
        --scroll=600        how far the page is scrolled down
        --press=.lanes      clicks the first element of a selector (several : separated by a ;), 600 ms after the page
        --shot=shot.png     a picture of the window after --wait milliseconds (1500), then quits

    nidium index.nml --size=440x956 --page=controls --shot=controls.png
*/
(function () {
    const option = (name) => {
        const found = process.argv.find((arg) => arg === `--${name}` || arg.startsWith(`--${name}=`));

        return found === undefined ? null : found.slice(name.length + 3);
    };

    async function shot(name) {
        const { writeFileSync } = await import("node:fs");

        writeFileSync(name, new Uint8Array(document.documentElement.toImage().data));
    }

    window.addEventListener("load", () => {
        const size = option("size");

        if (size) {
            const [width, height] = size.split("x").map(Number);

            window.setSize(width, height);
        }

        setTimeout(() => {
            const page = option("page");

            if (page) {
                Showcase.show(page);
            } else if (option("home") !== null) {
                Showcase.back();
            }

            const scroll = Number(option("scroll"));

            if (scroll) {
                setTimeout(() => {
                    const root = Showcase.current && Showcase.current.root;
                    const scroller = root && (root.querySelector(".scroll") || root.querySelector("#reader"));

                    if (scroller) {
                        scroller.scrollTop = scroll;
                    }
                }, 400);
            }

            const press = option("press");

            if (press) {
                setTimeout(() => {
                    for (const selector of press.split(";")) {
                        const node = document.querySelector(selector);

                        if (node) {
                            node.click();
                        } else {
                            console.log(`--press: nothing is ${selector}`);
                        }
                    }
                }, 600);
            }

            if (option("shot") !== null) {
                setTimeout(async () => {
                    await shot(option("shot"));
                    process.exit();
                }, Number(option("wait")) || 1500);
            }
        }, 300);
    });
})();

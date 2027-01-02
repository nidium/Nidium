/*
    Where the output goes while the console window is shown and once it's hidden (console.show(),
    console.hide()). run.sh beside this file runs it and reads what reaches the standard output:

        tests/console/run.sh

    One line per step, each marked. A line written while the window is open goes to that window, the
    others to the standard output : what run.sh reads tells which step did what. The window is shown and
    hidden twice, so that a console that can't be shown again after it was hidden is seen too.
*/

const step = (ms) => new Promise((resolve) => setTimeout(resolve, ms));

/* Long enough for GTK to map and unmap the window (its events are asked every 4 ms, X11UIInterface.cpp) */
const settle = 200;

async function run()
{
    console.log("[1] before show");
    await step(settle);

    console.show();
    console.log("[2] shown");
    await step(settle);

    console.hide();
    console.log("[3] hidden");
    await step(settle);

    console.show();
    console.log("[4] shown again");
    await step(settle);

    console.hide();
    console.log("[5] hidden again");
    await step(settle);

    process.exit(0);
}

run();

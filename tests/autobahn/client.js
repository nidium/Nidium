// Runs each case of the server of Autobahn : sends back what it gets, until the server closes
const URL_SERVER = "ws://127.0.0.1:9101";

function run(path, onmessage) {
    return new Promise((done) => {
        const client = new WebSocket(URL_SERVER + path);
        const timeout = setTimeout(() => {
            console.log("timeout : " + path);
            client.close();
            done();
        }, 20000);

        client.onmessage = (ev) => onmessage(client, ev.data);
        client.onclose = () => {
            clearTimeout(timeout);
            done();
        };
    });
}

(async function() {
    let count = 0;

    await run("/getCaseCount", (client, data) => { count = parseInt(data); });

    for (let i = 1; i <= count; i++) {
        await run("/runCase?case=" + i + "&agent=client", (client, data) => client.send(data));
    }

    await run("/updateReports?agent=client", () => {});
    process.exit(0);
})();

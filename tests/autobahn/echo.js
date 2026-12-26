// Sends back what it gets, for the client of Autobahn
const server = new WebSocketServer("ws://0.0.0.0:9102/");

server.onmessage = (peer, ev) => peer.send(ev.data);

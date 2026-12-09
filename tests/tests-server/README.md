# Nidium tests server

This directory contains nidium Socket/HTTP/WebSocket test server. It can be run trough Docker or in standalone mode

## Docker
Run locally (HTTP on the port 8888, HTTPS with a self signed certificate on 8443):
```
docker compose up local_tests
```

## Standalone
It's also possible to run the test server without Docker:
```
python3 -m venv .venv/
source .venv/bin/activate
pip install -r requirements.txt
python server.py --ssl
```
then run the tests: they use 127.0.0.1 with the ports 8888 and 8443 by default (`--tests-server`, `--tests-server-port` and
`--tests-server-secure-port` change them)

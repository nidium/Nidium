#!/bin/bash
# WebSocket against the test suite of Autobahn (Docker) : its client on our server, our client on its server.
#
#   tests/autobahn/run.sh [server|client]        NIDIUM_SERVER=<path> for another build (default : bin/nidium-server)
#
# About a minute. Fails when a case does. Without the cases of the compression (12 and 13), which nidium doesn't
# have. How the connection ends isn't counted : our server lets the client close it first (notes/network.md).
cd "$(dirname "$0")" || exit 1
server=${NIDIUM_SERVER:-$PWD/../../bin/nidium-server}
image=crossbario/autobahn-testsuite
out=$(mktemp -d)
name=nidium-autobahn-$$
export NIDIUM_MUTE=1

clean() {
    [ -n "$echo" ] && kill "$echo" 2>/dev/null
    docker rm -f "$name" >/dev/null 2>&1
    rm -rf "$out"
}
trap clean EXIT

# Docker doesn't look for the image in the middle of the tests
docker image inspect $image >/dev/null 2>&1 || docker pull --platform linux/amd64 $image || exit 1

wstest() { # <mode> <specification> [options of docker]
    mode=$1; spec=$2; shift 2
    docker run --rm --platform linux/amd64 --add-host host.docker.internal:host-gateway -v "$out:/out" "$@" \
        $image wstest -m "$mode" -s "/out/$spec"
}

if [ "$1" != client ]; then
    "$server" "$PWD/echo.js" > "$out/echo.log" 2>&1 &
    echo=$!
    sleep 0.5
    n=0
    # Side by side : its client waits a second at the end of each case
    for cases in '"1.*","2.*","3.*","4.*","5.*"' '"6.1.*","6.2.*","6.3.*","6.4.*","6.5.*","6.6.*","6.7.*","6.8.*"' \
                 '"6.9.*","6.10.*","6.11.*","6.12.*","6.13.*"' '"6.14.*","6.15.*","6.16.*","6.17.*","6.18.*"' \
                 '"6.19.*","6.20.*","6.21.*","6.22.*","6.23.*"' '"7.*","10.*"' '"9.*"'; do
        n=$((n + 1))
        echo "{\"outdir\":\"/out/server$n\",\"servers\":[{\"agent\":\"server\",\"url\":\"ws://host.docker.internal:9102\"}],\"cases\":[$cases],\"exclude-cases\":[],\"exclude-agent-cases\":{}}" > "$out/$n.json"
        wstest fuzzingclient $n.json > "$out/$n.log" 2>&1 &
        parts="$parts $!"
    done
    wait $parts
fi

if [ "$1" != server ]; then
    echo '{"url":"ws://0.0.0.0:9101","outdir":"/out/client","cases":["*"],"exclude-cases":["12.*","13.*"],"exclude-agent-cases":{}}' > "$out/client.json"
    wstest fuzzingserver client.json -d --name "$name" -p 127.0.0.1:9101:9101 > /dev/null
    for _ in $(seq 30); do
        curl -s -o /dev/null --max-time 1 http://127.0.0.1:9101/ && break
        sleep 0.5
    done
    "$server" "$PWD/client.js"
fi

python3 -I summary.py "$out" ${1:-server client}

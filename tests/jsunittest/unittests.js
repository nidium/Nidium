/*
   Copyright 2016 Nidium Inc. All rights reserved.
   Use of this source code is governed by a MIT license
   that can be found in the LICENSE file.
*/

import TestsRunner from '../testrunner.js';
// tests/tests-server, run locally (see its README) : there is no public one
var testsServerHost = "127.0.0.1";
var testsServerPort = 8888
var testsServerSecurePort = 8443

var args = {};
var gotKey = null;
var idx = 0;
for (var i = 0; i < process.argv.length; i++) {
    var value = process.argv[i];

    if (i == 0) {
        args["_file"] = value;
    } else if (value[0] == "-") {
        var skip = value[1] == "-" ? 2 : 1;
        var eq = value.indexOf("=");
        /* --key=value : what the frontend needs, Cocoa takes a value alone for a file to open */
        if (eq > 0) {
            args[value.substring(skip, eq)] = value.substring(eq + 1);
            gotKey = null;
            continue;
        }
        gotKey = value.substr(skip, value.length);
        args[gotKey] = true;
    } else if (gotKey) {
        args[gotKey] = value;
        gotKey = null;
    } else {
        args[idx] = value;
        idx++;
    }

}

var tr = new TestsRunner();
var Suites = [];

if (args["regex"]) {
    tr.setTestRegex(args["regex"]);
}

if (args["save"]) {
    tr.setSaveVisualDiff(true);
}

if (args["tests-server"]) {
    testsServerHost = args["tests-server"];
}

if (args["tests-server-port"]) {
    testsServerPort = args["tests-server-port"];
}

if (args["tests-server-secure-port"]) {
    testsServerSecurePort = args["tests-server-secure-port"];
}

/* --local-tests-server is the default, the option is still accepted */

// What the suites read : they are modules, the globals are what they share
Object.assign(globalThis, {
    TESTS_SERVER_HOST: testsServerHost,
    TESTS_SERVER_PORT: testsServerPort,
    TESTS_SERVER_SECURE_PORT: testsServerSecurePort,

    WS_TEST_URL: `ws://${testsServerHost}:${testsServerPort}/ws`,
    WS_TEST_SECURE_URL: `wss://${testsServerHost}:${testsServerSecurePort}/ws`,

    HTTP_TEST_URL: `http://${testsServerHost}:${testsServerPort}/http`,
    HTTP_TEST_SECURE_URL: `https://${testsServerHost}:${testsServerSecurePort}/http`
});

if (args["file"]) {
    Suites.push(args["file"]);
} else {
    Suites = [
        'Global/Global_load.js',
        'File/File.js',
        'Process/process.js',
        'Node/modules.js',
        'Node/path.js',
        'Node/events.js',
        'Node/buffer.js',
        'Node/os.js',
        'Node/process.js',
        'Node/fs.js',
        'Node/child_process.js',
        'Node/zlib.js',
        'HTTP/HTTPServer.js',
        'HTTP/HTTPClient.js',
        'HTTP/HTTPStream.js',
        'Thread.js',


        'JS/JS_btoa.js',
        'JS/JS_web.js',
        'JS/JS_crypto.js',
        'JS/JS_timers.js',
        'JS/JS_async.js',
        'JS/JS_events.js',
        'JS/JS_arguments.js',
        'JS/JS_modules.js',
        'JS/JS_ctypes.js',
        'VM.js',
        'Socket/basic.js',
        'Socket/websocket-client.js',
        'Socket/websocket-server.js'
    ];

    if (args["frontend"]) {
        Suites = Suites.concat([
            'Navigator.js',
            'Image.js',
            'ImageFormats.js',
            'Canvas.js',
            'CanvasPixels.js',
            'WebGL.js',
            'Layout.js',
            'Paragraph.js',
            'Box.js',
            'Animate.js',
            'Transform.js',
            'BackgroundEffect.js',
            'Display.js',
            'DB.js', // Only for frontend, because server does not support "cache://"
            'Storage.js',
            'HTTP/HTTPCache.js', // Only the frontend keeps what it loads by its URL
            'HTTP/Fetch.js', // fetch() is in the JS of the frontend (src/Embed/additions)
            'Modules/Modules_linked.js', // Native modules : nativeModule() is the frontend's
            'WindowSize.js', // Resizes the window : after the suites laid out in its size
        ]);

        // A build option (NIDIUM_AUDIO)
        if (globalThis.Audio) {
            Suites.push(
                'AV/AudioContext.js',
                'AV/AudioInput.js',
                'AV/SourceNode.js',
                'AV/CustomeNode.js',
                'AV/CustomSourceNode.js',
                'AV/AudioThread.js',
                'AV/GainNode.js',
                'AV/Graph.js',
                'AV/Video.js'
            );
        }

        // A build option (NIDIUM_WEBGPU)
        if (__nidium__.gpu) {
            Suites.push('WebGPU.js');
        }
    }
};

await tr.load(Suites, import.meta.url);
tr.run(function() {
    tr.report(true);
});


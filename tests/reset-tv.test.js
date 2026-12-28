const assert = require("node:assert/strict");
const fs = require("node:fs");
const path = require("node:path");
const vm = require("node:vm");

const source = fs.readFileSync(path.join(__dirname, "..", "Main.qml"), "utf8");

function qmlFunction(name) {
    const start = source.indexOf(`function ${name}(`);
    assert.notEqual(start, -1, `${name} is missing`);
    const opening = source.indexOf("{", start);
    let depth = 1;
    let end = opening + 1;
    while (depth && end < source.length) {
        if (source[end] === "{") depth++;
        if (source[end] === "}") depth--;
        end++;
    }
    assert.equal(depth, 0, `${name} is incomplete`);
    return source.slice(start, end);
}

function makeHarness(initialSource, active) {
    const state = { active, stops: 0, clears: 0, displayClears: 0, deferred: [] };
    const root = {
        resetPending: false,
        resetTargetTv: false,
        tvTransitionBlack: false,
        appCurrentParams: {},
        appNavStack: [],
        dismissScreenSaver() {}
    };
    const moduleLoader = {
        source: initialSource,
        setSource(next) { this.source = next; },
        forceActiveFocus() {}
    };
    const context = {
        root, moduleLoader,
        idleTracker: { mpvActive: true, resetActivity() {} },
        Qt: { callLater: callback => { state.deferred.push(callback); } },
        mpvController: {
            playbackActive: () => state.active,
            stop: () => { state.stops++; },
            clearTape: () => { state.clears++; }
        },
        vcrHardware: { clearTapeLoaded: () => { state.displayClears++; } }
    };
    for (const property of ["resetPending", "resetTargetTv", "tvTransitionBlack", "appNavStack", "appCurrentParams"])
        Object.defineProperty(context, property, {
            get: () => root[property],
            set: value => { root[property] = value; }
        });
    vm.createContext(context);
    root.finishReset = vm.runInContext(`(${qmlFunction("finishReset")})`, context);
    const reset = vm.runInContext(`(${qmlFunction("onActionRequested")})`, context);
    const playbackEnded = vm.runInContext(`(${qmlFunction("onPlaybackEnded")})`, context);
    return { state, root, moduleLoader, reset, playbackEnded };
}

const tv = "modules/tv/views/Root.qml";
const menu = "views/ModuleList.qml";
const tvRootSource = fs.readFileSync(path.join(__dirname, "..", tv), "utf8");

{
    const test = makeHarness(menu, false);
    test.reset("RESET");
    assert.equal(test.moduleLoader.source, tv);
    assert.equal(test.root.appNavStack.length, 1);
    test.state.active = true;
    test.reset("RESET");
    assert.equal(test.state.stops, 1);
    assert.equal(test.moduleLoader.source, tv);
    test.state.active = false;
    test.playbackEnded(0, 0, "stopped");
    assert.equal(test.moduleLoader.source, tv);
    assert.equal(test.state.deferred.length, 1);
    test.state.deferred.shift()();
    assert.equal(test.moduleLoader.source, menu);
    assert.equal(test.state.clears, 1);
    assert.equal(test.state.displayClears, 1);
}

{
    const test = makeHarness(tv, false);
    test.root.tvTransitionBlack = true;
    test.reset("RESET");
    assert.equal(test.moduleLoader.source, menu);
    assert.equal(test.root.tvTransitionBlack, false,
        "returning from TV mode must reveal the UI after a black transition");
}

{
    const test = makeHarness("modules/local_files/views/Root.qml", true);
    test.reset("RESET");
    assert.equal(test.state.stops, 1);
    assert.equal(test.root.resetPending, true);
    test.state.active = false;
    test.root.finishReset();
    assert.equal(test.moduleLoader.source, tv);
}

{
    const test = makeHarness(menu, true);
    test.reset("RESET");
    test.reset("RESET");
    test.state.active = false;
    test.root.finishReset();
    assert.equal(test.moduleLoader.source, menu);
    assert.equal(test.state.clears, 1);
}

{
    const test = makeHarness(menu, true);
    test.reset("RESET");
    test.root.finishReset();
    assert.equal(test.state.stops, 2);
    assert.equal(test.root.resetPending, true);
    test.state.active = false;
    test.root.finishReset();
    assert.equal(test.moduleLoader.source, tv);
}

const hardwareSource = fs.readFileSync(path.join(__dirname, "..", "src", "hardware", "VcrHardwareController.cpp"), "utf8");
const mainSource = fs.readFileSync(path.join(__dirname, "..", "src", "main.cpp"), "utf8");

assert.equal(hardwareSource.includes('drawText(1, 0, "TV - ORF 1")'), false,
    "TV mode must not draw TV - ORF 1");
assert.match(hardwareSource,
    /if \(!m_tvMode && \(m_tapeLoaded \|\| m_loadSwitchActive \|\| m_loadEndstopActive \|\| m_playbackState != "STOP"\)\)/,
    "cassette icon must be suppressed in TV mode");
assert.match(hardwareSource,
    /name\.compare\(QStringLiteral\("TV - ORF 1"\), Qt::CaseInsensitive\)/,
    "temporary TV tape name must be recognized");
assert.match(hardwareSource,
    /if \(m_tvMode\)\s*status = "TV - ORF 1";/,
    "TV mode must show TV - ORF 1 in the center status row");
assert.match(hardwareSource,
    /if \(showClock && m_trackingUntilMs <= now && m_cassetteStatusUntilMs <= now\)/,
    "weekday must remain visible in TV mode");
assert.ok(mainSource.indexOf('vcrHardware.setPlaybackState("PLAY", 0, 0') <
          mainSource.indexOf('vcrHardware.setTapeLoaded(name)'),
    "TV playback must enter PLAY before the tape-loaded signal renders");

const configSource = fs.readFileSync(path.join(__dirname, "..", "config", "vcr-hardware.json"), "utf8");
const hardwareConfig = JSON.parse(configSource);
assert.equal(hardwareConfig.buttons.pins.time_toggle, undefined,
    "GPIO 20 must not be configured as time_toggle");
assert.equal(Object.values(hardwareConfig.buttons.pins).includes(20), false,
    "GPIO 20 must not be used by any hardware button");
assert.match(hardwareSource,
    /pin == 18 \|\| pin == 19 \|\| pin == 20 \|\| pin == 21/,
    "I2S GPIO pins must be protected from button claiming");

const playerSource = fs.readFileSync(path.join(__dirname, "..", "src", "player", "MpvController.cpp"), "utf8");
const normalizedPlayerSource = playerSource.replace(/\r\n/g, "\n");
assert.ok(normalizedPlayerSource.includes('if (m_tvMode) {\n            args << "--vo=drm" << "--hwdec=no";'),
    "headless TV playback must use software decode");
assert.ok(normalizedPlayerSource.includes('else\n            args << "--hwdec=no";'),
    "desktop TV playback must use software decode");

assert.match(mainSource,
    /if \(mpvController\.isTvMode\(\)\)[\s\S]*?reason == "eof"/,
    "TV EOF must be handled as a continuing TV playback");
const qmlSource = fs.readFileSync(path.join(__dirname, "..", "Main.qml"), "utf8");
assert.match(qmlSource,
    /if \(!mpvController\.isTvMode\(\) && \(reason === "stopped" \|\| reason === "failed"\)/,
    "QML must not leave the TV root on normal TV EOF");

assert.match(playerSource,
    /if \(m_tvMode && reason == QLatin1String\("eof"\)\)[\s\S]*?emit playbackEnded\(pos, dur, reason\)/,
    "TV EOF must keep the DRM/VT handoff instead of restoring the UI");

assert.match(qmlSource,
    /property bool tvTransitionBlack: false/,
    "TV transition overlay state must exist");
assert.match(normalizedPlayerSource,
    /emit tvTransitionStarted\(\)/,
    "TV EOF must emit a dedicated transition signal before playbackEnded");
assert.doesNotMatch(normalizedPlayerSource,
    /tvPlaybackStarted/,
    "TV overlay must not be released by a playback-start timing signal");
assert.match(qmlSource,
    /visible: tvTransitionBlack/,
    "TV transition overlay must cover the UI");
assert.doesNotMatch(qmlSource,
    /tvTransitionReleaseTimer|onTvPlaybackStarted/,
    "TV transition overlay must not have a timed automatic release");
assert.doesNotMatch(qmlFunction("onPositionChanged"),
    /tvTransitionBlack = false/,
    "position updates must not expose the UI before a TV frame is ready");
assert.match(qmlFunction("finishReset"),
    /tvTransitionBlack = false/,
    "resetting back to the UI must clear the transition overlay");
assert.match(qmlSource,
    /function onGoBack\(\)[\s\S]*?if \(!String\(prev\.source\)\.endsWith\("modules\/tv\/views\/Root\.qml"\)\)[\s\S]*?root\.tvTransitionBlack = false/,
    "navigating back from TV mode must reveal the UI");
assert.match(tvRootSource,
    /function onPlaybackEnded\(finalPositionMs, finalDurationMs, reason\)[\s\S]*?if \(reason === "eof"\)\s*\{\s*transitionTimer\.start\(\)/,
    "TV EOF must defer the next mpv process until after the transition frame");
assert.match(tvRootSource,
    /id: transitionTimer[\s\S]*?interval: 100[\s\S]*?onTriggered: tvRoot\.playNext\(\)/,
    "the next TV clip must start after a black frame has had time to render");

const settingsSource = fs.readFileSync(path.join(__dirname, "..", "views", "Settings.qml"), "utf8");
assert.match(settingsSource,
    /key: "esp32_remote"[\s\S]*?label: "ESP32 Remote"/,
    "Settings must expose an ESP32 Remote submenu");
assert.match(settingsSource,
    /Esp32RemoteSettings\.qml/,
    "ESP32 Remote Settings must be routed from Settings");

const remoteSource = fs.readFileSync(path.join(__dirname, "..", "views", "Esp32RemoteSettings.qml"), "utf8");
assert.match(remoteSource,
    /Pairing, buttons, and encoder/,
    "ESP32 Remote page must cover pairing and configuration");
assert.match(remoteSource,
    /slow_seek_seconds[\s\S]*?fast_seek_seconds[\s\S]*?fast_trigger_steps[\s\S]*?direction_inverted/,
    "ESP32 Remote page must expose encoder seek configuration");

const remoteHeaderSource = fs.readFileSync(path.join(__dirname, "..", "src", "hardware", "VcrHardwareController.h"), "utf8");
assert.match(remoteHeaderSource, /getRemoteDevices/, "hardware controller must expose remote device discovery");
assert.match(remoteHeaderSource, /pairRemoteDevice/, "hardware controller must expose remote pairing");
assert.match(remoteHeaderSource, /forgetRemoteDevice/, "hardware controller must expose remote forgetting");
assert.match(remoteHeaderSource, /setRemoteButtonMapping/, "hardware controller must expose remote button mapping");

const remoteConfig = JSON.parse(fs.readFileSync(path.join(__dirname, "..", "config", "vcr-hardware.json"), "utf8"));
assert.equal(remoteConfig.remote.name, "VCR_REMOTE");
assert.equal(remoteConfig.remote.buttons.PLAY, "PLAY_PAUSE");
assert.equal(remoteConfig.remote.encoder.slow_seek_seconds, 1);
assert.equal(remoteConfig.remote.encoder.fast_seek_seconds, 10);

console.log("RESET TV, OLED, I2S GPIO, TV software decode, Handoff, Remote settings, and TV EOF tests passed");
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
    for (const property of ["resetPending", "resetTargetTv", "appNavStack", "appCurrentParams"])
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
const normalizedHardwareSource = hardwareSource.replace(/\r\n/g, "\n");
const mainSource = fs.readFileSync(path.join(__dirname, "..", "src", "main.cpp"), "utf8");

assert.equal(hardwareSource.includes('drawText(1, 0, "TV - ORF 1")'), false,
    "TV mode must not draw TV - ORF 1");
assert.match(hardwareSource,
    /if \(!m_tvMode && \(m_tapeLoaded \|\| m_loadEndstopActive\)\)\s*drawCassette/,
    "cassette icon must be shown for endstop or local tape only");
assert.doesNotMatch(hardwareSource,
    /m_servoSequence == ServoSequence::Load\)[\s\S]*?status = "LOAD"/,
    "OLED must not display LOAD as the active center status");
assert.match(hardwareSource,
    /name\.compare\(QStringLiteral\("TV - ORF 1"\), Qt::CaseInsensitive\)/,
    "temporary TV tape name must be recognized");
assert.match(hardwareSource,
    /if \(m_tvMode\)\s*status = "TV - ORF 1";/,
    "TV mode must show TV - ORF 1 in the center status row");
assert.match(hardwareSource,
    /if \(showClock && m_trackingUntilMs <= now\)/,
    "weekday must remain visible in TV mode");
assert.ok(mainSource.indexOf('vcrHardware.setPlaybackState("PLAY", 0, 0') <
          mainSource.indexOf('vcrHardware.setTapeLoaded(name)'),
    "TV playback must enter PLAY before the tape-loaded signal renders");

const configSource = fs.readFileSync(path.join(__dirname, "..", "config", "vcr-hardware.json"), "utf8");
const hardwareConfig = JSON.parse(configSource);
assert.equal(hardwareConfig.buttons.pins.time_toggle, 20,
    "the clock/counter button is on GPIO 20");
assert.match(hardwareSource, /\{"time_toggle", "TIME_TOGGLE"\}/,
    "the clock/counter button must send TIME_TOGGLE");
assert.ok(![18, 19, 21].some(pin => Object.values(hardwareConfig.buttons.pins).includes(pin)),
    "I2S playback pins must not be used by any hardware button");
assert.match(hardwareSource,
    /pin == 18 \|\| pin == 19 \|\| pin == 21/,
    "I2S GPIO pins must be protected from button claiming");
assert.match(normalizedHardwareSource,
    /switchReader = [\s\S]*?if \(m_gpioRegisters[\s\S]*?readGpioRegister\(pin\)[\s\S]*?make_unique<ServoSafetyMonitor>\([\s\S]*?switchReader\(m_loadPin\), switchReader\(m_loadEndstopPin\)/,
    "the servo safety monitor must read the switches from the same source as the buttons");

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
    /if \(!mpvController\.isTvMode\(\) && reason === "stopped" && !restarting\)\s*Qt\.callLater\(root\.returnToMenu\)/,
    "QML must not leave the TV root on normal TV EOF");

assert.match(playerSource,
    /if \(m_tvMode && reason == QLatin1String\("eof"\)\)[\s\S]*?emit playbackEnded\(pos, dur, reason\)/,
    "TV EOF must keep the DRM/VT handoff instead of restoring the UI");

assert.doesNotMatch(qmlSource,
    /tvTransitionBlack|tvTransitionOverlay|tvTransitionStarted/,
    "TV mode must not use an app-level black transition overlay");
assert.doesNotMatch(normalizedPlayerSource,
    /emit tvTransitionStarted\(\)|tvPlaybackStarted/,
    "TV mode must not emit process-transition signals");
assert.match(tvRootSource,
    /function playPlaylist\(\)[\s\S]*?mpvController\.loadAndPlay\([\s\S]*?, true,[\s\S]*?, true,[\s\S]*extraUrls\)/,
    "TV mode must launch one looped and shuffled mpv playlist");
assert.doesNotMatch(tvRootSource,
    /transitionTimer|playNext\(\)/,
    "TV mode must not relaunch mpv or use a transition timer for clip EOF");

const settingsSource = fs.readFileSync(path.join(__dirname, "..", "views", "Settings.qml"), "utf8");
assert.match(settingsSource,
    /key: "esp32_remote"[\s\S]*?label: "ESP32 Remote"/,
    "Settings must expose an ESP32 Remote submenu");
assert.match(settingsSource,
    /Esp32RemoteSettings\.qml/,
    "ESP32 Remote Settings must be routed from Settings");

const remoteSource = fs.readFileSync(path.join(__dirname, "..", "views", "Esp32RemoteSettings.qml"), "utf8");
assert.match(remoteSource,
    /Scan for Devices[\s\S]*?RemoteScan\.qml/,
    "ESP32 Remote page must navigate to a dedicated scan page");
assert.match(remoteSource,
    /Pairing, buttons, and encoder/,
    "ESP32 Remote page must cover pairing and configuration");
assert.match(remoteSource,
    /slow_seek_seconds[\s\S]*?fast_seek_seconds[\s\S]*?fast_trigger_steps[\s\S]*?menu_sensitivity[\s\S]*?video_sensitivity[\s\S]*?direction_inverted/,
    "ESP32 Remote page must expose encoder seek configuration");
assert.match(remoteSource,
    /deviceName[\s\S]*?remoteSettings\.address/,
    "ESP32 Remote page must display the device name and MAC address");

const remoteScanSource = fs.readFileSync(path.join(__dirname, "..", "views", "RemoteScan.qml"), "utf8");
assert.match(remoteScanSource,
    /title: "Bluetooth Devices"/,
    "remote scan page must have a Bluetooth Devices title");
assert.match(remoteScanSource,
    /label: "Status"[\s\S]*?label: "Back"/,
    "remote scan page must show status and a Back entry");
assert.doesNotMatch(remoteScanSource,
    /Pair:|Map CHAPTER|Map SEEK|Map OK/,
    "remote scan page must not mix mappings or prompt text into the device list");
assert.match(remoteScanSource,
    /list\.push\(\{ id: "back", label: "Back", backAction: true \}\)/,
    "Back must be appended after discovered devices");

const remoteHeaderSource = fs.readFileSync(path.join(__dirname, "..", "src", "hardware", "VcrHardwareController.h"), "utf8");
assert.match(remoteHeaderSource, /getRemoteDevices/, "hardware controller must expose remote device discovery");
assert.match(remoteHeaderSource, /pairRemoteDevice/, "hardware controller must expose remote pairing");
assert.match(remoteHeaderSource, /forgetRemoteDevice/, "hardware controller must expose remote forgetting");
assert.match(remoteHeaderSource, /setRemoteButtonMapping/, "hardware controller must expose remote button mapping");
assert.match(remoteHeaderSource, /m_remoteConnecting/, "hardware controller must track RFCOMM connection progress");

const remoteConfig = JSON.parse(fs.readFileSync(path.join(__dirname, "..", "config", "vcr-hardware.json"), "utf8"));
assert.equal(remoteConfig.remote.name, "VCR_REMOTE");
assert.equal(remoteConfig.remote.buttons.PLAY, "PLAY_PAUSE");
assert.equal(remoteConfig.remote.encoder.slow_seek_seconds, 1);
assert.equal(remoteConfig.remote.encoder.fast_seek_seconds, 10);
assert.equal(remoteConfig.remote.encoder.inverted, false, "the firmware already sends the correct encoder direction");

assert.match(normalizedHardwareSource,
    /m_remoteDiscoveryRunning/,
    "Bluetooth discovery must reject a second concurrent scan");
assert.match(normalizedHardwareSource,
    /QProcess::readyRead[\s\S]*?\[0-9A-Fa-f\]\{2\}\(:\[0-9A-Fa-f\]\{2\}\)\{5\}[\s\S]*?m_discoveredRemoteDevices/,
    "Bluetooth discovery must parse live Device lines");
assert.match(normalizedHardwareSource,
    /addressIndex[\s\S]*?addressIndex \+ 1[\s\S]*?devices\.append/,
    "Bluetooth devices must find a MAC anywhere in output and be appended");
assert.match(remoteScanSource,
    /list\.push\(\{ id: "back", label: "Back", backAction: true \}\)/,
    "Bluetooth discovery must parse live Device lines");
assert.match(normalizedHardwareSource,
    /m_remoteDiscoveryRunning[\s\S]*?return;\s*QProcess process/,
    "Bluetooth polling must not overwrite scan status while discovery is active");
assert.match(normalizedHardwareSource,
    /getsockopt[\s\S]*?m_remoteConnecting = false[\s\S]*?Connected/,
    "Bluetooth UI must report Connected only after RFCOMM handshake succeeds");
assert.match(normalizedHardwareSource,
    /if \(m_remoteConnecting\) \{[\s\S]*?::poll\(&state, 1, 0\) <= 0\)\s*return;[\s\S]*?getsockopt/,
    "Bluetooth must not treat a pending RFCOMM handshake as connected");
assert.match(normalizedHardwareSource,
    /connection lost:[^\n]*\n\s*closeRemote\(\)/,
    "Bluetooth receive errors must close the socket so the remote reconnects");
assert.doesNotMatch(normalizedHardwareSource,
    /"bluetoothctl", \{"connect"/,
    "Bluetooth pairing must connect through RFCOMM, not a BlueZ profile");
assert.match(normalizedHardwareSource,
    /Agent registered[\s\S]*?"bluetoothctl", \{"pair", address\}[\s\S]*?"--agent", "NoInputNoOutput"/,
    "Bluetooth pairing must hold an agent so BlueZ stores the link key");
assert.match(normalizedHardwareSource,
    /if \(m_remoteHold\)\s*m_heldRemoteCommands\.insert\(command, event\);\s*emit actionRequested\(event\);\s*if \(!m_remoteHold\)\s*emit actionReleased\(event\);/,
    "Remote commands without a reported release must be released at once so buttons do not auto-repeat");
assert.match(normalizedHardwareSource,
    /QSocketNotifier::activated,\s*this, &VcrHardwareController::readRemoteSocket/,
    "Remote input must be delivered on arrival, not by the one-second poll");
assert.match(fs.readFileSync(path.join(__dirname, "..", "src", "main.cpp"), "utf8"),
    /encoderTurned[\s\S]*?playbackActive\(\)[\s\S]*?seekStep\(direction \* seconds\)[\s\S]*?inputManager\.scroll\(/,
    "Encoder must seek during playback and scroll lists otherwise");
assert.match(normalizedHardwareSource,
    /void VcrHardwareController::closeRemote\(\) \{[\s\S]*?releaseAllRemoteCommands\(\);[\s\S]*?\n\}/,
    "A lost connection must release held remote buttons");
assert.match(fs.readFileSync(path.join(__dirname, "..", "src", "main.cpp"), "utf8"),
    /actionReleased,\s*&mpvController[\s\S]*?"FF"[\s\S]*?"RW"[\s\S]*?releaseShuttleButton\(\)/,
    "Letting go of a held FF or RW button must resume playback");
assert.match(fs.readFileSync(path.join(__dirname, "..", "src", "main.cpp"), "utf8"),
    /playbackActive\(\)\)\s*mpvController\.sendKey\("PLAYPAUSE"\);\s*else if \(!mpvController\.replayStoppedTape\(\)\)[\s\S]*?triggerAction\("SELECT"\)/,
    "Play must toggle pause, replay a stopped tape, or start the highlighted item");
assert.match(normalizedHardwareSource,
    /rfkill.*unblock.*bluetooth/,
    "Bluetooth discovery must unblock the Pi adapter");
assert.match(normalizedHardwareSource,
    /bluetoothctl.*power.*on/,
    "Bluetooth discovery must power on the Pi adapter");
assert.match(normalizedHardwareSource,
    /"bluetoothctl", \{"--timeout", "12", "scan", "on"\}/,
    "Bluetooth discovery must enable and start scanning interactively");
assert.match(normalizedHardwareSource,
    /setInterval\(15000\)/,
    "Bluetooth discovery must stop and exit after the timeout");
assert.match(normalizedHardwareSource, /pairedAddresses\.insert\(address\)/,
    "Remote discovery must track paired addresses");
assert.match(normalizedHardwareSource, /listedAddresses\.insert\(address\)/,
    "Remote discovery must track live scan addresses");
assert.match(normalizedHardwareSource, /pairedAddresses\.cbegin/,
    "Remote discovery must merge paired devices outside live scan output");
assert.match(normalizedHardwareSource,
    /m_manualClockStartSeconds = 0/,
    "OLED clock must reset to 00:00 at boot");
assert.match(normalizedHardwareSource,
    /m_clockMode == "ntp"[\s\S]*?setManualClock/,
    "clock rendering and manual time API must support manual and NTP modes");
assert.match(normalizedHardwareSource,
    /\{"ntp_status", getNtpStatus\(\)\},\s*\{"sound_enabled", m_soundsEnabled\}/,
    "display settings initializer must separate ntp_status and sound_enabled entries");
assert.match(normalizedHardwareSource,
    /timedatectl.*set-ntp/,
    "NTP mode must enable or disable system time synchronization");

const clockSettingsSource = fs.readFileSync(path.join(__dirname, "..", "views", "ClockSettings.qml"), "utf8");
assert.match(clockSettingsSource,
    /Clock Source[\s\S]*?Manual Hour[\s\S]*?Manual Minute/,
    "Clock settings must expose clock source and manual time entry");
assert.doesNotMatch(fs.readFileSync(path.join(__dirname, "..", "views", "VcrHardwareSettings.qml"), "utf8"),
    /Clock Source|Manual Clock|NTP Status/,
    "VCR Hardware settings must not expose clock controls");

assert.match(remoteSource,
    /interval: 1000[\s\S]*?running: remoteSettings && remoteSettings\.status === "Scanning"/,
    "Remote settings must refresh the device list while scanning");

console.log("RESET TV, OLED, I2S GPIO, TV software decode, Handoff, Remote settings, and TV EOF tests passed");
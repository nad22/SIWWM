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

console.log("RESET TV navigation tests passed");
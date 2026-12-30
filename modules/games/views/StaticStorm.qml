import QtQuick
import "StaticStormEngine.js" as Engine

GameBase {
    id: stormRoot

    property var game: null
    // Mirrors of the engine state, updated once per frame for the bindings below.
    property int score: 0
    property int signalLevel: 100
    property int wave: 1
    property int best: 0
    property bool announcing: false

    readonly property real unit: field.height

    heading: mode === "over" ? "NO SIGNAL" : "STATIC STORM"
    detail: mode === "over" ? "SCORE " + score + (score > 0 && score >= best ? " - NEW BEST" : " - BEST " + best) : ""
    actionHint: mode === "over" ? "NEW GAME" : "START"

    // One character per pixel
    readonly property var sprites: ({
        snow: ["..#..#..",
               ".#.##.#.",
               "#.#..#.#",
               ".##.###.",
               ".###.##.",
               "#.#..#.#",
               ".#.##.#.",
               "..#..#.."],
        ghost: ["###.....",
                ".###.##.",
                "..###.##",
                "...###.#",
                "...###.#",
                "..###.##",
                ".###.##.",
                "###....."],
        dropout: ["##########",
                  "#........#",
                  "#.######.#",
                  "...####...",
                  "####..####",
                  "####..####",
                  "...####...",
                  "#.######.#",
                  "#........#",
                  "##########"]
    })

    function spriteUrl(kind, color) {
        var rows = sprites[kind], pixels = ""
        for (var y = 0; y < rows.length; y++)
            for (var x = 0; x < rows[y].length; x++)
                if (rows[y][x] === "#")
                    pixels += "M" + x + " " + y + "h1v1h-1z"
        var size = rows.length
        return "data:image/svg+xml," + encodeURIComponent(
            '<svg xmlns="http://www.w3.org/2000/svg" width="' + size + '" height="' + size
            + '" viewBox="0 0 ' + size + ' ' + size + '" shape-rendering="crispEdges"><path fill="'
            + color + '" d="' + pixels + '"/></svg>')
    }
    readonly property var spriteUrls: ({
        snow: spriteUrl("snow", root.primaryColor),
        ghost: spriteUrl("ghost", root.secondaryColor),
        dropout: spriteUrl("dropout", root.accentColor)
    })

    function place(item, thing, width, height) {
        item.visible = !!thing
        if (!thing) return
        item.x = (thing.x - width / 2) * unit
        item.y = (thing.y - height / 2) * unit
    }

    function sync() {
        if (game.mode === "over" && mode !== "over" && game.score > best) {
            best = game.score
            saveBest("static_storm", best)
        }
        mode = game.mode
        playEvents(game)
        score = game.score
        signalLevel = game.signal
        wave = game.wave
        announcing = game.mode === "play" && game.breakTime > 0
        cart.x = (game.paddle.pos - Engine.CART_HALF) * unit
        // Blink while a hit cannot repeat.
        cart.visible = game.safe <= 0 || Math.floor(game.safe * 10) % 2 === 0
        var i, item
        for (i = 0; i < shotItems.count; i++)
            place(shotItems.itemAt(i), game.shots[i], Engine.SHOT_W, Engine.SHOT_H)
        for (i = 0; i < sparkItems.count; i++)
            place(sparkItems.itemAt(i), game.sparks[i], Engine.SPARK, Engine.SPARK)
        for (i = 0; i < foeItems.count; i++) {
            var foe = game.foes[i], size = foe ? Engine.KINDS[foe.kind].size : 0
            item = foeItems.itemAt(i)
            if (foe) {
                item.kind = foe.kind
                item.opacity = foe.flash > 0 ? 0.4 : 1
            }
            place(item, foe, size, size)
        }
    }

    Component.onCompleted: {
        best = loadBest("static_storm")
        game = Engine.create(field.width / field.height, sensitivity)
        sync()
    }
    onSteer: function(steps, fine) { Engine.movePlayer(game, steps, fine) }
    onAction: { Engine.action(game); sync() }
    onActionReleased: Engine.release(game)
    onPauseToggled: { Engine.togglePause(game); sync() }
    onFrame: function(dt) { Engine.advance(game, dt); sync() }

    // Interference flies in from outside the field; hide it there.
    Item {
        anchors.fill: parent
        clip: true

        Repeater {
            id: foeItems
            model: Engine.MAX_FOES
            Image {
                property string kind: "snow"
                visible: false
                width: Engine.KINDS[kind].size * field.height
                height: width
                sourceSize.width: Math.ceil(width)
                sourceSize.height: Math.ceil(width)
                source: stormRoot.spriteUrls[kind]
            }
        }
        Repeater {
            id: shotItems
            model: Engine.MAX_SHOTS
            Rectangle {
                visible: false
                width: Engine.SHOT_W * field.height
                height: Engine.SHOT_H * field.height
                color: root.accentColor
            }
        }
        Repeater {
            id: sparkItems
            model: Engine.MAX_SPARKS
            Rectangle {
                visible: false
                width: Engine.SPARK * field.height
                height: width
                rotation: 45
                color: root.primaryColor
            }
        }
    }

    // Head cleaner: a felt tip on a sled
    Item {
        id: cart
        y: (Engine.CART_Y - Engine.CART_H / 2) * field.height
        width: 2 * Engine.CART_HALF * field.height
        height: Engine.CART_H * field.height
        Rectangle {
            anchors.horizontalCenter: parent.horizontalCenter
            width: parent.width * 0.22
            height: parent.height * 0.6
            color: root.primaryColor
        }
        Rectangle {
            anchors.bottom: parent.bottom
            width: parent.width
            height: parent.height * 0.5
            color: root.accentColor
        }
    }
    Rectangle {
        width: parent.width; height: field.line
        anchors.top: parent.bottom
        color: root.tertiaryColor
    }

    Text {
        x: field.width * 0.02
        y: field.height * 0.01
        text: "SCORE " + stormRoot.score
        color: root.secondaryColor
        font.family: root.globalFont
        font.pixelSize: root.sh * 0.0416667
    }
    Text {
        anchors.right: signalBar.left
        anchors.rightMargin: field.width * 0.015
        y: field.height * 0.01
        text: "SIGNAL"
        color: root.secondaryColor
        font.family: root.globalFont
        font.pixelSize: root.sh * 0.0416667
    }
    Rectangle {
        id: signalBar
        anchors.right: parent.right
        anchors.rightMargin: field.width * 0.02
        y: field.height * 0.018
        width: field.width * 0.2
        height: field.height * 0.035
        color: root.tertiaryColor
        Rectangle {
            width: parent.width * stormRoot.signalLevel / 100
            height: parent.height
            color: stormRoot.signalLevel > 30 ? root.primaryColor : root.accentColor
        }
    }
    Text {
        visible: stormRoot.announcing
        anchors.centerIn: parent
        text: "WAVE " + stormRoot.wave
        color: root.primaryColor
        font.family: root.globalFont
        font.pixelSize: root.sh * 0.08
    }
}

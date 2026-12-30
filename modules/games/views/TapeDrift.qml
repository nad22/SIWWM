import QtQuick
import "TapeDriftEngine.js" as Engine

GameBase {
    id: driftRoot

    property var game: null
    // Mirrors of the engine state, updated once per frame for the bindings below.
    property int score: 0
    property int lives: 0
    property int wave: 1
    property int best: 0
    property bool announcing: false

    readonly property real unit: field.height

    upThrusts: true
    heading: mode === "over" ? "GAME OVER" : "TAPE DRIFT"
    detail: mode === "over" ? "SCORE " + score + (score > 0 && score >= best ? " - NEW BEST" : " - BEST " + best)
        : mode === "ready" ? "TURN TO AIM - HOLD UP FOR THRUST" : ""
    actionHint: mode === "over" ? "NEW GAME" : "START"

    function svg(width, height, content) {
        return "data:image/svg+xml," + encodeURIComponent(
            '<svg xmlns="http://www.w3.org/2000/svg" width="' + width + '" height="' + height
            + '" viewBox="0 0 ' + width + ' ' + height + '">' + content + '</svg>')
    }
    // Drawn in a square of 100, whose half is the collision radius.
    readonly property var spriteUrls: ({
        cassette: svg(100, 100, '<path fill="' + root.primaryColor + '" fill-rule="evenodd" d="'
            + 'M2 18H98V82H78L72 72H28L22 82H2Z'
            + 'M10 26V38H90V26ZM22 46H40V64H22ZM60 46H78V64H60Z"/>'),
        reel: svg(100, 100, '<path fill="' + root.secondaryColor + '" fill-rule="evenodd" d="'
            + 'M30 2H70L98 30V70L70 98H30L2 70V30Z'
            + 'M42 14V34H58V14ZM42 66V86H58V66ZM14 42V58H34V42ZM66 42V58H86V42Z"/>'),
        screw: svg(100, 100, '<path fill="' + root.accentColor + '" fill-rule="evenodd" d="'
            + 'M25 5H75L98 50L75 95H25L2 50ZM20 42V58H80V42Z"/>'),
        magnet: svg(100, 100, '<path fill="' + root.accentColor + '" d="M5 95V50A45 45 0 0 1 95 50V95H65V50A15 15 0 0 0 35 50V95Z"/>'
            + '<path fill="' + root.primaryColor + '" d="M5 75H35V95H5ZM65 75H95V95H65Z"/>'),
        ship: svg(100, 100, '<path fill="' + root.accentColor + '" d="M50 0L90 95L50 75L10 95Z"/>'),
        flame: svg(100, 100, '<path fill="' + root.primaryColor + '" d="M30 0H70L50 90Z"/>')
    })

    function place(item, thing, size) {
        item.visible = !!thing
        if (!thing) return
        item.x = (thing.x - size / 2) * unit
        item.y = (thing.y - size / 2) * unit
    }

    function sync() {
        if (game.mode === "over" && mode !== "over" && game.score > best) {
            best = game.score
            saveBest("tape_drift", best)
        }
        mode = game.mode
        score = game.score
        lives = game.lives
        wave = game.wave
        announcing = game.mode === "play" && game.breakTime > 0
        playEvents(game)

        ship.x = game.x * unit - ship.width / 2
        ship.y = game.y * unit - ship.height / 2
        ship.rotation = game.turn.pos * 180 / Math.PI
        // Blink while a crash cannot repeat.
        ship.visible = mode !== "over" && (mode === "ready" || game.safe <= 0 || Math.floor(game.safe * 8) % 2 === 0)
        flame.visible = game.thrusting && Math.floor(Date.now() / 50) % 2 === 0
        var i
        for (i = 0; i < shotItems.count; i++)
            place(shotItems.itemAt(i), game.shots[i], 2 * Engine.SHOT)
        for (i = 0; i < debrisItems.count; i++) {
            var item = debrisItems.itemAt(i), thing = game.debris[i]
            if (thing) {
                item.kind = thing.kind
                item.angle = thing.angle * 180 / Math.PI
            }
            place(item, thing, thing ? 2 * Engine.DEBRIS[thing.kind].radius : 0)
        }
        place(magnet, game.magnet, 2 * Engine.MAGNET)
        if (game.magnet) magnet.opacity = game.magnet.flash > 0 ? 0.4 : 1
    }

    Component.onCompleted: {
        best = loadBest("tape_drift")
        game = Engine.create(field.width / field.height, sensitivity)
        sync()
    }
    onSteer: function(steps, fine) { Engine.movePlayer(game, steps, fine) }
    onUpHeldChanged: if (game) Engine.setThrust(game, upHeld)
    onAction: { Engine.action(game); sync() }
    onActionReleased: Engine.release(game)
    onPauseToggled: { Engine.togglePause(game); sync() }
    onFrame: function(dt) { Engine.advance(game, dt); sync() }

    Item {
        anchors.fill: parent
        clip: true

        Repeater {
            id: debrisItems
            model: Engine.MAX_DEBRIS
            Item {
                id: debrisItem
                property string kind: "cassette"
                property real angle: 0
                visible: false
                width: 2 * Engine.DEBRIS[kind].radius * field.height
                height: width

                // At an edge, a copy shows the part that already reappears on the other side.
                readonly property real wrapX: x < 0 ? field.width : x + width > field.width ? -field.width : 0
                readonly property real wrapY: y < 0 ? field.height : y + height > field.height ? -field.height : 0
                Repeater {
                    model: 4
                    Image {
                        readonly property bool alongX: index % 2 === 1
                        readonly property bool alongY: index >= 2
                        visible: (!alongX || debrisItem.wrapX !== 0) && (!alongY || debrisItem.wrapY !== 0)
                        x: alongX ? debrisItem.wrapX : 0
                        y: alongY ? debrisItem.wrapY : 0
                        width: debrisItem.width
                        height: width
                        rotation: debrisItem.angle
                        sourceSize.width: Math.ceil(width)
                        sourceSize.height: Math.ceil(width)
                        source: driftRoot.spriteUrls[debrisItem.kind]
                    }
                }
            }
        }
        Image {
            id: magnet
            visible: false
            width: 2 * Engine.MAGNET * field.height
            height: width
            sourceSize.width: Math.ceil(width)
            sourceSize.height: Math.ceil(width)
            source: driftRoot.spriteUrls.magnet
        }
        Repeater {
            id: shotItems
            model: Engine.MAX_SHOTS
            Rectangle {
                visible: false
                width: 2 * Engine.SHOT * field.height
                height: width
                color: root.primaryColor
            }
        }
        Image {
            id: ship
            width: 2.4 * Engine.SHIP * field.height
            height: width
            sourceSize.width: Math.ceil(width)
            sourceSize.height: Math.ceil(width)
            source: driftRoot.spriteUrls.ship
            Image {
                id: flame
                visible: false
                anchors.horizontalCenter: parent.horizontalCenter
                y: parent.height * 0.85
                width: parent.width * 0.6
                height: width
                sourceSize.width: Math.ceil(width)
                sourceSize.height: Math.ceil(width)
                source: driftRoot.spriteUrls.flame
            }
        }
    }

    Text {
        x: field.width * 0.02
        y: field.height * 0.01
        text: "SCORE " + driftRoot.score
        color: root.secondaryColor
        font.family: root.globalFont
        font.pixelSize: root.sh * 0.0416667
    }
    LifeRow { count: driftRoot.lives }
    Text {
        visible: driftRoot.announcing
        anchors.centerIn: parent
        text: "WAVE " + (driftRoot.wave + 1)
        color: root.primaryColor
        font.family: root.globalFont
        font.pixelSize: root.sh * 0.08
    }
}

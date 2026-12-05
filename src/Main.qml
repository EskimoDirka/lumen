import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Layouts

ApplicationWindow {
    id: win
    width: 480
    height: 760
    minimumWidth: 420
    minimumHeight: 560
    visible: true
    title: "lumen"
    color: "#0e0e10"

    Material.theme: Material.Dark
    Material.accent: theme.accent
    Material.roundedScale: theme.radius

    property bool helpVisible: false
    readonly property bool online: monitor.state === "online"
    readonly property var v: monitor.values

    // Values as msigd spells them ("premium_color") turned into something to
    // read; the monitor's own names, kept as they are in every language.
    function pretty(raw) {
        if (raw === undefined || raw === "")
            return "–"
        var s = String(raw).replace(/_/g, " ")
        return s.charAt(0).toUpperCase() + s.slice(1)
    }

    function step(key, delta) {
        if (!monitor.pictureAvailable || v[key] === undefined)
            return
        monitor.set(key, String(Math.max(0, Math.min(100, Number(v[key]) + delta))))
    }

    readonly property var pixelShifts: ["slow", "normal", "fast"]

    Shortcut { sequence: "?"; context: Qt.ApplicationShortcut; onActivated: win.helpVisible = !win.helpVisible }
    Shortcut { sequence: "Esc"; context: Qt.ApplicationShortcut; enabled: win.helpVisible; onActivated: win.helpVisible = false }
    Shortcut { sequence: "Q"; context: Qt.ApplicationShortcut; onActivated: win.close() }
    Shortcut { sequence: "R"; context: Qt.ApplicationShortcut; onActivated: monitor.refresh() }
    Shortcut { sequences: ["Up", "+", "="]; context: Qt.ApplicationShortcut; onActivated: win.step("brightness", 5) }
    Shortcut { sequences: ["Down", "-"]; context: Qt.ApplicationShortcut; onActivated: win.step("brightness", -5) }
    Shortcut {
        sequence: "P"; context: Qt.ApplicationShortcut; enabled: win.online
        onActivated: monitor.set("pixel_shift", win.pixelShifts[(win.pixelShifts.indexOf(win.v.pixel_shift) + 1) % 3])
    }
    Shortcut { sequences: [StandardKey.Undo]; context: Qt.ApplicationShortcut; onActivated: monitor.undo() }
    Shortcut { sequences: [StandardKey.Redo]; context: Qt.ApplicationShortcut; onActivated: monitor.redo() }

    Dialog {
        id: inputDialog
        property string target
        property string label
        anchors.centerIn: parent
        width: 360
        modal: true
        title: qsTr("Switch to %1?").arg(label)
        standardButtons: Dialog.Ok | Dialog.Cancel
        Label {
            width: inputDialog.availableWidth
            wrapMode: Text.WordWrap
            text: qsTr("KVM is on Auto, so the monitor's USB goes to the device on %1 and lumen can't switch back from here. Use the monitor's joystick to come back, or set KVM to Upstream first.").arg(inputDialog.label)
        }
        onAccepted: monitor.set("input", target)
    }

    Connections {
        target: monitor
        function onFailed(message) { toast.show(message) }
    }

    // Keyed off the language so a switch re-renders numbers and labels.
    Item {
        id: root
        anchors.fill: parent
        LayoutMirroring.enabled: Qt.application.layoutDirection === Qt.RightToLeft
        LayoutMirroring.childrenInherit: true

        ScrollView {
            id: scroll
            anchors.fill: parent
            contentWidth: availableWidth
            ScrollBar.horizontal.policy: ScrollBar.AlwaysOff

            ColumnLayout {
                width: scroll.availableWidth
                spacing: 14

                Item { Layout.preferredHeight: 6 }

                RowLayout {
                    Layout.fillWidth: true
                    Layout.leftMargin: 20
                    Layout.rightMargin: 20
                    ColumnLayout {
                        spacing: 2
                        Layout.fillWidth: true
                        Label { text: "MPG 491CQP"; font.pixelSize: 20; font.weight: Font.DemiBold }
                        Label {
                            color: "#9a9aa2"
                            font.pixelSize: 12
                            text: win.online
                                ? (monitor.busy ? qsTr("Talking to the monitor…") : qsTr("Connected over USB"))
                                : monitor.state === "loading" ? qsTr("Looking for the monitor…") : qsTr("Not connected")
                        }
                    }
                    Item { Layout.fillWidth: true }
                    ToolButton {
                        text: "↻"
                        font.pixelSize: 18
                        focusPolicy: Qt.NoFocus
                        onClicked: monitor.refresh()
                        ToolTip.visible: hovered
                        ToolTip.text: qsTr("Read the monitor again (R)")
                    }
                }

                // Why lumen can't reach the monitor, and what to do about it.
                Panel {
                    visible: !win.online && monitor.state !== "loading"
                    Layout.fillWidth: true
                    Layout.leftMargin: 16
                    Layout.rightMargin: 16
                    Label {
                        width: parent.width
                        wrapMode: Text.WordWrap
                        text: monitor.state === "missing"
                            ? qsTr("msigd isn't installed. lumen needs the msigd fork with MPG 491CQP support (the msigd-mpg491c-git package).")
                            : monitor.state === "unplugged"
                            ? qsTr("The monitor's USB control channel isn't connected. Plug the monitor's USB upstream cable into this PC.")
                            : monitor.state === "permission"
                            ? qsTr("The monitor is connected, but msigd can't open it. Install the msigd package's udev rule, then unplug and replug the monitor's USB cable.")
                            : qsTr("msigd couldn't read the monitor. Press R to try again.")
                    }
                }

                Label {
                    visible: win.online
                    text: qsTr("OLED Care")
                    font.pixelSize: 13
                    font.weight: Font.DemiBold
                    color: theme.accent
                    Layout.leftMargin: 20
                }
                Panel {
                    visible: win.online
                    Layout.fillWidth: true
                    Layout.leftMargin: 16
                    Layout.rightMargin: 16

                    ColumnLayout {
                        width: parent.width
                        spacing: 16

                        ColumnLayout {
                            Layout.fillWidth: true
                            spacing: 6
                            Label { text: qsTr("Pixel Shift"); font.pixelSize: 14 }
                            Label {
                                text: qsTr("Moves the picture by a pixel now and then so static parts don't wear one spot.")
                                color: "#9a9aa2"; font.pixelSize: 12; wrapMode: Text.WordWrap; Layout.fillWidth: true
                            }
                            SegmentedChoice {
                                Layout.fillWidth: true
                                options: [qsTr("Slow"), qsTr("Normal"), qsTr("Fast")]
                                current: win.pixelShifts.indexOf(win.v.pixel_shift)
                                onChosen: (index) => monitor.set("pixel_shift", win.pixelShifts[index])
                            }
                        }

                        SettingRow {
                            Layout.fillWidth: true
                            title: qsTr("Static Screen Detection")
                            detail: qsTr("Dims the screen when nothing on it changes for a while.")
                            checked: win.v.static_screen_detection === "on"
                            onToggled: (on) => monitor.set("static_screen_detection", on ? "on" : "off")
                        }
                        SettingRow {
                            Layout.fillWidth: true
                            title: qsTr("Multi-Logo Detection")
                            detail: qsTr("Dims logos that stay in one place, like a channel or game HUD logo.")
                            checked: win.v.multi_logo_detection === "on"
                            onToggled: (on) => monitor.set("multi_logo_detection", on ? "on" : "off")
                        }
                        SettingRow {
                            Layout.fillWidth: true
                            title: qsTr("Taskbar Detection")
                            detail: qsTr("Dims a bar that's always on screen, such as the Omarchy bar.")
                            checked: win.v.taskbar_detection === "on"
                            onToggled: (on) => monitor.set("taskbar_detection", on ? "on" : "off")
                        }
                        SettingRow {
                            Layout.fillWidth: true
                            title: qsTr("Boundary Detection")
                            detail: qsTr("Dims black bars around a picture that doesn't fill the screen.")
                            checked: win.v.boundary_detection === "on"
                            onToggled: (on) => monitor.set("boundary_detection", on ? "on" : "off")
                        }

                        ColumnLayout {
                            Layout.fillWidth: true
                            spacing: 6
                            Label { text: qsTr("Panel Protect reminder"); font.pixelSize: 14 }
                            Label {
                                text: qsTr("When the monitor reminds you to run its panel refresh.")
                                color: "#9a9aa2"; font.pixelSize: 12; wrapMode: Text.WordWrap; Layout.fillWidth: true
                            }
                            SegmentedChoice {
                                Layout.fillWidth: true
                                options: [qsTr("Auto"), qsTr("Every 24 hours")]
                                current: ["auto", "usage_24h"].indexOf(win.v.protect_notice)
                                onChosen: (index) => monitor.set("protect_notice", ["auto", "usage_24h"][index])
                            }
                        }
                    }
                }

                Label {
                    visible: monitor.pictureAvailable || win.online
                    text: qsTr("Picture")
                    font.pixelSize: 13
                    font.weight: Font.DemiBold
                    color: theme.accent
                    Layout.leftMargin: 20
                }
                Panel {
                    visible: monitor.pictureAvailable || win.online
                    Layout.fillWidth: true
                    Layout.leftMargin: 16
                    Layout.rightMargin: 16

                    GridLayout {
                        width: parent.width
                        columns: 3
                        columnSpacing: 12
                        rowSpacing: 4

                        Repeater {
                            model: monitor.pictureAvailable ? [
                                { key: "brightness", label: qsTr("Brightness") },
                                { key: "contrast", label: qsTr("Contrast") }
                            ] : []
                            delegate: Item {
                                required property var modelData
                                Layout.columnSpan: 3
                                Layout.fillWidth: true
                                implicitHeight: row.implicitHeight
                                RowLayout {
                                    id: row
                                    anchors.left: parent.left
                                    anchors.right: parent.right
                                    Label { text: modelData.label; font.pixelSize: 14; Layout.preferredWidth: 96 }
                                    Slider {
                                        id: slider
                                        Layout.fillWidth: true
                                        from: 0; to: 100; stepSize: 1
                                        focusPolicy: Qt.NoFocus
                                        value: Number(win.v[modelData.key] || 0)
                                        // DDC/CI takes about half a second a write, so
                                        // only the value the slider settles on is sent.
                                        onMoved: send.restart()
                                        Timer {
                                            id: send
                                            interval: 300
                                            onTriggered: monitor.set(modelData.key, String(Math.round(slider.value)))
                                        }
                                    }
                                    Label {
                                        text: Math.round(slider.value).toLocaleString(Qt.locale(), 'f', 0) + (translator.language, "")
                                        font.pixelSize: 13
                                        horizontalAlignment: Text.AlignRight
                                        Layout.preferredWidth: 32
                                    }
                                }
                            }
                        }

                        // Game mode and colour temperature go over USB, so they
                        // show whenever msigd reaches the monitor.
                        Label { visible: win.online; text: qsTr("Game mode"); font.pixelSize: 14; Layout.preferredWidth: 96 }
                        ComboBox {
                            visible: win.online
                            Layout.columnSpan: 2
                            Layout.fillWidth: true
                            focusPolicy: Qt.NoFocus
                            Material.roundedScale: theme.radius
                            readonly property var keys: ["user", "fps", "racing", "rts", "rpg", "premium_color"]
                            // The monitor's own mode names, kept as they are.
                            model: ["User", "FPS", "Racing", "RTS", "RPG", "Premium Color"]
                            currentIndex: keys.indexOf(win.v.game_mode)
                            onActivated: (index) => monitor.set("game_mode", keys[index])
                        }
                        Label {
                            visible: win.online
                            Layout.columnSpan: 3
                            Layout.fillWidth: true
                            text: qsTr("Each game mode keeps its own brightness, so switching modes can change it.")
                            color: "#9a9aa2"; font.pixelSize: 12; wrapMode: Text.WordWrap
                        }

                        Label {
                            visible: win.online
                            Layout.columnSpan: 3
                            Layout.topMargin: 8
                            text: qsTr("Colour temperature"); font.pixelSize: 14
                        }
                        SegmentedChoice {
                            visible: win.online
                            Layout.columnSpan: 3
                            Layout.fillWidth: true
                            readonly property var keys: ["cool", "normal", "warm", "custom"]
                            options: [qsTr("Cool"), qsTr("Normal"), qsTr("Warm"), qsTr("Custom")]
                            current: keys.indexOf(win.v.color_preset)
                            onChosen: (index) => monitor.set("color_preset", keys[index])
                        }
                    }
                }

                Label {
                    visible: win.online
                    text: qsTr("Inputs")
                    font.pixelSize: 13
                    font.weight: Font.DemiBold
                    color: theme.accent
                    Layout.leftMargin: 20
                }
                Panel {
                    visible: win.online
                    Layout.fillWidth: true
                    Layout.leftMargin: 16
                    Layout.rightMargin: 16

                    ColumnLayout {
                        width: parent.width
                        spacing: 8

                        Label { text: qsTr("Input"); font.pixelSize: 14 }
                        SegmentedChoice {
                            Layout.fillWidth: true
                            readonly property var keys: ["hdmi1", "hdmi2", "dp", "usbc"]
                            options: ["HDMI 1", "HDMI 2", "DP", "USB-C"]
                            current: keys.indexOf(win.v.input)
                            onChosen: (index) => {
                                if (keys[index] === win.v.input)
                                    return
                                // On Auto, the monitor's USB follows the picture
                                // away from this PC; ask first.
                                if (win.v.kvm === "upstream") {
                                    monitor.set("input", keys[index])
                                } else {
                                    inputDialog.target = keys[index]
                                    inputDialog.label = options[index]
                                    inputDialog.open()
                                }
                            }
                        }

                        Label { text: qsTr("KVM"); font.pixelSize: 14; Layout.topMargin: 8 }
                        Label {
                            text: qsTr("Where the monitor's USB ports go. On Upstream they stay with this PC, so lumen can switch inputs both ways. On Auto they follow the picture to the other device.")
                            color: "#9a9aa2"; font.pixelSize: 12; wrapMode: Text.WordWrap; Layout.fillWidth: true
                        }
                        SegmentedChoice {
                            Layout.fillWidth: true
                            readonly property var keys: ["auto", "upstream"]
                            options: [qsTr("Auto"), qsTr("Upstream")]
                            current: keys.indexOf(win.v.kvm)
                            onChosen: (index) => monitor.set("kvm", keys[index])
                        }

                        SettingRow {
                            Layout.fillWidth: true
                            Layout.topMargin: 8
                            title: qsTr("Auto Scan")
                            detail: qsTr("When the current input goes dark, switch to any other input with a picture. Off keeps the monitor on its input, so it sleeps when that device's screen does.")
                            checked: win.v.auto_scan === "on"
                            onToggled: (on) => monitor.set("auto_scan", on ? "on" : "off")
                        }
                    }
                }

                Label {
                    visible: win.online
                    text: qsTr("Status")
                    font.pixelSize: 13
                    font.weight: Font.DemiBold
                    color: theme.accent
                    Layout.leftMargin: 20
                }
                Panel {
                    visible: win.online
                    Layout.fillWidth: true
                    Layout.leftMargin: 16
                    Layout.rightMargin: 16

                    GridLayout {
                        width: parent.width
                        columns: 2
                        columnSpacing: 18
                        rowSpacing: 8
                        Repeater {
                            model: [
                                [qsTr("Pro mode"), win.pretty(win.v.pro_mode)],
                                [qsTr("Refresh rate"), win.v.frequency ? qsTr("%1 Hz").arg(Number(win.v.frequency).toLocaleString(Qt.locale(), 'f', 0)) : "–"]
                            ]
                            delegate: RowLayout {
                                required property var modelData
                                Layout.columnSpan: 2
                                Layout.fillWidth: true
                                Label { text: modelData[0]; color: "#9a9aa2"; font.pixelSize: 13; Layout.preferredWidth: 140 }
                                Label { text: modelData[1]; font.pixelSize: 13; Layout.fillWidth: true; elide: Text.ElideRight }
                            }
                        }
                        Label {
                            Layout.columnSpan: 2
                            Layout.fillWidth: true
                            Layout.topMargin: 4
                            text: qsTr("Change these on the monitor for now; lumen only changes settings that have been checked on this model.")
                            color: "#6f6f78"
                            font.pixelSize: 11
                            wrapMode: Text.WordWrap
                        }
                    }
                }

                Item { Layout.preferredHeight: 10 }
            }
        }

        Toast {
            id: toast
            anchors.horizontalCenter: parent.horizontalCenter
            anchors.bottom: parent.bottom
            anchors.bottomMargin: 20
        }

        ShortcutHelp {
            anchors.fill: parent
            visible: win.helpVisible
            onClosed: win.helpVisible = false
        }
    }
}

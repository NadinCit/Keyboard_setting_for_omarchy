import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material

Rectangle {
    id: root
    required property QtObject ui
    signal closeRequested()

    color: Qt.rgba(0.03, 0.03, 0.04, 0.88)
    focus: true

    Material.theme: Material.Dark
    Material.accent: ui.accent
    Material.roundedScale: theme.radius

    MouseArea {
        anchors.fill: parent
        onClicked: root.closeRequested()
    }

    readonly property var mainShortcuts: [
        { keys: "?", text: qsTr("Show this help") },
        { keys: "N", text: qsTr("Create a new shortcut") },
        { keys: "Q", text: qsTr("Quit") },
        { keys: "Space / Enter", text: qsTr("Change the selected shortcut") },
        { keys: "/", text: qsTr("Search shortcuts") },
        { keys: "Esc", text: qsTr("Clear the search or close this help") },
        { keys: "C", text: qsTr("Show only conflicts") },
        { keys: "R", text: qsTr("Reload shortcuts from Hyprland") },
        { keys: "↑ / ↓", text: qsTr("Move through the list") },
        { keys: "Ctrl+Z", text: qsTr("Undo the last change") },
        { keys: "Ctrl+Shift+Z", text: qsTr("Redo the last change") }
    ]

    readonly property var captureShortcuts: [
        { keys: "Enter / Space", text: qsTr("Apply the new shortcut") },
        { keys: "S", text: qsTr("Swap the two shortcuts") },
        { keys: "Esc", text: qsTr("Cancel") }
    ]

    Rectangle {
        id: panel
        anchors.centerIn: parent
        width: Math.min(560, parent.width - 48)
        height: Math.min(parent.height - 64, Math.max(300, content.implicitHeight + 44))
        color: ui.raised
        radius: theme.radius
        border.width: 1
        border.color: ui.border
        clip: true

        MouseArea {
            anchors.fill: parent
        }

        Flickable {
            id: flick
            anchors.fill: parent
            anchors.margins: 22
            clip: true
            contentWidth: width
            contentHeight: content.implicitHeight
            boundsBehavior: Flickable.StopAtBounds
            ScrollBar.vertical: ScrollBar { policy: ScrollBar.AsNeeded }

            Column {
                id: content
                width: flick.width
                spacing: 8

                Label {
                    width: parent.width
                    text: qsTr("Keyboard shortcuts")
                    color: ui.foreground
                    font.pixelSize: 20
                    font.weight: Font.DemiBold
                }

                Label {
                    width: parent.width
                    text: qsTr("Every action in Keybinds has a key.")
                    color: ui.muted
                    font.pixelSize: 12
                    bottomPadding: 6
                }

                Repeater {
                    model: root.mainShortcuts
                    delegate: Row {
                        required property var modelData
                        width: content.width
                        height: 28

                        Rectangle {
                            width: 132
                            height: 22
                            radius: Math.min(4, theme.radius)
                            color: ui.panel
                            border.width: 1
                            border.color: ui.border

                            Label {
                                anchors.centerIn: parent
                                text: modelData.keys
                                color: ui.accent
                                font.family: "monospace"
                                font.pixelSize: 11
                            }
                        }

                        Label {
                            width: parent.width - 146
                            anchors.verticalCenter: parent.verticalCenter
                            text: modelData.text
                            color: ui.foreground
                            font.pixelSize: 12
                            elide: Text.ElideRight
                        }
                    }
                }

                Label {
                    width: parent.width
                    text: qsTr("While changing a shortcut")
                    color: ui.muted
                    font.pixelSize: 11
                    font.capitalization: Font.AllUppercase
                    topPadding: 8
                }

                Repeater {
                    model: root.captureShortcuts
                    delegate: Row {
                        required property var modelData
                        width: content.width
                        height: 28

                        Rectangle {
                            width: 132
                            height: 22
                            radius: Math.min(4, theme.radius)
                            color: ui.panel
                            border.width: 1
                            border.color: ui.border

                            Label {
                                anchors.centerIn: parent
                                text: modelData.keys
                                color: ui.accent
                                font.family: "monospace"
                                font.pixelSize: 11
                            }
                        }

                        Label {
                            width: parent.width - 146
                            anchors.verticalCenter: parent.verticalCenter
                            text: modelData.text
                            color: ui.foreground
                            font.pixelSize: 12
                            elide: Text.ElideRight
                        }
                    }
                }

                Item { width: 1; height: 6 }

                Button {
                    id: closeButton
                    width: parent.width
                    text: qsTr("Close")
                    focusPolicy: Qt.NoFocus
                    Material.foreground: ui.onAccent
                    Material.roundedScale: theme.radius
                    background: Rectangle {
                        radius: Math.min(8, theme.radius)
                        color: ui.accent
                    }
                    onClicked: root.closeRequested()
                }
            }
        }
    }
}

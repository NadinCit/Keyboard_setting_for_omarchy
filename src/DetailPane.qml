import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Layouts

Rectangle {
    id: pane
    required property var shortcut
    required property int row
    required property QtObject ui

    property var info: pane.shortcut !== null && pane.shortcut !== undefined
                       ? pane.shortcut
                       : ({ title: "", description: "", chord: "", action: "", reason: "",
                            editable: false, conflict: false, conflictCount: 0,
                            sharedWith: [], overridden: false, created: false, baseChord: "" })

    property bool deleteArmed: false

    onRowChanged: pane.deleteArmed = false
    onShortcutChanged: pane.deleteArmed = false

    color: ui.panel
    radius: theme.radius
    border.width: 1
    border.color: ui.border

    Material.theme: Material.Dark
    Material.accent: ui.accent
    Material.roundedScale: theme.radius

    Flickable {
        id: flick
        anchors.fill: parent
        anchors.margins: 18
        clip: true
        contentHeight: content.implicitHeight
        flickableDirection: Flickable.VerticalFlick
        boundsBehavior: Flickable.StopAtBounds
        ScrollBar.vertical: ScrollBar { policy: ScrollBar.AsNeeded }

        Column {
            id: content
            width: flick.width
            spacing: 12

            Label {
                visible: pane.shortcut === null || pane.shortcut === undefined
                width: parent.width
                text: qsTr("Select a shortcut")
                color: ui.muted
                font.pixelSize: 15
            }

            Label {
                visible: pane.shortcut !== null && pane.shortcut !== undefined
                width: parent.width
                text: qsTr("Selected shortcut")
                color: ui.muted
                font.pixelSize: 11
                font.capitalization: Font.AllUppercase
            }

            Label {
                visible: pane.shortcut !== null && pane.shortcut !== undefined
                width: parent.width
                text: pane.info.title
                color: ui.foreground
                font.pixelSize: 20
                font.weight: Font.DemiBold
                wrapMode: Text.Wrap
            }

            Rectangle {
                visible: pane.shortcut !== null && pane.shortcut !== undefined
                width: parent.width
                height: 54
                radius: Math.min(8, theme.radius)
                color: ui.raised
                border.width: 1
                border.color: pane.info.conflict ? ui.danger : ui.border

                Label {
                    anchors.centerIn: parent
                    width: parent.width - 20
                    horizontalAlignment: Text.AlignHCenter
                    text: pane.info.chord
                    color: pane.info.conflict ? ui.danger : ui.accent
                    font.family: "monospace"
                    font.pixelSize: 19
                    elide: Text.ElideRight
                }
            }

            Label {
                visible: pane.info.overridden && !pane.info.created && pane.info.baseChord.length > 0
                width: parent.width
                text: qsTr("Moved from %1").arg(pane.info.baseChord)
                color: ui.accent
                font.pixelSize: 11
                wrapMode: Text.Wrap
            }

            Label {
                visible: pane.info.created
                width: parent.width
                text: qsTr("Added by Keybinds")
                color: ui.accent
                font.pixelSize: 11
                wrapMode: Text.Wrap
            }

            Label {
                visible: pane.shortcut !== null && pane.shortcut !== undefined
                width: parent.width
                text: qsTr("Action")
                color: ui.muted
                font.pixelSize: 11
                font.capitalization: Font.AllUppercase
            }

            Rectangle {
                visible: pane.shortcut !== null && pane.shortcut !== undefined
                width: parent.width
                height: actionText.implicitHeight + 20
                radius: Math.min(8, theme.radius)
                color: ui.raised
                border.width: 1
                border.color: ui.border

                Text {
                    id: actionText
                    anchors.left: parent.left
                    anchors.right: parent.right
                    anchors.verticalCenter: parent.verticalCenter
                    anchors.margins: 10
                    text: pane.info.action.length > 0 ? pane.info.action : qsTr("No command")
                    color: ui.foreground
                    font.family: "monospace"
                    font.pixelSize: 12
                    wrapMode: Text.WrapAnywhere
                    maximumLineCount: 8
                    elide: Text.ElideRight
                }
            }

            Rectangle {
                visible: pane.shortcut !== null && pane.shortcut !== undefined && !pane.info.editable
                width: parent.width
                height: reasonText.implicitHeight + 20
                radius: Math.min(8, theme.radius)
                color: Qt.rgba(ui.warning.r, ui.warning.g, ui.warning.b, 0.08)
                border.width: 1
                border.color: Qt.rgba(ui.warning.r, ui.warning.g, ui.warning.b, 0.35)

                Text {
                    id: reasonText
                    anchors.left: parent.left
                    anchors.right: parent.right
                    anchors.verticalCenter: parent.verticalCenter
                    anchors.margins: 10
                    text: pane.info.reason.length > 0 ? pane.info.reason
                                                      : qsTr("This shortcut is read-only.")
                    color: ui.warning
                    font.pixelSize: 12
                    wrapMode: Text.Wrap
                }
            }

            Rectangle {
                visible: pane.info.conflict && pane.info.sharedWith.length > 0
                width: parent.width
                height: conflictColumn.implicitHeight + 24
                radius: Math.min(8, theme.radius)
                color: Qt.rgba(ui.danger.r, ui.danger.g, ui.danger.b, 0.06)
                border.width: 1
                border.color: Qt.rgba(ui.danger.r, ui.danger.g, ui.danger.b, 0.35)

                Column {
                    id: conflictColumn
                    anchors.left: parent.left
                    anchors.right: parent.right
                    anchors.verticalCenter: parent.verticalCenter
                    anchors.margins: 12
                    spacing: 10

                    Label {
                        width: parent.width
                        text: qsTr("Shared with")
                        color: ui.danger
                        font.pixelSize: 12
                    }

                    Repeater {
                        model: pane.info.sharedWith
                        delegate: Column {
                            required property var modelData
                            width: conflictColumn.width
                            spacing: 1

                            Label {
                                width: parent.width
                                text: modelData.chord
                                color: ui.danger
                                font.family: "monospace"
                                font.pixelSize: 12
                                elide: Text.ElideRight
                            }
                            Label {
                                width: parent.width
                                text: modelData.title
                                color: ui.foreground
                                font.pixelSize: 12
                                wrapMode: Text.Wrap
                            }
                            Label {
                                width: parent.width
                                text: modelData.action
                                color: ui.muted
                                font.family: "monospace"
                                font.pixelSize: 10
                                elide: Text.ElideRight
                            }
                        }
                    }
                }
            }

            Button {
                id: changeButton
                visible: pane.shortcut !== null && pane.shortcut !== undefined && pane.info.editable
                width: parent.width
                height: 44
                text: qsTr("Change shortcut")
                font.pixelSize: 14
                Material.foreground: ui.onAccent
                Material.roundedScale: theme.radius
                background: Rectangle {
                    radius: Math.min(8, theme.radius)
                    color: changeButton.enabled ? ui.accent : ui.raised
                    border.width: 1
                    border.color: changeButton.enabled ? ui.accent : ui.border
                }
                onClicked: backend.beginCapture(pane.row)
            }

            Button {
                id: deleteButton
                visible: pane.shortcut !== null && pane.shortcut !== undefined
                         && pane.info.editable && !pane.deleteArmed
                width: parent.width
                height: 40
                text: qsTr("Delete shortcut")
                flat: true
                font.pixelSize: 13
                Material.foreground: ui.danger
                background: Rectangle {
                    radius: Math.min(8, theme.radius)
                    color: "transparent"
                    border.width: 1
                    border.color: Qt.rgba(ui.danger.r, ui.danger.g, ui.danger.b, 0.4)
                }
                onClicked: pane.deleteArmed = true
            }

            Rectangle {
                visible: pane.deleteArmed
                width: parent.width
                height: deleteColumn.implicitHeight + 24
                radius: Math.min(8, theme.radius)
                color: Qt.rgba(ui.danger.r, ui.danger.g, ui.danger.b, 0.08)
                border.width: 1
                border.color: Qt.rgba(ui.danger.r, ui.danger.g, ui.danger.b, 0.4)

                Column {
                    id: deleteColumn
                    anchors.left: parent.left
                    anchors.right: parent.right
                    anchors.verticalCenter: parent.verticalCenter
                    anchors.margins: 12
                    spacing: 10

                    Label {
                        width: parent.width
                        text: qsTr("Remove shortcut %1? Its chord becomes free for another action.")
                                  .arg(pane.info.chord)
                        color: ui.foreground
                        font.pixelSize: 12
                        wrapMode: Text.Wrap
                    }

                    RowLayout {
                        width: parent.width
                        spacing: 8

                        Button {
                            text: qsTr("Delete")
                            font.pixelSize: 13
                            Material.foreground: ui.onAccent
                            background: Rectangle {
                                radius: Math.min(8, theme.radius)
                                color: ui.danger
                            }
                            onClicked: {
                                pane.deleteArmed = false
                                backend.deleteShortcut(pane.row)
                            }
                        }

                        Button {
                            text: qsTr("Cancel")
                            flat: true
                            font.pixelSize: 13
                            Material.foreground: ui.foreground
                            onClicked: pane.deleteArmed = false
                        }
                    }
                }
            }

            Item { width: 1; height: 4 }

            Label {
                width: parent.width
                text: qsTr("Changes are written to %1").arg(backend.configPath)
                color: ui.muted
                font.pixelSize: 10
                wrapMode: Text.Wrap
            }
        }
    }
}

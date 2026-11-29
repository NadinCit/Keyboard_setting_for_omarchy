import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Layouts

Rectangle {
    id: root
    required property QtObject ui

    color: Qt.rgba(0.03, 0.03, 0.04, 0.94)
    focus: true
    visible: false

    Material.theme: Material.Dark
    Material.accent: ui.accent
    Material.roundedScale: theme.radius

    onVisibleChanged: {
        if (visible)
            forceActiveFocus()
    }

    Shortcut {
        sequence: "Escape"
        context: Qt.ApplicationShortcut
        enabled: root.visible
        onActivated: backend.cancelCapture()
    }

    Keys.onPressed: (event) => {
        if (event.key === Qt.Key_Escape) {
            backend.cancelCapture()
            event.accepted = true
            return
        }
        if (event.isAutoRepeat) {
            event.accepted = true
            return
        }
        if (backend.captureHasCandidate
            && (event.key === Qt.Key_Return || event.key === Qt.Key_Enter
                || event.key === Qt.Key_Space)) {
            backend.applyCapture()
            event.accepted = true
            return
        }
        if (backend.captureCanSwap && event.key === Qt.Key_S
            && !(event.modifiers & (Qt.ControlModifier | Qt.AltModifier | Qt.MetaModifier))) {
            backend.swapCapture()
            event.accepted = true
            return
        }
        if (backend.captureKey(event.key, event.modifiers, event.text, event.nativeScanCode))
            event.accepted = true
    }

    MouseArea {
        anchors.fill: parent
    }

    Rectangle {
        id: panel

        anchors.centerIn: parent
        width: Math.min(640, parent.width - 56)
        height: body.implicitHeight + 44
        color: ui.raised
        radius: theme.radius
        border.width: 1
        border.color: ui.border

        Column {
            id: body
            width: panel.width - 48
            anchors.horizontalCenter: parent.horizontalCenter
            anchors.verticalCenter: parent.verticalCenter
            spacing: 14

            Label {
                width: parent.width
                text: backend.captureCreating ? qsTr("New shortcut") : qsTr("Change shortcut")
                color: ui.foreground
                font.pixelSize: 22
                font.weight: Font.DemiBold
            }

            Label {
                width: parent.width
                text: backend.captureTitle
                color: ui.muted
                font.pixelSize: 14
                elide: Text.ElideRight
            }

            Row {
                width: parent.width
                spacing: 12

                Rectangle {
                    width: (parent.width - parent.spacing) / 2
                    height: 64
                    visible: !backend.captureCreating
                    radius: Math.min(8, theme.radius)
                    color: ui.panel
                    border.width: 1
                    border.color: ui.border

                    Column {
                        anchors.centerIn: parent
                        width: parent.width - 20
                        spacing: 3

                        Label {
                            width: parent.width
                            horizontalAlignment: Text.AlignHCenter
                            text: qsTr("Current")
                            color: ui.muted
                            font.pixelSize: 10
                            font.capitalization: Font.AllUppercase
                        }
                        Label {
                            width: parent.width
                            horizontalAlignment: Text.AlignHCenter
                            text: backend.captureCurrent
                            color: ui.foreground
                            font.family: "monospace"
                            font.pixelSize: 14
                            elide: Text.ElideRight
                        }
                    }
                }

                Rectangle {
                    width: backend.captureCreating ? parent.width
                                                   : (parent.width - parent.spacing) / 2
                    height: 64
                    radius: Math.min(8, theme.radius)
                    color: backend.captureConflicts.length > 0
                           ? Qt.rgba(ui.danger.r, ui.danger.g, ui.danger.b, 0.10)
                           : Qt.rgba(ui.accent.r, ui.accent.g, ui.accent.b,
                                     backend.captureHasCandidate ? 0.12 : 0.04)
                    border.width: 1
                    border.color: backend.captureConflicts.length > 0
                                  ? ui.danger
                                  : (backend.captureHasCandidate ? ui.accent : ui.border)

                    Column {
                        anchors.centerIn: parent
                        width: parent.width - 20
                        spacing: 3

                        Label {
                            width: parent.width
                            horizontalAlignment: Text.AlignHCenter
                            text: qsTr("New")
                            color: ui.muted
                            font.pixelSize: 10
                            font.capitalization: Font.AllUppercase
                        }
                        Label {
                            width: parent.width
                            horizontalAlignment: Text.AlignHCenter
                            text: backend.captureHasCandidate
                                  ? backend.captureCandidate
                                  : qsTr("Press the new shortcut")
                            color: backend.captureHasCandidate
                                   ? (backend.captureConflicts.length > 0 ? ui.danger : ui.accent)
                                   : ui.muted
                            font.family: backend.captureHasCandidate ? "monospace" : ""
                            font.pixelSize: backend.captureHasCandidate ? 14 : 12
                            elide: Text.ElideRight
                        }
                    }
                }
            }

            Label {
                width: parent.width
                visible: inputCapture.available && !inputCapture.active
                text: qsTr("Waiting for the keyboard…")
                color: ui.muted
                font.pixelSize: 12
            }

            Label {
                width: parent.width
                visible: !inputCapture.available && inputCapture.problem.length > 0
                text: inputCapture.problem
                color: ui.warning
                font.pixelSize: 11
                wrapMode: Text.Wrap
            }

            Rectangle {
                visible: backend.captureConflicts.length > 0
                width: parent.width
                height: conflictsColumn.implicitHeight + 24
                radius: Math.min(8, theme.radius)
                color: Qt.rgba(ui.danger.r, ui.danger.g, ui.danger.b, 0.08)
                border.width: 1
                border.color: Qt.rgba(ui.danger.r, ui.danger.g, ui.danger.b, 0.4)

                Column {
                    id: conflictsColumn
                    anchors.left: parent.left
                    anchors.right: parent.right
                    anchors.verticalCenter: parent.verticalCenter
                    anchors.leftMargin: 12
                    anchors.rightMargin: 12
                    spacing: 8

                    Label {
                        width: parent.width
                        text: qsTr("This chord is already used by:")
                        color: ui.danger
                        font.pixelSize: 12
                    }

                    Repeater {
                        model: backend.captureConflicts
                        delegate: Column {
                            required property var modelData
                            width: conflictsColumn.width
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
                            Label {
                                visible: !modelData.editable && modelData.reason.length > 0
                                width: parent.width
                                text: modelData.reason
                                color: ui.warning
                                font.pixelSize: 10
                                wrapMode: Text.Wrap
                            }
                        }
                    }
                }
            }

            Label {
                width: parent.width
                visible: backend.captureMessage.length > 0
                text: backend.captureMessage
                color: backend.captureConflicts.length > 0 ? ui.danger : ui.muted
                font.pixelSize: 12
                wrapMode: Text.Wrap
            }

            RowLayout {
                width: parent.width
                spacing: 10

                Button {
                    id: applyButton
                    text: backend.captureCreating ? qsTr("Use shortcut") : qsTr("Apply")
                    enabled: backend.captureCanApply
                    focusPolicy: Qt.NoFocus
                    font.pixelSize: 14
                    Material.foreground: applyButton.enabled ? ui.onAccent : ui.muted
                    Material.roundedScale: theme.radius
                    background: Rectangle {
                        radius: Math.min(8, theme.radius)
                        color: applyButton.enabled ? ui.accent : ui.raised
                        border.width: 1
                        border.color: applyButton.enabled ? ui.accent : ui.border
                        opacity: applyButton.enabled ? 1 : 0.65
                    }
                    onClicked: backend.applyCapture()
                }

                Button {
                    visible: backend.captureCanSwap
                    text: qsTr("Swap shortcuts")
                    focusPolicy: Qt.NoFocus
                    flat: true
                    font.pixelSize: 13
                    Material.foreground: ui.accent
                    onClicked: backend.swapCapture()
                }

                Item { Layout.fillWidth: true }

                Label {
                    text: qsTr("Esc cancels")
                    color: ui.muted
                    font.pixelSize: 11
                }

                Button {
                    text: qsTr("Cancel")
                    focusPolicy: Qt.NoFocus
                    flat: true
                    font.pixelSize: 13
                    Material.foreground: ui.foreground
                    onClicked: backend.cancelCapture()
                }
            }
        }
    }
}

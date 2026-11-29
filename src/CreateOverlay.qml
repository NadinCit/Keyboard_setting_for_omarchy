import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Layouts

Rectangle {
    id: root
    required property QtObject ui
    signal closeRequested()

    color: Qt.rgba(0.03, 0.03, 0.04, 0.72)

    Material.theme: Material.Dark
    Material.accent: ui.accent
    Material.roundedScale: theme.radius

    function resetFields() {
        descriptionField.text = backend.createDescription
        commandField.text = backend.createCommand
    }

    onVisibleChanged: {
        if (visible) {
            resetFields()
            descriptionField.forceActiveFocus()
        }
    }

    Connections {
        target: backend
        function onCapturingChanged() {
            if (!backend.capturing && root.visible) {
                if (backend.createChord.length > 0)
                    commandField.forceActiveFocus()
                else
                    descriptionField.forceActiveFocus()
            }
        }
    }

    MouseArea {
        anchors.fill: parent
    }

    Rectangle {
        id: panel
        anchors.centerIn: parent
        width: Math.min(560, parent.width - 56)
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
            spacing: 12

            Label {
                width: parent.width
                text: qsTr("New shortcut")
                color: ui.foreground
                font.pixelSize: 22
                font.weight: Font.DemiBold
            }

            Label {
                width: parent.width
                text: qsTr("Create a key combination that runs a command.")
                color: ui.muted
                font.pixelSize: 12
                wrapMode: Text.Wrap
            }

            Label {
                width: parent.width
                text: qsTr("Keys")
                color: ui.muted
                font.pixelSize: 10
                font.capitalization: Font.AllUppercase
            }

            RowLayout {
                width: parent.width
                spacing: 10

                Rectangle {
                    Layout.fillWidth: true
                    height: 52
                    radius: Math.min(8, theme.radius)
                    color: ui.panel
                    border.width: 1
                    border.color: backend.createChord.length > 0 ? ui.accent : ui.border

                    Label {
                        anchors.centerIn: parent
                        width: parent.width - 20
                        horizontalAlignment: Text.AlignHCenter
                        text: backend.createChord.length > 0
                              ? backend.createChord
                              : qsTr("No shortcut recorded")
                        color: backend.createChord.length > 0 ? ui.accent : ui.muted
                        font.family: backend.createChord.length > 0 ? "monospace" : ""
                        font.pixelSize: backend.createChord.length > 0 ? 15 : 12
                        elide: Text.ElideRight
                    }
                }

                Button {
                    id: recordButton
                    text: qsTr("Record shortcut")
                    focusPolicy: Qt.NoFocus
                    font.pixelSize: 12
                    leftPadding: 12
                    rightPadding: 12
                    topPadding: 9
                    bottomPadding: 9
                    Material.foreground: ui.onAccent
                    Material.roundedScale: theme.radius
                    background: Rectangle {
                        radius: Math.min(8, theme.radius)
                        color: ui.accent
                    }
                    onClicked: backend.beginCreateCapture()
                }
            }

            Rectangle {
                width: parent.width
                height: 40
                radius: Math.min(8, theme.radius)
                color: ui.panel
                border.width: 1
                border.color: descriptionField.activeFocus ? ui.accent : ui.border

                TextInput {
                    id: descriptionField
                    objectName: "createDescriptionField"
                    anchors.fill: parent
                    anchors.leftMargin: 14
                    anchors.rightMargin: 14
                    verticalAlignment: TextInput.AlignVCenter
                    color: ui.foreground
                    selectionColor: ui.accent
                    selectedTextColor: ui.onAccent
                    font.pixelSize: 14
                    clip: true
                    onTextEdited: backend.createDescription = text
                    onAccepted: commandField.forceActiveFocus()
                }

                Text {
                    anchors.left: parent.left
                    anchors.leftMargin: 14
                    anchors.verticalCenter: parent.verticalCenter
                    visible: descriptionField.text.length === 0
                    text: qsTr("Description (optional)")
                    color: ui.muted
                    font.pixelSize: 14
                }
            }

            Rectangle {
                width: parent.width
                height: 40
                radius: Math.min(8, theme.radius)
                color: ui.panel
                border.width: 1
                border.color: commandField.activeFocus ? ui.accent : ui.border

                TextInput {
                    id: commandField
                    objectName: "createCommandField"
                    anchors.fill: parent
                    anchors.leftMargin: 14
                    anchors.rightMargin: 14
                    verticalAlignment: TextInput.AlignVCenter
                    color: ui.foreground
                    selectionColor: ui.accent
                    selectedTextColor: ui.onAccent
                    font.pixelSize: 14
                    clip: true
                    onTextEdited: backend.createCommand = text
                    onAccepted: {
                        if (backend.createCanApply)
                            backend.createShortcut()
                    }
                }

                Text {
                    anchors.left: parent.left
                    anchors.leftMargin: 14
                    anchors.verticalCenter: parent.verticalCenter
                    visible: commandField.text.length === 0
                    text: qsTr("Command to run")
                    color: ui.muted
                    font.pixelSize: 14
                }
            }

            Label {
                width: parent.width
                visible: backend.createMessage.length > 0
                text: backend.createMessage
                color: ui.danger
                font.pixelSize: 12
                wrapMode: Text.Wrap
            }

            RowLayout {
                width: parent.width
                spacing: 10

                Button {
                    id: createButton
                    text: qsTr("Create")
                    enabled: backend.createCanApply
                    focusPolicy: Qt.NoFocus
                    font.pixelSize: 14
                    leftPadding: 16
                    rightPadding: 16
                    topPadding: 9
                    bottomPadding: 9
                    Material.foreground: createButton.enabled ? ui.onAccent : ui.muted
                    Material.roundedScale: theme.radius
                    background: Rectangle {
                        radius: Math.min(8, theme.radius)
                        color: createButton.enabled ? ui.accent : ui.raised
                        border.width: 1
                        border.color: createButton.enabled ? ui.accent : ui.border
                        opacity: createButton.enabled ? 1 : 0.65
                    }
                    onClicked: backend.createShortcut()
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
                    onClicked: root.closeRequested()
                }
            }
        }
    }
}

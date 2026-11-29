import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Layouts

ApplicationWindow {
    id: win
    width: 1120
    height: 720
    minimumWidth: 780
    minimumHeight: 540
    visible: true
    title: qsTr("Keybinds")
    color: colors.background

    Material.theme: Material.Dark
    Material.accent: colors.accent
    Material.roundedScale: theme.radius

    QtObject {
        id: colors
        readonly property color background: "#0e0e10"
        readonly property color panel: "#151518"
        readonly property color raised: "#1b1b20"
        readonly property color border: "#29292f"
        readonly property color foreground: "#e7e7ea"
        readonly property color muted: "#8b8b95"
        readonly property color danger: "#ff7b86"
        readonly property color warning: "#e5c07b"
        readonly property color accent: theme.accent
        readonly property color onAccent: theme.accentForeground === "black" ? "#101012" : "#ffffff"
    }

    property bool helpVisible: false

    onActiveChanged: {
        if (active && !backend.capturing && !backend.creating && !win.helpVisible
            && !search.activeFocus)
            list.forceActiveFocus()
    }

    function selectShortcut(description, chord) {
        for (let i = 0; i < backend.bindings.length; ++i) {
            const shortcut = backend.bindings[i]
            if ((description.length > 0 && shortcut.description === description)
                || (description.length === 0 && shortcut.chord === chord)) {
                list.currentIndex = i
                list.positionViewAtIndex(i, ListView.Contain)
                return
            }
        }
    }

    Connections {
        target: backend
        function onSelectionRequested(description, chord) {
            win.selectShortcut(description, chord)
        }
        function onCapturingChanged() {
            if (!backend.capturing && !win.helpVisible && !backend.creating)
                list.forceActiveFocus()
        }
        function onCreatingChanged() {
            if (!backend.creating && !backend.capturing && !win.helpVisible)
                list.forceActiveFocus()
        }
    }

    onHelpVisibleChanged: {
        if (!helpVisible && !backend.capturing)
            list.forceActiveFocus()
    }

    Shortcut {
        sequence: "?"
        context: Qt.ApplicationShortcut
        enabled: !backend.capturing && !backend.creating && !search.activeFocus
        onActivated: win.helpVisible = !win.helpVisible
    }
    Shortcut {
        sequence: "Q"
        context: Qt.ApplicationShortcut
        enabled: !backend.capturing && !backend.creating && !win.helpVisible && !search.activeFocus
        onActivated: Qt.quit()
    }
    Shortcut {
        sequence: "Space"
        context: Qt.ApplicationShortcut
        enabled: !backend.capturing && !backend.creating && !win.helpVisible && !search.activeFocus
        onActivated: backend.beginCapture(list.currentIndex)
    }
    Shortcut {
        sequence: "Return"
        context: Qt.ApplicationShortcut
        enabled: !backend.capturing && !backend.creating && !win.helpVisible && !search.activeFocus
        onActivated: backend.beginCapture(list.currentIndex)
    }
    Shortcut {
        sequence: "Ctrl+Z"
        context: Qt.ApplicationShortcut
        enabled: !backend.capturing && !backend.creating && !win.helpVisible && !search.activeFocus
        onActivated: backend.undo()
    }
    Shortcut {
        sequence: "Ctrl+Shift+Z"
        context: Qt.ApplicationShortcut
        enabled: !backend.capturing && !backend.creating && !win.helpVisible && !search.activeFocus
        onActivated: backend.redo()
    }
    Shortcut {
        sequence: "R"
        context: Qt.ApplicationShortcut
        enabled: !backend.capturing && !backend.creating && !win.helpVisible && !search.activeFocus
        onActivated: backend.refresh()
    }
    Shortcut {
        sequence: "C"
        context: Qt.ApplicationShortcut
        enabled: !backend.capturing && !backend.creating && !win.helpVisible && !search.activeFocus
        onActivated: backend.conflictsOnly = !backend.conflictsOnly
    }
    Shortcut {
        sequence: "/"
        context: Qt.ApplicationShortcut
        enabled: !backend.capturing && !backend.creating && !win.helpVisible && !search.activeFocus
        onActivated: search.forceActiveFocus()
    }
    Shortcut {
        sequence: "N"
        context: Qt.ApplicationShortcut
        enabled: !backend.capturing && !backend.creating && !win.helpVisible && !search.activeFocus
        onActivated: backend.beginCreate()
    }
    Shortcut {
        sequence: "Escape"
        context: Qt.ApplicationShortcut
        enabled: !backend.capturing
        onActivated: {
            if (win.helpVisible) {
                win.helpVisible = false
            } else if (backend.creating) {
                backend.cancelCreate()
            } else if (search.activeFocus) {
                search.clear()
                list.forceActiveFocus()
            } else if (backend.conflictsOnly) {
                backend.conflictsOnly = false
            }
        }
    }

    // Right-to-left languages mirror every row, label, and overlay.
    Item {
        id: contentRoot
        anchors.fill: parent
        LayoutMirroring.enabled: Qt.application.layoutDirection === Qt.RightToLeft
        LayoutMirroring.childrenInherit: true

        ColumnLayout {
            anchors.fill: parent
            anchors.margins: 18
            spacing: 12

            RowLayout {
                Layout.fillWidth: true
                spacing: 12

                ColumnLayout {
                    spacing: 3
                    Label {
                        text: qsTr("Keybinds")
                        color: colors.foreground
                        font.pixelSize: 24
                        font.weight: Font.DemiBold
                    }
                    RowLayout {
                        spacing: 8
                        Label {
                            text: qsTr("%n shortcuts", "", backend.totalCount)
                            color: colors.muted
                            font.pixelSize: 12
                        }
                        Rectangle {
                            width: 3
                            height: 3
                            radius: 1.5
                            color: colors.muted
                            Layout.alignment: Qt.AlignVCenter
                        }
                        Label {
                            text: backend.conflictCount > 0
                                  ? qsTr("%n conflicts", "", backend.conflictCount)
                                  : qsTr("No conflicts")
                            color: backend.conflictCount > 0 ? colors.danger : colors.muted
                            font.pixelSize: 12
                        }
                    }
                }

                Item { Layout.fillWidth: true }

                Button {
                    text: qsTr("New shortcut")
                    font.pixelSize: 13
                    leftPadding: 14
                    rightPadding: 14
                    topPadding: 8
                    bottomPadding: 8
                    Material.foreground: colors.onAccent
                    Material.roundedScale: theme.radius
                    background: Rectangle {
                        radius: Math.min(8, theme.radius)
                        color: colors.accent
                    }
                    onClicked: backend.beginCreate()
                    ToolTip.visible: hovered
                    ToolTip.text: qsTr("Create a new shortcut (N)")
                }
                Button {
                    text: qsTr("Refresh")
                    flat: true
                    font.pixelSize: 13
                    Material.foreground: colors.foreground
                    onClicked: backend.refresh()
                    ToolTip.visible: hovered
                    ToolTip.text: qsTr("Reload shortcuts from Hyprland (R)")
                }
                Button {
                    text: "?"
                    flat: true
                    font.pixelSize: 16
                    Material.foreground: colors.foreground
                    onClicked: win.helpVisible = true
                    ToolTip.visible: hovered
                    ToolTip.text: qsTr("Show every shortcut (?)")
                }
            }

            RowLayout {
                Layout.fillWidth: true
                spacing: 10

                TextField {
                    id: search
                    Layout.fillWidth: true
                    height: 40
                    placeholderText: qsTr("Search shortcuts")
                    color: colors.foreground
                    placeholderTextColor: colors.muted
                    selectionColor: colors.accent
                    selectedTextColor: colors.onAccent
                    font.pixelSize: 14
                    leftPadding: 14
                    rightPadding: 14
                    onTextChanged: backend.filter = text
                    Keys.onDownPressed: list.forceActiveFocus()
                    Keys.onReturnPressed: list.forceActiveFocus()
                    background: Rectangle {
                        color: colors.raised
                        radius: Math.min(8, theme.radius)
                        border.width: 1
                        border.color: search.activeFocus ? colors.accent : colors.border
                    }
                }

                Button {
                    id: allChip
                    checkable: true
                    checked: !backend.conflictsOnly
                    text: qsTr("All shortcuts")
                    font.pixelSize: 12
                    padding: 9
                    Material.foreground: checked ? colors.accent : colors.muted
                    background: Rectangle {
                        radius: Math.min(8, theme.radius)
                        color: allChip.checked
                               ? Qt.rgba(colors.accent.r, colors.accent.g, colors.accent.b, 0.15)
                               : "transparent"
                        border.width: 1
                        border.color: allChip.checked ? colors.accent : colors.border
                    }
                    onClicked: backend.conflictsOnly = false
                }

                Button {
                    id: conflictChip
                    checkable: true
                    checked: backend.conflictsOnly
                    text: qsTr("Conflicts") + (backend.conflictCount > 0 ? "  " + backend.conflictCount : "")
                    font.pixelSize: 12
                    padding: 9
                    Material.foreground: checked ? colors.danger : colors.muted
                    background: Rectangle {
                        radius: Math.min(8, theme.radius)
                        color: conflictChip.checked
                               ? Qt.rgba(colors.danger.r, colors.danger.g, colors.danger.b, 0.12)
                               : "transparent"
                        border.width: 1
                        border.color: conflictChip.checked ? colors.danger : colors.border
                    }
                    onClicked: backend.conflictsOnly = true
                }
            }

            Rectangle {
                Layout.fillWidth: true
                visible: backend.warning.length > 0
                height: visible ? warningLabel.implicitHeight + 20 : 0
                color: Qt.rgba(colors.warning.r, colors.warning.g, colors.warning.b, 0.10)
                radius: Math.min(8, theme.radius)
                border.width: 1
                border.color: Qt.rgba(colors.warning.r, colors.warning.g, colors.warning.b, 0.35)

                Label {
                    id: warningLabel
                    anchors.fill: parent
                    anchors.margins: 10
                    text: backend.warning
                    color: colors.warning
                    font.pixelSize: 12
                    wrapMode: Text.Wrap
                }
            }

            Rectangle {
                Layout.fillWidth: true
                visible: backend.conflictCount > 0
                height: visible ? 40 : 0
                color: Qt.rgba(colors.danger.r, colors.danger.g, colors.danger.b, 0.08)
                radius: Math.min(8, theme.radius)
                border.width: 1
                border.color: Qt.rgba(colors.danger.r, colors.danger.g, colors.danger.b, 0.35)

                RowLayout {
                    anchors.fill: parent
                    anchors.leftMargin: 12
                    anchors.rightMargin: 8
                    spacing: 10

                    Rectangle {
                        width: 7
                        height: 7
                        radius: 3.5
                        color: colors.danger
                    }
                    Label {
                        Layout.fillWidth: true
                        text: qsTr("%n shortcuts are used more than once", "", backend.conflictCount)
                        color: colors.danger
                        font.pixelSize: 12
                        elide: Text.ElideRight
                    }
                    Button {
                        text: backend.conflictsOnly ? qsTr("Show all") : qsTr("Show conflicts")
                        flat: true
                        font.pixelSize: 12
                        Material.foreground: colors.danger
                        onClicked: backend.conflictsOnly = !backend.conflictsOnly
                    }
                }
            }

            RowLayout {
                Layout.fillWidth: true
                Layout.fillHeight: true
                spacing: 12

                Rectangle {
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    color: colors.panel
                    radius: theme.radius
                    border.width: 1
                    border.color: colors.border
                    clip: true

                    ListView {
                        id: list
                        objectName: "shortcutList"
                        focus: true
                        anchors.fill: parent
                        anchors.margins: 1
                        clip: true
                        model: backend.bindings
                        boundsBehavior: Flickable.StopAtBounds
                        ScrollBar.vertical: ScrollBar { policy: ScrollBar.AsNeeded }

                        Component.onCompleted: {
                            currentIndex = count > 0 ? 0 : -1
                            forceActiveFocus()
                        }
                        onCountChanged: {
                            if (count === 0)
                                currentIndex = -1
                            else if (currentIndex < 0)
                                currentIndex = 0
                            else if (currentIndex >= count)
                                currentIndex = count - 1
                        }

                        delegate: Rectangle {
                            id: rowDelegate
                            required property int index
                            required property var modelData
                            width: ListView.view.width
                            height: 58
                            color: ListView.isCurrentItem
                                   ? Qt.rgba(colors.accent.r, colors.accent.g, colors.accent.b, 0.10)
                                   : "transparent"

                            Rectangle {
                                width: 2
                                height: parent.height
                                color: colors.accent
                                visible: ListView.isCurrentItem
                            }

                            MouseArea {
                                anchors.fill: parent
                                preventStealing: true
                                cursorShape: Qt.PointingHandCursor
                                onClicked: {
                                    list.currentIndex = rowDelegate.index
                                    list.forceActiveFocus()
                                }
                                onDoubleClicked: {
                                    list.currentIndex = rowDelegate.index
                                    backend.beginCapture(rowDelegate.index)
                                }
                            }

                            RowLayout {
                                anchors.fill: parent
                                anchors.leftMargin: 14
                                anchors.rightMargin: 14
                                spacing: 12

                                Label {
                                    Layout.preferredWidth: 218
                                    text: rowDelegate.modelData.chord
                                    color: rowDelegate.modelData.conflict
                                           ? colors.danger
                                           : (ListView.isCurrentItem ? colors.accent : colors.foreground)
                                    font.family: "monospace"
                                    font.pixelSize: 13
                                    elide: Text.ElideRight
                                }

                                ColumnLayout {
                                    Layout.fillWidth: true
                                    spacing: 1

                                    Label {
                                        Layout.fillWidth: true
                                        text: rowDelegate.modelData.title
                                        color: colors.foreground
                                        font.pixelSize: 14
                                        elide: Text.ElideRight
                                    }
                                    Label {
                                        Layout.fillWidth: true
                                        text: rowDelegate.modelData.action.length > 0
                                              ? rowDelegate.modelData.action
                                              : rowDelegate.modelData.reason
                                        color: colors.muted
                                        font.family: "monospace"
                                        font.pixelSize: 11
                                        elide: Text.ElideRight
                                    }
                                }

                                Rectangle {
                                    visible: rowDelegate.modelData.conflict
                                    width: conflictCount.implicitWidth + 12
                                    height: 20
                                    radius: Math.min(4, theme.radius)
                                    color: Qt.rgba(colors.danger.r, colors.danger.g, colors.danger.b, 0.15)
                                    border.width: 1
                                    border.color: Qt.rgba(colors.danger.r, colors.danger.g, colors.danger.b, 0.4)

                                    Label {
                                        id: conflictCount
                                        anchors.centerIn: parent
                                        text: "×" + rowDelegate.modelData.conflictCount
                                        color: colors.danger
                                        font.pixelSize: 11
                                    }
                                }

                                Label {
                                    visible: rowDelegate.modelData.overridden
                                    text: rowDelegate.modelData.created ? qsTr("new")
                                                                        : qsTr("moved")
                                    color: colors.accent
                                    font.pixelSize: 10
                                }
                            }

                            Rectangle {
                                anchors.bottom: parent.bottom
                                width: parent.width
                                height: 1
                                color: colors.border
                                visible: rowDelegate.index < list.count - 1
                            }
                        }
                    }

                    Label {
                        visible: list.count === 0
                        anchors.centerIn: parent
                        width: parent.width - 40
                        horizontalAlignment: Text.AlignHCenter
                        wrapMode: Text.Wrap
                        text: backend.filter.length > 0
                              ? qsTr("No shortcuts match.")
                              : (backend.conflictsOnly ? qsTr("No conflicts. Every chord is unique.")
                                                       : qsTr("No shortcuts."))
                        color: colors.muted
                        font.pixelSize: 14
                    }
                }

                DetailPane {
                    Layout.preferredWidth: 380
                    Layout.fillHeight: true
                    ui: colors
                    shortcut: (list.currentIndex >= 0 && list.currentIndex < backend.bindings.length)
                              ? backend.bindings[list.currentIndex] : null
                    row: list.currentIndex
                }
            }
        }

        Rectangle {
            id: toast
            z: 20
            anchors.horizontalCenter: parent.horizontalCenter
            anchors.bottom: parent.bottom
            anchors.bottomMargin: 20
            width: toastLabel.implicitWidth + 28
            height: 38
            radius: Math.min(10, theme.radius)
            color: colors.raised
            border.width: 1
            border.color: colors.border
            opacity: backend.status.length > 0 ? 1 : 0
            visible: opacity > 0
            Behavior on opacity { NumberAnimation { duration: 160 } }

            Label {
                id: toastLabel
                anchors.centerIn: parent
                text: backend.status
                color: colors.foreground
                font.pixelSize: 13
            }
        }

        HelpOverlay {
            anchors.fill: parent
            z: 30
            visible: win.helpVisible
            ui: colors
            onCloseRequested: win.helpVisible = false
        }

        CreateOverlay {
            anchors.fill: parent
            z: 35
            visible: backend.creating
            ui: colors
            onCloseRequested: backend.cancelCreate()
        }

        CaptureOverlay {
            anchors.fill: parent
            z: 40
            visible: backend.capturing
            ui: colors
        }
    }
}

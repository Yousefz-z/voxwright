import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts
import Voxwright

// Shows a hotkey and records a new one: click, then press the keys or, with
// the pointer still on the field, a mouse side button.
// Escape cancels, Backspace clears.
ColumnLayout {
    id: root

    required property HotkeyController hotkeys
    property string sequence
    property string display: hotkeys.displayText(sequence)
    property string error
    property bool recording: false
    /// A one-line version for tiles. `sequence` and `display` stay bound to
    /// the model, and a problem shows in place of the hotkey.
    property bool compact: false
    /// Return "" to accept the new sequence, or a message to show.
    property var assign: function(sequence) { return "" }

    spacing: 4

    function finish(newSequence) {
        const problem = root.assign(newSequence)
        root.error = problem
        root.recording = false
        if (problem.length === 0 && !root.compact)
            root.sequence = newSequence
    }

    Rectangle {
        id: box
        objectName: "hotkeyBox"
        // Compact: as wide as its text, narrower if the tile has less room.
        Layout.fillWidth: root.compact
        Layout.preferredWidth: root.compact ? label.implicitWidth + 12 : 180
        Layout.maximumWidth: Layout.preferredWidth
        Layout.leftMargin: root.compact ? -6 : 0
        implicitHeight: root.compact ? 22 : 34
        radius: Theme.radiusSmall
        color: root.recording ? Theme.accentSoft
            : (!root.compact ? Theme.surfaceRaised : (pointer.containsMouse ? Theme.surfaceRaised : "transparent"))
        border.width: root.compact && !root.recording ? 0 : 1
        border.color: root.recording ? Theme.accent : (root.error.length > 0 ? Theme.danger : Theme.border)
        focus: root.recording
        Accessible.role: Accessible.Button
        Accessible.name: root.recording ? qsTr("Press the new hotkey") : qsTr("Hotkey: %1").arg(label.text)

        Text {
            id: label
            anchors.fill: parent
            anchors.leftMargin: root.compact ? 6 : 10
            anchors.rightMargin: root.compact ? 6 : 10
            verticalAlignment: Text.AlignVCenter
            elide: Text.ElideRight
            text: root.recording ? qsTr("Press keys...")
                : (root.compact && root.error.length > 0) ? root.error
                : root.sequence.length > 0 ? root.display
                : (root.compact ? qsTr("Set hotkey") : qsTr("Not set"))
            font.family: Theme.fontFamily
            font.pixelSize: root.compact ? Theme.fontSmall : Theme.fontBody
            color: root.recording ? Theme.accent : (root.compact && root.error.length > 0) ? Theme.danger : (root.sequence.length > 0 ? Theme.textPrimary : Theme.textMuted)
        }
        ToolTip.visible: root.compact && root.error.length > 0 && pointer.containsMouse
        ToolTip.text: root.error
        MouseArea {
            id: pointer
            anchors.fill: parent
            hoverEnabled: true
            acceptedButtons: root.recording ? Qt.LeftButton | Qt.BackButton | Qt.ForwardButton : Qt.LeftButton
            onPressed: mouse => {
                const text = root.recording ? root.hotkeys.sequenceFromMouse(mouse.button, mouse.modifiers) : ""
                if (text.length > 0)
                    root.finish(text)
            }
            onClicked: mouse => {
                if (mouse.button !== Qt.LeftButton)
                    return
                root.error = ""
                root.recording = true
                box.forceActiveFocus()
            }
        }
        Keys.onPressed: event => {
            if (!root.recording)
                return
            event.accepted = true
            if (event.key === Qt.Key_Escape && event.modifiers === Qt.NoModifier) {
                root.recording = false
                return
            }
            if ((event.key === Qt.Key_Backspace || event.key === Qt.Key_Delete) && event.modifiers === Qt.NoModifier) {
                root.finish("")
                return
            }
            const text = root.hotkeys.sequenceFromKey(event.key, event.modifiers)
            if (text.length > 0)
                root.finish(text)
        }
        onActiveFocusChanged: if (!activeFocus) root.recording = false
    }
    Text {
        visible: root.error.length > 0 && !root.compact
        Layout.preferredWidth: 260
        text: root.error
        wrapMode: Text.WordWrap
        font.family: Theme.fontFamily
        font.pixelSize: Theme.fontSmall
        color: Theme.danger
    }
}

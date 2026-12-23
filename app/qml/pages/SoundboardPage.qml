import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Dialogs
import QtQuick.Layouts
import Voxwright

// Boards of sounds: play them, add your own, and change their settings.
Item {
    id: page

    required property AppContext app
    readonly property SoundboardController board: app.soundboard

    // A sound being dragged by its handle: where it would land.
    property int dragSlot: -1
    property int dropIndex: -1
    property int dropBoard: -1
    property point dragPoint

    function drag(slot, item, x, y) {
        dragSlot = slot
        dragPoint = item.mapToItem(page, x, y)
        dropIndex = -1
        dropBoard = -1
        for (let i = 0; i < boardChips.count; ++i) {
            const chip = boardChips.itemAt(i)
            if (chip.contains(chip.mapFromItem(page, dragPoint))) {
                dropBoard = i
                return
            }
        }
        const inGrid = grid.mapFromItem(page, dragPoint)
        if (!grid.contains(inGrid))
            return
        const at = grid.indexAt(inGrid.x + grid.contentX, inGrid.y + grid.contentY)
        dropIndex = at < 0 ? grid.count : at + (inGrid.x % grid.cellWidth > grid.cellWidth / 2 ? 1 : 0)
    }
    function drop(slot, dropped) {
        const index = dropIndex
        const onBoard = dropBoard
        dragSlot = -1
        dropIndex = -1
        dropBoard = -1
        if (dropped && onBoard >= 0)
            board.moveToBoard(slot, onBoard)
        else if (dropped && index >= 0)
            board.moveSound(slot, index)
    }

    ColumnLayout {
        anchors.fill: parent
        anchors.margins: 20
        spacing: 14

        RowLayout {
            Layout.fillWidth: true
            spacing: 10
            ColumnLayout {
                spacing: 2
                Text {
                    text: qsTr("Soundboard")
                    font.family: Theme.fontFamily
                    font.pixelSize: Theme.fontTitle
                    font.weight: Font.Bold
                    color: Theme.textPrimary
                }
                Text {
                    text: page.board.search.length > 0 ? (page.board.sounds.count === 1 ? qsTr("1 sound found on all boards")
                                                                                       : qsTr("%1 sounds found on all boards").arg(page.board.sounds.count))
                        : page.board.loadingCount > 0 ? qsTr("Loading %1 sounds").arg(page.board.loadingCount)
                                                     : qsTr("%1 sounds on this board").arg(page.board.sounds.count)
                    font.family: Theme.fontFamily
                    font.pixelSize: Theme.fontSmall
                    color: Theme.textMuted
                }
            }
            Item { Layout.fillWidth: true }
            PageButton {
                objectName: "evenVolumes"
                visible: page.board.unevenCount > 0
                text: qsTr("Even out volumes")
                iconName: "sliders"
                onClicked: page.board.evenOutVolumes()
            }
            PageButton {
                objectName: "soundHelp"
                text: qsTr("Not heard?")
                iconName: "info"
                onClicked: helpPopup.open()
            }
            PageButton {
                objectName: "addSounds"
                text: qsTr("Add sounds")
                iconName: "import"
                onClicked: fileDialog.open()
            }
            PageButton {
                objectName: "stopAllSounds"
                text: qsTr("Stop all")
                iconName: "stop"
                enabled: page.board.playingCount > 0
                onClicked: page.board.stopAll()
            }
        }

        RowLayout {
          Layout.fillWidth: true
          spacing: 12
            Flow {
                Layout.fillWidth: true
                Layout.alignment: Qt.AlignVCenter
                spacing: 8
                Repeater {
                    id: boardChips
                    model: page.board.boards
                    CategoryChip {
                        required property string modelData
                        required property int index
                        text: modelData
                        objectName: "boardChip_" + index
                        selected: page.dragSlot >= 0 ? index === page.dropBoard
                                                     : index === page.board.currentBoard && page.board.search.length === 0
                        onClicked: page.board.currentBoard = index
                        onDoubleClicked: renamePopup.openFor(index, modelData)
                    }
                }
                CategoryChip {
                    objectName: "addBoard"
                    text: "+"
                    Accessible.name: qsTr("Add a board")
                    onClicked: page.board.addBoard(qsTr("Board %1").arg(page.board.boards.length + 1))
                }
            }
            SearchField {
                id: search
                objectName: "soundSearch"
                Layout.preferredWidth: 220
                Layout.alignment: Qt.AlignTop
                placeholderText: qsTr("Search all sounds")
                onTextChanged: page.board.search = text
                Connections {
                    target: page.board
                    // Choosing a board or adding files ends the search.
                    function onSearchChanged() {
                        if (page.board.search.length === 0)
                            search.text = ""
                    }
                }
            }
        }

        GridView {
            id: grid
            objectName: "soundGrid"
            Layout.fillWidth: true
            Layout.fillHeight: true
            clip: true
            cellWidth: Math.max(160, width / Math.max(1, Math.floor(width / 168)))
            cellHeight: 118
            model: page.board.sounds
            boundsBehavior: Flickable.StopAtBounds
            ScrollBar.vertical: ScrollBar {}

            delegate: Item {
                id: cell
                required property int slot
                required property string name
                required property string accentColor
                required property string iconName
                required property string hotkey
                required property bool playing
                required property int loadState
                required property string mode
                required property bool loop
                required property string boardName
                width: grid.cellWidth
                height: grid.cellHeight
                SoundTile {
                    anchors.fill: parent
                    anchors.margins: 6
                    slot: cell.slot
                    name: cell.name
                    accentColor: cell.accentColor
                    iconName: cell.iconName
                    hotkey: cell.hotkey
                    playing: cell.playing
                    loadState: cell.loadState
                    mode: cell.mode
                    loop: cell.loop
                    boardName: cell.boardName
                    hotkeys: page.app.hotkeys
                    assignHotkey: seq => page.board.setSoundHotkey(cell.slot, seq)
                    movable: page.board.search.length === 0
                    onDragMoved: (s, item, x, y) => page.drag(s, item, x, y)
                    onDragEnded: (s, dropped) => page.drop(s, dropped)
                    onPressed: s => page.board.press(s)
                    onReleased: s => page.board.release(s)
                    onEditRequested: s => editor.openFor(s)
                }
            }

            Text {
                anchors.centerIn: parent
                visible: grid.count === 0
                text: page.board.search.length > 0 ? qsTr("No sound has \"%1\" in its name.").arg(page.board.search)
                                                   : qsTr("Drop audio files here, or use Add sounds.")
                font.family: Theme.fontFamily
                font.pixelSize: Theme.fontBody
                color: Theme.textMuted
            }

            // Where a dragged sound would go.
            Rectangle {
                readonly property int columns: Math.max(1, Math.floor(grid.width / grid.cellWidth))
                readonly property bool atEnd: page.dropIndex > 0 && page.dropIndex === grid.count
                readonly property int tile: atEnd ? page.dropIndex - 1 : page.dropIndex
                objectName: "dropMarker"
                visible: page.dropIndex >= 0
                x: (tile % columns + (atEnd ? 1 : 0)) * grid.cellWidth - width / 2
                y: Math.floor(tile / columns) * grid.cellHeight - grid.contentY + 8
                width: 3
                height: grid.cellHeight - 16
                radius: 1.5
                color: Theme.accent
            }
            // Dragging near the edge scrolls to rows out of sight.
            Timer {
                readonly property real y: page.dragPoint.y - grid.mapToItem(page, 0, 0).y
                interval: 16
                repeat: true
                running: page.dragSlot >= 0 && page.dropIndex >= 0 && (y < 30 || y > grid.height - 30)
                onTriggered: grid.contentY = Math.max(0, Math.min(Math.max(0, grid.contentHeight - grid.height),
                                                                  grid.contentY + (y < 30 ? -6 : 6)))
            }

            DropArea {
                id: drop
                anchors.fill: parent
                keys: ["text/uri-list"]
                onDropped: event => {
                    page.board.importFiles(event.urls)
                    event.acceptProposedAction()
                }
                Rectangle {
                    anchors.fill: parent
                    visible: drop.containsDrag
                    radius: Theme.radius
                    color: Qt.rgba(1, 0.48, 0.35, 0.08)
                    border.width: 2
                    border.color: Theme.accent
                }
            }
        }

        SpeechPanel {
            Layout.fillWidth: true
            speech: page.app.speech
        }
    }

    Rectangle {
        visible: page.dragSlot >= 0
        x: page.dragPoint.x + 12
        y: page.dragPoint.y + 4
        z: 10
        width: dragLabel.implicitWidth + 20
        height: 28
        radius: Theme.radiusSmall
        color: Theme.surfaceRaised
        border.width: 1
        border.color: Theme.accent
        Text {
            id: dragLabel
            anchors.centerIn: parent
            text: page.dragSlot >= 0 ? page.board.soundDetails(page.dragSlot).name : ""
            font.family: Theme.fontFamily
            font.pixelSize: Theme.fontSmall
            color: Theme.textPrimary
        }
    }

    Popup {
        id: helpPopup
        objectName: "soundHelpPopup"
        modal: true
        focus: true
        anchors.centerIn: Overlay.overlay
        width: 460
        padding: 20
        background: Rectangle { radius: Theme.radius; color: Theme.surface; border.width: 1; border.color: Theme.border }
        contentItem: ColumnLayout {
            spacing: 12
            Text {
                text: qsTr("If others cannot hear your sounds")
                font.family: Theme.fontFamily
                font.pixelSize: Theme.fontHeading
                font.weight: Font.DemiBold
                color: Theme.textPrimary
            }
            Repeater {
                model: [
                    qsTr("Turn off noise suppression in the chat app. It keeps speech and removes everything else, so music and effects disappear or turn faint."),
                    qsTr("In Discord: User Settings, Voice & Video, Noise Suppression. Turn off Krisp, also shown as voice isolation."),
                    qsTr("To remove noise from your microphone, use Noise reduction on the Audio page. It cleans only your voice, never the sounds."),
                    qsTr("If one sound is too quiet, open its settings with the pencil. The level of all sounds is on the Audio page.")
                ]
                Text {
                    required property string modelData
                    Layout.fillWidth: true
                    text: modelData
                    wrapMode: Text.WordWrap
                    font.family: Theme.fontFamily
                    font.pixelSize: Theme.fontBody
                    color: Theme.textSecondary
                }
            }
            PageButton {
                Layout.alignment: Qt.AlignRight
                text: qsTr("Close")
                iconName: "check"
                onClicked: helpPopup.close()
            }
        }
    }

    FileDialog {
        id: fileDialog
        title: qsTr("Add sounds")
        fileMode: FileDialog.OpenFiles
        nameFilters: page.board.fileFilters
        onAccepted: page.board.importFiles(selectedFiles)
    }

    SoundEditor {
        id: editor
        soundboard: page.board
        hotkeys: page.app.hotkeys
    }

    Popup {
        id: renamePopup
        property int index: -1
        function openFor(i, name) {
            index = i
            renameField.text = name
            open()
            renameField.forceActiveFocus()
        }
        modal: true
        anchors.centerIn: Overlay.overlay
        width: 320
        padding: 16
        background: Rectangle { radius: Theme.radius; color: Theme.surface; border.width: 1; border.color: Theme.border }
        contentItem: ColumnLayout {
            spacing: 12
            Text {
                text: qsTr("Board name")
                font.family: Theme.fontFamily
                font.pixelSize: Theme.fontHeading
                font.weight: Font.DemiBold
                color: Theme.textPrimary
            }
            TextField {
                id: renameField
                Layout.fillWidth: true
                color: Theme.textPrimary
                onAccepted: {
                    page.board.renameBoard(renamePopup.index, text)
                    renamePopup.close()
                }
                background: Rectangle { implicitHeight: 34; radius: Theme.radiusSmall; color: Theme.surfaceRaised; border.width: 1; border.color: Theme.border }
            }
            RowLayout {
                PageButton {
                    text: qsTr("Delete board")
                    iconName: "trash"
                    enabled: page.board.boards.length > 1
                    onClicked: {
                        page.board.removeBoard(renamePopup.index)
                        renamePopup.close()
                    }
                }
                Item { Layout.fillWidth: true }
                PageButton {
                    text: qsTr("Save")
                    iconName: "check"
                    onClicked: {
                        page.board.renameBoard(renamePopup.index, renameField.text)
                        renamePopup.close()
                    }
                }
            }
        }
    }
}

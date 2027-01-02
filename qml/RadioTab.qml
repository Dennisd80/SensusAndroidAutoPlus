import QtQuick 2.0

// one of the lists of stations, on the page with the radio and on its bar: a word, with a line below the one that is chosen
Item {
    id: me
    property string label: ""
    property bool on: false
    property bool lined: on
    signal hit()
    opacity: enabled ? 1 : 0.45
    Rectangle { anchors.fill: parent; color: plane.ice.accent; opacity: area.pressed ? 0.18 : 0; Behavior on opacity { NumberAnimation { duration: 140 } } }
    Text { anchors.centerIn: parent; text: plane.tr(me.label); textFormat: Text.PlainText; color: me.on ? plane.ice.accent : plane.ice.soft; font.pixelSize: 26; font.bold: me.on }
    Rectangle { visible: me.lined; width: parent.width; height: 4; anchors.bottom: parent.bottom; color: plane.ice.accent }
    MouseArea { id: area; anchors.fill: parent; onClicked: me.hit() }
}

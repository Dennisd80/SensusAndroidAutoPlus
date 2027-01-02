import QtQuick 2.0

// a line in a card of settings: its name, and the values side by side, the one that is used filled
Item {
    id: me
    property string name: ""
    property variant values: []
    property variant texts: []
    property int now: 0
    property int at: 0
    signal picked(int value)
    function look() { for (var i = 0; i < values.length; i++) if (values[i] === now) at = i; }
    onNowChanged: look()
    onValuesChanged: look()
    height: 80
    property real high: Math.min(64, height - 3)    // in a low line they are lower, so that they do not lie over the next ones
    property real around: Math.min(12, (height - high + 8) / 2)
    Text { x: 24; height: parent.height; verticalAlignment: Text.AlignVCenter; text: plane.tr(me.name); color: plane.ink; font.pixelSize: 27 }
    Rectangle {
        id: frame
        property real part: (width - 8) / Math.max(1, me.values.length)
        anchors { right: parent.right; rightMargin: 16; verticalCenter: parent.verticalCenter }
        width: 480; height: me.high; radius: height / 2; color: plane.back
        Rectangle { x: 4 + me.at * frame.part; y: 4; width: frame.part; height: me.high - 8; radius: height / 2; color: plane.chosen; Behavior on x { NumberAnimation { duration: 140; easing.type: Easing.OutCubic } } }
        Repeater {
            model: me.values.length
            Item {
                x: 4 + index * frame.part; y: 4; width: frame.part; height: me.high - 8
                Rectangle { anchors.fill: parent; radius: height / 2; color: plane.overTonal; opacity: area.pressed ? 0.12 : 0 }
                Text { anchors.centerIn: parent; text: plane.tr(me.texts[index] || ""); color: index === me.at ? plane.overChosen : plane.soft; font.pixelSize: 24 }
                MouseArea { id: area; anchors.fill: parent; anchors.topMargin: -me.around; anchors.bottomMargin: -me.around; onClicked: me.picked(me.values[index]) }
            }
        }
    }
}

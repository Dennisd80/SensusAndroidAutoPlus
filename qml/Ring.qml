import QtQuick 2.0

// the app's logo in a ring that is split into seven parts, one for each step of the connection. They fill as it goes on, and when all are full
// the ring turns green: Android Auto comes
Item {
    id: me
    property real k: 1                             // how large: 1 is 420 points
    property int reached: 0                        // so many steps are done, 0 to 7
    property bool going: false                     // the next one is under way
    property bool failed: false
    property bool done: reached > 6
    property real filled: reached                  // the same, on its way there: steps that come at once still fill one after the other
    Behavior on filled { NumberAnimation { duration: 380; easing.type: Easing.OutCubic } }
    width: 420 * k; height: 420 * k

    Image {
        objectName: "ringLogo"
        anchors.centerIn: parent; width: 232 * me.k; height: width; smooth: true; source: "icons/logo.png"
        scale: me.done ? 1.06 : 1
        Behavior on scale { NumberAnimation { duration: 420; easing.type: Easing.OutBack } }
    }
    Repeater {
        model: 7
        Item {
            id: part
            anchors.fill: parent; rotation: index * 360 / 7
            property real lit: Math.max(0, Math.min(1, me.filled - index))
            property bool here: me.going && !me.failed && index === me.reached
            property bool broken: me.failed && index === Math.min(6, me.reached)
            Image { anchors.fill: parent; smooth: true; source: "icons/seg-off.png" }
            Image {                                // the one that is under way
                id: glow
                anchors.fill: parent; smooth: true; source: "icons/seg-on.png"; opacity: 0
                SequentialAnimation on opacity {
                    running: part.here && me.visible; loops: Animation.Infinite
                    onRunningChanged: { if (!running) glow.opacity = 0; }
                    NumberAnimation { from: 0; to: 0.6; duration: 700; easing.type: Easing.InOutQuad }
                    NumberAnimation { from: 0.6; to: 0; duration: 700; easing.type: Easing.InOutQuad }
                }
            }
            Image { anchors.fill: parent; smooth: true; source: "icons/seg-on.png"; opacity: me.done ? 0 : part.lit; Behavior on opacity { NumberAnimation { duration: 300 } } }
            Image { objectName: "ringDone" + index; anchors.fill: parent; smooth: true; source: "icons/seg-done.png"; opacity: me.done ? 1 : 0; Behavior on opacity { NumberAnimation { duration: 420 } } }
            Image { anchors.fill: parent; smooth: true; source: "icons/seg-bad.png"; visible: part.broken }
        }
    }
}

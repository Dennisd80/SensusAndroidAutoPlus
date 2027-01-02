import QtQuick 2.0

// a station's logo, or its first letter: that is there at once, and stays if there is no logo or it cannot be read. The pictures are read beside the drawing, which never waits for them
Item {
    id: me
    property string name: ""
    property bool large: false
    property bool wanted: true                 // false: nothing is held in memory
    property string file: wanted ? plane.logoFor(name) : ""
    property bool lettered: art.status !== Image.Ready
    property var tints: ["#8c1d2f", "#1f5f8b", "#2f6b3a", "#7a4a12", "#5b3390", "#0f6466", "#8a2f6b", "#4a5568"]
    function sum(s) { var n = 0; for (var i = 0; i < s.length; i++) n = (n * 31 + s.charCodeAt(i)) % 65521; return n; }
    width: large ? 150 : 52; height: width
    Rectangle {
        anchors.fill: parent; visible: me.lettered; radius: me.large ? 15 : 8; color: me.tints[me.sum(me.name) % me.tints.length]
        Text { anchors.centerIn: parent; text: me.name.charAt(0).toUpperCase(); textFormat: Text.PlainText; color: "white"; font.pixelSize: me.large ? 92 : 32; font.bold: true }
    }
    Image { id: art; anchors.fill: parent; asynchronous: true; source: me.file === "" ? "" : me.file.indexOf("/") >= 0 ? me.file : "logos/" + (me.large ? "l/" : "s/") + me.file + ".png" }
}

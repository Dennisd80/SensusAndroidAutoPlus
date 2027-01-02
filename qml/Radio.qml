import QtQuick 2.0

// the car's radio, large: what plays, two buttons, and the stations to choose from. The phone's picture waits behind it. Light by day and dark by night, as the phone's map is
Rectangle {
    id: me
    color: plane.ice.back
    property var rows: plane.radioRows === "" ? [] : plane.radioRows.split("\n")
    property int at: where()                       // what plays, in the list
    property bool saved: at >= 0 && rows[at].split("\t")[3] === "1"
    function where() { for (var i = 0; i < rows.length; i++) if (parseInt(rows[i]) === plane.radioNow) return i; return -1; }
    function show() { if (at >= 0 && at < 2) list.positionViewAtBeginning(); else if (at >= 0) list.positionViewAtIndex(at, GridView.Contain); }
    onVisibleChanged: { about.visible = false; if (visible) show(); }
    onRowsChanged: show()
    onAtChanged: show()
    MouseArea { anchors.fill: parent }             // nothing of it is for the phone

    Item {
        width: parent.width; height: 82
        Item {
            objectName: "radioMap"; width: 220; height: parent.height
            Rectangle { anchors.fill: parent; color: plane.ice.accent; opacity: back.pressed ? 0.18 : 0; Behavior on opacity { NumberAnimation { duration: 140 } } }
            Image { x: 28; anchors.verticalCenter: parent.verticalCenter; width: 32; height: 32; source: "icons/radio-back" + plane.ice.by }
            Text { x: 74; width: parent.width - x; anchors.verticalCenter: parent.verticalCenter; text: plane.tr("Map"); textFormat: Text.PlainText; elide: Text.ElideRight; color: plane.ice.accent; font.pixelSize: 26 }
            MouseArea { id: back; anchors.fill: parent; onClicked: plane.command(51, 0) }
        }
        Text { anchors.centerIn: parent; text: plane.tr("Radio"); textFormat: Text.PlainText; color: plane.ice.ink; font.pixelSize: 29; font.bold: true }
        Text { anchors { right: parent.right; rightMargin: 32; verticalCenter: parent.verticalCenter } text: "AA+"; textFormat: Text.PlainText; color: plane.ice.soft; font.pixelSize: 20; font.letterSpacing: 2 }
        Rectangle { width: parent.width; height: 1; anchors.bottom: parent.bottom; color: plane.ice.line }
    }
    StationArt { id: badge; objectName: "radioArt"; x: 30; y: 116; large: true; name: plane.radioName; wanted: me.visible }
    Column {
        anchors { left: badge.right; leftMargin: 28; right: parent.right; rightMargin: 28; verticalCenter: badge.verticalCenter }
        spacing: 4
        Text { objectName: "radioLine"; width: parent.width; text: plane.radioState === 3 ? plane.tr("The radio did not follow") : plane.radioLine; textFormat: Text.PlainText; elide: Text.ElideRight; color: plane.radioState === 3 ? plane.ice.wrong : plane.ice.accent; font.pixelSize: 21; font.bold: true; font.letterSpacing: 1 }
        Text { objectName: "radioName"; width: parent.width; text: plane.radioName; textFormat: Text.PlainText; elide: Text.ElideRight; color: plane.ice.ink; font.pixelSize: 44; font.bold: true }
        Text { objectName: "radioText"; visible: text !== ""; width: parent.width; text: plane.radioText; textFormat: Text.PlainText; wrapMode: Text.Wrap; maximumLineCount: 2; elide: Text.ElideRight; color: plane.ice.soft; font.pixelSize: 26 }
    }
    Repeater {
        model: ["previous", "next"]
        Rectangle {
            objectName: "radio_" + modelData; x: index ? me.width - 30 - width : 30; y: 300; width: (me.width - 60 - 128) / 2; height: 82; radius: 12; color: plane.ice.card
            Rectangle { anchors.fill: parent; radius: parent.radius; color: plane.ice.accent; opacity: way.pressed ? 0.24 : 0; Behavior on opacity { NumberAnimation { duration: 140 } } }
            Image { anchors.centerIn: parent; width: 32; height: 32; source: "icons/radio-" + modelData + plane.ice.by }
            MouseArea { id: way; anchors.fill: parent; onClicked: plane.command(46, index ? 1 : -1) }
        }
    }
    Image { objectName: "radioStar"; visible: me.at >= 0; anchors.horizontalCenter: parent.horizontalCenter; y: 321; width: 40; height: 40; source: "icons/radio-" + (me.saved ? "star" : "nostar") + plane.ice.by }      // whether it is among the favourites that the user has saved in the car: a sign and no button, as this program cannot change those
    Row {
        x: 30; y: 398; spacing: 14
        Repeater {
            model: ["FM", "DAB", "Favourites"]
            RadioTab { objectName: "radio_" + modelData; label: modelData; on: plane.stationList === index + 1; width: index === 2 ? 190 : 110; height: 84; enabled: (plane.stationLists & (1 << index)) !== 0; onHit: plane.command(49, index + 1) }
        }
    }
    RadioTab { objectName: "radioLogos"; x: me.width - 30 - width; y: 398; width: 130; height: 84; label: "Logos"; lined: false; on: plane.logosWanted === 1; onHit: about.visible = true }
    Rectangle { y: 482; width: parent.width; height: 1; color: plane.ice.line }
    GridView {
        id: list
        objectName: "radioList"; x: 30; y: 483; width: parent.width - 60 + 10; height: parent.height - y; clip: true; boundsBehavior: Flickable.StopAtBounds; cacheBuffer: 200
        cellWidth: Math.floor(width / 2); cellHeight: 86
        header: Item { width: 1; height: 16 }
        footer: Item { width: 1; height: 8 }
        model: me.rows
        delegate: Item {
            width: list.cellWidth; height: list.cellHeight
            property var part: modelData.split("\t")
            property bool on: index === me.at
            Rectangle {
                width: parent.width - 10; height: parent.height - 10; radius: 10; color: on ? plane.ice.chosen : plane.ice.card; border.width: on ? 1 : 0; border.color: plane.ice.accent
                Rectangle { anchors.fill: parent; radius: parent.radius; color: plane.ice.accent; opacity: pick.pressed ? 0.18 : 0; Behavior on opacity { NumberAnimation { duration: 140 } } }
                StationArt { id: art; x: 12; anchors.verticalCenter: parent.verticalCenter; name: part[1]; wanted: me.visible }
                Text { anchors { left: art.right; leftMargin: 12; right: aside.left; rightMargin: 8; verticalCenter: parent.verticalCenter } text: part[1]; textFormat: Text.PlainText; elide: Text.ElideRight; color: on ? plane.ice.accent : plane.ice.ink; font.pixelSize: 25; font.bold: on }
                Item {
                    id: aside
                    anchors { right: parent.right; rightMargin: 12; verticalCenter: parent.verticalCenter }
                    width: on ? 28 : hz.text === "" ? 0 : hz.width; height: 28
                    Image { visible: on; anchors.fill: parent; source: on ? "icons/radio-plays" + plane.ice.by : "" }
                    Text { id: hz; visible: !on; anchors.verticalCenter: parent.verticalCenter; text: part[2].indexOf("FM ") === 0 ? part[2].slice(3) : plane.stationList === 3 ? part[2] : ""; textFormat: Text.PlainText; color: plane.ice.soft; font.pixelSize: 20 }
                }
                MouseArea { id: pick; anchors.fill: parent; onClicked: plane.command(50, parseInt(part[0])) }
            }
        }
    }
    Rectangle {                                    // what the logos are, and the switch
        id: about
        objectName: "radioAbout"; visible: false; anchors.fill: parent; color: plane.ice.back
        MouseArea { anchors.fill: parent }
        Column {
            x: 40; y: 60; width: parent.width - 80; spacing: 28
            Text { text: plane.tr("Station logos"); textFormat: Text.PlainText; color: plane.ice.ink; font.pixelSize: 38; font.bold: true }
            Text { width: parent.width; wrapMode: Text.WordWrap; color: plane.ice.soft; font.pixelSize: 26; textFormat: Text.PlainText
                   text: plane.tr("The car fetches the logos once from the stations' own servers on the internet and keeps them. To find those servers it asks Google's public address book (dns.google) for the FM stations that it receives, by code and frequency. Google can tell from that roughly where the car is. A station without a logo keeps its letter.") }
            Text { objectName: "radioAboutState"; visible: text !== ""; width: parent.width; wrapMode: Text.WordWrap; color: plane.ice.accent; font.pixelSize: 26; textFormat: Text.PlainText
                   text: !plane.logosWanted ? "" : plane.logosState === 1 ? plane.tr("The logos are being fetched") : plane.logosState === 2 ? plane.tr("Not all logos are here yet. It is tried again.") : plane.logosHere.length > 1 ? plane.tr("The logos are here") : plane.logosState === 3 ? plane.tr("No logos were found") : "" }
            Row {
                spacing: 20
                RadioTab { objectName: "logosOn"; width: 200; height: 84; label: "Logos"; on: plane.logosWanted === 1; onHit: plane.command(52, 1) }
                RadioTab { objectName: "logosOff"; width: 200; height: 84; label: "Letters"; on: plane.logosWanted === 0; onHit: plane.command(52, 0) }
            }
        }
        Item {
            objectName: "logosBack"; x: 20; y: parent.height - 130; width: 300; height: 90
            Image { x: 20; anchors.verticalCenter: parent.verticalCenter; width: 32; height: 32; source: "icons/radio-back" + plane.ice.by }
            Text { x: 66; anchors.verticalCenter: parent.verticalCenter; text: plane.tr("Radio"); textFormat: Text.PlainText; color: plane.ice.accent; font.pixelSize: 26 }
            MouseArea { anchors.fill: parent; onClicked: about.visible = false }
        }
    }
}

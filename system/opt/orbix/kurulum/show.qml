import QtQuick 2.0;
import calamares.slideshow 1.0;

Presentation {
    id: presentation
    Slide {
        Image { id: bg; source: "slide1.png"; width: 560; height: 336; fillMode: Image.PreserveAspectFit; anchors.centerIn: parent }
        Text {
            anchors.horizontalCenter: bg.horizontalCenter; anchors.top: bg.bottom; anchors.topMargin: 12
            text: "ORBIX kuruluyor. Birkaç dakika sürer, bilgisayarı kapatma."
            font.pixelSize: 15; width: 600; horizontalAlignment: Text.Center; wrapMode: Text.WordWrap
        }
    }
}

import QtQuick 2.0;
import calamares.slideshow 1.0;

Presentation {
    id: presentation
    Slide {
        Image { id: bg; source: "slide1.png"; width: 560; height: 336; fillMode: Image.PreserveAspectFit; anchors.centerIn: parent }
        Text {
            anchors.horizontalCenter: bg.horizontalCenter; anchors.top: bg.bottom; anchors.topMargin: 12
            text: ({ tr: "ORBIX kuruluyor. Birkaç dakika sürer, bilgisayarı kapatma.", de: "ORBIX wird installiert. Das dauert einige Minuten, bitte nicht ausschalten.", fr: "Installation d’ORBIX. Quelques minutes, n’éteignez pas l’ordinateur.", es: "Instalando ORBIX. Tardará unos minutos, no apagues el equipo." })[Qt.uiLanguage.substring(0, 2)] || "Installing ORBIX. This takes a few minutes, please keep the computer on."
            font.pixelSize: 15; width: 600; horizontalAlignment: Text.Center; wrapMode: Text.WordWrap
        }
    }
}

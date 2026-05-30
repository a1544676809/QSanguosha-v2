import QtQuick
import QtQml

Image {
	id: gamestartImg

    property var parentCloseEffect: null
	function closeEffect() {
		if (parentCloseEffect) {
			parentCloseEffect();
		} else {
			if (typeof qmlLoader !== 'undefined') {
				qmlLoader.closeFromQml();
			}
		}
	}

    property int currentImage: 0
    source: "../image/animate/util/gamestart/" + currentImage + ".png"
    x: -sceneWidth / 11
    y: -sceneHeight / 11
	scale: 0.6
	z: 11
    NumberAnimation on currentImage {
        id: gamestartAnim
	    running: false
		to: 21
		duration: 1500
        onStopped: {
			gamestartImg.closeEffect();
        }
    }
    Component.onCompleted: {
        gamestartAnim.start()
    }
}

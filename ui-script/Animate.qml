import QtQuick
import QtQml

Item {
	id: animate
	property var parentCloseEffect: null
	function closeEffect() {
		if (parentCloseEffect) {
			parentCloseEffect();
		} else {
			// 备用方法（如果父级函数不可用）
			if (typeof qmlLoader !== 'undefined') {
				qmlLoader.closeFromQml();
			}
		}
	}
    Rectangle {
        id: mask
        x: 0
        width: parent.width
        height: 180
        y: parent.height * 0.6
        color: "black"
        anchors.right: parent.right
        anchors.rightMargin: 0
        opacity: 0
        z: 0
    }
	// 定时自动关闭
	Timer {
		id: autoCloseTimer
		interval: 3500
		running: true
		onTriggered: {
			animate.closeEffect();
		}
	}
    Image {
        id: heroPic
        x: sceneWidth
        y: parent.height*0.17
        fillMode: Image.PreserveAspectFit
        source: "../" + hero.split(":")[1]
        scale: 0.7
        z: 3
    }
    Rectangle {
        id: heroPicBg
        color: "transparent"
        x: parent.width*0.25
        y: parent.height*0.2
        opacity: 0
        Image {
            fillMode: Image.PreserveAspectFit
            source: "../" + hero.split(":")[1]
			scale: 2
            opacity: 0.5
			z: 1
        }
        Image {
            fillMode: Image.PreserveAspectFit
            source: "../image/animate/util/bluemask.png"
			scale: 2
            opacity: 0.5
			z: 2
        }
    }
/*
    FontLoader {
        id: bwk
        source: "../font/FZBWKSK.TTF"
    }
*/
    Text {
        id: a_text
        color: "white"
        text: skill
		font {
			family: "隶书"
			pixelSize: sceneWidth
		}
        opacity: 0
		styleColor: "black"  // 添加轮廓颜色
        x: parent.width*0.5
        y: parent.height*0.66
        z: 4
    }
    ParallelAnimation {
        id: step1
        running: false
        PropertyAnimation {
            target: heroPic
            property: "x"
            to: sceneWidth / 4
            duration: 800
            easing.type: Easing.OutQuad
			easing.amplitude: 3
        }
        PropertyAnimation{
            target: mask
            property: "opacity"
            to: 0.6
            duration: 600
        }
		onStopped:  step2.start()  // 改为标准信号名
    }
    SequentialAnimation {
        id: step2
		onStopped: root.closeEffect()  // 使用统一的关闭方法
        ParallelAnimation {
			PropertyAnimation {
                target: heroPicBg
                property: "opacity"
                to: 1
                duration: 800
				easing.amplitude: 3
				easing.type: Easing.OutQuad
            }
            PropertyAnimation {
                target: a_text
                property: "opacity"
                to: 1.0
                duration: 800
            }
            PropertyAnimation {
                target: a_text
                property: "font.pixelSize"
                to: sceneWidth / 14
                duration: 800
            }
        }
        PauseAnimation { duration: 2500 }
    }
    Component.onCompleted: {
        step1.start()
    }
}
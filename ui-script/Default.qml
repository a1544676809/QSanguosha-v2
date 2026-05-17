import QtQuick 2.4

Item {
    id: root
    // 接收父级传递的关闭函数
    property var parentCloseEffect: null
	// 简化的关闭函数 - 直接调用父级的关闭函数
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
	// 定时自动关闭
	Timer {
		id: d_timer
		interval: 4500
		running: true
		onTriggered: {
			console.log("Default.qml: 定时关闭");
			root.closeEffect();
		}
	}
	// 方式2：点击关闭（示例，可以启用）
	/*
	MouseArea {
		anchors.fill: parent
		onClicked: {
			console.log("Default.qml 点击关闭");
			root.closeEffect();
		}
	}
	*/
	// 方式3：动画完成后关闭（示例）
	/*
	SequentialAnimation {
		id: effectAnimation
		running: true

		// 这里可以放各种动画
		PauseAnimation { duration: 3000 }

		onFinished: {
			console.log("Default.qml 动画完成关闭");
			root.closeEffect();
		}
	}
	*/
	Rectangle {
		id: mask
		x: 0
		width: parent.width
		height: 180
		y: parent.height * 0.5
		color: "black"
		opacity: 0
		z: 0
	}
	Image {
		id: heroPic
        x: sceneWidth
        y: sceneHeight/3
        fillMode: Image.PreserveAspectFit
        source: "../"+hero
        opacity: 0.6
		scale: 0.8
		z: 1
	}
	Rectangle {
		id: heroPicBg
		color: "transparent"
		x: parent.width * 0.27
		y: parent.height * 0.24
		opacity: 0
		z: 2
		Image {
			y: heroPicBg.y / 3
			fillMode: Image.PreserveAspectFit
			source: "../"+hero
			scale: 1.4
		}
		Image {
			x: heroPicBg.x * -0.23
			fillMode: Image.PreserveAspectFit
			source: "../image/fullskin/generals/broadcast.png"
			scale: 1.35
		}
	}
	Text {
        id: d_text
		color: "white"
		text: skill
        font {
            family: "隶书"
            pixelSize: sceneWidth
        }
		styleColor: "black"  // 添加轮廓颜色
		opacity: 0
		x: parent.width * 0.45
		y: parent.height * 0.54
		z: 3
	}
/*
	Text {
		id: d_text
		color: "white"
		text: skill
		font {
			family: "隶书"
			pixelSize: 900
		}
		style: Text.Outline
		styleColor: "black"
		opacity: 0
		x: parent.width * 0.45
		y: parent.height * 0.54 - 20
		z: 3
		// 直接在父Text内添加子文本
		Text {
			id: subText
			color: "white"
			text: heroName  // 或绑定新变量如subSkill
			font {
				family: "隶书"
				pixelSize: 600  // 更小的字号
			}
			style: Text.Outline
			styleColor: "black"
			opacity: 0
			anchors.top: parent.bottom  // 自动继承父级位置
			anchors.topMargin: 20  // 间距控制
		}
	}
*/
	ParallelAnimation {
		id: step1
		running: false
		PropertyAnimation {
			target: heroPic
			property: "x"
			to: sceneWidth/4
			duration: 800
			easing.type: Easing.OutQuad
			easing.amplitude: 3  // 改为标准属性名
		}
		PropertyAnimation {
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
				easing.type: Easing.OutQuad
				easing.amplitude: 3
			}
			PropertyAnimation {
				target: d_text
				property: "opacity"
				to: 1.0
				duration: 800
			}
			PropertyAnimation {
				target: d_text
				property: "font.pixelSize"
				to: sceneWidth/14
				duration: 800
			}/*
			PropertyAnimation {
				target: subText
				property: "opacity"
				to: 1.0
				duration: 800
			}
			PropertyAnimation {
				target: subText
				property: "font.pixelSize"
				from: 200  // 可选缩放效果
				to: 60
				duration: 800
			}*/
		}
		PauseAnimation { duration: 2500 }
	}
	Component.onCompleted: step1.start()
}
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
	// 技能名背后的深色横条
	Rectangle {
		id: mask
		x: 0
		width: parent.width
		height: parent.height * 0.22
		y: parent.height * 0.42
		color: "black"
		opacity: 0
		z: 0
	}
	// 嵌进描金相框的立绘 —— 立绘填进相框镂空区,相框压在上层。
	// 整体尺寸、内部立绘都按 parent(特效视口)比例算,任意分辨率下不再错位。
	Item {
		id: heroPicBg
		// 相框整体高度取视口高度的 0.50,宽度按 broadcast.png 原始比例 485:454
		height: parent.height * 0.50
		width: height * 485 / 454
		// 居中偏左、垂直略偏下:避开顶部一排武将头像,技能名留在右侧
		x: parent.width * 0.32 - width / 2
		y: parent.height * 0.52 - height / 2
		opacity: 0
		z: 2
		// 立绘:嵌入 broadcast.png 的镂空区。下面四个比例由扫描 broadcast.png
		// 像素得出(镂空区 x=120 y=75 251x293,相对 485x454 画布)。
		Image {
			x: parent.width * 0.2474
			y: parent.height * 0.1652
			width: parent.width * 0.5175
			height: parent.height * 0.6454
			fillMode: Image.PreserveAspectCrop
			clip: true
			source: "../" + hero
		}
		// 描金相框压在立绘之上
		Image {
			anchors.fill: parent
			fillMode: Image.Stretch
			source: "../image/fullskin/generals/broadcast.png"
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
		x: parent.width * 0.52
		y: parent.height * 0.45
		z: 3
	}
	// 横条淡入
	ParallelAnimation {
		id: step1
		running: false
		PropertyAnimation {
			target: mask
			property: "opacity"
			to: 0.6
			duration: 600
		}
		onStopped: step2.start()
	}
	// 相框立绘 + 技能名淡入
	SequentialAnimation {
		id: step2
		onStopped: root.closeEffect()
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
			}
		}
		PauseAnimation { duration: 2500 }
	}
	Component.onCompleted: step1.start()
}

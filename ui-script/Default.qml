// Qt6 + Loader 子 QML 的若干雷:Component.onCompleted 不可用、Easing.X 引用不到、
// import 必须无版本号。详见 docs/specs/2026-05-27-qt6-flash-and-qml-fixes.md。
import QtQuick
import QtQml

Item {
	id: root
	property var parentCloseEffect: null
	function closeEffect() {
		if (parentCloseEffect) {
			parentCloseEffect();
		} else if (typeof qmlLoader !== 'undefined') {
			qmlLoader.closeFromQml();
		}
	}
	// 替代 Component.onCompleted: step1.start() —— Qt6 + Loader 子 QML 不认 Component。
	Timer {
		interval: 0
		running: true
		repeat: false
		onTriggered: step1.start()
	}
	// 定时兜底关闭
	Timer {
		id: d_timer
		interval: 4500
		running: true
		onTriggered: root.closeEffect()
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
	// 入场:从左侧屏外滑入到目标位置;退场:再继续往左飞出(对称设计)。
	property real heroPicTargetX: width * 0.32 - heroPicBg.width / 2
	property real heroPicEnterX: -heroPicBg.width
	Item {
		id: heroPicBg
		// 相框整体高度取视口高度的 0.50,宽度按 broadcast.png 原始比例 485:454
		height: parent.height * 0.50
		width: height * 485 / 454
		x: root.heroPicEnterX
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
	// 技能名:入场从右侧屏外滑入,退场往右飞出。字号固定 = sceneWidth/14。
	property real dTextTargetX: width * 0.52
	property real dTextEnterX: width
	Text {
		id: d_text
		color: "white"
		text: skill
		font {
			family: "隶书"
			pixelSize: sceneWidth / 14
		}
		styleColor: "black"
		opacity: 0
		x: root.dTextEnterX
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
	// 退场目标:复用入场起点(立绘左外、技能名右外),完全对称
	property real heroPicExitX: heroPicEnterX
	property real dTextExitX: dTextEnterX
	// 相框立绘 + 技能名淡入 → 停留 → 飞散退场
	SequentialAnimation {
		id: step2
		onStopped: root.closeEffect()
		// 入场:立绘左→中、技能名右→中,跟退场反向对称
		ParallelAnimation {
			// easing.type 用字符串而不是 Easing.OutQuad —— Qt6 + Loader 子 QML
			// 里 Easing 命名空间引用不到(ReferenceError)。
			PropertyAnimation {
				target: heroPicBg
				property: "x"
				to: root.heroPicTargetX
				duration: 800
				easing.type: "OutQuad"
			}
			PropertyAnimation {
				target: heroPicBg
				property: "opacity"
				to: 1
				duration: 800
				easing.type: "OutQuad"
			}
			PropertyAnimation {
				target: d_text
				property: "x"
				to: root.dTextTargetX
				duration: 800
				easing.type: "OutQuad"
			}
			PropertyAnimation {
				target: d_text
				property: "opacity"
				to: 1.0
				duration: 800
			}
		}
		PauseAnimation { duration: 2000 }
		// 退场:立绘左飞 + 技能名右飞 + 横条淡出,500ms 同步进行
		ParallelAnimation {
			PropertyAnimation {
				target: heroPicBg
				property: "x"
				to: root.heroPicExitX
				duration: 500
				easing.type: "InQuad"
			}
			PropertyAnimation {
				target: heroPicBg
				property: "opacity"
				to: 0
				duration: 500
			}
			PropertyAnimation {
				target: d_text
				property: "x"
				to: root.dTextExitX
				duration: 500
				easing.type: "InQuad"
			}
			PropertyAnimation {
				target: d_text
				property: "opacity"
				to: 0
				duration: 500
			}
			PropertyAnimation {
				target: mask
				property: "opacity"
				to: 0
				duration: 500
			}
		}
	}
}

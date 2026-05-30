import QtQuick
import QtQml
//import QtQuick.Controls 1.3
//import QtGraphicalEffects 1.0

Item {
    id: animationRoot
    // 全局关闭函数 - 所有子QML都可以调用
    function closeEffect() {
        if (typeof qmlLoader !== 'undefined') {
            qmlLoader.closeFromQml();
        } else {
            animationRoot.animationCompleted();
        }
    }
    // 特效完成信号
    signal animationCompleted()
    // 主加载器容器
    Loader {
        id: mainLoader
        anchors.fill: parent
        focus: true
		onLoaded: {
			item.focus = true
			item.enabled = false
			item.forceActiveFocus()
			// 将关闭函数传递给子QML
			if (item) {
				item.parentCloseEffect = animationRoot.closeEffect;
			}
		}
        source: {
            if (!hero) return "";
            const parts = hero.split(":");
            return parts.length === 1 ? "Default.qml" : parts[0] + ".qml";
        }
    }
}
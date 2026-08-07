#include "skin-bank.h"
//#include "json.h"
//#include "protocol.h"
#include "ui-utils.h"
#include "engine.h"
//#include "settings.h"
#include "serverinfostruct.h"
#include "settings.h"
#include "vfs.h"
//#include "general.h"
#include <QGuiApplication>
#include <QFontDatabase>
#include <QScreen>
#include <QDir>

using namespace JsonUtils;

int getUITextSupersample()
{
	static int factor = -1;
	if (factor < 0) {
		int configured = Config.value("UITextSupersample", 0).toInt();
		if (configured > 0) {
			factor = qBound(1, configured, 3);
		} else {
			int screenWidth = 1920;
			qreal osDpr = 1.0;
			if (QGuiApplication::primaryScreen() != nullptr) {
				screenWidth = QGuiApplication::primaryScreen()->geometry().width();
				osDpr = QGuiApplication::primaryScreen()->devicePixelRatio();
			}
			// Qt6 把 OS DPR(Windows 显示缩放 150% 等)与 worldTransform 分离 ——
			// screenWidth.geometry() 拿到的是逻辑像素,1080p+150% 屏只有 720 逻辑宽,
			// 旧公式算出 1 倍超采样,装备/photo 上的位图按逻辑像素渲后再被 OS 拉伸 1.5x
			// → 糊。物理像素 = 逻辑像素 × dpr,按物理像素估超采样才与终端设备对齐。
			// 并保底 ceil(dpr),即使物理宽不大也要够覆盖 OS 缩放。
			const qreal physWidth = screenWidth * osDpr;
			const int byPhys = (int)qRound(physWidth / 1280.0);
			factor = qBound(1, qMax((int)qCeil(osDpr), byPhys), 3);
		}
	}
	return factor;
}

const char *IQSanComponentSkin::S_SKIN_KEY_DEFAULT = "default";
const char *IQSanComponentSkin::S_SKIN_KEY_DEFAULT_SECOND = "default2";
const char *QSanRoomSkin::S_SKIN_KEY_PHOTO = "photo";
const char *QSanRoomSkin::S_SKIN_KEY_ROOM = "room";
const char *QSanRoomSkin::S_SKIN_KEY_TABLE_BG = "tableBg";
const char *QSanRoomSkin::S_SKIN_KEY_COMMON = "common";
const char *QSanRoomSkin::S_SKIN_KEY_DASHBOARD = "dashboard";

// buttons
const char *QSanRoomSkin::S_SKIN_KEY_BUTTON = "button-%1";
const char *QSanRoomSkin::S_SKIN_KEY_DASHBOARD_BUTTON_SET_BG = "dashboardButtonSetBg";
const char *QSanRoomSkin::S_SKIN_KEY_BUTTON_SKILL = "skill";

// player container
const char *QSanRoomSkin::S_SKIN_KEY_EQUIP_ICON = "%1Equip-%2";
const char *QSanRoomSkin::S_SKIN_KEY_MAINFRAME = "%1MainFrame";
const char *QSanRoomSkin::S_SKIN_KEY_LEFTFRAME = "%1LeftFrame";
const char *QSanRoomSkin::S_SKIN_KEY_RIGHTFRAME = "%1RightFrame";
const char *QSanRoomSkin::S_SKIN_KEY_MIDDLEFRAME = "%1MiddleFrame";
const char *QSanRoomSkin::S_SKIN_KEY_HANDCARDNUM = "%1HandCardNum-%2";
const char *QSanRoomSkin::S_SKIN_KEY_FACETURNEDMASK = "%1FaceTurnedMask";
const char *QSanRoomSkin::S_SKIN_KEY_BLANK_GENERAL = "%1BlankGeneral";
const char *QSanRoomSkin::S_SKIN_KEY_EXTRA_SKILL_BG = "%1ExtraSkillBg";
const char *QSanRoomSkin::S_SKIN_KEY_CHAIN = "%1Chain";
const char *QSanRoomSkin::S_SKIN_KEY_PHASE = "%1Phase%2";
const char *QSanRoomSkin::S_SKIN_KEY_SELECTED_FRAME = "%1FrameWhenSelected";
const char *QSanRoomSkin::S_SKIN_KEY_FOCUS_FRAME = "%1FocusFrame%2";
const char *QSanRoomSkin::S_SKIN_KEY_KINGDOM_ICON = "kingdomIcon-%1";
const char *QSanRoomSkin::S_SKIN_KEY_KINGDOM_COLOR_MASK = "kingdomColorMask-%1";
const char *QSanRoomSkin::S_SKIN_KEY_DASHBOARD_KINGDOM_COLOR_MASK = "dashboardKingdomColorMask-%1";
const char *QSanRoomSkin::S_SKIN_KEY_VOTES_NUMBER = "votesNum-%1";
const char *QSanRoomSkin::S_SKIN_KEY_SAVE_ME_ICON = "saveMe";
const char *QSanRoomSkin::S_SKIN_KEY_ACTIONED_ICON = "playerActioned";
const char *QSanRoomSkin::S_SKIN_KEY_HAND_CARD_BACK = "handCardBack";
const char *QSanRoomSkin::S_SKIN_KEY_HAND_CARD_SUIT = "handCardSuit-%1";
const char *QSanRoomSkin::S_SKIN_KEY_HAND_CARD_YINGBIAN = "handCardYingbian-%1";
const char *QSanRoomSkin::S_SKIN_KEY_JUDGE_CARD_ICON = "judgeCardIcon-%1";
const char *QSanRoomSkin::S_SKIN_KEY_HAND_CARD_FRAME = "handCardFrame-%1";
const char *QSanRoomSkin::S_SKIN_KEY_HAND_CARD_MAIN_PHOTO = "handCardMainPhoto-%1";
const char *QSanRoomSkin::S_SKIN_KEY_HAND_CARD_NUMBER_BLACK = "handCardNumber-black-%1";
const char *QSanRoomSkin::S_SKIN_KEY_HAND_CARD_NUMBER_RED = "handCardNumber-red-%1";
const char *QSanRoomSkin::S_SKIN_KEY_PLAYER_AUDIO_EFFECT = "playerAudioEffect-%1-%2";
const char *QSanRoomSkin::S_SKIN_KEY_SYSTEM_AUDIO_EFFECT = "systemAudioEffect-%1";
const char *QSanRoomSkin::S_SKIN_KEY_PLAYER_GENERAL_ICON = "playerGeneralIcon-%2-%1";
const char *QSanRoomSkin::S_SKIN_KEY_MAGATAMAS_BG = "magatamasBg%1";
const char *QSanRoomSkin::S_SKIN_KEY_MAGATAMAS = "magatamas%1";
const char *QSanRoomSkin::S_SKIN_KEY_PROGRESS_BAR_IMAGE = "progressBar";
const char *QSanRoomSkin::S_SKIN_KEY_GENERAL_CIRCLE_IMAGE = "generalCircleImage-%1";
const char *QSanRoomSkin::S_SKIN_KEY_GENERAL_CIRCLE_MASK = "generalCircleMask-%1";

// Animations
const char *QSanRoomSkin::S_SKIN_KEY_ANIMATIONS = "preloads";

QSanSkinFactory *QSanSkinFactory::_sm_singleton = nullptr;
QHash<QString, int *> IQSanComponentSkin::QSanSimpleTextFont::_m_fontBank;

IQSanComponentSkin::QSanSimpleTextFont::QSanSimpleTextFont()
	: m_fontFace(nullptr)
	, m_fontSize(0, 0)
	, m_spacing(0)
	, m_weight(0)
	, m_color(0, 0, 0, 0)
	, m_vertical(false)
{
	// 与旧 memset(this, 0) 等价但合法:QSize/QColor 是非平凡类型,memset
	// 会强制清零它们的内部状态(GCC -Wclass-memaccess 警告 UB)。
}

QString androidResolveFontFamily(const QStringList &preferredNames)
{
#ifdef ANDROID
	// 1) 已注册字体:精确 → 包含匹配
	foreach (const QString &name, preferredNames) {
		foreach (const QString &f, QFontDatabase::families())
			if (QString::compare(f, name, Qt::CaseInsensitive) == 0)
				return f;
	}
	foreach (const QString &name, preferredNames) {
		foreach (const QString &f, QFontDatabase::families())
			if (f.contains(name, Qt::CaseInsensitive))
				return f;
	}
	// 2) 别名 → 打包 ttf。字体内部 family 名可能与文件名/皮肤名不一致
	//    (simli.ttf 内部 family 是 LiSu 而非 SimLi/隶书),按别名映射加载
	//    即可拿到可用 family。addApplicationFont 重复加载同一文件返回同一 id。
	static const QHash<QString, QString> aliasMap = {
		{ "SimLi", "simli.ttf" }, { "LiSu", "simli.ttf" },
		{ "隶书", "simli.ttf" },  { "华文隶书", "simli.ttf" },
		{ "KaiTi", "simkai.ttf" }, { "楷体", "simkai.ttf" },
		{ "SimSun", "simsun.ttf" }, { "宋体", "simsun.ttf" },
	};
	foreach (const QString &name, preferredNames) {
		auto it = aliasMap.constFind(name);
		if (it == aliasMap.constEnd())
			continue;
		int id = QFontDatabase::addApplicationFont(VFS::resolveOrSelf(QString("font/%1").arg(it.value())));
		if (id != -1) {
			QStringList fams = QFontDatabase::applicationFontFamilies(id);
			if (!fams.isEmpty())
				return fams.first();
		}
	}
	// 3) 兜底:font/ 目录里与名字大小写不敏感匹配的 ttf(如 "SimLi"→simli.ttf)
	foreach (const QString &file, VFS::instance()->fileNames("font", QStringList() << "*.ttf")) {
		QString base = file.left(file.length() - 4);
		foreach (const QString &name, preferredNames) {
			if (QString::compare(base, name, Qt::CaseInsensitive) != 0)
				continue;
			int id = QFontDatabase::addApplicationFont(VFS::resolveOrSelf("font/" + file));
			if (id != -1) {
				QStringList fams = QFontDatabase::applicationFontFamilies(id);
				if (!fams.isEmpty())
					return fams.first();
			}
		}
	}
#endif
	return QString();
}

bool IQSanComponentSkin::QSanSimpleTextFont::tryParse(const QVariant &args)
{
	JsonArray arg = args.value<JsonArray>();
	if (arg.size() < 4)
		return false;
	m_vertical = false;
	QString fontPath = arg[0].toString();
	if (fontPath.startsWith("@")) {
		m_vertical = true;
		fontPath.remove(0, 1);
	}
	if (_m_fontBank.contains(fontPath))
		m_fontFace = _m_fontBank[fontPath];
	else {
#ifndef ANDROID
		m_fontFace = QSanUiUtils::QSanFreeTypeFont::loadFont(fontPath);
		_m_fontBank[fontPath] = m_fontFace;
#else
		m_fontFace = nullptr;
		_m_fontBank[fontPath] = nullptr;
#endif
	}
#ifdef ANDROID
	// Android 上不用 freetype,改由 Qt 渲染文字,但必须保留皮肤指定的
	// family 名(simli 隶书、msyh 雅黑等),否则武将名/技能名全部退回
	// 默认系统字体。统一走 androidResolveFontFamily:精确/包含匹配已注册
	// 字体 → 别名映射加载打包 ttf(如 SimLi→simli.ttf,内部 family 是 LiSu)
	// → font/ 目录大小写不敏感文件名匹配。
	m_androidFontFamily = androidResolveFontFamily(QStringList() << fontPath);
	// 皮肤字体在 Android 上不可用时,退回含中文字形的系统字体,避免 Qt
	// fallback 到唯一注册的 simli(隶书)让 UI 文字全变隶书。
	if (m_androidFontFamily.isEmpty()) {
		QString ui_family = QGuiApplication::font().family();
		foreach (const QString &f, QFontDatabase::families()) {
			if (f.contains("Noto Sans CJK") || f.contains("Noto Serif CJK")
					|| f.contains("Droid Sans Fallback")) {
				ui_family = f;
				break;
			}
		}
		m_androidFontFamily = ui_family;
	}
#endif
	if (JsonUtils::isNumber(arg[1])) {
		int size = arg[1].toInt();
		m_fontSize.setWidth(size);
		m_fontSize.setHeight(size);
		m_spacing = 0;
	} else {
		JsonArray arg1 = arg[1].value<JsonArray>();
		m_fontSize.setWidth(arg1[0].toInt());
		m_fontSize.setHeight(arg1[1].toInt());
		m_spacing = arg1[2].toInt();
	}
	m_weight = arg[2].toInt();
	JsonUtils::tryParse(arg[3], m_color);
	return true;
}

bool IQSanComponentSkin::QSanShadowTextFont::tryParse(const QVariant &arg)
{
	if (!arg.isValid() || !JsonUtils::isArray(arg)) return false;
	JsonArray args = arg.value<JsonArray>();
	if (args.size() < 4) return false;
	if (!QSanSimpleTextFont::tryParse(arg)) return false;
	if (args.size() >= 8) {
		m_shadowRadius = args[4].toInt();
		m_shadowDecadeFactor = args[5].toDouble();
		JsonUtils::tryParse(args[6], m_shadowOffset);

		JsonArray color = args[7].value<JsonArray>();
		m_shadowColor = QColor(color[0].toInt(), color[1].toInt(), color[2].toInt(), color[3].toInt());
	} else {
		m_shadowRadius = -1;
	}
	return true;
}

bool IQSanComponentSkin::isImageKeyDefined(const QString &key) const
{
	const QVariant &val = _m_imageConfig[key];
	return JsonUtils::isArray(val) || JsonUtils::isString(val);
}

void IQSanComponentSkin::QSanSimpleTextFont::paintText(QPainter *painter, QRect pos, Qt::Alignment align,
	const QString &text) const
{
	if (pos.width() <= 0 || pos.height() <= 0 || m_fontSize.width() <= 0 || m_fontSize.height() <= 0) return;
#ifndef ANDROID
	QSize actualSize = m_fontSize;
	if ((align & Qt::TextWrapAnywhere) && !m_vertical)
		QSanUiUtils::QSanFreeTypeFont::paintQStringMultiLine(painter, text, m_fontFace, m_color,
		actualSize, m_spacing, pos, align);
	else
		QSanUiUtils::QSanFreeTypeFont::paintQString(painter, text, m_fontFace, m_color,
		actualSize, m_spacing, m_weight, pos,
		m_vertical ? Qt::Vertical : Qt::Horizontal, align);
#else
	// Android: Use Qt's built-in text rendering with vertical text support
	painter->setPen(m_color);
	QFont font;
	if (!m_androidFontFamily.isEmpty())
		font.setFamily(m_androidFontFamily);
	font.setPixelSize(m_fontSize.height());
	painter->setFont(font);

	if (m_vertical && text.length() > 1) {
		// Vertical text. 复刻 freetype 版 paintQString(ui-utils.cpp) 的垂直布局:
		// 1) AlignJustify:逐字均分填满整块高度(上下两端对齐);
		// 2) hAlign/vAlign 缺省默认居中(Qt drawText 缺省是 AlignTop/AlignLeft)。
		QFontMetrics fm(font);
		const int len = text.length();
		int charHeight = fm.height();
		if (charHeight <= 0)
			charHeight = m_fontSize.height();

		int startX = pos.x();
		Qt::Alignment hAlign = align & Qt::AlignHorizontal_Mask;
		int charW = fm.horizontalAdvance(text.at(0));
		// 复刻 freetype 版竖排:整列按 hAlign 定位、字形居中于字号格宽
		// m_fontSize.width() 内(fontSize.width() - bitmap.width)/2,而不是用
		// 实际字宽 charW 直接定位 —— Android 回退字体/非正方字号时两者不等,
		// 直接按 charW 定位会让整列偏离。
		// 注意:Qt6 的 AlignHorizontal_Mask 含 AlignJustify,AlignLeft|AlignJustify
		// 掩码后 hAlign 非单一对齐位,必须用位与(&)判断,不能 == 相等比较。
		int stepW = m_fontSize.width();
		if (stepW <= 0) stepW = charW;
		if (hAlign & Qt::AlignRight)
			startX = pos.x() + pos.width() - stepW - m_spacing;
		else if (hAlign & Qt::AlignHCenter)
			startX = pos.x() + (pos.width() - stepW) / 2;
		else
			startX = pos.x() + m_spacing;
		startX += (stepW - charW) / 2;
		if (startX < pos.x()) startX = pos.x();

		int totalHeight = charHeight * len;
		if (align & Qt::AlignJustify)
			totalHeight = pos.height();
		int startY = pos.y();
		Qt::Alignment vAlign = align & Qt::AlignVertical_Mask;
		if (vAlign == Qt::AlignTop)
			startY = pos.y() + m_spacing;
		else if (vAlign == Qt::AlignBottom)
			startY = pos.y() + pos.height() - totalHeight - m_spacing;
		else
			startY = pos.y() + (pos.height() - totalHeight) / 2;
		if (startY < pos.y()) startY = pos.y();

		// Draw each character vertically
		for (int i = 0; i < len; i++) {
			QChar ch = text.at(i);
			int charY;
			if (align & Qt::AlignJustify) {
				int ystep = pos.height() / len;
				if (ystep <= 0) return;
				charY = startY + i * ystep + (ystep - charHeight) / 2;
			} else {
				charY = startY + i * charHeight;
			}
			painter->drawText(startX, charY + fm.ascent(), QString(ch));
		}
	} else {
		// Horizontal text. 复刻 freetype 版 paintQString(ui-utils.cpp) 的布局:
		// 1) 两端对齐(AlignJustify):逐字均分填满整块宽度(Qt drawText 不支持);
		// 2) 垂直定位以 fontSize.height() 为文本块高、baseline 落在块底,
		//    hAlign/vAlign 缺省时默认垂直居中 —— Qt drawText 缺省是 AlignTop
		//    且按 line box 定位,直接用它渲染名字会整体偏上。
		QFontMetrics fm(font);
		const int len = text.length();
		if (len == 0) return;

		int blockH = m_fontSize.height();
		if (blockH > pos.height())
			blockH = pos.height();
		if (blockH <= 0) return;

		int ystart = pos.y();
		Qt::Alignment vAlign = align & Qt::AlignVertical_Mask;
		if (vAlign == Qt::AlignBottom)
			ystart = pos.y() + pos.height() - m_spacing - blockH;
		else if (vAlign == Qt::AlignVCenter)
			ystart = pos.y() + (pos.height() - blockH) / 2;
		else if (vAlign == Qt::AlignTop)
			ystart = pos.y() + m_spacing;
		else
			ystart = pos.y() + (pos.height() - blockH) / 2;
		if (ystart < pos.y()) ystart = pos.y();
		const int baseline = ystart + blockH;

		if (align & Qt::AlignJustify) {
			// 逐字均分:字符 i 中心落在 (i+0.5)*xstep,首末字对齐区域两端
			int xstep = pos.width() / len;
			if (xstep <= 0) return;
			for (int i = 0; i < len; i++) {
				QString ch = text.at(i);
				int cw = fm.horizontalAdvance(ch);
				int cx = pos.x() + i * xstep + (xstep - cw) / 2;
				painter->drawText(cx, baseline, ch);
			}
		} else {
			Qt::Alignment hAlign = align & Qt::AlignHorizontal_Mask;
			int totalW = fm.horizontalAdvance(text);
			int xstart = pos.x();
			if (hAlign & Qt::AlignRight)
				xstart = pos.x() + pos.width() - totalW - m_spacing;
			else if (hAlign & Qt::AlignHCenter)
				xstart = pos.x() + (pos.width() - totalW) / 2;
			else
				xstart = pos.x() + m_spacing;
			painter->drawText(xstart, baseline, text);
		}
	}
#endif
}


QPixmap IQSanComponentSkin::QSanSimpleTextFont::paintTextToQPixmap(QSize size,
	Qt::Alignment align, const QString &text) const
{
	// 文字超采样:渲染进 s 倍分辨率的缓冲再标记 devicePixelRatio,
	// 图块逻辑尺寸不变,高分屏整体放大后文字依然清晰。
	const int s = getUITextSupersample();
	QSanSimpleTextFont big(*this);
	big.m_fontSize = QSize(m_fontSize.width() * s, m_fontSize.height() * s);
	big.m_spacing = m_spacing * s;

	QPixmap pixmap(size * s);
	pixmap.fill(Qt::transparent);
	QPainter painter(&pixmap);
	big.paintText(&painter, QRect(0, 0, size.width() * s, size.height() * s), align, text);
	pixmap.setDevicePixelRatio(s);
	return pixmap;
}

void IQSanComponentSkin::QSanSimpleTextFont::paintText(QGraphicsPixmapItem *item, QRect pos,
	Qt::Alignment align, const QString &text) const
{
	item->setPixmap(paintTextToQPixmap(pos.size(), align, text));
	// QGraphicsPixmapItem 默认 FastTransformation,会覆盖视图的 SmoothPixmapTransform:
	// 场景被 fitInView 按非整数倍缩放时,超采样文字位图按最近邻采样会出锯齿。
	item->setTransformationMode(Qt::SmoothTransformation);
	item->setPos(pos.x(), pos.y());
}

void IQSanComponentSkin::QSanShadowTextFont::paintText(QPainter *painter, QRect pos,
	Qt::Alignment align, const QString &text) const
{
	if (pos.width() <= 0 || pos.height() <= 0 || m_fontSize.width() <= 0 || m_fontSize.height() <= 0) return;
	QImage image(pos.width(), pos.height(), QImage::Format_ARGB32);
	image.fill(Qt::transparent);
	QPainter imagePainter(&image);
	// @todo: currently, we have not considered _m_sahdowOffset yet
	QSanSimpleTextFont::paintText(&imagePainter, QRect(m_shadowRadius, m_shadowRadius,
		pos.width() - m_shadowRadius * 2, pos.height() - m_shadowRadius * 2),
		align, text);
	if (m_shadowRadius < 0 || (m_shadowRadius == 0 && m_shadowOffset.x() == 0 && m_shadowOffset.y() == 0)) {
		painter->drawImage(0, 0, image);
		return;
	}
	QImage shadow = QSanUiUtils::produceShadow(image, m_shadowColor, m_shadowRadius, m_shadowDecadeFactor);
	// now, overlay foreground on shadow
	painter->drawImage(pos.topLeft(), shadow);
	painter->drawImage(pos.topLeft(), image); //pos, image);
}

QPixmap IQSanComponentSkin::QSanShadowTextFont::paintTextToQPixmap(QSize size,
	Qt::Alignment align, const QString &text) const
{
	// 文字超采样:见 QSanSimpleTextFont::paintTextToQPixmap。阴影半径同样 ×s。
	const int s = getUITextSupersample();
	QSanShadowTextFont big(*this);
	big.m_fontSize = QSize(m_fontSize.width() * s, m_fontSize.height() * s);
	big.m_spacing = m_spacing * s;
	big.m_shadowRadius = m_shadowRadius * s;

	const int w = size.width() * s;
	const int h = size.height() * s;
	QImage image(w, h, QImage::Format_ARGB32);
	image.fill(Qt::transparent);
	QPainter imagePainter(&image);
	// @todo: currently, we have not considered _m_shadowOffset yet
	big.QSanSimpleTextFont::paintText(&imagePainter, QRect(big.m_shadowRadius, big.m_shadowRadius,
		w - big.m_shadowRadius * 2, h - big.m_shadowRadius * 2),
		align, text);
	QImage shadow = QSanUiUtils::produceShadow(image, m_shadowColor, big.m_shadowRadius, m_shadowDecadeFactor);
	// now, overlay foreground on shadow
	QPixmap pixmap = QPixmap::fromImage(shadow);
	QPainter shadowPainter(&pixmap);
	shadowPainter.drawImage(0, 0, image);
	pixmap.setDevicePixelRatio(s);
	return pixmap;
}

void IQSanComponentSkin::QSanShadowTextFont::paintText(QGraphicsPixmapItem *pixmapItem,
	QRect pos,
	Qt::Alignment align,
	const QString &text) const
{
	pixmapItem->setPixmap(paintTextToQPixmap(pos.size(), align, text));
	// 见 QSanSimpleTextFont::paintText:超采样文字位图须平滑缩放,否则 fitInView 出锯齿。
	pixmapItem->setTransformationMode(Qt::SmoothTransformation);
	pixmapItem->setPos(pos.x(), pos.y());
}

QString QSanRoomSkin::getButtonPixmapPath(const QString &groupName,
	const QString &buttonName,
	QSanButton::ButtonState state) const
{
	QString qkey = QString(QSanRoomSkin::S_SKIN_KEY_BUTTON).arg(groupName);
	QByteArray ba = qkey.toLatin1(); // 强制让这个字节数组“活”到函数结束
	const char *key = ba.constData();
	if (!isImageKeyDefined(key)) return "";
	QString path = _m_imageConfig[key].toString();
	QString stateKey;
	if (state == QSanButton::S_STATE_DISABLED)
		stateKey = "disabled";
	else if (state == QSanButton::S_STATE_DOWN)
		stateKey = "down";
	else if (state == QSanButton::S_STATE_HOVER)
		stateKey = "hover";
	else if (state == QSanButton::S_STATE_UP)
		stateKey = "normal";
	else
		return "";
	return path.arg(buttonName).arg(stateKey);
}

QPixmap QSanRoomSkin::getSkillButtonPixmap(QSanButton::ButtonState state,
	QSanInvokeSkillButton::SkillType type,
	QSanInvokeSkillButton::SkillButtonWidth width) const
{
	QString path = getButtonPixmapPath(S_SKIN_KEY_BUTTON_SKILL,
		QSanInvokeSkillButton::getSkillTypeString(type),
		state);
	if (path.isEmpty())
		return QPixmap(1, 1); // older Qt version cries for non-zero QPixmap...
	else {
		QString arg2;
		if (width == QSanInvokeSkillButton::S_WIDTH_NARROW)
			arg2 = "3";
		else if (width == QSanInvokeSkillButton::S_WIDTH_MED)
			arg2 = "2";
		else if (width == QSanInvokeSkillButton::S_WIDTH_WIDE)
			arg2 = "1";
		return getPixmapFromFileName(path.arg(arg2));
	}
}

QPixmap QSanRoomSkin::getButtonPixmap(const QString &groupName,
	const QString &buttonName,
	QSanButton::ButtonState state) const
{
	QString path = getButtonPixmapPath(groupName, buttonName, state);
	if (path.isEmpty()) return QPixmap(1, 1); // older Qt version cries for non-zero QPixmap...
	else return getPixmapFromFileName(path);
}

QPixmap QSanRoomSkin::getCardFramePixmap(const QString &frameType) const
{
	return getPixmap(QString(QSanRoomSkin::S_SKIN_KEY_HAND_CARD_FRAME).arg(frameType));
}

QPixmap QSanRoomSkin::getProgressBarPixmap(int percentile) const
{
	QVariant allMaps_var = _m_imageConfig[S_SKIN_KEY_PROGRESS_BAR_IMAGE];
	if (JsonUtils::isArray(allMaps_var)){
		JsonArray allMaps = allMaps_var.value<JsonArray>();
		for (int i = 0; i < allMaps.size(); i++) {
			if (isNumber(allMaps[i].value<JsonArray>()[0])
			&&allMaps[i].value<JsonArray>()[0].toInt() >= percentile) {
				if (isString(allMaps[i].value<JsonArray>()[1]))
					return getPixmapFromFileName(allMaps[i].value<JsonArray>()[1].toString(), true);
			}
		}
	}
	return QPixmap(1, 1);
}

QPixmap QSanRoomSkin::getCardMainPixmap(const QString &cardName, bool cache) const
{
	if (cardName == "unknown") return getPixmap("handCardBack", "", true);
	QString name = cardName;
	if (ServerInfo.GameMode == "06_3v3"){
		if(name.startsWith("vs_")) name = name.mid(3);
	}else if (ServerInfo.GameMode == "02_1v1"){
		if(name.startsWith("kof_")) name = name.mid(4);
	}
	return getPixmap(S_SKIN_KEY_HAND_CARD_MAIN_PHOTO, name, cache);
}

QPixmap QSanRoomSkin::getCardSuitPixmap(Card::Suit suit) const
{
	return getPixmap(QSanRoomSkin::S_SKIN_KEY_HAND_CARD_SUIT, Card::Suit2String(suit), true);
}

QPixmap QSanRoomSkin::getCardNumberPixmap(int point, bool isRed) const
{
	QString pathKey = isRed ? S_SKIN_KEY_HAND_CARD_NUMBER_RED : S_SKIN_KEY_HAND_CARD_NUMBER_BLACK;
	return getPixmap(pathKey, QString::number(point), true);
}

QPixmap QSanRoomSkin::getCardJudgeIconPixmap(const QString &judgeName) const
{
	return getPixmap(S_SKIN_KEY_JUDGE_CARD_ICON, judgeName, true);
}

QPixmap QSanRoomSkin::getCardAvatarPixmap(const QString &generalName) const
{
	return getGeneralPixmap(generalName, S_GENERAL_ICON_SIZE_TINY);
}

QPixmap QSanRoomSkin::getGeneralPixmap(const QString &generalName, GeneralIconSize size) const
{
	QString name = generalName;
	if (ServerInfo.GameMode == "06_3v3" && name.startsWith("vs_"))
		name = name.mid(3);
	else if (ServerInfo.GameMode == "02_1v1" && name.startsWith("kof_"))
		name = name.mid(4);
	if (size == S_GENERAL_ICON_SIZE_CARD)
		return getCardMainPixmap(name);
	else {
		QString key = QString(S_SKIN_KEY_PLAYER_GENERAL_ICON).arg(size).arg(name);
		if (isImageKeyDefined(key))
			return getPixmap(key);
		return getPixmap(QString(S_SKIN_KEY_PLAYER_GENERAL_ICON).arg(size), name);
	}
}

QString QSanRoomSkin::getPlayerAudioEffectPath(const QString &eventName, const QString &category, int index) const
{
	QString fileName = QString(S_SKIN_KEY_PLAYER_AUDIO_EFFECT).arg(category).arg(eventName);

	if (index < 1)
		fileName = getRandomAudioFileName(fileName);
	else {
		QStringList fileNames = getAudioFileNames(fileName);
		if (fileNames.length()>0) {
			if (index>fileNames.length()) fileName = fileNames.last();
			else fileName = fileNames[index-1];
		}else
			fileName = "";
	}

	if(fileName.isEmpty()){
		const Skill *skill = Sanguosha->getSkill(eventName);
		if (skill){
			QStringList fileNames = skill->getSources();
			if (fileNames.length()>0) {
				if (index < 1)
					fileName = fileNames.at(qrand()%fileNames.length());
				else {
					if (index>fileNames.length()) fileName = fileNames.last();
					else fileName = fileNames[index-1];
				}
			}
		}
		if(fileName.isEmpty())
			fileName = _m_audioConfig[QString(S_SKIN_KEY_PLAYER_AUDIO_EFFECT).arg(category).arg("default")].toString().arg(eventName);
	}
	return fileName;
}

QString QSanRoomSkin::getPlayerAudioEffectPath(const QString &eventName, bool isMale, int index) const
{
	return getPlayerAudioEffectPath(eventName, QString(isMale ? "male" : "female"), index);
}

QRect IQSanComponentSkin::AnchoredRect::getTranslatedRect(QRect parentRect, QSize size) const
{
	QPoint parentAnchor;
	Qt::Alignment hAlign = m_anchorParent & Qt::AlignHorizontal_Mask;
	if (hAlign & Qt::AlignRight)
		parentAnchor.setX(parentRect.right());
	else if (hAlign & Qt::AlignHCenter)
		parentAnchor.setX(parentRect.center().x());
	else
		parentAnchor.setX(parentRect.left());
	Qt::Alignment vAlign = m_anchorParent & Qt::AlignVertical_Mask;
	if (vAlign & Qt::AlignBottom)
		parentAnchor.setY(parentRect.bottom());
	else if (vAlign & Qt::AlignVCenter)
		parentAnchor.setY(parentRect.center().y());
	else
		parentAnchor.setY(parentRect.top());

	QPoint childAnchor;
	hAlign = m_anchorChild & Qt::AlignHorizontal_Mask;
	if (hAlign & Qt::AlignRight)
		childAnchor.setX(size.width());
	else if (hAlign & Qt::AlignHCenter)
		childAnchor.setX(size.width() / 2);
	else
		childAnchor.setX(0);
	vAlign = m_anchorChild & Qt::AlignVertical_Mask;
	if (vAlign & Qt::AlignBottom)
		childAnchor.setY(size.height());
	else if (vAlign & Qt::AlignVCenter)
		childAnchor.setY(size.height() / 2);
	else
		childAnchor.setY(0);

	QPoint pos = parentAnchor - childAnchor + m_offset;
	QRect rect(pos, size);
	return rect;
}

QRect IQSanComponentSkin::AnchoredRect::getTranslatedRect(QRect parentRect) const
{
	Q_ASSERT(m_useFixedSize);
	return getTranslatedRect(parentRect, m_fixedSize);
}

bool IQSanComponentSkin::AnchoredRect::tryParse(const QVariant &var)
{
	// must be in one of the following format:
	// [offsetX, offestY, sizeX, sizeY]
	// [childAnchor, parentAnchor, [offsetX, offsetY]]
	// [childAnchor, parentAnchor, [offsetX, offsetY], [sizeX, sizeY]]
	if (!JsonUtils::isArray(var)) return false;
	m_useFixedSize = false;
	m_anchorChild = m_anchorParent = Qt::AlignLeft | Qt::AlignTop;
	JsonArray value = var.value<JsonArray>();
	if (JsonUtils::isNumberArray(value, 0, 3)) {
		QRect rect;
		if (!JsonUtils::tryParse(value, rect)) return false;
		m_useFixedSize = true;
		m_fixedSize = rect.size();
		m_offset = rect.topLeft();
	} else if (JsonUtils::isStringArray(value, 0, 0) && value.size() >= 3 && JsonUtils::isNumberArray(value[2], 0, 1)) {
		if (JsonUtils::tryParse(value[0], m_anchorChild)
			&& JsonUtils::tryParse(value[1], m_anchorParent)
			&& JsonUtils::tryParse(value[2], m_offset)) {
			if (value.size() >= 4 && JsonUtils::isNumberArray(value[3].value<JsonArray>(), 0, 1)
				&& JsonUtils::tryParse(value[3], m_fixedSize))
				m_useFixedSize = true;
			return true;
		}
	}
	return false;
}

bool IQSanComponentSkin::_loadImageConfig(const QVariant &config)
{
	if (config.canConvert<JsonObject>()){
		if (_m_imageConfig.isEmpty())
			_m_imageConfig = config.value<JsonObject>();
		else {
			JsonObject object = config.value<JsonObject>();
			foreach(const QString &key, object.keys())
				_m_imageConfig[key] = object[key];
		}
		return true;
	}
	return false;
}

bool IQSanComponentSkin::load(const QString &layoutConfigName, const QString &imageConfigName,
	const QString &audioConfigName, const QString &animationConfigName)
{
	bool success = true;

	if (!layoutConfigName.isEmpty()) {
		JsonDocument layoutDoc = JsonDocument::fromFilePath(layoutConfigName);
		if (layoutDoc.isValid()&&layoutDoc.isObject()) {
			success = _loadLayoutConfig(layoutDoc.toVariant());
		}else{
			QString errorMsg = QString("Error when reading layout config file \"%1\": \n%2").arg(layoutConfigName).arg(layoutDoc.errorString());
			QMessageBox::warning(nullptr, "Config Error", errorMsg);
			success = false;
		}
	}

	if (!imageConfigName.isEmpty()) {
		JsonDocument imageDoc = JsonDocument::fromFilePath(imageConfigName);
		if (imageDoc.isValid()&&imageDoc.isObject()) {
			success = _loadImageConfig(imageDoc.toVariant());
		}else{
			QString errorMsg = QString("Error when reading image config file \"%1\": \n%2") .arg(imageConfigName).arg(imageDoc.errorString());
			QMessageBox::warning(nullptr, "Config Error", errorMsg);
			success = false;
		}
	}

	if (!audioConfigName.isEmpty()) {
		JsonDocument audioDoc = JsonDocument::fromFilePath(audioConfigName);
		if (audioDoc.isValid()&&audioDoc.isObject()) {
			_m_audioConfig = audioDoc.object();
		}else{
			QString errorMsg = QString("Error when reading audio config file \"%1\": \n%2").arg(audioConfigName).arg(audioDoc.errorString());
			QMessageBox::warning(nullptr, "Config Error", errorMsg);
			success = false;
		}
	}

	if (!animationConfigName.isEmpty()) {
		JsonDocument animDoc = JsonDocument::fromFilePath(animationConfigName);
		if (animDoc.isValid()&&animDoc.isObject()) {
			_m_animationConfig = animDoc.object();
		}else{
			QString errorMsg = QString("Error when reading animation config file \"%1\": \n%2").arg(animationConfigName).arg(animDoc.errorString());
			QMessageBox::warning(nullptr, "Config Error", errorMsg);
			success = false;
		}
	}

	return success;
}

QStringList IQSanComponentSkin::getAudioFileNames(const QString &key) const
{
	QStringList audios;
	const QVariant &result = _m_audioConfig[key];
	// audio.json 里这类条目允许单字符串(直接一个文件路径)或字符串数组。
	if (JsonUtils::isString(result)) return QStringList(result.toString());
	if (JsonUtils::isArray(result)) tryParse(result, audios);
	return audios;
}

QStringList IQSanComponentSkin::getAnimationFileNames() const
{
	QStringList animations;
	const QVariant &result = _m_animationConfig[QSanRoomSkin::S_SKIN_KEY_ANIMATIONS];
	tryParse(result, animations);
	return animations;
}

QString IQSanComponentSkin::getRandomAudioFileName(const QString &key) const
{
	QStringList audios = getAudioFileNames(key);
	if (audios.isEmpty()) return "";
	return audios[qrand()%audios.length()];
}

QString IQSanComponentSkin::_readConfig(const QVariant &dict, const QString &key,
	const QString &defaultValue) const
{
	if (!dict.canConvert<JsonObject>()) return defaultValue;
	JsonObject dictMap = dict.value<JsonObject>();
	const QVariant &val = dictMap[key];
	if (JsonUtils::isString(val))
		return val.toString();
	qWarning("Unable to read configuration: %s", key.toLatin1().constData());
	return defaultValue;
}

QString IQSanComponentSkin::_readImageConfig(const QString &key, QRect &rect,
	bool &clipping, QSize &newScale,
	bool &scaled, const QString &defaultValue) const
{
	clipping = false;
	scaled = false;
	if (_m_imageConfig.isEmpty())
		return defaultValue;
	const QVariant &val = _m_imageConfig[key];
	QString result;
	if (JsonUtils::isString(val)) {
		result = val.toString();
	} else if (JsonUtils::isArray(val)) {
		JsonArray arr = val.value<JsonArray>();
		if (arr.size() >= 2 && JsonUtils::isString(arr[0]) && tryParse(arr[1], rect)) {
			clipping = true;
			result = arr[0].toString();
			if (arr.size() > 3 && tryParse(arr[3], newScale))
				scaled = true;
		}
	} else {
		qWarning("Unable to read configuration: %s", key.toLatin1().constData());
		return defaultValue;
	}
	return result;
}

QPixmap IQSanComponentSkin::getPixmap(const QString &key, const QString &arg, bool cache) const
{
	// the order of attempts are:
	// 1. if no arg, then just use key to find fileName.
	// 2. try key.arg(arg), if exists, then return the pixmap
	// 3. try key.arg(default), get fileName, and try fileName.arg(arg)
	QString totalKey, fileName = key;
	bool clipping = false, scaled = false;
	QRect clipRegion;
	QSize scaleRegion;

	// case 1 and 2
	if (arg.isEmpty()) totalKey = key;
	else totalKey = key.arg(arg);

	if (isImageKeyDefined(totalKey)) // read from config file
		fileName = _readImageConfig(totalKey, clipRegion, clipping, scaleRegion, scaled);
	else if(!arg.isEmpty()){ // case 3: use default
		//Q_ASSERT(!arg.isEmpty());
		QString groupKey = key.arg(S_SKIN_KEY_DEFAULT);
		QString fileNameToResolve = _readImageConfig(groupKey, clipRegion, clipping, scaleRegion, scaled);
		fileName = fileNameToResolve.arg(arg);
		if (!QFile::exists(fileName)) {
			groupKey = key.arg(S_SKIN_KEY_DEFAULT_SECOND);
			fileNameToResolve = _readImageConfig(groupKey, clipRegion, clipping, scaleRegion, scaled);
			fileName = fileNameToResolve.arg(arg);
		}
	}

	// Hero skin?
	if (fileName.contains("/generals")) {
		QString gn = fileName.split("/").last().split(".").first();
		if(Sanguosha->getGeneral(gn)){
			int skin_index = Config.value("HeroSkin/"+gn, 0).toInt();
			if (skin_index > 0) {
				fileName.replace("image/", "image/heroskin/");
				fileName.replace(gn, QString("%1_%2").arg(gn).arg(skin_index));
			}else if(!QFile::exists(fileName)){
				fileName.replace(gn, gn.split("_").last());
			}
		}
	}

	QPixmap pixmap = getPixmapFromFileName(fileName, cache);
	if (clipping) {
		// pixmap 可能是 @2x 素材(dpr=2):clipRegion / scaleRegion 来自配置、是逻辑
		// 坐标,必须换算到物理像素(× dpr)再裁剪缩放,最后把结果标回 dpr —— 逻辑
		// 尺寸才与 1x 一致,不会只裁出左上角 1/4。dpr=1 时与原行为完全相同。
		const qreal dpr = pixmap.devicePixelRatio();
		QRect physClip(qRound(clipRegion.x() * dpr), qRound(clipRegion.y() * dpr),
			qRound(clipRegion.width() * dpr), qRound(clipRegion.height() * dpr));
		QRect physClip2 = physClip;
		if (physClip2.right() > pixmap.width())
			physClip2.setRight(pixmap.width());
		if (physClip2.bottom() > pixmap.height())
			physClip2.setBottom(pixmap.height());

		QPixmap clipped(physClip.size());
		clipped.fill(Qt::transparent);
		{
			QPainter painter(&clipped);
			QPixmap sub = pixmap.copy(physClip2);
			sub.setDevicePixelRatio(1.0); // 物理子图,按物理像素 1:1 贴入物理画布
			painter.drawPixmap(0, 0, sub);
		}

		if (scaled)
			clipped = clipped.scaled(QSize(qRound(scaleRegion.width() * dpr),
				qRound(scaleRegion.height() * dpr)),
				Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
		clipped.setDevicePixelRatio(dpr);
		pixmap = clipped;
	}
	return pixmap;
}

QPixmap IQSanComponentSkin::getPixmapFileName(const QString &key) const
{
	return _readConfig(_m_imageConfig, key);
}

QPixmap IQSanComponentSkin::getPixmapFromFileName(const QString &fileName, bool cache) const
{
	if (fileName == "deprecated" || fileName.isEmpty())
		return QPixmap(1, 1);

	QPixmap pixmap;
	if (cache && QPixmapCache::find(fileName, &pixmap))
		return pixmap;

	// 统一资源层(VFS)优先解析:addon 资源包层优先,没有则回落内置目录。
	QString actualFile = VFS::instance()->resolve(fileName);
	if (actualFile.isEmpty())
		actualFile = fileName;
	qreal dpr = 1.0;
	const int dot = fileName.lastIndexOf('.');
	if (dot > 0) {
		const QString hd = fileName.left(dot) + "@2x" + fileName.mid(dot);
		const QString hdResolved = VFS::instance()->resolve(hd);
		if (!hdResolved.isEmpty()) {
			actualFile = hdResolved;
			dpr = 2.0;
		} else if (QFile::exists(hd)) {
			actualFile = hd;
			dpr = 2.0;
		}
	}

	if (!pixmap.load(actualFile))
		return QPixmap(1, 1); // make Qt happy
	if (dpr != 1.0)
		pixmap.setDevicePixelRatio(dpr);
	if (cache)
		QPixmapCache::insert(fileName, pixmap);
	return pixmap;
}

bool QSanRoomSkin::_loadAnimationConfig(const QVariant &)
{
	return true;
}

QAbstractAnimation *QSanRoomSkin::createHuaShenAnimation(QPixmap &huashenAvatar, QPoint topLeft, QGraphicsItem *parent,
	QGraphicsItem *&huashenAvatarCreated) const
{
	QGraphicsProxyWidget *widget = new QGraphicsProxyWidget(parent);
	QLabel *avatar = new QLabel;
	avatar->setStyleSheet("QLabel { background-color: transparent; }");
	avatar->setPixmap(huashenAvatar);
	widget->setWidget(avatar);
	widget->setPos(topLeft);

	QPropertyAnimation *animation = new QPropertyAnimation(widget, "opacity");
	animation->setLoopCount(2000);
	int duration;
	JsonArray huashenConfig = _m_animationConfig["huashen"].value<JsonArray>();
	if (tryParse(huashenConfig[0], duration) && JsonUtils::isArray(huashenConfig[1])) {
		animation->setDuration(duration);
		JsonArray keyValues = huashenConfig[1].value<JsonArray>();
		for (int i = 0; i < keyValues.size(); i++) {
			if(JsonUtils::isArray(keyValues[i])&&keyValues[i].value<JsonArray>().length()==2){
				double step, val;
				JsonArray keyArr = keyValues[i].value<JsonArray>();
				if (tryParse(keyArr[0], step) && tryParse(keyArr[1], val))
					animation->setKeyValueAt(step, val);
			}
		}
	}
	huashenAvatarCreated = widget;
	return animation;
}

const QSanRoomSkin::RoomLayout &QSanRoomSkin::getRoomLayout() const
{
	return this->_m_roomLayout;
}

const QSanRoomSkin::PhotoLayout &QSanRoomSkin::getPhotoLayout() const
{
	return _m_photoLayout;
}

const QSanRoomSkin::DashboardLayout &QSanRoomSkin::getDashboardLayout() const
{
	return _m_dashboardLayout;
}

const QSanRoomSkin::CommonLayout &QSanRoomSkin::getCommonLayout() const
{
	return _m_commonLayout;
}

QSanRoomSkin::QSanShadowTextFont
QSanRoomSkin::DashboardLayout::getSkillTextFont(QSanButton::ButtonState state,
QSanInvokeSkillButton::SkillType type,
QSanInvokeSkillButton::SkillButtonWidth width) const
{
	int i = QSanButton::S_NUM_BUTTON_STATES * (int)type + (int)state;
	QSanShadowTextFont font = m_skillTextFonts[width];
	font.m_color = m_skillTextColors[i];
	font.m_shadowColor = m_skillTextShadowColors[i];
	return font;
}

bool QSanRoomSkin::_loadLayoutConfig(const QVariant &layout)
{
	JsonObject layoutConfig = layout.value<JsonObject>();
	JsonObject config = layoutConfig[S_SKIN_KEY_COMMON].value<JsonObject>();
	tryParse(config["cardNormalHeight"], _m_commonLayout.m_cardNormalHeight);
	tryParse(config["cardNormalWidth"], _m_commonLayout.m_cardNormalWidth);
	tryParse(config["hpExtraSpaceHolder"], _m_commonLayout.m_hpExtraSpaceHolder);
	tryParse(config["cardMainArea"], _m_commonLayout.m_cardMainArea);
	tryParse(config["cardSuitArea"], _m_commonLayout.m_cardSuitArea);
	tryParse(config["cardNumberArea"], _m_commonLayout.m_cardNumberArea);
	tryParse(config["cardYingbianArea"], _m_commonLayout.m_cardYingbianArea);
	tryParse(config["cardFrameArea"], _m_commonLayout.m_cardFrameArea);
	tryParse(config["cardFootnoteArea"], _m_commonLayout.m_cardFootnoteArea);
	tryParse(config["cardAvatarArea"], _m_commonLayout.m_cardAvatarArea);
	tryParse(config["chooseGeneralBoxSwitchIconSizeThreshold"],
		_m_commonLayout.m_chooseGeneralBoxSwitchIconSizeThreshold);
	tryParse(config["chooseGeneralBoxSwitchIconEachRow"],
		_m_commonLayout.m_chooseGeneralBoxSwitchIconEachRow);
	tryParse(config["chooseGeneralBoxSwitchIconEachRowForTooManyGenerals"],
		_m_commonLayout.m_chooseGeneralBoxSwitchIconEachRowForTooManyGenerals);
	tryParse(config["chooseGeneralBoxNoIconThreshold"],
		_m_commonLayout.m_chooseGeneralBoxNoIconThreshold);
	tryParse(config["chooseGeneralBoxDenseIconSize"],
		_m_commonLayout.m_chooseGeneralBoxDenseIconSize);
	tryParse(config["chooseGeneralBoxSparseIconSize"],
		_m_commonLayout.m_chooseGeneralBoxSparseIconSize);
	tryParse(config["tinyAvatarSize"], _m_commonLayout.m_tinyAvatarSize);
	tryParse(config["bubbleChatBoxShowAreaSize"],
		_m_commonLayout.m_bubbleChatBoxShowAreaSize);
	_m_commonLayout.m_cardFootnoteFont.tryParse(config["cardFootnoteFont"]);
	tryParse(config["promptInfoSize"], _m_commonLayout.m_promptInfoSize);
	_m_commonLayout.m_promptInfoFont.tryParse(config["promptInfoFont"]);

	JsonArray magatamaFont = config["magatamaFont"].value<JsonArray>();
	for (int i = 0; i < 6 && i < magatamaFont.size(); i++) {
		_m_commonLayout.m_hpFont[i].tryParse(magatamaFont[i]);
	}

	config = layoutConfig[S_SKIN_KEY_ROOM].value<JsonObject>();
	tryParse(config["chatBoxHeightPercentage"], _m_roomLayout.m_chatBoxHeightPercentage);
	tryParse(config["chatTextBoxHeight"], _m_roomLayout.m_chatTextBoxHeight);
	tryParse(config["discardPileMinWidth"], _m_roomLayout.m_discardPileMinWidth);
	tryParse(config["discardPilePadding"], _m_roomLayout.m_discardPilePadding);
	tryParse(config["infoPlaneWidthPercentage"], _m_roomLayout.m_infoPlaneWidthPercentage);
	tryParse(config["logBoxHeightPercentage"], _m_roomLayout.m_logBoxHeightPercentage);
	tryParse(config["minimumSceneSize"], _m_roomLayout.m_minimumSceneSize);
	tryParse(config["maximumSceneSize"], _m_roomLayout.m_maximumSceneSize);
	tryParse(config["minimumSceneSize-10player"], _m_roomLayout.m_minimumSceneSize10Player);
	tryParse(config["maximumSceneSize-10player"], _m_roomLayout.m_maximumSceneSize10Player);
	tryParse(config["photoHDistance"], _m_roomLayout.m_photoHDistance);
	tryParse(config["photoVDistance"], _m_roomLayout.m_photoVDistance);
	tryParse(config["photoDashboardPadding"], _m_roomLayout.m_photoDashboardPadding);
	tryParse(config["photoRoomPadding"], _m_roomLayout.m_photoRoomPadding);
	tryParse(config["roleBoxHeight"], _m_roomLayout.m_roleBoxHeight);
	tryParse(config["scenePadding"], _m_roomLayout.m_scenePadding);

	for (int i = 0; i < 2; i++) {
		JsonObject playerConfig;
		PlayerCardContainerLayout *layout;
		if (i == 0) {
			layout = &_m_photoLayout;
			playerConfig = layoutConfig[S_SKIN_KEY_PHOTO].value<JsonObject>();
		} else {
			layout = &_m_dashboardLayout;
			playerConfig = layoutConfig[S_SKIN_KEY_DASHBOARD].value<JsonObject>();
		}

		tryParse(playerConfig["normalHeight"], layout->m_normalHeight);
		tryParse(playerConfig["handCardNumIconArea"], layout->m_handCardArea);
		JsonArray equipAreas = playerConfig["equipAreas"].value<JsonArray>();
		for (int j = 0; j < S_EQUIP_AREA_LENGTH && j < equipAreas.size(); j++)
			tryParse(equipAreas[j], layout->m_equipAreas[j]);
		tryParse(playerConfig["equipImageArea"], layout->m_equipImageArea);
		tryParse(playerConfig["equipSuitArea"], layout->m_equipSuitArea);
		tryParse(playerConfig["equipPointArea"], layout->m_equipPointArea);
		tryParse(playerConfig["horseImageArea"], layout->m_horseImageArea);
		tryParse(playerConfig["horseSuitArea"], layout->m_horseSuitArea);
		tryParse(playerConfig["horsePointArea"], layout->m_horsePointArea);
		if (!layout->m_equipPointFontBlack.tryParse(playerConfig["equipPointFontBlack"]))
			layout->m_equipPointFontBlack.tryParse(playerConfig["equipPointFont"]);
		if (!layout->m_equipPointFontRed.tryParse(playerConfig["equipPointFontRed"]))
			layout->m_equipPointFontRed.tryParse(playerConfig["equipPointFont"]);

		tryParse(playerConfig["delayedTrickFirstRegion"], layout->m_delayedTrickFirstRegion);
		tryParse(playerConfig["delayedTrickStep"], layout->m_delayedTrickStep);

		layout->m_markTextArea.tryParse(playerConfig["markTextArea"]);
		tryParse(playerConfig["roleComboBoxPos"], layout->m_roleComboBoxPos);

		tryParse(playerConfig["changePrimaryHeroSkinBtnPos"],
			layout->m_changePrimaryHeroSkinBtnPos);
		tryParse(playerConfig["changeSecondaryHeroSkinBtnPos"],
			layout->m_changeSecondaryHeroSkinBtnPos);

		tryParse(playerConfig["avatarArea"], layout->m_avatarArea);
		tryParse(playerConfig["secondaryAvatarArea"], layout->m_smallAvatarArea);
		tryParse(playerConfig["circleArea"], layout->m_circleArea);
		tryParse(playerConfig["avatarImageType"], layout->m_avatarSize);
		tryParse(playerConfig["secondaryAvatarImageType"], layout->m_smallAvatarSize);
		tryParse(playerConfig["primaryAvatarImageType"], layout->m_primaryAvatarSize);
		tryParse(playerConfig["circleImageType"], layout->m_circleImageSize);
		tryParse(playerConfig["avatarNameArea"], layout->m_avatarNameArea);
		layout->m_avatarNameFont.tryParse(playerConfig["avatarNameFont"]);
		tryParse(playerConfig["smallAvatarNameArea"], layout->m_smallAvatarNameArea);
		layout->m_smallAvatarNameFont.tryParse(playerConfig["smallAvatarNameFont"]);
		tryParse(playerConfig["kingdomMaskArea"], layout->m_kingdomMaskArea);
		tryParse(playerConfig["kingdomIconArea"], layout->m_kingdomIconArea);

		layout->m_handCardFont.tryParse(playerConfig["handCardFont"]);
		tryParse(playerConfig["screenNameArea"], layout->m_screenNameArea);
		layout->m_screenNameFont.tryParse(playerConfig["screenNameFont"]);

		layout->m_progressBarArea.tryParse(playerConfig["progressBarArea"]);
		tryParse(playerConfig["progressBarHorizontal"], layout->m_isProgressBarHorizontal);
		tryParse(playerConfig["magatamaSize"], layout->m_magatamaSize);
		tryParse(playerConfig["magatamaImageArea"], layout->m_magatamaImageArea);
		tryParse(playerConfig["magatamasHorizontal"], layout->m_magatamasHorizontal);
		tryParse(playerConfig["magatamasBgVisible"], layout->m_magatamasBgVisible);
		JsonArray magatamasAnchor = playerConfig["magatamasAnchor"].value<JsonArray>();
		if (!magatamasAnchor.isEmpty()) {
			if (magatamasAnchor.size() > 1)
				tryParse(magatamasAnchor[1], layout->m_magatamasAnchor);
			if (JsonUtils::isString(magatamasAnchor[0]))
				tryParse(magatamasAnchor[0], layout->m_magatamasAlign);
		}

		layout->m_phaseArea.tryParse(playerConfig["phaseArea"]);
		tryParse(playerConfig["privatePileStartPos"], layout->m_privatePileStartPos);
		tryParse(playerConfig["privatePileStep"], layout->m_privatePileStep);
		tryParse(playerConfig["privatePileButtonSize"], layout->m_privatePileButtonSize);
		tryParse(playerConfig["actionedIconRegion"], layout->m_actionedIconRegion);
		tryParse(playerConfig["saveMeIconRegion"], layout->m_saveMeIconRegion);
		tryParse(playerConfig["chainedIconRegion"], layout->m_chainedIconRegion);
		layout->m_deathIconRegion.tryParse(playerConfig["deathIconRegion"]);
		tryParse(playerConfig["votesIconRegion"], layout->m_votesIconRegion);
		tryParse(playerConfig["drankMaskColor"], layout->m_drankMaskColor);
		tryParse(playerConfig["duanchangMaskColor"], layout->m_duanchangMaskColor);
		tryParse(playerConfig["deathEffectColor"], layout->m_deathEffectColor);
		tryParse(playerConfig["extraSkillArea"], layout->m_extraSkillArea);
		layout->m_extraSkillFont.tryParse(playerConfig["extraSkillFont"]);
		tryParse(playerConfig["extraSkillTextArea"], layout->m_extraSkillTextArea);
	}

	config = layoutConfig[S_SKIN_KEY_PHOTO].value<JsonObject>();

	tryParse(config["normalWidth"], _m_photoLayout.m_normalWidth);
	if (!tryParse(config["focusFrameArea"], _m_photoLayout.m_focusFrameArea)
		&& isNumber(config["borderWidth"])) {
		int borderWidth = 0;
		tryParse(config["borderWidth"], borderWidth);
		_m_photoLayout.m_focusFrameArea = QRect(-borderWidth, -borderWidth,
			_m_photoLayout.m_normalWidth + 2 * borderWidth,
			_m_photoLayout.m_normalHeight + 2 * borderWidth);
	}
	tryParse(config["mainFrameArea"], _m_photoLayout.m_mainFrameArea);
	tryParse(config["onlineStatusArea"], _m_photoLayout.m_onlineStatusArea);
	tryParse(config["onlineStatusBgColor"], _m_photoLayout.m_onlineStatusBgColor);
	_m_photoLayout.m_onlineStatusFont.tryParse(config["onlineStatusFont"]);
	tryParse(config["cardMoveArea"], _m_photoLayout.m_cardMoveRegion);
	tryParse(config["skillNameArea"], _m_photoLayout.m_skillNameArea);
	_m_photoLayout.m_skillNameFont.tryParse(config["skillNameFont"]);
	tryParse(config["canvasArea"], _m_photoLayout.m_boundingRect);

	config = layoutConfig[S_SKIN_KEY_DASHBOARD].value<JsonObject>();
	tryParse(config["leftWidth"], _m_dashboardLayout.m_leftWidth);
	tryParse(config["rightWidth"], _m_dashboardLayout.m_rightWidth);
	tryParse(config["floatingAreaHeight"], _m_dashboardLayout.m_floatingAreaHeight);
	tryParse(config["focusFrameArea"], _m_dashboardLayout.m_focusFrameArea);
	tryParse(config["buttonSetSize"], _m_dashboardLayout.m_buttonSetSize);
	tryParse(config["confirmButtonArea"], _m_dashboardLayout.m_confirmButtonArea);
	tryParse(config["cancelButtonArea"], _m_dashboardLayout.m_cancelButtonArea);
	tryParse(config["discardButtonArea"], _m_dashboardLayout.m_discardButtonArea);
	tryParse(config["trustButtonArea"], _m_dashboardLayout.m_trustButtonArea);
	tryParse(config["equipBorderPos"], _m_dashboardLayout.m_equipBorderPos);
	tryParse(config["equipSelectedOffset"], _m_dashboardLayout.m_equipSelectedOffset);
	tryParse(config["disperseWidth"], _m_dashboardLayout.m_disperseWidth);
	tryParse(config["trustEffectColor"], _m_dashboardLayout.m_trustEffectColor);

	tryParse(config["skillDockLeftMargin"], _m_dashboardLayout.m_skillDockLeftMargin);
	tryParse(config["skillDockRightMargin"], _m_dashboardLayout.m_skillDockRightMargin);
	tryParse(config["skillDockBottomMargin"], _m_dashboardLayout.m_skillDockBottomMargin);

	config = layoutConfig["skillButton"].value<JsonObject>();
	JsonArray configWidth = config["width"].value<JsonArray>();
	JsonArray configTextArea = config["textArea"].value<JsonArray>();
	JsonArray configTextAreaDown = config["textAreaDown"].value<JsonArray>();
	JsonArray configTextFont = config["textFont"].value<JsonArray>();
	for (int i = 0; i < 3; i++) {
		int height=0;
		if (tryParse(config["height"], height))
			_m_dashboardLayout.m_skillButtonsSize[i].setHeight(height);
		int width = 0;
		if (i < configWidth.size() && tryParse(configWidth[i], width))
			_m_dashboardLayout.m_skillButtonsSize[i].setWidth(width);
		if (i < configTextArea.size())
			tryParse(configTextArea[i], _m_dashboardLayout.m_skillTextArea[i]);
		if (i < configTextAreaDown.size())
			tryParse(configTextAreaDown[i], _m_dashboardLayout.m_skillTextAreaDown[i]);
		if (i < configTextFont.size())
			_m_dashboardLayout.m_skillTextFonts[i].tryParse(configTextFont[i]);
	}
	for (int i = 0; i < QSanInvokeSkillButton::S_NUM_SKILL_TYPES; i++) {
		QString key;
		switch ((QSanInvokeSkillButton::SkillType)i) {
		case QSanInvokeSkillButton::S_SKILL_AWAKEN: key = "awakenFontColor"; break;
		case QSanInvokeSkillButton::S_SKILL_COMPULSORY: key = "compulsoryFontColor"; break;
		case QSanInvokeSkillButton::S_SKILL_FREQUENT: key = "frequentFontColor"; break;
		case QSanInvokeSkillButton::S_SKILL_ONEOFF_SPELL: key = "oneoffFontColor"; break;
		case QSanInvokeSkillButton::S_SKILL_PROACTIVE: key = "proactiveFontColor"; break;
		case QSanInvokeSkillButton::S_SKILL_ATTACHEDLORD: key = "attachedlordFontColor"; break;
		case QSanInvokeSkillButton::S_SKILL_CHANGE: key = "changeFontColor"; break;
		default:
			Q_ASSERT(false);
			break;
		}

		JsonArray subconfig = config[key].value<JsonArray>();
		for (int j = 0; j < 4 && j < subconfig.size(); j++) {
			JsonArray config = subconfig[j].value<JsonArray>();
			if (config.size() < 2) continue;
			int index = i * 4 + j;
			tryParse(config[0], _m_dashboardLayout.m_skillTextColors[index]);
			tryParse(config[1], _m_dashboardLayout.m_skillTextShadowColors[index]);
		}
	}

	return true;
}

bool QSanSkinScheme::load(const QVariant &configs)
{
	JsonObject config = configs.value<JsonObject>();
	if (config.isEmpty()) return false;
	QString layoutFile = config["roomLayoutConfigFile"].toString();
	QString imageFile = config["roomImageConfigFile"].toString();
	QString audioFile = config["roomAudioConfigFile"].toString();
	QString animFile = config["roomAnimationConfigFile"].toString();
	return _m_roomSkin.load(layoutFile, imageFile, audioFile, animFile);
}

const QSanRoomSkin &QSanSkinScheme::getRoomSkin() const
{
	return _m_roomSkin;
}

QSanSkinFactory &QSanSkinFactory::getInstance()
{
	if (_sm_singleton == nullptr) {
#ifdef Q_OS_WIN
		_sm_singleton = new QSanSkinFactory("skins/skinList.json");
#else
		_sm_singleton = new QSanSkinFactory("skins/skinListAlt.json");
#endif
	}
	return *_sm_singleton;
}

void QSanSkinFactory::destroyInstance()
{
	if (_sm_singleton) {
		delete _sm_singleton;
		_sm_singleton = nullptr;
	}
}

const QSanSkinScheme &QSanSkinFactory::getCurrentSkinScheme()
{
	return this->_sm_currentSkin;
}

bool QSanSkinFactory::switchSkin(QString skinName)
{
	if (skinName == _m_skinName) return false;
	bool success = false;
	if (_m_skinName != S_DEFAULT_SKIN_NAME) {
		success = _sm_currentSkin.load(_m_skinList[S_DEFAULT_SKIN_NAME.toLatin1().constData()]);
		if (!success) qWarning("Cannot load default skin!");
	}
	_m_skinName = skinName;
	if (skinName != S_DEFAULT_SKIN_NAME) success = _sm_currentSkin.load(_m_skinList[skinName.toLatin1().constData()]);
	if (!success) qWarning("Loading skin %s failed", skinName.toLatin1().constData());
	return success;
}

QSanSkinFactory::QSanSkinFactory(const char *fileName)
{
	bool use_full = Config.value("UseFullSkin", true).toBool();
	QString suf = use_full ? "full" : "";
	S_DEFAULT_SKIN_NAME = suf + "default";
	S_COMPACT_SKIN_NAME = suf + "compact";

	JsonDocument doc = JsonDocument::fromFilePath(fileName);
	_m_skinList = doc.object();
	_m_skinName = "";
	switchSkin(S_DEFAULT_SKIN_NAME);
}

const QString &QSanSkinFactory::getCurrentSkinName() const
{
	return _m_skinName;
}

/*GraphicsWidgetHoverItem::GraphicsWidgetHoverItem(QGraphicsItem *parent)
	: QGraphicsProxyWidget(parent)
{
	setAcceptHoverEvents(true);
}

void GraphicsWidgetHoverItem::hoverEnterEvent(QGraphicsSceneHoverEvent *)
{
	emit hover_enter();
}

void GraphicsWidgetHoverItem::hoverLeaveEvent(QGraphicsSceneHoverEvent *)
{
	emit hover_leave();
}*/


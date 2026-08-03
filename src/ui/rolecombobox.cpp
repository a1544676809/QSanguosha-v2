#include "rolecombobox.h"
#include "skin-bank.h"
#include "fpscounter.h"
#include "engine.h"
#include "serverinfostruct.h"

#include <QPainter>
#include <QFontMetricsF>

namespace {
    // 矢量印章相对名义身份牌(25×30)四边各外扩的像素数:印章画得比原身份图略大。
    const int kSealExpand = 2;

    // 经典印章式身份牌:鸡蛋形印章底 + 竖排两字身份名。原 <role>-N.png 在 4K 下
    // 糊成马赛克,这里矢量重绘:形状取自专用遮罩图轮廓,渐变填充与文字保持矢量
    // 清晰。覆盖普通模式(主公/忠臣/反贼/内奸)与 3v3(主帅/前锋,两队两色)。
    struct RoleSealStyle
    {
        QString text;     // 身份名两字
        QColor bgTop;     // 印章底径向渐变:中心
        QColor bgBottom;  // 印章底径向渐变:边缘
        QColor ink;       // 文字颜色
    };

    bool roleSealStyle(const QString &role, int number, RoleSealStyle &out)
    {
        // 印泥红:主公 / 主公方;蓝紫:内奸 / 野心方。两套配色跨模式复用。
        const QColor redTop(243, 226, 219), redBottom(229, 205, 197), redInk(158, 12, 18);
        const QColor purTop(233, 231, 248), purBottom(210, 206, 236), purInk(52, 12, 196);

        if (number == 4) {
            // 3v3:底层身份 lord/loyalist 同属主公方(暖红),renegade/rebel 同属
            // 野心方(蓝紫);显示文字按 主帅(lord/renegade)/ 前锋(loyalist/rebel)。
            if (role == "lord")
                out = { QCoreApplication::translate("RoleComboBox", "Commander"), redTop, redBottom, redInk };
            else if (role == "loyalist")
                out = { QCoreApplication::translate("RoleComboBox", "Vanguard"), redTop, redBottom, redInk };
            else if (role == "renegade")
                out = { QCoreApplication::translate("RoleComboBox", "Commander"), purTop, purBottom, purInk };
            else if (role == "rebel")
                out = { QCoreApplication::translate("RoleComboBox", "Vanguard"), purTop, purBottom, purInk };
            else
                return false;
            return true;
        }

        if (number != 1)
            return false;   // 国战(number==5)等仍走原图

        if (role == "lord")
            out = { QCoreApplication::translate("RoleComboBox", "Lord"), redTop, redBottom, redInk };
        else if (role == "loyalist")
            out = { QCoreApplication::translate("RoleComboBox", "Loyalist"), QColor(244, 232, 213), QColor(228, 209, 182), QColor(183, 92, 12) };
        else if (role == "rebel")
            out = { QCoreApplication::translate("RoleComboBox", "Rebel"), QColor(228, 242, 220), QColor(203, 228, 193), QColor(24, 126, 4) };
        else if (role == "renegade")
            out = { QCoreApplication::translate("RoleComboBox", "Renegade"), purTop, purBottom, purInk };
        else
            return false;
        return true;
    }

    // 预渲染身份印章底:超采样层铺径向渐变 → 用 mask@2x.png 的轮廓做 alpha
    // 遮罩。各身份本是同一枚鸡蛋形印章,该专用遮罩图自带平滑的 alpha 羽化
    // 边缘,直接拿来用即可,无需额外模糊。失败返回空图。
    QPixmap buildSealBackground(const RoleSealStyle &style, const QSize &size)
    {
        if (size.isEmpty())
            return QPixmap();
        QPixmap mask;
        mask.load(QStringLiteral("image/system/roles/mask@2x.png"));
        if (mask.isNull())
            return QPixmap();

        const int ss = 4;
        const int lw = size.width() * ss;
        const int lh = size.height() * ss;
        QPixmap layer(lw, lh);
        layer.fill(Qt::transparent);
        QPainter lp(&layer);
        lp.setRenderHint(QPainter::SmoothPixmapTransform);
        QRadialGradient grad(QPointF(lw / 2.0, lh * 0.36), lw * 0.95);
        grad.setColorAt(0.0, style.bgTop);
        grad.setColorAt(1.0, style.bgBottom);
        lp.fillRect(layer.rect(), grad);
        lp.setCompositionMode(QPainter::CompositionMode_DestinationIn);
        lp.drawPixmap(layer.rect(), mask);
        lp.end();
        return layer;
    }
}

RoleComboBoxItem::RoleComboBoxItem(const QString &role, int number, QSize size)
    : m_role(role), m_number(number), m_size(size)
{
    setRole(role);
    this->setFlag(QGraphicsItem::ItemIgnoresParentOpacity);
    // 设备像素分辨率自动缓存:柔光的 32 次 drawText 是大头,缓存后 paint 几乎 0 成本;
    // 视图缩放时 Qt 按新分辨率重建,setRole 通过 update() 自动失效。
    setCacheMode(QGraphicsItem::DeviceCoordinateCache);
}

QString RoleComboBoxItem::getRole() const
{
    return m_role;
}

void RoleComboBoxItem::setRole(const QString &role)
{
    m_role = role;

    // 防御:服务端在某些 edge case 下可能 broadcast 空 role —— 例如国战 +
    // 暗将翻面后,BasaraMode::getMappedRole 对非 wei/shu/wu/qun 的 kingdom
    // (god、扩展势力等)落进 QMap 默认值返回空串,被 setPlayerProperty("role","")
    // 后 broadcast。空串走下面任一分支都会拼出 "roles/-5.png" / "roles/.png" 这种
    // 非法路径(印章分支拿不到 style 也会回落到 load)。这里直接短路,保留之前的图
    // (通常是构造时的 unknown)。治本(让 mapped role 永不为空 / 翻面流程兜底)
    // 在服务端,这里只防御。
    if (role.isEmpty())
        return;

    // 普通模式四身份 / 3v3 两身份用矢量印章底(鸡蛋形遮罩 + 渐变 + 羽化)取代原图:
    // 这些 <role>-N.png 已被印章替代,且 modded 资源里多半根本不存在——若仍调
    // load() 会弹「不能载入图片」警告框。故对印章身份不 load 原图,直接按 m_size
    // 定下 boundingRect 并预渲染印章缓存;其余身份(国战 / unknown)仍走原图。
    RoleSealStyle style;
    if (roleSealStyle(m_role, m_number, style)) {
        m_sealBg = buildSealBackground(style, m_size);
        if (m_sealBg.isNull()) {
            // 印章遮罩 mask@2x.png 不在资源里时 buildSealBackground 返回空:
            // 此时不能按印章分支定尺寸,否则 _m_mainPixmap 仍是构造期的 unknown
            // 图,身份揭晓后按钮依旧显示 unknown(无法显示身份、点它也没有变化)。
            // 回退到原图路径,身份至少能正常显示。
            if (m_number != 0 && role != "unknown")
                load(QString("image/system/roles/%1-%2.png").arg(m_role).arg(m_number), m_size, false);
            else
                load(QString("image/system/roles/%1.png").arg(m_role), m_size, false);
        } else {
            _m_width = m_size.width();
            _m_height = m_size.height();
            prepareGeometryChange();
        }
    } else {
        m_sealBg = QPixmap();
        if (m_number != 0 && role != "unknown")
            load(QString("image/system/roles/%1-%2.png").arg(m_role).arg(m_number), m_size, false);
        else
            load(QString("image/system/roles/%1.png").arg(m_role), m_size, false);
    }
    // 触发 DeviceCoordinateCache 失效 —— 身份 / 印章底刚变,缓存里还是旧的画面。
    update();
}

void RoleComboBoxItem::mousePressEvent(QGraphicsSceneMouseEvent *)
{
    emit clicked();
}

QRectF RoleComboBoxItem::boundingRect() const
{
    // 矢量印章四边各外扩 kSealExpand 像素,boundingRect 须同步放大,否则印章
    // 溢出名义矩形的那一圈会留下重绘残影。非印章身份维持基类的名义尺寸。
    if (m_sealBg.isNull())
        return QSanSelectableItem::boundingRect();
    return QRectF(-kSealExpand, -kSealExpand,
                  _m_width + 2 * kSealExpand, _m_height + 2 * kSealExpand);
}

void RoleComboBoxItem::paint(QPainter *painter, const QStyleOptionGraphicsItem *option, QWidget *widget)
{
    FpsCounters::paintRoleSeal.fetch_add(1, std::memory_order_relaxed);
    FpsCounters::paintTotalInstrumented.fetch_add(1, std::memory_order_relaxed);
    FpsPaintTimer _fpst(FpsCounters::nsRoleSeal);
    RoleSealStyle style;
    const QRectF rect = boundingRect();
    // m_sealBg 仅普通模式四身份、3v3 两身份非空;国战 / unknown 仍走原图。
    if (m_sealBg.isNull() || rect.isEmpty() || !roleSealStyle(m_role, m_number, style)) {
        QSanSelectableItem::paint(painter, option, widget);
        return;
    }

    painter->save();
    painter->setRenderHints(QPainter::Antialiasing | QPainter::TextAntialiasing
                            | QPainter::SmoothPixmapTransform);

    // 印章底(预渲染:鸡蛋形 + 径向渐变 + 羽化);rect 已含四边各 kSealExpand 外扩。
    painter->drawPixmap(rect, m_sealBg, QRectF(m_sealBg.rect()));

    // 身份名:两字竖向堆叠,隶书 + 加粗,字间距压到最小,整体居中(定位见下方注释)。
    QFont font = painter->font();
    QStringList roleFonts = QStringList() << QStringLiteral("隶书")
                                          << QStringLiteral("华文隶书")
                                          << QStringLiteral("LiSu")
                                          << QStringLiteral("SimLi");
#ifdef ANDROID
    QString roleFamily = androidResolveFontFamily(roleFonts);
    if (!roleFamily.isEmpty())
        font.setFamily(roleFamily);
    else
#endif
        font.setFamilies(roleFonts);
    font.setBold(true);
    font.setPixelSize(qMax(1, qRound(_m_height * 0.62) + 2));   // 按名义高度算字号,再 +2px
    painter->setFont(font);

    const QString c0 = style.text.mid(0, 1);
    const QString c1 = style.text.mid(1, 1);
    const QFontMetricsF fm(font);
    const QRectF ink0 = fm.tightBoundingRect(c0);
    const QRectF ink1 = fm.tightBoundingRect(c1);
    const qreal gap = 0.0;                                 // 字间距:最小
    const qreal blockH = ink0.height() + gap + ink1.height();
    const qreal cx = rect.center().x() + 1.0;   // 整体微调:鸡蛋形遮罩视觉重心略偏左,右移 1px 配平
    const qreal top = rect.center().y() - blockH / 2.0 - 1.0;   // 文字整体上移 1px

    // 竖向:tightBoundingRect 以基线为原点,top() 是墨迹顶相对基线的偏移(负值);
    // 其墨迹高度准确,据此把两字墨迹紧贴堆叠、整体竖向居中。
    // 横向:不用 tightBoundingRect —— 它按字形轮廓实测,与 drawText 实际排版用的
    // 度量不是同一套,对个别字(主/公/奸)给出的 left()/width() 有偏差,会让字
    // 看着偏左。改用 horizontalAdvance(drawText 排版用的字身宽度)按字身框居中,
    // 逐字稳定,且与字平时的样子一致。
    const qreal adv0 = fm.horizontalAdvance(c0);
    const qreal adv1 = fm.horizontalAdvance(c1);
    const QPointF p0(cx - adv0 / 2.0, top - ink0.top());
    const QPointF p1(cx - adv1 / 2.0, top + ink0.height() + gap - ink1.top());

    // 文字背后的浅白色柔光:同字形沿两圈偏移多次描半透明白,叠成发光光晕。
    static const qreal dirs[8][2] = {
        { 1, 0 }, { -1, 0 }, { 0, 1 }, { 0, -1 },
        { 0.7, 0.7 }, { -0.7, 0.7 }, { 0.7, -0.7 }, { -0.7, -0.7 }
    };
    const qreal glowR[2] = { _m_height * 0.05, _m_height * 0.10 };
    const int glowA[2] = { 34, 20 };
    for (int ring = 0; ring < 2; ++ring) {
        painter->setPen(QColor(255, 255, 255, glowA[ring]));
        for (int d = 0; d < 8; ++d) {
            const QPointF off(glowR[ring] * dirs[d][0], glowR[ring] * dirs[d][1]);
            painter->drawText(p0 + off, c0);
            painter->drawText(p1 + off, c1);
        }
    }

    // 正文
    painter->setPen(style.ink);
    painter->drawText(p0, c0);
    painter->drawText(p1, c1);

    painter->restore();
}

RoleComboBox::RoleComboBox(QGraphicsItem *parent)
    : QGraphicsObject(parent)
{
    int index = Sanguosha->getRoleIndex();
    QSize size(S_ROLE_COMBO_BOX_WIDTH, S_ROLE_COMBO_BOX_HEIGHT);
    m_currentRole = new RoleComboBoxItem("unknown", index, size);
    m_currentRole->setParentItem(this);
    connect(m_currentRole, SIGNAL(clicked()), this, SLOT(expand()));
    if (ServerInfo.EnableHegemony)
        items << new RoleComboBoxItem("lord", index, size);
    items << new RoleComboBoxItem("loyalist", index, size)
        << new RoleComboBoxItem("rebel", index, size)
        << new RoleComboBoxItem("renegade", index, size);
    for (int i = 0; i < items.length(); i++) {
        RoleComboBoxItem *item = items.at(i);
        item->setPos(0, (i + 1) * (S_ROLE_COMBO_BOX_HEIGHT + S_ROLE_COMBO_BOX_GAP));
        item->setZValue(1.0);
    }
    foreach (RoleComboBoxItem *item, items) {
        item->setParentItem(this);
        item->hide();
        connect(item, SIGNAL(clicked()), this, SLOT(collapse()));
    }
}

void RoleComboBox::paint(QPainter *, const QStyleOptionGraphicsItem *, QWidget *)
{
}

QRectF RoleComboBox::boundingRect() const
{
    if (items.isEmpty())
        return QRect(0, 0, 0, 0);
    else
        return items[0]->boundingRect();
}

void RoleComboBox::collapse()
{
    disconnect(m_currentRole, SIGNAL(clicked()), this, SLOT(collapse()));
    connect(m_currentRole, SIGNAL(clicked()), this, SLOT(expand()));
    RoleComboBoxItem *clicked_item = qobject_cast<RoleComboBoxItem *>(sender());
    foreach(RoleComboBoxItem *item, items) item->hide();
    m_currentRole->setRole(clicked_item->getRole());
}

void RoleComboBox::expand()
{
    foreach(RoleComboBoxItem *item, items)
        item->show();
    m_currentRole->setRole("unknown");
    connect(m_currentRole, SIGNAL(clicked()), this, SLOT(collapse()));
}

void RoleComboBox::toggle()
{
    Q_ASSERT(!_m_fixedRole.isEmpty());
    if (!isEnabled()) return;
    QString displayed = m_currentRole->getRole();
    if (displayed == "unknown")
        m_currentRole->setRole(_m_fixedRole);
    else
        m_currentRole->setRole("unknown");
}

void RoleComboBox::fix(const QString &role)
{
    if (_m_fixedRole.isEmpty()) {
        disconnect(m_currentRole, SIGNAL(clicked()), this, SLOT(expand()));
        connect(m_currentRole, SIGNAL(clicked()), this, SLOT(toggle()));
    }
    m_currentRole->setRole(role);
    _m_fixedRole = role;
    // delete all
    foreach(RoleComboBoxItem *item, items){
		delete item;
	}
    items.clear();
}


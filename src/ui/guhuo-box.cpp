#include "guhuo-box.h"
#include "carditem.h"
#include "engine.h"
#include "client.h"
#include "clientplayer.h"
#include "skin-bank.h"
#include "qsan-frame.h"

#include <QPainter>
#include <QPropertyAnimation>

const int GuhuoBox::kCardW = 93;   // 卡牌常规宽(同观星框 kCardW)
const int GuhuoBox::kCardH = 130;  // 卡牌常规高

GuhuoBox::GuhuoBox()
    : QSanSelectableItem(false), m_card(nullptr), m_flip(0)
{
    // 框尺寸 = 一张卡 + 提示框统一留白(顶部多让出标题区)。
    _m_width  = kCardW + 2 * (QSanFrame::kBorder + QSanFrame::kPad);
    _m_height = kCardH + (QSanFrame::kBorder + QSanFrame::kPad + QSanFrame::kTitleH)
                + (QSanFrame::kBorder + QSanFrame::kPad);
    // 以中心为原点,便于 RoomScene 直接 setPos 到桌面中心。
    setTransform(QTransform::fromTranslate(-_m_width / 2.0, -_m_height / 2.0));
    prepareGeometryChange();
    // 纯展示:不接受鼠标事件,质疑选择框/按钮照常可点。
    setAcceptedMouseButtons(Qt::NoButton);
}

QString GuhuoBox::translatedDeclared(const QString &raw) const
{
    // 濒死求桃语境声明的是「桃或酒」。
    if (raw == QStringLiteral("peach+analeptic"))
        return tr("Peach or Analeptic");
    QString name = raw;
    if (name == QStringLiteral("normal_slash"))
        name = QStringLiteral("slash");
    return Sanguosha->translate(name);
}

void GuhuoBox::paint(QPainter *painter, const QStyleOptionGraphicsItem *, QWidget *)
{
    QSanFrame::paintFrame(painter, QRectF(0, 0, _m_width, _m_height), m_title);

    const QRectF slot(QSanFrame::kBorder + QSanFrame::kPad,
                      QSanFrame::kBorder + QSanFrame::kPad + QSanFrame::kTitleH,
                      kCardW, kCardH);
    QSanFrame::paintSlot(painter, slot);

    // 真牌牌面由子 CardItem 绘制;翻转后半程起不再画牌背。
    if (m_card && m_flip >= 0.5)
        return;

    // 翻转前半程:牌背水平挤压 1→0。纯声明阶段(无真牌)恒为满幅。
    const qreal sx = m_card ? (1.0 - 2.0 * m_flip) : 1.0;
    if (sx <= 0.001)
        return;

    painter->save();
    painter->setRenderHints(QPainter::Antialiasing | QPainter::SmoothPixmapTransform
                            | QPainter::TextAntialiasing);
    const QPointF c = slot.center();
    painter->translate(c);
    painter->scale(sx, 1.0);
    painter->translate(-c);

    QPixmap back = G_ROOM_SKIN.getPixmap(QStringLiteral("handCardBack"), QString(), true);
    if (!back.isNull())
        painter->drawPixmap(slot, back, QRectF(back.rect()));
    else
        painter->fillRect(slot, QColor(20, 22, 14));

    // 声明文字只在纯声明阶段(尚无真牌)显示,翻转过程中不画。
    if (!m_card && !m_declaredText.isEmpty()) {
        const QRectF band(slot.left(), slot.center().y() - 32, slot.width(), 64);
        painter->fillRect(band, QColor(0, 0, 0, 175));
        QFont f;
        QStringList guhuoFonts = QStringList() << QStringLiteral("微软雅黑")
                                               << QStringLiteral("Microsoft YaHei");
#ifdef ANDROID
        QString guhuoFamily = androidResolveFontFamily(guhuoFonts);
        if (!guhuoFamily.isEmpty())
            f.setFamily(guhuoFamily);
        else
#endif
            f.setFamilies(guhuoFonts);
        f.setPixelSize(14);
        f.setBold(true);
        painter->setFont(f);
        painter->setPen(QColor(232, 210, 150));
        painter->drawText(band, Qt::AlignCenter | Qt::TextWordWrap, m_declaredText);
    }
    painter->restore();
}

void GuhuoBox::setFlip(qreal v)
{
    m_flip = v;
    if (m_card) {
        const bool faceUp = v >= 0.5;
        m_card->setVisible(faceUp);
        if (faceUp) {
            // 后半程:真牌水平展开 0→1,绕卡牌中心缩放。
            const qreal sx = qMax(0.0001, 2.0 * v - 1.0);
            const qreal cw = G_COMMON_LAYOUT.m_cardNormalWidth;
            const qreal ch = G_COMMON_LAYOUT.m_cardNormalHeight;
            m_card->setTransform(QTransform::fromTranslate(-cw / 2.0, -ch / 2.0)
                                 * QTransform::fromScale(sx, 1.0));
        }
    }
    update();
}

void GuhuoBox::doGuhuoBox(const QString &phase, const QString &yuji,
                          const QString &declared, int real_id)
{
    if (phase == QStringLiteral("clear")) {
        hide();
        if (m_card) {
            m_card->deleteLater();
            m_card = nullptr;
        }
        m_flip = 0;
        return;
    }

    // declare / reveal 都带于吉与声明信息,据此(重)设标题与声明文字。
    const ClientPlayer *p = ClientInstance ? ClientInstance->getPlayer(yuji) : nullptr;
    const QString who = p ? Sanguosha->translate(p->getGeneralName()) : QString();
    m_title = tr("%1 invokes Guhuo").arg(who);
    m_declaredText = tr("Declared: %1").arg(translatedDeclared(declared));

    if (phase == QStringLiteral("declare")) {
        if (m_card) {
            m_card->deleteLater();
            m_card = nullptr;
        }
        m_flip = 0;
        show();
        update();
    } else if (phase == QStringLiteral("reveal")) {
        const Card *card = Sanguosha->getCard(real_id);
        if (card == nullptr)
            return;
        if (m_card) {
            m_card->deleteLater();
            m_card = nullptr;
        }
        m_card = new CardItem(card);
        m_card->setParentItem(this);
        m_card->setFlag(QGraphicsItem::ItemIsMovable, false);
        m_card->setAcceptedMouseButtons(Qt::NoButton);
        m_card->setAutoBack(false);
        m_card->setPos(QSanFrame::kBorder + QSanFrame::kPad + kCardW / 2.0,
                       QSanFrame::kBorder + QSanFrame::kPad + QSanFrame::kTitleH + kCardH / 2.0);
        m_card->setVisible(false);
        show();

        QPropertyAnimation *anim = new QPropertyAnimation(this, "flip");
        anim->setStartValue(0.0);
        anim->setEndValue(1.0);
        anim->setDuration(360);
        anim->setEasingCurve(QEasingCurve::InOutQuad);
        anim->start(QAbstractAnimation::DeleteWhenStopped);
    }
}

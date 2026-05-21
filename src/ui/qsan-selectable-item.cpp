#include "qsan-selectable-item.h"
#include "ui-utils.h"

#include <QFile>

QSanSelectableItem::QSanSelectableItem(const QString &filename, bool center_as_origin)
{
    markable = false;
    marked = false;
    // _load 已按 dpr 算好 _m_width/_m_height,不要再覆盖 —— @2x 素材 pixmap.width()
    // 是物理像素,直接赋值会把逻辑尺寸放大一倍。
    load(filename, center_as_origin);
}

bool QSanSelectableItem::load(const QString &filename, bool center_as_origin)
{
    return _load(filename, QSize(), false, center_as_origin);
}

bool QSanSelectableItem::load(const QString &filename, QSize size, bool center_as_origin)
{
    return _load(filename, size, true, center_as_origin);
}

bool QSanSelectableItem::_load(const QString &filename, QSize size, bool useNewSize, bool center_as_origin)
{
    // 优先 @2x:存在 <名>@2x.<扩展> 时加载它并打 dpr=2,逻辑尺寸不变只是更清晰。
    QString actualFile = filename;
    qreal dpr = 1.0;
    const int dot = filename.lastIndexOf('.');
    if (dot > 0) {
        const QString hd = filename.left(dot) + "@2x" + filename.mid(dot);
        if (QFile::exists(hd)) {
            actualFile = hd;
            dpr = 2.0;
        }
    }
    bool success = _m_mainPixmap.load(actualFile);
    if (success && dpr != 1.0)
        _m_mainPixmap.setDevicePixelRatio(dpr);

    if (success) {
        if (useNewSize) {
            _m_width = size.width();
            _m_height = size.height();
        } else {
            _m_width = _m_mainPixmap.width() / dpr;
            _m_height = _m_mainPixmap.height() / dpr;
        }
        if (center_as_origin) {
            resetTransform();
            setTransform(QTransform::fromTranslate(-_m_width / 2, -_m_height / 2), true);
        } else
            this->prepareGeometryChange();
    } else {
        QImageReader reader(filename);
        QString warning = tr("Can not load image %1[%2], error string is %3")
            .arg(filename).arg(metaObject()->className()).arg(reader.errorString());
        QMessageBox::warning(nullptr, tr("Warning"), warning);
    }
    return success;
}

void QSanSelectableItem::setPixmap(const QPixmap &pixmap)
{
    _m_mainPixmap = pixmap;
    prepareGeometryChange();
}

QSanSelectableItem::QSanSelectableItem(bool center_as_origin)
    : markable(false), marked(false)
{
    if (center_as_origin) {
        resetTransform();
        setTransform(QTransform::fromTranslate(-_m_mainPixmap.width() / 2, -_m_mainPixmap.height() / 2), true);
    }
    _m_width = _m_height = 0;
}

QRectF QSanSelectableItem::boundingRect() const
{
    return QRectF(0, 0, _m_width, _m_height);
}

void QSanSelectableItem::makeGray()
{
    QSanUiUtils::makeGray(_m_mainPixmap);
}

void QSanSelectableItem::scaleSmoothly(qreal ratio)
{
    QTransform trans = transform();
    trans.scale(ratio, ratio);
    setTransform(trans);
}

void QSanSelectableItem::paint(QPainter *painter, const QStyleOptionGraphicsItem *, QWidget *)
{
    painter->drawPixmap(QRect(0, 0, _m_width, _m_height), _m_mainPixmap);
}

QVariant QSanSelectableItem::itemChange(GraphicsItemChange change, const QVariant &value)
{
    if (change == ItemSelectedHasChanged) {
        if (value.toBool()) {
            QGraphicsColorizeEffect *effect = new QGraphicsColorizeEffect(this);
            effect->setColor(QColor(0xCC, 0x00, 0x00));
            setGraphicsEffect(effect);
        } else
            setGraphicsEffect(nullptr);

        emit selected_changed();
    } else if (change == ItemEnabledHasChanged) {
        emit enable_changed();
    }

    return QGraphicsObject::itemChange(change, value);
}

bool QSanSelectableItem::isMarked() const
{
    return markable && marked;
}

bool QSanSelectableItem::isMarkable() const
{
    return markable;
}

void QSanSelectableItem::mark(bool marked)
{
    if (markable) {
        if (this->marked != marked) {
            this->marked = marked;
            emit mark_changed();
        }
    }
}

void QSanSelectableItem::setMarkable(bool markable)
{
    this->markable = markable;
}


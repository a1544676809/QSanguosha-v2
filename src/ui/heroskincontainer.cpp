#include "heroskincontainer.h"
#include "skinitem.h"
#include "qsanbutton.h"
#include "settings.h"
#include "generic-cardcontainer-ui.h"
#include "engine.h"
#include "vfs.h"

#include <QPainter>
#include <QCursor>
#include <QDir>
#include <QFile>
#include <QTextStream>
#include <QScrollBar>
#include <QGraphicsSceneWheelEvent>
#include <QGraphicsTextItem>
#include <algorithm>

const char *HEROSKIN_PIXMAP_PATH = "image/heroskin/fullskin/generals/full";
const char *KINGDOM_COLORMASK_PIXMAP_PATH = "image/fullskin/kingdom/frame/dashboard/%1.png";

const int LEFT_MARGIN = 5;
const int AVAILABLE_AREA_WIDTH = 400;
const int Y_STEP = 12;
const int Y_START_POS = 32;

const int SKIN_ITEM_WIDTH = SKIN_ITEM_AREA.width();
const int SKIN_ITEM_HEIGHT = SKIN_ITEM_AREA.height();

const QRegExp SKIN_FILE_NAME_PATTERN = QRegExp(".*_(\\d+)\\.(png|jpg)$");

HeroSkinContainer *HeroSkinContainer::m_currentTopMostContainer = nullptr;
QMap<QString, QStringList> HeroSkinContainer::m_generalToSkinFiles;
QMap<QString, bool> HeroSkinContainer::m_generalToHasSkin;

HeroSkinContainer::HeroSkinContainer(const QString &generalName,
    const QString &kingdom, QGraphicsItem *parent/* = 0*/)
    : QGraphicsObject(parent), m_generalName(generalName),
    m_backgroundPixmap("image/system/heroskin-container.png"),
    m_vScrollBar(nullptr), m_oldScrollValue(0)
{
    Q_UNUSED(kingdom);   // 保留参数以兼容调用方;当前没用上
    setFlag(ItemIsMovable);
    setCursor(Qt::ArrowCursor);

    // 只保留关闭按钮，位置需要根据新的容器大小调整
    QSanButton *closeButton = new QSanButton("card_container", "close", this);
    closeButton->setPos(387, 5);
    connect(closeButton, SIGNAL(clicked()), this, SLOT(close()));

    // 删除了势力图标和武将名称的显示

    initSkins();
    fillSkins();
}

bool HeroSkinContainer::hasSkin(const QString &generalName)
{
    if (!m_generalToHasSkin.contains(generalName)) {
        QStringList files = HeroSkinContainer::getHeroSkinFiles(generalName);
        foreach (const QString &file, files) {
            if (SKIN_FILE_NAME_PATTERN.exactMatch(file)) {
                m_generalToHasSkin[generalName] = true;
                break;
            }
        }
    }

    return m_generalToHasSkin[generalName];
}

int HeroSkinContainer::getNextSkinIndex(const QString &generalName, int skinIndex)
{
    int result = skinIndex;

    QStringList files = HeroSkinContainer::getHeroSkinFiles(generalName);
    foreach (const QString &file, files) {
        if (SKIN_FILE_NAME_PATTERN.exactMatch(file)) {
            int num = SKIN_FILE_NAME_PATTERN.capturedTexts().at(1).toInt();
            if (num > skinIndex) {
                result = num;
                break;
            }
        }
    }

    return result;
}

bool caseInsensitiveLessThan(const QString &s1, const QString &s2)
{
    int s1Length = s1.length();
    int s2Length = s2.length();

    if (s1Length > s2Length) {
        return false;
    }
    else if (s1Length == s2Length) {
        return s1.toLower() < s2.toLower();
    }
    else {
        return true;
    }
}

QStringList HeroSkinContainer::getHeroSkinFiles(const QString &generalName)
{
    // 获取实际使用的武将名（考虑setImage功能）
    QString actualGeneralName = generalName;
    const General *general = Sanguosha->getGeneral(generalName);
    if (general && !general->getImage().isEmpty()) {
        actualGeneralName = general->getImage();
    }
    
    // 使用实际武将名作为缓存key
    QString cacheKey = generalName + "_" + actualGeneralName;
    
    if (!m_generalToSkinFiles.contains(cacheKey)) {
        QDir dir(HEROSKIN_PIXMAP_PATH);
        // 同时扫描 png 和 jpg 文件，使用实际武将名
        QStringList nameFilters;
        nameFilters << QString("%1_*.png").arg(actualGeneralName) 
                    << QString("%1_*.jpg").arg(actualGeneralName);
        dir.setNameFilters(nameFilters);
        QStringList heroSkinFiles = dir.entryList(QDir::Files | QDir::NoDotAndDotDot);
        if (!heroSkinFiles.isEmpty()) {
            std::sort(heroSkinFiles.begin(), heroSkinFiles.end(), caseInsensitiveLessThan);
            m_generalToSkinFiles[cacheKey] = heroSkinFiles;
        }
    }

    return m_generalToSkinFiles[cacheKey];
}

void HeroSkinContainer::initSkins()
{
    //dummyRectItem对象的用途是作为SkinItem对象们的滚动剪切区域
    QGraphicsRectItem *dummyRectItem = new QGraphicsRectItem(QRectF(LEFT_MARGIN, 35,
        AVAILABLE_AREA_WIDTH, 174), this);
    dummyRectItem->setFlag(ItemHasNoContents);
    dummyRectItem->setFlag(ItemClipsChildrenToShape);

    int skinIndexUsed = Config.value(QString("HeroSkin/%1").arg(m_generalName), 0).toInt();
    createSkinItem(skinIndexUsed, dummyRectItem, true);

    QStringList files = getHeroSkinFiles(m_generalName);
    foreach (const QString &file, files) {
        if (SKIN_FILE_NAME_PATTERN.exactMatch(file)) {
            int skinIndex = SKIN_FILE_NAME_PATTERN.capturedTexts().at(1).toInt();
            if (skinIndexUsed != skinIndex) {
                createSkinItem(skinIndex, dummyRectItem);
            }
        }
    }

    //默认武将皮肤
    if (0 != skinIndexUsed) {
        createSkinItem(0, dummyRectItem);
    }
}

void HeroSkinContainer::createSkinItem(int skinIndex, QGraphicsItem *parent, bool used/* = false*/)
{
    // 获取实际使用的武将名（考虑setImage功能）
    QString actualGeneralName = m_generalName;
    const General *general = Sanguosha->getGeneral(m_generalName);
    if (general && !general->getImage().isEmpty()) {
        actualGeneralName = general->getImage();
    }
    
    // 构建皮肤图片路径(统一资源层 VFS,addon 资源包优先)
    QString generalIconPath;
    if (skinIndex == 0) {
        // 默认皮肤 - 尝试 jpg 和 png，使用实际武将名
        generalIconPath = VFS::resolveOrSelf(
            QString("image/fullskin/generals/full/%1.jpg").arg(actualGeneralName));
        if (!QFile::exists(generalIconPath)) {
            generalIconPath = VFS::resolveOrSelf(
                QString("image/fullskin/generals/full/%1.png").arg(actualGeneralName));
        }
    } else {
        // 其他皮肤 - 尝试 png 和 jpg，使用实际武将名
        generalIconPath = VFS::resolveOrSelf(
            QString("image/heroskin/fullskin/generals/full/%1_%2.png")
                .arg(actualGeneralName).arg(skinIndex));
        if (!QFile::exists(generalIconPath)) {
            generalIconPath = VFS::resolveOrSelf(
                QString("image/heroskin/fullskin/generals/full/%1_%2.jpg")
                    .arg(actualGeneralName).arg(skinIndex));
        }
    }
    
    // 检查文件是否存在
    if (QFile::exists(generalIconPath)) {
        // 使用固定的裁剪区域
        QRect clipRegion(0, 0, 200, 290);
        
        SkinItem *skinItem = new SkinItem(generalIconPath, clipRegion,
            skinIndex, used, parent);
        connect(skinItem, SIGNAL(clicked(int)),
            this, SLOT(skinSelected(int)));
        m_skins << skinItem;
        m_skinIndexToItem[skinIndex] = skinItem;
    }
}

void HeroSkinContainer::fillSkins()
{
    int skinCount = m_skins.count();
    if (0 == skinCount) {
        return;
    }

    int columns = (skinCount > 3) ? 3 : skinCount;
    int rows = skinCount / columns;
    if (skinCount % columns != 0) {
        ++rows;
    }

    if (skinCount > 3) {
        m_vScrollBar = new QScrollBar(Qt::Vertical);
        m_vScrollBar->setObjectName("sgsVSB");
        
        // 读取滚动条样式
        QFile file("qss/scroll.qss");
        if (file.open(QIODevice::ReadOnly)) {
            QTextStream stream(&file);
            m_vScrollBar->setStyleSheet(stream.readAll());
            file.close();
        }
        
        m_vScrollBar->setFocusPolicy(Qt::StrongFocus);
        connect(m_vScrollBar, SIGNAL(valueChanged(int)),
            this, SLOT(scrollBarValueChanged(int)));

        m_vScrollBar->setMaximum((rows - 1) * (SKIN_ITEM_HEIGHT + Y_STEP));
        m_vScrollBar->setPageStep(12 + (rows - 1) * 3);
        m_vScrollBar->setSingleStep(15 + (rows - 1) * 3);

        QGraphicsProxyWidget *scrollBarWidget = new QGraphicsProxyWidget(this);
        scrollBarWidget->setWidget(m_vScrollBar);
        scrollBarWidget->setGeometry(QRectF(391, 35, 10, 174));
    }

    int xStep = (AVAILABLE_AREA_WIDTH - columns * SKIN_ITEM_WIDTH) / (columns + 1);
    int xStartPos = LEFT_MARGIN + xStep;

    int x = xStartPos;
    int y = Y_START_POS;
    int skinItemIndex = 0;
    for (int i = 0; i < rows; ++i) {
        for (int j = 0; j < columns; ++j) {
            m_skins[skinItemIndex]->setPos(x, y);

            ++skinItemIndex;
            if (skinItemIndex >= skinCount) {
                return;
            }

            x += (SKIN_ITEM_WIDTH + xStep);
        }

        x = xStartPos;
        y += (SKIN_ITEM_HEIGHT + Y_STEP);
    }
}

QRectF HeroSkinContainer::boundingRect() const
{
    return QRectF(QPoint(0, 0), m_backgroundPixmap.size());
}

void HeroSkinContainer::paint(QPainter *painter, const QStyleOptionGraphicsItem *, QWidget *)
{
    // 绘制背景，如果背景图片尺寸不匹配，则缩放
    QRectF rect = boundingRect();
    if (m_backgroundPixmap.size() != rect.size().toSize()) {
        // 缩放背景图片以适应新尺寸
        painter->drawPixmap(rect.toRect(), m_backgroundPixmap.scaled(rect.size().toSize(), 
            Qt::IgnoreAspectRatio, Qt::SmoothTransformation));
    } else {
        painter->drawPixmap(0, 0, m_backgroundPixmap);
    }
}

void HeroSkinContainer::close()
{
    hide();
}

void HeroSkinContainer::skinSelected(int skinIndex)
{
    Config.beginGroup("HeroSkin");
    (0 == skinIndex) ? Config.remove(m_generalName)
        : Config.setValue(m_generalName, skinIndex);
    Config.endGroup();

    close();

    swapWithSkinItemUsed(skinIndex);

    if (nullptr != m_vScrollBar) {
        m_vScrollBar->setValue(0);
    }

    emit skin_changed(m_generalName);
}

void HeroSkinContainer::swapWithSkinItemUsed(int skinIndex)
{
    SkinItem *oldSkinItemUsed = m_skins.first();
    SkinItem *newSkinItemUsed = m_skinIndexToItem[skinIndex];
    oldSkinItemUsed->setUsed(false);
    newSkinItemUsed->setUsed(true);

    QPointF oldSkinItemUsedPos = oldSkinItemUsed->pos();
    QPointF newSkinItemUsedPos = newSkinItemUsed->pos();
    oldSkinItemUsed->setPos(newSkinItemUsedPos);
    newSkinItemUsed->setPos(oldSkinItemUsedPos);

    m_skins.swapItemsAt(0, m_skins.indexOf(newSkinItemUsed));
}

void HeroSkinContainer::mousePressEvent(QGraphicsSceneMouseEvent *)
{
    bringToTopMost();
}

void HeroSkinContainer::bringToTopMost()
{
    if (nullptr != m_currentTopMostContainer) {
        if (this == m_currentTopMostContainer) {
            return;
        }

        m_currentTopMostContainer->setZValue(m_currentTopMostContainer->m_originalZValue);
    }

    m_originalZValue = zValue();
    m_currentTopMostContainer = this;
    m_currentTopMostContainer->setZValue(UINT_MAX);
}

void HeroSkinContainer::wheelEvent(QGraphicsSceneWheelEvent *event)
{
    if (nullptr != m_vScrollBar) {
        int deltaValue = event->delta();
        int scrollBarValue = m_vScrollBar->value();
        scrollBarValue += (-deltaValue / 120) * m_vScrollBar->pageStep();
        m_vScrollBar->setValue(scrollBarValue);
    }
}

void HeroSkinContainer::scrollBarValueChanged(int newValue)
{
    int diff = newValue - m_oldScrollValue;
    foreach (SkinItem *skinItem, m_skins) {
        skinItem->moveBy(0, -diff);
    }

    m_oldScrollValue = newValue;
}

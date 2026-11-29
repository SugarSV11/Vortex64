#include "GameBrowser.h"
#include "Covers.h"
#include "Icons.h"
#include "Motion.h"
#include "Store.h"
#include "Strings.h"
#include "Theme.h"

#include <QAbstractItemView>
#include <QAbstractProxyModel>
#include <QApplication>
#include <QHeaderView>
#include <QKeyEvent>
#include <QLabel>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QPushButton>
#include <QScrollBar>
#include <QShortcut>
#include <QStackedLayout>
#include <QTimerEvent>
#include <QEasingCurve>
#include <algorithm>
#include <QVBoxLayout>

namespace Vortex
{
namespace
{
constexpr int Pad = 8;

QFont PixelFont(const QFont & Base, int Pixels, bool Bold = false)
{
    QFont Font = Base;
    Font.setPixelSize(Pixels);
    Font.setBold(Bold);
    return Font;
}

void PaintStar(QPainter * P, const QRect & R, bool On, bool Hot)
{
    const QColor Color = On ? T().Favorite : (Hot ? T().TextPrimary : T().TextDisabled);
    const qreal Ratio = P->device()->devicePixelRatioF();
    P->drawPixmap(R.topLeft(), IconPixmap(On ? Icon::Star : Icon::StarOutline, Color, R.width(), Ratio));
}
} // namespace

// ---------------------------------------------------------------- the card

QRect CardDelegate::CoverRect(const QRect & Card)
{
    const int Side = Card.width() - 2 * Pad;
    return QRect(Card.left() + Pad, Card.top() + Pad, Side, Side);
}

int CardDelegate::CardHeightFor(int Width)
{
    return Pad + (Width - 2 * Pad) + 10 + 40 + 2 + 20 + Pad;
}

QRect CardDelegate::StarRect(const QRect & Card)
{
    return QRect(Card.right() - Pad - 18, Card.bottom() - Pad - 20, 18, 18);
}

QSize CardDelegate::sizeHint(const QStyleOptionViewItem & Option, const QModelIndex &) const
{
    return QSize(Option.rect.width() > 0 ? Option.rect.width() : T().CardWidth, CardHeightFor(Option.rect.width() > 0 ? Option.rect.width() : T().CardWidth));
}

void CardDelegate::paint(QPainter * P, const QStyleOptionViewItem & Option, const QModelIndex & Index) const
{
    P->save();
    P->setRenderHint(QPainter::Antialiasing);
    P->setRenderHint(QPainter::SmoothPixmapTransform);
    const Tokens & K = T();
    const GameGrid * Grid = qobject_cast<const GameGrid *>(parent());
    // the entrance: the card rises into place while it appears, a little bigger than it ends
    const double In = Grid != nullptr ? Grid->IntroAmount(Index.row()) : 1.0;
    if (In <= 0.0)
    {
        P->restore();
        return;
    }
    if (In < 1.0)
    {
        P->setOpacity(In);
        const QPointF Middle = QRectF(Option.rect).center();
        P->translate(0, 18.0 * (1.0 - In));
        P->translate(Middle);
        const double Zoom = 0.94 + 0.06 * In;
        P->scale(Zoom, Zoom);
        P->translate(-Middle);
    }
    const QRect Card = Option.rect.adjusted(3, 3, -3, -3);
    const bool HoverState = Option.state & QStyle::State_MouseOver;
    const bool SelectedState = Option.state & QStyle::State_Selected;
    const double H = Grid != nullptr ? Grid->HoverAmount(Index.row()) : (HoverState ? 1.0 : 0.0);
    const double S = Grid != nullptr ? Grid->SelectAmount(Index.row()) : (SelectedState ? 1.0 : 0.0);
    const bool Favorite = Index.data(LibraryModel::FavoriteRole).toBool();
    auto Alpha = [](QColor C, double A) {
        C.setAlphaF(qBound(0.0, A, 1.0));
        return C;
    };

    // the cover rises towards the pointer and grows a little
    const QRectF Base = CoverRect(Card);
    const double Grow = 3.0 * H;
    const QRectF Cover = Base.adjusted(-Grow, -Grow - 5.0 * H, Grow, Grow - 5.0 * H);
    const double Radius = 10.0;

    // its shadow: wider and softer the higher it is; the selected one glows with the accent
    P->setPen(Qt::NoPen);
    for (int Layer = 6; Layer >= 1; Layer--)
    {
        const double Spread = Layer * (1.2 + 1.4 * H);
        P->setBrush(QColor(0, 0, 0, int(10 + 9 * H)));
        P->drawRoundedRect(Cover.adjusted(-Spread * 0.6, Spread * 0.4 + 2 + 4 * H, Spread * 0.6, Spread + 2 + 4 * H), Radius + Spread, Radius + Spread);
    }
    if (S > 0.0)
    {
        for (int Layer = 5; Layer >= 1; Layer--)
        {
            const double Spread = Layer * 2.2;
            P->setBrush(Alpha(K.Accent, 0.07 * S));
            P->drawRoundedRect(Cover.adjusted(-Spread, -Spread, Spread, Spread), Radius + Spread, Radius + Spread);
        }
    }

    // the cover, with rounded corners
    QPainterPath Shape;
    Shape.addRoundedRect(Cover, Radius, Radius);
    const QAbstractProxyModel * Proxy = qobject_cast<const QAbstractProxyModel *>(Index.model());
    const LibraryModel * Source = qobject_cast<const LibraryModel *>(Proxy ? Proxy->sourceModel() : Index.model());
    if (Source != nullptr)
    {
        const QModelIndex SourceIndex = Proxy ? Proxy->mapToSource(Index) : Index;
        const qreal Ratio = P->device()->devicePixelRatioF();
        const QPixmap Pix = Covers::Instance().Cover(Source->At(SourceIndex.row()), Base.size().toSize(), Ratio);
        P->save();
        P->setClipPath(Shape);
        P->fillRect(Cover, K.SurfaceElevated);
        P->drawPixmap(Cover, Pix, QRectF(Pix.rect()));
        // light that runs over it while the pointer is there
        if (H > 0.0)
        {
            QLinearGradient Gloss(Cover.topLeft(), Cover.bottomRight());
            Gloss.setColorAt(0.0, QColor(255, 255, 255, int(46 * H)));
            Gloss.setColorAt(0.45, QColor(255, 255, 255, int(8 * H)));
            Gloss.setColorAt(1.0, QColor(255, 255, 255, 0));
            P->fillRect(Cover, Gloss);
        }
        // the lower part darkens a little (the title is below it, the cover reads better)
        QLinearGradient Fade(Cover.topLeft(), Cover.bottomLeft());
        Fade.setColorAt(0.6, QColor(0, 0, 0, 0));
        Fade.setColorAt(1.0, QColor(0, 0, 0, 60));
        P->fillRect(Cover, Fade);
        P->restore();
    }
    // the edge: a thin light line, the accent ring when selected
    P->setBrush(Qt::NoBrush);
    P->setPen(QPen(QColor(255, 255, 255, int(22 + 40 * H)), 1));
    P->drawPath(Shape);
    if (S > 0.0)
    {
        P->setPen(QPen(Alpha(K.Accent, S), 2.0));
        P->drawRoundedRect(Cover.adjusted(-3, -3, 3, 3), Radius + 3, Radius + 3);
    }
    if (Option.state & QStyle::State_HasFocus && SelectedState && S < 0.5)
    {
        P->setPen(QPen(K.Accent, 1.5));
        P->drawRoundedRect(Cover.adjusted(-3, -3, 3, 3), Radius + 3, Radius + 3);
    }

    // title: up to two lines, brighter for the one in use
    const QRect TitleRect(Card.left() + Pad, int(Base.bottom()) + 10, Card.width() - 2 * Pad, 40);
    P->setFont(PixelFont(Option.font, 13, true));
    QColor TitleColor = K.TextSecondary;
    const double Lit = qMax(H, S);
    TitleColor.setRgb(int(TitleColor.red() + (K.TextPrimary.red() - TitleColor.red()) * (0.55 + 0.45 * Lit)), int(TitleColor.green() + (K.TextPrimary.green() - TitleColor.green()) * (0.55 + 0.45 * Lit)), int(TitleColor.blue() + (K.TextPrimary.blue() - TitleColor.blue()) * (0.55 + 0.45 * Lit)));
    P->setPen(TitleColor);
    QString Shown = Index.data(LibraryModel::NameRole).toString();
    const int Paren = Shown.lastIndexOf(QStringLiteral(" ("));
    if (Paren > 0 && Shown.endsWith(QLatin1Char(')')))
    {
        Shown = Shown.left(Paren);
    }
    const QFontMetrics FM(P->font());
    QString Elided = Shown;
    if (FM.boundingRect(TitleRect, Qt::TextWordWrap, Shown).height() > TitleRect.height())
    {
        const QStringList Words = Shown.split(' ');
        QString First;
        int Used = 0;
        for (; Used < Words.size(); Used++)
        {
            const QString Candidate = First.isEmpty() ? Words[Used] : First + ' ' + Words[Used];
            if (FM.horizontalAdvance(Candidate) > TitleRect.width())
            {
                break;
            }
            First = Candidate;
        }
        Elided = First + '\n' + FM.elidedText(Words.mid(Used).join(' '), Qt::ElideRight, TitleRect.width());
    }
    P->drawText(TitleRect, Elided.contains('\n') ? int(Qt::AlignLeft | Qt::AlignTop) : int(Qt::AlignLeft | Qt::AlignTop | Qt::TextWordWrap), Elided);
    // region
    const QRect Bottom(Card.left() + Pad, Card.bottom() - Pad - 20, Card.width() - 2 * Pad - 22, 20);
    PaintFlag(*P, QRectF(Bottom.left(), Bottom.center().y() - 5.5, 16, 11), (char)Index.data(LibraryModel::CountryRole).toInt());
    P->setFont(PixelFont(Option.font, 11));
    P->setPen(K.TextSecondary);
    P->drawText(QRect(Bottom.left() + 21, Bottom.top(), Bottom.width() - 21, Bottom.height()), Qt::AlignVCenter | Qt::AlignLeft, Index.data(LibraryModel::RegionRole).toString());
    // the empty star only where it can be used, so that the favourites stand out
    if (Favorite || H > 0.05 || SelectedState)
    {
        P->setOpacity((Favorite || SelectedState ? 1.0 : H) * In);
        PaintStar(P, StarRect(Card), Favorite, HoverState);
    }
    P->restore();
}

bool CardDelegate::editorEvent(QEvent * Event, QAbstractItemModel * Model, const QStyleOptionViewItem & Option, const QModelIndex & Index)
{
    if (Event->type() == QEvent::MouseButtonRelease)
    {
        const QMouseEvent * Mouse = static_cast<QMouseEvent *>(Event);
        if (Mouse->button() == Qt::LeftButton && StarRect(Option.rect.adjusted(3, 3, -3, -3)).adjusted(-4, -4, 4, 4).contains(Mouse->position().toPoint()))
        {
            const QString Path = Index.data(LibraryModel::PathRole).toString();
            Store::Instance().SetFavorite(Path, !Store::Instance().IsFavorite(Path));
            return true;
        }
    }
    return QStyledItemDelegate::editorEvent(Event, Model, Option, Index);
}

// ---------------------------------------------------------------- the rows

RowDelegate::RowDelegate(QObject * Parent, bool Compact) :
    QStyledItemDelegate(Parent),
    m_Compact(Compact)
{
}

QSize RowDelegate::sizeHint(const QStyleOptionViewItem & Option, const QModelIndex &) const
{
    return QSize(Option.rect.width(), m_Compact ? 28 : 42);
}

void RowDelegate::paint(QPainter * P, const QStyleOptionViewItem & Option, const QModelIndex & Index) const
{
    const Tokens & K = T();
    P->save();
    P->setRenderHint(QPainter::Antialiasing);
    const bool Selected = Option.state & QStyle::State_Selected;
    const bool Hover = Option.state & QStyle::State_MouseOver;
    if (Selected)
    {
        P->fillRect(Option.rect, K.Selected);
    }
    else if (Hover)
    {
        P->fillRect(Option.rect, K.Hover);
    }
    else
    {
        P->setPen(QColor(K.Border.red(), K.Border.green(), K.Border.blue(), 110));
        P->drawLine(Option.rect.bottomLeft(), Option.rect.bottomRight());
    }
    const QRect R = Option.rect;
    if (Selected && Index.column() == LibraryModel::ColName)
    {
        P->fillRect(QRect(R.left(), R.top(), 3, R.height()), K.Accent);
    }
    switch (Index.column())
    {
    case LibraryModel::ColName:
    {
        const int Thumb = ThumbSize();
        const QAbstractProxyModel * Proxy = qobject_cast<const QAbstractProxyModel *>(Index.model());
        const LibraryModel * Source = qobject_cast<const LibraryModel *>(Proxy ? Proxy->sourceModel() : Index.model());
        const QModelIndex SourceIndex = Proxy ? Proxy->mapToSource(Index) : Index;
        const QRect ThumbRect(R.left() + 10, R.center().y() - Thumb / 2, Thumb, Thumb);
        if (Source != nullptr)
        {
            const QPixmap Pix = Covers::Instance().Cover(Source->At(SourceIndex.row()), ThumbRect.size(), P->device()->devicePixelRatioF());
            const QSizeF Logical = QSizeF(Pix.size()) / Pix.devicePixelRatio();
            P->drawPixmap(QPointF(ThumbRect.center().x() - Logical.width() / 2.0 + 0.5, ThumbRect.center().y() - Logical.height() / 2.0 + 0.5), Pix);
        }
        QFont NameFont = PixelFont(Option.font, 13);
        NameFont.setWeight(m_Compact ? QFont::Normal : QFont::DemiBold);
        P->setFont(NameFont);
        P->setPen(K.TextPrimary);
        const QRect TextRect(ThumbRect.right() + 12, R.top(), R.right() - ThumbRect.right() - 16, R.height());
        P->drawText(TextRect, Qt::AlignVCenter | Qt::AlignLeft, QFontMetrics(P->font()).elidedText(Index.data(LibraryModel::NameRole).toString(), Qt::ElideRight, TextRect.width()));
        break;
    }
    case LibraryModel::ColRegion:
    {
        const char Country = (char)Index.data(LibraryModel::CountryRole).toInt();
        PaintFlag(*P, QRectF(R.left() + 8, R.center().y() - 5.5, 16, 11), Country);
        P->setFont(PixelFont(Option.font, 12));
        P->setPen(K.TextSecondary);
        P->drawText(QRect(R.left() + 30, R.top(), R.width() - 30, R.height()), Qt::AlignVCenter | Qt::AlignLeft, Index.data(LibraryModel::RegionRole).toString());
        break;
    }
    case LibraryModel::ColFavorite:
        PaintStar(P, QRect(R.center().x() - 9, R.center().y() - 9, 18, 18), Index.data(LibraryModel::FavoriteRole).toBool(), Hover);
        break;
    default:
        P->setFont(PixelFont(Option.font, 12));
        P->setPen(K.TextSecondary);
        P->drawText(R.adjusted(8, 0, -6, 0), Qt::AlignVCenter | Qt::AlignLeft, QFontMetrics(P->font()).elidedText(Index.data(Qt::DisplayRole).toString(), Qt::ElideRight, R.width() - 14));
        break;
    }
    P->restore();
}

bool RowDelegate::editorEvent(QEvent * Event, QAbstractItemModel * Model, const QStyleOptionViewItem & Option, const QModelIndex & Index)
{
    if (Index.column() == LibraryModel::ColFavorite && Event->type() == QEvent::MouseButtonRelease)
    {
        const QMouseEvent * Mouse = static_cast<QMouseEvent *>(Event);
        if (Mouse->button() == Qt::LeftButton)
        {
            const QString Path = Index.data(LibraryModel::PathRole).toString();
            Store::Instance().SetFavorite(Path, !Store::Instance().IsFavorite(Path));
            return true;
        }
    }
    return QStyledItemDelegate::editorEvent(Event, Model, Option, Index);
}

// ---------------------------------------------------------------- the grid

GameGrid::GameGrid(QWidget * Parent) :
    QListView(Parent)
{
    setViewMode(QListView::IconMode);
    setResizeMode(QListView::Adjust);
    setMovement(QListView::Static);
    setFlow(QListView::LeftToRight);
    setWrapping(true);
    setUniformItemSizes(true);
    setSpacing(0);
    setSelectionMode(QAbstractItemView::SingleSelection);
    setEditTriggers(QAbstractItemView::NoEditTriggers);
    setVerticalScrollMode(QAbstractItemView::ScrollPerPixel);
    setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    setFrameShape(QFrame::NoFrame);
    setMouseTracking(true);
    setItemDelegate(new CardDelegate(this));
    setContextMenuPolicy(Qt::CustomContextMenu);
    viewport()->setAutoFillBackground(false);
    setStyleSheet(QStringLiteral("QListView { background: transparent; border: 0; }"));
}

void GameGrid::UpdateGrid()
{
    // (room for the scroll bar is kept so that the cards do not jump when it appears)
    const int Available = width() - 2 * frameWidth() - verticalScrollBar()->sizeHint().width() - 6;
    if (Available <= 0)
    {
        return;
    }
    const int MinWidth = T().CardWidth;
    const int Columns = qMax(1, Available / MinWidth);
    const int Width = Available / Columns;
    setGridSize(QSize(Width, CardDelegate::CardHeightFor(Width)));
}

void GameGrid::resizeEvent(QResizeEvent * Event)
{
    QListView::resizeEvent(Event);
    UpdateGrid();
}

void GameGrid::mouseMoveEvent(QMouseEvent * Event)
{
    QListView::mouseMoveEvent(Event);
    const QModelIndex Index = indexAt(Event->position().toPoint());
    const int Row = Index.isValid() ? Index.row() : -1;
    if (Row != m_HoverRow)
    {
        // (the cursor changes only when the pointer goes onto or off a card, not on every move)
        if ((Row < 0) != (m_HoverRow < 0))
        {
            viewport()->setCursor(Row >= 0 ? Qt::PointingHandCursor : Qt::ArrowCursor);
        }
        m_HoverRow = Row;
        Kick();
    }
}

void GameGrid::leaveEvent(QEvent * Event)
{
    QListView::leaveEvent(Event);
    if (m_HoverRow >= 0)
    {
        viewport()->setCursor(Qt::ArrowCursor);
    }
    m_HoverRow = -1;
    Kick();
}

void GameGrid::showEvent(QShowEvent * Event)
{
    QListView::showEvent(Event);
    Intro();
}

void GameGrid::Intro()
{
    if (!Motion::Enabled() || !isVisible() || model() == nullptr || model()->rowCount() == 0)
    {
        m_Introducing = false;
        return;
    }
    const QModelIndex First = indexAt(QPoint(gridSize().width() / 2, gridSize().height() / 2));
    m_IntroFirst = First.isValid() ? First.row() : 0;
    m_IntroClock.start();
    m_Introducing = true;
    viewport()->update();
    Kick();
}

// 0..1 for each card: a short delay per place in the view, then a quick rise
double GameGrid::IntroAmount(int Row) const
{
    if (!m_Introducing)
    {
        return 1.0;
    }
    const int Place = Row - m_IntroFirst;
    if (Place < 0)
    {
        return 1.0;
    }
    const double Delay = std::min(Place, 18) * 28.0;
    const double T = (m_IntroClock.elapsed() - Delay) / 320.0;
    if (T <= 0.0)
    {
        return 0.0;
    }
    if (T >= 1.0)
    {
        return 1.0;
    }
    static const QEasingCurve Curve(QEasingCurve::OutCubic);
    return Curve.valueForProgress(T);
}

void GameGrid::Kick()
{
    if (m_Timer == 0)
    {
        m_Timer = startTimer(16, Qt::PreciseTimer);
    }
    Step();
}

void GameGrid::timerEvent(QTimerEvent * Event)
{
    if (Event->timerId() == m_Timer)
    {
        Step();
        return;
    }
    QListView::timerEvent(Event);
}

// Every animated card moves a step towards what it should be; the timer stops when all are still
void GameGrid::Step()
{
    if (model() == nullptr)
    {
        return;
    }
    const int Current = selectionModel() != nullptr && selectionModel()->currentIndex().isValid() ? selectionModel()->currentIndex().row() : -1;
    const int Rows = model()->rowCount();
    bool Moving = false;
    auto Advance = [&](QHash<int, double> & Values, int Target, double Rate) {
        if (Target >= 0 && !Values.contains(Target))
        {
            Values.insert(Target, 0.0);
        }
        for (auto It = Values.begin(); It != Values.end();)
        {
            if (It.key() >= Rows)
            {
                It = Values.erase(It);
                continue;
            }
            const double Goal = It.key() == Target ? 1.0 : 0.0;
            const double Next = Motion::Approach(It.value(), Goal, Rate);
            if (Next != It.value())
            {
                viewport()->update(visualRect(model()->index(It.key(), 0)));
                It.value() = Next;
            }
            if (Next != Goal)
            {
                Moving = true;
            }
            if (Next == 0.0 && Goal == 0.0)
            {
                It = Values.erase(It);
            }
            else
            {
                ++It;
            }
        }
    };
    Advance(m_Hover, m_HoverRow, 0.24);
    Advance(m_Select, Current, 0.2);
    if (m_Introducing)
    {
        if (m_IntroClock.elapsed() > 18 * 28 + 340)
        {
            m_Introducing = false;
        }
        else
        {
            Moving = true;
        }
        viewport()->update();
    }
    if (!Moving && m_Timer != 0)
    {
        killTimer(m_Timer);
        m_Timer = 0;
    }
}

// ---------------------------------------------------------------- the browser

GameBrowser::GameBrowser(LibraryProxy * Proxy, QWidget * Parent) :
    QWidget(Parent),
    m_Proxy(Proxy)
{
    m_Stack = new QStackedLayout(this);
    m_Stack->setContentsMargins(0, 0, 0, 0);

    m_Content = new QWidget(this);
    m_Views = new QStackedLayout(m_Content);
    m_Views->setContentsMargins(0, 0, 0, 0);
    m_Grid = new GameGrid(m_Content);
    m_Grid->setObjectName("VxGrid");
    m_Grid->setModel(Proxy);
    m_List = new QTreeView(m_Content);
    m_List->setModel(Proxy);
    m_List->setSelectionModel(m_Grid->selectionModel());
    m_RowDelegate = new RowDelegate(m_List);
    m_List->setItemDelegate(m_RowDelegate);
    m_List->setRootIsDecorated(false);
    m_List->setUniformRowHeights(true);
    m_List->setSortingEnabled(true);
    m_List->setAllColumnsShowFocus(true);
    m_List->setMouseTracking(true);
    m_List->setFrameShape(QFrame::NoFrame);
    m_List->setVerticalScrollMode(QAbstractItemView::ScrollPerPixel);
    m_List->setContextMenuPolicy(Qt::CustomContextMenu);
    m_List->setStyleSheet(QStringLiteral("QTreeView { background: transparent; border: 0; }"));
    QHeaderView * Header = m_List->header();
    Header->setStretchLastSection(false);
    Header->setSectionResizeMode(LibraryModel::ColName, QHeaderView::Stretch);
    Header->setSectionResizeMode(LibraryModel::ColRegion, QHeaderView::Fixed);
    Header->setSectionResizeMode(LibraryModel::ColSize, QHeaderView::Fixed);
    Header->setSectionResizeMode(LibraryModel::ColFormat, QHeaderView::Fixed);
    Header->setSectionResizeMode(LibraryModel::ColLast, QHeaderView::Fixed);
    Header->setSectionResizeMode(LibraryModel::ColPlayed, QHeaderView::Fixed);
    Header->setSectionResizeMode(LibraryModel::ColFavorite, QHeaderView::Fixed);
    Header->resizeSection(LibraryModel::ColRegion, 100);
    Header->resizeSection(LibraryModel::ColSize, 90);
    Header->resizeSection(LibraryModel::ColFormat, 90);
    Header->resizeSection(LibraryModel::ColLast, 170);
    Header->resizeSection(LibraryModel::ColPlayed, 120);
    Header->resizeSection(LibraryModel::ColFavorite, 44);
    Header->setSectionsClickable(true);
    Header->setHighlightSections(false);
    m_Views->addWidget(m_Grid);
    m_Views->addWidget(m_List);
    m_Stack->addWidget(m_Content);

    m_Empty = new QWidget(this);
    QVBoxLayout * EmptyLayout = new QVBoxLayout(m_Empty);
    EmptyLayout->addStretch(1);
    QLabel * Logo = new QLabel(m_Empty);
    Logo->setPixmap(LogoPixmap(64, T().TextDisabled, devicePixelRatioF()));
    Logo->setAlignment(Qt::AlignCenter);
    m_EmptyTitle = new QLabel(m_Empty);
    SetRole(m_EmptyTitle, "heading");
    m_EmptyTitle->setAlignment(Qt::AlignCenter);
    m_EmptySubtitle = new QLabel(m_Empty);
    SetRole(m_EmptySubtitle, "muted");
    m_EmptySubtitle->setAlignment(Qt::AlignCenter);
    m_EmptySubtitle->setWordWrap(true);
    m_EmptyButton = new QPushButton(m_Empty);
    m_EmptyButton->setProperty("vx", "primary");
    m_EmptyButton->setCursor(Qt::PointingHandCursor);
    EmptyLayout->setSpacing(10);
    EmptyLayout->addWidget(Logo);
    EmptyLayout->addWidget(m_EmptyTitle);
    EmptyLayout->addWidget(m_EmptySubtitle);
    EmptyLayout->addWidget(m_EmptyButton, 0, Qt::AlignCenter);
    EmptyLayout->addStretch(2);
    m_Stack->addWidget(m_Empty);
    connect(m_EmptyButton, &QPushButton::clicked, this, &GameBrowser::ActionRequested);

    Connect(m_Grid);
    Connect(m_List);
    connect(m_Proxy, &QAbstractItemModel::rowsInserted, this, &GameBrowser::UpdateEmpty);
    connect(m_Proxy, &QAbstractItemModel::rowsRemoved, this, &GameBrowser::UpdateEmpty);
    connect(m_Proxy, &QAbstractItemModel::modelReset, this, &GameBrowser::UpdateEmpty);
    connect(m_Proxy, &QAbstractItemModel::layoutChanged, this, &GameBrowser::UpdateEmpty);
    connect(m_Grid->selectionModel(), &QItemSelectionModel::currentChanged, this, [this](const QModelIndex & Current) {
        m_Grid->Kick();
        Q_EMIT Selected(PathAt(Current));
    });
    connect(m_Proxy, &QAbstractItemModel::modelReset, m_Grid, &GameGrid::Kick);
    connect(m_Proxy, &QAbstractItemModel::layoutChanged, m_Grid, &GameGrid::Kick);
    connect(&Covers::Instance(), &Covers::CoverReady, this, [this]() {
        m_Grid->viewport()->update();
        m_List->viewport()->update();
    });
    SetMode(QStringLiteral("grid"));
    UpdateEmpty();
}

void GameBrowser::Connect(QAbstractItemView * View)
{
    // Ctrl+D (or F) toggles the favourite of the current game from the keyboard
    for (const QKeySequence & Keys : {QKeySequence(Qt::CTRL | Qt::Key_D), QKeySequence(Qt::Key_F)})
    {
        QShortcut * Toggle = new QShortcut(Keys, View);
        Toggle->setContext(Qt::WidgetShortcut);
        connect(Toggle, &QShortcut::activated, this, [this]() {
            const QString Path = CurrentPath();
            if (!Path.isEmpty())
            {
                Store::Instance().SetFavorite(Path, !Store::Instance().IsFavorite(Path));
            }
        });
    }
    // (activated is emitted by the double click and by Return: connecting doubleClicked as well started the game twice)
    connect(View, &QAbstractItemView::activated, this, [this](const QModelIndex & Index) {
        if (Index.column() != LibraryModel::ColFavorite)
        {
            Q_EMIT Activated(PathAt(Index));
        }
    });
    connect(View, &QWidget::customContextMenuRequested, this, [this, View](const QPoint & Pos) {
        const QModelIndex Index = View->indexAt(Pos);
        if (Index.isValid())
        {
            View->setCurrentIndex(Index.sibling(Index.row(), 0));
            Q_EMIT ContextMenuRequested(PathAt(Index), View->viewport()->mapToGlobal(Pos));
        }
    });
}

QString GameBrowser::PathAt(const QModelIndex & Index) const
{
    return Index.isValid() ? Index.data(LibraryModel::PathRole).toString() : QString();
}

QString GameBrowser::CurrentPath() const
{
    return PathAt(m_Grid->selectionModel()->currentIndex());
}

void GameBrowser::SelectPath(const QString & Path)
{
    for (int Row = 0; Row < m_Proxy->rowCount(); Row++)
    {
        const QModelIndex Index = m_Proxy->index(Row, 0);
        if (Index.data(LibraryModel::PathRole).toString() == Path)
        {
            m_Grid->selectionModel()->setCurrentIndex(Index, QItemSelectionModel::ClearAndSelect | QItemSelectionModel::Rows);
            m_Grid->scrollTo(Index);
            m_List->scrollTo(Index);
            return;
        }
    }
}

void GameBrowser::SelectFirstIfNone()
{
    if (!CurrentPath().isEmpty() || m_Proxy->rowCount() == 0)
    {
        return;
    }
    const QModelIndex First = m_Proxy->index(0, 0);
    m_Grid->selectionModel()->setCurrentIndex(First, QItemSelectionModel::ClearAndSelect | QItemSelectionModel::Rows);
}

void GameBrowser::SetMode(const QString & Mode)
{
    m_Mode = Mode;
    const bool Grid = Mode == QLatin1String("grid");
    m_Views->setCurrentWidget(Grid ? static_cast<QWidget *>(m_Grid) : m_List);
    if (!Grid)
    {
        m_RowDelegate->SetCompact(Mode == QLatin1String("compact"));
        m_List->doItemsLayout();
    }
    else
    {
        m_Grid->UpdateGrid();
    }
    const QModelIndex Current = m_Grid->selectionModel()->currentIndex();
    if (Current.isValid())
    {
        m_Grid->scrollTo(Current);
        m_List->scrollTo(Current);
    }
}

void GameBrowser::FocusView()
{
    m_Views->currentWidget()->setFocus();
}

bool GameBrowser::EmptyShown() const
{
    return m_Stack->currentWidget() == m_Empty;
}

void GameBrowser::SetEmpty(const QString & Title, const QString & Subtitle, const QString & Button)
{
    m_EmptyTitle->setText(Title);
    m_EmptySubtitle->setText(Subtitle);
    m_EmptyButton->setText(Button);
    m_EmptyButton->setVisible(!Button.isEmpty());
}

void GameBrowser::UpdateEmpty()
{
    const bool Empty = m_Proxy->rowCount() == 0;
    m_Stack->setCurrentWidget(Empty ? m_Empty : m_Content);
    if (Empty)
    {
        Q_EMIT Selected(QString());
    }
}
} // namespace Vortex

#include "DetailPanel.h"
#include "Covers.h"
#include "Icons.h"
#include "Motion.h"
#include "Store.h"
#include "Strings.h"
#include "Theme.h"

#include <QHBoxLayout>
#include <QLabel>
#include <QEnterEvent>
#include <QFocusEvent>
#include <QMouseEvent>
#include <QGraphicsDropShadowEffect>
#include <QLinearGradient>
#include <QVariantAnimation>
#include <QPainter>
#include <QPainterPath>
#include <QPushButton>
#include <QPaintEvent>
#include <QResizeEvent>
#include <QVBoxLayout>
#include <algorithm>

namespace Vortex
{
namespace
{
// A title that never asks for more width than it has: it is elided at the end (the full text is the tooltip)
class ElidedLabel : public QLabel
{
public:
    using QLabel::QLabel;
    void SetFullText(const QString & Text)
    {
        m_Full = Text;
        setToolTip(Text);
        Elide();
    }

protected:
    void resizeEvent(QResizeEvent * Event) override
    {
        QLabel::resizeEvent(Event);
        Elide();
    }

private:
    void Elide()
    {
        setText(fontMetrics().elidedText(m_Full, Qt::ElideRight, std::max(0, width())));
    }
    QString m_Full;
};
// The big button of the banner: a pill with a gradient of the accent, a halo that grows under the pointer and
// the play mark drawn by hand (the halo lives in the margin of the button)
class PlayButton : public QPushButton
{
public:
    explicit PlayButton(const QString & Text, QWidget * Parent) :
        QPushButton(Text, Parent)
    {
        m_Glow.setDuration(220);
        m_Glow.setEasingCurve(QEasingCurve::OutCubic);
        QObject::connect(&m_Glow, &QVariantAnimation::valueChanged, this, [this](const QVariant & V) {
            m_Hover = V.toDouble();
            update();
        });
        QObject::connect(&m_Spring, &QVariantAnimation::valueChanged, this, [this](const QVariant & V) {
            m_Press = V.toDouble();
            update();
        });
    }
    QSize sizeHint() const override
    {
        QFont Font = font();
        Font.setPixelSize(17);
        Font.setBold(true);
        return QSize(QFontMetrics(Font).horizontalAdvance(text()) + 96 + 2 * Margin, 52 + 2 * Margin);
    }
    QSize minimumSizeHint() const override
    {
        return sizeHint();
    }

protected:
    static constexpr int Margin = 10;
    void enterEvent(QEnterEvent * Event) override
    {
        QPushButton::enterEvent(Event);
        GlowTo(1.0);
    }
    void leaveEvent(QEvent * Event) override
    {
        QPushButton::leaveEvent(Event);
        GlowTo(0.0);
    }
    void mousePressEvent(QMouseEvent * Event) override
    {
        QPushButton::mousePressEvent(Event);
        m_Ripple.Start(this, Event->position());
        SpringTo(1.0);
    }
    void mouseReleaseEvent(QMouseEvent * Event) override
    {
        QPushButton::mouseReleaseEvent(Event);
        SpringTo(0.0);
    }
    void focusInEvent(QFocusEvent * Event) override
    {
        QPushButton::focusInEvent(Event);
        m_KeyFocus = Event->reason() == Qt::TabFocusReason || Event->reason() == Qt::BacktabFocusReason || Event->reason() == Qt::ShortcutFocusReason;
        update();
    }
    void focusOutEvent(QFocusEvent * Event) override
    {
        QPushButton::focusOutEvent(Event);
        m_KeyFocus = false;
        update();
    }
    void paintEvent(QPaintEvent *) override
    {
        const Tokens & K = T();
        QPainter P(this);
        P.setRenderHint(QPainter::Antialiasing);
        // pressed, the pill sinks a little and shrinks; it comes back with a spring
        const double Shrink = 3.0 * m_Press;
        const QRectF Pill = QRectF(rect()).adjusted(Margin + Shrink, Margin + Shrink * 0.6, -Margin - Shrink, -Margin - Shrink * 0.6).translated(0, m_Press);
        const double R = Pill.height() / 2;
        if (!isEnabled())
        {
            P.setPen(QPen(K.Border, 1));
            P.setBrush(K.SurfaceElevated);
            P.drawRoundedRect(Pill, R, R);
            P.setPen(K.TextDisabled);
        }
        else
        {
            // the halo
            for (int Layer = 5; Layer >= 1; Layer--)
            {
                QColor Halo = K.Accent;
                const double Light = m_Hover;
                Halo.setAlphaF((0.035 + 0.05 * Light) * (6 - Layer) / 5.0 * 1.6);
                const double Spread = Layer * (1.2 + 0.8 * Light);
                P.setPen(Qt::NoPen);
                P.setBrush(Halo);
                P.drawRoundedRect(Pill.adjusted(-Spread, -Spread + 2, Spread, Spread + 2), R + Spread, R + Spread);
            }
            QLinearGradient Fill(Pill.topLeft(), Pill.bottomLeft());
            Fill.setColorAt(0.0, QColor(0x6a, 0x86, 0xbd).lighter(100 + int(10 * m_Hover)));
            Fill.setColorAt(1.0, QColor(0x46, 0x5d, 0x8c).lighter(100 + int(10 * m_Hover)));
            P.setPen(QPen(QColor(255, 255, 255, 40 + int(30 * m_Hover)), 1));
            P.setBrush(Fill);
            P.drawRoundedRect(Pill, R, R);
            // a line of light on the upper edge
            QLinearGradient Shine(Pill.topLeft(), Pill.bottomLeft());
            Shine.setColorAt(0.0, QColor(255, 255, 255, 46));
            Shine.setColorAt(0.5, QColor(255, 255, 255, 0));
            P.setPen(Qt::NoPen);
            P.setBrush(Shine);
            P.drawRoundedRect(Pill.adjusted(1, 1, -1, -1), R - 1, R - 1);
            QPainterPath Shape;
            Shape.addRoundedRect(Pill, R, R);
            m_Ripple.Paint(P, Shape, QColor(255, 255, 255, 130));
            P.setPen(Qt::white);
        }
        if (hasFocus() && m_KeyFocus)
        {
            P.save();
            P.setPen(QPen(K.TextPrimary, 1.5));
            P.setBrush(Qt::NoBrush);
            P.drawRoundedRect(Pill.adjusted(-3, -3, 3, 3), R + 3, R + 3);
            P.restore();
        }
        QFont Font = font();
        Font.setPixelSize(17);
        Font.setBold(true);
        P.setFont(Font);
        const QFontMetrics FM(Font);
        const double Icon = 14;
        const double Gap = 12;
        const double Width = Icon + Gap + FM.horizontalAdvance(text());
        const double X = Pill.center().x() - Width / 2 + 2 * m_Hover;
        QPainterPath Triangle;
        Triangle.moveTo(X, Pill.center().y() - Icon / 2 - 1);
        Triangle.lineTo(X + Icon * 0.9, Pill.center().y());
        Triangle.lineTo(X, Pill.center().y() + Icon / 2 + 1);
        Triangle.closeSubpath();
        P.save();
        P.setPen(Qt::NoPen);
        P.setBrush(isEnabled() ? QColor(Qt::white) : K.TextDisabled);
        P.drawPath(Triangle);
        P.restore();
        P.drawText(QRectF(X + Icon + Gap, Pill.top(), Pill.width(), Pill.height()), Qt::AlignVCenter | Qt::AlignLeft, text());
    }

private:
    void GlowTo(double Goal)
    {
        if (!Motion::Enabled())
        {
            m_Hover = Goal;
            update();
            return;
        }
        m_Glow.stop();
        m_Glow.setStartValue(m_Hover);
        m_Glow.setEndValue(Goal);
        m_Glow.start();
    }
    void SpringTo(double Goal)
    {
        if (!Motion::Enabled())
        {
            return;
        }
        m_Spring.stop();
        m_Spring.setDuration(Goal > 0.5 ? 90 : 480);
        m_Spring.setEasingCurve(Goal > 0.5 ? QEasingCurve::OutQuad : QEasingCurve::OutElastic);
        m_Spring.setStartValue(m_Press);
        m_Spring.setEndValue(Goal);
        m_Spring.start();
    }
    QVariantAnimation m_Glow;
    QVariantAnimation m_Spring;
    Motion::Ripple m_Ripple;
    double m_Hover = 0.0;
    double m_Press = 0.0;
    bool m_KeyFocus = false;
};
} // namespace

DetailPanel::DetailPanel(LibraryModel * Model, QWidget * Parent) :
    QWidget(Parent),
    m_Model(Model)
{
    setObjectName("VxDetail");
    // the height is what the content needs (never less than the design's): a fixed one cut the last line with a taller font
    setMinimumHeight(T().DetailPanelHeight);
    setSizePolicy(QSizePolicy::Preferred, QSizePolicy::Fixed);

    QHBoxLayout * Layout = new QHBoxLayout(this);
    Layout->setContentsMargins(24, 22, 16, 22);
    Layout->setSpacing(22);
    m_Thumb = new QLabel(this);
    m_Thumb->setFixedSize(140, 140);
    m_Thumb->setObjectName("VxDetailThumb");

    QVBoxLayout * Text = new QVBoxLayout;
    Text->setSpacing(8);
    m_Kicker = new QLabel(this);
    m_Kicker->setObjectName("VxDetailKicker");
    SetRole(m_Kicker, "kicker");
    m_Name = new ElidedLabel(this);
    m_Name->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
    m_Name->setObjectName("VxDetailName");
    SetRole(m_Name, "hero");
    m_Region = new QLabel(this);
    m_Size = new QLabel(this);
    m_Format = new QLabel(this);
    m_Last = new QLabel(this);
    m_Played = new QLabel(this);
    for (QLabel * L : {m_Last, m_Played})
    {
        L->setTextFormat(Qt::RichText);
    }
    m_Region->setObjectName("VxDetailRegion");
    m_Region->setToolTip(Tr("Región", "Region"));
    m_Size->setToolTip(Tr("Tamaño", "Size"));
    m_Format->setToolTip(Tr("Formato", "Format"));
    m_Size->setObjectName("VxDetailSize");
    m_Format->setObjectName("VxDetailFormat");
    m_Last->setObjectName("VxDetailLast");
    m_Played->setObjectName("VxDetailPlayed");
    QHBoxLayout * Chips = new QHBoxLayout;
    Chips->setSpacing(8);
    for (QLabel * L : {m_Region, m_Size, m_Format})
    {
        SetRole(L, "chip");
        L->setTextFormat(Qt::PlainText);
        L->setAlignment(Qt::AlignCenter);
        L->setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Fixed);
        Chips->addWidget(L);
    }
    Chips->addStretch(1);
    QHBoxLayout * History = new QHBoxLayout;
    History->setSpacing(24);
    History->addWidget(m_Last);
    History->addWidget(m_Played);
    History->addStretch(1);
    Text->addStretch(1);
    Text->addWidget(m_Kicker);
    Text->addWidget(m_Name);
    Text->addLayout(Chips);
    Text->addLayout(History);
    Text->addStretch(1);

    m_Start = new PlayButton(Tr("Iniciar", "Start"), this);
    m_Start->setObjectName("VxStart");
    m_Start->setCursor(Qt::PointingHandCursor);
    m_Start->setAutoDefault(false);

    // the cover floats over the banner
    QGraphicsDropShadowEffect * Shadow = new QGraphicsDropShadowEffect(m_Thumb);
    Shadow->setBlurRadius(28);
    Shadow->setOffset(0, 8);
    Shadow->setColor(QColor(0, 0, 0, 150));
    m_Thumb->setGraphicsEffect(Shadow);

    Layout->addWidget(m_Thumb);
    Layout->addLayout(Text, 1);
    Layout->addWidget(m_Start, 0, Qt::AlignVCenter);
    connect(m_Start, &QPushButton::clicked, this, [this]() {
        if (!m_Path.isEmpty())
        {
            Q_EMIT StartRequested(m_Path);
        }
    });
    connect(&Covers::Instance(), &Covers::CoverReady, this, [this](const QString & Rom) {
        if (Rom == m_Path)
        {
            Refresh();
        }
    });
    connect(&Store::Instance(), &Store::HistoryChanged, this, &DetailPanel::Refresh);
    SetRom(QString());
}

void DetailPanel::SetRom(const QString & Path)
{
    if (Path != m_Path)
    {
        Motion::CrossFade(this, 260);
    }
    m_Path = Path;
    Refresh();
}

// "label: value" with the label quiet and the value clear
static QString Field(const QString & Label, const QString & Value)
{
    const Tokens & K = T();
    return QStringLiteral("<span style='color:%1'>%2</span> <span style='color:%3'>%4</span>").arg(K.TextSecondary.name(), Label.toHtmlEscaped(), K.TextPrimary.name(), Value.toHtmlEscaped());
}

// The cover, very small, stretched over the banner (that blurs it), darkened towards the text, with a glow of the
// accent in a corner and a line of light along the top
void DetailPanel::paintEvent(QPaintEvent * Event)
{
    // (drawn once per game and size: the stretched cover and the gradients are the dearest part of the
    // banner, and the banner is repainted under every frame of the Start button's halo)
    const qreal Ratio = devicePixelRatioF();
    if (m_Painted.isNull() || m_Painted.deviceIndependentSize().toSize() != size() || m_Painted.devicePixelRatio() != Ratio)
    {
        m_Painted = QPixmap(size() * Ratio);
        m_Painted.setDevicePixelRatio(Ratio);
        m_Painted.fill(Qt::transparent);
        QPainter B(&m_Painted);
        PaintBanner(B);
    }
    QPainter P(this);
    const QRect Area = Event->rect();
    P.drawPixmap(Area, m_Painted, QRectF(QPointF(Area.topLeft()) * Ratio, QSizeF(Area.size()) * Ratio));
}

void DetailPanel::PaintBanner(QPainter & P)
{
    const Tokens & K = T();
    P.setRenderHint(QPainter::Antialiasing);
    P.setRenderHint(QPainter::SmoothPixmapTransform);
    const QRectF R = QRectF(rect()).adjusted(0.5, 0.5, -0.5, -0.5);
    const double Radius = K.CornerRadius + 6;
    QPainterPath Shape;
    Shape.addRoundedRect(R, Radius, Radius);
    P.save();
    P.setClipPath(Shape);
    P.fillRect(R, K.Surface);
    if (!m_Backdrop.isNull())
    {
        const double Side = qMax(R.width(), R.height()) * 1.2;
        P.setOpacity(0.85);
        P.drawPixmap(QRectF(R.right() - Side * 0.85, R.center().y() - Side / 2, Side, Side), m_Backdrop, QRectF(m_Backdrop.rect()));
        P.setOpacity(1.0);
    }
    QLinearGradient Shade(R.topLeft(), R.topRight());
    QColor Dark = K.Background;
    Dark.setAlpha(250);
    Shade.setColorAt(0.0, Dark);
    Dark.setAlpha(215);
    Shade.setColorAt(0.45, Dark);
    Dark.setAlpha(120);
    Shade.setColorAt(1.0, Dark);
    P.fillRect(R, Shade);
    QRadialGradient Glow(QPointF(R.left() + R.width() * 0.12, R.bottom()), R.width() * 0.45);
    QColor Accent = K.Accent;
    Accent.setAlpha(46);
    Glow.setColorAt(0.0, Accent);
    Accent.setAlpha(0);
    Glow.setColorAt(1.0, Accent);
    P.fillRect(R, Glow);
    QLinearGradient Top(R.topLeft(), R.topRight());
    Top.setColorAt(0.0, QColor(255, 255, 255, 0));
    Top.setColorAt(0.3, QColor(255, 255, 255, 40));
    Top.setColorAt(1.0, QColor(255, 255, 255, 0));
    P.fillRect(QRectF(R.left(), R.top(), R.width(), 1.2), Top);
    P.restore();
    P.setPen(QPen(QColor(255, 255, 255, 16), 1));
    P.setBrush(Qt::NoBrush);
    P.drawPath(Shape);
}

void DetailPanel::changeEvent(QEvent * Event)
{
    QWidget::changeEvent(Event);
    if (Event->type() == QEvent::StyleChange || Event->type() == QEvent::PaletteChange)
    {
        m_Painted = QPixmap();
        update();
    }
}

void DetailPanel::Refresh()
{
    const Entry * E = m_Path.isEmpty() ? nullptr : m_Model->Find(m_Path);
    m_Start->setEnabled(E != nullptr);
    if (E == nullptr)
    {
        m_Thumb->setPixmap(Covers::Placeholder(QStringLiteral("64"), m_Thumb->size(), devicePixelRatioF()));
        m_Backdrop = QPixmap();
        m_Painted = QPixmap();
        m_Kicker->setText(Tr("TU BIBLIOTECA", "YOUR LIBRARY"));
        update();
        static_cast<ElidedLabel *>(m_Name)->SetFullText(Tr("Selecciona un juego", "Select a game"));
        for (QLabel * L : {m_Region, m_Size, m_Format})
        {
            L->hide();
        }
        m_Last->setText(Field(Tr("Jugado por última vez:", "Last played:"), "—"));
        m_Played->setText(Field(Tr("Tiempo de juego:", "Play time:"), "—"));
        return;
    }
    const QPixmap Cover = Covers::Instance().Cover(*E, m_Thumb->size(), devicePixelRatioF());
    m_Thumb->setPixmap(Cover);
    m_Backdrop = Cover.scaled(10, 10, Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
    m_Backdrop.setDevicePixelRatio(1.0);
    m_Painted = QPixmap();
    m_Kicker->setText(Store::Instance().Record(E->Path).LastPlayed.isValid() ? Tr("SEGUIR JUGANDO", "CONTINUE PLAYING") : Tr("LISTO PARA JUGAR", "READY TO PLAY"));
    update();
    static_cast<ElidedLabel *>(m_Name)->SetFullText(LibraryModel::DisplayName(*E));
    m_Region->setText(RegionName(E->Country) == QStringLiteral("—") ? Tr("Región desconocida", "Unknown region") : RegionLong(E->Country) + QStringLiteral(" (") + RegionName(E->Country) + QLatin1Char(')'));
    m_Size->setText(LibraryModel::SizeText(E->Size));
    m_Format->setText(E->Format);
    for (QLabel * L : {m_Region, m_Size, m_Format})
    {
        L->setVisible(!L->text().isEmpty());
    }
    const PlayRecord Record = Store::Instance().Record(E->Path);
    m_Last->setText(Field(Tr("Jugado por última vez:", "Last played:"), LibraryModel::DateText(Record.LastPlayed)));
    m_Played->setText(Field(Tr("Tiempo de juego:", "Play time:"), LibraryModel::PlayTimeText(Record.Seconds)));
}
} // namespace Vortex

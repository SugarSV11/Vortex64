#include "Sidebar.h"
#include "Icons.h"
#include "Motion.h"
#include "Strings.h"
#include "Theme.h"

#include <QButtonGroup>
#include <QEnterEvent>
#include <QEasingCurve>
#include <QFocusEvent>
#include <QMouseEvent>
#include <QPainterPath>
#include <algorithm>
#include <QStyle>
#include <QLabel>
#include <QPainter>
#include <QPushButton>
#include <QStyleOption>
#include <QVariantAnimation>
#include <QVBoxLayout>

namespace Vortex
{
namespace
{
// A button of the rail: the icon with its name under it. The pill of the current page is the rail's (it slides
// from one to the other); the button paints its hover, which fades in and out
class NavButton : public QPushButton
{
public:
    explicit NavButton(QWidget * Parent) :
        QPushButton(Parent)
    {
        m_Fade.setDuration(160);
        m_Fade.setEasingCurve(QEasingCurve::OutCubic);
        QObject::connect(&m_Fade, &QVariantAnimation::valueChanged, this, [this](const QVariant & V) {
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
        return QSize(T().SidebarWidth - 12, 58);
    }

protected:
    void enterEvent(QEnterEvent * Event) override
    {
        QPushButton::enterEvent(Event);
        FadeTo(1.0);
    }
    void leaveEvent(QEvent * Event) override
    {
        QPushButton::leaveEvent(Event);
        FadeTo(0.0);
    }
    void mousePressEvent(QMouseEvent * Event) override
    {
        QPushButton::mousePressEvent(Event);
        m_Ripple.Start(this, Event->position());
        PressTo(1.0);
    }
    void mouseReleaseEvent(QMouseEvent * Event) override
    {
        QPushButton::mouseReleaseEvent(Event);
        PressTo(0.0);
    }
    // the ring of the focus is for the keyboard: a click leaves none behind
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
        const QRectF R = QRectF(rect()).adjusted(0.5, 0.5, -0.5, -0.5);
        if (!isChecked() && m_Hover > 0.0)
        {
            QColor C = K.Hover;
            C.setAlphaF(m_Hover * 0.9);
            P.setPen(Qt::NoPen);
            P.setBrush(C);
            P.drawRoundedRect(R, K.CornerRadius, K.CornerRadius);
        }
        QPainterPath Shape;
        Shape.addRoundedRect(R, K.CornerRadius, K.CornerRadius);
        QColor Wave = K.Accent.lighter(130);
        Wave.setAlphaF(0.30);
        m_Ripple.Paint(P, Shape, Wave);
        if (hasFocus() && m_KeyFocus && !isChecked())
        {
            P.setPen(QPen(K.Accent, 1));
            P.setBrush(Qt::NoBrush);
            P.drawRoundedRect(R, K.CornerRadius, K.CornerRadius);
        }
        const double Light = isChecked() ? 1.0 : 0.62 + 0.38 * m_Hover;
        // the icon rises a pixel or two under the pointer and gives a little under the finger
        const double Lift = 2.0 * m_Hover;
        const double Scale = 1.0 - 0.14 * m_Press;
        P.setOpacity(Light);
        P.save();
        P.translate(width() / 2.0, 20.0 - Lift);
        P.scale(Scale, Scale);
        icon().paint(&P, QRect(-11, -11, 22, 22));
        P.restore();
        QFont Font = font();
        Font.setPixelSize(11);
        Font.setWeight(isChecked() ? QFont::DemiBold : QFont::Normal);
        P.setFont(Font);
        P.setPen(isChecked() ? K.TextPrimary : K.TextSecondary);
        P.setOpacity(isChecked() ? 1.0 : 0.75 + 0.25 * m_Hover);
        P.drawText(QRect(2, 35, width() - 4, 18), Qt::AlignCenter, QFontMetrics(Font).elidedText(text().trimmed(), Qt::ElideRight, width() - 4));
    }

private:
    void FadeTo(double Goal)
    {
        if (!Motion::Enabled())
        {
            m_Hover = Goal;
            update();
            return;
        }
        m_Fade.stop();
        m_Fade.setStartValue(m_Hover);
        m_Fade.setEndValue(Goal);
        m_Fade.start();
    }
    // down: quick; up: a springy return
    void PressTo(double Goal)
    {
        if (!Motion::Enabled())
        {
            return;
        }
        m_Spring.stop();
        m_Spring.setDuration(Goal > 0.5 ? 90 : 420);
        m_Spring.setEasingCurve(Goal > 0.5 ? QEasingCurve::OutQuad : QEasingCurve::OutElastic);
        m_Spring.setStartValue(m_Press);
        m_Spring.setEndValue(Goal);
        m_Spring.start();
    }
    QVariantAnimation m_Fade;
    QVariantAnimation m_Spring;
    Motion::Ripple m_Ripple;
    double m_Hover = 0.0;
    double m_Press = 0.0;
    bool m_KeyFocus = false;
};
} // namespace

Sidebar::Sidebar(QWidget * Parent) :
    QWidget(Parent)
{
    setObjectName("VxSidebar");
    SetRole(this, "sidebar");
    setAttribute(Qt::WA_StyledBackground, true);
    setFixedWidth(T().SidebarWidth);

    QVBoxLayout * Layout = new QVBoxLayout(this);
    Layout->setContentsMargins(6, 14, 6, 10);
    Layout->setSpacing(4);

    QLabel * Logo = new QLabel(this);
    Logo->setObjectName("VxBrand");
    Logo->setPixmap(LogoPixmap(40, T().TextPrimary, devicePixelRatioF()));
    Logo->setAlignment(Qt::AlignCenter);
    Logo->setToolTip(QStringLiteral("Vortex64"));
    Layout->addWidget(Logo);
    Layout->addSpacing(16);

    m_Group = new QButtonGroup(this);
    m_Group->setExclusive(true);
    m_Library = AddNav("library", this);
    m_Recent = AddNav("recent", this);
    m_Favorites = AddNav("favorites", this);
    m_Disks = AddNav("disks", this);
    for (QPushButton * B : {m_Library, m_Recent, m_Favorites, m_Disks})
    {
        Layout->addWidget(B);
    }
    Layout->addStretch(1);
    m_Settings = AddNav("settings", this);
    m_Debugger = AddNav("debugger", this);
    m_About = AddNav("about", this);
    for (QPushButton * B : {m_Settings, m_Debugger, m_About})
    {
        B->setCheckable(false);
        Layout->addWidget(B);
    }
    Retranslate();

    connect(m_Group, &QButtonGroup::buttonToggled, this, [this](QAbstractButton *, bool On) {
        if (On)
        {
            MoveIndicator(true);
        }
    });
    connect(m_Library, &QPushButton::clicked, this, [this]() { Q_EMIT PageRequested("library"); });
    connect(m_Recent, &QPushButton::clicked, this, [this]() { Q_EMIT PageRequested("recent"); });
    connect(m_Favorites, &QPushButton::clicked, this, [this]() { Q_EMIT PageRequested("favorites"); });
    connect(m_Disks, &QPushButton::clicked, this, [this]() { Q_EMIT PageRequested("disks"); });
    connect(m_Settings, &QPushButton::clicked, this, &Sidebar::SettingsRequested);
    connect(m_Debugger, &QPushButton::clicked, this, &Sidebar::DebuggerRequested);
    connect(m_About, &QPushButton::clicked, this, &Sidebar::AboutRequested);
    m_Library->setChecked(true);
}

QPushButton * Sidebar::AddNav(const QString & Id, QWidget * Parent)
{
    QPushButton * Button = new NavButton(Parent);
    Button->setObjectName("VxNav_" + Id);
    Button->setProperty("vx", "nav");
    Button->setCheckable(true);
    Button->setIconSize(QSize(22, 22));
    Button->setAttribute(Qt::WA_Hover, true);
    Button->setCursor(Qt::PointingHandCursor);
    Button->setFocusPolicy(Qt::StrongFocus);
    m_Group->addButton(Button);
    return Button;
}

void Sidebar::Retranslate()
{
    m_Library->setText(Tr("  Biblioteca", "  Library"));
    m_Library->setIcon(MakeIcon(Icon::Library, 22));
    m_Recent->setText(Tr("  Recientes", "  Recent"));
    m_Recent->setIcon(MakeIcon(Icon::Recent, 22));
    m_Favorites->setText(Tr("  Favoritos", "  Favorites"));
    m_Favorites->setIcon(MakeIcon(Icon::Favorites, 22));
    m_Disks->setText(QStringLiteral("  64DD"));
    m_Disks->setIcon(MakeIcon(Icon::Disk, 22));
    m_Settings->setText(Tr("  Ajustes", "  Settings"));
    m_Settings->setIcon(MakeIcon(Icon::Settings, 22));
    m_Debugger->setText(QStringLiteral("  Debugger"));
    m_Debugger->setIcon(MakeIcon(Icon::Debugger, 22));
    m_About->setText(Tr("  Acerca de", "  About"));
    m_About->setIcon(MakeIcon(Icon::About, 22));
    for (QPushButton * B : {m_Library, m_Recent, m_Favorites, m_Disks, m_Settings, m_Debugger, m_About})
    {
        B->setToolTip(B->text().trimmed());
    }
}

QPushButton * Sidebar::Button(const QString & Page) const
{
    if (Page == "library") return m_Library;
    if (Page == "recent") return m_Recent;
    if (Page == "favorites") return m_Favorites;
    if (Page == "disks") return m_Disks;
    if (Page == "settings") return m_Settings;
    if (Page == "debugger") return m_Debugger;
    if (Page == "about") return m_About;
    return nullptr;
}

void Sidebar::SetCurrent(const QString & Page)
{
    if (QPushButton * B = Button(Page))
    {
        B->setChecked(true);
    }
    MoveIndicator(true);
}

// The pill goes to the button of the current page like a drop: the edge in front leaves first and the one
// behind follows, so it stretches on the way and settles with a small bounce
void Sidebar::MoveIndicator(bool Animated)
{
    QPushButton * B = Button(Current());
    if (B == nullptr || B->geometry().isEmpty())
    {
        return;
    }
    const QRectF Goal = QRectF(B->geometry());
    if (!Animated || !Motion::Enabled() || m_Indicator.isNull() || !isVisible())
    {
        if (m_Slide != nullptr)
        {
            m_Slide->stop();
        }
        m_Indicator = Goal;
        update();
        return;
    }
    if (m_Slide == nullptr)
    {
        m_Slide = new QVariantAnimation(this);
        m_Slide->setDuration(460);
        m_Slide->setStartValue(0.0);
        m_Slide->setEndValue(1.0);
        connect(m_Slide, &QVariantAnimation::valueChanged, this, [this](const QVariant & V) {
            const double T = V.toDouble();
            const bool Down = m_SlideTo.top() >= m_SlideFrom.top();
            static const QEasingCurve Lead(QEasingCurve::OutCubic);
            static const QEasingCurve Trail(QEasingCurve::OutBack);
            const double Front = Lead.valueForProgress(std::min(1.0, T / 0.62));
            const double Back = Trail.valueForProgress(std::max(0.0, (T - 0.16) / 0.84));
            const double TopT = Down ? Back : Front;
            const double BottomT = Down ? Front : Back;
            const double Top = m_SlideFrom.top() + (m_SlideTo.top() - m_SlideFrom.top()) * TopT;
            const double Bottom = m_SlideFrom.bottom() + (m_SlideTo.bottom() - m_SlideFrom.bottom()) * BottomT;
            // narrower while it is stretched, like a drop
            const double Stretch = std::max(0.0, (Bottom - Top) / m_SlideTo.height() - 1.0);
            const double Inset = std::min(4.0, Stretch * 6.0);
            m_Indicator = QRectF(m_SlideTo.left() + Inset, std::min(Top, Bottom - 4), m_SlideTo.width() - 2 * Inset, std::max(4.0, Bottom - Top));
            update();
        });
    }
    m_Slide->stop();
    m_SlideFrom = m_Indicator;
    m_SlideTo = Goal;
    m_Slide->start();
}

void Sidebar::paintEvent(QPaintEvent *)
{
    const Tokens & K = T();
    QPainter P(this);
    QStyleOption Option;
    Option.initFrom(this);
    style()->drawPrimitive(QStyle::PE_Widget, &Option, &P, this);
    if (m_Indicator.isNull())
    {
        return;
    }
    P.setRenderHint(QPainter::Antialiasing);
    const QRectF R = m_Indicator.adjusted(0.5, 0.5, -0.5, -0.5);
    QLinearGradient Fill(R.topLeft(), R.bottomRight());
    Fill.setColorAt(0.0, K.Selected.lighter(112));
    Fill.setColorAt(1.0, K.Selected);
    P.setPen(QPen(QColor(255, 255, 255, 20), 1));
    P.setBrush(Fill);
    P.drawRoundedRect(R, K.CornerRadius, K.CornerRadius);
    // the accent mark on the edge of the rail, with a soft glow
    const QRectF Mark(1, R.center().y() - 12, 3, 24);
    for (int Layer = 3; Layer >= 1; Layer--)
    {
        QColor Glow = K.Accent;
        Glow.setAlpha(28);
        P.setPen(Qt::NoPen);
        P.setBrush(Glow);
        P.drawRoundedRect(Mark.adjusted(-Layer * 1.5, -Layer * 1.5, Layer * 1.5, Layer * 1.5), 3 + Layer, 3 + Layer);
    }
    P.setBrush(K.Accent);
    P.drawRoundedRect(Mark, 1.5, 1.5);
}

void Sidebar::resizeEvent(QResizeEvent * Event)
{
    QWidget::resizeEvent(Event);
    MoveIndicator(false);
}

void Sidebar::showEvent(QShowEvent * Event)
{
    QWidget::showEvent(Event);
    MoveIndicator(false);
}

QString Sidebar::Current() const
{
    for (const QString & Id : {QStringLiteral("library"), QStringLiteral("recent"), QStringLiteral("favorites"), QStringLiteral("disks")})
    {
        if (Button(Id)->isChecked())
        {
            return Id;
        }
    }
    return QStringLiteral("library");
}
} // namespace Vortex

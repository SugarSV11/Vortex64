#include "Motion.h"

#include <QGuiApplication>
#include <QPainter>
#include <QPainterPath>
#include <QPointer>
#include <QPropertyAnimation>
#include <QParallelAnimationGroup>
#include <QPixmap>
#include <QVariantAnimation>
#include <QWidget>
#include <algorithm>
#include <cmath>

namespace Vortex
{
namespace Motion
{
bool Enabled()
{
    static const bool On = qgetenv("VORTEX_NO_ANIM").isEmpty() && QGuiApplication::platformName() != QStringLiteral("offscreen");
    return On;
}

namespace
{
// The picture of a widget, on top of it, fading away
class Snapshot : public QWidget
{
public:
    Snapshot(QWidget * Parent, const QPixmap & Picture) :
        QWidget(Parent),
        m_Picture(Picture)
    {
        setObjectName(QStringLiteral("VxSnapshot"));
        setAttribute(Qt::WA_TransparentForMouseEvents);
        setGeometry(Parent->rect());
        raise();
        show();
    }
    void SetOpacity(double Value)
    {
        m_Opacity = Value;
        update();
    }

protected:
    void paintEvent(QPaintEvent *) override
    {
        QPainter P(this);
        P.setOpacity(m_Opacity);
        P.drawPixmap(0, 0, m_Picture);
    }

private:
    QPixmap m_Picture;
    double m_Opacity = 1.0;
};

// The picture of the page that leaves: it fades while it drifts against the direction of the change
class Leaving : public QWidget
{
public:
    Leaving(QWidget * Parent, const QPixmap & Picture) :
        QWidget(Parent),
        m_Picture(Picture)
    {
        setObjectName(QStringLiteral("VxSnapshot"));
        setAttribute(Qt::WA_TransparentForMouseEvents);
        setGeometry(Parent->rect());
        raise();
        show();
    }
    void Set(double Opacity, double Offset)
    {
        m_Opacity = Opacity;
        m_Offset = Offset;
        update();
    }

protected:
    void paintEvent(QPaintEvent *) override
    {
        QPainter P(this);
        P.setOpacity(m_Opacity);
        P.drawPixmap(QPointF(0, m_Offset), m_Picture);
    }

private:
    QPixmap m_Picture;
    double m_Opacity = 1.0;
    double m_Offset = 0.0;
};
} // namespace

void CrossFade(QWidget * Widget, int Milliseconds)
{
    if (!Enabled() || Widget == nullptr || !Widget->isVisible() || Widget->width() <= 0 || Widget->height() <= 0)
    {
        return;
    }
    // a fade that is still running gives way (its picture would be in the new one)
    for (QWidget * Old : Widget->findChildren<QWidget *>(QStringLiteral("VxSnapshot"), Qt::FindDirectChildrenOnly))
    {
        delete Old;
    }
    // (from the window: a widget without a background of its own shows what is behind it)
    QWidget * Window = Widget->window();
    Snapshot * Shot = new Snapshot(Widget, Window->grab(QRect(Widget->mapTo(Window, QPoint(0, 0)), Widget->size())));
    QVariantAnimation * Animation = new QVariantAnimation(Shot);
    Animation->setStartValue(1.0);
    Animation->setEndValue(0.0);
    Animation->setDuration(Milliseconds);
    Animation->setEasingCurve(QEasingCurve::OutCubic);
    QObject::connect(Animation, &QVariantAnimation::valueChanged, Shot, [Shot](const QVariant & V) { Shot->SetOpacity(V.toDouble()); });
    QObject::connect(Animation, &QVariantAnimation::finished, Shot, &QObject::deleteLater);
    Animation->start();
}

void SlideTo(QWidget * Stack, QWidget * NewPage, int Direction, int Milliseconds)
{
    if (!Enabled() || Stack == nullptr || NewPage == nullptr || !Stack->isVisible() || Stack->width() <= 0 || Stack->height() <= 0)
    {
        return;
    }
    for (QWidget * Old : Stack->findChildren<QWidget *>(QStringLiteral("VxSnapshot"), Qt::FindDirectChildrenOnly))
    {
        delete Old;
    }
    QWidget * Window = Stack->window();
    Leaving * Shot = new Leaving(Stack, Window->grab(QRect(Stack->mapTo(Window, QPoint(0, 0)), Stack->size())));
    const double Drift = 14.0 * (Direction >= 0 ? -1 : 1);
    QVariantAnimation * Out = new QVariantAnimation(Shot);
    Out->setStartValue(0.0);
    Out->setEndValue(1.0);
    Out->setDuration(Milliseconds * 2 / 3);
    Out->setEasingCurve(QEasingCurve::OutQuad);
    QObject::connect(Out, &QVariantAnimation::valueChanged, Shot, [Shot, Drift](const QVariant & V) {
        const double T = V.toDouble();
        Shot->Set(1.0 - T, Drift * T);
    });
    QObject::connect(Out, &QVariantAnimation::finished, Shot, &QObject::deleteLater);
    Out->start();

    // the new page comes in from a little further, with a soft landing; the stack's layout puts it back in place
    // at the end (and if the window is resized in between)
    const QRect Home = Stack->contentsRect();
    QPointer<QWidget> Page(NewPage);
    QVariantAnimation * In = new QVariantAnimation(NewPage);
    In->setStartValue(0.0);
    In->setEndValue(1.0);
    In->setDuration(Milliseconds);
    In->setEasingCurve(QEasingCurve::OutCubic);
    const int Distance = 26 * (Direction >= 0 ? 1 : -1);
    QObject::connect(In, &QVariantAnimation::valueChanged, NewPage, [Page, Home, Distance](const QVariant & V) {
        if (Page && Page->isVisible())
        {
            Page->move(Home.left(), Home.top() + int(Distance * (1.0 - V.toDouble())));
        }
    });
    QObject::connect(In, &QVariantAnimation::finished, NewPage, [Page, Stack]() {
        if (Page)
        {
            Page->setGeometry(Stack->contentsRect());
        }
    });
    NewPage->move(Home.left(), Home.top() + Distance);
    In->start(QAbstractAnimation::DeleteWhenStopped);
}

void Ripple::Start(QWidget * Owner, const QPointF & Center)
{
    if (!Enabled() || Owner == nullptr)
    {
        return;
    }
    m_Center = Center;
    const QRectF R = Owner->rect();
    // far enough to reach the farthest corner
    m_Radius = 0.0;
    for (const QPointF & Corner : {R.topLeft(), R.topRight(), R.bottomLeft(), R.bottomRight()})
    {
        m_Radius = std::max(m_Radius, std::hypot(Corner.x() - Center.x(), Corner.y() - Center.y()));
    }
    m_Progress = 0.0;
    QPointer<QWidget> Target(Owner);
    // (a press while the last ripple still grows replaces it)
    for (QVariantAnimation * Old : Owner->findChildren<QVariantAnimation *>(QStringLiteral("VxRipple"), Qt::FindDirectChildrenOnly))
    {
        Old->stop();
        delete Old;
    }
    QVariantAnimation * Grow = new QVariantAnimation(Owner);
    Grow->setObjectName(QStringLiteral("VxRipple"));
    Grow->setStartValue(0.0);
    Grow->setEndValue(1.0);
    Grow->setDuration(520);
    Grow->setEasingCurve(QEasingCurve::OutCubic);
    QObject::connect(Grow, &QVariantAnimation::valueChanged, Owner, [this, Target](const QVariant & V) {
        m_Progress = V.toDouble();
        if (Target)
        {
            Target->update();
        }
    });
    QObject::connect(Grow, &QVariantAnimation::finished, Owner, [this, Target]() {
        m_Progress = 1.0;
        if (Target)
        {
            Target->update();
        }
    });
    Grow->start(QAbstractAnimation::DeleteWhenStopped);
}

void Ripple::Paint(QPainter & P, const QPainterPath & Clip, const QColor & Color) const
{
    if (!Active())
    {
        return;
    }
    P.save();
    P.setClipPath(Clip, Qt::IntersectClip);
    QColor C = Color;
    C.setAlphaF(C.alphaF() * (1.0 - m_Progress));
    QRadialGradient Fill(m_Center, std::max(1.0, m_Radius * m_Progress));
    Fill.setColorAt(0.0, C);
    Fill.setColorAt(0.85, C);
    C.setAlpha(0);
    Fill.setColorAt(1.0, C);
    P.setPen(Qt::NoPen);
    P.setBrush(Fill);
    P.drawEllipse(m_Center, m_Radius * m_Progress, m_Radius * m_Progress);
    P.restore();
}

double Approach(double Value, double Goal, double Rate)
{
    if (!Enabled())
    {
        return Goal;
    }
    const double Next = Value + (Goal - Value) * Rate;
    return std::fabs(Goal - Next) < 0.01 ? Goal : Next;
}
} // namespace Motion
} // namespace Vortex

#include "Motion.h"

#include <QGuiApplication>
#include <QPainter>
#include <QPixmap>
#include <QVariantAnimation>
#include <QWidget>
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

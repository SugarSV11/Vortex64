#include "Theme.h"
#include "Icons.h"

#include <QApplication>
#include <QGuiApplication>
#include <QDialog>
#include <QMainWindow>
#include <QMenu>
#include <QPropertyAnimation>
#include <QMessageBox>
#include <QPainter>
#include <QPalette>
#include <QPixmap>
#include <QFile>
#include <QStyle>
#include <QStyleFactory>
#include <QWidget>
#include <QDir>
#include <QStandardPaths>

namespace Vortex
{
const Tokens & T()
{
    static const Tokens Value;
    return Value;
}

static QString C(const QColor & Color)
{
    return Color.name(QColor::HexRgb);
}

QFont MonoFont(int PointSize)
{
    QFont Font;
    Font.setFamilies(T().MonoFamily.split(", "));
    Font.setStyleHint(QFont::Monospace);
    Font.setFixedPitch(true);
    if (PointSize > 0)
    {
        Font.setPointSize(PointSize);
    }
    return Font;
}

void SetRole(QWidget * Widget, const char * Role)
{
    Widget->setProperty("vx", Role);
    Widget->style()->unpolish(Widget);
    Widget->style()->polish(Widget);
}

// QSS images must be files: the few glyphs a style sheet needs (the tick of a check box) are drawn into the cache directory
static QString GlyphFile(const char * Name, Icon Which, const QColor & Color, int Size)
{
    const QString Dir = QStandardPaths::writableLocation(QStandardPaths::CacheLocation) + QStringLiteral("/vortex-glyphs");
    QDir().mkpath(Dir);
    const QString Path = Dir + QLatin1Char('/') + QLatin1String(Name) + QLatin1Char('-') + Color.name().mid(1) + QStringLiteral(".png");
    if (!QFile::exists(Path))
    {
        IconPixmap(Which, Color, Size, 2.0).save(Path, "PNG");
    }
    return Path;
}

static QString RadioGlyphFile(const QColor & Color)
{
    const QString Dir = QStandardPaths::writableLocation(QStandardPaths::CacheLocation) + QStringLiteral("/vortex-glyphs");
    QDir().mkpath(Dir);
    const QString Path = Dir + QStringLiteral("/radio-") + Color.name().mid(1) + QStringLiteral(".png");
    if (!QFile::exists(Path))
    {
        QPixmap Pixmap(32, 32);
        Pixmap.fill(Qt::transparent);
        QPainter P(&Pixmap);
        P.setRenderHint(QPainter::Antialiasing);
        P.setPen(Qt::NoPen);
        P.setBrush(Color);
        P.drawEllipse(QPointF(16, 16), 7, 7);
        P.end();
        Pixmap.save(Path, "PNG");
    }
    return Path;
}

QString StyleSheet()
{
    const Tokens & K = T();
    QString S = QStringLiteral(R"CSS(
* { outline: 0; }
QWidget { color: @TextPrimary; selection-background-color: @Selected; selection-color: @TextPrimary; }
QMainWindow, QDialog, QWidget#VxRoot { background: @Background; }
QToolTip { background: @SurfaceElevated; color: @TextPrimary; border: 1px solid @Border; padding: 4px 6px; border-radius: @SmallRadiuspx; }
QLabel { background: transparent; }
QLabel[vx="title"] { font-size: 24px; font-weight: 700; }
QLabel[vx="hero"] { font-size: 30px; font-weight: 800; }
QLabel[vx="kicker"] { color: @Accent; font-size: 11px; font-weight: 700; letter-spacing: 2px; }
QLabel[vx="chip"] { background: rgba(255, 255, 255, 18); border: 1px solid rgba(255, 255, 255, 22); border-radius: 11px; padding: 3px 11px; font-size: 12px; }
QLabel[vx="heading"] { font-size: 15px; font-weight: 600; }
QLabel[vx="subtitle"], QLabel[vx="muted"] { color: @TextSecondary; }
QLabel[vx="mono"] { font-family: "@Mono"; }
QLabel:disabled { color: @TextDisabled; }

/* surfaces */
QWidget[vx="page"] { background: @Background; }
QWidget[vx="panel"], QFrame[vx="panel"] { background: @Surface; border: 1px solid @Border; border-radius: @CornerRadiuspx; }
QWidget[vx="sidebar"] { background: @Sidebar; border-right: 1px solid rgba(255, 255, 255, 12); }
QWidget[vx="toolbar"] { background: @Background; }
QWidget[vx="detail"] { background: @Surface; border-top: 1px solid @Border; }
QWidget[vx="footer"] { background: @Sidebar; border-top: 1px solid @Border; }

/* sidebar navigation */
QPushButton[vx="nav"] { background: transparent; border: 0; border-radius: @SmallRadiuspx; text-align: left; padding: 0 12px; min-height: @ControlHeightpx; color: @TextPrimary; }
QPushButton[vx="nav"]:hover { background: @Hover; }
QPushButton[vx="nav"]:checked { background: @Selected; border-left: 3px solid @Accent; padding-left: 9px; font-weight: 600; }
QPushButton[vx="nav"]:focus:!checked { border: 1px solid @Accent; }
QLabel[vx="count"] { color: @TextSecondary; background: @SurfaceElevated; border: 1px solid @Border; border-radius: 8px; padding: 1px 9px; font-size: 11px; font-weight: 600; }
QTabWidget#VxInputTabs::pane { border: 0; background: transparent; }
QFrame[vx="card"] { background: @Surface; border: 1px solid @Border; border-radius: @CornerRadiuspx; }
QLabel[vx="cardtitle"] { color: @TextSecondary; font-size: 11px; font-weight: 700; letter-spacing: 1px; background: transparent; border: 0; }
QWidget[vx="row"] { background: transparent; border-radius: @SmallRadiuspx; }
QWidget[vx="row"][hot="true"] { background: @Hover; }
QWidget[vx="row"][current="true"] { background: @Selected; }
QLabel[vx="rowlabel"] { background: transparent; border: 0; }
QPushButton[vx="binding"] { background: @SurfaceElevated; border: 1px solid @Border; border-radius: @SmallRadiuspx; min-height: 22px; padding: 0 10px; color: @TextPrimary; text-align: center; }
QPushButton[vx="binding"]:hover { border-color: @Accent; }
QPushButton[vx="binding"]:focus { border: 1px solid @Accent; }
QPushButton[vx="binding"][empty="true"] { color: @TextSecondary; }
QPushButton[vx="binding"][capturing="true"] { background: @Selected; border: 1px solid @Accent; color: @TextPrimary; font-weight: 600; }
QPushButton[vx="binding"]:disabled { color: @TextDisabled; border-color: @Border; }
QToolButton[vx="clear"] { background: transparent; border: 0; border-radius: 9px; min-width: 18px; max-width: 18px; min-height: 18px; max-height: 18px; padding: 0; color: @TextSecondary; font-size: 13px; }
QToolButton[vx="clear"]:hover { background: @Hover; color: @TextPrimary; }
QPushButton[vx="segment"] { background: @SurfaceElevated; border: 1px solid @Border; border-radius: @SmallRadiuspx; padding: 0 16px; min-height: @ControlHeightpx; color: @TextSecondary; }
QPushButton[vx="segment"]:hover { color: @TextPrimary; border-color: @Accent; }
QPushButton[vx="segment"]:checked { background: @Selected; border: 1px solid @Accent; color: @TextPrimary; font-weight: 600; }
QPushButton[vx="segment"]:disabled { color: @TextDisabled; }
QPushButton[vx="ghost"] { background: transparent; border: 0; color: @TextSecondary; padding: 0 8px; }
QPushButton[vx="ghost"]:hover { color: @TextPrimary; background: @Hover; }
QPushButton[vx="ghost"]:disabled { color: @TextDisabled; }

/* buttons */
QPushButton[vx="browse"] { padding: 0 6px; min-width: 40px; }
QPushButton, QToolButton { background: @SurfaceElevated; border: 1px solid @Border; border-radius: @SmallRadiuspx; padding: 0 14px; min-height: @ControlHeightpx; color: @TextPrimary; }
QPushButton:hover, QToolButton:hover { background: @Hover; }
QPushButton:pressed, QToolButton:pressed { background: @Selected; }
QPushButton:focus, QToolButton:focus { border: 1px solid @Accent; }
QPushButton:disabled, QToolButton:disabled { color: @TextDisabled; background: @Surface; border-color: @Border; }
QPushButton:default { background: @Selected; border: 1px solid #4d586b; }
QPushButton:default:hover { background: #46505f; }
QPushButton[vx="primary"] { background: qlineargradient(x1:0, y1:0, x2:0, y2:1, stop:0 #566e9c, stop:1 #44587f); border: 1px solid #6a82b0; color: #ffffff; font-weight: 700; font-size: 14px; padding: 0 24px; min-height: 40px; border-radius: 18px; }
QPushButton#VxStart { font-size: 16px; border-radius: 22px; min-height: 50px; }
QPushButton[vx="primary"]:hover { background: #5f79aa; }
QPushButton#VxDiskExplore, QPushButton#VxDiskSettings { min-height: 40px; border-radius: @CornerRadiuspx; }
QPushButton[vx="primary"]:pressed { background: #3d5078; }
QPushButton[vx="primary"]:disabled { background: @SurfaceElevated; border-color: @Border; color: @TextDisabled; }
QPushButton:pressed { padding-top: 1px; }
QPushButton[vx="danger"] { color: @Danger; }
QPushButton[vx="tool"] { padding: 0 6px; min-width: 24px; }
QTabBar::close-button { image: url(:/vortex/close.svg); subcontrol-position: right; }
QTabBar::close-button:hover { background: @Hover; border-radius: 4px; }
QToolButton[vx="view"] { min-height: 28px; min-width: 28px; padding: 0; background: transparent; border: 0; border-radius: @SmallRadiuspx; }
QToolButton[vx="view"]:hover { background: @Hover; }
QToolButton[vx="view"]:checked { background: @Selected; }
QToolButton[vx="star"] { min-height: 22px; min-width: 22px; padding: 0; background: transparent; border: 0; }
QToolButton[vx="icon"] { background: transparent; border: 0; padding: 0 6px; }
QToolButton[vx="icon"]:hover { background: @Hover; }

/* inputs */
QLineEdit, QSpinBox, QDoubleSpinBox, QPlainTextEdit, QTextEdit, QComboBox { background: @Surface; border: 1px solid @Border; border-radius: @SmallRadiuspx; padding: 0 8px; min-height: @ControlHeightpx; }
QTextEdit, QPlainTextEdit { padding: 6px 8px; }
QLineEdit:focus, QSpinBox:focus, QDoubleSpinBox:focus, QComboBox:focus, QTextEdit:focus, QPlainTextEdit:focus { border: 1px solid @Accent; }
QLineEdit:disabled, QSpinBox:disabled, QComboBox:disabled { color: @TextDisabled; }
QLineEdit[vx="search"] { background: rgba(255, 255, 255, 10); border: 1px solid rgba(255, 255, 255, 18); border-radius: 20px; padding-left: 8px; min-height: 40px; }
QLineEdit[vx="search"]:focus { background: @Surface; border: 1px solid @Accent; }
QLineEdit[vx="search"]:hover { background: @SurfaceElevated; }
QComboBox { padding-right: 24px; }
QComboBox::drop-down { border: 0; width: 22px; }
QComboBox QAbstractItemView { background: @SurfaceElevated; border: 1px solid @Border; selection-background-color: @Selected; outline: 0; padding: 2px; }
QSpinBox::up-button, QSpinBox::down-button, QDoubleSpinBox::up-button, QDoubleSpinBox::down-button { width: 16px; border: 0; background: transparent; }

QCheckBox, QRadioButton { spacing: 8px; background: transparent; min-height: 24px; }
QCheckBox::indicator, QRadioButton::indicator { width: 16px; height: 16px; border: 1px solid #545b66; background: @Surface; }
QCheckBox::indicator { border-radius: 5px; }
QRadioButton::indicator { border-radius: 8px; }
QCheckBox::indicator:checked { background: @Accent; border-color: @Accent; image: url(:/vortex/check.svg); }
QRadioButton::indicator:checked { background: @Surface; border: 1px solid @Accent; image: url(:/vortex/radio.svg); }
QCheckBox::indicator:disabled, QRadioButton::indicator:disabled { background: @Background; border-color: @Border; }
QCheckBox:focus, QRadioButton:focus { color: @TextPrimary; }
QCheckBox:disabled, QRadioButton:disabled { color: @TextDisabled; }

QGroupBox { background: @Surface; border: 1px solid @Border; border-radius: @CornerRadiuspx; margin-top: 14px; padding: 14px 10px 10px 10px; }
QGroupBox::title { subcontrol-origin: margin; subcontrol-position: top left; left: 12px; padding: 0 6px; color: @TextSecondary; }

/* lists, trees, tables */
QAbstractItemView { background: @Surface; alternate-background-color: @SurfaceElevated; border: 1px solid @Border; border-radius: @SmallRadiuspx; gridline-color: @Border; outline: 0; }
QAbstractItemView::item { padding: 4px 6px; border: 0; }
QAbstractItemView::item:hover { background: @Hover; }
QAbstractItemView::item:selected { background: @Selected; color: @TextPrimary; }
QAbstractItemView:focus { border: 1px solid @Accent; }
QListView[vx="nav"], QListWidget[vx="nav"] { background: transparent; border: 0; }
QListWidget[vx="nav"]::item { padding: 0 12px; border-radius: @CornerRadiuspx; margin: 0; min-height: 40px; }
QListWidget[vx="nav"]::item:selected { background: @Selected; }
QListWidget[vx="nav"]::item:hover:!selected { background: @Hover; }
QHeaderView { background: transparent; border: 0; }
QHeaderView::section { background: @Surface; color: @TextSecondary; border: 0; border-bottom: 1px solid @Border; padding: 7px 8px; font-weight: 600; }
QHeaderView::section:hover { color: @TextPrimary; background: @SurfaceElevated; }
QTableCornerButton::section { background: @Surface; border: 0; }

/* tabs: pills */
QTabWidget::pane { border: 1px solid @Border; border-radius: @CornerRadiuspx; top: 6px; background: @Surface; }
QTabBar { background: transparent; }
QTabBar::tab { background: transparent; color: @TextSecondary; padding: 7px 16px; border: 1px solid transparent; border-radius: 15px; margin: 0 3px; }
QTabBar::tab:hover { color: @TextPrimary; background: @Hover; }
QTabBar::tab:selected { color: @TextPrimary; background: @Selected; border: 1px solid @Accent; }
QTabBar::tab:focus { color: @TextPrimary; }

/* menus */
QMenuBar { background: @Sidebar; color: @TextSecondary; border-bottom: 1px solid @Border; padding: 4px 8px; }
QMenuBar::item { background: transparent; padding: 6px 12px; border-radius: 13px; }
QMenuBar::item:selected, QMenuBar::item:pressed { background: @Selected; color: @TextPrimary; }
QMenu { background: @Surface; border: 1px solid @Border; padding: 8px; }
QMenu::item { padding: 8px 36px 8px 30px; border-radius: @SmallRadiuspx; margin: 1px 0; }
QMenu::item:selected { background: @Selected; }
QMenu::item:disabled { color: @TextDisabled; }
QMenu::separator { height: 1px; background: @Border; margin: 6px 10px; }
QMenu::icon { left: 8px; }
QMenu::indicator { width: 14px; height: 14px; left: 8px; }
QStatusBar { background: @Sidebar; color: @TextSecondary; border-top: 1px solid @Border; }
QStatusBar::item { border: 0; }
QStatusBar QLabel { color: @TextSecondary; }

/* scrollbars */
QScrollBar:vertical { background: transparent; width: 10px; margin: 2px; }
QScrollBar:horizontal { background: transparent; height: 10px; margin: 2px; }
QScrollBar::handle { background: #3b4048; border-radius: 3px; min-height: 28px; min-width: 28px; }
QScrollBar::handle:hover { background: #4a505a; }
QScrollBar::add-line, QScrollBar::sub-line, QScrollBar::add-page, QScrollBar::sub-page { background: transparent; border: 0; width: 0; height: 0; }
QAbstractScrollArea { background: transparent; }
QScrollArea { border: 0; background: transparent; }
QScrollArea > QWidget > QWidget { background: transparent; }

QSlider::groove:horizontal { height: 4px; background: @Border; border-radius: 2px; }
QSlider::sub-page:horizontal { background: @Accent; border-radius: 2px; }
QSlider::handle:horizontal { background: @TextPrimary; width: 14px; height: 14px; margin: -6px 0; border-radius: 7px; }
QProgressBar { background: @Surface; border: 1px solid @Border; border-radius: @SmallRadiuspx; text-align: center; min-height: 16px; }
QProgressBar::chunk { background: @Accent; border-radius: 4px; }
QSplitter::handle { background: @Border; }
QSplitter::handle:horizontal { width: 1px; }
QSplitter::handle:vertical { height: 1px; }
QMessageBox { background: @Background; }
QDialogButtonBox QPushButton { min-width: 88px; }
QFrame[frameShape="4"], QFrame[frameShape="5"] { color: @Border; }
)CSS");
    const QList<QPair<QString, QString>> Subs = {
        {"@SurfaceElevated", C(K.SurfaceElevated)}, {"@Surface", C(K.Surface)}, {"@Background", C(K.Background)}, {"@Sidebar", C(K.Sidebar)},
        {"@Hover", C(K.Hover)}, {"@Selected", C(K.Selected)}, {"@Border", C(K.Border)},
        {"@TextPrimary", C(K.TextPrimary)}, {"@TextSecondary", C(K.TextSecondary)}, {"@TextDisabled", C(K.TextDisabled)},
        {":/vortex/check.svg", GlyphFile("check", Icon::Check, QColor(0x10, 0x12, 0x15), 14)},
        {":/vortex/radio.svg", RadioGlyphFile(K.Accent)},
        {":/vortex/close.svg", GlyphFile("close", Icon::Close, K.TextSecondary, 12)},
        {"@Accent", C(K.Accent)}, {"@Danger", C(K.Danger)},
        {"@CornerRadius", QString::number(K.CornerRadius)}, {"@SmallRadius", QString::number(K.SmallRadius)},
        {"@ControlHeight", QString::number(K.ControlHeight)}, {"@Mono", K.MonoFamily.section(',', 0, 0)}};
    for (const auto & Sub : Subs)
    {
        S.replace(Sub.first, Sub.second);
    }
    return S;
}

namespace
{
// Every window of the application says whose it is: "Vortex64 - <title>" (the windows that built their own title keep it,
// those of the core's dialogs and of the plugins get the prefix)
class BrandFilter : public QObject
{
public:
    using QObject::QObject;
    bool eventFilter(QObject * Watched, QEvent * Event) override
    {
        if (Event->type() == QEvent::Show && m_Animate)
        {
            if (QMenu * Menu = qobject_cast<QMenu *>(Watched))
            {
                QPropertyAnimation * Fade = new QPropertyAnimation(Menu, "windowOpacity", Menu);
                Fade->setDuration(140);
                Fade->setEasingCurve(QEasingCurve::OutCubic);
                Fade->setStartValue(0.0);
                Fade->setEndValue(1.0);
                Fade->start(QAbstractAnimation::DeleteWhenStopped);
            }
            // the windows of the program (settings, about, information...) appear with a short fade
            else if (QDialog * Dialog = qobject_cast<QDialog *>(Watched); Dialog != nullptr && Dialog->isWindow() && !Event->spontaneous())
            {
                QPropertyAnimation * Fade = new QPropertyAnimation(Dialog, "windowOpacity", Dialog);
                Fade->setDuration(200);
                Fade->setEasingCurve(QEasingCurve::OutCubic);
                Fade->setStartValue(0.0);
                Fade->setEndValue(1.0);
                Fade->start(QAbstractAnimation::DeleteWhenStopped);
            }
        }
        if (Event->type() == QEvent::Show || Event->type() == QEvent::WindowTitleChange)
        {
            QWidget * Widget = qobject_cast<QWidget *>(Watched);
            if (Widget != nullptr && Widget->isWindow() && !m_Busy && (qobject_cast<QDialog *>(Widget) != nullptr || qobject_cast<QMainWindow *>(Widget) != nullptr) && qobject_cast<QMessageBox *>(Widget) == nullptr)
            {
                const QString Title = Widget->windowTitle();
                if (!Title.startsWith(QLatin1String("Vortex64")))
                {
                    m_Busy = true;
                    Widget->setWindowTitle(Title.isEmpty() ? QStringLiteral("Vortex64") : QStringLiteral("Vortex64 - ") + Title);
                    m_Busy = false;
                }
            }
        }
        return false;
    }

    bool m_Animate = qgetenv("VORTEX_NO_ANIM").isEmpty() && QGuiApplication::platformName() != QStringLiteral("offscreen");

private:
    bool m_Busy = false;
};
} // namespace

void ApplyTheme(QApplication & App)
{
    App.installEventFilter(new BrandFilter(&App));
    const Tokens & K = T();
    if (QStyle * Fusion = QStyleFactory::create(QStringLiteral("Fusion")))
    {
        App.setStyle(Fusion);
    }
    QPalette P;
    P.setColor(QPalette::Window, K.Background);
    P.setColor(QPalette::WindowText, K.TextPrimary);
    P.setColor(QPalette::Base, K.Surface);
    P.setColor(QPalette::AlternateBase, K.SurfaceElevated);
    P.setColor(QPalette::Text, K.TextPrimary);
    P.setColor(QPalette::PlaceholderText, K.TextDisabled);
    P.setColor(QPalette::Button, K.SurfaceElevated);
    P.setColor(QPalette::ButtonText, K.TextPrimary);
    P.setColor(QPalette::BrightText, K.Danger);
    P.setColor(QPalette::ToolTipBase, K.SurfaceElevated);
    P.setColor(QPalette::ToolTipText, K.TextPrimary);
    P.setColor(QPalette::Highlight, K.Selected);
    P.setColor(QPalette::HighlightedText, K.TextPrimary);
    P.setColor(QPalette::Link, K.Accent);
    P.setColor(QPalette::Light, K.Hover);
    P.setColor(QPalette::Mid, K.Border);
    P.setColor(QPalette::Dark, K.Background);
    P.setColor(QPalette::Disabled, QPalette::WindowText, K.TextDisabled);
    P.setColor(QPalette::Disabled, QPalette::Text, K.TextDisabled);
    P.setColor(QPalette::Disabled, QPalette::ButtonText, K.TextDisabled);
    App.setPalette(P);
    App.setStyleSheet(StyleSheet());
}
} // namespace Vortex

#pragma once

#include "LibraryModel.h"

#include <QWidget>

class QLabel;
class QPushButton;
class QPainter;

namespace Vortex
{
// The banner above the games: the selected one (the last played when the program opens) with its data and the Start button
class DetailPanel : public QWidget
{
    Q_OBJECT
public:
    explicit DetailPanel(LibraryModel * Model, QWidget * Parent = nullptr);
    void SetRom(const QString & Path);
    QString Rom() const
    {
        return m_Path;
    }
    void Refresh();
    QPushButton * StartButton() const
    {
        return m_Start;
    }

Q_SIGNALS:
    void StartRequested(const QString & Path);

protected:
    void paintEvent(QPaintEvent * Event) override;
    void changeEvent(QEvent * Event) override;

private:
    void PaintBanner(QPainter & P);
    LibraryModel * m_Model;
    QString m_Path;
    QPixmap m_Backdrop;
    QPixmap m_Painted; // the banner as it is drawn (PaintBanner), made again for another game or size
    QLabel * m_Kicker, * m_Thumb, * m_Name, * m_Region, * m_Size, * m_Format, * m_Last, * m_Played;
    QPushButton * m_Start;
};
} // namespace Vortex

#ifndef FRETBOARDWIDGET_H
#define FRETBOARDWIDGET_H

#include <QWidget>
#include <QVector>

#define STRING_COUNT 6

class FretboardWidget : public QWidget
{
    Q_OBJECT
public:
    explicit FretboardWidget(QWidget *parent = nullptr);

    // 数据更新接口
    void setStringsSounding(const QVector<bool>& sounding);
    void setFretDown(const QVector<QVector<bool>>& down);
    void setCurrentPosIndex(int index);
    void setCapoFret(int fret);
    void setActiveBendString(int string);
    void setBendActive(bool active);
    void setVibratoMode(bool vibrato);
    void setSlideSustainActive(bool sustain);
    void setCurrentFret(const QVector<int>& fret);
    void setSlideMode(bool mode, int anchorString = -1, int anchorFret = -1);
    void setCurrentChordName(const QString& name);

    void refresh();

protected:
    void paintEvent(QPaintEvent *event) override;

private:
    QVector<bool> m_stringSounding;
    QVector<QVector<bool>> m_fretDown;
    int m_currentPosIndex;
    int m_capoFret;
    int m_activeBendString;
    bool m_bendActive;
    bool m_vibratoMode;
    bool m_slideSustainActive;
    QVector<int> m_currentFret;
    bool m_slideMode;
    int m_anchorString;
    int m_anchorFret;
    QString m_currentChordName;
};

#endif // FRETBOARDWIDGET_H
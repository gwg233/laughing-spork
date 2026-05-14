#include "FretboardWidget.h"
#include <QPainter>
#include <QLinearGradient>

FretboardWidget::FretboardWidget(QWidget *parent)
    : QWidget(parent)
    , m_stringSounding(6, false)
    , m_fretDown(6, QVector<bool>(6, false))
    , m_currentPosIndex(0)
    , m_capoFret(0)
    , m_activeBendString(-1)
    , m_bendActive(false)
    , m_vibratoMode(false)
    , m_slideSustainActive(false)
    , m_currentFret(6, -1)
    , m_slideMode(false)
    , m_anchorString(-1)
    , m_anchorFret(0)
{
    setMinimumSize(500, 300);
}

void FretboardWidget::setStringsSounding(const QVector<bool>& sounding) {
    m_stringSounding = sounding;
}

void FretboardWidget::setFretDown(const QVector<QVector<bool>>& down) {
    m_fretDown = down;
}

void FretboardWidget::setCurrentPosIndex(int index) {
    m_currentPosIndex = index;
}

void FretboardWidget::setCapoFret(int fret) {
    m_capoFret = fret;
}

void FretboardWidget::setActiveBendString(int string) {
    m_activeBendString = string;
}

void FretboardWidget::setBendActive(bool active) {
    m_bendActive = active;
}

void FretboardWidget::setVibratoMode(bool vibrato) {
    m_vibratoMode = vibrato;
}

void FretboardWidget::setSlideSustainActive(bool sustain) {
    m_slideSustainActive = sustain;
}

void FretboardWidget::setCurrentFret(const QVector<int>& fret) {
    m_currentFret = fret;
}

void FretboardWidget::setSlideMode(bool mode, int anchorString, int anchorFret) {
    m_slideMode = mode;
    m_anchorString = anchorString;
    m_anchorFret = anchorFret;
}

void FretboardWidget::setCurrentChordName(const QString& name) {
    m_currentChordName = name;
}

void FretboardWidget::refresh() {
    update();
}

void FretboardWidget::paintEvent(QPaintEvent *) {
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);

    // 背景
    QLinearGradient boardGrad(0, 0, width(), height());
    boardGrad.setColorAt(0, QColor(50,40,30));
    boardGrad.setColorAt(1, QColor(30,25,20));
    p.fillRect(rect(), boardGrad);

    // 指板区域边距
    int boardX = 30;
    int boardY = 30;
    int boardW = width() - 60;
    int boardH = height() - 60;
    p.fillRect(boardX, boardY, boardW, boardH, QColor(40, 35, 25));

    const int fretCnt = 12;
    double fretW = boardW / (fretCnt + 1.0);
    p.setPen(QPen(QColor(180,160,120), 2));
    for (int i = 1; i <= fretCnt; ++i) {
        p.drawLine(boardX + i * fretW, boardY, boardX + i * fretW, boardY + boardH);
    }

    // 弦
    int strThick[] = {4,3,3,2,2,1};
    int strStep = boardH / (STRING_COUNT + 1);
    for (int s = 0; s < STRING_COUNT; ++s) {
        int y = boardY + strStep * (s + 1);
        p.setPen(QPen(QColor(220,220,200), strThick[s]));
        p.drawLine(boardX + fretW, y, boardX + boardW - fretW, y);
        if (m_stringSounding[s]) {
            p.setPen(QPen(QColor(255,200,80), strThick[s] + 1));
            p.drawLine(boardX + fretW, y, boardX + boardW - fretW, y);
        }
    }

    // 品点
    p.setPen(Qt::NoPen);
    p.setBrush(QColor(200,180,140));
    QVector<int> dotMarks = {3,5,7,9};
    for (int f : dotMarks) {
        int x = boardX + f * fretW + fretW/2;
        int y = boardY + boardH/2;
        p.drawEllipse(x-5, y-5, 10, 10);
    }
    int x12 = boardX + 12 * fretW + fretW/2;
    p.drawEllipse(x12-5, boardY + boardH/2 - 12, 10, 10);
    p.drawEllipse(x12-5, boardY + boardH/2 + 12, 10, 10);

    // 按住的品（红圈）
    for (int s = 0; s < STRING_COUNT; ++s) {
        int y = boardY + strStep * (s + 1);
        for (int f = 1; f <= 5; ++f) {
            if (m_fretDown[s][f]) {
                int x = boardX + (f + m_capoFret) * fretW + fretW/2;
                p.setBrush(QColor(255,80,80));
                p.drawEllipse(x-10, y-10, 20, 20);
                p.setBrush(Qt::white);
                p.drawEllipse(x-6, y-6, 12, 12);
            }
        }
    }

    // 滑音锚点（蓝圈）
    if (m_slideMode && m_anchorString >= 0 && m_anchorString < STRING_COUNT) {
        int y = boardY + strStep * (m_anchorString + 1);
        int x = boardX + (m_anchorFret + m_capoFret) * fretW + fretW/2;
        p.setBrush(QColor(80, 200, 255));
        p.drawEllipse(x - 12, y - 12, 24, 24);
    }

    // 弯音/颤音/滑音保持指示
    if (m_activeBendString >= 0 && (m_bendActive || m_vibratoMode || m_slideSustainActive)) {
        int s = m_activeBendString;
        int y = boardY + strStep * (s + 1);
        int f = m_currentFret[s];
        if (f >= 0) {
            int x = boardX + (f + m_capoFret) * fretW + fretW/2;
            QColor color;
            if (m_vibratoMode) color = QColor(255, 255, 80);
            else if (m_slideSustainActive) color = QColor(150, 80, 255);
            else color = QColor(255, 140, 40);
            p.setBrush(color);
            p.drawEllipse(x - 14, y - 14, 28, 28);
        }
    }

    // 【豆包AI】和弦名
    if (!m_currentChordName.isEmpty()) {
        p.setFont(QFont("Segoe UI", 24, QFont::Bold));
        p.setPen(QColor(255,200,80));
        p.drawText(QRect(boardX, boardY - 50, boardW, 40), Qt::AlignHCenter, m_currentChordName);
    }
}
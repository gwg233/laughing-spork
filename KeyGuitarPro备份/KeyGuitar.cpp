#include "KeyGuitar.h"
#include <QThread>
#include <QMouseEvent>
#include <QKeyEvent>
#include <cmath>

// ==================== LoadingPage 实现 ====================
LoadingPage::LoadingPage(QWidget *parent) : QWidget(parent), progress(0) {
    setWindowFlags(Qt::FramelessWindowHint);
    setAttribute(Qt::WA_TranslucentBackground);
    resize(800, 500);

    progressTimer = new QTimer(this);   // 父对象为 this，Qt 自动析构
    progressTimer->setInterval(20);
    connect(progressTimer, &QTimer::timeout, this, [this]() {
        update();
    });
    progressTimer->start();
}

LoadingPage::~LoadingPage() {
    // Qt 会自动删除 progressTimer，无需手动 delete
}

void LoadingPage::setProgress(int value) {
    progress = qBound(0, value, 100);
    if (progress >= 100) {
        progressTimer->stop();
        QTimer::singleShot(200, this, &LoadingPage::loadingFinished);
    }
}

void LoadingPage::paintEvent(QPaintEvent *) {
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);

    QLinearGradient bg(0, 0, width(), height());
    bg.setColorAt(0, QColor(18, 18, 22));
    bg.setColorAt(1, QColor(32, 32, 40));
    p.fillRect(rect(), bg);

    p.setFont(QFont("Segoe UI", 42, QFont::Bold));
    p.setPen(QColor(255, 200, 80));
    p.drawText(rect().adjusted(0, 80, 0, 0), Qt::AlignHCenter, "🎸 KeyGuitar Pro");

    p.setFont(QFont("Segoe UI", 16));
    p.setPen(QColor(180, 180, 180));
    p.drawText(rect().adjusted(0, 150, 0, 0), Qt::AlignHCenter, "专业键盘吉他模拟器");

    QRectF progressBarRect(150, 320, 500, 8);
    p.setPen(Qt::NoPen);
    p.setBrush(QColor(60, 60, 70));
    p.drawRoundedRect(progressBarRect, 4, 4);

    QRectF fillRect(150, 320, 500 * progress / 100.0, 8);
    QLinearGradient progressGrad(150, 320, 150 + 500 * progress / 100.0, 320);
    progressGrad.setColorAt(0, QColor(255, 180, 60));
    progressGrad.setColorAt(1, QColor(255, 220, 120));
    p.setBrush(progressGrad);
    p.drawRoundedRect(fillRect, 4, 4);

    p.setFont(QFont("Segoe UI", 12));
    p.setPen(QColor(200, 200, 200));
    p.drawText(rect().adjusted(0, 350, 0, 0), Qt::AlignHCenter, QString("正在加载... %1%").arg(progress));

    p.setFont(QFont("Segoe UI", 10));
    p.setPen(QColor(100, 100, 100));
    p.drawText(rect().adjusted(0, 0, 20, 20), Qt::AlignBottom | Qt::AlignRight, "© 2026 KeyGuitar Team");
}

const GuitarPreset guitarPresets[] = {
    {"钢弦指弹", 25, 92, 100, "明亮钢弦，适合指弹"},
    {"尼龙古典", 24, 85, 110, "温暖尼龙弦，古典风格"},
    {"清音电吉他", 27, 88, 90, "Clean Machine，干净通透"},
    {"爵士吉他", 26, 80, 85, "圆润爵士音色"},
    {"过载吉他", 29, 85, 95, "温暖Marshall过载，Slash专用"},
    {"高增益失真", 30, 100, 60, "Destroyer，重金属"},
    {"闷音吉他", 28, 90, 50, "切音闷音效果"},
    {"吉他泛音", 31, 85, 120, "专门的泛音音色"}
};

const int PRESET_COUNT = sizeof(guitarPresets) / sizeof(GuitarPreset);

int KeyGuitar::randVel(int base) {
    return base + QRandomGenerator::global()->bounded(-3, 4);
}

// ==================== KeyGuitar 构造函数 ====================
KeyGuitar::KeyGuitar(QWidget *parent)
    : QWidget(parent),
    m_midiReady(false),
    m_midiOut(nullptr),
    bendTimer(nullptr),
    activeBendString(-1),
    bendActive(false),
    bendTimerStep(0),
    targetBendValue(0),
    currentBendValue(0),
    bendDurationMs(0),
    vibratoMode(false),
    slideStartBendValue(0),
    slideSustainActive(false),
    slideSustainValue(0),
    currentPosIndex(0),
    slideMode(false),
    anchorString(-1),
    anchorFret(0),
    capoFret(0),
    masterVolume(100),
    decayTimer(nullptr),
    metronomeTimer(nullptr),
    bpm(120),
    metronomeEnabled(false),
    beatCount(0),
    currentChordIndex(-1),
    lastPluckedString(0),
    currentPresetIndex(0),
    harmonicType(HARMONIC_OCTAVE),
    harmonicMode(HARMONIC_MODE_NATURAL),
    fretNoiseEnabled(true),
    slideType(SLIDE_NORMAL),
    slideSpeedMultiplier(1.0),
    slideVolumeEnabled(true),      // 默认启用
    preBendValue(0),
    holdSlideActive(false),
    slideInterruptEnabled(true)
{
    setWindowTitle("KeyGuitar Pro");
    setMinimumSize(1400, 900);
    resize(1400, 900);

    baseTone[0] = 40; baseTone[1] = 45; baseTone[2] = 50;
    baseTone[3] = 55; baseTone[4] = 59; baseTone[5] = 64;

    for (int i = 0; i < 6; i++) tuning[i] = 0;
    for (int i = 0; i < 6; i++) for (int j = 0; j < 6; j++) fretDown[i][j] = false;
    for (int i = 0; i < 6; i++) stringSounding[i] = false;
    for (int i = 0; i < 6; i++) soundingNote[i] = -1;
    for (int i = 0; i < 6; i++) currentFret[i] = -1;
    for (int i = 0; i < 6; i++) stringVolume[i] = 127;
    for (int i = 0; i < 6; i++) stringDecayCounter[i] = 0;
    for (int i = 0; i < 6; i++) stringDecayStep[i] = 0.0;

    posTable[0] = {0, 0}; posTable[1] = {1, 0}; posTable[2] = {2, 0};
    posTable[3] = {3, 0}; posTable[4] = {4, 0}; posTable[5] = {5, 1};
    posTable[6] = {6, 2}; posTable[7] = {7, 3}; posTable[8] = {8, 4};
    posTable[9] = {9, 5};

    staticFretKeys[0][0] = Qt::Key_Backspace; staticFretKeys[0][1] = Qt::Key_BracketRight; staticFretKeys[0][2] = Qt::Key_Apostrophe; staticFretKeys[0][3] = Qt::Key_Slash;
    staticFretKeys[1][0] = Qt::Key_Equal;     staticFretKeys[1][1] = Qt::Key_BracketLeft;  staticFretKeys[1][2] = Qt::Key_Semicolon;   staticFretKeys[1][3] = Qt::Key_Period;
    staticFretKeys[2][0] = Qt::Key_Minus;     staticFretKeys[2][1] = Qt::Key_P;            staticFretKeys[2][2] = Qt::Key_L;           staticFretKeys[2][3] = Qt::Key_Comma;
    staticFretKeys[3][0] = Qt::Key_0;         staticFretKeys[3][1] = Qt::Key_O;            staticFretKeys[3][2] = Qt::Key_K;           staticFretKeys[3][3] = Qt::Key_M;
    staticFretKeys[4][0] = Qt::Key_9;         staticFretKeys[4][1] = Qt::Key_I;            staticFretKeys[4][2] = Qt::Key_J;           staticFretKeys[4][3] = Qt::Key_N;
    staticFretKeys[5][0] = Qt::Key_8;         staticFretKeys[5][1] = Qt::Key_U;            staticFretKeys[5][2] = Qt::Key_H;           staticFretKeys[5][3] = Qt::Key_B;

    alt1stCol[0][0] = Qt::Key_7; alt1stCol[0][1] = Qt::Key_Y; alt1stCol[0][2] = Qt::Key_G; alt1stCol[0][3] = Qt::Key_V;
    alt1stCol[1][0] = Qt::Key_6; alt1stCol[1][1] = Qt::Key_T; alt1stCol[1][2] = Qt::Key_F; alt1stCol[1][3] = Qt::Key_C;
    alt1stCol[2][0] = Qt::Key_5; alt1stCol[2][1] = Qt::Key_R; alt1stCol[2][2] = Qt::Key_D; alt1stCol[2][3] = Qt::Key_X;
    alt1stCol[3][0] = Qt::Key_4; alt1stCol[3][1] = Qt::Key_E; alt1stCol[3][2] = Qt::Key_S; alt1stCol[3][3] = Qt::Key_Z;
    alt1stCol[4][0] = Qt::Key_3; alt1stCol[4][1] = Qt::Key_W; alt1stCol[4][2] = Qt::Key_A; alt1stCol[4][3] = Qt::Key_Shift;

    chordLibrary = {
        {"C", {-1, 3, 2, 0, 1, 0}}, {"G", {3, 2, 0, 0, 0, 3}},
        {"Am", {0, 0, 2, 2, 1, 0}}, {"F", {1, 3, 3, 2, 1, 1}},
        {"Dm", {-1, -1, 0, 2, 3, 1}}, {"Em", {0, 2, 2, 0, 0, 0}},
        {"A", {-1, 0, 2, 2, 2, 0}}, {"D", {-1, -1, 0, 2, 3, 2}}
    };

    bendTimer = new QTimer(this);
    bendTimer->setInterval(20);
    bendTimer->setTimerType(Qt::PreciseTimer);
    connect(bendTimer, &QTimer::timeout, this, &KeyGuitar::onBendTimer);

    decayTimer = new QTimer(this);
    decayTimer->setInterval(DECAY_INTERVAL_MS);
    decayTimer->setTimerType(Qt::PreciseTimer);
    connect(decayTimer, &QTimer::timeout, this, [this]() {
        bool anyActive = false;
        static int lastSentVolume[6] = {127, 127, 127, 127, 127, 127};

        for (int s = 0; s < STRING_COUNT; ++s) {
            if (stringSounding[s] && stringDecayCounter[s] > 0) {
                stringVolume[s] = qMax(0, stringVolume[s] - (int)stringDecayStep[s]);
                stringDecayCounter[s]--;

                if (qAbs(stringVolume[s] - lastSentVolume[s]) >= 5) {
                    DWORD msg = (0xB0 | s) | (7 << 8) | (stringVolume[s] << 16);
                    if (m_midiReady && m_midiOut) midiOutShortMsg(m_midiOut, msg);
                    lastSentVolume[s] = stringVolume[s];
                }

                if (stringVolume[s] <= 0 || stringDecayCounter[s] <= 0) {
                    stopStringSound(s);
                    lastSentVolume[s] = 127;
                } else {
                    anyActive = true;
                }
            }
        }
        if (!anyActive) decayTimer->stop();
    });

    metronomeTimer = new QTimer(this);
    metronomeTimer->setTimerType(Qt::PreciseTimer);
    connect(metronomeTimer, &QTimer::timeout, this, [this]() {
        beatCount++;
        if (beatCount % 4 == 1) noteOn(9, 34, 100);
        else noteOn(9, 33, 80);
    });

    updateLayout();
}

KeyGuitar::~KeyGuitar() {
    // Qt 会自动删除所有以 this 为父对象的 QTimer，无需手动 delete
    muteAllStrings();
    closeMIDI();
}

// ==================== 布局更新 ====================
void KeyGuitar::updateLayout() {
    capoBarRect = QRect(40, 80, width() - 80, 40);
    capoButtonWidth = capoBarRect.width() / 13;

    int leftX = 40, leftY = 130, leftW = 280;
    tuningPanelRect = QRect(leftX, leftY + 630, leftW, 200);

    tuningMinusButtons.resize(6);
    tuningPlusButtons.resize(6);
    int btnY = 90, btnH = 24, btnW = 30, space = 10;
    for (int s = 0; s < 6; ++s) {
        int y = tuningPanelRect.y() + btnY + s * (btnH + space);
        tuningMinusButtons[s] = QRect(tuningPanelRect.x() + 100, y, btnW, btnH);
        tuningPlusButtons[s]  = QRect(tuningPanelRect.x() + 190, y, btnW, btnH);
    }
    tuningResetButton = QRect(tuningPanelRect.x() + 20,
                              tuningPanelRect.bottom() - 35,
                              tuningPanelRect.width() - 40, 25);
}

void KeyGuitar::resizeEvent(QResizeEvent *event) {
    updateLayout();
    QWidget::resizeEvent(event);
}

// ==================== 异步 MIDI 初始化 ====================
void KeyGuitar::initMIDI(LoadingPage *loadingPage) {
    m_midiReady = false;
    if (loadingPage) loadingPage->setProgress(10);

    QTimer::singleShot(0, this, [this, loadingPage]() {
        UINT deviceCount = midiOutGetNumDevs();
        if (deviceCount == 0) {
            QMessageBox::warning(this, "MIDI 错误",
                                 "未检测到任何 MIDI 输出设备。\n请安装 VirtualMIDISynth 并加载 Timbres of Heaven 音色库。");
            if (loadingPage) loadingPage->setProgress(100);
            return;
        }
        if (loadingPage) loadingPage->setProgress(30);

        QTimer::singleShot(80, this, [this, loadingPage, deviceCount]() {
            bool opened = false;
            for (UINT i = 0; i < deviceCount; ++i) {
                MIDIOUTCAPS caps;
                if (midiOutGetDevCaps(i, &caps, sizeof(caps)) != MMSYSERR_NOERROR)
                    continue;
                QString name = QString::fromWCharArray(caps.szPname);
                if (name.contains("VirtualMIDISynth", Qt::CaseInsensitive) ||
                    name.contains("Timbres of Heaven", Qt::CaseInsensitive)) {
                    if (midiOutOpen(&m_midiOut, i, 0, 0, CALLBACK_NULL) == MMSYSERR_NOERROR) {
                        m_midiReady = true;
                        opened = true;
                        break;
                    }
                }
            }
            if (!opened) {
                if (midiOutOpen(&m_midiOut, 0, 0, 0, CALLBACK_NULL) == MMSYSERR_NOERROR) {
                    m_midiReady = true;
                } else {
                    QMessageBox::critical(this, "MIDI 错误", "无法打开任何 MIDI 设备。");
                    if (loadingPage) loadingPage->setProgress(100);
                    return;
                }
            }
            if (loadingPage) loadingPage->setProgress(60);

            QTimer::singleShot(50, this, [this, loadingPage]() {
                applyCurrentPreset();

                if (m_midiReady && m_midiOut) {
                    midiOutShortMsg(m_midiOut, (0xC0 | NOISE_CHANNEL) | (120 << 8));
                    midiOutShortMsg(m_midiOut, (0xB0 | NOISE_CHANNEL) | (7 << 8) | (masterVolume << 16));

                    midiOutShortMsg(m_midiOut, (0xC0 | 9) | (0 << 8));
                    midiOutShortMsg(m_midiOut, (0xB0 | 9) | (7 << 8) | (masterVolume << 16));
                }

                // 设置弯音范围（12 半音）
                for (int ch = 0; ch < 6; ++ch) {
                    if (m_midiReady && m_midiOut) {
                        midiOutShortMsg(m_midiOut, (0xB0 | ch) | (101 << 8) | (0 << 16));
                        midiOutShortMsg(m_midiOut, (0xB0 | ch) | (100 << 8) | (0 << 16));
                        midiOutShortMsg(m_midiOut, (0xB0 | ch) | (38 << 8) | (0 << 16));
                        midiOutShortMsg(m_midiOut, (0xB0 | ch) | (6  << 8) | (12 << 16));
                        midiOutShortMsg(m_midiOut, (0xB0 | ch) | (101 << 8) | (127 << 16));
                        midiOutShortMsg(m_midiOut, (0xB0 | ch) | (100 << 8) | (127 << 16));
                    }
                }

                if (loadingPage) loadingPage->setProgress(100);
            });
        });
    });
}

void KeyGuitar::applyCurrentPreset() {
    if (!m_midiReady || !m_midiOut || PRESET_COUNT <= 0) return;
    const GuitarPreset &preset = guitarPresets[currentPresetIndex];
    for (int ch = 0; ch < 6; ++ch) {
        midiOutShortMsg(m_midiOut, (0xC0 | ch) | (preset.program << 8));
        midiOutShortMsg(m_midiOut, (0xB0 | ch) | (7 << 8) | (masterVolume << 16));
        midiOutShortMsg(m_midiOut, (0xB0 | ch) | (71 << 8) | (50 << 16));
        midiOutShortMsg(m_midiOut, (0xB0 | ch) | (72 << 8) | (60 << 16));
    }
    if (m_midiReady && m_midiOut) {
        midiOutShortMsg(m_midiOut, (0xB0 | NOISE_CHANNEL) | (7 << 8) | (masterVolume << 16));
    }
}

void KeyGuitar::closeMIDI() {
    activeBendString = -1;
    bendActive = false;
    vibratoMode = false;
    slideSustainActive = false;

    if (m_midiReady && m_midiOut) {
        for (int ch = 0; ch < 16; ++ch) {
            midiOutShortMsg(m_midiOut, 0xB0 | ch | (0x7B << 8) | (0 << 16));
        }
        midiOutClose(m_midiOut);
        m_midiOut = nullptr;
        m_midiReady = false;
    }
}

// ==================== MIDI 基础函数 ====================
void KeyGuitar::noteOn(int channel, int note, int vel) {
    if (!m_midiReady || !m_midiOut || channel < 0 || channel > 15 || note < 0 || note > 127) return;
    midiOutShortMsg(m_midiOut, (0x90 | channel) | (note << 8) | (vel << 16));
}

void KeyGuitar::noteOff(int channel, int note) {
    if (!m_midiReady || !m_midiOut || channel < 0 || channel > 15 || note < 0 || note > 127) return;
    midiOutShortMsg(m_midiOut, (0x80 | channel) | (note << 8) | (0 << 16));
}

void KeyGuitar::sendPitchBend(int channel, int value) {
    // 边界检查
    if (!m_midiReady || !m_midiOut || channel < 0 || channel >= STRING_COUNT) return;
    value = qBound(-8192, value, 8191);
    int v = value + 8192;
    int lsb = v & 0x7F, msb = (v >> 7) & 0x7F;
    midiOutShortMsg(m_midiOut, (0xE0 | channel) | (lsb << 8) | (msb << 16));
}

int KeyGuitar::getNote(int string, int actualFret) const {
    return baseTone[string] + tuning[string] + capoFret + actualFret + posTable[currentPosIndex].globalOffset;
}

// ==================== 弯音复位 ====================
void KeyGuitar::resetPitchBend() {
    if (activeBendString >= 0 && activeBendString < STRING_COUNT) {
        sendPitchBend(activeBendString, 0);
        currentBendValue = 0;
    }
    slideSustainActive = false;
    slideSustainValue = 0;
    holdSlideActive = false;
    if (!bendActive && !vibratoMode) {
        bendTimer->stop();
    }
}

// ==================== 弦发音控制 ====================
void KeyGuitar::setStringSound(int string, int note, int vel) {
    resetPitchBend();  // 新音开始，复位之前弦的弯音

    if (stringSounding[string]) {
        noteOff(string, soundingNote[string]);
        midiOutShortMsg(m_midiOut, 0xB0 | string | (0x7B << 8) | (0 << 16));
    }

    stringVolume[string] = 127;
    if (m_midiReady && m_midiOut) {
        midiOutShortMsg(m_midiOut, (0xB0 | string) | (7 << 8) | (masterVolume << 16));
    }

    const GuitarPreset &preset = guitarPresets[currentPresetIndex];
    int baseDecay[] = {2800, 2500, 2200, 1800, 1400, 1100};
    int decayTime = baseDecay[string] * preset.decayMultiplier / 100;

    int steps = decayTime / DECAY_INTERVAL_MS;
    stringDecayStep[string] = 127.0 / steps;
    stringDecayCounter[string] = steps;
    if (!decayTimer->isActive()) decayTimer->start();

    stringSounding[string] = true;
    soundingNote[string] = note;
    currentFret[string] = note - baseTone[string] - tuning[string] - capoFret - posTable[currentPosIndex].globalOffset;
    if (currentFret[string] < 0) currentFret[string] = 0;
    noteOn(string, note, vel);
    lastPluckedString = string;
    sendPitchBend(string, 0);
    currentBendValue = 0;
    activeBendString = string;   // 将当前发音弦设为活动弦
}

void KeyGuitar::stopStringSound(int string) {
    if (string < 0 || string >= STRING_COUNT) return;
    if (stringSounding[string]) {
        noteOff(string, soundingNote[string]);
        stringSounding[string] = false;
        soundingNote[string] = -1;
        currentFret[string] = -1;
        sendPitchBend(string, 0);
    }
    stringDecayCounter[string] = 0;
    stringVolume[string] = 0;
}

void KeyGuitar::muteAllStrings() {
    if (decayTimer && decayTimer->isActive()) decayTimer->stop();
    for (int s = 0; s < 6; ++s) {
        stringDecayCounter[s] = 0;
        stopStringSound(s);
    }
}

// ==================== 演奏技巧函数 ====================
void KeyGuitar::hammerOn(int string, int fret) {
    if (fret <= 0 || fret > 5 || string < 0 || string >= 6 || !stringSounding[string]) return;
    const GuitarPreset &preset = guitarPresets[currentPresetIndex];
    setStringSound(string, getNote(string, fret), randVel(preset.velocity - 12));
}

void KeyGuitar::pullOff(int string, int fret) {
    if (fret <= 0 || fret > 5 || string < 0 || string >= 6 || !stringSounding[string]) return;
    if (currentFret[string] != fret) return;

    const GuitarPreset &preset = guitarPresets[currentPresetIndex];
    int lowerFret = 0;
    for (int f = fret-1; f >= 1; --f) {
        if (fretDown[string][f]) { lowerFret = f; break; }
    }

    setStringSound(string, getNote(string, lowerFret), randVel(preset.velocity - 17));
}

void KeyGuitar::pluckString(int string) {
    int activeFret = 0;
    for (int f = 5; f >= 1; --f)
        if (fretDown[string][f]) { activeFret = f; break; }

    const GuitarPreset &preset = guitarPresets[currentPresetIndex];
    setStringSound(string, getNote(string, activeFret), randVel(preset.velocity));
}

void KeyGuitar::strumLow() {
    for(int s=0;s<3;++s) {
        QTimer::singleShot(s * STRUM_DELAY_MS, this, [this, s]() {
            pluckString(s);
        });
    }
}

void KeyGuitar::strumHigh() {
    for(int s=3;s<6;++s) {
        QTimer::singleShot((s-3) * STRUM_DELAY_MS, this, [this, s]() {
            pluckString(s);
        });
    }
}

void KeyGuitar::strumAllDown() {
    for(int s=0;s<6;++s) {
        QTimer::singleShot(s * STRUM_DELAY_MS, this, [this, s]() {
            pluckString(s);
        });
    }
}

void KeyGuitar::strumAllUp() {
    for(int s=5;s>=0;--s) {
        QTimer::singleShot((5-s) * STRUM_DELAY_MS, this, [this, s]() {
            pluckString(s);
        });
    }
}

void KeyGuitar::playStringSlap() {
    muteAllStrings();
    noteOn(9, 39, randVel(115));
    noteOn(9, 37, randVel(90));
}

void KeyGuitar::playBodySlap() {
    noteOn(9, 35, randVel(100));
}

void KeyGuitar::playFretNoise(int string, int velocity) {
    if (!m_midiReady || !m_midiOut || string < 0 || string >= 6 || !fretNoiseEnabled) return;
    int noiseNote = 50 + string * 3;
    noteOn(NOISE_CHANNEL, noiseNote, randVel(velocity * 0.6));
    QTimer::singleShot(100, this, [this, noiseNote]() {
        noteOff(NOISE_CHANNEL, noiseNote);
    });
}

void KeyGuitar::playNaturalHarmonic(int string) {
    if (string < 0 || string >= STRING_COUNT) return;
    resetPitchBend();
    midiOutShortMsg(m_midiOut, 0xB0 | string | (0x7B << 8) | (0 << 16));
    stopStringSound(string);

    if (harmonicMode == HARMONIC_MODE_ELECTRIC) {
        int originalProgram = guitarPresets[currentPresetIndex].program;
        midiOutShortMsg(m_midiOut, (0xC0 | string) | (31 << 8));
        int note = getNote(string, 0) + harmonicType;
        noteOn(string, note, 85);
        QTimer::singleShot(1500, this, [this, string, note, originalProgram]() {
            noteOff(string, note);
            midiOutShortMsg(m_midiOut, (0xC0 | string) | (originalProgram << 8));
        });
        return;
    }

    int baseNote = getNote(string, 0);
    int harmonicNote = baseNote + harmonicType;
    int harmonicVelocity = 75 - ((harmonicType - 12) / 4 * 5);
    harmonicVelocity = qBound(40, harmonicVelocity, 75);

    noteOn(string, harmonicNote, harmonicVelocity);

    int baseDecay[] = {1200, 1000, 800, 600, 500, 400};
    const GuitarPreset &preset = guitarPresets[currentPresetIndex];
    int decayTime = baseDecay[string] * preset.decayMultiplier / 100;

    int steps = decayTime / DECAY_INTERVAL_MS;
    stringDecayStep[string] = 127.0 / steps;
    stringDecayCounter[string] = steps;
    if (!decayTimer->isActive()) decayTimer->start();

    stringSounding[string] = true;
    soundingNote[string] = harmonicNote;
    currentFret[string] = 0;
    lastPluckedString = string;
    sendPitchBend(string, 0);
    currentBendValue = 0;
}

void KeyGuitar::playArtificialHarmonic(int string) {
    if (string < 0 || string >= STRING_COUNT) return;
    resetPitchBend();
    int activeFret = 0;
    for (int f = 5; f >= 1; --f) if (fretDown[string][f]) { activeFret = f; break; }
    midiOutShortMsg(m_midiOut, 0xB0 | string | (0x7B << 8) | (0 << 16));
    stopStringSound(string);

    if (harmonicMode == HARMONIC_MODE_ELECTRIC) {
        int originalProgram = guitarPresets[currentPresetIndex].program;
        midiOutShortMsg(m_midiOut, (0xC0 | string) | (31 << 8));
        int note = getNote(string, activeFret) + harmonicType;
        noteOn(string, note, 85);
        QTimer::singleShot(1500, this, [this, string, note, originalProgram]() {
            noteOff(string, note);
            midiOutShortMsg(m_midiOut, (0xC0 | string) | (originalProgram << 8));
        });
        return;
    }

    int baseNote = getNote(string, activeFret);
    int harmonicNote = baseNote + harmonicType;
    int harmonicVelocity = 80 - ((harmonicType - 12) / 4 * 5);
    harmonicVelocity = qBound(45, harmonicVelocity, 80);

    noteOn(string, harmonicNote, harmonicVelocity);

    int baseDecay[] = {1400, 1200, 1000, 800, 600, 500};
    const GuitarPreset &preset = guitarPresets[currentPresetIndex];
    int decayTime = baseDecay[string] * preset.decayMultiplier / 100;

    int steps = decayTime / DECAY_INTERVAL_MS;
    stringDecayStep[string] = 127.0 / steps;
    stringDecayCounter[string] = steps;
    if (!decayTimer->isActive()) decayTimer->start();

    stringSounding[string] = true;
    soundingNote[string] = harmonicNote;
    currentFret[string] = activeFret;
    lastPluckedString = string;
    sendPitchBend(string, 0);
    currentBendValue = 0;
}

void KeyGuitar::triggerSmartHarmonic() {
    int target = -1;
    for (int s = 5; s >= 0; --s) {
        for (int f = 5; f >= 1; --f) {
            if (fretDown[s][f]) { target = s; break; }
        }
        if (target >= 0) break;
    }
    if (target >= 0) playArtificialHarmonic(target);
    else if (lastPluckedString >= 0) playNaturalHarmonic(lastPluckedString);
}

void KeyGuitar::cycleHarmonicType() {
    switch (harmonicType) {
    case HARMONIC_OCTAVE: harmonicType = HARMONIC_FIFTH; break;
    case HARMONIC_FIFTH: harmonicType = HARMONIC_FOURTH; break;
    case HARMONIC_FOURTH: harmonicType = HARMONIC_MAJOR_THIRD; break;
    case HARMONIC_MAJOR_THIRD: harmonicType = HARMONIC_OCTAVE; break;
    }
    update();
}

void KeyGuitar::cycleHarmonicMode() {
    harmonicMode = (harmonicMode == HARMONIC_MODE_NATURAL) ? HARMONIC_MODE_ELECTRIC : HARMONIC_MODE_NATURAL;
    update();
}

void KeyGuitar::nextPreset() {
    currentPresetIndex = (currentPresetIndex + 1) % PRESET_COUNT;
    applyCurrentPreset();
    update();
}

void KeyGuitar::prevPreset() {
    currentPresetIndex = (currentPresetIndex - 1 + PRESET_COUNT) % PRESET_COUNT;
    applyCurrentPreset();
    update();
}

// ==================== 滑音核心函数 ====================
void KeyGuitar::startSlideTo(int target, int ms, SlideType type) {
    if (activeBendString < 0 || !stringSounding[activeBendString]) return;

    // 停止颤音，避免冲突
    if (vibratoMode) stopVibrato();

    int fretDiff = qAbs(target) / PITCH_BEND_PER_SEMITONE;
    if (ms <= 0) {
        ms = qBound(80, (int)(fretDiff * DEFAULT_SLIDE_SPEED * slideSpeedMultiplier), 500);
    }

    if (fretDiff >= 1 && fretNoiseEnabled) {
        int noiseVel = qBound(40, 50 + fretDiff * 4, 90);
        playFretNoise(activeBendString, noiseVel);
    }

    // 预滑音模式
    if (type == SLIDE_PREBEND) {
        sendPitchBend(activeBendString, target);
        currentBendValue = target;
        preBendValue = target;
        QTimer::singleShot(PREBEND_HOLD_TIME, this, [this, target]() {
            targetBendValue = 0;
            bendDurationMs = qBound(100, (int)(qAbs(target) / PITCH_BEND_PER_SEMITONE * DEFAULT_SLIDE_SPEED), 300);
            bendTimerStep = 0;
            slideStartBendValue = currentBendValue;
            bendActive = true;
            if (!bendTimer->isActive()) bendTimer->start();
        });
        return;
    }

    // 反向滑音
    if (type == SLIDE_REVERSE) {
        sendPitchBend(activeBendString, target);
        currentBendValue = target;
        targetBendValue = 0;
    } else {
        targetBendValue = target;
    }

    slideType = type;
    bendDurationMs = ms;
    bendTimerStep = 0;
    slideStartBendValue = currentBendValue;
    slideSustainActive = false;
    bendActive = true;

    if (!bendTimer->isActive()) bendTimer->start();
}

void KeyGuitar::stopSlide() {
    bendActive = false;
    vibratoMode = false;
    resetPitchBend();
}

void KeyGuitar::cycleSlideSpeed() {
    if (slideSpeedMultiplier == 1.0) slideSpeedMultiplier = 0.7;
    else if (slideSpeedMultiplier == 0.7) slideSpeedMultiplier = 1.5;
    else slideSpeedMultiplier = 1.0;
    update();
}

void KeyGuitar::toggleHoldSlide() {
    holdSlideActive = !holdSlideActive;
    update();
}

void KeyGuitar::toggleSlideVolume() {
    slideVolumeEnabled = !slideVolumeEnabled;
    update();
}

// ==================== onBendTimer（重要优化） ====================
void KeyGuitar::onBendTimer() {
    if (!m_midiReady || !m_midiOut) {
        bendActive = false;
        vibratoMode = false;
        slideSustainActive = false;
        bendTimer->stop();
        return;
    }

    if (activeBendString < 0 || activeBendString >= STRING_COUNT) {
        bendActive = false;
        vibratoMode = false;
        slideSustainActive = false;
        bendTimer->stop();
        return;
    }

    // 滑音/推弦阶段
    if (bendActive) {
        bendTimerStep++;
        float prog = qMin(1.0f, (float)bendTimerStep / (bendDurationMs / 20.0f));
        prog = 1.0f - pow(1.0f - prog, 2.0f); // 缓动曲线

        currentBendValue = slideStartBendValue +
                           (int)((targetBendValue - slideStartBendValue) * prog);
        if (prog >= 1.0f) {
            currentBendValue = targetBendValue;
            bendActive = false;
            // 进入保持态
            slideSustainActive = true;
            slideSustainValue = currentBendValue;
        }
        sendPitchBend(activeBendString, currentBendValue);

        // 滑音音量衰减（如果启用）
        if (slideVolumeEnabled && stringSounding[activeBendString]) {
            int newVol = qMax(60, (int)(stringVolume[activeBendString] * SLIDE_VOLUME_DECAY));
            stringVolume[activeBendString] = newVol;
            DWORD msg = (0xB0 | activeBendString) | (7 << 8) | (newVol << 16);
            if (m_midiReady && m_midiOut) midiOutShortMsg(m_midiOut, msg);
        }
        return;
    }

    // 颤音阶段
    if (vibratoMode) {
        float phase = bendTimerStep * 0.25f;
        int vib = (int)(std::sin(phase) * 400);
        int baseBend = slideSustainActive ? slideSustainValue : 0;
        sendPitchBend(activeBendString, baseBend + vib);
        bendTimerStep++;
        return;
    }

    // 无活动且无保持 -> 停止定时器并归零
    if (!slideSustainActive) {
        bendTimer->stop();
        sendPitchBend(activeBendString, 0);
        currentBendValue = 0;
    }
}

void KeyGuitar::startBendUp() {
    if (activeBendString < 0 || !stringSounding[activeBendString]) activeBendString = lastPluckedString;
    if (activeBendString < 0) return;
    resetPitchBend();
    startSlideTo(2 * PITCH_BEND_PER_SEMITONE, 150);
}

void KeyGuitar::startBendDown() {
    if (activeBendString < 0) return;
    resetPitchBend();
    startSlideTo(0, 100);
}

void KeyGuitar::startVibrato() {
    if (activeBendString < 0 || !stringSounding[activeBendString]) activeBendString = lastPluckedString;
    if (activeBendString < 0) return;
    vibratoMode = true;
    bendTimerStep = 0;
    if (!bendTimer->isActive()) bendTimer->start();
}

void KeyGuitar::stopVibrato() {
    vibratoMode = false;
    if (!bendActive && !slideSustainActive) {
        bendTimer->stop();
        sendPitchBend(activeBendString, 0);
        currentBendValue = 0;
    }
}

void KeyGuitar::switchToPos(int index) {
    if (index < 0 || index >= POS_COUNT) return;
    PosConfig newCfg = posTable[index];

    if (slideMode && activeBendString >= 0 && stringSounding[activeBendString]) {
        int oldNote = soundingNote[activeBendString];
        int fret = currentFret[activeBendString];
        int newNote = baseTone[activeBendString] + tuning[activeBendString] + capoFret + fret + newCfg.globalOffset;
        int diff = newNote - oldNote;

        if (diff != 0) {
            int ms = qBound(80, (int)(qAbs(diff) * DEFAULT_SLIDE_SPEED * slideSpeedMultiplier), 300);
            startSlideTo(diff * PITCH_BEND_PER_SEMITONE, ms);
        }
    }

    currentPosIndex = index;
    anchorString = -1;
    update();
}

void KeyGuitar::mapKeyToStringFret(int key, int &string, int &fret) const {
    const PosConfig &cfg = posTable[currentPosIndex];
    int cs = cfg.colShift;

    int firstAltString = 6 - cs;
    for (int i = 0; i < cs; ++i) {
        const int *altKeys = alt1stCol[i];
        for (int f = 0; f < 4; ++f) {
            if (altKeys[f] == key) {
                string = firstAltString + i;
                fret = f + 1;
                return;
            }
        }
    }

    for (int s = cs; s < 6; ++s) {
        const int *staticKeys = staticFretKeys[s];
        for (int f = 0; f < 4; ++f) {
            if (staticKeys[f] == key) {
                string = s - cs;
                fret = f + 1;
                return;
            }
        }
    }

    string = -1;
    fret = -1;
}

bool KeyGuitar::isKeypadScanCode(quint32 scan) const {
    return (scan >= 0x47 && scan <= 0x53) || scan == 0x37 || scan == 0x4A || scan == 0x4E || scan == 0x11C;
}

QString KeyGuitar::keyToName(int key) const {
    static QMap<int, QString> names = {
        {Qt::Key_Backspace, "Bksp"}, {Qt::Key_BracketRight, "]"}, {Qt::Key_Apostrophe, "'"}, {Qt::Key_Slash, "/"},
        {Qt::Key_Equal, "="}, {Qt::Key_BracketLeft, "["}, {Qt::Key_Semicolon, ";"}, {Qt::Key_Period, "."},
        {Qt::Key_Minus, "-"}, {Qt::Key_P, "P"}, {Qt::Key_L, "L"}, {Qt::Key_Comma, ","},
        {Qt::Key_0, "0"}, {Qt::Key_O, "O"}, {Qt::Key_K, "K"}, {Qt::Key_M, "M"},
        {Qt::Key_9, "9"}, {Qt::Key_I, "I"}, {Qt::Key_J, "J"}, {Qt::Key_N, "N"},
        {Qt::Key_8, "8"}, {Qt::Key_U, "U"}, {Qt::Key_H, "H"}, {Qt::Key_B, "B"},
        {Qt::Key_7, "7"}, {Qt::Key_Y, "Y"}, {Qt::Key_G, "G"}, {Qt::Key_V, "V"},
        {Qt::Key_6, "6"}, {Qt::Key_T, "T"}, {Qt::Key_F, "F"}, {Qt::Key_C, "C"},
        {Qt::Key_5, "5"}, {Qt::Key_R, "R"}, {Qt::Key_D, "D"}, {Qt::Key_X, "X"},
        {Qt::Key_4, "4"}, {Qt::Key_E, "E"}, {Qt::Key_S, "S"}, {Qt::Key_Z, "Z"},
        {Qt::Key_3, "3"}, {Qt::Key_W, "W"}, {Qt::Key_A, "A"}, {Qt::Key_Shift, "LShift"}
    };
    return names.value(key, "?");
}

// ==================== 设置函数 ====================
void KeyGuitar::setCapo(int fret) {
    if (fret < 0 || fret > 12 || fret == capoFret) return;
    muteAllStrings();
    capoFret = fret;
    update();
}

void KeyGuitar::increaseCapo() {
    setCapo(capoFret + 1);
}

void KeyGuitar::decreaseCapo() {
    setCapo(capoFret - 1);
}

void KeyGuitar::resetTuning() {
    muteAllStrings();
    for (int i = 0; i < 6; i++) tuning[i] = 0;
    update();
}

void KeyGuitar::tuneString(int string, int delta) {
    if (string < 0 || string >= 6) return;
    tuning[string] = qBound(-12, tuning[string] + delta, 12);
    update();
}

QString KeyGuitar::getTuningName() const {
    if (tuning[0] == 0 && tuning[1] == 0 && tuning[2] == 0 &&
        tuning[3] == 0 && tuning[4] == 0 && tuning[5] == 0) {
        return "标准调弦 (EADGBE)";
    }
    if (tuning[0] == -2 && tuning[1] == 0 && tuning[2] == 0 &&
        tuning[3] == 0 && tuning[4] == 0 && tuning[5] == -2) {
        return "Drop D调弦 (DADGBE)";
    }
    if (tuning[0] == -1 && tuning[1] == -1 && tuning[2] == -1 &&
        tuning[3] == -1 && tuning[4] == -1 && tuning[5] == -1) {
        return "降半音调弦 (Eb Ab Db Gb Bb Eb)";
    }
    if (tuning[0] == -2 && tuning[1] == -2 && tuning[2] == -2 &&
        tuning[3] == -2 && tuning[4] == -2 && tuning[5] == -2) {
        return "降全音调弦 (DGCFAD)";
    }
    return "自定义调弦";
}

void KeyGuitar::setMasterVolume(int volume) {
    masterVolume = qBound(0, volume, 127);
    if (m_midiReady && m_midiOut) {
        for (int ch = 0; ch < 6; ++ch) {
            midiOutShortMsg(m_midiOut, (0xB0 | ch) | (7 << 8) | (masterVolume << 16));
        }
        midiOutShortMsg(m_midiOut, (0xB0 | 9) | (7 << 8) | (masterVolume << 16));
        midiOutShortMsg(m_midiOut, (0xB0 | NOISE_CHANNEL) | (7 << 8) | (masterVolume << 16));
    }
    update();
}

void KeyGuitar::toggleMetronome() {
    metronomeEnabled = !metronomeEnabled;
    if (metronomeEnabled) {
        int interval = 60000 / bpm;
        metronomeTimer->start(interval);
        beatCount = 0;
    } else {
        metronomeTimer->stop();
    }
    update();
}

void KeyGuitar::setBPM(int newBPM) {
    bpm = qBound(40, newBPM, 240);
    if (metronomeEnabled) {
        int interval = 60000 / bpm;
        metronomeTimer->setInterval(interval);
    }
    update();
}

void KeyGuitar::playChord(int chordIndex) {
    if (chordIndex < 0 || chordIndex >= chordLibrary.size()) return;
    muteAllStrings();

    const GuitarPreset preset = guitarPresets[currentPresetIndex];
    const Chord chord = chordLibrary[chordIndex];

    int delay = 0;
    for (int s = 0; s < 6; ++s) {
        if (chord.frets[s] >= 0) {
            QTimer::singleShot(delay, this, [this, s, chord, preset]() {
                setStringSound(s, getNote(s, chord.frets[s]), randVel(preset.velocity - 10));
            });
            delay += STRUM_DELAY_MS;
        }
    }

    currentChordIndex = chordIndex;
    update();
}

// ==================== 事件处理 ====================
void KeyGuitar::mousePressEvent(QMouseEvent *event) {
    if (capoBarRect.contains(event->pos())) {
        const int labelW = 70;
        int totalArea = capoBarRect.width() - labelW;
        int oneBtnW = totalArea / 13;

        int clickX = event->x() - capoBarRect.x() - labelW;
        int clickedFret = clickX / oneBtnW;

        clickedFret = qBound(0, clickedFret, 12);
        setCapo(clickedFret);
        return;
    }
    if (tuningPanelRect.contains(event->pos())) {
        if (tuningResetButton.contains(event->pos())) {
            resetTuning();
            return;
        }

        for (int s = 0; s < 6; ++s) {
            if (tuningMinusButtons[s].contains(event->pos())) {
                tuneString(s, -1);
                return;
            }
            if (tuningPlusButtons[s].contains(event->pos())) {
                tuneString(s, 1);
                return;
            }
        }
    }
    QWidget::mousePressEvent(event);
}

void KeyGuitar::keyPressEvent(QKeyEvent *e) {
    int key = e->key();
    if (e->isAutoRepeat()) return;
    if (keyLock.contains(key)) return;
    keyLock.insert(key);

    quint32 scan = e->nativeScanCode();
    bool isKeypad = isKeypadScanCode(scan);
    bool ctrlPressed = e->modifiers() & Qt::ControlModifier;
    bool altPressed = e->modifiers() & Qt::AltModifier;
    bool shiftPressed = e->modifiers() & Qt::ShiftModifier;

    if (key == Qt::Key_Enter || (key == Qt::Key_Return && (scan == 0x11C || scan == 0x1C))) {
        triggerSmartHarmonic();
        update();
        return;
    }

    if (!isKeypad) {
        // 滑音触发
        if (key == Qt::Key_Space && !ctrlPressed && !altPressed && !shiftPressed) {
            slideMode = true;
            slideType = SLIDE_NORMAL;
            anchorString = -1;
            update();
            return;
        }

        if (key == Qt::Key_Space && ctrlPressed && !altPressed && !shiftPressed) {
            slideMode = true;
            slideType = SLIDE_PREBEND;
            anchorString = -1;
            update();
            return;
        }

        if (key == Qt::Key_Space && altPressed && !ctrlPressed && !shiftPressed) {
            slideMode = true;
            slideType = SLIDE_REVERSE;
            anchorString = -1;
            update();
            return;
        }

        if (key == Qt::Key_Escape) {
            stopSlide();
            holdSlideActive = false;
            update();
            return;
        }

        if (key == Qt::Key_Tab) {
            cycleSlideSpeed();
            return;
        }

        if (key == Qt::Key_CapsLock) {
            toggleHoldSlide();
            return;
        }

        if (key == Qt::Key_V && !ctrlPressed && !altPressed && !shiftPressed) {
            toggleSlideVolume();   // 新增：切换滑音音量衰减
            return;
        }

        // 把位切换
        if (key == Qt::Key_Insert) { switchToPos(0); return; }
        if (key == Qt::Key_F12) { switchToPos(1); return; }
        if (key == Qt::Key_F11) { switchToPos(2); return; }
        if (key == Qt::Key_F10) { switchToPos(3); return; }
        if (key == Qt::Key_F9)  { switchToPos(4); return; }
        if (key == Qt::Key_F8)  { switchToPos(5); return; }
        if (key == Qt::Key_F7)  { switchToPos(6); return; }
        if (key == Qt::Key_F6)  { switchToPos(7); return; }
        if (key == Qt::Key_F5)  { switchToPos(8); return; }
        if (key == Qt::Key_F4)  { switchToPos(9); return; }
        if (key == Qt::Key_QuoteLeft) { playSweetChildIntro(); return; }

        // 推弦颤音
        if (key == Qt::Key_Up && !ctrlPressed && !altPressed && !shiftPressed) { startBendUp(); return; }
        if (key == Qt::Key_Down && !ctrlPressed && !altPressed && !shiftPressed) { startBendDown(); return; }
        if (key == Qt::Key_Shift && scan == 0x36) { startVibrato(); return; }
        if (key == Qt::Key_NumLock) { muteAllStrings(); update(); return; }

        // 音色与泛音
        if (key == Qt::Key_PageUp) { nextPreset(); return; }
        if (key == Qt::Key_PageDown) { prevPreset(); return; }
        if (key == Qt::Key_Home) { cycleHarmonicType(); return; }
        if (key == Qt::Key_End) { cycleHarmonicMode(); return; }

        // 音量与节拍器
        if (key == Qt::Key_F1 && !ctrlPressed && !altPressed && !shiftPressed) { setMasterVolume(masterVolume - 5); return; }
        if (key == Qt::Key_F2 && !ctrlPressed && !altPressed && !shiftPressed) { setMasterVolume(masterVolume + 5); return; }
        if (key == Qt::Key_F3 && !ctrlPressed && !altPressed && !shiftPressed) { toggleMetronome(); return; }
        if (key == Qt::Key_F1 && ctrlPressed) { setBPM(bpm - 5); return; }
        if (key == Qt::Key_F2 && ctrlPressed) { setBPM(bpm + 5); return; }

        // 变调夹
        if (ctrlPressed && key == Qt::Key_BracketLeft) { decreaseCapo(); return; }
        if (ctrlPressed && key == Qt::Key_BracketRight) { increaseCapo(); return; }
        if (ctrlPressed && key == Qt::Key_Apostrophe) { setCapo(0); return; }

        // 调弦
        if (shiftPressed && key >= Qt::Key_F1 && key <= Qt::Key_F6) {
            int string = key - Qt::Key_F1;
            tuneString(string, 1);
            return;
        }
        if (shiftPressed && key == Qt::Key_F7) {
            tuneString(0, -1);
            return;
        }
        if (shiftPressed && key == Qt::Key_F8) {
            resetTuning();
            return;
        }

        // 和弦
        if (altPressed && key >= Qt::Key_1 && key <= Qt::Key_8) {
            playChord(key - Qt::Key_1);
            return;
        }

        // 品丝按下
        int str, fr;
        mapKeyToStringFret(key, str, fr);
        if (str >= 0 && fr >= 1) {
            fretDown[str][fr] = true;
            if (slideMode) {
                if (anchorString < 0 && stringSounding[str]) {
                    anchorString = str;
                    anchorFret = fr;
                    activeBendString = str;
                } else if (str == anchorString) {
                    int curNote = soundingNote[anchorString];
                    int tgtNote = getNote(anchorString, fr);
                    int diff = tgtNote - curNote;
                    if (diff != 0) {
                        startSlideTo(diff * PITCH_BEND_PER_SEMITONE, 0, slideType);
                    }
                }
            } else if (stringSounding[str]) {
                hammerOn(str, fr);
            }
            update();
            return;
        }
    }

    // 数字小键盘拨弦
    if (isKeypad) {
        switch (key) {
        case Qt::Key_1: pluckString(0); break;
        case Qt::Key_2: pluckString(1); break;
        case Qt::Key_3: pluckString(2); break;
        case Qt::Key_7: pluckString(3); break;
        case Qt::Key_8: pluckString(4); break;
        case Qt::Key_9: pluckString(5); break;
        case Qt::Key_Minus:    strumLow(); break;
        case Qt::Key_Plus:     strumHigh(); break;
        case Qt::Key_Asterisk: strumAllDown(); break;
        case Qt::Key_Slash:    strumAllUp(); break;
        case Qt::Key_0:        playStringSlap(); break;
        case Qt::Key_Period:   playBodySlap(); break;
        default: break;
        }
        update();
    }
    QWidget::keyPressEvent(e);
}

void KeyGuitar::keyReleaseEvent(QKeyEvent *e) {
    int key = e->key();
    if (e->isAutoRepeat()) return;
    keyLock.remove(key);

    quint32 scan = e->nativeScanCode();
    if (!isKeypadScanCode(scan)) {
        if (key == Qt::Key_Space) {
            slideMode = false;
            slideType = SLIDE_NORMAL;
            anchorString = -1;
            update();
            return;
        }

        int str, fr;
        mapKeyToStringFret(key, str, fr);
        if (str >= 0 && fr >= 1) {
            if (stringSounding[str] && currentFret[str] == fr) {
                pullOff(str, fr);
            }
            fretDown[str][fr] = false;
            update();
            return;
        }

        if ((key == Qt::Key_Up || key == Qt::Key_Down) && !bendActive && activeBendString >= 0) {
            resetPitchBend();
        }

        if (key == Qt::Key_Shift && scan == 0x36) {
            stopVibrato();
        }
    }
    QWidget::keyReleaseEvent(e);
}

// ==================== paintEvent（只保留绘制，无布局计算） ====================
void KeyGuitar::paintEvent(QPaintEvent *) {
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    p.setRenderHint(QPainter::SmoothPixmapTransform);

    // 全局背景
    QLinearGradient bg(0, 0, width(), height());
    bg.setColorAt(0, QColor(18, 18, 26));
    bg.setColorAt(1, QColor(28, 28, 38));
    p.fillRect(rect(), bg);

    // 顶部状态栏
    QRect topBar(0, 0, width(), 70);
    QLinearGradient topBarGrad(0, 0, 0, 70);
    topBarGrad.setColorAt(0, QColor(35, 35, 45, 220));
    topBarGrad.setColorAt(1, QColor(25, 25, 35, 180));
    p.fillRect(topBar, topBarGrad);

    p.setFont(QFont("Segoe UI", 24, QFont::Bold));
    p.setPen(QColor(255, 200, 80));
    p.drawText(QPointF(40, 45), "KeyGuitar Pro 键盘吉他");

    auto drawStatusCard = [&](int x, QString icon, QString text, QColor color) {
        QRectF r(x, 15, 140, 40);
        p.setPen(Qt::NoPen);
        p.setBrush(QColor(45, 45, 55, 200));
        p.drawRoundedRect(r, 8, 8);

        p.setFont(QFont("Segoe UI", 14));
        p.setPen(color);
        p.drawText(r.adjusted(15, 0, 0, 0), Qt::AlignVCenter, icon);

        p.setFont(QFont("Segoe UI", 12));
        p.setPen(QColor(220, 220, 220));
        p.drawText(r.adjusted(45, 0, -10, 0), Qt::AlignVCenter, text);
    };

    const GuitarPreset &currentPreset = guitarPresets[currentPresetIndex];
    drawStatusCard(width() - 620, "🎵", currentPreset.name, QColor(255, 200, 80));
    drawStatusCard(width() - 460, "🔊", QString("%1%").arg(masterVolume * 100 / 127), QColor(80, 200, 255));
    drawStatusCard(width() - 300, metronomeEnabled ? "⏱️" : "⏸️",
                   metronomeEnabled ? QString("%1 BPM").arg(bpm) : "节拍器",
                   metronomeEnabled ? QColor(100, 255, 150) : QColor(150, 150, 150));
    drawStatusCard(width() - 140, m_midiReady ? "✅" : "❌",
                   m_midiReady ? "MIDI已连接" : "未连接",
                   m_midiReady ? QColor(100, 255, 150) : QColor(255, 100, 100));

    // 变调夹
    int labelW = 70;
    int areaW = capoBarRect.width() - labelW;
    int oneW = areaW / 13;

    p.setPen(Qt::NoPen);
    p.setBrush(QColor(40, 40, 50, 180));
    p.drawRoundedRect(capoBarRect, 8, 8);

    p.setFont(QFont("Segoe UI", 12, QFont::Bold));
    p.setPen(QColor(255, 200, 80));
    p.drawText(QRect(capoBarRect.x(), capoBarRect.y(), labelW, capoBarRect.height()),
               Qt::AlignVCenter | Qt::AlignCenter, "变调夹");

    for (int fret = 0; fret <= 12; ++fret) {
        int btnX = capoBarRect.x() + labelW + fret * oneW;
        QRect btnRect(btnX + 2, capoBarRect.y() + 4, oneW - 4, capoBarRect.height() - 8);

        if (fret == capoFret) {
            QLinearGradient btnGrad(btnRect.x(), btnRect.y(), btnRect.x(), btnRect.bottom());
            btnGrad.setColorAt(0, QColor(255, 180, 60));
            btnGrad.setColorAt(1, QColor(255, 140, 40));
            p.setBrush(btnGrad);
            p.setPen(QPen(QColor(200, 120, 30), 2));
        } else {
            p.setBrush(QColor(60, 60, 70, 200));
            p.setPen(QPen(QColor(80, 80, 90), 1));
        }
        p.drawRoundedRect(btnRect, 6, 6);
        p.setFont(QFont("Segoe UI", 10, QFont::Bold));
        p.setPen(fret == capoFret ? Qt::white : QColor(180,180,180));
        QString txt = (fret == 0) ? "0" : QString::number(fret);
        p.drawText(btnRect, Qt::AlignCenter, txt);
    }

    p.setFont(QFont("Segoe UI", 9));
    p.setPen(QColor(150, 150, 150));
    p.drawText(capoBarRect.adjusted(0,0,-15,0), Qt::AlignRight | Qt::AlignVCenter, "点击选择 0~12 品");

    // 左侧面板
    const int leftPanelX = 40, leftPanelY = 130, leftPanelW = 280;

    // 音色预设卡片
    QRect presetCard(leftPanelX, leftPanelY, leftPanelW, 220);
    p.setPen(Qt::NoPen);
    p.setBrush(QColor(35, 35, 45, 180));
    p.drawRoundedRect(presetCard, 12, 12);
    p.setFont(QFont("Segoe UI", 16, QFont::Bold));
    p.setPen(QColor(255, 200, 80));
    p.drawText(presetCard.adjusted(20, 20, 0, 0), "音色预设");

    p.setFont(QFont("Segoe UI", 12));
    for (int i = 0; i < PRESET_COUNT; ++i) {
        int y = presetCard.y() + 60 + i * 28;
        if (i == currentPresetIndex) {
            p.setBrush(QColor(255, 200, 80, 30));
            p.drawRoundedRect(presetCard.x()+15, y-3, presetCard.width()-30, 22, 6,6);
            p.setPen(QColor(255, 200, 80));
        } else p.setPen(QColor(180,180,180));
        p.drawText(QRect(presetCard.x()+25, y, presetCard.width()-50, 20), Qt::AlignVCenter, guitarPresets[i].name);
    }

    // 泛音设置
    QRect harmonicCard(leftPanelX, leftPanelY+240, leftPanelW, 110);
    p.setBrush(QColor(35,35,45,180));
    p.drawRoundedRect(harmonicCard,12,12);
    p.setPen(QColor(255,200,80));
    p.drawText(harmonicCard.adjusted(20,20,0,0), "泛音设置");
    QString harmonicNames[] = {"八度泛音(12品)", "五度泛音(7品)", "四度泛音(5品)", "大三度泛音(4品)"};
    QString harmonicModeNames[] = {"自然原声", "电吉他"};
    p.setFont(QFont("Segoe UI",12));
    p.setPen(QColor(200,200,200));
    p.drawText(harmonicCard.adjusted(20,60,0,0), "类型: " + harmonicNames[(harmonicType-12)/4]);
    p.drawText(harmonicCard.adjusted(20,85,0,0), "模式: " + harmonicModeNames[harmonicMode]);

    // 当前把位
    QRect posCard(leftPanelX, leftPanelY+370, leftPanelW, 110);
    p.setBrush(QColor(35,35,45,180));
    p.drawRoundedRect(posCard,12,12);
    p.setPen(QColor(255,200,80));
    p.drawText(posCard.adjusted(20,20,0,0), "当前把位");
    QString posNames[] = {
        "基准把位 (Insert)", "F12 (1~4品)", "F11 (2~5品)", "F10 (3~6品)", "F9 (4~7品)",
        "F8 (5~8品)", "F7 (6~9品)", "F6 (7~10品)", "F5 (8~11品)", "F4 (9~12品)"
    };
    p.setFont(QFont("Segoe UI",14));
    p.setPen(QColor(100,255,150));
    p.drawText(posCard.adjusted(20,60,0,0), posNames[currentPosIndex]);
    p.setFont(QFont("Segoe UI",12));
    p.setPen(QColor(180,180,180));
    QString slideStatus = "滑音: 关闭";
    if (slideMode) {
        if (slideType == SLIDE_PREBEND) slideStatus = "滑音: 预滑音";
        else if (slideType == SLIDE_REVERSE) slideStatus = "滑音: 反向滑音";
        else slideStatus = "滑音: 普通";
    }
    p.drawText(posCard.adjusted(20,85,0,0), slideStatus);

    // 滑音设置面板
    QRect slideCard(leftPanelX, leftPanelY+490, leftPanelW, 120);
    p.setBrush(QColor(35,35,45,180));
    p.drawRoundedRect(slideCard,12,12);
    p.setPen(QColor(255,200,80));
    p.setFont(QFont("Segoe UI",16,QFont::Bold));
    p.drawText(slideCard.adjusted(20,15,0,0), "滑音设置");

    p.setFont(QFont("Segoe UI",12));
    p.setPen(QColor(200,200,200));
    QString speedText;
    if (slideSpeedMultiplier == 0.7) speedText = "快速";
    else if (slideSpeedMultiplier == 1.5) speedText = "慢速";
    else speedText = "正常";
    p.drawText(slideCard.adjusted(20,50,0,0), "滑音速度: " + speedText);
    p.drawText(slideCard.adjusted(20,75,0,0), "持续滑音: " + QString(holdSlideActive?"开启":"关闭"));
    p.drawText(slideCard.adjusted(20,100,0,0), "音量衰减: " + QString(slideVolumeEnabled?"开启":"关闭"));   // 显示正确状态

    // 调弦面板
    p.setBrush(QColor(35,35,45,180));
    p.drawRoundedRect(tuningPanelRect,12,12);
    p.setPen(QColor(255,200,80));
    p.drawText(tuningPanelRect.adjusted(20,15,0,0), "调音面板");
    p.setFont(QFont("Segoe UI",12));
    p.setPen(QColor(200,200,200));
    p.drawText(tuningPanelRect.adjusted(20,45,0,0), getTuningName());
    p.setFont(QFont("Segoe UI",10));
    p.setPen(QColor(150,150,150));
    p.drawText(tuningPanelRect.adjusted(20,65,-20,0), Qt::AlignLeft,
               "说明：点击±调整单弦音高，一键恢复标准EADGBE");

    QString stringNames[] = {"⑥弦(E)","⑤弦(A)","④弦(D)","③弦(G)","②弦(B)","①弦(E)"};
    for(int s=0;s<6;s++){
        int y = tuningMinusButtons[s].y();
        p.setPen(QColor(180,180,180));
        p.setFont(QFont("Segoe UI",11));
        p.drawText(QPointF(tuningPanelRect.x()+20, y+17), stringNames[s]);

        p.setBrush(tuning[s]<0 ? QColor(255,100,100,150) : QColor(60,60,70,200));
        p.drawRoundedRect(tuningMinusButtons[s],4,4);
        p.setPen(Qt::white);
        p.drawText(tuningMinusButtons[s],Qt::AlignCenter,"-");

        QRect valR(tuningPanelRect.x()+135, y, 50, tuningMinusButtons[s].height());
        p.setBrush(QColor(45,45,55,200));
        p.drawRoundedRect(valR,4,4);
        p.setPen(tuning[s]==0?QColor(100,255,150):QColor(255,200,80));
        p.drawText(valR,Qt::AlignCenter,QString::number(tuning[s]));

        p.setBrush(tuning[s]>0 ? QColor(100,255,150,150) : QColor(60,60,70,200));
        p.drawRoundedRect(tuningPlusButtons[s],4,4);
        p.setPen(Qt::white);
        p.drawText(tuningPlusButtons[s],Qt::AlignCenter,"+");
    }

    p.setBrush(QColor(255,100,100,150));
    p.drawRoundedRect(tuningResetButton,6,6);
    p.setPen(Qt::white);
    p.drawText(tuningResetButton,Qt::AlignCenter,"一键恢复标准调弦");

    // 吉他指板
    int boardX = leftPanelX + leftPanelW + 30;
    int boardY = 130, boardW=620, boardH=480;
    QRect boardRect(boardX, boardY, boardW, boardH);
    QLinearGradient boardGrad(boardX,boardY,boardX,boardY+boardH);
    boardGrad.setColorAt(0,QColor(50,40,30));
    boardGrad.setColorAt(1,QColor(30,25,20));
    p.setBrush(boardGrad);
    p.drawRoundedRect(boardRect,10,10);

    const int fretCnt=12;
    double fretW = boardW/(fretCnt+1);
    p.setPen(QPen(QColor(180,160,120),2));
    for(int i=1;i<=fretCnt;i++) p.drawLine(boardX+i*fretW,boardY,boardX+i*fretW,boardY+boardH);

    int strThick[]={4,3,3,2,2,1};
    int strStep = boardH/(STRING_COUNT+1);
    for(int s=0;s<STRING_COUNT;s++){
        int y=boardY+strStep*(s+1);
        p.setPen(QPen(QColor(220,220,200),strThick[s]));
        p.drawLine(boardX+fretW,y,boardX+boardW-fretW,y);
        if(stringSounding[s]){
            p.setPen(QPen(QColor(255,200,80),strThick[s]+1));
            p.drawLine(boardX+fretW,y,boardX+boardW-fretW,y);
        }
    }

    p.setPen(Qt::NoPen);
    QVector<int> dotMarks = {3,5,7,9};
    for (int f : dotMarks) {
        int x = boardX + f * fretW + fretW/2;
        int y = boardY + boardH/2;
        p.drawEllipse(x-6, y-6, 12, 12);
    }
    int x12 = boardX + 12 * fretW + fretW/2;
    p.drawEllipse(x12-6, boardY + boardH/2 - 15, 12, 12);
    p.drawEllipse(x12-6, boardY + boardH/2 + 15, 12, 12);

    for(int s=0;s<STRING_COUNT;s++){
        int y=boardY+strStep*(s+1);
        for(int f=1;f<=5;f++){
            if(fretDown[s][f]){
                int x=boardX+(f+capoFret)*fretW + fretW/2;
                p.setBrush(QColor(255,80,80));
                p.drawEllipse(x-10,y-10,20,20);
                p.setBrush(Qt::white);
                p.drawEllipse(x-6,y-6,12,12);
            }
        }
    }

    if (slideMode && anchorString >= 0) {
        int s = anchorString;
        int stringY = boardY + strStep * (s + 1);
        int fretX = boardX + (anchorFret + capoFret) * fretW + fretW/2;
        p.setBrush(QColor(80, 200, 255));
        p.drawEllipse(fretX - 12, stringY - 12, 24, 24);
    }

    if (activeBendString >= 0 && (bendActive || vibratoMode || slideSustainActive)) {
        int s = activeBendString;
        int stringY = boardY + strStep * (s + 1);
        int f = currentFret[s];
        if (f >= 0) {
            int fretX = boardX + (f + capoFret) * fretW + fretW/2;
            QColor color;
            if (vibratoMode) color = QColor(255, 255, 80);
            else if (slideSustainActive) color = QColor(150, 80, 255);
            else color = QColor(255, 140, 40);

            p.setBrush(color);
            p.drawEllipse(fretX - 14, stringY - 14, 28, 28);
        }
    }

    if (currentChordIndex >= 0) {
        p.setFont(QFont("Segoe UI", 28, QFont::Bold));
        p.setPen(QColor(255, 200, 80));
        p.drawText(boardRect.adjusted(0, -60, 0, 0), Qt::AlignHCenter, chordLibrary[currentChordIndex].name);
    }

    // 右侧键位说明
    int rightX = boardRect.right() + 30;
    int rightW=240;

    QRect keyCard(rightX, boardY, rightW, 350);
    p.setBrush(QColor(35,35,45,180));
    p.drawRoundedRect(keyCard,12,12);
    p.setPen(QColor(255,200,80));
    p.setFont(QFont("Segoe UI",16,QFont::Bold));
    p.drawText(keyCard.adjusted(20,20,0,0), "🎹 键位操作说明");
    p.setFont(QFont("Segoe UI",12));
    p.setPen(QColor(220,220,220));
    p.drawText(keyCard.adjusted(20,60,0,0), "空格  = 普通滑音");
    p.drawText(keyCard.adjusted(20,90,0,0), "Ctrl+空格 = 预滑音");
    p.drawText(keyCard.adjusted(20,120,0,0), "Alt+空格  = 反向滑音");
    p.drawText(keyCard.adjusted(20,150,0,0), "Tab   = 切换滑音速度");
    p.drawText(keyCard.adjusted(20,180,0,0), "CapsLock = 持续滑音");
    p.drawText(keyCard.adjusted(20,210,0,0), "V     = 滑音音量衰减开关");
    p.drawText(keyCard.adjusted(20,240,0,0), "Esc   = 立即停止滑音");
    p.drawText(keyCard.adjusted(20,270,0,0), "↑↓   = 推弦 / 释放");
    p.drawText(keyCard.adjusted(20,300,0,0), "Enter = 泛音演奏");
    p.drawText(keyCard.adjusted(20,330,0,0), "PageUp/Down = 切换音色");

    QRect stateCard(rightX, boardY+370, rightW, 180);
    p.setBrush(QColor(35,35,45,180));
    p.drawRoundedRect(stateCard,12,12);
    p.setPen(QColor(255,200,80));
    p.drawText(stateCard.adjusted(20,20,0,0), "🎸 演奏状态");
    p.setFont(QFont("Segoe UI",12));
    p.setPen(QColor(200,200,200));
    p.drawText(stateCard.adjusted(20,60,0,0), "滑音模式：" + QString(slideMode?"开启":"关闭"));
    p.drawText(stateCard.adjusted(20,90,0,0), "推弦状态：" + QString(bendActive||vibratoMode||slideSustainActive?"激活":"空闲"));
    p.drawText(stateCard.adjusted(20,120,0,0), "当前变调夹：" + QString::number(capoFret) + " 品");
    p.drawText(stateCard.adjusted(20,150,0,0), "当前音色：" + QString::number(currentPresetIndex+1));

    // 底部版权
    p.setFont(QFont("Segoe UI",10));
    p.setPen(QColor(120,120,120));
    p.drawText(rect().adjusted(20,0,-20,-20), Qt::AlignBottom,
               "快捷键：空格滑音 | Ctrl+空格预滑音 | Alt+空格反向滑音 | Tab速度 | CapsLock持续 | V音量衰减");
    p.drawText(rect().adjusted(-20,0,-20,-40), Qt::AlignBottom|Qt::AlignRight, "© 2026 KeyGuitar Pro");
}

// ==================== Sweet Child O' Mine 前奏（保持不变） ====================
void KeyGuitar::playSweetChildIntro() {
    muteAllStrings();

    int originalTuning[6];
    for (int i = 0; i < 6; i++) originalTuning[i] = tuning[i];
    int originalPreset = currentPresetIndex;
    int originalCapo = capoFret;
    int originalVolume = masterVolume;

    for (int i = 0; i < 6; i++) tuning[i] = -1;
    currentPresetIndex = 4;
    capoFret = 0;
    masterVolume = 78;
    applyCurrentPreset();
    for (int ch = 0; ch < 6; ++ch) {
        midiOutShortMsg(m_midiOut, (0xB0 | ch) | (72 << 8) | (58 << 16));
    }
    update();

    const int tempo = 125;
    const int noteInterval = 60000 / tempo / 2;
    const GuitarPreset &preset = guitarPresets[currentPresetIndex];

    auto vel = [&](int string) {
        if (string == 5) return randVel(preset.velocity - 12);
        if (string == 4) return randVel(preset.velocity - 8);
        if (string == 3) return randVel(preset.velocity - 5);
        return randVel(preset.velocity);
    };

    for (int bar = 0; bar < 8; ++bar) {
        int base = bar * 8 * noteInterval;
        int note2 = (bar == 2 || bar == 3) ? 14 : 12;
        QTimer::singleShot(base + noteInterval*0, this, [this, vel, note2]() { setStringSound(2, getNote(2, note2), vel(2)); });
        QTimer::singleShot(base + noteInterval*1, this, [this, vel]() { setStringSound(4, getNote(4, 15), vel(4)); });
        QTimer::singleShot(base + noteInterval*2, this, [this, vel]() { setStringSound(3, getNote(3, 14), vel(3)); });
        QTimer::singleShot(base + noteInterval*3, this, [this, vel]() { setStringSound(3, getNote(3, 12), vel(3)); });
        QTimer::singleShot(base + noteInterval*4, this, [this, vel]() { setStringSound(5, getNote(5, 15), vel(5)); });
        QTimer::singleShot(base + noteInterval*5, this, [this, vel]() { setStringSound(3, getNote(3, 14), vel(3)); });
        QTimer::singleShot(base + noteInterval*6, this, [this, vel]() { setStringSound(5, getNote(5, 14), vel(5)); });
        QTimer::singleShot(base + noteInterval*7, this, [this, vel]() { setStringSound(3, getNote(3, 14), vel(3)); });
    }

    QTimer::singleShot(64 * noteInterval + 1000, this, [this, originalTuning, originalPreset, originalCapo, originalVolume]() {
        for (int i = 0; i < 6; i++) tuning[i] = originalTuning[i];
        currentPresetIndex = originalPreset;
        capoFret = originalCapo;
        masterVolume = originalVolume;
        applyCurrentPreset();
        update();
    });
}
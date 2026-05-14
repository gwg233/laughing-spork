#ifndef KEYGUITAR_H
#define KEYGUITAR_H

#include <QWidget>
#include <QPainter>
#include <QTimer>
#include <QMessageBox>
#include <QRandomGenerator>
#include <QMap>
#include <QSet>
#include <windows.h>
#include <mmsystem.h>

#include <QListWidget>
#include <QButtonGroup>
#include <QSlider>
#include <QLabel>
#include <QGroupBox>
#include <QComboBox>
#include <QCheckBox>
#include <QSpinBox>
#include <QTextEdit>
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QFormLayout>
#include <QPushButton>
#include <QGridLayout>

#pragma comment(lib, "winmm.lib")

#define STRING_COUNT 6
#define POS_COUNT 10
#define DECAY_INTERVAL_MS 10

#define HARMONIC_OCTAVE 12
#define HARMONIC_FIFTH 19
#define HARMONIC_FOURTH 24
#define HARMONIC_MAJOR_THIRD 28

#define HARMONIC_MODE_NATURAL 0
#define HARMONIC_MODE_ELECTRIC 1

constexpr int NOISE_CHANNEL = 6;
constexpr int STRUM_DELAY_MS = 8;
constexpr int DEFAULT_SLIDE_SPEED = 30;
constexpr double SLIDE_VOLUME_DECAY = 0.95;
constexpr int PREBEND_HOLD_TIME = 500;
constexpr int PITCH_BEND_PER_SEMITONE = 8192 / 12;

enum SlideType {
    SLIDE_NORMAL,
    SLIDE_PREBEND,
    SLIDE_HOLD,
    SLIDE_REVERSE
};

struct GuitarPreset {
    QString name;
    int program;
    int velocity;
    int decayMultiplier;
    QString description;
};

struct PosConfig {
    int globalOffset;
    int colShift;
};

class LoadingPage : public QWidget {
    Q_OBJECT
public:
    explicit LoadingPage(QWidget *parent = nullptr);
    ~LoadingPage();
    void setProgress(int value);
signals:
    void loadingFinished();
protected:
    void paintEvent(QPaintEvent *event) override;
private:
    int progress;
    QTimer *progressTimer;
};

class FretboardWidget;
class KeyGuitar : public QWidget {
    Q_OBJECT
public:
    explicit KeyGuitar(QWidget *parent = nullptr);
    ~KeyGuitar();
    void initMIDI(LoadingPage *loadingPage = nullptr);

protected:
    void mousePressEvent(QMouseEvent *event) override;
    void keyPressEvent(QKeyEvent *event) override;
    void keyReleaseEvent(QKeyEvent *event) override;
    void paintEvent(QPaintEvent *event) override;
    void resizeEvent(QResizeEvent *event) override;

private slots:
    void onBendTimer();

private:
    // UI 控件
    FretboardWidget *fretboard;
    QListWidget *presetList;
    QComboBox *harmonicTypeCombo;
    QComboBox *harmonicModeCombo;
    QButtonGroup *posButtonGroup;
    QComboBox *slideSpeedCombo;
    QCheckBox *slideVolumeCheck;
    QCheckBox *holdSlideCheck;
    QVector<QSpinBox*> tuningSpinBoxes;
    QPushButton *tuningResetBtn;
    QTextEdit *helpTextEdit;
    QLabel *statusLabel;
    QSlider *capoSlider;
    QLabel *capoLabel;

    // 辅助函数
    void updateStatusText();
    void syncFretboardState();

    // 新增槽函数
    void setPresetByIndex(int index);
    void setHarmonicTypeByIndex(int index);
    void setHarmonicModeByIndex(int index);
    void setSlideSpeedByIndex(int index);
    void toggleSlideVolume();

    // MIDI相关
    bool m_midiReady;
    HMIDIOUT m_midiOut;

    // 弯音与颤音
    QTimer *bendTimer;
    int activeBendString;
    bool bendActive;
    int bendTimerStep;
    int targetBendValue;
    int currentBendValue;
    int bendDurationMs;
    bool vibratoMode;
    int slideStartBendValue;

    bool slideSustainActive;
    int slideSustainValue;

    // 把位与滑音
    int currentPosIndex;
    bool slideMode;
    int anchorString;
    int anchorFret;
    SlideType slideType;
    double slideSpeedMultiplier;
    bool slideVolumeEnabled;
    int preBendValue;
    bool holdSlideActive;
    bool slideInterruptEnabled;

    // 变调夹与调音
    int capoFret;
    int tuning[6];
    int baseTone[6];

    // 音量与衰减
    int masterVolume;
    QTimer *decayTimer;
    bool stringSounding[6];
    int soundingNote[6];
    int currentFret[6];
    int stringVolume[6];
    int stringDecayCounter[6];
    double stringDecayStep[6];

    // 节拍器
    QTimer *metronomeTimer;
    int bpm;
    bool metronomeEnabled;
    int beatCount;

    // 和弦
    struct Chord {
        QString name;
        int frets[6];
    };
    QVector<Chord> chordLibrary;
    int currentChordIndex;

    // 音色与泛音
    int lastPluckedString;
    int currentPresetIndex;
    int harmonicType;
    int harmonicMode;
    bool fretNoiseEnabled;

    // 键位映射
    bool fretDown[6][6];
    int staticFretKeys[6][4];
    int alt1stCol[5][4];
    PosConfig posTable[10];
    QSet<int> keyLock;

    // 工具函数
    int randVel(int base);
    void applyCurrentPreset();
    void closeMIDI();
    void noteOn(int channel, int note, int vel);
    void noteOff(int channel, int note);
    void sendPitchBend(int channel, int value);
    int getNote(int string, int actualFret) const;
    void setStringSound(int string, int note, int vel);
    void stopStringSound(int string);
    void muteAllStrings();

    // 演奏技巧
    void hammerOn(int string, int fret);
    void pullOff(int string, int fret);
    void pluckString(int string);
    void strumLow();
    void strumHigh();
    void strumAllDown();
    void strumAllUp();
    void playStringSlap();
    void playBodySlap();
    void playFretNoise(int string, int velocity);
    void playNaturalHarmonic(int string);
    void playArtificialHarmonic(int string);
    void triggerSmartHarmonic();
    void cycleHarmonicType();
    void cycleHarmonicMode();
    void nextPreset();
    void prevPreset();

    void startSlideTo(int target, int ms = 0, SlideType type = SLIDE_NORMAL);
    void stopSlide();
    void cycleSlideSpeed();
    void toggleHoldSlide();

    void startBendUp();
    void startBendDown();
    void startVibrato();
    void stopVibrato();
    void switchToPos(int index);
    void mapKeyToStringFret(int key, int &string, int &fret) const;
    bool isKeypadScanCode(quint32 scan) const;
    QString keyToName(int key) const;

    // 设置函数
    void setCapo(int fret);
    void increaseCapo();
    void decreaseCapo();
    void resetTuning();
    void tuneString(int string, int delta);
    QString getTuningName() const;
    void setMasterVolume(int volume);
    void toggleMetronome();
    void setBPM(int newBPM);
    void playChord(int chordIndex);

    // 演示
    void playSweetChildIntro();
    void resetPitchBend();
};

#endif // KEYGUITAR_H
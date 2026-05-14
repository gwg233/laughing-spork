#include "KeyGuitar.h"
#include "FretboardWidget.h"
#include <QMouseEvent>
#include <QKeyEvent>
#include <QThread>
#include <cmath>

// ==================== 启动加载页实现 ====================
// 无边框透明启动页，显示加载进度
LoadingPage::LoadingPage(QWidget *parent) : QWidget(parent), progress(0) {
    // 设置无边框窗口和透明背景
    setWindowFlags(Qt::FramelessWindowHint);
    setAttribute(Qt::WA_TranslucentBackground);
    resize(800, 500);

    // 进度条刷新定时器，每20ms重绘一次
    progressTimer = new QTimer(this);
    progressTimer->setInterval(20);
    connect(progressTimer, &QTimer::timeout, this, [this]() { update(); });
    progressTimer->start();
}

LoadingPage::~LoadingPage() {}

// 设置加载进度，100%时自动触发加载完成信号
void LoadingPage::setProgress(int value) {
    progress = qBound(0, value, 100);
    if (progress >= 100) {
        progressTimer->stop();
        // 延迟200ms关闭，让用户看到完整进度
        QTimer::singleShot(200, this, &LoadingPage::loadingFinished);
    }
}

// 绘制加载页界面
void LoadingPage::paintEvent(QPaintEvent *) {
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);

    // 深色渐变背景
    QLinearGradient bg(0,0,width(),height());
    bg.setColorAt(0, QColor(18,18,22));
    bg.setColorAt(1, QColor(32,32,40));
    p.fillRect(rect(), bg);

    // 主标题
    p.setFont(QFont("Segoe UI",42,QFont::Bold));
    p.setPen(QColor(255,200,80));
    p.drawText(rect().adjusted(0,80,0,0), Qt::AlignHCenter, "🎸 KeyGuitar Pro");

    // 副标题
    p.setFont(QFont("Segoe UI",16));
    p.setPen(QColor(180,180,180));
    p.drawText(rect().adjusted(0,150,0,0), Qt::AlignHCenter, "专业键盘吉他模拟器");

    // 进度条背景
    QRectF progressBarRect(150,320,500,8);
    p.setPen(Qt::NoPen);
    p.setBrush(QColor(60,60,70));
    p.drawRoundedRect(progressBarRect,4,4);

    // 进度条填充（金色渐变）
    QRectF fillRect(150,320,500*progress/100.0,8);
    QLinearGradient progressGrad(150,320,150+500*progress/100.0,320);
    progressGrad.setColorAt(0, QColor(255,180,60));
    progressGrad.setColorAt(1, QColor(255,220,120));
    p.setBrush(progressGrad);
    p.drawRoundedRect(fillRect,4,4);

    // 进度百分比文本
    p.setFont(QFont("Segoe UI",12));
    p.setPen(QColor(200,200,200));
    p.drawText(rect().adjusted(0,350,0,0), Qt::AlignHCenter, QString("正在加载... %1%").arg(progress));

    // 版权信息
    p.setFont(QFont("Segoe UI",10));
    p.setPen(QColor(100,100,100));
    p.drawText(rect().adjusted(0,0,20,20), Qt::AlignBottom|Qt::AlignRight, "© 2026 KeyGuitar Team");
}

// 吉他音色预设数组，包含8种常用音色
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
const int PRESET_COUNT = sizeof(guitarPresets)/sizeof(GuitarPreset);

// 生成随机力度，让演奏更自然（基础力度±3）
int KeyGuitar::randVel(int base) { return base + QRandomGenerator::global()->bounded(-3,4); }

// ==================== 主窗口构造函数 ====================
// 初始化所有状态、定时器、UI布局和信号槽
KeyGuitar::KeyGuitar(QWidget *parent)
    : QWidget(parent),
    // MIDI设备状态
    m_midiReady(false), m_midiOut(nullptr),
    // 弯音/滑音状态
    bendTimer(nullptr), activeBendString(-1), bendActive(false), bendTimerStep(0),
    targetBendValue(0), currentBendValue(0), bendDurationMs(0), vibratoMode(false),
    slideStartBendValue(0), slideSustainActive(false), slideSustainValue(0),
    // 把位与滑音模式
    currentPosIndex(0), slideMode(false), anchorString(-1), anchorFret(0),
    // 全局设置
    capoFret(0), masterVolume(100),
    // 定时器
    decayTimer(nullptr), metronomeTimer(nullptr),
    // 节拍器
    bpm(120), metronomeEnabled(false), beatCount(0),
    // 演奏状态
    currentChordIndex(-1), lastPluckedString(0),
    // 音色与泛音
    currentPresetIndex(0), harmonicType(HARMONIC_OCTAVE),
    harmonicMode(HARMONIC_MODE_NATURAL),
    // 音效设置
    fretNoiseEnabled(true),
    slideType(SLIDE_NORMAL), slideSpeedMultiplier(1.0), slideVolumeEnabled(true),
    preBendValue(0), holdSlideActive(false), slideInterruptEnabled(true)
{
    // 窗口基本设置
    setWindowTitle("KeyGuitar Pro");
    setMinimumSize(1200,800);
    resize(1400,900);

    // 初始化吉他基础数据
    // 标准调弦空弦MIDI音高：E2=40, A2=45, D3=50, G3=55, B3=59, E4=64
    baseTone[0]=40; baseTone[1]=45; baseTone[2]=50;
    baseTone[3]=55; baseTone[4]=59; baseTone[5]=64;
    // 调弦偏移量（半音为单位）
    for(int i=0;i<6;++i) tuning[i]=0;
    // 品丝按下状态：fretDown[弦号][品号]
    for(int i=0;i<6;++i) for(int j=0;j<6;++j) fretDown[i][j]=false;
    // 弦发声状态：是否发声、当前音符、当前品、音量、衰减参数
    for(int i=0;i<6;++i) {
        stringSounding[i]=false; soundingNote[i]=-1; currentFret[i]=-1;
        stringVolume[i]=127; stringDecayCounter[i]=0; stringDecayStep[i]=0.0;
    }

    // 把位配置表：10个把位，每个对应全局音高偏移和列偏移
    posTable[0]={0,0}; posTable[1]={1,0}; posTable[2]={2,0}; posTable[3]={3,0}; posTable[4]={4,0};
    posTable[5]={5,1}; posTable[6]={6,2}; posTable[7]={7,3}; posTable[8]={8,4}; posTable[9]={9,5};

    // 静态列键位映射：键盘右侧4列对应6根弦×4个品
    staticFretKeys[0][0]=Qt::Key_Backspace; staticFretKeys[0][1]=Qt::Key_BracketRight; staticFretKeys[0][2]=Qt::Key_Apostrophe; staticFretKeys[0][3]=Qt::Key_Slash;
    staticFretKeys[1][0]=Qt::Key_Equal;     staticFretKeys[1][1]=Qt::Key_BracketLeft;  staticFretKeys[1][2]=Qt::Key_Semicolon;   staticFretKeys[1][3]=Qt::Key_Period;
    staticFretKeys[2][0]=Qt::Key_Minus;     staticFretKeys[2][1]=Qt::Key_P;            staticFretKeys[2][2]=Qt::Key_L;           staticFretKeys[2][3]=Qt::Key_Comma;
    staticFretKeys[3][0]=Qt::Key_0;         staticFretKeys[3][1]=Qt::Key_O;            staticFretKeys[3][2]=Qt::Key_K;           staticFretKeys[3][3]=Qt::Key_M;
    staticFretKeys[4][0]=Qt::Key_9;         staticFretKeys[4][1]=Qt::Key_I;            staticFretKeys[4][2]=Qt::Key_J;           staticFretKeys[4][3]=Qt::Key_N;
    staticFretKeys[5][0]=Qt::Key_8;         staticFretKeys[5][1]=Qt::Key_U;            staticFretKeys[5][2]=Qt::Key_H;           staticFretKeys[5][3]=Qt::Key_B;

    // 替代列键位映射：键盘左侧4列，用于高把位扩展
    alt1stCol[0][0]=Qt::Key_7; alt1stCol[0][1]=Qt::Key_Y; alt1stCol[0][2]=Qt::Key_G; alt1stCol[0][3]=Qt::Key_V;
    alt1stCol[1][0]=Qt::Key_6; alt1stCol[1][1]=Qt::Key_T; alt1stCol[1][2]=Qt::Key_F; alt1stCol[1][3]=Qt::Key_C;
    alt1stCol[2][0]=Qt::Key_5; alt1stCol[2][1]=Qt::Key_R; alt1stCol[2][2]=Qt::Key_D; alt1stCol[2][3]=Qt::Key_X;
    alt1stCol[3][0]=Qt::Key_4; alt1stCol[3][1]=Qt::Key_E; alt1stCol[3][2]=Qt::Key_S; alt1stCol[3][3]=Qt::Key_Z;
    alt1stCol[4][0]=Qt::Key_3; alt1stCol[4][1]=Qt::Key_W; alt1stCol[4][2]=Qt::Key_A; alt1stCol[4][3]=Qt::Key_Shift;

    // 常用开放和弦库
    chordLibrary = {
        {"C", {-1,3,2,0,1,0}}, {"G", {3,2,0,0,0,3}}, {"Am", {0,0,2,2,1,0}}, {"F", {1,3,3,2,1,1}},
        {"Dm", {-1,-1,0,2,3,1}}, {"Em", {0,2,2,0,0,0}}, {"A", {-1,0,2,2,2,0}}, {"D", {-1,-1,0,2,3,2}}
    };

    // 弯音/滑音/颤音高精度定时器（20ms间隔）
    bendTimer = new QTimer(this);
    bendTimer->setInterval(20);
    bendTimer->setTimerType(Qt::PreciseTimer);
    connect(bendTimer, &QTimer::timeout, this, &KeyGuitar::onBendTimer);

    // 弦自然衰减定时器，模拟吉他弦音量逐渐降低
    decayTimer = new QTimer(this);
    decayTimer->setInterval(DECAY_INTERVAL_MS);
    connect(decayTimer, &QTimer::timeout, this, [this](){
        bool any=false;
        // 记录上次发送的音量，避免频繁发送MIDI消息
        static int lastSent[6]={127,127,127,127,127,127};
        for(int s=0;s<6;++s){
            if(stringSounding[s] && stringDecayCounter[s]>0){
                // 计算当前音量
                stringVolume[s]=qMax(0,stringVolume[s]-(int)stringDecayStep[s]);
                stringDecayCounter[s]--;
                // 音量变化≥5时才发送MIDI消息，减少通信量
                if(qAbs(stringVolume[s]-lastSent[s])>=5){
                    if(m_midiReady && m_midiOut)
                        midiOutShortMsg(m_midiOut, (0xB0|s) | (7<<8) | (stringVolume[s]<<16));
                    lastSent[s]=stringVolume[s];
                }
                // 音量为0或衰减结束时停止发声
                if(stringVolume[s]<=0 || stringDecayCounter[s]<=0){
                    stopStringSound(s);
                    lastSent[s]=127;
                } else any=true;
            }
        }
        // 没有弦发声时停止定时器，节省资源
        if(!any) decayTimer->stop();
    });

    // 节拍器定时器
    metronomeTimer = new QTimer(this);
    connect(metronomeTimer, &QTimer::timeout, this, [this](){
        beatCount++;
        // 第1拍用强音，其他拍用弱音（MIDI打击乐通道9）
        noteOn(9, (beatCount%4==1)?34:33, 100);
    });

    // ========== UI 布局 【豆包AI优化】==========
    QWidget *central = new QWidget(this);
    QHBoxLayout *mainLayout = new QHBoxLayout(central);
    setLayout(new QVBoxLayout(this));
    layout()->addWidget(central);
    layout()->setContentsMargins(0,0,0,0);

    // 左侧控制面板
    QWidget *leftPanel = new QWidget;
    QVBoxLayout *leftLayout = new QVBoxLayout(leftPanel);
    leftLayout->setSpacing(10);

    // 音色预设列表
    QGroupBox *presetGroup = new QGroupBox("音色预设");
    presetList = new QListWidget;
    for(int i=0;i<PRESET_COUNT;++i) presetList->addItem(guitarPresets[i].name);
    presetList->setCurrentRow(currentPresetIndex);
    presetGroup->setLayout(new QVBoxLayout);
    presetGroup->layout()->addWidget(presetList);
    leftLayout->addWidget(presetGroup);

    // 泛音设置面板
    QGroupBox *harmonicGroup = new QGroupBox("泛音设置");
    harmonicTypeCombo = new QComboBox;
    harmonicTypeCombo->addItems({"八度泛音(12品)","五度泛音(7品)","四度泛音(5品)","大三度泛音(4品)"});
    harmonicModeCombo = new QComboBox;
    harmonicModeCombo->addItems({"自然原声","电吉他"});
    QFormLayout *harmonicLayout = new QFormLayout(harmonicGroup);
    harmonicLayout->addRow("类型:", harmonicTypeCombo);
    harmonicLayout->addRow("模式:", harmonicModeCombo);
    leftLayout->addWidget(harmonicGroup);

    // 把位切换按钮组
    QGroupBox *positionGroup = new QGroupBox("当前把位");
    posButtonGroup = new QButtonGroup(this);
    QGridLayout *posLayout = new QGridLayout(positionGroup);
    QStringList posNames = {"基准(Ins)","F12","F11","F10","F9","F8","F7","F6","F5","F4"};
    for(int i=0;i<10;++i){
        QPushButton *btn = new QPushButton(posNames[i]);
        btn->setCheckable(true);
        posButtonGroup->addButton(btn,i);
        posLayout->addWidget(btn, i/2, i%2);
    }
    leftLayout->addWidget(positionGroup);

    // 滑音设置面板
    QGroupBox *slideGroup = new QGroupBox("滑音设置");
    slideSpeedCombo = new QComboBox;
    slideSpeedCombo->addItems({"正常","快速","慢速"});
    slideVolumeCheck = new QCheckBox("音量衰减");
    slideVolumeCheck->setChecked(slideVolumeEnabled);
    holdSlideCheck = new QCheckBox("持续滑音");
    holdSlideCheck->setChecked(holdSlideActive);
    QFormLayout *slideLayout = new QFormLayout(slideGroup);
    slideLayout->addRow("速度:", slideSpeedCombo);
    slideLayout->addRow(slideVolumeCheck);
    slideLayout->addRow(holdSlideCheck);
    leftLayout->addWidget(slideGroup);

    // 调音面板
    QGroupBox *tuningGroup = new QGroupBox("调音面板");
    QGridLayout *tuningLayout = new QGridLayout(tuningGroup);
    QStringList stringNames = {"⑥弦(E)", "⑤弦(A)", "④弦(D)", "③弦(G)", "②弦(B)", "①弦(E)"};
    for(int s=0; s<6; ++s){
        QLabel *label = new QLabel(stringNames[s]);
        QSpinBox *spin = new QSpinBox;
        spin->setRange(-12, 12);
        spin->setValue(tuning[s]);
        QPushButton *minus = new QPushButton("-");
        QPushButton *plus = new QPushButton("+");
        minus->setFixedSize(25,25);
        plus->setFixedSize(25,25);
        tuningLayout->addWidget(label, s, 0);
        tuningLayout->addWidget(minus, s, 1);
        tuningLayout->addWidget(spin, s, 2);
        tuningLayout->addWidget(plus, s, 3);
        tuningSpinBoxes.append(spin);
        // 连接调音按钮信号
        connect(minus, &QPushButton::clicked, [this, s](){ tuneString(s, -1); });
        connect(plus,  &QPushButton::clicked, [this, s](){ tuneString(s,  1); });
        connect(spin, QOverload<int>::of(&QSpinBox::valueChanged), [this, s](int val){
            int delta = val - tuning[s];
            if(delta != 0) tuneString(s, delta);
        });
    }
    // 一键恢复标准调弦按钮
    tuningResetBtn = new QPushButton("一键恢复标准调弦");
    tuningLayout->addWidget(tuningResetBtn, 6, 0, 1, 4);
    leftLayout->addWidget(tuningGroup);

    // 吉他指板显示控件
    fretboard = new FretboardWidget;
    fretboard->setMinimumWidth(500);
    syncFretboardState();

    // 右侧帮助与状态面板
    QWidget *rightPanel = new QWidget;
    QVBoxLayout *rightLayout = new QVBoxLayout(rightPanel);
    helpTextEdit = new QTextEdit;
    helpTextEdit->setReadOnly(true);
    helpTextEdit->setPlainText(
        "🎹 键位操作说明\n\n"
        "空格        = 普通滑音\n"
        "Ctrl+空格   = 预滑音\n"
        "Alt+空格    = 反向滑音\n"
        "Tab         = 切换滑音速度\n"
        "CapsLock    = 持续滑音\n"
        "V           = 音量衰减开关\n"
        "Esc         = 停止滑音\n"
        "↑/↓         = 推弦/释放\n"
        "Enter       = 泛音演奏\n"
        "PageUp/Down = 切换音色\n"
        "小键盘1~3,7~9 = 拨弦\n"
        "小键盘 +/- 等 = 扫弦"
        );
    statusLabel = new QLabel;
    statusLabel->setWordWrap(true);
    statusLabel->setStyleSheet("QLabel { background-color: #2a2a2a; border-radius:5px; padding:8px; }");
    rightLayout->addWidget(helpTextEdit);
    rightLayout->addWidget(statusLabel);
    rightLayout->addStretch();

    // 变调夹滑块
    QWidget *capoWidget = new QWidget;
    QHBoxLayout *capoLayout = new QHBoxLayout(capoWidget);
    capoLayout->addWidget(new QLabel("变调夹:"));
    capoSlider = new QSlider(Qt::Horizontal);
    capoSlider->setRange(0,12);
    capoSlider->setValue(capoFret);
    capoLabel = new QLabel(QString::number(capoFret)+"品");
    capoLayout->addWidget(capoSlider);
    capoLayout->addWidget(capoLabel);
    capoLayout->addStretch();

    // 主布局组装
    mainLayout->addWidget(leftPanel,1);
    mainLayout->addWidget(fretboard,3);
    mainLayout->addWidget(rightPanel,1);
    QVBoxLayout *global = qobject_cast<QVBoxLayout*>(layout());
    global->addWidget(capoWidget);
    global->addWidget(central);

    // ========== 信号槽连接【豆包AI】 ==========
    connect(presetList, &QListWidget::currentRowChanged, this, &KeyGuitar::setPresetByIndex);
    connect(harmonicTypeCombo, QOverload<int>::of(&QComboBox::currentIndexChanged), this, &KeyGuitar::setHarmonicTypeByIndex);
    connect(harmonicModeCombo, QOverload<int>::of(&QComboBox::currentIndexChanged), this, &KeyGuitar::setHarmonicModeByIndex);
    connect(posButtonGroup, SIGNAL(buttonClicked(int)), this, SLOT(switchToPos(int)));
    connect(slideSpeedCombo, QOverload<int>::of(&QComboBox::currentIndexChanged), this, &KeyGuitar::setSlideSpeedByIndex);
    connect(slideVolumeCheck, &QCheckBox::toggled, [this](bool chk){ slideVolumeEnabled=chk; updateStatusText(); });
    connect(holdSlideCheck, &QCheckBox::toggled, [this](bool chk){ holdSlideActive=chk; updateStatusText(); });
    connect(tuningResetBtn, &QPushButton::clicked, this, &KeyGuitar::resetTuning);
    connect(capoSlider, &QSlider::valueChanged, this, &KeyGuitar::setCapo);

    updateStatusText();
    // 设置主窗口获得焦点，确保键盘事件能被捕获
    setFocusPolicy(Qt::StrongFocus);
    setFocus();

    // 禁止所有子控件获得焦点，避免键盘事件被拦截
    presetList->setFocusPolicy(Qt::NoFocus);
    helpTextEdit->setFocusPolicy(Qt::NoFocus);
    harmonicTypeCombo->setFocusPolicy(Qt::NoFocus);
    harmonicModeCombo->setFocusPolicy(Qt::NoFocus);
    slideSpeedCombo->setFocusPolicy(Qt::NoFocus);
    slideVolumeCheck->setFocusPolicy(Qt::NoFocus);
    holdSlideCheck->setFocusPolicy(Qt::NoFocus);
    tuningResetBtn->setFocusPolicy(Qt::NoFocus);
    capoSlider->setFocusPolicy(Qt::NoFocus);

    for (auto spin : tuningSpinBoxes) spin->setFocusPolicy(Qt::NoFocus);
    QList<QAbstractButton*> btns = posButtonGroup->buttons();
    for (auto btn : btns) btn->setFocusPolicy(Qt::NoFocus);
}

KeyGuitar::~KeyGuitar() {
    muteAllStrings();
    closeMIDI();
}

// ==================== MIDI 初始化 ====================
// 异步初始化MIDI设备，优先选择VirtualMIDISynth【豆包AI辅助】
void KeyGuitar::initMIDI(LoadingPage *loadingPage) {
    m_midiReady = false;
    if(loadingPage) loadingPage->setProgress(10);
    QTimer::singleShot(0, this, [this,loadingPage](){
        UINT deviceCount = midiOutGetNumDevs();
        if(deviceCount==0){
            QMessageBox::warning(this,"MIDI 错误","未检测到任何 MIDI 输出设备。\n请安装 VirtualMIDISynth 并加载音色库。");
            if(loadingPage) loadingPage->setProgress(100);
            return;
        }
        if(loadingPage) loadingPage->setProgress(30);
        QTimer::singleShot(80, this, [this,loadingPage,deviceCount](){
            bool opened=false;
            // 优先打开VirtualMIDISynth或Timbres of Heaven设备
            for(UINT i=0;i<deviceCount;++i){
                MIDIOUTCAPS caps;
                if(midiOutGetDevCaps(i,&caps,sizeof(caps))!=MMSYSERR_NOERROR) continue;
                QString name = QString::fromWCharArray(caps.szPname);
                if(name.contains("VirtualMIDISynth",Qt::CaseInsensitive) ||
                    name.contains("Timbres of Heaven",Qt::CaseInsensitive)){
                    if(midiOutOpen(&m_midiOut,i,0,0,CALLBACK_NULL)==MMSYSERR_NOERROR){
                        m_midiReady=true; opened=true; break;
                    }
                }
            }
            // 如果没有找到优先设备，打开第一个可用设备
            if(!opened){
                if(midiOutOpen(&m_midiOut,0,0,0,CALLBACK_NULL)==MMSYSERR_NOERROR){
                    m_midiReady=true;
                } else {
                    QMessageBox::critical(this,"MIDI 错误","无法打开任何 MIDI 设备。");
                    if(loadingPage) loadingPage->setProgress(100);
                    return;
                }
            }
            if(loadingPage) loadingPage->setProgress(60);
            QTimer::singleShot(50, this, [this,loadingPage](){
                // 应用当前音色预设
                applyCurrentPreset();
                if(m_midiReady && m_midiOut){
                    // 设置噪音通道和打击乐通道
                    midiOutShortMsg(m_midiOut, (0xC0|NOISE_CHANNEL)|(120<<8));
                    midiOutShortMsg(m_midiOut, (0xB0|NOISE_CHANNEL)|(7<<8)|(masterVolume<<16));
                    midiOutShortMsg(m_midiOut, (0xC0|9)|(0<<8));
                    midiOutShortMsg(m_midiOut, (0xB0|9)|(7<<8)|(masterVolume<<16));
                }
                // 初始化所有弦的MIDI通道，设置弯音范围为2个半音
                for(int ch=0;ch<6;++ch){
                    if(m_midiReady && m_midiOut){
                        midiOutShortMsg(m_midiOut, (0xB0|ch)|(101<<8)|(0<<16));
                        midiOutShortMsg(m_midiOut, (0xB0|ch)|(100<<8)|(0<<16));
                        midiOutShortMsg(m_midiOut, (0xB0|ch)|(38<<8)|(0<<16));
                        midiOutShortMsg(m_midiOut, (0xB0|ch)|(6<<8)|(12<<16));
                        midiOutShortMsg(m_midiOut, (0xB0|ch)|(101<<8)|(127<<16));
                        midiOutShortMsg(m_midiOut, (0xB0|ch)|(100<<8)|(127<<16));
                    }
                }
                if(loadingPage) loadingPage->setProgress(100);
            });
        });
    });
}

// 应用当前选中的音色预设到所有弦通道
void KeyGuitar::applyCurrentPreset() {
    if(!m_midiReady || !m_midiOut) return;
    const GuitarPreset &p = guitarPresets[currentPresetIndex];
    for(int ch=0;ch<6;++ch){
        midiOutShortMsg(m_midiOut, (0xC0|ch)|(p.program<<8));
        midiOutShortMsg(m_midiOut, (0xB0|ch)|(7<<8)|(masterVolume<<16));
        // 设置音色的释放和攻击参数
        midiOutShortMsg(m_midiOut, (0xB0|ch)|(71<<8)|(50<<16));
        midiOutShortMsg(m_midiOut, (0xB0|ch)|(72<<8)|(60<<16));
    }
    // 更新噪音通道音量
    if(m_midiReady && m_midiOut)
        midiOutShortMsg(m_midiOut, (0xB0|NOISE_CHANNEL)|(7<<8)|(masterVolume<<16));
}

// 关闭MIDI设备，停止所有发声
void KeyGuitar::closeMIDI() {
    activeBendString=-1;
    bendActive=false;
    vibratoMode=false;
    slideSustainActive=false;
    if(m_midiReady && m_midiOut){
        // 发送所有音符关闭消息
        for(int ch=0;ch<16;++ch)
            midiOutShortMsg(m_midiOut, 0xB0|ch|(0x7B<<8));
        midiOutClose(m_midiOut);
        m_midiOut=nullptr;
        m_midiReady=false;
    }
}

// 发送MIDI音符开启消息
void KeyGuitar::noteOn(int channel, int note, int vel) {
    qDebug() << "noteOn" << channel << note << vel;
    if(!m_midiReady||!m_midiOut||channel<0||channel>15||note<0||note>127) return;
    midiOutShortMsg(m_midiOut, (0x90|channel)|(note<<8)|(vel<<16));
}

// 发送MIDI音符关闭消息
void KeyGuitar::noteOff(int channel, int note) {
    if(!m_midiReady||!m_midiOut||channel<0||channel>15||note<0||note>127) return;
    midiOutShortMsg(m_midiOut, (0x80|channel)|(note<<8)|(0<<16));
}

// 发送MIDI弯音消息
void KeyGuitar::sendPitchBend(int channel, int value) {
    if(channel<0||channel>=STRING_COUNT) return;
    if(!m_midiReady||!m_midiOut) return;
    value = qBound(-8192,value,8191);
    int v = value+8192;
    // 弯音消息格式：LSB在前，MSB在后
    int lsb = v&0x7F, msb = (v>>7)&0x7F;
    midiOutShortMsg(m_midiOut, (0xE0|channel)|(lsb<<8)|(msb<<16));
}

// 计算指定弦和品的MIDI音高
int KeyGuitar::getNote(int string, int actualFret) const {
    return baseTone[string] + tuning[string] + capoFret + actualFret + posTable[currentPosIndex].globalOffset;
}

// 重置弯音到初始状态
void KeyGuitar::resetPitchBend() {
    if(activeBendString>=0 && activeBendString<STRING_COUNT)
        sendPitchBend(activeBendString,0);
    currentBendValue=0;
    slideSustainActive=false;
    slideSustainValue=0;
    holdSlideActive=false;
    if(!bendActive && !vibratoMode) bendTimer->stop();
}

// 开始播放指定弦的指定音符
void KeyGuitar::setStringSound(int string, int note, int vel) {
    resetPitchBend();
    // 先停止当前弦的发声
    if(stringSounding[string]){
        noteOff(string,soundingNote[string]);
        if(m_midiReady && m_midiOut)
            midiOutShortMsg(m_midiOut, 0xB0|string|(0x7B<<8));
    }
    // 重置音量和衰减参数
    stringVolume[string]=127;
    if(m_midiReady && m_midiOut)
        midiOutShortMsg(m_midiOut, (0xB0|string)|(7<<8)|(masterVolume<<16));
    // 根据弦号和音色预设计算衰减时间
    const GuitarPreset &p = guitarPresets[currentPresetIndex];
    int baseDecay[] = {2800,2500,2200,1800,1400,1100};
    int decayTime = baseDecay[string] * p.decayMultiplier / 100;
    int steps = decayTime / DECAY_INTERVAL_MS;
    stringDecayStep[string] = 127.0 / steps;
    stringDecayCounter[string] = steps;
    // 启动衰减定时器
    if(!decayTimer->isActive()) decayTimer->start();
    // 更新弦状态
    stringSounding[string]=true;
    soundingNote[string]=note;
    currentFret[string] = note - baseTone[string] - tuning[string] - capoFret - posTable[currentPosIndex].globalOffset;
    if(currentFret[string]<0) currentFret[string]=0;
    // 发送音符开启消息
    noteOn(string,note,vel);
    lastPluckedString=string;
    sendPitchBend(string,0);
    currentBendValue=0;
    activeBendString=string;
    // 更新UI
    syncFretboardState();
    updateStatusText();
}

// 停止指定弦的发声
void KeyGuitar::stopStringSound(int string) {
    if(string<0||string>=STRING_COUNT) return;
    if(stringSounding[string]){
        noteOff(string,soundingNote[string]);
        stringSounding[string]=false;
        soundingNote[string]=-1;
        currentFret[string]=-1;
        sendPitchBend(string,0);
    }
    stringDecayCounter[string]=0;
    stringVolume[string]=0;
    syncFretboardState();
    updateStatusText();
}

// 静音所有弦
void KeyGuitar::muteAllStrings() {
    if(decayTimer && decayTimer->isActive()) decayTimer->stop();
    for(int s=0;s<6;++s) stopStringSound(s);
}

// 击弦技巧：在当前发声的弦上按下更高的品
void KeyGuitar::hammerOn(int string, int fret) {
    if(fret<=0||fret>5||string<0||string>=6||!stringSounding[string]) return;
    const GuitarPreset &p = guitarPresets[currentPresetIndex];
    setStringSound(string, getNote(string,fret), randVel(p.velocity-12));
}

// 勾弦技巧：在当前发声的弦上松开手指到更低的品
void KeyGuitar::pullOff(int string, int fret) {
    if(fret<=0||fret>5||string<0||string>=6||!stringSounding[string]) return;
    if(currentFret[string]!=fret) return;
    // 找到当前按下的最低品
    int lowerFret=0;
    for(int f=fret-1;f>=1;--f)
        if(fretDown[string][f]){ lowerFret=f; break; }
    const GuitarPreset &p = guitarPresets[currentPresetIndex];
    setStringSound(string, getNote(string,lowerFret), randVel(p.velocity-17));
}

// 拨弦：根据当前按下的品播放对应音符
void KeyGuitar::pluckString(int string) {
    int activeFret=0;
    // 找到当前按下的最高品
    for(int f=5;f>=1;--f) if(fretDown[string][f]){ activeFret=f; break; }
    const GuitarPreset &p = guitarPresets[currentPresetIndex];
    setStringSound(string, getNote(string,activeFret), randVel(p.velocity));
}

// 扫低音弦（6-4弦）
void KeyGuitar::strumLow() {
    for(int s=0;s<3;++s) QTimer::singleShot(s*STRUM_DELAY_MS, this, [this,s](){ pluckString(s); });
}

// 扫高音弦（3-1弦）
void KeyGuitar::strumHigh() {
    for(int s=3;s<6;++s) QTimer::singleShot((s-3)*STRUM_DELAY_MS, this, [this,s](){ pluckString(s); });
}

// 向下扫弦（6-1弦）
void KeyGuitar::strumAllDown() {
    for(int s=0;s<6;++s) QTimer::singleShot(s*STRUM_DELAY_MS, this, [this,s](){ pluckString(s); });
}

// 向上扫弦（1-6弦）
void KeyGuitar::strumAllUp() {
    for(int s=5;s>=0;--s) QTimer::singleShot((5-s)*STRUM_DELAY_MS, this, [this,s](){ pluckString(s); });
}

// 弦拍击技巧
void KeyGuitar::playStringSlap() {
    muteAllStrings();
    noteOn(9,39,randVel(115));
    noteOn(9,37,randVel(90));
}

// 琴体拍击技巧
void KeyGuitar::playBodySlap() {
    noteOn(9,35,randVel(100));
}

// 播放品丝摩擦噪音
void KeyGuitar::playFretNoise(int string, int velocity) {
    if(!m_midiReady||!m_midiOut||string<0||string>=6||!fretNoiseEnabled) return;
    int noiseNote = 50+string*3;
    noteOn(NOISE_CHANNEL, noiseNote, randVel(velocity*0.6));
    QTimer::singleShot(100, this, [this,noiseNote](){ noteOff(NOISE_CHANNEL,noiseNote); });
}

// 播放自然泛音（空弦泛音）
void KeyGuitar::playNaturalHarmonic(int string) {
    if(string<0||string>=STRING_COUNT) return;
    resetPitchBend();
    if(m_midiReady && m_midiOut) midiOutShortMsg(m_midiOut, 0xB0|string|(0x7B<<8));
    stopStringSound(string);
    // 电吉他泛音模式：使用专门的泛音音色
    if(harmonicMode==HARMONIC_MODE_ELECTRIC){
        int originalProgram = guitarPresets[currentPresetIndex].program;
        midiOutShortMsg(m_midiOut, (0xC0|string)|(31<<8));
        int note = getNote(string,0)+harmonicType;
        noteOn(string,note,85);
        // 1.5秒后恢复原音色
        QTimer::singleShot(1500, this, [this,string,note,originalProgram](){
            noteOff(string,note);
            midiOutShortMsg(m_midiOut, (0xC0|string)|(originalProgram<<8));
        });
        return;
    }
    // 自然原声泛音模式
    int baseNote = getNote(string,0);
    int harmonicNote = baseNote + harmonicType;
    int harmonicVelocity = 75 - ((harmonicType-12)/4*5);
    harmonicVelocity = qBound(40,harmonicVelocity,75);
    noteOn(string,harmonicNote,harmonicVelocity);
    // 设置泛音衰减时间
    int baseDecay[] = {1200,1000,800,600,500,400};
    const GuitarPreset &p = guitarPresets[currentPresetIndex];
    int decayTime = baseDecay[string] * p.decayMultiplier / 100;
    int steps = decayTime / DECAY_INTERVAL_MS;
    stringDecayStep[string] = 127.0 / steps;
    stringDecayCounter[string] = steps;
    if(!decayTimer->isActive()) decayTimer->start();
    // 更新状态
    stringSounding[string]=true;
    soundingNote[string]=harmonicNote;
    currentFret[string]=0;
    lastPluckedString=string;
    sendPitchBend(string,0);
    currentBendValue=0;
    syncFretboardState();
    updateStatusText();
}

// 播放人工泛音（按弦泛音）
void KeyGuitar::playArtificialHarmonic(int string) {
    if(string<0||string>=STRING_COUNT) return;
    resetPitchBend();
    int activeFret=0;
    for(int f=5;f>=1;--f) if(fretDown[string][f]){ activeFret=f; break; }
    if(m_midiReady && m_midiOut) midiOutShortMsg(m_midiOut, 0xB0|string|(0x7B<<8));
    stopStringSound(string);
    // 电吉他泛音模式
    if(harmonicMode==HARMONIC_MODE_ELECTRIC){
        int originalProgram = guitarPresets[currentPresetIndex].program;
        midiOutShortMsg(m_midiOut, (0xC0|string)|(31<<8));
        int note = getNote(string,activeFret)+harmonicType;
        noteOn(string,note,85);
        QTimer::singleShot(1500, this, [this,string,note,originalProgram](){
            noteOff(string,note);
            midiOutShortMsg(m_midiOut, (0xC0|string)|(originalProgram<<8));
        });
        return;
    }
    // 自然原声泛音模式
    int baseNote = getNote(string,activeFret);
    int harmonicNote = baseNote + harmonicType;
    int harmonicVelocity = 80 - ((harmonicType-12)/4*5);
    harmonicVelocity = qBound(45,harmonicVelocity,80);
    noteOn(string,harmonicNote,harmonicVelocity);
    // 设置泛音衰减时间
    int baseDecay[] = {1400,1200,1000,800,600,500};
    const GuitarPreset &p = guitarPresets[currentPresetIndex];
    int decayTime = baseDecay[string] * p.decayMultiplier / 100;
    int steps = decayTime / DECAY_INTERVAL_MS;
    stringDecayStep[string] = 127.0 / steps;
    stringDecayCounter[string] = steps;
    if(!decayTimer->isActive()) decayTimer->start();
    // 更新状态
    stringSounding[string]=true;
    soundingNote[string]=harmonicNote;
    currentFret[string]=activeFret;
    lastPluckedString=string;
    sendPitchBend(string,0);
    currentBendValue=0;
    syncFretboardState();
    updateStatusText();
}

// 智能泛音：自动选择合适的弦播放泛音
void KeyGuitar::triggerSmartHarmonic() {
    int target=-1;
    // 优先选择有按下品的弦（人工泛音）
    for(int s=5;s>=0;--s){
        for(int f=5;f>=1;--f)
            if(fretDown[s][f]){ target=s; break; }
        if(target>=0) break;
    }
    if(target>=0) playArtificialHarmonic(target);
    // 否则播放上次拨弦的空弦泛音
    else if(lastPluckedString>=0) playNaturalHarmonic(lastPluckedString);
}

// 循环切换泛音类型
void KeyGuitar::cycleHarmonicType() {
    switch(harmonicType){
    case HARMONIC_OCTAVE: harmonicType=HARMONIC_FIFTH; break;
    case HARMONIC_FIFTH: harmonicType=HARMONIC_FOURTH; break;
    case HARMONIC_FOURTH: harmonicType=HARMONIC_MAJOR_THIRD; break;
    case HARMONIC_MAJOR_THIRD: harmonicType=HARMONIC_OCTAVE; break;
    }
    int idx = (harmonicType==HARMONIC_OCTAVE?0:harmonicType==HARMONIC_FIFTH?1:harmonicType==HARMONIC_FOURTH?2:3);
    harmonicTypeCombo->setCurrentIndex(idx);
    syncFretboardState();
}

// 切换泛音模式（自然/电吉他）
void KeyGuitar::cycleHarmonicMode() {
    harmonicMode = (harmonicMode==HARMONIC_MODE_NATURAL)?HARMONIC_MODE_ELECTRIC:HARMONIC_MODE_NATURAL;
    harmonicModeCombo->setCurrentIndex(harmonicMode==HARMONIC_MODE_NATURAL?0:1);
    syncFretboardState();
}

// 切换到下一个音色预设
void KeyGuitar::nextPreset() {
    currentPresetIndex = (currentPresetIndex+1)%PRESET_COUNT;
    applyCurrentPreset();
    presetList->setCurrentRow(currentPresetIndex);
    syncFretboardState();
    updateStatusText();
}

// 切换到上一个音色预设
void KeyGuitar::prevPreset() {
    currentPresetIndex = (currentPresetIndex-1+PRESET_COUNT)%PRESET_COUNT;
    applyCurrentPreset();
    presetList->setCurrentRow(currentPresetIndex);
    syncFretboardState();
    updateStatusText();
}

// ==================== 滑音与弯音 ====================
// 开始滑音到目标音高
void KeyGuitar::startSlideTo(int target, int ms, SlideType type) {
    if(activeBendString<0 || !stringSounding[activeBendString]) return;
    if(vibratoMode) stopVibrato();
    // 自动计算滑音时间（如果未指定）
    int fretDiff = qAbs(target) / PITCH_BEND_PER_SEMITONE;
    if(ms<=0){
        ms = qBound(80, (int)(fretDiff * DEFAULT_SLIDE_SPEED * slideSpeedMultiplier), 500);
    }
    // 播放品丝摩擦噪音
    if(fretDiff>=1 && fretNoiseEnabled){
        int noiseVel = qBound(40, 50+fretDiff*4, 90);
        playFretNoise(activeBendString, noiseVel);
    }
    // 预滑音：先弯到目标音再滑回
    if(type == SLIDE_PREBEND){
        sendPitchBend(activeBendString, target);
        currentBendValue = target;
        preBendValue = target;
        QTimer::singleShot(PREBEND_HOLD_TIME, this, [this,target](){
            targetBendValue = 0;
            bendDurationMs = qBound(100, (int)(qAbs(target)/PITCH_BEND_PER_SEMITONE * DEFAULT_SLIDE_SPEED), 300);
            bendTimerStep = 0;
            slideStartBendValue = currentBendValue;
            bendActive = true;
            if(!bendTimer->isActive()) bendTimer->start();
        });
        return;
    }
    // 反向滑音：从目标音滑回当前音
    if(type == SLIDE_REVERSE){
        sendPitchBend(activeBendString, target);
        currentBendValue = target;
        targetBendValue = 0;
    } else {
        // 普通滑音：从当前音滑到目标音
        targetBendValue = target;
    }
    slideType = type;
    bendDurationMs = ms;
    bendTimerStep = 0;
    slideStartBendValue = currentBendValue;
    slideSustainActive = false;
    bendActive = true;
    if(!bendTimer->isActive()) bendTimer->start();
    syncFretboardState();
    updateStatusText();
}

// 停止滑音
void KeyGuitar::stopSlide() {
    bendActive = false;
    vibratoMode = false;
    resetPitchBend();
    syncFretboardState();
    updateStatusText();
}

// 循环切换滑音速度
void KeyGuitar::cycleSlideSpeed() {
    if(slideSpeedMultiplier==1.0) slideSpeedMultiplier=0.7;
    else if(slideSpeedMultiplier==0.7) slideSpeedMultiplier=1.5;
    else slideSpeedMultiplier=1.0;
    int idx = (slideSpeedMultiplier==1.0?0:slideSpeedMultiplier==0.7?1:2);
    slideSpeedCombo->setCurrentIndex(idx);
    syncFretboardState();
}

// 切换持续滑音模式
void KeyGuitar::toggleHoldSlide() {
    holdSlideActive = !holdSlideActive;
    holdSlideCheck->setChecked(holdSlideActive);
    updateStatusText();
}

// 弯音/滑音/颤音定时器回调
void KeyGuitar::onBendTimer() {
    if(!m_midiReady||!m_midiOut){
        bendActive=false; vibratoMode=false; slideSustainActive=false; bendTimer->stop(); return;
    }
    if(activeBendString<0||activeBendString>=STRING_COUNT){
        bendActive=false; vibratoMode=false; slideSustainActive=false; bendTimer->stop(); return;
    }
    // 处理滑音
    if(bendActive){
        bendTimerStep++;
        // 使用二次缓动曲线，让滑音更自然【豆包AI优化】
        float prog = qMin(1.0f, (float)bendTimerStep / (bendDurationMs/20.0f));
        prog = 1.0f - pow(1.0f-prog, 2.0f);
        currentBendValue = slideStartBendValue + (int)((targetBendValue - slideStartBendValue)*prog);
        // 滑音完成
        if(prog>=1.0f){
            currentBendValue = targetBendValue;
            bendActive = false;
            slideSustainActive = true;
            slideSustainValue = currentBendValue;
        }
        sendPitchBend(activeBendString, currentBendValue);
        // 滑音过程中音量衰减
        if(slideVolumeEnabled && stringSounding[activeBendString]){
            int newVol = qMax(60, (int)(stringVolume[activeBendString]*SLIDE_VOLUME_DECAY));
            stringVolume[activeBendString] = newVol;
            DWORD msg = (0xB0|activeBendString) | (7<<8) | (newVol<<16);
            if(m_midiReady && m_midiOut) midiOutShortMsg(m_midiOut, msg);
        }
        return;
    }
    // 处理颤音
    if(vibratoMode){
        float phase = bendTimerStep * 0.25f;
        int vib = (int)(std::sin(phase)*400);
        int baseBend = slideSustainActive ? slideSustainValue : 0;
        sendPitchBend(activeBendString, baseBend+vib);
        bendTimerStep++;
        return;
    }
    // 没有活动时停止定时器
    if(!slideSustainActive){
        bendTimer->stop();
        sendPitchBend(activeBendString,0);
        currentBendValue=0;
    }
}

// 向上推弦（2个半音）
void KeyGuitar::startBendUp() {
    if(activeBendString<0||!stringSounding[activeBendString]) activeBendString=lastPluckedString;
    if(activeBendString<0) return;
    resetPitchBend();
    startSlideTo(2*PITCH_BEND_PER_SEMITONE,150);
}

// 释放推弦
void KeyGuitar::startBendDown() {
    if(activeBendString<0) return;
    resetPitchBend();
    startSlideTo(0,100);
}

// 开始颤音
void KeyGuitar::startVibrato() {
    if(activeBendString<0||!stringSounding[activeBendString]) activeBendString=lastPluckedString;
    if(activeBendString<0) return;
    vibratoMode=true;
    bendTimerStep=0;
    if(!bendTimer->isActive()) bendTimer->start();
}

// 停止颤音
void KeyGuitar::stopVibrato() {
    vibratoMode=false;
    if(!bendActive && !slideSustainActive){
        bendTimer->stop();
        sendPitchBend(activeBendString,0);
        currentBendValue=0;
    }
}

// 切换到指定把位
void KeyGuitar::switchToPos(int index) {
    if(index<0||index>=POS_COUNT) return;
    // 滑音模式下切换把位会自动滑音
    if(slideMode && activeBendString>=0 && stringSounding[activeBendString]){
        int oldNote = soundingNote[activeBendString];
        int fret = currentFret[activeBendString];
        int newNote = baseTone[activeBendString] + tuning[activeBendString] + capoFret + fret + posTable[index].globalOffset;
        int diff = newNote - oldNote;
        if(diff!=0){
            int ms = qBound(80, (int)(qAbs(diff)*DEFAULT_SLIDE_SPEED*slideSpeedMultiplier),300);
            startSlideTo(diff*PITCH_BEND_PER_SEMITONE, ms);
        }
    }
    currentPosIndex = index;
    anchorString = -1;
    posButtonGroup->button(index)->setChecked(true);
    syncFretboardState();
}

// 将键盘按键映射到对应的弦和品
void KeyGuitar::mapKeyToStringFret(int key, int &string, int &fret) const {
    const PosConfig &cfg = posTable[currentPosIndex];
    int cs = cfg.colShift;
    int firstAltString = 6-cs;
    // 先查找替代列键位（高把位）
    for(int i=0;i<cs;++i){
        const int *altKeys = alt1stCol[i];
        for(int f=0;f<4;++f){
            if(altKeys[f]==key){ string = firstAltString+i; fret = f+1; return; }
        }
    }
    // 再查找静态列键位
    for(int s=cs;s<6;++s){
        const int *staticKeys = staticFretKeys[s];
        for(int f=0;f<4;++f){
            if(staticKeys[f]==key){ string = s-cs; fret = f+1; return; }
        }
    }
    string=-1; fret=-1;
}

// 判断是否是小键盘扫描码
bool KeyGuitar::isKeypadScanCode(quint32 scan) const {
    return (scan>=0x47&&scan<=0x53)||scan==0x37||scan==0x4A||scan==0x4E||scan==0x11C;
}

// 将按键代码转换为显示名称【豆包AI解决报错问题】
QString KeyGuitar::keyToName(int key) const {
    static QMap<int,QString> names = {
        {Qt::Key_Backspace,"Bksp"},{Qt::Key_BracketRight,"]"},{Qt::Key_Apostrophe,"'"},{Qt::Key_Slash,"/"},
        {Qt::Key_Equal,"="},{Qt::Key_BracketLeft,"["},{Qt::Key_Semicolon,";"},{Qt::Key_Period,"."},
        {Qt::Key_Minus,"-"},{Qt::Key_P,"P"},{Qt::Key_L,"L"},{Qt::Key_Comma,","},
        {Qt::Key_0,"0"},{Qt::Key_O,"O"},{Qt::Key_K,"K"},{Qt::Key_M,"M"},
        {Qt::Key_9,"9"},{Qt::Key_I,"I"},{Qt::Key_J,"J"},{Qt::Key_N,"N"},
        {Qt::Key_8,"8"},{Qt::Key_U,"U"},{Qt::Key_H,"H"},{Qt::Key_B,"B"},
        {Qt::Key_7,"7"},{Qt::Key_Y,"Y"},{Qt::Key_G,"G"},{Qt::Key_V,"V"},
        {Qt::Key_6,"6"},{Qt::Key_T,"T"},{Qt::Key_F,"F"},{Qt::Key_C,"C"},
        {Qt::Key_5,"5"},{Qt::Key_R,"R"},{Qt::Key_D,"D"},{Qt::Key_X,"X"},
        {Qt::Key_4,"4"},{Qt::Key_E,"E"},{Qt::Key_S,"S"},{Qt::Key_Z,"Z"},
        {Qt::Key_3,"3"},{Qt::Key_W,"W"},{Qt::Key_A,"A"},{Qt::Key_Shift,"LShift"}
    };
    return names.value(key,"?");
}

// ==================== 设置函数 ====================
// 设置变调夹位置
void KeyGuitar::setCapo(int fret) {
    if(fret<0||fret>12||fret==capoFret) return;
    muteAllStrings();
    capoFret = fret;
    capoSlider->setValue(fret);
    capoLabel->setText(QString::number(fret)+"品");
    syncFretboardState();
    updateStatusText();
}

// 变调夹升高一品
void KeyGuitar::increaseCapo() { setCapo(capoFret+1); }

// 变调夹降低一品
void KeyGuitar::decreaseCapo() { setCapo(capoFret-1); }

// 恢复标准调弦
void KeyGuitar::resetTuning() {
    muteAllStrings();
    for(int i=0;i<6;++i) tuning[i]=0;
    for(int i=0;i<6;++i) tuningSpinBoxes[i]->setValue(0);
    syncFretboardState();
    updateStatusText();
}

// 调整指定弦的调弦
void KeyGuitar::tuneString(int string, int delta) {
    if(string<0||string>=6) return;
    tuning[string] = qBound(-12, tuning[string]+delta, 12);
    tuningSpinBoxes[string]->setValue(tuning[string]);
    syncFretboardState();
}

// 获取当前调弦名称
QString KeyGuitar::getTuningName() const {
    if(tuning[0]==0 && tuning[1]==0 && tuning[2]==0 && tuning[3]==0 && tuning[4]==0 && tuning[5]==0) return "标准调弦 (EADGBE)";
    if(tuning[0]==-2 && tuning[1]==0 && tuning[2]==0 && tuning[3]==0 && tuning[4]==0 && tuning[5]==-2) return "Drop D调弦 (DADGBE)";
    if(tuning[0]==-1 && tuning[1]==-1 && tuning[2]==-1 && tuning[3]==-1 && tuning[4]==-1 && tuning[5]==-1) return "降半音调弦 (Eb Ab Db Gb Bb Eb)";
    if(tuning[0]==-2 && tuning[1]==-2 && tuning[2]==-2 && tuning[3]==-2 && tuning[4]==-2 && tuning[5]==-2) return "降全音调弦 (DGCFAD)";
    return "自定义调弦";
}

// 设置主音量
void KeyGuitar::setMasterVolume(int volume) {
    masterVolume = qBound(0,volume,127);
    if(m_midiReady && m_midiOut){
        for(int ch=0;ch<6;++ch) midiOutShortMsg(m_midiOut, (0xB0|ch)|(7<<8)|(masterVolume<<16));
        midiOutShortMsg(m_midiOut, (0xB0|9)|(7<<8)|(masterVolume<<16));
        midiOutShortMsg(m_midiOut, (0xB0|NOISE_CHANNEL)|(7<<8)|(masterVolume<<16));
    }
    update();
}

// 开关节拍器
void KeyGuitar::toggleMetronome() {
    metronomeEnabled = !metronomeEnabled;
    if(metronomeEnabled){
        metronomeTimer->start(60000/bpm);
        beatCount=0;
    } else metronomeTimer->stop();
    updateStatusText();
}

// 设置节拍器BPM
void KeyGuitar::setBPM(int newBPM) {
    bpm = qBound(40,newBPM,240);
    if(metronomeEnabled) metronomeTimer->setInterval(60000/bpm);
}

// 播放指定和弦
void KeyGuitar::playChord(int chordIndex) {
    if(chordIndex<0||chordIndex>=chordLibrary.size()) return;
    muteAllStrings();
    const GuitarPreset p = guitarPresets[currentPresetIndex];
    const Chord c = chordLibrary[chordIndex];
    int delay=0;
    // 依次播放和弦中的每个音，模拟扫弦效果
    for(int s=0;s<6;++s){
        if(c.frets[s]>=0){
            QTimer::singleShot(delay, this, [this,s,c,p](){
                setStringSound(s, getNote(s,c.frets[s]), randVel(p.velocity-10));
            });
            delay += STRUM_DELAY_MS;
        }
    }
    currentChordIndex = chordIndex;
    syncFretboardState();
}

// 演示曲：Sweet Child O' Mine前奏
void KeyGuitar::playSweetChildIntro() {
    muteAllStrings();
    // 保存当前设置
    int originalTuning[6];
    for(int i=0;i<6;++i) originalTuning[i]=tuning[i];
    int originalPreset=currentPresetIndex;
    int originalCapo=capoFret;
    int originalVolume=masterVolume;
    // 设置演示曲需要的调弦和音色
    for(int i=0;i<6;++i) tuning[i]=-1;
    currentPresetIndex=4;
    capoFret=0;
    masterVolume=78;
    applyCurrentPreset();
    for(int ch=0;ch<6;++ch) midiOutShortMsg(m_midiOut, (0xB0|ch)|(72<<8)|(58<<16));
    update();
    // 演示曲参数
    const int tempo=125;
    const int noteInterval = 60000/tempo/2;
    const GuitarPreset &p = guitarPresets[currentPresetIndex];
    // 根据弦号调整力度，让低音更轻高音更响
    auto vel = [&](int string){
        if(string==5) return randVel(p.velocity-12);
        if(string==4) return randVel(p.velocity-8);
        if(string==3) return randVel(p.velocity-5);
        return randVel(p.velocity);
    };
    // 播放8小节前奏
    for(int bar=0;bar<8;++bar){
        int base = bar*8*noteInterval;
        int note2 = (bar==2||bar==3)?14:12;
        QTimer::singleShot(base+noteInterval*0, this, [this,vel,note2](){ setStringSound(2,getNote(2,note2),vel(2)); });
        QTimer::singleShot(base+noteInterval*1, this, [this,vel](){ setStringSound(4,getNote(4,15),vel(4)); });
        QTimer::singleShot(base+noteInterval*2, this, [this,vel](){ setStringSound(3,getNote(3,14),vel(3)); });
        QTimer::singleShot(base+noteInterval*3, this, [this,vel](){ setStringSound(3,getNote(3,12),vel(3)); });
        QTimer::singleShot(base+noteInterval*4, this, [this,vel](){ setStringSound(5,getNote(5,15),vel(5)); });
        QTimer::singleShot(base+noteInterval*5, this, [this,vel](){ setStringSound(3,getNote(3,14),vel(3)); });
        QTimer::singleShot(base+noteInterval*6, this, [this,vel](){ setStringSound(5,getNote(5,14),vel(5)); });
        QTimer::singleShot(base+noteInterval*7, this, [this,vel](){ setStringSound(3,getNote(3,14),vel(3)); });
    }
    // 演示结束后恢复原设置
    QTimer::singleShot(64*noteInterval+1000, this, [this,originalTuning,originalPreset,originalCapo,originalVolume](){
        for(int i=0;i<6;++i) tuning[i]=originalTuning[i];
        currentPresetIndex=originalPreset;
        capoFret=originalCapo;
        masterVolume=originalVolume;
        applyCurrentPreset();
        update();
    });
}
 //=====================UI辅助函数【豆包AI】====================
// 更新状态栏文本
void KeyGuitar::updateStatusText() {
    QString text = QString("🎸 演奏状态\n\n滑音模式: %1\n推弦状态: %2\n变调夹: %3 品\n当前音色: %4\n音量衰减: %5")
                       .arg(slideMode?"开启":"关闭")
                       .arg(bendActive||vibratoMode||slideSustainActive?"激活":"空闲")
                       .arg(capoFret).arg(currentPresetIndex+1).arg(slideVolumeEnabled?"开启":"关闭");
    statusLabel->setText(text);
}

// 同步指板控件状态
void KeyGuitar::syncFretboardState() {
    QVector<bool> sounding(6);
    for(int i=0;i<6;++i) sounding[i]=stringSounding[i];
    QVector<QVector<bool>> down(6, QVector<bool>(6,false));
    for(int i=0;i<6;++i) for(int j=1;j<=5;++j) down[i][j]=fretDown[i][j];
    fretboard->setStringsSounding(sounding);
    fretboard->setFretDown(down);
    fretboard->setCurrentPosIndex(currentPosIndex);
    fretboard->setCapoFret(capoFret);
    fretboard->setActiveBendString(activeBendString);
    fretboard->setBendActive(bendActive);
    fretboard->setVibratoMode(vibratoMode);
    fretboard->setSlideSustainActive(slideSustainActive);
    QVector<int> cf(6);
    for(int i=0;i<6;++i) cf[i]=currentFret[i];
    fretboard->setCurrentFret(cf);
    fretboard->setSlideMode(slideMode, anchorString, anchorFret);
    if(currentChordIndex>=0 && currentChordIndex<chordLibrary.size())
        fretboard->setCurrentChordName(chordLibrary[currentChordIndex].name);
    else fretboard->setCurrentChordName("");
    fretboard->refresh();
}

// 根据索引设置音色预设
void KeyGuitar::setPresetByIndex(int idx) {
    if(idx>=0 && idx<PRESET_COUNT){
        currentPresetIndex=idx;
        applyCurrentPreset();
        updateStatusText();
        syncFretboardState();
    }
}

// 根据索引设置泛音类型
void KeyGuitar::setHarmonicTypeByIndex(int idx) {
    switch(idx){
    case 0: harmonicType=HARMONIC_OCTAVE; break;
    case 1: harmonicType=HARMONIC_FIFTH; break;
    case 2: harmonicType=HARMONIC_FOURTH; break;
    case 3: harmonicType=HARMONIC_MAJOR_THIRD; break;
    }
    syncFretboardState();
}

// 根据索引设置泛音模式
void KeyGuitar::setHarmonicModeByIndex(int idx) {
    harmonicMode = (idx==0)?HARMONIC_MODE_NATURAL:HARMONIC_MODE_ELECTRIC;
    syncFretboardState();
}

// 根据索引设置滑音速度
void KeyGuitar::setSlideSpeedByIndex(int idx) {
    if(idx==0) slideSpeedMultiplier=1.0;
    else if(idx==1) slideSpeedMultiplier=0.7;
    else slideSpeedMultiplier=1.5;
    syncFretboardState();
}

// 切换滑音音量衰减
void KeyGuitar::toggleSlideVolume() {
    slideVolumeEnabled = !slideVolumeEnabled;
    slideVolumeCheck->setChecked(slideVolumeEnabled);
    updateStatusText();
}

// ==================== 事件处理 ====================
void KeyGuitar::resizeEvent(QResizeEvent*) {}
void KeyGuitar::mousePressEvent(QMouseEvent *event) {
    QWidget::mousePressEvent(event);
}

// 键盘按下事件处理
void KeyGuitar::keyPressEvent(QKeyEvent *e) {
    int key = e->key();
    // 忽略自动重复事件
    if(e->isAutoRepeat()) return;
    // 防止按键重复触发
    if(keyLock.contains(key)) return;
    keyLock.insert(key);
    quint32 scan = e->nativeScanCode();
    bool isKeypad = isKeypadScanCode(scan);
    bool ctrl = e->modifiers() & Qt::ControlModifier;
    bool alt = e->modifiers() & Qt::AltModifier;
    bool shift = e->modifiers() & Qt::ShiftModifier;

    // Enter键：播放泛音
    if(key == Qt::Key_Enter || (key == Qt::Key_Return && (scan==0x11C||scan==0x1C))){
        triggerSmartHarmonic();
        update();
        return;
    }
    if(!isKeypad){
        // 滑音触发
        if(key == Qt::Key_Space && !ctrl && !alt && !shift){
            slideMode = true; slideType = SLIDE_NORMAL; anchorString = -1; syncFretboardState(); updateStatusText(); update(); return;
        }
        if(key == Qt::Key_Space && ctrl && !alt && !shift){
            slideMode = true; slideType = SLIDE_PREBEND; anchorString = -1; syncFretboardState(); updateStatusText(); update(); return;
        }
        if(key == Qt::Key_Space && alt && !ctrl && !shift){
            slideMode = true; slideType = SLIDE_REVERSE; anchorString = -1; syncFretboardState(); updateStatusText(); update(); return;
        }
        // Esc键：停止滑音
        if(key == Qt::Key_Escape){
            stopSlide(); holdSlideActive = false; syncFretboardState(); updateStatusText(); update(); return;
        }
        // Tab键：切换滑音速度
        if(key == Qt::Key_Tab){
            cycleSlideSpeed(); return;
        }
        // CapsLock键：切换持续滑音
        if(key == Qt::Key_CapsLock){
            toggleHoldSlide(); return;
        }
        // V键：切换滑音音量衰减
        if(key == Qt::Key_V && !ctrl && !alt && !shift){
            toggleSlideVolume(); return;
        }
        // 把位切换快捷键
        if(key == Qt::Key_Insert){ switchToPos(0); return; }
        if(key == Qt::Key_F12){ switchToPos(1); return; }
        if(key == Qt::Key_F11){ switchToPos(2); return; }
        if(key == Qt::Key_F10){ switchToPos(3); return; }
        if(key == Qt::Key_F9){  switchToPos(4); return; }
        if(key == Qt::Key_F8){  switchToPos(5); return; }
        if(key == Qt::Key_F7){  switchToPos(6); return; }
        if(key == Qt::Key_F6){  switchToPos(7); return; }
        if(key == Qt::Key_F5){  switchToPos(8); return; }
        if(key == Qt::Key_F4){  switchToPos(9); return; }
        // `键：播放演示曲
        if(key == Qt::Key_QuoteLeft){ playSweetChildIntro(); return; }

        // 上下箭头：推弦/释放
        if(key == Qt::Key_Up && !ctrl && !alt && !shift){ startBendUp(); return; }
        if(key == Qt::Key_Down && !ctrl && !alt && !shift){ startBendDown(); return; }
        // 右Shift键：颤音
        if(key == Qt::Key_Shift && scan==0x36){ startVibrato(); return; }
        // NumLock键：静音所有弦
        if(key == Qt::Key_NumLock){ muteAllStrings(); syncFretboardState(); update(); return; }

        // 翻页键：切换音色
        if(key == Qt::Key_PageUp){ nextPreset(); return; }
        if(key == Qt::Key_PageDown){ prevPreset(); return; }
        // Home/End键：切换泛音类型/模式
        if(key == Qt::Key_Home){ cycleHarmonicType(); return; }
        if(key == Qt::Key_End){ cycleHarmonicMode(); return; }

        // F1/F2：音量调节
        if(key == Qt::Key_F1 && !ctrl && !alt && !shift){ setMasterVolume(masterVolume-5); return; }
        if(key == Qt::Key_F2 && !ctrl && !alt && !shift){ setMasterVolume(masterVolume+5); return; }
        // F3：开关节拍器
        if(key == Qt::Key_F3 && !ctrl && !alt && !shift){ toggleMetronome(); return; }
        // Ctrl+F1/F2：BPM调节
        if(key == Qt::Key_F1 && ctrl){ setBPM(bpm-5); return; }
        if(key == Qt::Key_F2 && ctrl){ setBPM(bpm+5); return; }

        // Ctrl+[]：变调夹调节
        if(ctrl && key == Qt::Key_BracketLeft){ decreaseCapo(); return; }
        if(ctrl && key == Qt::Key_BracketRight){ increaseCapo(); return; }
        if(ctrl && key == Qt::Key_Apostrophe){ setCapo(0); return; }

        // Shift+F1~F6：对应弦升高半音
        if(shift && key >= Qt::Key_F1 && key <= Qt::Key_F6){
            int string = key - Qt::Key_F1;
            tuneString(string, 1);
            return;
        }
        // Shift+F7：6弦降低半音
        if(shift && key == Qt::Key_F7){
            tuneString(0, -1);
            return;
        }
        // Shift+F8：一键恢复标准调弦
        if(shift && key == Qt::Key_F8){
            resetTuning();
            return;
        }
        // Alt+1~8：快速播放预设和弦
        if(alt && key >= Qt::Key_1 && key <= Qt::Key_8){
            playChord(key - Qt::Key_1);
            return;
        }

        // 处理品丝按键：映射到对应的弦和品
        int str, fr;
        mapKeyToStringFret(key, str, fr);
        if(str>=0 && fr>=1){
            // 标记该品为按下状态
            fretDown[str][fr] = true;
            // 滑音模式下：在同一根弦上切换品会自动触发滑音
            if(slideMode){
                if(anchorString<0 && stringSounding[str]){
                    // 记录滑音锚点（当前发声的弦和品）
                    anchorString = str;
                    anchorFret = fr;
                    activeBendString = str;
                } else if(str == anchorString){
                    // 计算目标音与当前音的差值
                    int curNote = soundingNote[anchorString];
                    int tgtNote = getNote(anchorString, fr);
                    int diff = tgtNote - curNote;
                    // 音高不同时触发滑音
                    if(diff != 0){
                        startSlideTo(diff * PITCH_BEND_PER_SEMITONE, 0, slideType);
                    }
                }
            }
            // 普通模式下：弦正在发声时触发击弦技巧
            else if(stringSounding[str]){
                hammerOn(str, fr);
            }
            syncFretboardState();
            update();
            return;
        }
    }
    // 处理小键盘按键（拨弦/扫弦/打击乐）
    if(isKeypad){
        switch(key){
        case Qt::Key_1: pluckString(0); break;  // 小键盘1：拨6弦
        case Qt::Key_2: pluckString(1); break;  // 小键盘2：拨5弦
        case Qt::Key_3: pluckString(2); break;  // 小键盘3：拨4弦
        case Qt::Key_7: pluckString(3); break;  // 小键盘7：拨3弦
        case Qt::Key_8: pluckString(4); break;  // 小键盘8：拨2弦
        case Qt::Key_9: pluckString(5); break;  // 小键盘9：拨1弦
        case Qt::Key_Minus: strumLow(); break;  // 小键盘-：扫低音弦(6-4)
        case Qt::Key_Plus: strumHigh(); break;  // 小键盘+：扫高音弦(3-1)
        case Qt::Key_Asterisk: strumAllDown(); break;  // 小键盘*：向下全扫
        case Qt::Key_Slash: strumAllUp(); break;       // 小键盘/：向上全扫
        case Qt::Key_0: playStringSlap(); break;       // 小键盘0：弦拍击
        case Qt::Key_Period: playBodySlap(); break;    // 小键盘.：琴体拍击
        default: break;
        }
        syncFretboardState();
        update();
    }
    QWidget::keyPressEvent(e);
}

// 键盘释放事件处理【豆包AI处理】
void KeyGuitar::keyReleaseEvent(QKeyEvent *e) {
    int key = e->key();
    // 忽略自动重复事件
    if(e->isAutoRepeat()) return;
    // 移除按键锁定
    keyLock.remove(key);
    quint32 scan = e->nativeScanCode();

    // 非小键盘按键处理
    if(!isKeypadScanCode(scan)){
        // 空格键释放：退出滑音模式
        if(key == Qt::Key_Space){
            slideMode = false; slideType = SLIDE_NORMAL; anchorString = -1; syncFretboardState(); updateStatusText(); update(); return;
        }
        // 品丝按键释放
        int str, fr;
        mapKeyToStringFret(key, str, fr);
        if(str>=0 && fr>=1){
            // 如果释放的是当前发声的品，触发勾弦技巧
            if(stringSounding[str] && currentFret[str]==fr) pullOff(str, fr);
            // 标记该品为释放状态
            fretDown[str][fr] = false;
            syncFretboardState();
            update();
            return;
        }
        // 上下箭头释放：如果没有正在进行的滑音，重置弯音
        if((key==Qt::Key_Up||key==Qt::Key_Down) && !bendActive && activeBendString>=0){
            resetPitchBend();
        }
        // 右Shift键释放：停止颤音
        if(key == Qt::Key_Shift && scan==0x36){
            stopVibrato();
        }
    }
    QWidget::keyReleaseEvent(e);
}

// 主窗口绘制事件
void KeyGuitar::paintEvent(QPaintEvent *) {
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);

    // 主背景：深色渐变
    QLinearGradient bg(0,0,width(),height());
    bg.setColorAt(0,QColor(18,18,26)); bg.setColorAt(1,QColor(28,28,38));
    p.fillRect(rect(),bg);

    // 顶部状态栏背景
    QRect topBar(0,0,width(),70);
    QLinearGradient tb(0,0,0,70);
    tb.setColorAt(0,QColor(35,35,45,220)); tb.setColorAt(1,QColor(25,25,35,180));
    p.fillRect(topBar,tb);

    // 顶部标题
    p.setFont(QFont("Segoe UI",24,QFont::Bold));
    p.setPen(QColor(255,200,80));
    p.drawText(QPointF(40,45),"KeyGuitar Pro 键盘吉他");

    // 绘制顶部信息卡片的辅助函数
    auto drawCard = [&](int x, QString icon, QString text, QColor col){
        QRectF r(x,15,140,40);
        // 卡片背景
        p.setPen(Qt::NoPen);
        p.setBrush(QColor(45,45,55,200));
        p.drawRoundedRect(r,8,8);
        // 图标
        p.setFont(QFont("Segoe UI",14));
        p.setPen(col);
        p.drawText(r.adjusted(15,0,0,0), Qt::AlignVCenter, icon);
        // 文本
        p.setFont(QFont("Segoe UI",12));
        p.setPen(QColor(220,220,220));
        p.drawText(r.adjusted(45,0,-10,0), Qt::AlignVCenter, text);
    };

    // 获取当前音色预设
    const GuitarPreset &cur = guitarPresets[currentPresetIndex];
    // 绘制四个信息卡片：当前音色、主音量、节拍器状态、MIDI连接状态
    drawCard(width()-620, "🎵", cur.name, QColor(255,200,80));
    drawCard(width()-460, "🔊", QString("%1%").arg(masterVolume*100/127), QColor(80,200,255));
    drawCard(width()-300, metronomeEnabled?"⏱️":"⏸️", metronomeEnabled?QString("%1 BPM").arg(bpm):"节拍器", metronomeEnabled?QColor(100,255,150):QColor(150,150,150));
    drawCard(width()-140, m_midiReady?"✅":"❌", m_midiReady?"MIDI已连接":"未连接", m_midiReady?QColor(100,255,150):QColor(255,100,100));
}
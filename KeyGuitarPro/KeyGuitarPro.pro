QMAKE_CXXFLAGS += -include cstddef
QT       += core gui widgets

greaterThan(QT_MAJOR_VERSION, 4): QT += widgets

CONFIG += c++11

# 源文件
SOURCES += \
    main.cpp \
    KeyGuitar.cpp \
    FretboardWidget.cpp

# 头文件
HEADERS += \
    KeyGuitar.h \
    FretboardWidget.h

# 链接 Windows MIDI 库
LIBS += -lwinmm

# 针对 Windows 平台的特殊设置
win32: {
    RC_FILE = app.rc  # 如果有图标资源文件，可以保留
}

# 默认规则
DEFINES += QT_DEPRECATED_WARNINGS
RC_FILE =

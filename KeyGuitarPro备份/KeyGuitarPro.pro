# 项目基本配置
QT       += core gui widgets
TARGET = KeyGuitarPro
TEMPLATE = app
CONFIG += c++11
CONFIG += console

# 源文件和头文件
SOURCES += \
    main.cpp \
    KeyGuitar.cpp

HEADERS += \
    KeyGuitar.h

# Windows平台专用配置
win32 {
    # 链接Windows多媒体库（MIDI必需）
    LIBS += -lwinmm

    # 关闭控制台窗口（如果不需要调试信息可以取消注释）
    # CONFIG -= console

    # Windows应用程序图标（可选，需要准备keyguitar.ico文件）
    # RC_FILE += keyguitar.rc
}

# 编译器警告配置
QMAKE_CXXFLAGS += -Wall -Wextra
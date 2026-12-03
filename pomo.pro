QT += core gui qml quick quickcontrols2 network

CONFIG += c++17 release
TARGET = pomo
TEMPLATE = app

HEADERS += \
    src/backend.h \
    src/control.h \
    src/theme.h \
    src/translator.h

SOURCES += \
    src/main.cpp \
    src/backend.cpp \
    src/control.cpp \
    src/theme.cpp \
    src/translator.cpp

RESOURCES += src/resources.qrc

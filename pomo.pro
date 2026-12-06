QT += core gui qml quick quickcontrols2 network

CONFIG += c++17 release
TARGET = pomo
TEMPLATE = app

HEADERS += \
    src/alarm.h \
    src/backend.h \
    src/control.h \
    src/quiet.h \
    src/theme.h \
    src/translator.h

SOURCES += \
    src/main.cpp \
    src/alarm.cpp \
    src/backend.cpp \
    src/control.cpp \
    src/quiet.cpp \
    src/theme.cpp \
    src/translator.cpp

RESOURCES += src/resources.qrc

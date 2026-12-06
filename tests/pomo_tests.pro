QT += core gui qml quick quickcontrols2 testlib network concurrent
CONFIG += c++17 testcase
TARGET = pomo_tests
TEMPLATE = app

INCLUDEPATH += ../src

HEADERS += ../src/alarm.h ../src/backend.h ../src/control.h ../src/quiet.h ../src/theme.h ../src/translator.h
SOURCES += pomo_tests.cpp ../src/alarm.cpp ../src/backend.cpp ../src/control.cpp ../src/quiet.cpp ../src/theme.cpp ../src/translator.cpp

# The window test loads the real Main.qml and its catalogs.
RESOURCES += ../src/resources.qrc

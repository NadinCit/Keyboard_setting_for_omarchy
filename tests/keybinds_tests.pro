QT += core gui quick quickcontrols2 testlib

CONFIG += c++17 testcase
TARGET = keybinds_tests
TEMPLATE = app

LIBS += -lxkbcommon

INCLUDEPATH += ../src

HEADERS += \
    ../src/backend.h \
    ../src/theme.h \
    ../src/translator.h

SOURCES += \
    keybinds_tests.cpp \
    ../src/backend.cpp \
    ../src/theme.cpp \
    ../src/translator.cpp

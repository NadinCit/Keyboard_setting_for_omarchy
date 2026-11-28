QT += core gui qml quick quickcontrols2

CONFIG += c++17 release
TARGET = keybinds
TEMPLATE = app

# The keyboard-shortcuts inhibitor is what lets the capture overlay see a chord
# the compositor would otherwise consume. libxkbcommon resolves code: binds to
# the key names the current layout prints.
LIBS += -lwayland-client -lxkbcommon

INCLUDEPATH += $$OUT_PWD/generated

HEADERS += \
    src/backend.h \
    src/inputcapture.h \
    src/theme.h \
    src/translator.h

SOURCES += \
    src/main.cpp \
    src/backend.cpp \
    src/inputcapture.cpp \
    src/theme.cpp \
    src/translator.cpp \
    $$OUT_PWD/generated/keyboard-shortcuts-inhibit-protocol.c

RESOURCES += src/resources.qrc

#pragma once

#include <QObject>
#include <QString>

#include <wayland-client.h>

#include "keyboard-shortcuts-inhibit-client-protocol.h"

// Asks the compositor for the keyboard-shortcuts-inhibit protocol while the
// capture overlay is open. Without it, pressing SUPER + T would launch a
// terminal instead of reaching the window, and a chord that is already in use
// could never be shown as a conflict. Hyprland implements the protocol.
class InputCapture : public QObject {
    Q_OBJECT
    Q_PROPERTY(bool active READ active NOTIFY activeChanged)
    Q_PROPERTY(bool available READ available NOTIFY stateChanged)
    Q_PROPERTY(QString problem READ problem NOTIFY stateChanged)

public:
    explicit InputCapture(QObject *parent = nullptr);
    ~InputCapture() override;

    bool active() const { return m_active; }
    bool available() const { return m_available; }
    QString problem() const { return m_problem; }

    Q_INVOKABLE void start();
    Q_INVOKABLE void stop();

    // Public because the C listener tables in inputcapture.cpp take their
    // addresses before the class's private section is reachable.
    static void handleGlobal(void *data, wl_registry *registry, uint32_t name,
                             const char *interface, uint32_t version);
    static void handleGlobalRemove(void *data, wl_registry *registry, uint32_t name);
    static void inhibitorActive(void *data, zwp_keyboard_shortcuts_inhibitor_v1 *inhibitor);
    static void inhibitorInactive(void *data, zwp_keyboard_shortcuts_inhibitor_v1 *inhibitor);

signals:
    void activeChanged();
    void stateChanged();

private:
    void setActive(bool active);

    wl_display *m_display = nullptr;
    wl_seat *m_seat = nullptr;
    wl_registry *m_registry = nullptr;
    zwp_keyboard_shortcuts_inhibit_manager_v1 *m_manager = nullptr;
    zwp_keyboard_shortcuts_inhibitor_v1 *m_inhibitor = nullptr;
    bool m_available = false;
    bool m_active = false;
    QString m_problem;
};

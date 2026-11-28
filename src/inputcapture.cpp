#include "inputcapture.h"

#include <QGuiApplication>
#include <QWindow>
#include <qguiapplication_platform.h>

#include <cstring>

#include "keyboard-shortcuts-inhibit-client-protocol.h"

namespace {
const wl_registry_listener registryListener = {
    &InputCapture::handleGlobal,
    &InputCapture::handleGlobalRemove,
};

const zwp_keyboard_shortcuts_inhibitor_v1_listener inhibitorListener = {
    &InputCapture::inhibitorActive,
    &InputCapture::inhibitorInactive,
};
} // namespace

InputCapture::InputCapture(QObject *parent) : QObject(parent) {
    auto *app = qApp->nativeInterface<QNativeInterface::QWaylandApplication>();
    if (!app) {
        m_problem = tr("Keyboard capture needs a Wayland session. Shortcuts already in use "
                       "will trigger instead of being captured.");
        return;
    }

    m_display = app->display();
    m_seat = app->seat();
    if (!m_display || !m_seat) {
        m_problem = tr("The compositor did not offer a keyboard. Shortcuts already in use "
                       "will trigger instead of being captured.");
        return;
    }

    m_registry = wl_display_get_registry(m_display);
    wl_registry_add_listener(m_registry, &registryListener, this);
    wl_display_roundtrip(m_display);

    if (!m_manager) {
        m_problem = tr("The compositor does not offer exclusive keyboard capture. Shortcuts "
                       "already in use will trigger instead of being captured.");
        return;
    }
    m_available = true;
}

InputCapture::~InputCapture() {
    stop();
    if (m_manager)
        zwp_keyboard_shortcuts_inhibit_manager_v1_destroy(m_manager);
    if (m_registry)
        wl_registry_destroy(m_registry);
}

void InputCapture::handleGlobal(void *data, wl_registry *registry, uint32_t name,
                                const char *interface, uint32_t version) {
    auto *self = static_cast<InputCapture *>(data);
    if (std::strcmp(interface, zwp_keyboard_shortcuts_inhibit_manager_v1_interface.name) == 0) {
        self->m_manager = static_cast<zwp_keyboard_shortcuts_inhibit_manager_v1 *>(
            wl_registry_bind(registry, name, &zwp_keyboard_shortcuts_inhibit_manager_v1_interface,
                             qMin(version, 1u)));
    }
}

void InputCapture::handleGlobalRemove(void *, wl_registry *, uint32_t) {}

void InputCapture::inhibitorActive(void *data, zwp_keyboard_shortcuts_inhibitor_v1 *) {
    static_cast<InputCapture *>(data)->setActive(true);
}

void InputCapture::inhibitorInactive(void *data, zwp_keyboard_shortcuts_inhibitor_v1 *) {
    static_cast<InputCapture *>(data)->setActive(false);
}

void InputCapture::setActive(bool active) {
    if (m_active == active)
        return;
    m_active = active;
    emit activeChanged();
}

void InputCapture::start() {
    if (!m_available || m_inhibitor)
        return;

    QWindow *window = QGuiApplication::focusWindow();
    if (!window)
        window = QGuiApplication::allWindows().value(0);
    if (!window) {
        m_problem = tr("No window is focused, so the shortcut can't be captured.");
        emit stateChanged();
        return;
    }

    // On Wayland, QWindow::winId() is the wl_surface the compositor knows.
    auto *surface = reinterpret_cast<wl_surface *>(window->winId());
    if (!surface) {
        m_problem = tr("The window has no Wayland surface, so the shortcut can't be captured.");
        emit stateChanged();
        return;
    }

    m_inhibitor = zwp_keyboard_shortcuts_inhibit_manager_v1_inhibit_shortcuts(
        m_manager, surface, m_seat);
    zwp_keyboard_shortcuts_inhibitor_v1_add_listener(m_inhibitor, &inhibitorListener, this);
    wl_display_flush(m_display);
}

void InputCapture::stop() {
    if (m_inhibitor) {
        zwp_keyboard_shortcuts_inhibitor_v1_destroy(m_inhibitor);
        m_inhibitor = nullptr;
        if (m_display)
            wl_display_flush(m_display);
    }
    setActive(false);
}

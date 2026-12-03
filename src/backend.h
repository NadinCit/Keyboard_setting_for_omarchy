#pragma once

#include <QFileSystemWatcher>
#include <QHash>
#include <QJsonArray>
#include <QList>
#include <QObject>
#include <QPair>
#include <QString>
#include <QTimer>
#include <QVariantList>

// Maps Hyprland's XKB keycodes to the keysym names the config uses. Built from
// the live keyboard layout so code: binds read as the key the user presses.
struct KeyMap {
    QHash<int, QString> codeNames;

    static KeyMap fallback();
    static KeyMap fromLayout(const QString &layout, const QString &variant);

    QString canonical(const QString &key) const;
    QString display(const QString &key) const;
    QString bindName(const QString &key) const;
};

// One record from the Lua config scan: what a bind was written as, before
// Hyprland turned it into its live form.
struct ScanRecord {
    int modmask = 0;
    QString key;
    QString description;
    QString kind;
    QString action;
    QString rawKeys;
    QString options;
};

// One entry inside the block Keybinds manages at the end of bindings.lua. An
// entry either moves a shortcut that already exists (baseRaw is the chord it
// came from) or adds a new shortcut that lives only in this block. A removed
// entry keeps the unbind and drops the o.bind, so the chord stays free.
struct OverrideEntry {
    QString baseRaw;
    QString baseDisplay;
    QString description;
    QString chord;
    QString bindLine;
    bool created = false;
    bool removed = false;
};

struct Shortcut {
    int liveIndex = -1;
    int modmask = 0;
    QString key;             // canonical, for matching
    QString keyDisplay;
    QString chord;           // display, e.g. SUPER + SHIFT + T
    QString chordKey;        // "64:t"
    QString rawKeys;         // exact source string, for hl.unbind
    QString currentWriteKeys; // exact keys currently bound, for a swap
    QString description;
    QString title;
    QString action;
    QString kind;            // exec, lua, or empty for an unresolved action
    QString options;
    bool listed = false;
    bool overridden = false;
    bool created = false;
    QString baseRaw;
    QString baseDisplay;
    QString baseKey;
    bool release = false;
    bool nonConsuming = false;
    bool conflict = false;
    int conflictCount = 0;
    QVariantList sharedWith;
    bool editable = false;
    QString reasonCode;      // hold, pass, shared, action, source
};

struct CapturedChord {
    bool ok = false;
    int modmask = 0;
    QString key;         // canonical
    QString keyDisplay;
    QString write;       // exact string to put in bindings.lua
    QString display;     // "SUPER + SHIFT + T"
};

class Backend : public QObject {
    Q_OBJECT
    Q_PROPERTY(QVariantList bindings READ bindings NOTIFY bindingsChanged)
    Q_PROPERTY(int totalCount READ totalCount NOTIFY countsChanged)
    Q_PROPERTY(int count READ count NOTIFY bindingsChanged)
    Q_PROPERTY(int conflictCount READ conflictCount NOTIFY countsChanged)
    Q_PROPERTY(QString filter READ filter WRITE setFilter NOTIFY filterChanged)
    Q_PROPERTY(bool conflictsOnly READ conflictsOnly WRITE setConflictsOnly NOTIFY filterChanged)
    Q_PROPERTY(QString error READ error NOTIFY errorChanged)
    Q_PROPERTY(QString warning READ warning NOTIFY warningChanged)
    Q_PROPERTY(QString status READ status NOTIFY statusChanged)
    Q_PROPERTY(QString configPath READ configPath NOTIFY configPathChanged)
    Q_PROPERTY(bool capturing READ capturing NOTIFY capturingChanged)
    Q_PROPERTY(QString captureTitle READ captureTitle NOTIFY captureChanged)
    Q_PROPERTY(QString captureCurrent READ captureCurrent NOTIFY captureChanged)
    Q_PROPERTY(QString captureCandidate READ captureCandidate NOTIFY captureChanged)
    Q_PROPERTY(bool captureHasCandidate READ captureHasCandidate NOTIFY captureChanged)
    Q_PROPERTY(bool captureCanApply READ captureCanApply NOTIFY captureChanged)
    Q_PROPERTY(bool captureCanSwap READ captureCanSwap NOTIFY captureChanged)
    Q_PROPERTY(QVariantList captureConflicts READ captureConflicts NOTIFY captureChanged)
    Q_PROPERTY(QString captureMessage READ captureMessage NOTIFY captureChanged)
    Q_PROPERTY(bool captureCreating READ captureCreating NOTIFY captureChanged)
    Q_PROPERTY(bool creating READ creating NOTIFY creatingChanged)
    Q_PROPERTY(QString createChord READ createChord NOTIFY createChanged)
    Q_PROPERTY(QString createDescription READ createDescription WRITE setCreateDescription
               NOTIFY createChanged)
    Q_PROPERTY(QString createCommand READ createCommand WRITE setCreateCommand NOTIFY createChanged)
    Q_PROPERTY(QString createMessage READ createMessage NOTIFY createChanged)
    Q_PROPERTY(bool createCanApply READ createCanApply NOTIFY createChanged)
    Q_PROPERTY(bool canUndo READ canUndo NOTIFY undoChanged)
    Q_PROPERTY(bool canRedo READ canRedo NOTIFY undoChanged)

public:
    explicit Backend(QObject *parent = nullptr);
    ~Backend() override;

    QVariantList bindings() const { return m_bindingsCache; }
    int totalCount() const { return m_totalCount; }
    int count() const { return m_visible.size(); }
    int conflictCount() const { return m_conflictCount; }
    QString filter() const { return m_filter; }
    bool conflictsOnly() const { return m_conflictsOnly; }
    QString error() const { return m_error; }
    QString warning() const { return m_warning; }
    QString status() const { return m_status; }
    QString configPath() const;
    bool capturing() const { return m_capturing; }
    QString captureTitle() const { return m_captureTitle; }
    QString captureCurrent() const { return m_captureCurrent; }
    QString captureCandidate() const { return m_captureCandidate; }
    bool captureHasCandidate() const { return m_captureHasCandidate; }
    bool captureCanApply() const { return m_captureCanApply; }
    bool captureCanSwap() const { return m_captureCanSwap; }
    QVariantList captureConflicts() const { return m_captureConflicts; }
    QString captureMessage() const { return m_captureMessage; }
    bool captureCreating() const { return m_captureCreating; }
    bool creating() const { return m_creating; }
    QString createChord() const { return m_createChord; }
    QString createDescription() const { return m_createDescription; }
    QString createCommand() const { return m_createCommand; }
    QString createMessage() const { return m_createMessage; }
    bool createCanApply() const { return m_createCanApply; }
    bool canUndo() const { return !m_undo.isEmpty(); }
    bool canRedo() const { return !m_redo.isEmpty(); }

    Q_INVOKABLE void refresh();
    Q_INVOKABLE void setFilter(const QString &filter);
    Q_INVOKABLE void setConflictsOnly(bool only);
    Q_INVOKABLE void beginCapture(int row);
    Q_INVOKABLE bool captureKey(int key, int modifiers, const QString &text, int nativeScanCode);
    Q_INVOKABLE void cancelCapture();
    Q_INVOKABLE void applyCapture();
    Q_INVOKABLE void swapCapture();
    Q_INVOKABLE void deleteShortcut(int row);
    Q_INVOKABLE void beginCreate();
    Q_INVOKABLE void beginCreateCapture();
    Q_INVOKABLE void cancelCreate();
    Q_INVOKABLE void createShortcut();

    void setCreateDescription(const QString &description);
    void setCreateCommand(const QString &command);
    Q_INVOKABLE void undo();
    Q_INVOKABLE void redo();

    // Test and screenshot seams. They take every path and process explicitly
    // so the backend can run offscreen without Hyprland.
    void setPaths(const QString &configPath, const QString &hyprctl, const QString &lua);
    void setDemo(bool demo) { m_demo = demo; }

    static QList<ScanRecord> parseScan(const QByteArray &data, QString *error = nullptr);
    static QList<Shortcut> mergeBindings(const QJsonArray &live, const QList<ScanRecord> &scan,
                                         const QList<OverrideEntry> &overrides, const KeyMap &keys,
                                         QString *warning = nullptr);
    static QList<OverrideEntry> parseManagedBlock(const QString &text, QString *error = nullptr);
    static QString renderManagedBlock(const QList<OverrideEntry> &entries);
    static QString updateManagedBlock(const QString &text, const QList<OverrideEntry> &entries,
                                      QString *error = nullptr);
    static QString reasonText(const QString &code);
    static CapturedChord captureChord(int key, int modifiers, const QString &text,
                                      int nativeScanCode, const KeyMap &keys);
    static QString luaQuote(const QString &value);

signals:
    void bindingsChanged();
    void countsChanged();
    void filterChanged();
    void errorChanged();
    void warningChanged();
    void statusChanged();
    void configPathChanged();
    void capturingChanged();
    void captureChanged();
    void creatingChanged();
    void createChanged();
    void undoChanged();
    void selectionRequested(const QString &description, const QString &chord);

private:
    struct ExpectedBind {
        QString description;
        QString newChordKey;
        QString oldChordKey;
        bool absent = false;
    };
    struct Snapshot {
        QByteArray before;
        QByteArray after;
        QString description;
    };

    void load();
    bool loadDemo();
    void loadBindingCatalog();
    QString translatedTitle(const QString &description) const;
    void applyBindingTranslations();
    void buildVisible();
    void rebuildFromState();
    void watchConfig();
    void setError(const QString &error);
    void setWarning(const QString &warning);
    void setStatus(const QString &status);
    void clearStatus();
    void setCaptureMessage(const QString &message);
    void setCreateMessage(const QString &message);
    void updateCreateState();
    void clearCreateFields();
    Shortcut *shortcutAt(int liveIndex);
    const Shortcut *shortcutAt(int liveIndex) const;
    void updateCaptureConflicts(const CapturedChord &chord);
    void finishCapture();
    bool commitText(const QString &oldText, const QString &newText,
                    const QList<ExpectedBind> &expected, QString *error);
    bool reloadHyprland(QString *error);
    bool verifyBindings(const QList<ExpectedBind> &expected, QString *error);
    QByteArray run(const QString &program, const QStringList &arguments, int timeout,
                   bool *ok, QByteArray *standardError = nullptr) const;
    QString makeBindLine(const QString &writeChord, const Shortcut &shortcut) const;
    void pushSnapshot(const QByteArray &before, const QByteArray &after, const QString &description);
    void setPendingSelection(const QString &description, const QString &chord);
    void emitPendingSelection();
    QString readConfig(QString *error) const;
    bool writeConfig(const QString &path, const QByteArray &data, QString *error) const;
    bool backupConfig(const QByteArray &contents, QString *error) const;
    void pruneBackups() const;

    QString m_configPath;
    QString m_stateDir;
    QString m_hyprctl;
    QString m_lua;
    QString m_layout;
    QString m_variant;
    QString m_languageFile;
    QString m_bindingLanguage;
    QHash<QString, QString> m_bindingCatalog;
    KeyMap m_keys;

    QList<Shortcut> m_all;
    QList<int> m_listed;
    QList<int> m_visible;
    QVariantList m_bindingsCache;
    QList<OverrideEntry> m_overrides;
    QString m_blockError;
    int m_totalCount = 0;
    int m_conflictCount = 0;

    QString m_filter;
    bool m_conflictsOnly = false;
    QString m_error;
    QString m_warning;
    QString m_status;
    bool m_demo = false;
    bool m_writing = false;
    bool m_refreshPending = false;

    bool m_capturing = false;
    int m_captureLiveIndex = -1;
    QString m_captureTitle;
    QString m_captureCurrent;
    QString m_captureCandidate;
    QString m_captureWrite;
    QString m_captureKey;
    QString m_captureDisplay;
    bool m_captureHasCandidate = false;
    bool m_captureCanApply = false;
    bool m_captureCanSwap = false;
    QVariantList m_captureConflicts;
    QString m_captureMessage;
    int m_captureTargetLiveIndex = -1;
    bool m_captureCreating = false;

    bool m_creating = false;
    QString m_createChord;
    QString m_createWrite;
    QString m_createChordKey;
    QString m_createDescription;
    QString m_createCommand;
    QString m_createMessage;
    bool m_createCanApply = false;

    QList<Snapshot> m_undo;
    QList<Snapshot> m_redo;
    QString m_pendingDescription;
    QString m_pendingChord;
    bool m_hasPendingSelection = false;

    QFileSystemWatcher m_watcher;
    QTimer m_watchDebounce;
    QTimer m_statusTimer;
};

#include <QDir>
#include <QFile>
#include <QJsonArray>
#include <QJsonObject>
#include <QTemporaryDir>
#include <QtTest>

#include "backend.h"
#include "theme.h"
#include "translator.h"

namespace {

QJsonObject liveBind(int modmask, const QString &key, const QString &description,
                     const QString &dispatcher = "__lua", const QString &arg = {})
{
    QJsonObject object;
    object["modmask"] = modmask;
    object["key"] = key;
    object["description"] = description;
    object["dispatcher"] = dispatcher;
    object["arg"] = arg;
    return object;
}

ScanRecord scanRecord(int modmask, const QString &key, const QString &description,
                      const QString &kind, const QString &action, const QString &rawKeys,
                      const QString &options = {})
{
    ScanRecord record;
    record.modmask = modmask;
    record.key = key;
    record.description = description;
    record.kind = kind;
    record.action = action;
    record.rawKeys = rawKeys;
    record.options = options;
    return record;
}

const Shortcut *findShortcut(const QList<Shortcut> &all, const QString &description)
{
    for (const Shortcut &shortcut : all)
        if (shortcut.description == description)
            return &shortcut;
    return nullptr;
}

OverrideEntry entry(const QString &base, const QString &description, const QString &chord,
                    const QString &bindLine)
{
    OverrideEntry result;
    result.baseRaw = base;
    result.baseDisplay = base;
    result.description = description;
    result.chord = chord;
    result.bindLine = bindLine;
    return result;
}

OverrideEntry createdEntry(const QString &description, const QString &chord,
                           const QString &bindLine)
{
    OverrideEntry result = entry({}, description, chord, bindLine);
    result.created = true;
    return result;
}

OverrideEntry removedEntry(const QString &base, const QString &description,
                           const QString &chord)
{
    OverrideEntry result = entry(base, description, chord, {});
    result.removed = true;
    return result;
}

} // namespace

class KeybindsTests : public QObject {
    Q_OBJECT

private slots:
    void themeFallsBack()
    {
        QTemporaryDir dir;
        Theme theme(dir.path());
        QCOMPARE(theme.accent(), QString("#FFD60A"));
        QCOMPARE(theme.accentForeground(), QString("black"));
    }

    void themeReadsAccent()
    {
        QTemporaryDir dir;
        QDir(dir.path()).mkpath("theme");
        QFile colors(dir.path() + "/theme/colors.toml");
        QVERIFY(colors.open(QIODevice::WriteOnly));
        colors.write("accent = \"#112233\"\n");
        colors.close();

        Theme theme(dir.path());
        QCOMPARE(theme.accent(), QString("#112233"));
        QCOMPARE(theme.accentForeground(), QString("white"));
    }

    void translatorFallsBackToEnglish()
    {
        QTemporaryDir dir;
        Translator translator(dir.path() + "/language", dir.path());
        QCOMPARE(translator.language(), QString("en"));
        QVERIFY(translator.translate("Main", "Save").isNull());
    }

    void translatorFollowsTheLanguageFile()
    {
        QTemporaryDir dir;
        write(dir.path() + "/language", "pt-BR\n");
        write(dir.path() + "/pt.json", R"({"Save": "Guardar", "Open": "Abrir"})");
        write(dir.path() + "/pt-BR.json", R"({"Save": "Salvar"})");

        Translator translator(dir.path() + "/language", dir.path());
        QCOMPARE(translator.language(), QString("pt-BR"));
        QCOMPARE(translator.translate("Main", "Save"), QString("Salvar"));
        QCOMPARE(translator.translate("Main", "Open"), QString("Abrir"));
        QVERIFY(translator.translate("Main", "Quit").isNull());
    }

    void translatorPicksPluralForms()
    {
        QTemporaryDir dir;
        write(dir.path() + "/language", "ru\n");
        write(dir.path() + "/en.json", R"({"%n clips": {"one": "%n clip", "other": "%n clips"}})");
        write(dir.path() + "/ru.json", R"({"%n clips": {"one": "%n клип", "few": "%n клипа", "many": "%n клипов", "other": "%n клипа"}})");

        Translator translator(dir.path() + "/language", dir.path());
        QCOMPARE(translator.translate("Main", "%n clips", nullptr, 21), QString("%n клип"));
        QCOMPARE(translator.translate("Main", "%n clips", nullptr, 22), QString("%n клипа"));
        QCOMPARE(translator.translate("Main", "%n clips", nullptr, 25), QString("%n клипов"));
        QCOMPARE(Translator::pluralCategory("ar", 11), QString("many"));
        QCOMPARE(Translator::pluralCategory("ja", 1), QString("other"));
    }

    void keyMapResolvesCodesAndAliases()
    {
        const KeyMap keys = KeyMap::fallback();
        QCOMPARE(keys.canonical("code:10"), QString("1"));
        QCOMPARE(keys.display("code:10"), QString("1"));
        QCOMPARE(keys.bindName("code:10"), QString("1"));
        QCOMPARE(keys.canonical("ESCAPE"), QString("escape"));
        QCOMPARE(keys.canonical("Esc"), QString("escape"));
        QCOMPARE(keys.canonical("Return"), QString("return"));
        QCOMPARE(keys.display("comma"), QString("COMMA"));
        QCOMPARE(keys.bindName("comma"), QString("comma"));
    }

    void scanParsesEscapedRecords()
    {
        QByteArray data;
        data += "64";
        data += char(0x1f);
        data += "RETURN";
        data += char(0x1f);
        data += "Terminal";
        data += char(0x1f);
        data += "exec";
        data += char(0x1f);
        data += "omarchy-launch-terminal";
        data += char(0x1f);
        data += "SUPER + RETURN";
        data += char(0x1f);
        data += "{ locked = true }";
        data += "\nnot a record\n";

        QString error;
        const auto records = Backend::parseScan(data, &error);
        QVERIFY2(error.isEmpty(), qPrintable(error));
        QCOMPARE(records.size(), 1);
        QCOMPARE(records.first().modmask, 64);
        QCOMPARE(records.first().key, QString("RETURN"));
        QCOMPARE(records.first().description, QString("Terminal"));
        QCOMPARE(records.first().kind, QString("exec"));
        QCOMPARE(records.first().action, QString("omarchy-launch-terminal"));
        QCOMPARE(records.first().rawKeys, QString("SUPER + RETURN"));
        QCOMPARE(records.first().options, QString("{ locked = true }"));
    }

    void scanRejectsNoise()
    {
        QString error;
        const auto records = Backend::parseScan("hello\n", &error);
        QVERIFY(records.isEmpty());
        QVERIFY(!error.isEmpty());
    }

    void mergeFindsConflictsAndReadOnlyReasons()
    {
        QJsonArray live;
        live.append(liveBind(64, "RETURN", "Terminal"));
        live.append(liveBind(64, "T", "Toggle window floating/tiling"));
        live.append(liveBind(64, "P", "Screenshot"));
        live.append(liveBind(64, "P", "Color picker"));
        QJsonObject workspace = liveBind(64, "", "Switch to workspace 1");
        workspace["keycode"] = 0;
        live.append(workspace);

        QJsonObject holdPress = liveBind(8, "Alt_R", "Start dictation");
        QJsonObject holdRelease = liveBind(8, "Alt_R", "Stop dictation");
        holdRelease["release"] = true;
        holdRelease["non_consuming"] = true;
        live.append(holdPress);
        live.append(holdRelease);

        QJsonObject passThrough = liveBind(0, "Super_L", "");
        passThrough["non_consuming"] = true;
        live.append(passThrough);

        QJsonObject mouse = liveBind(64, "mouse:272", "Move window");
        mouse["mouse"] = true;
        live.append(mouse);

        QList<ScanRecord> scan;
        scan << scanRecord(64, "RETURN", "Terminal", "exec", "omarchy-launch-terminal",
                           "SUPER + RETURN")
             << scanRecord(64, "T", "Toggle window floating/tiling", "lua",
                           "hl.dsp.window.float()", "SUPER + T")
             << scanRecord(64, "P", "Screenshot", "exec", "omarchy-capture-screenshot", "SUPER + P")
             << scanRecord(64, "P", "Color picker", "exec", "hyprpicker -a", "SUPER + P")
             << scanRecord(64, "code:10", "Switch to workspace 1", "lua",
                           "hl.dsp.workspace({ workspace = 1 })", "SUPER + code:10")
             << scanRecord(8, "Alt_R", "Start dictation", "exec", "omarchy-dictation start",
                           "ALT + Alt_R")
             << scanRecord(8, "Alt_R", "Stop dictation", "exec", "omarchy-dictation stop",
                           "ALT + Alt_R", "{ non_consuming = true, release = true }")
             << scanRecord(0, "Super_L", "", "exec", "ignored", "Super_L");

        QString warning;
        const auto all = Backend::mergeBindings(live, scan, {}, KeyMap::fallback(), &warning);
        QVERIFY2(warning.isEmpty(), qPrintable(warning));
        QCOMPARE(all.size(), 8);

        const Shortcut *terminal = findShortcut(all, "Terminal");
        QVERIFY(terminal);
        QCOMPARE(terminal->chord, QString("SUPER + RETURN"));
        QVERIFY(terminal->editable);
        QVERIFY(terminal->listed);
        QCOMPARE(terminal->reasonCode, QString());

        const Shortcut *screenshot = findShortcut(all, "Screenshot");
        QVERIFY(screenshot);
        QVERIFY(screenshot->conflict);
        QCOMPARE(screenshot->conflictCount, 2);
        QVERIFY(!screenshot->editable);
        QCOMPARE(screenshot->reasonCode, QString("shared"));
        QCOMPARE(screenshot->sharedWith.size(), 1);
        QCOMPARE(screenshot->sharedWith.first().toMap().value("description").toString(),
                 QString("Color picker"));

        const Shortcut *workspaceShortcut = findShortcut(all, "Switch to workspace 1");
        QVERIFY(workspaceShortcut);
        QCOMPARE(workspaceShortcut->key, QString("1"));
        QCOMPARE(workspaceShortcut->chord, QString("SUPER + 1"));
        QVERIFY(workspaceShortcut->editable);

        const Shortcut *press = findShortcut(all, "Start dictation");
        QVERIFY(press);
        QCOMPARE(press->reasonCode, QString("hold"));
        QVERIFY(!press->editable);
        QVERIFY(press->listed);

        const Shortcut *release = findShortcut(all, "Stop dictation");
        QVERIFY(release);
        QVERIFY(!release->listed);

        const Shortcut *pass = findShortcut(all, "");
        QVERIFY(pass);
        QCOMPARE(pass->reasonCode, QString("pass"));
        QVERIFY(!pass->listed);
    }

    void captureBuildsChords()
    {
        const KeyMap keys = KeyMap::fallback();

        const CapturedChord letter = Backend::captureChord(Qt::Key_T, Qt::MetaModifier, "t", 0, keys);
        QVERIFY(letter.ok);
        QCOMPARE(letter.display, QString("SUPER + T"));
        QCOMPARE(letter.write, QString("SUPER + T"));
        QCOMPARE(letter.key, QString("t"));

        const CapturedChord enter = Backend::captureChord(
            Qt::Key_Return, Qt::MetaModifier | Qt::ShiftModifier, "\r", 0, keys);
        QVERIFY(enter.ok);
        QCOMPARE(enter.display, QString("SUPER + SHIFT + RETURN"));
        QCOMPARE(enter.write, QString("SUPER + SHIFT + RETURN"));

        const CapturedChord comma = Backend::captureChord(Qt::Key_Comma, Qt::MetaModifier, ",", 0, keys);
        QVERIFY(comma.ok);
        QCOMPARE(comma.display, QString("SUPER + COMMA"));
        QCOMPARE(comma.write, QString("SUPER + comma"));

        const CapturedChord minus = Backend::captureChord(Qt::Key_unknown, Qt::MetaModifier, "", 20, keys);
        QVERIFY(minus.ok);
        QCOMPARE(minus.display, QString("SUPER + MINUS"));
        QCOMPARE(minus.write, QString("SUPER + minus"));

        const CapturedChord modifier = Backend::captureChord(Qt::Key_Shift, Qt::ShiftModifier, "", 0, keys);
        QVERIFY(!modifier.ok);
    }

    void managedBlockRoundTrips()
    {
        const QList<OverrideEntry> entries = {
            entry("SUPER + RETURN", "Terminal", "SUPER + T",
                  R"(o.bind("SUPER + T", "Terminal", "omarchy-launch-terminal"))"),
            entry("SUPER + T", "Toggle window floating/tiling", "SUPER + RETURN",
                  R"(o.bind("SUPER + RETURN", "Toggle window floating/tiling", hl.dsp.window.float()))"),
        };

        const QString block = Backend::renderManagedBlock(entries);
        QVERIFY(block.startsWith("-- BEGIN keybinds"));
        QVERIFY(block.contains("hl.unbind(\"SUPER + RETURN\")"));
        const int firstUnbind = block.indexOf("hl.unbind(");
        const int firstBind = block.indexOf("o.bind(");
        QVERIFY(firstUnbind >= 0);
        QVERIFY(firstBind > firstUnbind);
        QVERIFY(block.lastIndexOf("hl.unbind(") < firstBind);

        QString error;
        const auto parsed = Backend::parseManagedBlock(block, &error);
        QVERIFY2(error.isEmpty(), qPrintable(error));
        QCOMPARE(parsed.size(), 2);
        QCOMPARE(parsed.first().baseRaw, QString("SUPER + RETURN"));
        QCOMPARE(parsed.first().chord, QString("SUPER + T"));
        QCOMPARE(parsed.at(1).description, QString("Toggle window floating/tiling"));
    }

    void managedBlockWritesNewShortcuts()
    {
        const QList<OverrideEntry> entries = {
            createdEntry("SSH", "SUPER + SHIFT + R",
                         R"(o.bind("SUPER + SHIFT + R", "SSH", "alacritty -e ssh server"))"),
        };

        const QString block = Backend::renderManagedBlock(entries);
        QVERIFY(block.startsWith("-- BEGIN keybinds"));
        QVERIFY(!block.contains("hl.unbind("));
        QVERIFY(block.contains("\"created\":true"));
        QVERIFY(block.contains(R"(o.bind("SUPER + SHIFT + R", "SSH", "alacritty -e ssh server"))"));

        QString error;
        const auto parsed = Backend::parseManagedBlock(block, &error);
        QVERIFY2(error.isEmpty(), qPrintable(error));
        QCOMPARE(parsed.size(), 1);
        QVERIFY(parsed.first().created);
        QVERIFY(parsed.first().baseRaw.isEmpty());
        QCOMPARE(parsed.first().description, QString("SSH"));
        QCOMPARE(parsed.first().chord, QString("SUPER + SHIFT + R"));

        const QString original = "-- my bindings\no.bind(\"SUPER + X\", \"Mine\", \"true\")\n";
        const QString withBlock = Backend::updateManagedBlock(original, entries, &error);
        QVERIFY2(error.isEmpty(), qPrintable(error));
        QVERIFY(withBlock.startsWith(original));
        QVERIFY(withBlock.contains("-- BEGIN keybinds"));

        const QString restored = Backend::updateManagedBlock(withBlock, {}, &error);
        QVERIFY2(error.isEmpty(), qPrintable(error));
        QVERIFY(!restored.contains("-- BEGIN keybinds"));
        QCOMPARE(restored, original);
    }

    void mergeMarksNewShortcutsEditable()
    {
        QJsonArray live;
        live.append(liveBind(65, "R", "SSH", "exec", "alacritty -e ssh server"));

        QList<ScanRecord> scan;
        scan << scanRecord(65, "R", "SSH", "exec", "alacritty -e ssh server",
                           "SUPER + SHIFT + R");

        const QList<OverrideEntry> overrides = {
            createdEntry("SSH", "SUPER + SHIFT + R",
                         R"(o.bind("SUPER + SHIFT + R", "SSH", "alacritty -e ssh server"))"),
        };

        QString warning;
        const auto all = Backend::mergeBindings(live, scan, overrides, KeyMap::fallback(), &warning);
        QVERIFY2(warning.isEmpty(), qPrintable(warning));
        const Shortcut *ssh = findShortcut(all, "SSH");
        QVERIFY(ssh);
        QVERIFY(ssh->created);
        QVERIFY(ssh->overridden);
        QVERIFY(ssh->editable);
        QVERIFY(ssh->listed);
        QCOMPARE(ssh->baseRaw, QString());
        QCOMPARE(ssh->baseDisplay, QString());
        QCOMPARE(ssh->chord, QString("SUPER + SHIFT + R"));
        QCOMPARE(ssh->currentWriteKeys, QString("SUPER + SHIFT + R"));
    }

    void managedBlockKeepsUserContent()
    {
        const QString original = "-- my bindings\no.bind(\"SUPER + X\", \"Mine\", \"true\")\n";
        const QList<OverrideEntry> entries = {
            entry("SUPER + RETURN", "Terminal", "SUPER + T",
                  R"(o.bind("SUPER + T", "Terminal", "omarchy-launch-terminal"))"),
        };
        QString error;
        const QString withBlock = Backend::updateManagedBlock(original, entries, &error);
        QVERIFY2(error.isEmpty(), qPrintable(error));
        QVERIFY(withBlock.startsWith(original));
        QVERIFY(withBlock.contains("-- BEGIN keybinds"));

        const QString restored = Backend::updateManagedBlock(withBlock, {}, &error);
        QVERIFY2(error.isEmpty(), qPrintable(error));
        QVERIFY(!restored.contains("-- BEGIN keybinds"));
        QVERIFY(restored.contains("-- my bindings"));
        QVERIFY(restored.contains("o.bind(\"SUPER + X\""));

        const QString contentAfter = withBlock + "\nafterward\n";
        const QString preserved = Backend::updateManagedBlock(contentAfter, entries, &error);
        QVERIFY2(error.isEmpty(), qPrintable(error));
        QVERIFY(preserved.contains("afterward"));
    }

    void managedBlockWritesRemovedShortcuts()
    {
        const QList<OverrideEntry> entries = {
            removedEntry("SUPER + F", "Change wallpaper", "SUPER + F"),
        };

        const QString block = Backend::renderManagedBlock(entries);
        QVERIFY(block.startsWith("-- BEGIN keybinds"));
        QVERIFY(block.contains("hl.unbind(\"SUPER + F\")"));
        QVERIFY(block.contains("\"removed\":true"));
        QVERIFY(!block.contains("o.bind("));

        QString error;
        const auto parsed = Backend::parseManagedBlock(block, &error);
        QVERIFY2(error.isEmpty(), qPrintable(error));
        QCOMPARE(parsed.size(), 1);
        QVERIFY(parsed.first().removed);
        QVERIFY(!parsed.first().created);
        QCOMPARE(parsed.first().baseRaw, QString("SUPER + F"));
        QCOMPARE(parsed.first().description, QString("Change wallpaper"));
        QVERIFY(parsed.first().bindLine.isEmpty());

        const QString original = "-- my bindings\no.bind(\"SUPER + F\", \"Change wallpaper\", \"true\")\n";
        const QString withBlock = Backend::updateManagedBlock(original, entries, &error);
        QVERIFY2(error.isEmpty(), qPrintable(error));
        QVERIFY(withBlock.startsWith(original));
        QVERIFY(withBlock.contains("hl.unbind(\"SUPER + F\")"));

        const QString restored = Backend::updateManagedBlock(withBlock, {}, &error);
        QVERIFY2(error.isEmpty(), qPrintable(error));
        QCOMPARE(restored, original);
    }

    void removedChordCanBeReused()
    {
        const QList<OverrideEntry> entries = {
            removedEntry("SUPER + F", "Change wallpaper", "SUPER + F"),
            createdEntry("New action", "SUPER + F",
                         R"(o.bind("SUPER + F", "New action", "true"))"),
        };

        const QString block = Backend::renderManagedBlock(entries);
        QVERIFY(!block.isEmpty());
        QCOMPARE(block.count("hl.unbind(\"SUPER + F\")"), 1);

        QString error;
        const auto parsed = Backend::parseManagedBlock(block, &error);
        QVERIFY2(error.isEmpty(), qPrintable(error));
        QCOMPARE(parsed.size(), 2);
        QVERIFY(parsed.at(0).removed);
        QVERIFY(parsed.at(1).created);
        QCOMPARE(parsed.at(1).chord, QString("SUPER + F"));
    }

    void mergeIgnoresRemovedEntries()
    {
        QJsonArray live;
        live.append(liveBind(64, "RETURN", "Terminal"));

        QList<ScanRecord> scan;
        scan << scanRecord(64, "RETURN", "Terminal", "exec", "omarchy-launch-terminal",
                           "SUPER + RETURN");

        const QList<OverrideEntry> overrides = {
            removedEntry("SUPER + F", "Change wallpaper", "SUPER + F"),
        };

        QString warning;
        const auto all = Backend::mergeBindings(live, scan, overrides, KeyMap::fallback(), &warning);
        QVERIFY2(warning.isEmpty(), qPrintable(warning));
        QCOMPARE(all.size(), 1);
        QVERIFY(findShortcut(all, "Terminal"));
        QVERIFY(!findShortcut(all, "Change wallpaper"));
    }

    void mergeKeepsSwappedShortcutsEditable()
    {
        QJsonArray live;
        live.append(liveBind(64, "SPACE", "Background switcher"));
        live.append(liveBind(68, "SPACE", "Omarchy menu"));

        QList<ScanRecord> scan;
        scan << scanRecord(64, "SPACE", "Background switcher", "lua",
                           "hl.dsp.global(\"omarchy:menu.background\")", "SUPER + SPACE")
             << scanRecord(68, "SPACE", "Omarchy menu", "lua",
                           "hl.dsp.global(\"omarchy:menu.root\")", "SUPER + CTRL + SPACE");

        const QList<OverrideEntry> overrides = {
            entry("SUPER + SPACE", "Omarchy menu", "SUPER + CTRL + SPACE",
                  R"(o.bind("SUPER + CTRL + SPACE", "Omarchy menu", hl.dsp.global("omarchy:menu.root")))"),
            entry("SUPER + CTRL + SPACE", "Background switcher", "SUPER + SPACE",
                  R"(o.bind("SUPER + SPACE", "Background switcher", hl.dsp.global("omarchy:menu.background")))"),
        };

        QString warning;
        const auto all = Backend::mergeBindings(live, scan, overrides, KeyMap::fallback(), &warning);
        QVERIFY2(warning.isEmpty(), qPrintable(warning));
        QCOMPARE(all.size(), 2);

        const Shortcut *menu = findShortcut(all, "Omarchy menu");
        QVERIFY(menu);
        QCOMPARE(menu->reasonCode, QString());
        QVERIFY(menu->editable);

        const Shortcut *background = findShortcut(all, "Background switcher");
        QVERIFY(background);
        QCOMPARE(background->reasonCode, QString());
        QVERIFY(background->editable);
    }

    void mergeBlocksMoveOntoUnmanagedChord()
    {
        QJsonArray live;
        live.append(liveBind(64, "G", "Moved"));
        live.append(liveBind(64, "F", "Plain"));

        QList<ScanRecord> scan;
        scan << scanRecord(64, "G", "Moved", "exec", "true", "SUPER + G")
             << scanRecord(64, "F", "Moved", "exec", "true", "SUPER + F")
             << scanRecord(64, "F", "Plain", "exec", "true", "SUPER + F");

        const QList<OverrideEntry> overrides = {
            entry("SUPER + F", "Moved", "SUPER + G", R"(o.bind("SUPER + G", "Moved", "true"))"),
        };

        QString warning;
        const auto all = Backend::mergeBindings(live, scan, overrides, KeyMap::fallback(), &warning);
        QVERIFY2(warning.isEmpty(), qPrintable(warning));

        const Shortcut *moved = findShortcut(all, "Moved");
        QVERIFY(moved);
        QCOMPARE(moved->reasonCode, QString("shared"));
        QVERIFY(!moved->editable);
    }

    void managedBlockRejectsBrokenMarkers()
    {
        const QString broken = "x\n-- BEGIN keybinds\nhl.unbind(\"SUPER + X\")\n";
        QString error;
        const auto parsed = Backend::parseManagedBlock(broken, &error);
        QVERIFY(parsed.isEmpty());
        QVERIFY(!error.isEmpty());

        error.clear();
        const QString updated = Backend::updateManagedBlock(broken, {}, &error);
        QVERIFY(updated.isEmpty());
        QVERIFY(!error.isEmpty());
    }

    void luaQuoteEscapes()
    {
        QCOMPARE(Backend::luaQuote("Terminal"), QString("\"Terminal\""));
        QCOMPARE(Backend::luaQuote("a\"b\\c\n"), QString("\"a\\\"b\\\\c\\n\""));
    }

private:
    static void write(const QString &path, const QByteArray &contents)
    {
        QFile file(path);
        QVERIFY(file.open(QIODevice::WriteOnly));
        file.write(contents);
    }
};

QTEST_MAIN(KeybindsTests)
#include "keybinds_tests.moc"

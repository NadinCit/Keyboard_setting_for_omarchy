#include "backend.h"

#include "translator.h"

#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonParseError>
#include <QLocale>
#include <QProcess>
#include <QSaveFile>
#include <QSet>
#include <QStandardPaths>
#include <QThread>

#include <algorithm>
#include <cstring>

#include <xkbcommon/xkbcommon.h>

namespace {

const char kScanScript[] = R"LUA(
-- Reads the live Omarchy/Hyprland Lua config with a stub and prints one record
-- per bind, including the exact source keys and the action behind a Lua
-- function. This follows omarchy-menu-keybindings (MIT, Omarchy).
local modifiers = {
  SHIFT = 1, CAPS = 2, CTRL = 4, CONTROL = 4, ALT = 8,
  MOD2 = 16, MOD3 = 32, SUPER = 64, WIN = 64, LOGO = 64, MOD4 = 64, MOD5 = 128,
}

local function split_keys(keys)
  local modmask = 0
  local key = ""

  for part in string.gmatch(tostring(keys or ""), "[^+]+") do
    local value = part:gsub("^%s+", ""):gsub("%s+$", "")
    local modifier = modifiers[string.upper(value)]

    if modifier then
      modmask = modmask + modifier
    else
      key = value
    end
  end

  return modmask, key
end

local function lua_literal(value)
  local value_type = type(value)

  if value_type == "string" then
    return string.format("%q", value)
  elseif value_type == "number" or value_type == "boolean" then
    return tostring(value)
  elseif value_type == "table" then
    local parts = {}
    local keys = {}
    local array_length = #value

    for index = 1, array_length do
      parts[#parts + 1] = lua_literal(value[index])
    end

    for key in pairs(value) do
      if not (type(key) == "number" and key >= 1 and key <= array_length and math.floor(key) == key) then
        keys[#keys + 1] = key
      end
    end

    table.sort(keys, function(left, right)
      return tostring(left) < tostring(right)
    end)

    for _, key in ipairs(keys) do
      local key_prefix
      if type(key) == "string" and key:match("^[%a_][%w_]*$") then
        key_prefix = key .. " = "
      else
        key_prefix = "[" .. lua_literal(key) .. "] = "
      end

      parts[#parts + 1] = key_prefix .. lua_literal(value[key])
    end

    return "{ " .. table.concat(parts, ", ") .. " }"
  elseif value_type == "nil" then
    return "nil"
  else
    return "nil"
  end
end

local function call_expression(path, ...)
  local args = {}

  for index = 1, select("#", ...) do
    args[index] = lua_literal(select(index, ...))
  end

  return path .. "(" .. table.concat(args, ", ") .. ")"
end

local function dispatcher(kind, arg, expr)
  return {
    __omarchy_dispatcher = true,
    kind = kind or "",
    arg = arg or "",
    expr = expr or "",
  }
end

local function dsp_proxy(path)
  return setmetatable({ path = path }, {
    __index = function(self, key)
      return dsp_proxy(self.path .. "." .. tostring(key))
    end,
    __call = function(self, ...)
      local first_arg = ...
      local expr = call_expression(self.path, ...)

      if self.path == "hl.dsp.exec_cmd" and type(first_arg) == "string" then
        return dispatcher("exec", first_arg, expr)
      end

      return dispatcher("lua", expr, expr)
    end,
  })
end

-- Stand-in for every Hyprland value the config reads while we only want its
-- binds. It has to be safe for the loops and comparisons user configs run at
-- load time: ipairs over it yields nothing, and comparisons, arithmetic, and
-- concatenation degrade to harmless values instead of aborting the scan.
local noop
noop = setmetatable({}, {
  __index = function(_, key)
    if type(key) == "number" and key ~= 1 and key ~= 0 then
      return nil
    end

    return noop
  end,
  __call = function()
    return noop
  end,
  __len = function()
    return 0
  end,
  __lt = function()
    return false
  end,
  __le = function()
    return false
  end,
  __unm = function()
    return 0
  end,
  __add = function()
    return 0
  end,
  __sub = function()
    return 0
  end,
  __mul = function()
    return 0
  end,
  __div = function()
    return 0
  end,
  __mod = function()
    return 0
  end,
  __idiv = function()
    return 0
  end,
  __pow = function()
    return 0
  end,
  __concat = function(left, right)
    if rawequal(left, noop) then
      return tostring(right)
    end

    return tostring(left)
  end,
  __tostring = function()
    return ""
  end,
})

local raw_ipairs = ipairs
function ipairs(list)
  if rawequal(list, noop) then
    return function() end, list, 0
  end

  return raw_ipairs(list)
end

local function escape(value)
  local text = tostring(value or "")
  text = text:gsub("\\", "\\\\")
  text = text:gsub("\t", "\\t")
  text = text:gsub("\n", "\\n")
  text = text:gsub("\r", "\\r")
  return text
end

hl = setmetatable({
  dsp = dsp_proxy("hl.dsp"),
  bind = function(keys, bind_dispatcher, opts)
    opts = opts or {}

    local modmask, key = split_keys(keys)
    local kind = ""
    local arg = ""

    if type(bind_dispatcher) == "table" and bind_dispatcher.__omarchy_dispatcher then
      kind = bind_dispatcher.kind or ""
      arg = bind_dispatcher.arg or bind_dispatcher.expr or ""
    elseif type(bind_dispatcher) == "string" and bind_dispatcher ~= "" then
      kind = "exec"
      arg = bind_dispatcher
    elseif o and o.bind_commands and o.bind_commands[bind_dispatcher] then
      kind = "exec"
      arg = o.bind_commands[bind_dispatcher]
    elseif o and o.bind_expressions and o.bind_expressions[bind_dispatcher] then
      kind = "lua"
      arg = o.bind_expressions[bind_dispatcher]
    end

    local options = {}
    for option, value in pairs(opts) do
      if option ~= "description" then
        options[option] = value
      end
    end

    print(table.concat({
      tostring(modmask), escape(key), escape(opts.description), escape(kind), escape(arg),
      escape(keys), escape(lua_literal(options)),
    }, "\31"))

    return noop
  end,
  get_config = function()
    return nil
  end,
}, {
  __index = function()
    return noop
  end,
})

local config = (os.getenv("XDG_CONFIG_HOME") or (os.getenv("HOME") .. "/.config")) .. "/hypr/hyprland.lua"
local file = io.open(config, "r")

if file then
  file:close()
  debug.sethook(function()
    error("instruction limit exceeded")
  end, "", 50000000)
  local ok, err = pcall(dofile, config)
  debug.sethook()
  if not ok and os.getenv("DEBUG") == "1" then
    io.stderr:write("[DEBUG] lua bind scan failed: " .. tostring(err) .. "\n")
  end
end
)LUA";

int modifierMask(const QString &name) {
    const QString upper = name.trimmed().toUpper();
    if (upper == "SHIFT") return 1;
    if (upper == "CAPS") return 2;
    if (upper == "CTRL" || upper == "CONTROL") return 4;
    if (upper == "ALT" || upper == "MOD1") return 8;
    if (upper == "MOD2") return 16;
    if (upper == "MOD3") return 32;
    if (upper == "SUPER" || upper == "WIN" || upper == "LOGO" || upper == "MOD4") return 64;
    if (upper == "MOD5") return 128;
    return 0;
}

QString modifierText(int modmask) {
    QStringList parts;
    if (modmask & 64) parts << "SUPER";
    if (modmask & 1) parts << "SHIFT";
    if (modmask & 4) parts << "CTRL";
    if (modmask & 8) parts << "ALT";
    if (modmask & 2) parts << "CAPS";
    if (modmask & 16) parts << "MOD2";
    if (modmask & 32) parts << "MOD3";
    if (modmask & 128) parts << "MOD5";
    return parts.join(" + ");
}

QString withModifiers(int modmask, const QString &key) {
    const QString mods = modifierText(modmask);
    return mods.isEmpty() ? key : mods + " + " + key;
}

struct ParsedChord {
    int modmask = 0;
    QString key;
    QString displayKey;
    QString rawKey;
    bool ok = false;
};

ParsedChord parseChord(const QString &keys, const KeyMap &map) {
    ParsedChord result;
    const auto parts = keys.split('+');
    for (const QString &part : parts) {
        const QString trimmed = part.trimmed();
        if (trimmed.isEmpty())
            continue;
        if (const int mask = modifierMask(trimmed)) {
            result.modmask |= mask;
            continue;
        }
        result.rawKey = trimmed;
        result.key = map.canonical(trimmed);
        result.displayKey = map.display(trimmed);
    }
    result.ok = !result.key.isEmpty();
    return result;
}

QString unescapeScanField(const QString &value) {
    QString out;
    out.reserve(value.size());
    for (int i = 0; i < value.size(); ++i) {
        const QChar c = value.at(i);
        if (c != '\\' || i + 1 >= value.size()) {
            out.append(c);
            continue;
        }
        const QChar next = value.at(++i);
        if (next == 't') out.append('\t');
        else if (next == 'n') out.append('\n');
        else if (next == 'r') out.append('\r');
        else out.append(next);
    }
    return out;
}

QString firstLuaString(const QString &line) {
    const int open = line.indexOf('(');
    if (open < 0)
        return {};
    int i = open + 1;
    while (i < line.size() && line.at(i).isSpace())
        ++i;
    if (i >= line.size() || line.at(i) != '"')
        return {};
    ++i;
    QString out;
    while (i < line.size()) {
        const QChar c = line.at(i++);
        if (c == '"')
            return out;
        if (c != '\\' || i >= line.size()) {
            out.append(c);
            continue;
        }
        const QChar next = line.at(i++);
        if (next == 'n') out.append('\n');
        else if (next == 't') out.append('\t');
        else if (next == 'r') out.append('\r');
        else out.append(next);
    }
    return {};
}

bool optionIsEmpty(const QString &options) {
    const QString trimmed = options.trimmed();
    return trimmed.isEmpty() || trimmed == "{}" || trimmed == "{ }";
}

QString titleFor(const QString &description, const QString &action, const QString &chord) {
    if (!description.isEmpty())
        return description;
    if (!action.isEmpty())
        return action;
    return chord;
}

QVariantList sharedMaps(const QList<Shortcut> &all, const QList<int> &indices, int self) {
    QVariantList list;
    for (int index : indices) {
        if (index == self)
            continue;
        const Shortcut &other = all.at(index);
        QVariantMap map;
        map["title"] = other.title;
        map["description"] = other.description;
        map["chord"] = other.chord;
        map["action"] = other.action;
        map["editable"] = other.editable;
        map["reason"] = Backend::reasonText(other.reasonCode);
        list.append(map);
    }
    return list;
}

} // namespace

KeyMap KeyMap::fallback() {
    KeyMap map;
    const struct {
        int code;
        const char *name;
    } names[] = {
        {10, "1"}, {11, "2"}, {12, "3"}, {13, "4"}, {14, "5"}, {15, "6"}, {16, "7"},
        {17, "8"}, {18, "9"}, {19, "0"}, {20, "minus"}, {21, "equal"}, {22, "BackSpace"},
        {23, "Tab"}, {24, "q"}, {25, "w"}, {26, "e"}, {27, "r"}, {28, "t"}, {29, "y"},
        {30, "u"}, {31, "i"}, {32, "o"}, {33, "p"}, {34, "bracketleft"},
        {35, "bracketright"}, {36, "Return"}, {37, "Control_L"}, {38, "a"}, {39, "s"},
        {40, "d"}, {41, "f"}, {42, "g"}, {43, "h"}, {44, "j"}, {45, "k"}, {46, "l"},
        {47, "semicolon"}, {48, "apostrophe"}, {49, "grave"}, {50, "Shift_L"},
        {51, "backslash"}, {52, "z"}, {53, "x"}, {54, "c"}, {55, "v"}, {56, "b"},
        {57, "n"}, {58, "m"}, {59, "comma"}, {60, "period"}, {61, "slash"},
        {62, "Shift_R"}, {63, "KP_Multiply"}, {64, "Alt_L"}, {65, "space"},
        {66, "Caps_Lock"}, {67, "F1"}, {68, "F2"}, {69, "F3"}, {70, "F4"}, {71, "F5"},
        {72, "F6"}, {73, "F7"}, {74, "F8"}, {75, "F9"}, {76, "F10"}, {77, "Num_Lock"},
        {78, "Scroll_Lock"}, {95, "F11"}, {96, "F12"}, {98, "Control_R"},
        {100, "Print"}, {101, "Alt_R"}, {103, "Home"}, {104, "Up"}, {105, "Prior"},
        {106, "Left"}, {107, "Right"}, {108, "End"}, {109, "Down"}, {110, "Next"},
        {111, "Insert"}, {112, "Delete"}, {119, "Pause"}, {127, "Menu"},
        {133, "Super_L"}, {134, "Super_R"},
    };
    for (const auto &entry : names)
        map.codeNames.insert(entry.code, QString::fromLatin1(entry.name));
    return map;
}

KeyMap KeyMap::fromLayout(const QString &layout, const QString &variant) {
    KeyMap map = fallback();
    xkb_context *context = xkb_context_new(XKB_CONTEXT_NO_FLAGS);
    if (!context)
        return map;

    const QByteArray layoutBytes = layout.toUtf8();
    const QByteArray variantBytes = variant.toUtf8();
    xkb_rule_names names = {};
    if (!layoutBytes.isEmpty())
        names.layout = layoutBytes.constData();
    if (!variantBytes.isEmpty())
        names.variant = variantBytes.constData();

    xkb_keymap *keymap = xkb_keymap_new_from_names(context, &names, XKB_KEYMAP_COMPILE_NO_FLAGS);
    if (keymap) {
        for (int code = 8; code < 256; ++code) {
            const xkb_keysym_t *syms = nullptr;
            if (xkb_keymap_key_get_syms_by_level(keymap, code, 0, 0, &syms) <= 0 || !syms)
                continue;
            char buffer[256] = {};
            if (xkb_keysym_get_name(syms[0], buffer, sizeof(buffer)) > 0
                && std::strcmp(buffer, "NoSymbol") != 0) {
                map.codeNames.insert(code, QString::fromLatin1(buffer));
            }
        }
        xkb_keymap_unref(keymap);
    }
    xkb_context_unref(context);
    return map;
}

QString KeyMap::canonical(const QString &key) const {
    QString value = key.trimmed();
    if (value.startsWith("code:", Qt::CaseInsensitive)) {
        bool ok = false;
        const int code = value.mid(5).toInt(&ok);
        if (ok && codeNames.contains(code))
            return codeNames.value(code).toLower();
        return value.toLower();
    }

    value = value.toLower();
    static const QHash<QString, QString> aliases = {
        {"enter", "return"}, {"esc", "escape"}, {"pageup", "prior"}, {"pagedown", "next"},
        {"capslock", "caps_lock"}, {"del", "delete"}, {"ins", "insert"},
    };
    return aliases.value(value, value);
}

QString KeyMap::display(const QString &key) const {
    const QString value = key.trimmed();
    if (value.startsWith("code:", Qt::CaseInsensitive)) {
        bool ok = false;
        const int code = value.mid(5).toInt(&ok);
        if (ok && codeNames.contains(code))
            return codeNames.value(code);
        return value.toLower();
    }
    if (value.startsWith("XF86"))
        return value;

    const QString canonicalValue = canonical(value);
    static const QHash<QString, QString> special = {
        {"alt_l", "Alt_L"}, {"alt_r", "Alt_R"}, {"super_l", "Super_L"},
        {"super_r", "Super_R"}, {"control_l", "Control_L"}, {"control_r", "Control_R"},
        {"shift_l", "Shift_L"}, {"shift_r", "Shift_R"}, {"caps_lock", "CAPS_LOCK"},
        {"num_lock", "NUM_LOCK"}, {"scroll_lock", "SCROLL_LOCK"},
    };
    if (special.contains(canonicalValue))
        return special.value(canonicalValue);
    return canonicalValue.toUpper();
}

QString KeyMap::bindName(const QString &key) const {
    const QString value = key.trimmed();
    if (value.startsWith("code:", Qt::CaseInsensitive)) {
        bool ok = false;
        const int code = value.mid(5).toInt(&ok);
        if (ok && codeNames.contains(code))
            return codeNames.value(code);
        return value.toLower();
    }

    const QString canonicalValue = canonical(value);
    static const QSet<QString> punctuation = {
        "comma", "period", "slash", "backslash", "minus", "equal", "plus", "semicolon",
        "apostrophe", "grave", "bracketleft", "bracketright", "underscore", "colon",
        "question", "exclam", "at", "numbersign", "dollar", "percent", "ampersand",
        "asterisk", "parenleft", "parenright", "braceleft", "braceright", "bar",
        "quotedbl",
    };
    if (punctuation.contains(canonicalValue))
        return canonicalValue;
    static const QHash<QString, QString> special = {
        {"alt_l", "Alt_L"}, {"alt_r", "Alt_R"}, {"super_l", "Super_L"},
        {"super_r", "Super_R"}, {"control_l", "Control_L"}, {"control_r", "Control_R"},
        {"shift_l", "Shift_L"}, {"shift_r", "Shift_R"},
    };
    if (special.contains(canonicalValue))
        return special.value(canonicalValue);
    if (canonicalValue.startsWith("xf86"))
        return value.startsWith("XF86") ? value : canonicalValue;
    return canonicalValue.toUpper();
}

QList<ScanRecord> Backend::parseScan(const QByteArray &data, QString *error) {
    QList<ScanRecord> records;
    bool skipped = false;
    const QString text = QString::fromUtf8(data);
    const auto lines = text.split('\n');
    for (const QString &line : lines) {
        if (line.isEmpty())
            continue;
        const auto fields = line.split(QChar(0x1f));
        if (fields.size() != 7) {
            skipped = true;
            continue;
        }
        bool ok = false;
        const int modmask = fields.at(0).toInt(&ok);
        if (!ok) {
            skipped = true;
            continue;
        }
        ScanRecord record;
        record.modmask = modmask;
        record.key = unescapeScanField(fields.at(1));
        record.description = unescapeScanField(fields.at(2));
        record.kind = unescapeScanField(fields.at(3));
        record.action = unescapeScanField(fields.at(4));
        record.rawKeys = unescapeScanField(fields.at(5));
        record.options = unescapeScanField(fields.at(6));
        if (optionIsEmpty(record.options))
            record.options.clear();
        if (record.kind != "exec" && record.kind != "lua")
            record.kind.clear();
        records.append(record);
    }

    if (records.isEmpty() && (!text.isEmpty() || skipped)) {
        if (error)
            *error = tr("The Lua scan did not return any shortcuts.");
        return {};
    }
    return records;
}

QList<Shortcut> Backend::mergeBindings(const QJsonArray &liveArray, const QList<ScanRecord> &scan,
                                       const QList<OverrideEntry> &overrides, const KeyMap &keys,
                                       QString *warning) {
    QStringList warnings;

    struct LiveBind {
        int modmask = 0;
        int keycode = 0;
        QString key;
        QString description;
        QString dispatcher;
        QString arg;
        QString submap;
        bool mouse = false;
        bool release = false;
        bool nonConsuming = false;
        bool locked = false;
        bool repeat = false;
    };

    QList<LiveBind> live;
    for (const QJsonValue &value : liveArray) {
        const QJsonObject object = value.toObject();
        LiveBind bind;
        bind.modmask = object.value("modmask").toInt();
        bind.keycode = object.value("keycode").toInt();
        bind.key = object.value("key").toString();
        bind.description = object.value("description").toString();
        bind.dispatcher = object.value("dispatcher").toString();
        bind.arg = object.value("arg").toString();
        bind.submap = object.value("submap").toString();
        bind.mouse = object.value("mouse").toBool();
        bind.release = object.value("release").toBool();
        bind.nonConsuming = object.value("non_consuming").toBool();
        bind.locked = object.value("locked").toBool();
        bind.repeat = object.value("repeat").toBool();

        if (bind.mouse || !bind.submap.isEmpty())
            continue;
        if (bind.key.startsWith("mouse") || bind.key.startsWith("switch:"))
            continue;
        live.append(bind);
    }

    QHash<QString, QList<int>> scanByKey;
    QHash<QString, QList<int>> scanByKeyDescription;
    QHash<QString, QList<int>> scanByDescription;
    for (int i = 0; i < scan.size(); ++i) {
        const ScanRecord &record = scan.at(i);
        const QString key = keys.canonical(record.key);
        const QString keyId = QString::number(record.modmask) + ":" + key;
        scanByKey[keyId].append(i);
        scanByKeyDescription[keyId + "|" + record.description].append(i);
        scanByDescription[QString::number(record.modmask) + "|" + record.description].append(i);
    }

    QList<Shortcut> all;

    for (int liveIndex = 0; liveIndex < live.size(); ++liveIndex) {
        const LiveBind &bind = live.at(liveIndex);
        QString key = bind.key;
        if (key.isEmpty() && bind.keycode != 0)
            key = "code:" + QString::number(bind.keycode);

        int scanIndex = -1;
        if (!key.isEmpty()) {
            const QString keyId = QString::number(bind.modmask) + ":" + keys.canonical(key);
            const auto exact = scanByKeyDescription.value(keyId + "|" + bind.description);
            if (!exact.isEmpty()) {
                scanIndex = exact.first();
            } else {
                const auto byKey = scanByKey.value(keyId);
                if (byKey.size() == 1)
                    scanIndex = byKey.first();
            }
        }
        if (scanIndex < 0 && !bind.description.isEmpty()) {
            const auto byDescription = scanByDescription.value(
                QString::number(bind.modmask) + "|" + bind.description);
            if (byDescription.size() == 1) {
                scanIndex = byDescription.first();
                if (key.isEmpty())
                    key = scan.value(scanIndex).key;
            } else if (byDescription.size() > 1) {
                warnings << tr("A shortcut could not be matched to its source: %1").arg(bind.description);
            }
        }

        if (key.isEmpty()) {
            warnings << tr("A shortcut had no readable key.");
            continue;
        }

        const ScanRecord *record = scanIndex >= 0 ? &scan.at(scanIndex) : nullptr;
        Shortcut shortcut;
        shortcut.liveIndex = liveIndex;
        shortcut.modmask = bind.modmask;
        shortcut.key = keys.canonical(key);
        if (shortcut.key.isEmpty())
            continue;
        shortcut.keyDisplay = keys.display(key);
        shortcut.chord = withModifiers(shortcut.modmask, shortcut.keyDisplay);
        shortcut.chordKey = QString::number(shortcut.modmask) + ":" + shortcut.key;
        shortcut.description = !bind.description.isEmpty() ? bind.description
                                                            : record ? record->description : QString();
        const QString actionForTitle = record ? record->action
                                              : (bind.dispatcher != "__lua" ? bind.arg : QString());
        shortcut.title = titleFor(shortcut.description, actionForTitle, shortcut.chord);
        shortcut.release = bind.release;
        shortcut.nonConsuming = bind.nonConsuming;

        if (record) {
            shortcut.rawKeys = record->rawKeys;
            shortcut.currentWriteKeys = record->rawKeys;
            shortcut.kind = record->kind;
            shortcut.action = record->action;
            shortcut.options = record->options;
        } else if (bind.dispatcher != "__lua") {
            shortcut.rawKeys = bind.key;
            shortcut.currentWriteKeys = bind.key;
            shortcut.kind = bind.dispatcher == "exec" && !bind.arg.isEmpty() ? "exec" : QString();
            shortcut.action = bind.dispatcher == "exec" ? bind.arg : QString();
            if (shortcut.kind == "exec" && (bind.locked || bind.repeat)) {
                QStringList options;
                if (bind.locked) options << "locked = true";
                if (bind.repeat) options << "repeating = true";
                shortcut.options = "{ " + options.join(", ") + " }";
            }
        }

        shortcut.baseRaw = shortcut.rawKeys;
        shortcut.baseDisplay = shortcut.chord;
        shortcut.baseKey = shortcut.chordKey;
        all.append(shortcut);
    }

    // Attach the entries from Keybinds' managed block to the live bind they
    // currently produce, so a second edit unbinds the original chord, not the
    // chord this app wrote last time.
    QHash<QString, QList<int>> byChordDescription;
    for (int i = 0; i < all.size(); ++i)
        byChordDescription[all.at(i).chord + "|" + all.at(i).description].append(i);

    QSet<int> claimed;
    for (const OverrideEntry &entry : overrides) {
        if (entry.removed)
            continue;
        const auto candidates = byChordDescription.value(entry.chord + "|" + entry.description);
        int found = -1;
        for (int candidate : candidates) {
            if (!claimed.contains(candidate)) {
                found = candidate;
                break;
            }
        }
        if (found < 0) {
            warnings << tr("A saved change for “%1” does not match a live shortcut.").arg(
                entry.description.isEmpty() ? entry.chord : entry.description);
            continue;
        }
        claimed.insert(found);
        Shortcut &shortcut = all[found];
        shortcut.overridden = true;
        shortcut.created = entry.created;
        shortcut.baseRaw = entry.baseRaw;
        shortcut.baseDisplay = entry.baseDisplay;
        shortcut.description = entry.description;
        shortcut.currentWriteKeys = firstLuaString(entry.bindLine);
        if (!entry.created) {
            const ParsedChord base = parseChord(entry.baseRaw, keys);
            if (base.ok)
                shortcut.baseKey = QString::number(base.modmask) + ":" + base.key;
        }
        shortcut.title = titleFor(shortcut.description, shortcut.action, shortcut.chord);
    }

    QHash<QString, QList<int>> groups;
    for (int i = 0; i < all.size(); ++i)
        groups[all.at(i).chordKey].append(i);

    QSet<QString> chordsWithRelease;
    for (int i = 0; i < all.size(); ++i) {
        if (all.at(i).release)
            chordsWithRelease.insert(all.at(i).chordKey);
    }

    QHash<QString, int> consumingCounts;
    for (auto it = groups.begin(); it != groups.end(); ++it) {
        int consuming = 0;
        for (int index : it.value())
            if (!all.at(index).release && !all.at(index).nonConsuming)
                ++consuming;
        consumingCounts.insert(it.key(), consuming);
        if (consuming >= 2) {
            for (int index : it.value()) {
                all[index].conflict = true;
                all[index].conflictCount = consuming;
            }
        }
    }

    for (Shortcut &shortcut : all) {
        const QList<int> group = groups.value(shortcut.chordKey);
        if (shortcut.release) {
            shortcut.reasonCode = "hold";
        } else if (shortcut.nonConsuming) {
            shortcut.reasonCode = "pass";
        } else if (chordsWithRelease.contains(shortcut.chordKey)) {
            shortcut.reasonCode = "hold";
        } else if (group.size() > 1) {
            shortcut.reasonCode = "shared";
        } else if (shortcut.rawKeys.isEmpty()
                   || (shortcut.overridden && !shortcut.created && shortcut.baseRaw.isEmpty())
                   || shortcut.currentWriteKeys.isEmpty()) {
            shortcut.reasonCode = "source";
        } else if (shortcut.kind.isEmpty() || shortcut.action.isEmpty()) {
            shortcut.reasonCode = "action";
        } else if (shortcut.overridden && shortcut.baseKey != shortcut.chordKey) {
            // hl.unbind removes the whole chord. If another action still uses
            // the chord this shortcut came from, the move is only safe when
            // Keybinds writes that action back after the unbind. A swap does
            // exactly that, so the two swapped shortcuts stay editable.
            for (int index : groups.value(shortcut.baseKey)) {
                const Shortcut &other = all.at(index);
                if (other.liveIndex == shortcut.liveIndex || other.overridden)
                    continue;
                shortcut.reasonCode = "shared";
                break;
            }
        }
        shortcut.editable = shortcut.reasonCode.isEmpty();
        shortcut.listed = !shortcut.release
                          && !(shortcut.nonConsuming && shortcut.description.isEmpty())
                          && (!shortcut.description.isEmpty() || !shortcut.action.isEmpty()
                              || shortcut.created);
    }

    for (auto it = groups.begin(); it != groups.end(); ++it) {
        if (consumingCounts.value(it.key()) < 2)
            continue;
        for (int index : it.value())
            all[index].sharedWith = sharedMaps(all, it.value(), index);
    }

    if (warning && !warnings.isEmpty())
        *warning = warnings.join("\n");
    return all;
}

QString Backend::reasonText(const QString &code) {
    if (code == "hold")
        return tr("Half of a hold shortcut. Hyprland binds press and release together, so Keybinds leaves it alone.");
    if (code == "pass")
        return tr("This shortcut passes the key through without consuming it, so moving it would change how typing works.");
    if (code == "shared")
        return tr("This chord is shared with another action. Hyprland's unbind removes the whole chord, so Keybinds can't split it safely.");
    if (code == "action")
        return tr("Its action is a Lua function that can't be rebuilt safely from here.");
    if (code == "source")
        return tr("Its source keys could not be resolved, so it can't be unbound safely.");
    return {};
}

QString Backend::luaQuote(const QString &value) {
    QString out = "\"";
    for (const QChar c : value) {
        switch (c.unicode()) {
        case '\\': out += "\\\\"; break;
        case '"': out += "\\\""; break;
        case '\n': out += "\\n"; break;
        case '\t': out += "\\t"; break;
        case '\r': out += "\\r"; break;
        default:
            if (c.unicode() < 0x20)
                out += QString("\\%1").arg(int(c.unicode()), 3, 10, QChar('0'));
            else
                out += c;
        }
    }
    out += "\"";
    return out;
}

QList<OverrideEntry> Backend::parseManagedBlock(const QString &text, QString *error) {
    const auto lines = text.split('\n');
    int begin = -1;
    int end = -1;
    for (int i = 0; i < lines.size(); ++i) {
        const QString trimmed = lines.at(i).trimmed();
        if (trimmed.startsWith("-- BEGIN keybinds")) {
            if (begin >= 0) {
                if (error)
                    *error = tr("There is more than one Keybinds block in bindings.lua.");
                return {};
            }
            begin = i;
        } else if (trimmed.startsWith("-- END keybinds")) {
            if (end >= 0) {
                if (error)
                    *error = tr("There is more than one Keybinds block in bindings.lua.");
                return {};
            }
            end = i;
        }
    }

    if (begin < 0 && end < 0)
        return {};
    if (begin < 0 || end < 0 || end < begin) {
        if (error)
            *error = tr("The Keybinds block in bindings.lua has no matching END line.");
        return {};
    }

    QList<OverrideEntry> entries;
    QSet<QString> seen;
    QSet<QString> chords;
    for (int i = begin + 1; i < end; ++i) {
        const QString trimmed = lines.at(i).trimmed();
        if (trimmed.isEmpty())
            continue;
        if (trimmed.startsWith("hl.unbind("))
            continue;
        if (!trimmed.startsWith("-- keybinds:")) {
            if (error)
                *error = tr("Unexpected line in the Keybinds block: %1").arg(trimmed);
            return {};
        }

        const QByteArray json = trimmed.mid(QString("-- keybinds:").size()).trimmed().toUtf8();
        QJsonParseError parseError;
        const QJsonDocument document = QJsonDocument::fromJson(json, &parseError);
        if (parseError.error != QJsonParseError::NoError || !document.isObject()) {
            if (error)
                *error = tr("A Keybinds block entry is not valid: %1").arg(trimmed);
            return {};
        }
        const QJsonObject object = document.object();
        OverrideEntry entry;
        entry.baseRaw = object.value("base").toString();
        entry.baseDisplay = object.value("baseDisplay").toString();
        entry.description = object.value("description").toString();
        entry.chord = object.value("chord").toString();
        entry.created = object.value("created").toBool();
        entry.removed = object.value("removed").toBool();
        if (entry.chord.isEmpty()
            || (entry.baseRaw.isEmpty() && (!entry.created || entry.removed))) {
            if (error)
                *error = tr("A Keybinds block entry is missing its base chord.");
            return {};
        }

        int next = i + 1;
        while (next < end && lines.at(next).trimmed().isEmpty())
            ++next;
        if (next < end && lines.at(next).trimmed().startsWith("o.bind(")) {
            entry.bindLine = lines.at(next).trimmed();
        } else if (entry.removed) {
            entry.bindLine.clear();
        } else {
            if (error)
                *error = tr("A Keybinds block entry has no o.bind line.");
            return {};
        }

        const QString identity = entry.created
                                     ? QString("\x1fnew\x1f") + entry.chord + "\x1f"
                                           + entry.description
                                     : entry.baseRaw + "\x1f" + entry.description;
        if (seen.contains(identity)) {
            if (error)
                *error = tr("A shortcut appears twice in the Keybinds block.");
            return {};
        }
        seen.insert(identity);
        if (!entry.removed) {
            if (chords.contains(entry.chord)) {
                if (error)
                    *error = tr("Two entries in the Keybinds block use the same chord.");
                return {};
            }
            chords.insert(entry.chord);
        }
        entries.append(entry);
        i = entry.bindLine.isEmpty() ? next - 1 : next;
    }
    return entries;
}

QString Backend::renderManagedBlock(const QList<OverrideEntry> &entries) {
    if (entries.isEmpty())
        return {};

    QStringList unbinds;
    QStringList body;
    for (const OverrideEntry &entry : entries) {
        if (entry.removed) {
            if (entry.baseRaw.isEmpty() || !entry.bindLine.isEmpty())
                return {};
            if (!unbinds.contains(entry.baseRaw))
                unbinds << entry.baseRaw;

            QJsonObject comment;
            comment["base"] = entry.baseRaw;
            if (!entry.baseDisplay.isEmpty())
                comment["baseDisplay"] = entry.baseDisplay;
            comment["description"] = entry.description;
            comment["chord"] = entry.chord;
            comment["removed"] = true;
            const QByteArray json = QJsonDocument(comment).toJson(QJsonDocument::Compact);
            body << QString("-- keybinds: ") + QString::fromUtf8(json);
            continue;
        }

        if ((!entry.created && entry.baseRaw.isEmpty()) || entry.bindLine.isEmpty()
            || !entry.bindLine.trimmed().startsWith("o.bind(")
            || entry.bindLine.contains('\n')) {
            return {};
        }
        if (!entry.created && !unbinds.contains(entry.baseRaw))
            unbinds << entry.baseRaw;

        QJsonObject comment;
        if (entry.created)
            comment["created"] = true;
        else
            comment["base"] = entry.baseRaw;
        if (!entry.baseDisplay.isEmpty())
            comment["baseDisplay"] = entry.baseDisplay;
        comment["description"] = entry.description;
        comment["chord"] = entry.chord;
        const QByteArray json = QJsonDocument(comment).toJson(QJsonDocument::Compact);
        body << QString("-- keybinds: ") + QString::fromUtf8(json);
        body << entry.bindLine;
    }

    QStringList lines;
    lines << "-- BEGIN keybinds (managed by Keybinds; this block is overwritten)";
    for (const QString &base : unbinds)
        lines << "hl.unbind(" + luaQuote(base) + ")";
    lines << body;
    lines << "-- END keybinds";
    return lines.join('\n') + '\n';
}

QString Backend::updateManagedBlock(const QString &text, const QList<OverrideEntry> &entries,
                                    QString *error) {
    QString parseErrorText;
    parseManagedBlock(text, &parseErrorText);
    if (!parseErrorText.isEmpty()) {
        if (error)
            *error = parseErrorText;
        return {};
    }

    const auto lines = text.split('\n');
    int begin = -1;
    int end = -1;
    for (int i = 0; i < lines.size(); ++i) {
        const QString trimmed = lines.at(i).trimmed();
        if (trimmed.startsWith("-- BEGIN keybinds") && begin < 0)
            begin = i;
        else if (trimmed.startsWith("-- END keybinds") && end < 0)
            end = i;
    }
    if (begin < 0 && entries.isEmpty())
        return text;

    QStringList before;
    QStringList after;
    if (begin >= 0) {
        before = lines.mid(0, begin);
        if (end >= 0)
            after = lines.mid(end + 1);
    } else {
        before = lines;
    }

    while (!before.isEmpty() && before.last().trimmed().isEmpty())
        before.removeLast();
    while (!after.isEmpty() && after.first().trimmed().isEmpty())
        after.removeFirst();

    QStringList result = before;
    if (!entries.isEmpty()) {
        const QString block = renderManagedBlock(entries);
        if (block.isEmpty()) {
            if (error)
                *error = tr("The Keybinds block could not be written.");
            return {};
        }
        if (!result.isEmpty())
            result << QString();
        QStringList blockLines = block.split('\n');
        while (!blockLines.isEmpty() && blockLines.last().isEmpty())
            blockLines.removeLast();
        result += blockLines;
        if (!after.isEmpty()) {
            result << QString();
            result += after;
        }
    } else if (!after.isEmpty()) {
        if (!result.isEmpty())
            result << QString();
        result += after;
    }

    QString output = result.join('\n');
    if (!output.isEmpty() && !output.endsWith('\n'))
        output += '\n';

    QString roundtripError;
    const auto check = parseManagedBlock(output, &roundtripError);
    bool same = check.size() == entries.size();
    for (int i = 0; same && i < check.size(); ++i) {
        same = check.at(i).baseRaw == entries.at(i).baseRaw
               && check.at(i).created == entries.at(i).created
               && check.at(i).removed == entries.at(i).removed
               && check.at(i).description == entries.at(i).description
               && check.at(i).chord == entries.at(i).chord
               && check.at(i).bindLine == entries.at(i).bindLine;
    }
    if (!roundtripError.isEmpty() || !same) {
        if (error)
            *error = roundtripError.isEmpty() ? tr("The Keybinds block could not be verified.")
                                              : roundtripError;
        return {};
    }
    return output;
}

CapturedChord Backend::captureChord(int key, int modifiers, const QString &text,
                                    int nativeScanCode, const KeyMap &keys) {
    if (key == Qt::Key_Shift || key == Qt::Key_Control || key == Qt::Key_Alt
        || key == Qt::Key_Meta || key == Qt::Key_AltGr || key == Qt::Key_CapsLock
        || key == Qt::Key_NumLock || (key == Qt::Key_unknown && nativeScanCode <= 0)) {
        return {};
    }

    int modmask = 0;
    if (modifiers & Qt::ShiftModifier) modmask |= 1;
    if (modifiers & Qt::ControlModifier) modmask |= 4;
    if (modifiers & Qt::AltModifier) modmask |= 8;
    if (modifiers & Qt::MetaModifier) modmask |= 64;

    QString name;
    {
        static const QHash<int, QString> special = {
            {Qt::Key_Return, "RETURN"}, {Qt::Key_Enter, "RETURN"},
            {Qt::Key_Escape, "ESCAPE"}, {Qt::Key_Tab, "TAB"}, {Qt::Key_Backtab, "TAB"},
            {Qt::Key_Backspace, "BACKSPACE"}, {Qt::Key_Delete, "DELETE"},
            {Qt::Key_Insert, "INSERT"}, {Qt::Key_Home, "HOME"}, {Qt::Key_End, "END"},
            {Qt::Key_PageUp, "PRIOR"}, {Qt::Key_PageDown, "NEXT"},
            {Qt::Key_Left, "LEFT"}, {Qt::Key_Right, "RIGHT"}, {Qt::Key_Up, "UP"},
            {Qt::Key_Down, "DOWN"}, {Qt::Key_Space, "SPACE"}, {Qt::Key_Print, "PRINT"},
            {Qt::Key_Menu, "MENU"}, {Qt::Key_Pause, "PAUSE"},
            {Qt::Key_Comma, "comma"}, {Qt::Key_Period, "period"},
            {Qt::Key_Slash, "slash"}, {Qt::Key_Backslash, "backslash"},
            {Qt::Key_Minus, "minus"}, {Qt::Key_Equal, "equal"}, {Qt::Key_Plus, "plus"},
            {Qt::Key_Semicolon, "semicolon"}, {Qt::Key_Apostrophe, "apostrophe"},
            {Qt::Key_QuoteLeft, "grave"}, {Qt::Key_BracketLeft, "bracketleft"},
            {Qt::Key_BracketRight, "bracketright"}, {Qt::Key_Underscore, "underscore"},
            {Qt::Key_VolumeUp, "XF86AudioRaiseVolume"},
            {Qt::Key_VolumeDown, "XF86AudioLowerVolume"},
            {Qt::Key_VolumeMute, "XF86AudioMute"},
            {Qt::Key_MediaPlay, "XF86AudioPlay"}, {Qt::Key_MediaPause, "XF86AudioPause"},
            {Qt::Key_MediaStop, "XF86AudioStop"}, {Qt::Key_MediaNext, "XF86AudioNext"},
            {Qt::Key_MediaPrevious, "XF86AudioPrev"},
            {Qt::Key_MonBrightnessUp, "XF86MonBrightnessUp"},
            {Qt::Key_MonBrightnessDown, "XF86MonBrightnessDown"},
            {Qt::Key_KeyboardBrightnessUp, "XF86KbdBrightnessUp"},
            {Qt::Key_KeyboardBrightnessDown, "XF86KbdBrightnessDown"},
            {Qt::Key_Calculator, "XF86Calculator"},
        };
        name = special.value(key);
        if (name.isEmpty() && key >= Qt::Key_F1 && key <= Qt::Key_F35)
            name = "F" + QString::number(key - Qt::Key_F1 + 1);
        if (name.isEmpty() && key >= Qt::Key_A && key <= Qt::Key_Z)
            name = QString(QChar(key));
        if (name.isEmpty() && key >= Qt::Key_0 && key <= Qt::Key_9)
            name = QString(QChar(key));
        if (name.isEmpty() && text.size() == 1 && text.at(0).isLetterOrNumber()
            && text.at(0).unicode() < 0x250) {
            name = text;
        }
    }

    // Qt's key already names every ordinary key. The scan code is the fallback
    // for layouts where that key is a non-Latin character: the first layout's
    // keymap then gives the name Omarchy's Latin shortcuts use.
    if (name.isEmpty() && nativeScanCode > 0) {
        const int candidates[] = {nativeScanCode, nativeScanCode + 8, nativeScanCode - 8};
        for (int code : candidates) {
            if (code <= 0 || !keys.codeNames.contains(code))
                continue;
            const QString mapped = keys.codeNames.value(code);
            const QString canonical = keys.canonical(mapped);
            static const QSet<QString> pureModifiers = {
                "shift_l", "shift_r", "control_l", "control_r", "alt_l", "alt_r",
                "super_l", "super_r", "caps_lock", "num_lock", "iso_level3_shift",
                "mode_switch", "meta_l", "meta_r",
            };
            if (!canonical.isEmpty() && !pureModifiers.contains(canonical)) {
                name = mapped;
                break;
            }
        }
    }

    if (name.isEmpty())
        return {};

    CapturedChord result;
    result.ok = true;
    result.modmask = modmask;
    result.key = keys.canonical(name);
    result.keyDisplay = keys.display(name);
    result.write = withModifiers(modmask, keys.bindName(name));
    result.display = withModifiers(modmask, result.keyDisplay);
    if (result.key.isEmpty() || result.write.isEmpty())
        return {};
    return result;
}

Backend::Backend(QObject *parent) : QObject(parent) {
    m_configPath = QDir::homePath() + "/.config/hypr/bindings.lua";
    m_languageFile = qEnvironmentVariable("KEYBINDS_LANGUAGE_FILE");
    if (m_languageFile.isEmpty())
        m_languageFile = QDir::homePath() + "/.config/omarchy/language";
    m_stateDir = QStandardPaths::writableLocation(QStandardPaths::StateLocation);
    m_hyprctl = QStandardPaths::findExecutable("hyprctl");
    m_lua = QStandardPaths::findExecutable("lua");
    m_demo = qEnvironmentVariableIsSet("KEYBINDS_DEMO");

    m_watchDebounce.setSingleShot(true);
    m_watchDebounce.setInterval(250);
    connect(&m_watchDebounce, &QTimer::timeout, this, &Backend::refresh);
    connect(&m_watcher, &QFileSystemWatcher::fileChanged, this, [this] {
        watchConfig();
        m_watchDebounce.start();
    });
    connect(&m_watcher, &QFileSystemWatcher::directoryChanged, this, [this] {
        watchConfig();
        m_watchDebounce.start();
    });

    m_statusTimer.setSingleShot(true);
    m_statusTimer.setInterval(4000);
    connect(&m_statusTimer, &QTimer::timeout, this, &Backend::clearStatus);

    refresh();
}

Backend::~Backend() = default;

void Backend::setPaths(const QString &configPath, const QString &hyprctl, const QString &lua) {
    m_configPath = configPath;
    m_hyprctl = hyprctl;
    m_lua = lua;
    emit configPathChanged();
}

QString Backend::configPath() const {
    QString path = m_configPath;
    const QString home = QDir::homePath();
    if (path.startsWith(home + "/"))
        path.replace(0, home.size(), "~");
    return path;
}

void Backend::setError(const QString &error) {
    if (m_error == error)
        return;
    m_error = error;
    emit errorChanged();
}

void Backend::setWarning(const QString &warning) {
    if (m_warning == warning)
        return;
    m_warning = warning;
    emit warningChanged();
}

void Backend::setStatus(const QString &status) {
    m_status = status;
    emit statusChanged();
    if (status.isEmpty())
        m_statusTimer.stop();
    else
        m_statusTimer.start();
}

void Backend::clearStatus() {
    if (m_status.isEmpty())
        return;
    m_status.clear();
    emit statusChanged();
}

void Backend::setCaptureMessage(const QString &message) {
    if (m_captureMessage == message)
        return;
    m_captureMessage = message;
    emit captureChanged();
}

void Backend::setCreateMessage(const QString &message) {
    if (m_createMessage == message)
        return;
    m_createMessage = message;
    emit createChanged();
}

void Backend::clearCreateFields() {
    m_createChord.clear();
    m_createWrite.clear();
    m_createChordKey.clear();
    m_createDescription.clear();
    m_createCommand.clear();
    m_createMessage.clear();
    m_createCanApply = false;
}

void Backend::updateCreateState() {
    const bool chordSet = !m_createChordKey.isEmpty();
    const bool commandSet = !m_createCommand.trimmed().isEmpty()
                            && !m_createCommand.contains('\n');
    const bool descriptionValid = !m_createDescription.contains('\n');
    m_createCanApply = chordSet && commandSet && descriptionValid;
    emit createChanged();
}

void Backend::beginCreate() {
    if (m_capturing || m_creating)
        return;
    if (!m_error.isEmpty()) {
        setStatus(m_error);
        return;
    }
    if (!m_blockError.isEmpty()) {
        setStatus(m_blockError);
        return;
    }

    m_creating = true;
    clearCreateFields();
    emit creatingChanged();
    emit createChanged();
}

void Backend::beginCreateCapture() {
    if (!m_creating || m_capturing)
        return;

    m_capturing = true;
    m_captureCreating = true;
    m_captureLiveIndex = -1;
    m_captureTitle = tr("Press the keys you want to use.");
    m_captureCurrent = m_createChord;
    m_captureCandidate.clear();
    m_captureWrite.clear();
    m_captureKey.clear();
    m_captureDisplay.clear();
    m_captureHasCandidate = false;
    m_captureCanApply = false;
    m_captureCanSwap = false;
    m_captureConflicts.clear();
    m_captureMessage.clear();
    m_captureTargetLiveIndex = -1;
    emit capturingChanged();
    emit captureChanged();
}

void Backend::setCreateDescription(const QString &description) {
    if (m_createDescription == description)
        return;
    m_createDescription = description;
    setCreateMessage({});
    updateCreateState();
}

void Backend::setCreateCommand(const QString &command) {
    if (m_createCommand == command)
        return;
    m_createCommand = command;
    setCreateMessage({});
    updateCreateState();
}

void Backend::cancelCreate() {
    if (!m_creating)
        return;
    if (m_capturing && m_captureCreating) {
        cancelCapture();
    }
    m_creating = false;
    clearCreateFields();
    emit creatingChanged();
    emit createChanged();
}

void Backend::createShortcut() {
    if (!m_creating || !m_createCanApply)
        return;
    if (m_demo) {
        setCreateMessage(tr("Demo mode does not change your configuration."));
        return;
    }

    const QString description = m_createDescription.trimmed();
    const QString command = m_createCommand.trimmed();
    if (command.isEmpty()) {
        setCreateMessage(tr("A new shortcut needs a command."));
        return;
    }
    if (m_createChordKey.isEmpty()) {
        setCreateMessage(tr("Record a key combination first."));
        return;
    }
    if (command.contains('\n') || description.contains('\n')) {
        setCreateMessage(tr("The command and description must be one line."));
        return;
    }

    for (const Shortcut &other : m_all) {
        if (other.chordKey == m_createChordKey) {
            setCreateMessage(tr("This chord is already in use."));
            return;
        }
    }
    for (const OverrideEntry &entry : m_overrides) {
        if (!entry.removed && entry.chord == m_createChord) {
            setCreateMessage(tr("This chord is already in use."));
            return;
        }
    }

    Shortcut shortcut;
    shortcut.description = description;
    shortcut.kind = "exec";
    shortcut.action = command;
    OverrideEntry entry;
    entry.created = true;
    entry.description = description;
    entry.chord = m_createChord;
    entry.baseDisplay.clear();
    entry.bindLine = makeBindLine(m_createWrite, shortcut);
    if (entry.bindLine.isEmpty()) {
        setCreateMessage(tr("This command can't be written safely."));
        return;
    }

    QString readError;
    const QString oldText = readConfig(&readError);
    if (!readError.isEmpty()) {
        setCreateMessage(readError);
        return;
    }

    QList<OverrideEntry> entries = m_overrides;
    entries.append(entry);
    QString blockError;
    const QString newText = updateManagedBlock(oldText, entries, &blockError);
    if (newText.isEmpty() || !blockError.isEmpty()) {
        setCreateMessage(blockError.isEmpty() ? tr("The configuration could not be written.")
                                              : blockError);
        return;
    }

    QList<ExpectedBind> expected;
    expected.append({description, m_createChordKey, QString()});
    QString error;
    if (!commitText(oldText, newText, expected, &error)) {
        setCreateMessage(error);
        return;
    }

    m_overrides = entries;
    pushSnapshot(oldText.toUtf8(), newText.toUtf8(),
                 description.isEmpty() ? m_createChord : description);
    setPendingSelection(description, m_createChord);
    const QString chord = m_createChord;
    m_creating = false;
    clearCreateFields();
    emit creatingChanged();
    emit createChanged();
    refresh();
    setStatus(tr("Shortcut %1 created.").arg(chord));
}

void Backend::setFilter(const QString &filter) {
    if (m_filter == filter)
        return;
    m_filter = filter;
    buildVisible();
    emit filterChanged();
    emit bindingsChanged();
    emit countsChanged();
}

void Backend::setConflictsOnly(bool only) {
    if (m_conflictsOnly == only)
        return;
    m_conflictsOnly = only;
    buildVisible();
    emit filterChanged();
    emit bindingsChanged();
    emit countsChanged();
}

void Backend::refresh() {
    if (m_capturing) {
        m_refreshPending = true;
        return;
    }
    if (m_writing)
        return;
    if (m_demo) {
        loadDemo();
        return;
    }
    load();
}

bool Backend::loadDemo() {
    const QByteArray liveJson = R"JSON([
      {"modmask":64,"key":"W","description":"Close window","dispatcher":"__lua","arg":"0"},
      {"modmask":64,"key":"RETURN","description":"Terminal","dispatcher":"__lua","arg":"1"},
      {"modmask":65,"key":"RETURN","description":"Browser","dispatcher":"__lua","arg":"2"},
      {"modmask":65,"key":"F","description":"File manager","dispatcher":"__lua","arg":"3"},
      {"modmask":64,"key":"T","description":"Toggle window floating/tiling","dispatcher":"__lua","arg":"4"},
      {"modmask":64,"key":"F","description":"Full screen","dispatcher":"__lua","arg":"5"},
      {"modmask":64,"key":"P","description":"Screenshot","dispatcher":"__lua","arg":"6"},
      {"modmask":64,"key":"P","description":"Color picker","dispatcher":"__lua","arg":"7"},
      {"modmask":64,"key":"SPACE","description":"Omarchy menu","dispatcher":"__lua","arg":"8"},
      {"modmask":64,"key":"comma","description":"Dismiss last notification","dispatcher":"__lua","arg":"9"},
      {"modmask":8,"key":"TAB","description":"Focus on next window","dispatcher":"__lua","arg":"10"},
      {"modmask":8,"key":"TAB","description":"Reveal active window on top","dispatcher":"__lua","arg":"11"},
      {"modmask":0,"key":"XF86AudioMute","description":"Mute","dispatcher":"__lua","arg":"12"},
      {"modmask":64,"key":"","description":"Switch to workspace 1","dispatcher":"__lua","arg":"13"},
      {"modmask":64,"key":"","description":"Switch to workspace 2","dispatcher":"__lua","arg":"14"},
      {"modmask":68,"key":"L","description":"Lock system","dispatcher":"__lua","arg":"15"},
      {"modmask":64,"key":"mouse:272","description":"Move window","mouse":true,"dispatcher":"__lua","arg":"16"},
      {"modmask":8,"key":"Alt_R","description":"Start dictation (push-to-talk)","dispatcher":"__lua","arg":"17"},
      {"modmask":8,"key":"Alt_R","description":"Stop dictation (push-to-talk)","release":true,"non_consuming":true,"dispatcher":"__lua","arg":"18"}
    ])JSON";

    QJsonParseError parseError;
    const QJsonDocument document = QJsonDocument::fromJson(liveJson, &parseError);
    if (parseError.error != QJsonParseError::NoError) {
        setError(tr("The demo shortcuts could not be read."));
        return false;
    }

    QList<ScanRecord> scan;
    const auto add = [&](int modmask, const QString &key, const QString &description,
                         const QString &kind, const QString &action, const QString &rawKeys,
                         const QString &options = QString()) {
        ScanRecord record;
        record.modmask = modmask;
        record.key = key;
        record.description = description;
        record.kind = kind;
        record.action = action;
        record.rawKeys = rawKeys;
        record.options = options;
        scan.append(record);
    };
    add(64, "W", "Close window", "lua", "hl.dsp.window.close()", "SUPER + W");
    add(64, "RETURN", "Terminal", "exec", "omarchy-launch-terminal", "SUPER + RETURN");
    add(65, "RETURN", "Browser", "exec", "omarchy-launch-browser", "SUPER + SHIFT + RETURN");
    add(65, "F", "File manager", "exec", "omarchy-launch-nautilus", "SUPER + SHIFT + F");
    add(64, "T", "Toggle window floating/tiling", "lua", "hl.dsp.window.float()", "SUPER + T");
    add(64, "F", "Full screen", "lua", "hl.dsp.window.fullscreen()", "SUPER + F");
    add(64, "P", "Screenshot", "exec", "omarchy-capture-screenshot", "SUPER + P");
    add(64, "P", "Color picker", "exec", "pkill hyprpicker || hyprpicker -a", "SUPER + P");
    add(64, "SPACE", "Omarchy menu", "lua", R"(hl.dsp.global("omarchy:menu.root"))", "SUPER + SPACE");
    add(64, "comma", "Dismiss last notification", "lua",
        R"(hl.dsp.global("omarchy:notifications.act"))", "SUPER + comma");
    add(8, "TAB", "Focus on next window", "lua", "hl.dsp.window.cycle_next()", "ALT + TAB");
    add(8, "TAB", "Reveal active window on top", "lua", "hl.dsp.window.bring_to_top()", "ALT + TAB");
    add(0, "XF86AudioMute", "Mute", "lua", R"(hl.dsp.global("omarchy:audio.mute-toggle"))",
        "XF86AudioMute", "{ locked = true }");
    add(64, "code:10", "Switch to workspace 1", "lua", "hl.dsp.workspace({ workspace = 1 })",
        "SUPER + code:10");
    add(64, "code:11", "Switch to workspace 2", "lua", "hl.dsp.workspace({ workspace = 2 })",
        "SUPER + code:11");
    add(68, "L", "Lock system", "exec", "omarchy-lock-screen", "SUPER + CTRL + L");
    add(8, "Alt_R", "Start dictation (push-to-talk)", "exec", "omarchy-dictation start",
        "ALT + Alt_R", "{ ignore_mods = true }");
    add(8, "Alt_R", "Stop dictation (push-to-talk)", "exec", "omarchy-dictation stop",
        "ALT + Alt_R", "{ ignore_mods = true, non_consuming = true, release = true }");

    m_overrides.clear();
    m_blockError.clear();
    m_keys = KeyMap::fallback();
    m_all = mergeBindings(document.array(), scan, {}, m_keys, nullptr);
    applyBindingTranslations();
    setError({});
    setWarning({});
    buildVisible();
    emit bindingsChanged();
    emit countsChanged();
    return true;
}

void Backend::loadBindingCatalog() {
    const QString language = Translator::readLanguage(m_languageFile);
    if (language == m_bindingLanguage)
        return;
    m_bindingLanguage = language;
    m_bindingCatalog.clear();
    if (language.isEmpty() || language == "en")
        return;

    const QString root = qEnvironmentVariable("OMARCHY_PATH", "/usr/share/omarchy")
                         + "/default/i18n/";
    QFile catalog(root + language + "/keybindings.json");
    if (!catalog.open(QIODevice::ReadOnly)) {
        const QString base = language.section('-', 0, 0);
        if (base != language)
            catalog.setFileName(root + base + "/keybindings.json");
        if (!catalog.open(QIODevice::ReadOnly))
            return;
    }
    const QJsonObject object = QJsonDocument::fromJson(catalog.readAll()).object();
    for (auto it = object.begin(); it != object.end(); ++it) {
        if (it.value().isString() && !it.value().toString().isEmpty())
            m_bindingCatalog.insert(it.key(), it.value().toString());
    }
}

QString Backend::translatedTitle(const QString &description) const {
    if (description.isEmpty() || m_bindingCatalog.isEmpty())
        return description;
    const auto exact = m_bindingCatalog.constFind(description);
    if (exact != m_bindingCatalog.constEnd())
        return exact.value();

    // Omarchy's catalog names a repeated description once, with %1 where the
    // number goes ("Switch to workspace %1"), so turn the numbers into
    // placeholders, look it up, and put them back.
    static const QRegularExpression numbers("\\d+");
    auto matches = numbers.globalMatch(description);
    QString pattern;
    QStringList values;
    int last = 0;
    while (matches.hasNext()) {
        const auto match = matches.next();
        pattern += description.mid(last, match.capturedStart() - last);
        values << match.captured();
        pattern += "%" + QString::number(values.size());
        last = match.capturedEnd();
    }
    pattern += description.mid(last);
    const auto found = m_bindingCatalog.constFind(pattern);
    if (found == m_bindingCatalog.constEnd())
        return description;

    QString translated = found.value();
    for (int i = values.size() - 1; i >= 0; --i)
        translated.replace("%" + QString::number(i + 1), values.at(i));
    return translated;
}

void Backend::applyBindingTranslations() {
    loadBindingCatalog();
    for (Shortcut &shortcut : m_all) {
        if (!shortcut.description.isEmpty())
            shortcut.title = translatedTitle(shortcut.description);
        for (int i = 0; i < shortcut.sharedWith.size(); ++i) {
            QVariantMap map = shortcut.sharedWith.at(i).toMap();
            map["title"] = translatedTitle(map.value("description").toString());
            shortcut.sharedWith[i] = map;
        }
    }
}

void Backend::load() {
    setError({});
    setWarning({});
    m_blockError.clear();

    const QString hyprlandConfig = QDir::homePath() + "/.config/hypr/hyprland.lua";
    if (!QFileInfo::exists(hyprlandConfig)) {
        m_all.clear();
        m_listed.clear();
        m_visible.clear();
        m_bindingsCache.clear();
        m_totalCount = 0;
        m_conflictCount = 0;
        setError(tr("Keybinds needs Omarchy's Lua Hyprland config at %1.")
                     .arg(QDir::homePath() + "/.config/hypr/hyprland.lua"));
        emit bindingsChanged();
        emit countsChanged();
        return;
    }

    if (m_hyprctl.isEmpty()) {
        m_all.clear();
        m_listed.clear();
        m_visible.clear();
        m_bindingsCache.clear();
        m_totalCount = 0;
        m_conflictCount = 0;
        setError(tr("hyprctl was not found. Is Hyprland installed?"));
        emit bindingsChanged();
        emit countsChanged();
        return;
    }

    QString readError;
    const QString configText = readConfig(&readError);
    if (!readError.isEmpty()) {
        m_all.clear();
        m_listed.clear();
        m_visible.clear();
        m_bindingsCache.clear();
        m_totalCount = 0;
        m_conflictCount = 0;
        setError(readError);
        emit bindingsChanged();
        emit countsChanged();
        return;
    }

    QString blockError;
    const auto overrides = parseManagedBlock(configText, &blockError);
    m_blockError = blockError;
    m_overrides = overrides;

    bool ok = false;
    QByteArray processError;
    const QByteArray liveJson = run(m_hyprctl, {"-j", "binds"}, 5000, &ok, &processError);
    if (!ok) {
        m_all.clear();
        m_listed.clear();
        m_visible.clear();
        m_bindingsCache.clear();
        m_totalCount = 0;
        m_conflictCount = 0;
        setError(tr("Could not read Hyprland's shortcuts. Is Hyprland running?"));
        emit bindingsChanged();
        emit countsChanged();
        return;
    }

    QJsonParseError parseError;
    const QJsonDocument liveDocument = QJsonDocument::fromJson(liveJson, &parseError);
    if (parseError.error != QJsonParseError::NoError || !liveDocument.isArray()) {
        m_all.clear();
        m_listed.clear();
        m_visible.clear();
        m_bindingsCache.clear();
        m_totalCount = 0;
        m_conflictCount = 0;
        setError(tr("Hyprland returned shortcuts that could not be read."));
        emit bindingsChanged();
        emit countsChanged();
        return;
    }

    QString warning;
    QList<ScanRecord> scan;
    if (m_lua.isEmpty()) {
        warning = tr("Lua is not installed, so Lua actions can't be resolved.");
    } else {
        QProcess process;
        process.start(m_lua, {"-E", "-"});
        if (!process.waitForStarted(1000)) {
            warning = tr("Lua could not be started, so Lua actions can't be resolved.");
        } else {
            process.write(kScanScript);
            process.closeWriteChannel();
            if (!process.waitForFinished(10000)) {
                process.kill();
                process.waitForFinished(1000);
                warning = tr("The Lua scan took too long and was stopped.");
            } else if (process.exitStatus() != QProcess::NormalExit || process.exitCode() != 0) {
                warning = tr("The Lua scan failed, so Lua actions can't be resolved.");
            } else {
                QString scanError;
                scan = parseScan(process.readAllStandardOutput(), &scanError);
                if (!scanError.isEmpty())
                    warning = scanError;
            }
        }
    }

    auto option = [this](const QString &name) {
        bool optionOk = false;
        const QByteArray output = run(m_hyprctl, {"-j", "getoption", name}, 2000, &optionOk);
        if (!optionOk)
            return QString();
        return QJsonDocument::fromJson(output).object().value("str").toString();
    };
    m_layout = option("input:kb_layout").section(',', 0, 0);
    m_variant = option("input:kb_variant").section(',', 0, 0);
    m_keys = KeyMap::fromLayout(m_layout, m_variant);

    QString mergeWarning;
    m_all = mergeBindings(liveDocument.array(), scan, overrides, m_keys, &mergeWarning);
    applyBindingTranslations();
    if (!mergeWarning.isEmpty())
        warning = warning.isEmpty() ? mergeWarning : warning + "\n" + mergeWarning;
    if (!blockError.isEmpty())
        warning = warning.isEmpty() ? blockError : warning + "\n" + blockError;

    setWarning(warning);
    buildVisible();
    emit bindingsChanged();
    emit countsChanged();
    watchConfig();

    if (m_refreshPending) {
        m_refreshPending = false;
    }
    emitPendingSelection();
}

QString Backend::readConfig(QString *error) const {
    QFile file(m_configPath);
    if (!file.open(QIODevice::ReadOnly)) {
        if (error)
            *error = tr("%1 could not be read.").arg(configPath());
        return {};
    }
    return QString::fromUtf8(file.readAll());
}

void Backend::buildVisible() {
    m_listed.clear();
    for (int i = 0; i < m_all.size(); ++i)
        if (m_all.at(i).listed)
            m_listed.append(i);

    std::sort(m_listed.begin(), m_listed.end(), [this](int left, int right) {
        const Shortcut &a = m_all.at(left);
        const Shortcut &b = m_all.at(right);
        const int compared = QString::localeAwareCompare(a.title, b.title);
        if (compared != 0)
            return compared < 0;
        return a.chord < b.chord;
    });

    m_visible.clear();
    const QString needle = m_filter.trimmed();
    for (int index : m_listed) {
        const Shortcut &shortcut = m_all.at(index);
        if (m_conflictsOnly && !shortcut.conflict)
            continue;
        if (!needle.isEmpty()) {
            const bool matches = shortcut.title.contains(needle, Qt::CaseInsensitive)
                                 || shortcut.description.contains(needle, Qt::CaseInsensitive)
                                 || shortcut.chord.contains(needle, Qt::CaseInsensitive)
                                 || shortcut.action.contains(needle, Qt::CaseInsensitive)
                                 || shortcut.keyDisplay.contains(needle, Qt::CaseInsensitive);
            if (!matches)
                continue;
        }
        m_visible.append(index);
    }

    m_bindingsCache.clear();
    for (int index : m_visible) {
        const Shortcut &shortcut = m_all.at(index);
        QVariantMap map;
        map["chord"] = shortcut.chord;
        map["chordKey"] = shortcut.chordKey;
        map["description"] = shortcut.description;
        map["title"] = shortcut.title;
        map["action"] = shortcut.action;
        map["kind"] = shortcut.kind;
        map["keyDisplay"] = shortcut.keyDisplay;
        map["editable"] = shortcut.editable;
        map["reason"] = reasonText(shortcut.reasonCode);
        map["conflict"] = shortcut.conflict;
        map["conflictCount"] = shortcut.conflictCount;
        map["sharedWith"] = shortcut.sharedWith;
        map["overridden"] = shortcut.overridden;
        map["created"] = shortcut.created;
        map["baseChord"] = shortcut.baseDisplay;
        m_bindingsCache.append(map);
    }

    m_totalCount = m_listed.size();
    QSet<QString> conflictChords;
    for (int index : m_listed)
        if (m_all.at(index).conflict)
            conflictChords.insert(m_all.at(index).chordKey);
    m_conflictCount = conflictChords.size();
}

Shortcut *Backend::shortcutAt(int liveIndex) {
    for (Shortcut &shortcut : m_all)
        if (shortcut.liveIndex == liveIndex)
            return &shortcut;
    return nullptr;
}

const Shortcut *Backend::shortcutAt(int liveIndex) const {
    for (const Shortcut &shortcut : m_all)
        if (shortcut.liveIndex == liveIndex)
            return &shortcut;
    return nullptr;
}

void Backend::beginCapture(int row) {
    if (m_capturing)
        return;
    if (!m_error.isEmpty()) {
        setStatus(m_error);
        return;
    }
    if (!m_blockError.isEmpty()) {
        setStatus(m_blockError);
        return;
    }
    if (row < 0 || row >= m_visible.size())
        return;

    const Shortcut &shortcut = m_all.at(m_visible.at(row));
    if (!shortcut.editable) {
        setStatus(reasonText(shortcut.reasonCode));
        return;
    }

    m_capturing = true;
    m_captureCreating = false;
    m_captureLiveIndex = shortcut.liveIndex;
    m_captureTitle = shortcut.title;
    m_captureCurrent = shortcut.chord;
    m_captureCandidate.clear();
    m_captureWrite.clear();
    m_captureKey.clear();
    m_captureDisplay.clear();
    m_captureHasCandidate = false;
    m_captureCanApply = false;
    m_captureCanSwap = false;
    m_captureConflicts.clear();
    m_captureMessage.clear();
    m_captureTargetLiveIndex = -1;
    emit capturingChanged();
    emit captureChanged();
}

bool Backend::captureKey(int key, int modifiers, const QString &text, int nativeScanCode) {
    if (!m_capturing)
        return false;
    const Shortcut *shortcut = m_captureLiveIndex >= 0 ? shortcutAt(m_captureLiveIndex) : nullptr;
    if (!shortcut && !m_captureCreating)
        return false;

    const CapturedChord chord = captureChord(key, modifiers, text, nativeScanCode, m_keys);
    if (!chord.ok)
        return false;

    m_captureCandidate = chord.display;
    m_captureWrite = chord.write;
    m_captureKey = QString::number(chord.modmask) + ":" + chord.key;
    m_captureDisplay = chord.display;
    m_captureHasCandidate = true;
    updateCaptureConflicts(chord);
    emit captureChanged();
    return true;
}

void Backend::updateCaptureConflicts(const CapturedChord &chord) {
    const Shortcut *selected = m_captureLiveIndex >= 0 ? shortcutAt(m_captureLiveIndex) : nullptr;
    if (!selected && !m_captureCreating)
        return;

    const QString candidateKey = QString::number(chord.modmask) + ":" + chord.key;
    m_captureConflicts.clear();
    m_captureTargetLiveIndex = -1;
    for (const Shortcut &other : m_all) {
        if (selected && other.liveIndex == selected->liveIndex)
            continue;
        if (other.chordKey != candidateKey)
            continue;
        QVariantMap map;
        map["title"] = other.title;
        map["description"] = other.description;
        map["chord"] = other.chord;
        map["action"] = other.action;
        map["editable"] = other.editable;
        map["reason"] = reasonText(other.reasonCode);
        map["liveIndex"] = other.liveIndex;
        m_captureConflicts.append(map);
        if (m_captureConflicts.size() == 1)
            m_captureTargetLiveIndex = other.liveIndex;
        else
            m_captureTargetLiveIndex = -1;
    }

    // A new shortcut without any modifier would swallow ordinary typing, so it
    // needs one of the four, unless it is a dedicated media/brightness key.
    const bool needsModifier = !selected && chord.modmask == 0
                               && !chord.key.startsWith("xf86");
    const bool same = selected && candidateKey == selected->chordKey;
    m_captureCanApply = !same && !needsModifier && m_captureConflicts.isEmpty()
                        && (selected ? selected->editable : true);
    m_captureCanSwap = false;
    if (!same && selected && m_captureConflicts.size() == 1
        && m_captureTargetLiveIndex >= 0) {
        const Shortcut *target = shortcutAt(m_captureTargetLiveIndex);
        m_captureCanSwap = target && target->editable;
    }

    if (same) {
        m_captureMessage = tr("That is the same shortcut.");
    } else if (needsModifier) {
        m_captureMessage = tr("Use at least one modifier (SUPER, CTRL, ALT or SHIFT).");
    } else if (m_captureConflicts.isEmpty()) {
        m_captureMessage.clear();
    } else if (m_captureCanSwap) {
        m_captureMessage = tr("This chord is taken. Swap the two shortcuts to keep both.");
    } else if (m_captureConflicts.size() == 1) {
        m_captureMessage = tr("This chord is already in use.");
    } else {
        m_captureMessage = tr("This chord is used by %n shortcuts.", "",
                              m_captureConflicts.size());
    }
}

void Backend::cancelCapture() {
    if (!m_capturing)
        return;
    m_capturing = false;
    m_captureLiveIndex = -1;
    m_captureTitle.clear();
    m_captureCurrent.clear();
    m_captureCandidate.clear();
    m_captureWrite.clear();
    m_captureKey.clear();
    m_captureDisplay.clear();
    m_captureHasCandidate = false;
    m_captureCanApply = false;
    m_captureCanSwap = false;
    m_captureConflicts.clear();
    m_captureMessage.clear();
    m_captureTargetLiveIndex = -1;
    m_captureCreating = false;
    emit capturingChanged();
    emit captureChanged();
    if (m_refreshPending) {
        m_refreshPending = false;
        refresh();
    }
}

void Backend::finishCapture() {
    m_capturing = false;
    m_captureLiveIndex = -1;
    m_captureTitle.clear();
    m_captureCurrent.clear();
    m_captureCandidate.clear();
    m_captureWrite.clear();
    m_captureKey.clear();
    m_captureDisplay.clear();
    m_captureHasCandidate = false;
    m_captureCanApply = false;
    m_captureCanSwap = false;
    m_captureConflicts.clear();
    m_captureMessage.clear();
    m_captureTargetLiveIndex = -1;
    m_captureCreating = false;
    emit capturingChanged();
    emit captureChanged();
    if (m_refreshPending) {
        m_refreshPending = false;
        refresh();
    }
}

QString Backend::makeBindLine(const QString &writeChord, const Shortcut &shortcut) const {
    if (writeChord.isEmpty() || shortcut.description.contains('\n'))
        return {};
    QString dispatcher;
    if (shortcut.kind == "exec") {
        dispatcher = luaQuote(shortcut.action);
    } else if (shortcut.kind == "lua" && shortcut.action.startsWith("hl.")
               && !shortcut.action.contains('\n')) {
        dispatcher = shortcut.action;
    } else {
        return {};
    }

    QString options;
    if (!optionIsEmpty(shortcut.options)) {
        const QString trimmed = shortcut.options.trimmed();
        if (!trimmed.startsWith('{') || !trimmed.endsWith('}'))
            return {};
        options = ", " + trimmed;
    }
    return "o.bind(" + luaQuote(writeChord) + ", "
           + (shortcut.description.isEmpty() ? QStringLiteral("nil") : luaQuote(shortcut.description))
           + ", " + dispatcher + options + ")";
}

void Backend::applyCapture() {
    if (!m_capturing || !m_captureHasCandidate || !m_captureCanApply)
        return;
    if (m_captureCreating) {
        m_createChord = m_captureDisplay;
        m_createWrite = m_captureWrite;
        m_createChordKey = m_captureKey;
        setCreateMessage({});
        updateCreateState();
        emit createChanged();
        finishCapture();
        return;
    }
    if (m_demo) {
        setCaptureMessage(tr("Demo mode does not change your configuration."));
        return;
    }

    const Shortcut *selected = shortcutAt(m_captureLiveIndex);
    if (!selected) {
        setCaptureMessage(tr("The shortcut is no longer available."));
        return;
    }

    QString readError;
    const QString oldText = readConfig(&readError);
    if (!readError.isEmpty()) {
        setCaptureMessage(readError);
        return;
    }

    QList<OverrideEntry> entries = m_overrides;
    for (int i = entries.size() - 1; i >= 0; --i) {
        const OverrideEntry &entry = entries.at(i);
        const bool match = selected->created
                               ? entry.created && entry.chord == selected->chord
                                     && entry.description == selected->description
                               : !entry.created && entry.baseRaw == selected->baseRaw
                                     && entry.description == selected->description;
        if (match)
            entries.removeAt(i);
    }

    if (m_captureKey != selected->baseKey) {
        OverrideEntry entry;
        entry.baseRaw = selected->baseRaw;
        entry.baseDisplay = selected->baseDisplay;
        entry.description = selected->description;
        entry.chord = m_captureDisplay;
        entry.created = selected->created;
        entry.bindLine = makeBindLine(m_captureWrite, *selected);
        if (entry.bindLine.isEmpty()) {
            setCaptureMessage(tr("This action can't be written back safely."));
            return;
        }
        entries.append(entry);
    }

    QString blockError;
    const QString newText = updateManagedBlock(oldText, entries, &blockError);
    if (newText.isEmpty() || !blockError.isEmpty()) {
        setCaptureMessage(blockError.isEmpty() ? tr("The configuration could not be written.")
                                               : blockError);
        return;
    }

    QList<ExpectedBind> expected;
    expected.append({selected->description, m_captureKey, selected->chordKey});
    QString error;
    if (!commitText(oldText, newText, expected, &error)) {
        setCaptureMessage(error);
        return;
    }

    m_overrides = entries;
    pushSnapshot(oldText.toUtf8(), newText.toUtf8(), selected->description);
    setPendingSelection(selected->description, m_captureDisplay);
    finishCapture();
    refresh();
    setStatus(tr("Shortcut applied."));
}

void Backend::swapCapture() {
    if (!m_capturing || !m_captureHasCandidate || !m_captureCanSwap)
        return;
    if (m_demo) {
        setCaptureMessage(tr("Demo mode does not change your configuration."));
        return;
    }

    const Shortcut *selected = shortcutAt(m_captureLiveIndex);
    const Shortcut *target = shortcutAt(m_captureTargetLiveIndex);
    if (!selected || !target) {
        setCaptureMessage(tr("One of the shortcuts is no longer available."));
        return;
    }
    if (selected->currentWriteKeys.isEmpty() || target->currentWriteKeys.isEmpty()) {
        setCaptureMessage(tr("This swap can't be written back safely."));
        return;
    }

    QString readError;
    const QString oldText = readConfig(&readError);
    if (!readError.isEmpty()) {
        setCaptureMessage(readError);
        return;
    }

    QList<OverrideEntry> entries = m_overrides;
    auto remove = [&entries](const Shortcut &shortcut) {
        for (int i = entries.size() - 1; i >= 0; --i) {
            const OverrideEntry &entry = entries.at(i);
            const bool match = shortcut.created
                                   ? entry.created && entry.chord == shortcut.chord
                                         && entry.description == shortcut.description
                                   : !entry.created && entry.baseRaw == shortcut.baseRaw
                                         && entry.description == shortcut.description;
            if (match)
                entries.removeAt(i);
        }
    };
    remove(*selected);
    remove(*target);

    auto appendMove = [&entries, this](const Shortcut &shortcut, const QString &writeChord,
                                       const QString &displayChord, const QString &chordKey) -> bool {
        if (chordKey == shortcut.baseKey)
            return true;
        OverrideEntry entry;
        entry.baseRaw = shortcut.baseRaw;
        entry.baseDisplay = shortcut.baseDisplay;
        entry.description = shortcut.description;
        entry.chord = displayChord;
        entry.created = shortcut.created;
        entry.bindLine = makeBindLine(writeChord, shortcut);
        if (entry.bindLine.isEmpty())
            return false;
        entries.append(entry);
        return true;
    };

    if (!appendMove(*selected, target->currentWriteKeys, target->chord, target->chordKey)
        || !appendMove(*target, selected->currentWriteKeys, selected->chord, selected->chordKey)) {
        setCaptureMessage(tr("This swap can't be written back safely."));
        return;
    }

    QString blockError;
    const QString newText = updateManagedBlock(oldText, entries, &blockError);
    if (newText.isEmpty() || !blockError.isEmpty()) {
        setCaptureMessage(blockError.isEmpty() ? tr("The configuration could not be written.")
                                               : blockError);
        return;
    }

    QList<ExpectedBind> expected;
    expected.append({selected->description, target->chordKey, selected->chordKey});
    expected.append({target->description, selected->chordKey, target->chordKey});
    QString error;
    if (!commitText(oldText, newText, expected, &error)) {
        setCaptureMessage(error);
        return;
    }

    m_overrides = entries;
    pushSnapshot(oldText.toUtf8(), newText.toUtf8(), selected->description);
    setPendingSelection(selected->description, target->chord);
    finishCapture();
    refresh();
    setStatus(tr("Shortcuts swapped."));
}

void Backend::deleteShortcut(int row) {
    if (m_capturing || m_creating)
        return;
    if (!m_error.isEmpty()) {
        setStatus(m_error);
        return;
    }
    if (!m_blockError.isEmpty()) {
        setStatus(m_blockError);
        return;
    }
    if (row < 0 || row >= m_visible.size())
        return;

    const Shortcut &shortcut = m_all.at(m_visible.at(row));
    if (!shortcut.editable) {
        setStatus(reasonText(shortcut.reasonCode));
        return;
    }
    if (m_demo) {
        setStatus(tr("Demo mode does not change your configuration."));
        return;
    }

    QString readError;
    const QString oldText = readConfig(&readError);
    if (!readError.isEmpty()) {
        setStatus(readError);
        return;
    }

    QList<OverrideEntry> entries = m_overrides;
    for (int i = entries.size() - 1; i >= 0; --i) {
        const OverrideEntry &entry = entries.at(i);
        const bool match = shortcut.created
                               ? entry.created && entry.chord == shortcut.chord
                                     && entry.description == shortcut.description
                               : !entry.created && !entry.removed
                                     && entry.baseRaw == shortcut.baseRaw
                                     && entry.description == shortcut.description;
        if (match)
            entries.removeAt(i);
    }

    // A shortcut that only lives in the managed block disappears with its
    // o.bind line. One that comes from elsewhere keeps an unbind, so the chord
    // stays free for the next shortcut.
    if (!shortcut.created) {
        OverrideEntry entry;
        entry.removed = true;
        entry.baseRaw = shortcut.baseRaw;
        entry.baseDisplay = shortcut.baseDisplay;
        entry.description = shortcut.description;
        entry.chord = shortcut.chord;
        entries.append(entry);
    }

    QString blockError;
    const QString newText = updateManagedBlock(oldText, entries, &blockError);
    if (!blockError.isEmpty()) {
        setStatus(blockError);
        return;
    }

    ExpectedBind expected;
    expected.description = shortcut.description;
    expected.newChordKey = shortcut.chordKey;
    expected.oldChordKey = shortcut.chordKey;
    expected.absent = true;

    QString error;
    if (!commitText(oldText, newText, {expected}, &error)) {
        setStatus(error);
        return;
    }

    const QString description = shortcut.description;
    const QString chord = shortcut.chord;
    m_overrides = entries;
    pushSnapshot(oldText.toUtf8(), newText.toUtf8(),
                 description.isEmpty() ? chord : description);
    refresh();
    setStatus(tr("Shortcut removed."));
}

void Backend::pushSnapshot(const QByteArray &before, const QByteArray &after,
                           const QString &description) {
    m_undo.append({before, after, description});
    while (m_undo.size() > 50)
        m_undo.removeFirst();
    m_redo.clear();
    emit undoChanged();
}

void Backend::undo() {
    if (m_undo.isEmpty()) {
        setStatus(tr("Nothing to undo."));
        return;
    }
    const Snapshot snapshot = m_undo.last();
    QFile file(m_configPath);
    if (!file.open(QIODevice::ReadOnly)) {
        setStatus(tr("%1 could not be read.").arg(configPath()));
        return;
    }
    const QByteArray current = file.readAll();
    file.close();
    if (current != snapshot.after) {
        setStatus(tr("bindings.lua changed outside Keybinds. Refresh before undoing."));
        refresh();
        return;
    }

    m_writing = true;
    QString error;
    backupConfig(current, &error);
    if (error.isEmpty())
        writeConfig(m_configPath, snapshot.before, &error);
    const bool reloaded = error.isEmpty() && reloadHyprland(&error);
    if (!reloaded) {
        QString restoreError;
        writeConfig(m_configPath, snapshot.after, &restoreError);
        reloadHyprland(nullptr);
        m_writing = false;
        setStatus(error.isEmpty() ? tr("The previous configuration was restored.")
                                  : error);
        return;
    }
    m_writing = false;
    m_undo.removeLast();
    m_redo.append(snapshot);
    emit undoChanged();
    setPendingSelection(snapshot.description, QString());
    refresh();
    setStatus(tr("Change undone."));
}

void Backend::redo() {
    if (m_redo.isEmpty()) {
        setStatus(tr("Nothing to redo."));
        return;
    }
    const Snapshot snapshot = m_redo.last();
    QFile file(m_configPath);
    if (!file.open(QIODevice::ReadOnly)) {
        setStatus(tr("%1 could not be read.").arg(configPath()));
        return;
    }
    const QByteArray current = file.readAll();
    file.close();
    if (current != snapshot.before) {
        setStatus(tr("bindings.lua changed outside Keybinds. Refresh before redoing."));
        refresh();
        return;
    }

    m_writing = true;
    QString error;
    backupConfig(current, &error);
    if (error.isEmpty())
        writeConfig(m_configPath, snapshot.after, &error);
    const bool reloaded = error.isEmpty() && reloadHyprland(&error);
    if (!reloaded) {
        QString restoreError;
        writeConfig(m_configPath, snapshot.before, &restoreError);
        reloadHyprland(nullptr);
        m_writing = false;
        setStatus(error.isEmpty() ? tr("The previous configuration was restored.")
                                  : error);
        return;
    }
    m_writing = false;
    m_redo.removeLast();
    m_undo.append(snapshot);
    emit undoChanged();
    setPendingSelection(snapshot.description, QString());
    refresh();
    setStatus(tr("Change reapplied."));
}

bool Backend::commitText(const QString &oldText, const QString &newText,
                         const QList<ExpectedBind> &expected, QString *error) {
    m_writing = true;
    const QByteArray oldBytes = oldText.toUtf8();
    const QByteArray newBytes = newText.toUtf8();

    QString failure;
    backupConfig(oldBytes, &failure);
    if (failure.isEmpty())
        writeConfig(m_configPath, newBytes, &failure);
    if (!failure.isEmpty()) {
        m_writing = false;
        if (error)
            *error = failure;
        return false;
    }

    if (!reloadHyprland(&failure)) {
        writeConfig(m_configPath, oldBytes, &failure);
        reloadHyprland(nullptr);
        m_writing = false;
        if (error) {
            *error = tr("Hyprland did not reload the new shortcut. The previous configuration was restored.%1")
                         .arg(failure.isEmpty() ? QString() : " " + failure);
        }
        return false;
    }

    if (!verifyBindings(expected, &failure)) {
        writeConfig(m_configPath, oldBytes, &failure);
        reloadHyprland(nullptr);
        m_writing = false;
        if (error) {
            *error = tr("Hyprland did not pick up the new shortcut. The previous configuration was restored.%1")
                         .arg(failure.isEmpty() ? QString() : " " + failure);
        }
        return false;
    }

    m_writing = false;
    return true;
}

bool Backend::reloadHyprland(QString *error) {
    if (m_hyprctl.isEmpty()) {
        if (error)
            *error = tr("hyprctl was not found.");
        return false;
    }
    bool ok = false;
    QByteArray processError;
    run(m_hyprctl, {"reload"}, 5000, &ok, &processError);
    if (!ok) {
        if (error)
            *error = QString::fromUtf8(processError).trimmed();
        return false;
    }
    QThread::msleep(180);
    return true;
}

bool Backend::verifyBindings(const QList<ExpectedBind> &expected, QString *error) {
    QString lastError;
    const int attempts = 8;
    for (int attempt = 0; attempt < attempts; ++attempt) {
        bool ok = false;
        const QByteArray output = run(m_hyprctl, {"-j", "binds"}, 5000, &ok);
        if (ok) {
            const QJsonDocument document = QJsonDocument::fromJson(output);
            if (document.isArray()) {
                bool allPresent = true;
                for (const ExpectedBind &want : expected) {
                    bool present = false;
                    bool stale = false;
                    for (const QJsonValue &value : document.array()) {
                        const QJsonObject object = value.toObject();
                        QString key = object.value("key").toString();
                        const int keycode = object.value("keycode").toInt();
                        if (key.isEmpty() && keycode != 0)
                            key = "code:" + QString::number(keycode);
                        if (key.isEmpty())
                            continue;
                        const QString chordKey = QString::number(object.value("modmask").toInt())
                                                 + ":" + m_keys.canonical(key);
                        if (!want.description.isEmpty()
                            && object.value("description").toString() != want.description) {
                            continue;
                        }
                        if (chordKey == want.newChordKey)
                            present = true;
                        if (want.oldChordKey != want.newChordKey
                            && chordKey == want.oldChordKey)
                            stale = true;
                    }
                    if (want.absent) {
                        if (present)
                            allPresent = false;
                        continue;
                    }
                    if (!present)
                        allPresent = false;
                    if (stale)
                        allPresent = false;
                }
                if (allPresent)
                    return true;
                lastError = tr("The live shortcut list still shows the old chord.");
            }
        }
        if (attempt + 1 < attempts)
            QThread::msleep(150);
    }
    if (error)
        *error = lastError;
    return false;
}

bool Backend::writeConfig(const QString &path, const QByteArray &data, QString *error) const {
    const QFile::Permissions permissions = QFile::permissions(path);
    QSaveFile file(path);
    if (!file.open(QIODevice::WriteOnly)) {
        if (error)
            *error = tr("%1 could not be opened for writing.").arg(path);
        return false;
    }
    if (file.write(data) != data.size()) {
        file.cancelWriting();
        if (error)
            *error = tr("%1 could not be written.").arg(path);
        return false;
    }
    if (!file.commit()) {
        if (error)
            *error = tr("%1 could not be saved.").arg(path);
        return false;
    }
    if (permissions != QFile::Permissions())
        QFile::setPermissions(path, permissions);
    return true;
}

bool Backend::backupConfig(const QByteArray &contents, QString *error) const {
    if (contents.isEmpty())
        return true;
    const QString directory = m_stateDir + "/backups";
    if (!QDir().mkpath(directory)) {
        if (error)
            *error = tr("The backup folder %1 could not be created.").arg(directory);
        return false;
    }
    const QString name = "bindings.lua."
                         + QDateTime::currentDateTime().toString("yyyyMMdd-HHmmss-zzz")
                         + ".bak";
    QFile file(directory + "/" + name);
    if (!file.open(QIODevice::WriteOnly) || file.write(contents) != contents.size()) {
        if (error)
            *error = tr("A backup of bindings.lua could not be written.");
        return false;
    }
    file.close();
    pruneBackups();
    return true;
}

void Backend::pruneBackups() const {
    QDir directory(m_stateDir + "/backups");
    const auto names = directory.entryList({"bindings.lua.*.bak"}, QDir::Files, QDir::Name);
    if (names.size() <= 20)
        return;
    for (int i = 0; i < names.size() - 20; ++i)
        directory.remove(names.at(i));
}

void Backend::watchConfig() {
    if (m_demo)
        return;
    const auto paths = m_watcher.files() + m_watcher.directories();
    if (!paths.isEmpty())
        m_watcher.removePaths(paths);

    const QString directory = QFileInfo(m_configPath).absolutePath();
    if (QFileInfo::exists(directory))
        m_watcher.addPath(directory);
    if (QFileInfo::exists(m_configPath))
        m_watcher.addPath(m_configPath);
    const QString hyprland = QDir::homePath() + "/.config/hypr/hyprland.lua";
    if (QFileInfo::exists(hyprland))
        m_watcher.addPath(hyprland);
}

void Backend::setPendingSelection(const QString &description, const QString &chord) {
    m_pendingDescription = description;
    m_pendingChord = chord;
    m_hasPendingSelection = true;
}

void Backend::emitPendingSelection() {
    if (!m_hasPendingSelection)
        return;
    m_hasPendingSelection = false;
    const QString description = m_pendingDescription;
    const QString chord = m_pendingChord;
    m_pendingDescription.clear();
    m_pendingChord.clear();
    for (int index : m_visible) {
        const Shortcut &shortcut = m_all.at(index);
        if ((!description.isEmpty() && shortcut.description == description)
            || (description.isEmpty() && shortcut.chord == chord)) {
            emit selectionRequested(shortcut.description, shortcut.chord);
            return;
        }
    }
}

QByteArray Backend::run(const QString &program, const QStringList &arguments, int timeout,
                        bool *ok, QByteArray *standardError) const {
    if (ok)
        *ok = false;
    if (program.isEmpty())
        return {};
    QProcess process;
    process.start(program, arguments);
    if (!process.waitForStarted(1000))
        return {};
    if (!process.waitForFinished(timeout)) {
        process.kill();
        process.waitForFinished(1000);
        return {};
    }
    if (standardError)
        *standardError = process.readAllStandardError();
    if (process.exitStatus() != QProcess::NormalExit || process.exitCode() != 0)
        return process.readAllStandardOutput();
    if (ok)
        *ok = true;
    return process.readAllStandardOutput();
}

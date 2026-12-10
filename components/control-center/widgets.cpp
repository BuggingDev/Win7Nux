#include "widgets.h"

#include <QDBusConnection>
#include <QDBusMessage>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRegularExpression>
#include <QSaveFile>

namespace {

constexpr auto maxBackupSize = 128 * 1024;

// Both operations walk the same order so instances of a gadget type can
// be matched even after the IDs were reallocated on another installation.
const auto listWidgets = QStringLiteral(R"JS(
    var gadgets = [];
    desktops().concat(panels()).forEach(function (container) {
        container.widgets().forEach(function (widget) {
            if (/^org\.win7nux\.gadget\.[a-z0-9-]+$/.test(widget.type))
                gadgets.push(widget);
        });
    });
    gadgets.sort(function (a, b) { return a.id - b.id; });
)JS");

QJsonDocument evaluate(const QString &script, QString &error)
{
    auto call = QDBusMessage::createMethodCall(QStringLiteral("org.kde.plasmashell"),
        QStringLiteral("/PlasmaShell"), QStringLiteral("org.kde.PlasmaShell"),
        QStringLiteral("evaluateScript"));
    call << listWidgets + script;
    const auto reply = QDBusConnection::sessionBus().call(call, QDBus::Block, 5000);
    if (reply.type() == QDBusMessage::ErrorMessage) {
        error = reply.errorMessage();
        return {};
    }
    QJsonParseError parse;
    const auto doc = QJsonDocument::fromJson(reply.arguments().value(0).toString().trimmed().toUtf8(), &parse);
    if (parse.error != QJsonParseError::NoError)
        error = QStringLiteral("Plasma returned an invalid gadget response.");
    return doc;
}

bool validGadgets(const QJsonArray &gadgets)
{
    static const QRegularExpression plugin(QStringLiteral("^org\\.win7nux\\.gadget\\.[a-z0-9-]+$"));
    static const QRegularExpression key(QStringLiteral("^[A-Za-z0-9_][A-Za-z0-9_.-]{0,63}$"));
    if (gadgets.size() > 128)
        return false;
    for (const auto entry : gadgets) {
        const auto item = entry.toObject();
        if (!plugin.match(item.value(QStringLiteral("plugin")).toString()).hasMatch() ||
            !item.value(QStringLiteral("settings")).isObject())
            return false;
        const auto config = item.value(QStringLiteral("settings")).toObject();
        for (auto it = config.begin(); it != config.end(); ++it) {
            if (!key.match(it.key()).hasMatch() || it.key() == QStringLiteral("__proto__") ||
                !(it.value().isString() || it.value().isDouble() || it.value().isBool()))
                return false;
        }
    }
    return true;
}

} // namespace

WidgetBackupResult exportWidgets(const QString &path)
{
    WidgetBackupResult result;
    const auto widgets = evaluate(QStringLiteral(R"JS(
        print(JSON.stringify(gadgets.map(function (widget) {
            widget.currentConfigGroup = ["General"];
            var settings = Object.create(null);
            widget.configKeys.forEach(function (key) {
                settings[key] = widget.readConfig(key, "");
            });
            return {plugin: widget.type, settings: settings};
        })));
    )JS"), result.error);
    if (!result.error.isEmpty() || !widgets.isArray())
        return {result.error.isEmpty() ? QStringLiteral("Invalid gadget list.") : result.error};
    const auto data = QJsonDocument(QJsonObject{
        {QStringLiteral("version"), 1}, {QStringLiteral("gadgets"), widgets.array()}
    }).toJson();
    if (data.size() > maxBackupSize || !validGadgets(widgets.array()))
        return {QStringLiteral("The gadget settings exceed the backup format limits.")};
    QSaveFile file(path);
    if (!file.open(QIODevice::WriteOnly) || !file.setPermissions(QFile::ReadOwner | QFile::WriteOwner) ||
        file.write(data) != data.size() || !file.commit())
        return {file.errorString()};
    return {{}, int(widgets.array().size())};
}

WidgetBackupResult importWidgets(const QString &path)
{
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly))
        return {file.errorString()};
    const auto data = file.read(maxBackupSize + 1);
    const auto doc = QJsonDocument::fromJson(data).object();
    const auto widgets = doc.value(QStringLiteral("gadgets"));
    if (data.size() > maxBackupSize || doc.value(QStringLiteral("version")).toInt() != 1 ||
        !widgets.isArray() || !validGadgets(widgets.toArray()))
        return {QStringLiteral("Choose a valid Win7Nux gadget backup.")};

    const auto payload = QString::fromUtf8(QJsonDocument(widgets.toArray()).toJson(QJsonDocument::Compact));
    WidgetBackupResult result;
    const auto applied = evaluate(QStringLiteral("var backup = ") + payload + QStringLiteral(R"JS(;
        var remaining = gadgets.slice();
        var count = 0;
        backup.forEach(function (item) {
            var index = remaining.findIndex(function (widget) { return widget.type === item.plugin; });
            if (index < 0)
                return;
            var widget = remaining.splice(index, 1)[0];
            widget.currentConfigGroup = ["General"];
            Object.keys(item.settings).forEach(function (key) {
                widget.writeConfig(key, item.settings[key]);
            });
            widget.reloadConfig();
            count++;
        });
        print(JSON.stringify({count: count, skipped: backup.length - count}));
    )JS"), result.error);
    if (!result.error.isEmpty())
        return result;
    if (!applied.isObject())
        return {QStringLiteral("Plasma did not report the imported gadget settings.")};
    result.count = applied.object().value(QStringLiteral("count")).toInt();
    result.skipped = applied.object().value(QStringLiteral("skipped")).toInt();
    return result;
}

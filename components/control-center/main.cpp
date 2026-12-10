#include "widgets.h"

#include <QApplication>
#include <QComboBox>
#include <QCoreApplication>
#include <QDialog>
#include <QFileDialog>
#include <QFontDatabase>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QIcon>
#include <QLabel>
#include <QLocale>
#include <QMessageBox>
#include <QPlainTextEdit>
#include <QProcess>
#include <QPushButton>
#include <QTimer>
#include <QVBoxLayout>

#include <cstdio>

namespace {

QString text(const char *english, const char *turkish)
{
    return QString::fromUtf8(QLocale().language() == QLocale::Turkish ? turkish : english);
}

QString backupMessage(bool importing, const WidgetBackupResult &result)
{
    if (importing) {
        return text("%1 gadget settings imported. %2 gadget instances missing.",
                    "%1 aracın ayarları içe aktarıldı. %2 araç oturumda bulunamadı.")
            .arg(result.count).arg(result.skipped);
    }
    return text("Settings exported for %1 gadgets.", "%1 aracın ayarları dışa aktarıldı.").arg(result.count);
}

void runMaintenance(QWidget *window, const QString &command)
{
    if (!QProcess::startDetached(QStringLiteral("konsole"),
        {QStringLiteral("--hold"), QStringLiteral("-e"), QStringLiteral("win7nux"), command})) {
        QMessageBox::warning(window, QStringLiteral("Win7Nux"),
            text("Konsole could not be opened.", "Konsole açılamadı."));
    }
}

void chooseBackup(QWidget *window, bool importing)
{
    const auto filter = text("Win7Nux gadget backup (*.json)", "Win7Nux araç yedeği (*.json)");
    auto path = importing
        ? QFileDialog::getOpenFileName(window, text("Import settings", "Ayarları içe aktar"), {}, filter)
        : QFileDialog::getSaveFileName(window, text("Export settings", "Ayarları dışa aktar"),
            QStringLiteral("win7nux-gadgets.json"), filter);
    if (path.isEmpty())
        return;
    if (!importing && !path.endsWith(QStringLiteral(".json"), Qt::CaseInsensitive))
        path += QStringLiteral(".json");
    if (importing && QMessageBox::question(window, QStringLiteral("Win7Nux"),
        text("Apply the saved settings to the gadgets in this session?",
             "Yedek ayarları bu oturumdaki araçlara uygulamak ister misin?")) != QMessageBox::Yes)
        return;
    const auto result = importing ? importWidgets(path) : exportWidgets(path);
    if (result.error.isEmpty())
        QMessageBox::information(window, QStringLiteral("Win7Nux"), backupMessage(importing, result));
    else
        QMessageBox::warning(window, QStringLiteral("Win7Nux"), result.error);
}

} // namespace

int main(int argc, char **argv)
{
    if (argc == 4 && QByteArray(argv[1]) == "--widgets") {
        QCoreApplication app(argc, argv);
        const bool importing = QByteArray(argv[2]) == "import";
        if (!importing && QByteArray(argv[2]) != "export")
            return 2;
        const auto path = QString::fromLocal8Bit(argv[3]);
        const auto result = importing ? importWidgets(path) : exportWidgets(path);
        if (!result.error.isEmpty()) {
            fprintf(stderr, "%s\n", qPrintable(result.error));
            return 1;
        }
        printf("%s\n", qPrintable(backupMessage(importing, result)));
        return 0;
    }

    QApplication app(argc, argv);
    app.setApplicationName(QStringLiteral("Win7Nux"));
    app.setDesktopFileName(QStringLiteral("win7nux-center"));
    QDialog window;
    window.setWindowTitle(app.applicationName());
    window.setWindowIcon(QIcon::fromTheme(QStringLiteral("preferences-system")));
    window.resize(535, 440);

    auto *layout = new QVBoxLayout(&window);
    auto *maintenance = new QGroupBox(text("System maintenance", "Sistem bakımı"), &window);
    auto *maintenanceLayout = new QVBoxLayout(maintenance);
    auto *status = new QPlainTextEdit(maintenance);
    status->setReadOnly(true);
    status->setFont(QFontDatabase::systemFont(QFontDatabase::FixedFont));
    status->setPlaceholderText(text("Loading status…", "Durum yükleniyor…"));
    maintenanceLayout->addWidget(status, 1);
    auto *actions = new QHBoxLayout;
    auto *refresh = new QPushButton(text("Refresh status", "Durumu yenile"), maintenance);
    actions->addWidget(refresh);
    for (const auto &item : {
             qMakePair("repair", text("Repair", "Onar")),
             qMakePair("rollback", text("Roll back", "Geri al")),
             qMakePair("update", text("Update", "Güncelle"))}) {
        auto *button = new QPushButton(item.second, maintenance);
        const auto command = QString::fromLatin1(item.first);
        QObject::connect(button, &QPushButton::clicked, &window,
            [&window, command] { runMaintenance(&window, command); });
        actions->addWidget(button);
    }
    maintenanceLayout->addLayout(actions);
    layout->addWidget(maintenance, 1);

    auto *profileBox = new QGroupBox(text("Desktop profile", "Masaüstü profili"), &window);
    auto *profileLayout = new QHBoxLayout(profileBox);
    auto *profile = new QComboBox(profileBox);
    profile->addItem(text("Daily — file content search", "Günlük · Dosya içeriği arama"), QStringLiteral("daily"));
    profile->addItem(text("Light — file indexing off", "Hafif · Dosya indeksleme kapalı"), QStringLiteral("light"));
    auto *apply = new QPushButton(text("Apply", "Uygula"), profileBox);
    profileLayout->addWidget(profile, 1);
    profileLayout->addWidget(apply);
    layout->addWidget(profileBox);

    auto *gadgetBox = new QGroupBox(text("Gadget settings", "Masaüstü araç ayarları"), &window);
    auto *gadgetLayout = new QHBoxLayout(gadgetBox);
    auto *exportButton = new QPushButton(text("Export…", "Dışa aktar…"), gadgetBox);
    auto *importButton = new QPushButton(text("Import…", "İçe aktar…"), gadgetBox);
    gadgetLayout->addWidget(exportButton);
    gadgetLayout->addWidget(importButton);
    layout->addWidget(gadgetBox);

    auto *statusProcess = new QProcess(&window);
    QObject::connect(statusProcess, &QProcess::finished, &window, [=](int code, QProcess::ExitStatus exit) {
        status->setPlainText(QString::fromUtf8(code == 0 && exit == QProcess::NormalExit
            ? statusProcess->readAllStandardOutput() : statusProcess->readAllStandardError()).trimmed());
    });
    QObject::connect(statusProcess, &QProcess::errorOccurred, &window, [=] {
        status->setPlainText(statusProcess->errorString());
    });
    const auto refreshStatus = [=] {
        if (statusProcess->state() == QProcess::NotRunning)
            statusProcess->start(QStringLiteral("win7nux"), {QStringLiteral("status")});
    };
    QObject::connect(refresh, &QPushButton::clicked, &window, refreshStatus);

    auto *profileProcess = new QProcess(&window);
    QObject::connect(profileProcess, &QProcess::finished, &window, [=, &window](int code, QProcess::ExitStatus) {
        apply->setEnabled(true);
        if (code != 0)
            QMessageBox::warning(&window, QStringLiteral("Win7Nux"),
                QString::fromUtf8(profileProcess->readAllStandardError()));
        refreshStatus();
    });
    QObject::connect(profileProcess, &QProcess::errorOccurred, &window, [=] {
        apply->setEnabled(true);
        status->setPlainText(profileProcess->errorString());
    });
    QObject::connect(apply, &QPushButton::clicked, &window, [=] {
        apply->setEnabled(false);
        profileProcess->start(QStringLiteral("win7nux"), {QStringLiteral("profile"), profile->currentData().toString()});
    });
    QObject::connect(exportButton, &QPushButton::clicked, &window, [&window] { chooseBackup(&window, false); });
    QObject::connect(importButton, &QPushButton::clicked, &window, [&window] { chooseBackup(&window, true); });

    QProcess currentProfile;
    currentProfile.start(QStringLiteral("win7nux"), {QStringLiteral("profile")});
    if (currentProfile.waitForFinished(500)) {
        const int index = profile->findData(QString::fromUtf8(currentProfile.readAllStandardOutput()).trimmed());
        if (index >= 0)
            profile->setCurrentIndex(index);
    }
    refreshStatus();
    window.show();
    if (app.arguments().contains(QStringLiteral("--check")))
        QTimer::singleShot(100, &app, &QApplication::quit);
    return app.exec();
}

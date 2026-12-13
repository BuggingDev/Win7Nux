#include "widgets.h"

#include <QApplication>
#include <QClipboard>
#include <QComboBox>
#include <QCoreApplication>
#include <QDialog>
#include <QDialogButtonBox>
#include <QFileDialog>
#include <QFileInfo>
#include <QFontMetrics>
#include <QFrame>
#include <QFutureWatcher>
#include <QHBoxLayout>
#include <QIcon>
#include <QLabel>
#include <QLocale>
#include <QMessageBox>
#include <QPlainTextEdit>
#include <QPointer>
#include <QProcess>
#include <QPushButton>
#include <QTimer>
#include <QVBoxLayout>
#include <QtConcurrent>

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
    QStringList arguments;
    // Addon-only installations may not have the Command Prompt profile.
    if (QFileInfo::exists(QStringLiteral("/usr/local/share/konsole/CommandPrompt.profile")))
        arguments << QStringLiteral("--profile") << QStringLiteral("CommandPrompt") << QStringLiteral("--hide-tabbar")
                  << QStringLiteral("--hide-menubar") << QStringLiteral("--hide-toolbars");
    arguments << QStringLiteral("--hold") << QStringLiteral("-e") << QStringLiteral("win7nux") << command;
    if (!QProcess::startDetached(QStringLiteral("konsole"), arguments)) {
        QMessageBox::warning(window, QStringLiteral("Win7Nux"),
            text("Konsole could not be opened.", "Konsole açılamadı."));
    }
}

void chooseBackup(QWidget *window, QWidget *controls, bool importing)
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
    // Plasma may take several seconds to answer. Only lock the two backup
    // buttons while the file and D-Bus work runs off the GUI thread.
    controls->setEnabled(false);
    auto *job = new QFutureWatcher<WidgetBackupResult>(window);
    QObject::connect(job, &QFutureWatcher<WidgetBackupResult>::finished, window, [=] {
        const auto result = job->result();
        job->deleteLater();
        controls->setEnabled(true);
        if (result.error.isEmpty())
            QMessageBox::information(window, QStringLiteral("Win7Nux"), backupMessage(importing, result));
        else
            QMessageBox::warning(window, QStringLiteral("Win7Nux"), result.error);
    });
    job->setFuture(QtConcurrent::run([=] { return importing ? importWidgets(path) : exportWidgets(path); }));
}

// Windows 7 Control Panel section headings, with the system's own controls.
void addHeading(QVBoxLayout *layout, const QString &title)
{
    auto *row = new QHBoxLayout;
    auto *label = new QLabel(title);
    label->setStyleSheet(QStringLiteral("color: #003399; font-size: 11pt"));
    auto *rule = new QFrame;
    rule->setFixedHeight(1);
    rule->setStyleSheet(QStringLiteral("background: #d5dfe5"));
    row->addWidget(label);
    row->addWidget(rule, 1);
    layout->addLayout(row);
}

void showStatus(QPlainTextEdit *view, const QString &output)
{
    // Replace CLI padding with a tab stop sized for the translated labels.
    auto lines = output.split(QLatin1Char('\n'));
    const auto metrics = view->fontMetrics();
    int width = 0;
    for (auto &line : lines) {
        const auto split = line.indexOf(QLatin1Char(':'));
        if (split < 0)
            continue;
        const auto label = line.left(split + 1);
        width = qMax(width, metrics.horizontalAdvance(label));
        line = label + QLatin1Char('\t') + line.mid(split + 1).trimmed();
    }
    view->setTabStopDistance(width + metrics.height());
    view->setPlainText(lines.join(QLatin1Char('\n')));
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
    window.resize(535, 470);

    auto *outer = new QVBoxLayout(&window);
    outer->setContentsMargins(0, 0, 0, 0);
    outer->setSpacing(0);
    auto *page = new QWidget(&window);
    page->setObjectName(QStringLiteral("controlPage"));
    page->setStyleSheet(QStringLiteral("#controlPage { background: white; border-bottom: 1px solid #d5d5d5 }"));
    outer->addWidget(page, 1);
    auto *layout = new QVBoxLayout(page);
    layout->setContentsMargins(20, 16, 20, 18);
    layout->setSpacing(8);
    addHeading(layout, text("System maintenance", "Sistem bakımı"));
    auto *status = new QPlainTextEdit(page);
    status->setReadOnly(true);
    status->setFrameShape(QFrame::NoFrame);
    status->setPlaceholderText(text("Loading status…", "Durum yükleniyor…"));
    layout->addWidget(status, 1);
    auto *actions = new QHBoxLayout;
    auto *refresh = new QPushButton(text("Refresh status", "Durumu yenile"), page);
    refresh->setShortcut(QKeySequence(Qt::Key_F5));
    refresh->setToolTip(QStringLiteral("F5"));
    actions->addWidget(refresh);
    auto *copy = new QPushButton(text("Copy status", "Durumu kopyala"), page);
    copy->setEnabled(false);
    actions->addWidget(copy);
    QObject::connect(copy, &QPushButton::clicked, status, [status] {
        QApplication::clipboard()->setText(status->toPlainText());
    });
    for (const auto &item : {
             qMakePair("repair", text("Repair", "Onar")),
             qMakePair("rollback", text("Roll back", "Geri al")),
             qMakePair("update", text("Update", "Güncelle"))}) {
        auto *button = new QPushButton(item.second, page);
        const auto command = QString::fromLatin1(item.first);
        QObject::connect(button, &QPushButton::clicked, &window,
            [&window, command] { runMaintenance(&window, command); });
        actions->addWidget(button);
    }
    layout->addLayout(actions);

    layout->addSpacing(6);
    addHeading(layout, text("Desktop profile", "Masaüstü profili"));
    auto *profileLayout = new QHBoxLayout;
    auto *profile = new QComboBox(page);
    profile->addItem(text("Daily — file content search", "Günlük · Dosya içeriği arama"), QStringLiteral("daily"));
    profile->addItem(text("Light — file indexing off", "Hafif · Dosya indeksleme kapalı"), QStringLiteral("light"));
    profile->setPlaceholderText(text("Loading profile…", "Profil yükleniyor…"));
    profile->setCurrentIndex(-1);
    auto *apply = new QPushButton(text("Apply", "Uygula"), page);
    apply->setEnabled(false);
    profileLayout->addWidget(profile, 1);
    profileLayout->addWidget(apply);
    auto *daily = new QPushButton(text("Check apps", "Uygulamaları denetle"), page);
    daily->setToolTip(text("Check everyday tools and file associations", "Günlük araçları ve dosya ilişkilerini denetle"));
    QObject::connect(daily, &QPushButton::clicked, &window,
        [&window] { runMaintenance(&window, QStringLiteral("daily")); });
    profileLayout->addWidget(daily);
    layout->addLayout(profileLayout);

    layout->addSpacing(6);
    addHeading(layout, text("Gadget settings", "Masaüstü araç ayarları"));
    auto *gadgetBox = new QWidget(page);
    auto *gadgetLayout = new QHBoxLayout(gadgetBox);
    gadgetLayout->setContentsMargins(0, 0, 0, 0);
    auto *exportButton = new QPushButton(text("Export…", "Dışa aktar…"), gadgetBox);
    auto *importButton = new QPushButton(text("Import…", "İçe aktar…"), gadgetBox);
    gadgetLayout->addWidget(exportButton);
    gadgetLayout->addWidget(importButton);
    layout->addWidget(gadgetBox);
    auto *footer = new QDialogButtonBox(QDialogButtonBox::Close, &window);
    footer->setContentsMargins(12, 10, 12, 10);
    footer->button(QDialogButtonBox::Close)->setText(text("Close", "Kapat"));
    QObject::connect(footer, &QDialogButtonBox::rejected, &window, &QDialog::reject);
    outer->addWidget(footer);

    auto *statusProcess = new QProcess(&window);
    // QPointer guards: closing the window destroys the widgets while a
    // child QProcess destructor still delivers stateChanged/finished on
    // its way out, and the slots must not touch the dead widgets then.
    QObject::connect(statusProcess, &QProcess::stateChanged, &window,
                     [refresh=QPointer(refresh), copy=QPointer(copy), status=QPointer(status)](QProcess::ProcessState state) {
        if (!refresh || !copy || !status)
            return;
        const bool idle = state == QProcess::NotRunning;
        refresh->setEnabled(idle);
        copy->setEnabled(idle && !status->toPlainText().isEmpty());
    });
    QObject::connect(status, &QPlainTextEdit::textChanged, &window,
                     [copy=QPointer(copy), status=QPointer(status), statusProcess] {
        if (!copy || !status)
            return;
        copy->setEnabled(statusProcess->state() == QProcess::NotRunning && !status->toPlainText().isEmpty());
    });
    QObject::connect(statusProcess, &QProcess::finished, &window,
                     [status=QPointer(status), statusProcess](int code, QProcess::ExitStatus exit) {
        if (!status)
            return;
        if (code == 0 && exit == QProcess::NormalExit)
            showStatus(status, QString::fromUtf8(statusProcess->readAllStandardOutput()).trimmed());
        else
            status->setPlainText(QString::fromUtf8(statusProcess->readAllStandardError()).trimmed());
    });
    QObject::connect(statusProcess, &QProcess::errorOccurred, &window,
                     [status=QPointer(status), statusProcess] {
        if (status)
            status->setPlainText(statusProcess->errorString());
    });
    const auto refreshStatus = [=] {
        if (statusProcess->state() == QProcess::NotRunning)
            statusProcess->start(QStringLiteral("win7nux"), {QStringLiteral("status")});
    };
    QObject::connect(refresh, &QPushButton::clicked, &window, refreshStatus);

    auto *profileProcess = new QProcess(&window);
    QObject::connect(profile, &QComboBox::currentIndexChanged, apply, [=](int index) {
        apply->setEnabled(index >= 0 && profileProcess->state() == QProcess::NotRunning);
    });
    QObject::connect(profileProcess, &QProcess::finished, &window,
                     [apply=QPointer(apply), profileProcess, statusProcess, refreshStatus, &window](int code, QProcess::ExitStatus) {
        if (!apply)
            return;
        apply->setEnabled(true);
        if (code != 0)
            QMessageBox::warning(&window, QStringLiteral("Win7Nux"),
                QString::fromUtf8(profileProcess->readAllStandardError()));
        // The initial status may still contain the profile from before Apply.
        if (statusProcess->state() == QProcess::NotRunning)
            refreshStatus();
        else
            QObject::connect(statusProcess, &QProcess::finished, &window, refreshStatus, Qt::SingleShotConnection);
    });
    QObject::connect(profileProcess, &QProcess::errorOccurred, &window,
                     [apply=QPointer(apply), status=QPointer(status), profileProcess] {
        if (apply)
            apply->setEnabled(true);
        if (status)
            status->setPlainText(profileProcess->errorString());
    });
    QObject::connect(apply, &QPushButton::clicked, &window, [=] {
        apply->setEnabled(false);
        profileProcess->start(QStringLiteral("win7nux"), {QStringLiteral("profile"), profile->currentData().toString()});
    });
    QObject::connect(exportButton, &QPushButton::clicked, &window, [&window, gadgetBox] { chooseBackup(&window, gadgetBox, false); });
    QObject::connect(importButton, &QPushButton::clicked, &window, [&window, gadgetBox] { chooseBackup(&window, gadgetBox, true); });

    auto *currentProfile = new QProcess(&window);
    const auto profileUnavailable = [profile=QPointer(profile)] {
        if (profile)
            profile->setPlaceholderText(text("Choose a profile", "Profil seçin"));
    };
    QObject::connect(currentProfile, &QProcess::errorOccurred, &window, profileUnavailable);
    QObject::connect(currentProfile, &QProcess::finished, &window,
                     [profile=QPointer<QComboBox>(profile), currentProfile, profileUnavailable](int code, QProcess::ExitStatus exit) {
        if (!profile)
            return;
        // A user's choice while the query was running takes precedence.
        if (profile->currentIndex() >= 0)
            return;
        if (code != 0 || exit != QProcess::NormalExit) {
            profileUnavailable();
            return;
        }
        profile->setPlaceholderText(text("System defaults", "Sistem varsayılanları"));
        profile->setCurrentIndex(profile->findData(QString::fromUtf8(currentProfile->readAllStandardOutput()).trimmed()));
    });
    window.show();
    currentProfile->start(QStringLiteral("win7nux"), {QStringLiteral("profile")});
    refreshStatus();
    if (app.arguments().contains(QStringLiteral("--check"))) {
        // Quit only once the queries have finished (and always quit in the
        // end): destroying the window over still-running QProcess children
        // races their signal delivery against widget destruction.
        const auto quitWhenIdle = [&app, statusProcess, profileProcess, currentProfile] {
            if (statusProcess->state() == QProcess::NotRunning
                && profileProcess->state() == QProcess::NotRunning
                && currentProfile->state() == QProcess::NotRunning)
                app.quit();
        };
        for (const QProcess *process : {statusProcess, profileProcess, currentProfile}) {
            QObject::connect(process, &QProcess::stateChanged, &window,
                    [quitWhenIdle](QProcess::ProcessState state) {
                if (state == QProcess::NotRunning)
                    quitWhenIdle();
            });
        }
        QTimer::singleShot(15000, &app, &QApplication::quit);
        quitWhenIdle();
    }
    return app.exec();
}

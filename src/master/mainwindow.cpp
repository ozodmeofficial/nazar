#include "master/mainwindow.h"

#include "common/bytesconv.h"
#include "common/identity.h"
#include "core/classkey.h"
#include "master/computer.h"
#include "master/computermanager.h"
#include "master/computerview.h"
#include "master/demobroadcaster.h"
#include "master/filesender.h"
#include "master/keydialog.h"
#include "master/remotewindow.h"

#include <QAction>
#include <QApplication>
#include <QCloseEvent>
#include <QDateTime>
#include <QDir>
#include <QDockWidget>
#include <QFileDialog>
#include <QHBoxLayout>
#include <QInputDialog>
#include <QLabel>
#include <QLineEdit>
#include <QListView>
#include <QListWidget>
#include <QMenu>
#include <QMessageBox>
#include <QProcess>
#include <QProgressBar>
#include <QPushButton>
#include <QRegularExpression>
#include <QSlider>
#include <QStandardPaths>
#include <QStatusBar>
#include <QTimer>
#include <QToolBar>
#include <QToolButton>
#include <QVBoxLayout>

namespace nazar {

namespace {
const QString kSeedKey = QStringLiteral("teacher/seed");
} // namespace

MainWindow::MainWindow(QWidget* parent)
    : QMainWindow(parent), m_settings(QStringLiteral("Nazar"), QStringLiteral("Master"))
{
    setWindowTitle(tr("Nazar — Ustoz paneli"));
    resize(1280, 800);
}

MainWindow::~MainWindow() = default;

bool MainWindow::initialize()
{
    const bool firstRun = !m_settings.contains(kSeedKey);
    m_teacher = identity::loadOrCreate(m_settings, kSeedKey);
    const core::Bytes fp = core::classkey::fingerprint(m_teacher.pub);
    m_classKey = QString::fromStdString(core::classkey::format(fp));

    m_manager = new ComputerManager(m_teacher, toQ(fp), this);
    m_demo = new DemoBroadcaster(m_manager, this);

    buildUi();
    m_manager->start();

    restoreGeometry(m_settings.value(QStringLiteral("ui/geometry")).toByteArray());
    restoreState(m_settings.value(QStringLiteral("ui/state")).toByteArray());
    updateStatus();

    if (firstRun)
        QTimer::singleShot(300, this, [this] { showClassKey(true); });
    return true;
}

void MainWindow::closeEvent(QCloseEvent* event)
{
    if (m_demo && m_demo->isActive())
        m_demo->stop();
    m_settings.setValue(QStringLiteral("ui/geometry"), saveGeometry());
    m_settings.setValue(QStringLiteral("ui/state"), saveState());
    m_settings.setValue(QStringLiteral("ui/tileWidth"), m_delegate->tileWidth());
    event->accept();
}

// ------------------------------------------------------------------ UI

void MainWindow::buildUi()
{
    m_model = new ComputerModel(m_manager, this);
    m_delegate = new ComputerDelegate(this);
    m_delegate->setTileWidth(m_settings.value(QStringLiteral("ui/tileWidth"), 280).toInt());

    m_view = new QListView(this);
    m_view->setModel(m_model);
    m_view->setItemDelegate(m_delegate);
    m_view->setViewMode(QListView::IconMode);
    m_view->setResizeMode(QListView::Adjust);
    m_view->setMovement(QListView::Static);
    m_view->setUniformItemSizes(true);
    m_view->setSpacing(6);
    m_view->setSelectionMode(QAbstractItemView::ExtendedSelection);
    m_view->setMouseTracking(true);
    m_view->setContextMenuPolicy(Qt::CustomContextMenu);
    m_view->setVerticalScrollMode(QAbstractItemView::ScrollPerPixel);
    connect(m_view, &QListView::customContextMenuRequested, this, &MainWindow::showContextMenu);
    connect(m_view, &QListView::doubleClicked, this, [this](const QModelIndex& idx) {
        if (Computer* c = m_model->at(idx.row()))
            openRemote(c, false);
    });
    connect(m_view->selectionModel(), &QItemSelectionModel::selectionChanged, this, &MainWindow::updateStatus);
    setCentralWidget(m_view);

    buildToolbar();
    buildChatDock();

    // Holat qatori
    m_statusLabel = new QLabel(this);
    statusBar()->addWidget(m_statusLabel, 1);
    m_progress = new QProgressBar(this);
    m_progress->setMaximumWidth(220);
    m_progress->setVisible(false);
    statusBar()->addPermanentWidget(m_progress);
    statusBar()->addPermanentWidget(new QLabel(tr("🔍"), this));
    m_zoom = new QSlider(Qt::Horizontal, this);
    m_zoom->setRange(180, 640);
    m_zoom->setValue(m_delegate->tileWidth());
    m_zoom->setMaximumWidth(160);
    connect(m_zoom, &QSlider::valueChanged, this, [this](int v) {
        m_delegate->setTileWidth(v);
        m_model->relayout();
    });
    statusBar()->addPermanentWidget(m_zoom);

    // Hodisalar
    connect(m_manager, &ComputerManager::computerChanged, this, &MainWindow::updateStatus);
    connect(m_manager, &ComputerManager::computerAdded, this, &MainWindow::updateStatus);
    connect(m_manager, &ComputerManager::computerRemoved, this, &MainWindow::updateStatus);
    connect(m_manager, &ComputerManager::logMessage, this, &MainWindow::log);
    connect(m_manager, &ComputerManager::handRaised, this, [this](Computer* c, bool raised) {
        if (raised) {
            log(tr("✋ %1 (%2) qo'l ko'tardi").arg(c->displayName(), c->user));
            QApplication::alert(this);
            QApplication::beep();
        } else {
            log(tr("%1 qo'lini tushirdi").arg(c->displayName()));
        }
    });
    connect(m_manager, &ComputerManager::chatReceived, this, [this](Computer* c, const QString& text) {
        log(tr("💬 %1: %2").arg(c->displayName(), text));
        QApplication::alert(this);
    });
    connect(m_demo, &DemoBroadcaster::activeChanged, this, [this](bool active) {
        m_demoFullAction->setEnabled(!active);
        m_demoWindowAction->setEnabled(!active);
        m_demoStopAction->setEnabled(active);
        log(active ? tr("📺 Demo boshlandi") : tr("⏹ Demo to'xtatildi"));
    });
}

void MainWindow::buildToolbar()
{
    auto* tb = addToolBar(tr("Asosiy"));
    tb->setObjectName(QStringLiteral("mainToolbar"));
    tb->setMovable(false);
    tb->setToolButtonStyle(Qt::ToolButtonTextOnly);

    auto add = [&](const QString& text, const QString& tip, auto slot) {
        QAction* a = tb->addAction(text);
        a->setToolTip(tip);
        connect(a, &QAction::triggered, this, slot);
        return a;
    };

    add(tr("🔒 Qulflash"), tr("Tanlangan (yoki barcha) ekranlarni qulflash"), [this] { lockScreens(true); });
    add(tr("🔓 Ochish"), tr("Qulfni ochish"), [this] { lockScreens(false); });
    tb->addSeparator();
    m_demoFullAction = add(tr("📺 Demo"), tr("Ekraningizni o'quvchilarga to'liq ekranda ko'rsatish"),
                           [this] { startDemo(true); });
    m_demoWindowAction = add(tr("🪟 Demo (oynada)"), tr("Ekraningizni oynada ko'rsatish"),
                             [this] { startDemo(false); });
    m_demoStopAction = add(tr("⏹ To'xtatish"), tr("Demoni to'xtatish"), [this] { stopDemo(); });
    m_demoStopAction->setEnabled(false);
    tb->addSeparator();
    add(tr("💬 Xabar"), tr("Xabar yuborish"), [this] { sendMessage(); });
    add(tr("🌐 Sayt"), tr("Saytni ochish"), [this] { openWebsite(); });
    add(tr("▶ Dastur"), tr("Dasturni ishga tushirish"), [this] { runProgram(); });
    add(tr("📁 Fayl"), tr("Fayl yuborish"), [this] { sendFiles(); });
    add(tr("📷 Skrinshot"), tr("Ekran rasmlarini saqlash"), [this] { saveScreenshots(); });
    tb->addSeparator();

    auto* powerButton = new QToolButton(this);
    powerButton->setText(tr("⏻ Quvvat"));
    powerButton->setPopupMode(QToolButton::InstantPopup);
    auto* powerMenu = new QMenu(powerButton);
    connect(powerMenu->addAction(tr("⚡ Yoqish (Wake-on-LAN)")), &QAction::triggered, this,
            [this] { wakeComputers(); });
    powerMenu->addSeparator();
    connect(powerMenu->addAction(tr("🔄 Qayta yuklash")), &QAction::triggered, this,
            [this] { powerAction(QStringLiteral("reboot"), tr("qayta yuklash")); });
    connect(powerMenu->addAction(tr("⏻ O'chirish")), &QAction::triggered, this,
            [this] { powerAction(QStringLiteral("shutdown"), tr("o'chirish")); });
    connect(powerMenu->addAction(tr("🚪 Tizimdan chiqish")), &QAction::triggered, this,
            [this] { powerAction(QStringLiteral("logoff"), tr("tizimdan chiqarish")); });
    powerButton->setMenu(powerMenu);
    tb->addWidget(powerButton);

    auto* spacer = new QWidget(this);
    spacer->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Preferred);
    tb->addWidget(spacer);
    add(tr("🔑 Sinf kaliti"), tr("O'quvchilar uchun kalitni ko'rsatish"), [this] { showClassKey(); });
}

void MainWindow::buildChatDock()
{
    auto* dock = new QDockWidget(tr("Muloqot va hodisalar"), this);
    dock->setObjectName(QStringLiteral("chatDock"));
    dock->setFeatures(QDockWidget::DockWidgetMovable | QDockWidget::DockWidgetClosable);

    auto* panel = new QWidget(dock);
    auto* layout = new QVBoxLayout(panel);
    layout->setContentsMargins(6, 6, 6, 6);

    m_log = new QListWidget(panel);
    m_log->setWordWrap(true);
    m_log->setAlternatingRowColors(true);
    layout->addWidget(m_log, 1);

    auto* row = new QHBoxLayout();
    m_chatInput = new QLineEdit(panel);
    m_chatInput->setPlaceholderText(tr("Tanlanganlarga (yoki hammaga) yozish..."));
    auto* sendButton = new QPushButton(tr("Yuborish"), panel);
    connect(m_chatInput, &QLineEdit::returnPressed, this, &MainWindow::sendChat);
    connect(sendButton, &QPushButton::clicked, this, &MainWindow::sendChat);
    row->addWidget(m_chatInput, 1);
    row->addWidget(sendButton);
    layout->addLayout(row);

    dock->setWidget(panel);
    addDockWidget(Qt::RightDockWidgetArea, dock);
    resizeDocks({dock}, {300}, Qt::Horizontal);
}

// ------------------------------------------------------------------ Yordamchilar

QList<Computer*> MainWindow::selectedComputers() const
{
    QList<Computer*> result;
    const auto indexes = m_view->selectionModel()->selectedIndexes();
    for (const QModelIndex& idx : indexes)
        if (Computer* c = m_model->at(idx.row()))
            result.append(c);
    return result;
}

QList<Computer*> MainWindow::targets(bool onlineOnly) const
{
    QList<Computer*> list = selectedComputers();
    if (list.isEmpty())
        list = m_manager->computers();
    if (!onlineOnly)
        return list;
    QList<Computer*> online;
    for (Computer* c : std::as_const(list))
        if (c->isOnline())
            online.append(c);
    return online;
}

bool MainWindow::ensureTargets(const QList<Computer*>& list)
{
    if (!list.isEmpty())
        return true;
    QMessageBox::information(this, tr("Nazar"), tr("Onlayn kompyuter yo'q."));
    return false;
}

void MainWindow::log(const QString& text)
{
    auto* item = new QListWidgetItem(
        QStringLiteral("%1  %2").arg(QDateTime::currentDateTime().toString(QStringLiteral("HH:mm")), text));
    m_log->addItem(item);
    while (m_log->count() > 500)
        delete m_log->takeItem(0);
    m_log->scrollToBottom();
}

void MainWindow::updateStatus()
{
    const auto all = m_manager->computers();
    int online = 0, hands = 0;
    for (Computer* c : all) {
        if (c->isOnline())
            ++online;
        if (c->handRaised)
            ++hands;
    }
    const int selected = static_cast<int>(selectedComputers().size());
    QString text = tr("Onlayn: %1 / %2").arg(online).arg(all.size());
    if (hands > 0)
        text += tr("   ✋ Qo'l ko'targan: %1").arg(hands);
    text += selected > 0 ? tr("   Tanlangan: %1").arg(selected) : tr("   (amallar — barcha kompyuterlarga)");
    m_statusLabel->setText(text);
}

void MainWindow::showContextMenu(const QPoint& pos)
{
    const QModelIndex idx = m_view->indexAt(pos);
    Computer* c = m_model->at(idx.row());
    QMenu menu(this);
    if (c) {
        if (!m_view->selectionModel()->isSelected(idx)) {
            m_view->selectionModel()->select(idx, QItemSelectionModel::ClearAndSelect);
        }
        menu.addAction(tr("👁 Ko'rish"), this, [this, c] { openRemote(c, false); });
        menu.addAction(tr("🖱 Boshqarish"), this, [this, c] { openRemote(c, true); });
        menu.addSeparator();
    }
    menu.addAction(tr("🔒 Qulflash"), this, [this] { lockScreens(true); });
    menu.addAction(tr("🔓 Ochish"), this, [this] { lockScreens(false); });
    menu.addAction(tr("💬 Xabar yuborish"), this, [this] { sendMessage(); });
    menu.addAction(tr("📁 Fayl yuborish"), this, [this] { sendFiles(); });
    menu.addAction(tr("📷 Skrinshot"), this, [this] { saveScreenshots(); });
    menu.addSeparator();
    menu.addAction(tr("⚡ Yoqish"), this, [this] { wakeComputers(); });
    menu.addAction(tr("⏻ O'chirish"), this, [this] { powerAction(QStringLiteral("shutdown"), tr("o'chirish")); });
    if (c && !c->isOnline()) {
        menu.addSeparator();
        menu.addAction(tr("🗑 Ro'yxatdan olib tashlash"), this, [this] { removeSelected(); });
    }
    menu.exec(m_view->viewport()->mapToGlobal(pos));
}

void MainWindow::openRemote(Computer* c, bool control)
{
    if (!c->isOnline()) {
        QMessageBox::information(this, tr("Nazar"), tr("%1 hozir oflayn.").arg(c->displayName()));
        return;
    }
    auto* w = new RemoteWindow(m_manager, c, control, this);
    w->show();
}

// ------------------------------------------------------------------ Amallar

void MainWindow::lockScreens(bool lock)
{
    const auto list = targets();
    if (!ensureTargets(list))
        return;
    const int n = m_manager->sendToAll(list, Msg::Lock, {{QStringLiteral("on"), lock}});
    log(lock ? tr("🔒 %1 ta ekran qulflandi").arg(n) : tr("🔓 %1 ta ekran ochildi").arg(n));
}

void MainWindow::startDemo(bool fullscreen)
{
    const auto list = targets();
    if (!ensureTargets(list))
        return;
    m_demo->start(list, fullscreen);
}

void MainWindow::stopDemo()
{
    m_demo->stop();
}

void MainWindow::sendMessage()
{
    const auto list = targets();
    if (!ensureTargets(list))
        return;
    bool ok = false;
    const QString text = QInputDialog::getMultiLineText(this, tr("Xabar yuborish"),
                                                        tr("%1 ta kompyuterga xabar:").arg(list.size()),
                                                        QString(), &ok);
    if (!ok || text.trimmed().isEmpty())
        return;
    m_manager->sendToAll(list, Msg::Message,
                         {{QStringLiteral("title"), tr("Ustozdan xabar")}, {QStringLiteral("text"), text.trimmed()}});
    log(tr("💬 Xabar yuborildi (%1 ta): %2").arg(list.size()).arg(text.trimmed()));
}

void MainWindow::openWebsite()
{
    const auto list = targets();
    if (!ensureTargets(list))
        return;
    bool ok = false;
    const QString url = QInputDialog::getText(this, tr("Sayt ochish"), tr("Manzil (masalan: kun.uz):"),
                                              QLineEdit::Normal, m_settings.value(QStringLiteral("ui/lastUrl")).toString(), &ok);
    if (!ok || url.trimmed().isEmpty())
        return;
    m_settings.setValue(QStringLiteral("ui/lastUrl"), url.trimmed());
    const int n = m_manager->sendToAll(list, Msg::OpenUrl, {{QStringLiteral("url"), url.trimmed()}});
    log(tr("🌐 %1 ta kompyuterda ochildi: %2").arg(n).arg(url.trimmed()));
}

void MainWindow::runProgram()
{
    const auto list = targets();
    if (!ensureTargets(list))
        return;
    bool ok = false;
    const QString command = QInputDialog::getText(
        this, tr("Dasturni ishga tushirish"),
        tr("Buyruq (masalan: notepad yoki \"C:\\Program Files\\...\\app.exe\" --arg):"), QLineEdit::Normal,
        m_settings.value(QStringLiteral("ui/lastProgram")).toString(), &ok);
    if (!ok || command.trimmed().isEmpty())
        return;
    QStringList parts = QProcess::splitCommand(command.trimmed());
    if (parts.isEmpty())
        return;
    m_settings.setValue(QStringLiteral("ui/lastProgram"), command.trimmed());
    const QString program = parts.takeFirst();
    const int n = m_manager->sendToAll(list, Msg::RunProgram,
                                       {{QStringLiteral("program"), program}, {QStringLiteral("args"), parts}});
    log(tr("▶ %1 ta kompyuterda ishga tushirildi: %2").arg(n).arg(program));
}

void MainWindow::sendFiles()
{
    const auto list = targets();
    if (!ensureTargets(list))
        return;
    const QStringList files = QFileDialog::getOpenFileNames(this, tr("Yuboriladigan fayllar"));
    for (const QString& path : files) {
        auto* sender = new FileSender(m_manager, path, list, this);
        connect(sender, &FileSender::progress, this, [this](int percent) {
            m_progress->setVisible(percent < 100);
            m_progress->setValue(percent);
        });
        connect(sender, &FileSender::finished, this, [this, sender](int ok, int failed) {
            log(failed == 0 ? tr("📁 %1 — %2 ta kompyuterga yuborildi").arg(sender->fileName()).arg(ok)
                            : tr("📁 %1 — %2 ta muvaffaqiyatli, %3 ta xato")
                                  .arg(sender->fileName())
                                  .arg(ok)
                                  .arg(failed));
            m_progress->setVisible(false);
            sender->deleteLater();
        });
        if (!sender->start()) {
            log(tr("⚠ Faylni ochib bo'lmadi: %1").arg(path));
            sender->deleteLater();
        }
    }
}

void MainWindow::wakeComputers()
{
    const auto list = targets(false);
    const int n = m_manager->wake(list);
    if (n == 0)
        log(tr("⚡ Uyg'otish uchun oflayn kompyuter (yoki ularning MAC manzili) topilmadi"));
    else
        log(tr("⚡ Wake-on-LAN yuborildi (%1 ta MAC)").arg(n));
}

void MainWindow::powerAction(const QString& action, const QString& title)
{
    const auto list = targets();
    if (!ensureTargets(list))
        return;
    if (QMessageBox::question(this, tr("Tasdiqlash"),
                              tr("%1 ta kompyuterni %2?").arg(list.size()).arg(title))
        != QMessageBox::Yes)
        return;
    const int n = m_manager->sendToAll(list, Msg::Power, {{QStringLiteral("action"), action}});
    log(tr("⏻ %1 ta kompyuter: %2").arg(n).arg(title));
}

void MainWindow::saveScreenshots()
{
    const auto list = targets(false);
    QString dir = QStandardPaths::writableLocation(QStandardPaths::PicturesLocation);
    if (dir.isEmpty())
        dir = QDir::homePath();
    dir += QStringLiteral("/Nazar/") + QDateTime::currentDateTime().toString(QStringLiteral("yyyy-MM-dd_HH-mm"));
    QDir().mkpath(dir);
    int saved = 0;
    for (Computer* c : list) {
        if (c->frame.isNull())
            continue;
        QString name = c->displayName();
        if (!c->user.isEmpty())
            name += QLatin1Char('_') + c->user;
        name.replace(QRegularExpression(QStringLiteral("[^\\w\\-]")), QStringLiteral("_"));
        if (c->frame.save(QStringLiteral("%1/%2.png").arg(dir, name)))
            ++saved;
    }
    log(tr("📷 %1 ta skrinshot saqlandi: %2").arg(saved).arg(QDir::toNativeSeparators(dir)));
}

void MainWindow::showClassKey(bool firstRun)
{
    KeyDialog dialog(m_classKey, toQ(m_teacher.secret), firstRun, this);
    dialog.exec();
    const QByteArray seed = dialog.importedSeed();
    if (seed.isEmpty())
        return;
    m_settings.setValue(kSeedKey, seed.toBase64());
    m_settings.sync();
    QMessageBox::information(this, tr("Nazar"), tr("Yangi kalit saqlandi. Dastur qayta ishga tushadi."));
    QProcess::startDetached(QApplication::applicationFilePath(), {});
    QApplication::quit();
}

void MainWindow::removeSelected()
{
    const auto list = selectedComputers();
    for (Computer* c : list)
        if (!c->isOnline())
            m_manager->removeComputer(c);
}

void MainWindow::sendChat()
{
    const QString text = m_chatInput->text().trimmed();
    if (text.isEmpty())
        return;
    const auto list = targets();
    if (!ensureTargets(list))
        return;
    const int n = m_manager->sendToAll(list, Msg::Chat, {{QStringLiteral("text"), text}});
    log(tr("➡ Siz (%1 ta): %2").arg(n).arg(text));
    m_chatInput->clear();
}

} // namespace nazar

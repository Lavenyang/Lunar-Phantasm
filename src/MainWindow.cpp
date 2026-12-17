#include "MainWindow.h"
#include "Artwork.h"
#include "LLMAI.h"
#include <QDialog>
#include <QDateTime>
#include <QFile>
#include <QFont>
#include <QFontDatabase>
#include <QFormLayout>
#include <QHeaderView>
#include <QHBoxLayout>
#include <QHostAddress>
#include <QKeyEvent>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QMouseEvent>
#include <QNetworkInterface>
#include <QPointer>
#include <QPushButton>
#include <QScreen>
#include <QScrollBar>
#include <QSlider>
#include <QStackedWidget>
#include <QTabWidget>
#include <QTableView>
#include <QTableWidget>
#include <QTableWidgetItem>
#include <QUrl>
#include <QVBoxLayout>
#include <utility>

namespace {
constexpr auto DefaultLLMEndpoint =
    "https://dashscope.aliyuncs.com/compatible-mode/v1/chat/completions";
constexpr auto DefaultLLMModel = "qwen3.7-plus";
constexpr quint16 OnlinePort = 19000;
constexpr auto DefaultOnlineServer = "49.233.184.2";

// 环境变量用于现场演示时临时覆盖；未设置时读取本地 settings.ini。
LLMConfig llmConfigFrom(const QSettings &prefs)
{
    auto read = [&prefs](const char *environment, const char *key) {
        QString value = qEnvironmentVariable(environment).trimmed();
        if (value.isEmpty())
            value = prefs.value(QString::fromLatin1(key)).toString().trimmed();
        return value;
    };
    LLMConfig config;
    config.endpoint = read("LUNAR_LLM_ENDPOINT", "llmEndpoint");
    if (config.endpoint.isEmpty())
        config.endpoint = QString::fromLatin1(DefaultLLMEndpoint);
    config.model = read("LUNAR_LLM_MODEL", "llmModel");
    if (config.model.isEmpty())
        config.model = QString::fromLatin1(DefaultLLMModel);
    config.apiKey = read("LUNAR_LLM_API_KEY", "llmApiKey");
    return config;
}

// 房主把局域网 IPv4 地址显示给玩家2；虚拟网卡也会列出，由玩家选择正确的一项。
QStringList localIPv4Addresses()
{
    QStringList result;
    for (const auto &interface : QNetworkInterface::allInterfaces()) {
        const auto flags = interface.flags();
        if (!(flags & QNetworkInterface::IsUp) || !(flags & QNetworkInterface::IsRunning)
            || (flags & QNetworkInterface::IsLoopBack))
            continue;
        for (const auto &entry : interface.addressEntries()) {
            const QHostAddress address = entry.ip();
            if (address.protocol() != QAbstractSocket::IPv4Protocol)
                continue;
            const QString text = address.toString();
            if (!result.contains(text))
                result << text;
        }
    }
    return result;
}

QString leaderboardDuration(int milliseconds)
{
    const int seconds = qMax(0, milliseconds) / 1000;
    return QString::asprintf("%02d:%02d", seconds / 60, seconds % 60);
}

QString leaderboardTime(const QString &iso)
{
    const QDateTime time = QDateTime::fromString(iso, Qt::ISODate);
    return time.isValid()
        ? time.toLocalTime().toString(QStringLiteral("yyyy-MM-dd HH:mm")) : iso;
}
}

// 将数据目录作为参数传入，集成测试可直接使用临时目录。
MainWindow::MainWindow(const QString &dataDir)
    : prefs(dataDir + "/settings.ini", QSettings::IniFormat)
{
    setWindowTitle("幻月谭  ·  Lunar Phantasm");
    setWindowIcon(QIcon(":/assets/icons/moon.png"));
    if (QFontDatabase::addApplicationFont(":/assets/fonts/title.ttf") < 0) qWarning("Title font unavailable");
    QFile style(":/styles/theme.qss");
    if (style.open(QIODevice::ReadOnly))
        setStyleSheet(QString::fromUtf8(style.readAll()));
    art.load(":/assets/backgrounds/menu.jpg");
    stack = new QStackedWidget(this);
    setCentralWidget(stack);
    game = new GameWidget;
    menu = new QWidget;
    stack->addWidget(menu);
    stack->addWidget(game);
    menu->setMouseTracking(true);
    menu->setAttribute(Qt::WA_OpaquePaintEvent);
    table = new QTableView(menu);
    table->setModel(&model);
    table->setShowGrid(false);
    table->setFocusPolicy(Qt::NoFocus);
    table->setAlternatingRowColors(true);
    table->setSelectionMode(QAbstractItemView::NoSelection);
    table->verticalHeader()->hide();
    table->horizontalHeader()->setSectionResizeMode(QHeaderView::Stretch);
    table->horizontalHeader()->setSectionsClickable(true);
    connect(table->horizontalHeader(), &QHeaderView::sectionClicked, this, [this](int column) {
        if (column == 0 || column == 1) {
            select(column == 1 ? 3 : 4);
            activate();
        }
    });

    // 控件值也是当前设置的唯一来源，设置恢复与拖动共用一个写入入口。
    for (int i = 0; i < 2; ++i) {
        auto *slider = sliders[i] = new QSlider(Qt::Horizontal, menu);
        slider->setFocusPolicy(Qt::NoFocus);
        slider->setRange(0, 100);
        slider->setValue(prefs.value(i ? "effects" : "music", i ? 55 : 35).toInt());
        connect(slider, &QSlider::sliderPressed, this, [this, i] { select(i); });
        connect(slider, &QSlider::valueChanged, this, [this] { applySettings(isFullScreen()); });
    }
    gameMode = GameMode(qBound(0, prefs.value("gameMode", 0).toInt(), 2));
    allyDurability = qBound(1, prefs.value("allyDurability", 3).toInt(), 9);
    allyRespawnSeconds = qBound(1, prefs.value("allyRespawnSeconds", 5).toInt(), 10);
    game->showFps = prefs.value("fps", false).toBool();
    setMinimumSize(672, 454);
    resize(Artwork::Canvas.scaled(screen()->availableGeometry().size() * 0.89, Qt::KeepAspectRatio)
           .boundedTo(Artwork::Canvas));
    if (prefs.value("fullscreen", false).toBool())
        setWindowState(windowState() | Qt::WindowFullScreen);
    audio.setVolumes(sliders[0]->value(), sliders[1]->value());
    if (db.open(dataDir + "/records.sqlite"))
        stats = db.stats();
    if (!db.error().isEmpty())
        warning = "战绩库不可用  ·  " + db.error();
    menu->installEventFilter(this);
    game->installEventFilter(this);
    llm = new LLMAI(this);
    connect(llm, &LLMAI::planReady, this, [this](const AllyPlan &plan) {
        auto &e = game->engine;
        if (e.mode != GameMode::DuoLLM)
            return;
        allyAI.setPlan(plan);
        if (!plan.line.isEmpty()) {
            e.allyLine = plan.line;
            e.allyLineFrames = 4 * GameEngine::Fps;
        }
        if (page == Playing)
            game->update();
        else if (page == Result)
            menu->update();
    });
    online = new OnlineSession(this);
    connect(online, &OnlineSession::desync, this, [this](quint64) {
        if (!onlineActive)
            return;
        onlineActive = false;
        online->abort();
        warning = QStringLiteral("联机不同步，对局已中止");
        switchTo(Home);
        QMessageBox::warning(this, QStringLiteral("联机不同步"),
                             QStringLiteral("两台电脑的游戏状态不一致，对局已中止。"));
    });
    connect(online, &OnlineSession::error, this, [this](const QString &message) {
        if (!onlineActive)
            return;
        onlineActive = false;
        online->abort();
        warning = QStringLiteral("联机中断：") + message;
        switchTo(Home);
        QMessageBox::warning(this, QStringLiteral("联机中断"),
                             message + QStringLiteral("\n\n对局已结束。"));
    });
    leaderboard = new LeaderboardClient(&prefs, this);
    pulse.setTimerType(Qt::PreciseTimer);
    connect(&pulse, &QTimer::timeout, this, &MainWindow::tick);
    ambience.start();
    switchTo(Home);
}

// 写入设置并立即应用。暂停时只改变显示与声音，不触碰游戏状态。
void MainWindow::applySettings(bool fullscreen)
{
    audio.setVolumes(sliders[0]->value(), sliders[1]->value());
    prefs.setValue("music", sliders[0]->value());
    prefs.setValue("effects", sliders[1]->value());
    prefs.setValue("fps", game->showFps);
    prefs.setValue("fullscreen", fullscreen);
    prefs.setValue("gameMode", int(gameMode));
    prefs.setValue("allyDurability", allyDurability);
    prefs.setValue("allyRespawnSeconds", allyRespawnSeconds);
    prefs.sync();
    if (prefs.status() != QSettings::NoError)
        warning = "设置保存失败，请检查数据目录权限";
    if (fullscreen != isFullScreen()) {
        if (fullscreen) showFullScreen();
        else showNormal();
    }
    menu->update();
}

QString MainWindow::aiConfigStatus() const
{
    const LLMConfig config = llmConfigFrom(prefs);
    const QUrl url(config.endpoint);
    return config.complete() && url.isValid()
        && (url.scheme() == "http" || url.scheme() == "https")
        ? QStringLiteral("已配置") : QStringLiteral("未配置");
}

// 只保存本机接口配置；API Key 使用密码输入框，不进入日志或仓库。
void MainWindow::configureAI()
{
    QDialog dialog(this);
    dialog.setWindowTitle(QStringLiteral("AI 接口配置"));
    dialog.setMinimumWidth(560);
    auto *layout = new QVBoxLayout(&dialog);
    auto *form = new QFormLayout;
    auto *endpoint = new QLineEdit(&dialog);
    endpoint->setObjectName("llmEndpoint");
    endpoint->setPlaceholderText("https://.../compatible-mode/v1/chat/completions");
    auto *model = new QLineEdit(&dialog);
    model->setObjectName("llmModel");
    model->setPlaceholderText("qwen3.7-plus");
    auto *key = new QLineEdit(&dialog);
    key->setObjectName("llmApiKey");
    key->setEchoMode(QLineEdit::Password);
    key->setPlaceholderText("sk-...");
    const LLMConfig current = llmConfigFrom(prefs);
    endpoint->setText(current.endpoint);
    model->setText(current.model);
    key->setText(current.apiKey);
    form->addRow(QStringLiteral("Endpoint"), endpoint);
    form->addRow(QStringLiteral("模型"), model);
    form->addRow(QStringLiteral("API Key"), key);
    layout->addLayout(form);
    auto *hint = new QLabel(QStringLiteral(
        "例如千问（北京）：https://<WorkspaceId>.cn-beijing.maas.aliyuncs.com/compatible-mode/v1/chat/completions，"
        "或默认地址 https://dashscope.aliyuncs.com/compatible-mode/v1/chat/completions。\n"
        "Key 只保存在本机 settings.ini；环境变量 LUNAR_LLM_* 优先于这里保存的值。"), &dialog);
    hint->setWordWrap(true);
    hint->setObjectName("llmHint");
    layout->addWidget(hint);
    auto *status = new QLabel(&dialog);
    status->setObjectName("llmTestStatus");
    status->setWordWrap(true);
    layout->addWidget(status);
    auto *buttons = new QHBoxLayout;
    auto *clear = new QPushButton(QStringLiteral("清除配置"), &dialog);
    clear->setObjectName("llmClear");
    auto *test = new QPushButton(QStringLiteral("测试连接"), &dialog);
    test->setObjectName("llmTest");
    auto *cancel = new QPushButton(QStringLiteral("取消"), &dialog);
    cancel->setObjectName("llmCancel");
    auto *save = new QPushButton(QStringLiteral("保存"), &dialog);
    save->setObjectName("llmSave");
    save->setDefault(true);
    buttons->addWidget(clear);
    buttons->addWidget(test);
    buttons->addStretch();
    buttons->addWidget(cancel);
    buttons->addWidget(save);
    layout->addLayout(buttons);
    auto currentConfig = [&] {
        LLMConfig config;
        config.endpoint = endpoint->text().trimmed();
        config.model = model->text().trimmed();
        config.apiKey = key->text().trimmed();
        return config;
    };
    auto validationError = [](const LLMConfig &config) {
        if (config.endpoint.isEmpty() || config.model.isEmpty() || config.apiKey.isEmpty())
            return QStringLiteral("请完整填写 Endpoint、模型和 API Key。");
        const QUrl url(config.endpoint);
        if (!url.isValid() || (url.scheme() != "http" && url.scheme() != "https"))
            return QStringLiteral("请填写完整的 http(s) Endpoint，或点击“清除配置”。");
        return QString();
    };

    auto *probe = new LLMProbe(&dialog);
    auto setBusy = [&](bool busy) {
        endpoint->setEnabled(!busy);
        model->setEnabled(!busy);
        key->setEnabled(!busy);
        clear->setEnabled(!busy);
        test->setEnabled(!busy);
        save->setEnabled(!busy);
    };
    connect(test, &QPushButton::clicked, &dialog, [&] {
        const LLMConfig config = currentConfig();
        const QString error = validationError(config);
        if (!error.isEmpty()) {
            status->setStyleSheet(QStringLiteral("color:#ffb3c7;"));
            status->setText(error);
            return;
        }
        status->setStyleSheet(QStringLiteral("color:#ffdc9c;"));
        status->setText(QStringLiteral("正在测试连接…"));
        setBusy(true);
        if (!probe->start(config)) {
            setBusy(false);
            status->setStyleSheet(QStringLiteral("color:#ffb3c7;"));
            status->setText(QStringLiteral("无法启动测试，请检查配置。"));
        }
    });
    connect(probe, &LLMProbe::finished, &dialog, [&](bool ok, const QString &message) {
        setBusy(false);
        status->setStyleSheet(ok ? QStringLiteral("color:#b8ffcf;")
                                 : QStringLiteral("color:#ffb3c7;"));
        status->setText(message);
    });

    bool accepted = false;
    connect(cancel, &QPushButton::clicked, &dialog, &QDialog::reject);
    connect(clear, &QPushButton::clicked, &dialog, [&] {
        endpoint->clear();
        model->clear();
        key->clear();
        accepted = true;
        dialog.accept();
    });
    connect(save, &QPushButton::clicked, &dialog, [&]() {
        const LLMConfig config = currentConfig();
        if (config.endpoint.isEmpty() && config.model.isEmpty() && config.apiKey.isEmpty()) {
            accepted = true;
            dialog.accept();
            return;
        }
        const QString error = validationError(config);
        if (!error.isEmpty()) {
            QMessageBox::warning(&dialog, QStringLiteral("AI 接口配置"), error);
            return;
        }
        accepted = true;
        dialog.accept();
    });
    if (dialog.exec() != QDialog::Accepted || !accepted)
        return;
    prefs.setValue("llmEndpoint", endpoint->text().trimmed());
    prefs.setValue("llmModel", model->text().trimmed());
    prefs.setValue("llmApiKey", key->text().trimmed());
    prefs.sync();
    if (prefs.status() != QSettings::NoError)
        warning = QStringLiteral("AI 配置保存失败，请检查数据目录权限");
    llm->configure(llmConfigFrom(prefs));
    menu->update();
}

// 每次换页清空按键并丢弃未消费时间，避免从设置返回时突然补跑。
void MainWindow::switchTo(Page next)
{
    if (page == Result && next == Home) {
        online->abort();
        onlineActive = false;
    }
    if (next == Settings)
        backPage = page;
    if (next == Paused && page == Playing)
        frozen = game->grab();
    if (page == Records && next != Records)
        model.clear();
    page = next;
    cursor = 0; previous = -1;
    held.clear();
    bomb = false;
    if (page == Home) audio.music("menu");
    if (page == Records) refreshRecords();
    table->setVisible(page == Records);
    for (auto *s : sliders) s->setVisible(page == Settings);
    stack->setCurrentWidget(page == Playing ? static_cast<QWidget *>(game) : menu);
    placeControls();
    setFocus();
    selection.start();
    animation.start();
    elapsed.start();
    fpsClock.start();
    paints = 0;
    budget = 0;
    pulse.start(page == Playing ? 8 : 32);
    stack->currentWidget()->update();
}

// 只在新局初始化。继续游戏直接切页，保留实体、分数和计时。
void MainWindow::startGame()
{
    online->abort();
    onlineActive = false;
    llm->cancel();
    llm->configure(gameMode == GameMode::DuoLLM ? llmConfigFrom(prefs) : LLMConfig{});
    game->engine.mode = gameMode;
    game->engine.allySettings.durability = allyDurability;
    game->engine.allySettings.respawnFrames = allyRespawnSeconds * GameEngine::Fps;
    game->engine.reset();
    allyAI.reset();
    lowHealthAnnounced = false;
    game->highScore = stats.highScore;
    game->fps = 0;
    audio.music("stage");
    switchTo(Playing);
    if (gameMode != GameMode::Single)
        allyEvent(AllyEvent::Start);
}

void MainWindow::startOnlineGame(const OnlineConfig &config)
{
    llm->cancel();
    onlineActive = true;
    auto &e = game->engine;
    e.mode = GameMode::DuoOnline;
    e.allySettings.durability = qBound(1, config.allyDurability, 9);
    e.allySettings.respawnFrames = qBound(1, config.allyRespawnSeconds, 10) * GameEngine::Fps;
    e.reset();
    allyAI.reset();
    lowHealthAnnounced = false;
    game->highScore = stats.highScore;
    game->fps = 0;
    audio.music("stage");
    switchTo(Playing);
    online->begin();
}

void MainWindow::openNetworkPlay()
{
    online->abort();
    onlineActive = false;
    QDialog dialog(this);
    dialog.setWindowTitle(QStringLiteral("联机对战"));
    dialog.setMinimumWidth(600);
    auto *layout = new QVBoxLayout(&dialog);
    auto *tabs = new QTabWidget(&dialog);

    // 局域网：房主监听固定端口，另一台电脑输入房主的局域网 IP 和房间号。
    auto *lan = new QWidget(&dialog);
    auto *lanLayout = new QVBoxLayout(lan);
    const QStringList ips = localIPv4Addresses();
    auto *lanInfo = new QLabel(lan);
    lanInfo->setWordWrap(true);
    lanInfo->setText(ips.isEmpty()
        ? QStringLiteral("本机局域网 IP 未找到，请用 ipconfig 查看。端口固定 %1/TCP。").arg(int(OnlinePort))
        : QStringLiteral("本机局域网 IP：%1\n端口固定 %2/TCP；两台电脑需在同一局域网，Windows 防火墙需允许本程序。")
              .arg(ips.join(QStringLiteral(", "))).arg(int(OnlinePort)));
    lanLayout->addWidget(lanInfo);
    auto *lanCreate = new QPushButton(QStringLiteral("创建局域网房间"), lan);
    lanLayout->addWidget(lanCreate);
    auto *lanJoinForm = new QFormLayout;
    auto *lanHostEdit = new QLineEdit(lan);
    lanHostEdit->setPlaceholderText(QStringLiteral("房主的局域网 IP"));
    auto *lanCodeEdit = new QLineEdit(lan);
    lanCodeEdit->setPlaceholderText(QStringLiteral("6 位房间号"));
    lanCodeEdit->setMaxLength(6);
    lanJoinForm->addRow(QStringLiteral("房主 IP"), lanHostEdit);
    lanJoinForm->addRow(QStringLiteral("房间号"), lanCodeEdit);
    lanLayout->addLayout(lanJoinForm);
    auto *lanJoin = new QPushButton(QStringLiteral("加入局域网房间"), lan);
    lanLayout->addWidget(lanJoin);
    lanLayout->addStretch();
    tabs->addTab(lan, QStringLiteral("局域网"));

    // 服务器：两端连接同一个轻量中继，按房间号配对，之后只转发按键。
    auto *server = new QWidget(&dialog);
    auto *serverLayout = new QVBoxLayout(server);
    auto *serverForm = new QFormLayout;
    auto *serverAddrEdit = new QLineEdit(QString::fromLatin1(DefaultOnlineServer), server);
    auto *serverCodeEdit = new QLineEdit(server);
    serverCodeEdit->setPlaceholderText(QStringLiteral("加入时填写 6 位房间号"));
    serverCodeEdit->setMaxLength(6);
    serverForm->addRow(QStringLiteral("服务器地址"), serverAddrEdit);
    serverForm->addRow(QStringLiteral("房间号"), serverCodeEdit);
    serverLayout->addLayout(serverForm);
    auto *serverHint = new QLabel(
        QStringLiteral("端口固定 %1/TCP；创建房间时由服务器生成房间号，加入时填写该房间号。").arg(int(OnlinePort)),
        server);
    serverHint->setWordWrap(true);
    serverLayout->addWidget(serverHint);
    auto *serverButtons = new QHBoxLayout;
    auto *serverCreate = new QPushButton(QStringLiteral("创建服务器房间"), server);
    auto *serverJoin = new QPushButton(QStringLiteral("加入服务器房间"), server);
    serverButtons->addWidget(serverCreate);
    serverButtons->addWidget(serverJoin);
    serverLayout->addLayout(serverButtons);
    serverLayout->addStretch();
    tabs->addTab(server, QStringLiteral("服务器"));
    layout->addWidget(tabs);

    auto *status = new QLabel(&dialog);
    status->setWordWrap(true);
    status->setMinimumHeight(36);
    layout->addWidget(status);
    auto *note = new QLabel(
        QStringLiteral("联机对局不能暂停；对局中按 Esc 不会暂停。关闭窗口会结束对局。"), &dialog);
    note->setWordWrap(true);
    layout->addWidget(note);
    auto *cancel = new QPushButton(QStringLiteral("取消"), &dialog);
    auto *buttons = new QHBoxLayout;
    buttons->addStretch();
    buttons->addWidget(cancel);
    layout->addLayout(buttons);

    bool matched = false;
    OnlineConfig matchedConfig;
    auto showStatus = [&](const QString &text, bool error = false) {
        status->setStyleSheet(error ? QStringLiteral("color:#ffb3c7;")
                                    : QStringLiteral("color:#fff6e8;"));
        status->setText(text);
    };
    connect(online, &OnlineSession::statusChanged, &dialog, [&](const QString &text) {
        showStatus(text);
    });
    connect(online, &OnlineSession::error, &dialog, [&](const QString &message) {
        showStatus(message, true);
    });
    connect(online, &OnlineSession::matched, &dialog, [&](const OnlineConfig &config, bool) {
        matched = true;
        matchedConfig = config;
        dialog.accept();
    });
    auto currentOnlineConfig = [this] {
        OnlineConfig config;
        config.allyDurability = allyDurability;
        config.allyRespawnSeconds = allyRespawnSeconds;
        return config;
    };
    connect(lanCreate, &QPushButton::clicked, &dialog, [&] {
        showStatus(QStringLiteral("正在创建局域网房间…"));
        online->hostLan(OnlinePort, currentOnlineConfig());
    });
    connect(lanJoin, &QPushButton::clicked, &dialog, [&] {
        const QString host = lanHostEdit->text().trimmed();
        const QString code = lanCodeEdit->text().trimmed();
        if (host.isEmpty() || code.isEmpty()) {
            showStatus(QStringLiteral("请填写房主 IP 和房间号"), true);
            return;
        }
        showStatus(QStringLiteral("正在加入局域网房间…"));
        online->joinLan(host, OnlinePort, code);
    });
    connect(serverCreate, &QPushButton::clicked, &dialog, [&] {
        const QString address = serverAddrEdit->text().trimmed();
        if (address.isEmpty()) {
            showStatus(QStringLiteral("请填写服务器地址"), true);
            return;
        }
        showStatus(QStringLiteral("正在连接服务器…"));
        online->hostServer(address, OnlinePort, currentOnlineConfig());
    });
    connect(serverJoin, &QPushButton::clicked, &dialog, [&] {
        const QString address = serverAddrEdit->text().trimmed();
        const QString code = serverCodeEdit->text().trimmed();
        if (address.isEmpty() || code.isEmpty()) {
            showStatus(QStringLiteral("请填写服务器地址和房间号"), true);
            return;
        }
        showStatus(QStringLiteral("正在加入服务器房间…"));
        online->joinServer(address, OnlinePort, code);
    });
    connect(cancel, &QPushButton::clicked, &dialog, &QDialog::reject);

    const int result = dialog.exec();
    if (result != QDialog::Accepted || !matched) {
        online->abort();
        return;
    }
    startOnlineGame(matchedConfig);
}

void MainWindow::uploadCurrentScore()
{
    const auto &e = game->engine;
    if (page != Result || e.mode != GameMode::Single)
        return;
    if (!leaderboard->isLoggedIn()) {
        openLeaderboard(true);
        return;
    }
    const int score = e.score;
    const bool cleared = e.cleared;
    const int kills = e.kills;
    const int graze = e.graze;
    const int lives = e.lives;
    const int durationMs = int(qint64(e.frame) * 1000 / GameEngine::Fps);
    QPointer<MainWindow> self(this);
    leaderboard->uploadScore(score, cleared, kills, graze, lives, durationMs,
        [self](bool ok, bool improved, int bestScore, int rank, const QString &message) {
            if (!self)
                return;
            if (!ok) {
                if (!self->leaderboard->isLoggedIn())
                    self->openLeaderboard(true);
                else
                    QMessageBox::warning(self, QStringLiteral("上传失败"), message);
                return;
            }
            const QString text = improved
                ? QStringLiteral("成绩已上传：当前最高分 %1，第 %2 名。").arg(bestScore).arg(rank)
                : QStringLiteral("本次成绩未超过个人最高分 %1，当前第 %2 名。").arg(bestScore).arg(rank);
            QMessageBox::information(self, QStringLiteral("上传成功"), text);
        });
}

void MainWindow::openLeaderboard(bool uploadPending)
{
    const bool pendingUpload = uploadPending && page == Result
        && game->engine.mode == GameMode::Single && game->engine.finished;
    QDialog dialog(this);
    dialog.setObjectName(QStringLiteral("leaderboardDialog"));
    dialog.setWindowTitle(QStringLiteral("排行榜"));
    dialog.setMinimumSize(940, 620);
    auto *layout = new QVBoxLayout(&dialog);

    auto *header = new QHBoxLayout;
    auto *title = new QLabel(QStringLiteral("排行榜  /  Leaderboard"), &dialog);
    QFont titleFont = title->font();
    titleFont.setPointSize(18);
    titleFont.setBold(true);
    title->setFont(titleFont);
    header->addWidget(title);
    header->addStretch();
    auto *serverLabel = new QLabel(
        QStringLiteral("服务器：") + leaderboard->baseUrl().toString(), &dialog);
    serverLabel->setStyleSheet(QStringLiteral("color:#aab3cc;"));
    header->addWidget(serverLabel);
    auto *refresh = new QPushButton(QStringLiteral("刷新"), &dialog);
    refresh->setObjectName(QStringLiteral("leaderboardRefresh"));
    header->addWidget(refresh);
    layout->addLayout(header);

    auto *account = new QWidget(&dialog);
    auto *accountLayout = new QVBoxLayout(account);
    accountLayout->setContentsMargins(0, 0, 0, 0);
    auto *accountTop = new QHBoxLayout;
    auto *accountLabel = new QLabel(account);
    accountLabel->setObjectName(QStringLiteral("leaderboardAccount"));
    auto *logout = new QPushButton(QStringLiteral("退出登录"), account);
    logout->setObjectName(QStringLiteral("leaderboardLogout"));
    accountTop->addWidget(accountLabel);
    accountTop->addStretch();
    accountTop->addWidget(logout);
    accountLayout->addLayout(accountTop);

    auto *loginPane = new QWidget(account);
    auto *loginForm = new QFormLayout(loginPane);
    loginForm->setContentsMargins(0, 0, 0, 0);
    auto *user = new QLineEdit(loginPane);
    user->setObjectName(QStringLiteral("leaderboardUser"));
    user->setPlaceholderText(QStringLiteral("2–16 位中文、字母、数字或下划线"));
    user->setMaxLength(16);
    auto *pass = new QLineEdit(loginPane);
    pass->setObjectName(QStringLiteral("leaderboardPass"));
    pass->setEchoMode(QLineEdit::Password);
    pass->setPlaceholderText(QStringLiteral("至少 6 位"));
    pass->setMaxLength(128);
    auto *authButtons = new QHBoxLayout;
    auto *loginButton = new QPushButton(QStringLiteral("登录"), loginPane);
    loginButton->setObjectName(QStringLiteral("leaderboardLogin"));
    auto *registerButton = new QPushButton(QStringLiteral("注册新账号"), loginPane);
    registerButton->setObjectName(QStringLiteral("leaderboardRegister"));
    authButtons->addWidget(loginButton);
    authButtons->addWidget(registerButton);
    authButtons->addStretch();
    loginForm->addRow(QStringLiteral("用户名"), user);
    loginForm->addRow(QStringLiteral("密码"), pass);
    loginForm->addRow(QString(), authButtons);
    accountLayout->addWidget(loginPane);
    layout->addWidget(account);

    auto *status = new QLabel(&dialog);
    status->setObjectName(QStringLiteral("leaderboardStatus"));
    status->setWordWrap(true);
    status->setMinimumHeight(28);
    layout->addWidget(status);

    auto *table = new QTableWidget(&dialog);
    table->setObjectName(QStringLiteral("leaderboardTable"));
    table->setColumnCount(8);
    table->setHorizontalHeaderLabels(QStringList{
        QStringLiteral("名次"), QStringLiteral("玩家"), QStringLiteral("分数"),
        QStringLiteral("结果"), QStringLiteral("击破"), QStringLiteral("擦弹"),
        QStringLiteral("时长"), QStringLiteral("上传时间")});
    table->setEditTriggers(QAbstractItemView::NoEditTriggers);
    table->setSelectionBehavior(QAbstractItemView::SelectRows);
    table->setSelectionMode(QAbstractItemView::SingleSelection);
    table->setAlternatingRowColors(true);
    table->verticalHeader()->setVisible(false);
    table->horizontalHeader()->setSectionResizeMode(QHeaderView::Stretch);
    layout->addWidget(table, 1);

    auto *note = new QLabel(
        QStringLiteral("只接收单人模式成绩；每个账号只显示自己的最高分。"
                       "密码在服务器端加盐哈希保存，本机只保存登录令牌。"),
        &dialog);
    note->setWordWrap(true);
    note->setStyleSheet(QStringLiteral("color:#aab3cc;"));
    layout->addWidget(note);

    QPointer<QDialog> alive(&dialog);
    auto setStatus = [alive, status](const QString &text, bool error) {
        if (!alive || !status)
            return;
        status->setStyleSheet(error ? QStringLiteral("color:#ffb3c7;")
                                    : QStringLiteral("color:#fff6e8;"));
        status->setText(text);
    };
    auto updateAccount = [this, alive, accountLabel, loginPane, logout, user, pass,
                          loginButton, registerButton] {
        if (!alive)
            return;
        const bool logged = leaderboard->isLoggedIn();
        accountLabel->setText(logged ? QStringLiteral("已登录：") + leaderboard->username()
                                     : QStringLiteral("未登录"));
        loginPane->setVisible(!logged);
        logout->setVisible(logged);
        logout->setEnabled(true);
        loginButton->setEnabled(true);
        registerButton->setEnabled(true);
        if (logged)
            pass->clear();
        Q_UNUSED(user);
    };
    auto loadBoard = [this, alive, table, refresh, setStatus](const QString &doneMessage) {
        if (!alive)
            return;
        refresh->setEnabled(false);
        setStatus(QStringLiteral("正在加载排行榜…"), false);
        leaderboard->fetchLeaderboard(
            [alive, table, refresh, setStatus, doneMessage](
                bool ok, const QVector<LeaderboardEntry> &entries, const QString &message) {
                if (!alive)
                    return;
                refresh->setEnabled(true);
                if (!ok) {
                    setStatus(QStringLiteral("排行榜加载失败：") + message, true);
                    return;
                }
                table->setRowCount(entries.size());
                for (int row = 0; row < entries.size(); ++row) {
                    const auto &entry = entries.at(row);
                    const QStringList values{
                        QString::number(entry.rank), entry.username,
                        QString::number(entry.score),
                        entry.cleared ? QStringLiteral("通关") : QStringLiteral("失败"),
                        QString::number(entry.kills), QString::number(entry.graze),
                        leaderboardDuration(entry.durationMs), leaderboardTime(entry.submittedAt)};
                    for (int column = 0; column < values.size(); ++column) {
                        auto *item = new QTableWidgetItem(values.at(column));
                        item->setTextAlignment(Qt::AlignCenter);
                        table->setItem(row, column, item);
                    }
                }
                if (!doneMessage.isEmpty())
                    setStatus(doneMessage, false);
                else if (entries.isEmpty())
                    setStatus(QStringLiteral("排行榜暂无成绩，快去上传第一条吧。"), false);
                else
                    setStatus(QStringLiteral("共 %1 条成绩").arg(entries.size()), false);
            });
    };
    auto uploadPendingScore = [this, alive, setStatus, updateAccount, loadBoard] {
        if (!alive)
            return;
        const auto &e = game->engine;
        if (page != Result || e.mode != GameMode::Single)
            return;
        setStatus(QStringLiteral("正在上传本局成绩…"), false);
        leaderboard->uploadScore(
            e.score, e.cleared, e.kills, e.graze, e.lives,
            int(qint64(e.frame) * 1000 / GameEngine::Fps),
            [this, alive, setStatus, updateAccount, loadBoard](
                bool ok, bool improved, int bestScore, int rank, const QString &message) {
                if (!alive)
                    return;
                if (!ok) {
                    if (!leaderboard->isLoggedIn()) {
                        updateAccount();
                        setStatus(QStringLiteral("登录已失效，请重新登录后再上传。"), true);
                    } else {
                        setStatus(QStringLiteral("上传失败：") + message, true);
                    }
                    return;
                }
                const QString text = improved
                    ? QStringLiteral("上传成功：当前最高分 %1，第 %2 名。").arg(bestScore).arg(rank)
                    : QStringLiteral("本次成绩未超过个人最高分 %1，第 %2 名。").arg(bestScore).arg(rank);
                loadBoard(text);
            });
    };
    auto submitAuth = [this, alive, user, pass, loginButton, registerButton, setStatus,
                       updateAccount, uploadPendingScore, pendingUpload](bool registering) {
        if (!alive)
            return;
        const QString username = user->text().trimmed();
        const QString password = pass->text();
        if (username.isEmpty() || password.isEmpty()) {
            setStatus(QStringLiteral("请填写用户名和密码"), true);
            return;
        }
        loginButton->setEnabled(false);
        registerButton->setEnabled(false);
        setStatus(registering ? QStringLiteral("正在注册…") : QStringLiteral("正在登录…"), false);
        auto authDone = [this, alive, pass, loginButton, registerButton, setStatus,
                         updateAccount, uploadPendingScore, registering, pendingUpload](
                            bool ok, const QString &message) {
            if (!alive)
                return;
            loginButton->setEnabled(true);
            registerButton->setEnabled(true);
            if (!ok) {
                setStatus((registering ? QStringLiteral("注册失败：") : QStringLiteral("登录失败："))
                              + message, true);
                return;
            }
            pass->clear();
            updateAccount();
            setStatus(registering ? QStringLiteral("注册成功，已登录。")
                                  : QStringLiteral("登录成功。"), false);
            if (pendingUpload)
                uploadPendingScore();
        };
        if (registering)
            leaderboard->registerAccount(username, password, authDone);
        else
            leaderboard->login(username, password, authDone);
    };

    connect(loginButton, &QPushButton::clicked, &dialog, [submitAuth] { submitAuth(false); });
    connect(registerButton, &QPushButton::clicked, &dialog, [submitAuth] { submitAuth(true); });
    connect(pass, &QLineEdit::returnPressed, loginButton, &QPushButton::click);
    connect(logout, &QPushButton::clicked, &dialog, [this, alive, logout, setStatus, updateAccount] {
        if (!alive)
            return;
        logout->setEnabled(false);
        setStatus(QStringLiteral("正在退出登录…"), false);
        leaderboard->logout([alive, logout, setStatus, updateAccount](bool ok, const QString &message) {
            if (!alive)
                return;
            logout->setEnabled(true);
            updateAccount();
            if (ok)
                setStatus(QStringLiteral("已退出登录。"), false);
            else
                setStatus(QStringLiteral("本机登录已清除，服务器未确认：") + message, true);
        });
    });
    connect(refresh, &QPushButton::clicked, &dialog, [loadBoard] {
        loadBoard(QString());
    });

    updateAccount();
    loadBoard(pendingUpload && !leaderboard->isLoggedIn()
        ? QStringLiteral("请先登录或注册，登录后会自动上传本局成绩。") : QString());
    dialog.exec();
}

// 用纳秒乘以 60 累加。达到十亿就执行一帧，最多追赶 6 帧。
void MainWindow::tick()
{
    if (page != Playing) {
        menu->update();
        return;
    }
    const auto ns = elapsed.nsecsElapsed();
    elapsed.restart();
    budget += qMin<qint64>(ns, 100000000) * GameEngine::Fps;
    if (budget < 1000000000) return;
    auto down = [this](int k) { return held.contains(k); };
    if (onlineActive) {
        // 联机锁步：本地输入先送给会话，等双方这一帧的输入都到齐才推进游戏。
        const Input local{down(Qt::Key_Left) || down(Qt::Key_A),
                          down(Qt::Key_Right) || down(Qt::Key_D),
                          down(Qt::Key_Up) || down(Qt::Key_W),
                          down(Qt::Key_Down) || down(Qt::Key_S),
                          down(Qt::Key_Shift), bomb};
        Input playerInput, allyInput;
        quint64 tick = 0;
        const bool stepped = online->tryStep(local, &playerInput, &allyInput, &tick);
        budget = 0;
        if (stepped) {
            auto &e = game->engine;
            e.step(playerInput, allyInput);
            bomb = false;
            if (e.phase == 1 && e.phaseFrame == 0) audio.music("boss");
            for (const auto &sound : std::as_const(e.sounds)) audio.play(sound);
            if (e.finished)
                finishGame();
            else if (tick % 60 == 0)
                online->sendChecksum(tick, e.stateChecksum());
        }
    } else {
        while (budget >= 1000000000 && page == Playing) {
            budget -= 1000000000;
            advance({down(Qt::Key_Left) || down(Qt::Key_A), down(Qt::Key_Right) || down(Qt::Key_D),
                     down(Qt::Key_Up) || down(Qt::Key_W), down(Qt::Key_Down) || down(Qt::Key_S),
                     down(Qt::Key_Shift), std::exchange(bomb, false)});
        }
    }
    if (fpsClock.elapsed() >= 1000) {
        game->fps = qRound(paints * 1000.0 / fpsClock.restart());
        paints = 0;
    }
    if (page == Playing) game->update();
}

// 消费当前帧的音效事件。阶段一入场时才换 BGM。
void MainWindow::advance(const Input &input)
{
    if (page != Playing) return;
    auto &e = game->engine;
    const int oldPhase = e.phase;
    Input allyInput;
    if (e.mode != GameMode::Single)
        allyInput = allyAI.next(e);
    e.step(input, allyInput);
    if (e.phase == 1 && e.phaseFrame == 0) audio.music("boss");
    if (e.phase != oldPhase && e.phase > 0)
        allyEvent(AllyEvent::BossPhase);
    if (!lowHealthAnnounced && (e.lives <= 1
        || (e.ally.active && e.ally.durability <= 1))) {
        lowHealthAnnounced = true;
        allyEvent(AllyEvent::LowHealth);
    } else if (e.lives > 1 && (!e.ally.active || e.ally.durability > 1)) {
        lowHealthAnnounced = false;
    }
    for (const auto &sound : std::as_const(e.sounds)) audio.play(sound);
    if (e.finished) finishGame();
}

// 本地规则在这里切换高层计划并显示台词；之后接入 LLM 时只在同一入口替换计划来源。
void MainWindow::allyEvent(AllyEvent event)
{
    auto &e = game->engine;
    if (e.mode != GameMode::DuoLocal && e.mode != GameMode::DuoLLM)
        return;
    const AllyPlan plan = e.mode == GameMode::DuoLLM
        ? llm->decide(e, event) : allyAI.decide(e, event);
    allyAI.setPlan(plan);
    if (!plan.line.isEmpty()) {
        e.allyLine = plan.line;
        e.allyLineFrames = 4 * GameEngine::Fps;
    }
}

// 只有 Playing 可以结算。写入后立即切页，后续定时器无法再写入这一局。
void MainWindow::finishGame()
{
    const auto &e = game->engine;
    if (page != Playing || !e.finished) return;
    const bool onlineGame = e.mode == GameMode::DuoOnline;
    newBest = false;
    if (onlineGame) {
        onlineActive = false;
    } else {
        allyEvent(AllyEvent::Finish);
        newBest = e.score > stats.highScore;
        if (db.insert({e.score, int(qint64(e.frame) * 1000 / GameEngine::Fps), e.cleared,
                       e.kills, e.graze, e.lives, 3 - e.bombs})) {
            stats = db.stats();
            warning = db.error();
        } else {
            newBest = false;
            warning = "本局战绩未保存  ·  " + db.error();
        }
    }
    switchTo(Result);
}

// 每次筛选和排序都重新查询。表头只影响显示，不改变数据库字段。
void MainWindow::refreshRecords()
{
    model.best = stats.highScore;
    if (!db.load(&model, filter, byScore, descending)) {
        model.clear();
        warning = db.error();
        return;
    }
    const QStringList headers{"游玩日期", "得分", "时间", "结果", "击破", "擦弹"};
    for (int i = 0; i < headers.size(); ++i)
        model.setHeaderData(i, Qt::Horizontal, headers[i]);
    table->horizontalHeader()->setSectionResizeMode(0, QHeaderView::ResizeToContents);
    table->scrollToTop();
}

// 失焦自动暂停，防止 Alt+Tab 时丢失的抬键事件导致粘键。
void MainWindow::changeEvent(QEvent *event)
{
    QMainWindow::changeEvent(event);
    if (page == Playing && event->type() == QEvent::ActivationChange && !isActiveWindow()) {
        if (onlineActive) {
            // 联机不能暂停，否则两端会不同步；失去焦点时只松开按键，让游戏继续进行。
            held.clear();
            bomb = false;
        } else {
            switchTo(Paused);
        }
    }
}

// 忽略系统重复按键，连续移动和连射由每帧读取的集合驱动。
void MainWindow::keyPressEvent(QKeyEvent *event)
{
    const int key = event->key();
    if (event->isAutoRepeat() && (page == Playing || key == Qt::Key_Escape ||
        key == Qt::Key_Z || key == Qt::Key_Return || key == Qt::Key_Enter)) return;
    if (key == Qt::Key_Escape) {
        if (page == Playing && onlineActive)
            return;
        back();
    } else if (page == Playing) {
        if (key == Qt::Key_X && !held.contains(key)) bomb = true;
        held.insert(key);
    } else if (key == Qt::Key_Up || key == Qt::Key_W) {
        select((cursor + itemCount() - 1) % itemCount());
    } else if (key == Qt::Key_Down || key == Qt::Key_S) {
        select((cursor + 1) % itemCount());
    } else if (key == Qt::Key_Left || key == Qt::Key_Right) {
        const int dir = key == Qt::Key_Right ? 1 : -1;
        if (page == Settings && cursor < 5) activate(dir);
        else if (page == Records) select((cursor + itemCount() + dir) % itemCount());
    } else if (page == Records && (key == Qt::Key_PageDown || key == Qt::Key_PageUp)) {
        table->verticalScrollBar()->triggerAction(key == Qt::Key_PageDown ?
            QAbstractSlider::SliderPageStepAdd : QAbstractSlider::SliderPageStepSub);
    } else if (key == Qt::Key_Return || key == Qt::Key_Enter || key == Qt::Key_Z) {
        activate();
    } else {
        QMainWindow::keyPressEvent(event);
    }
}

void MainWindow::keyReleaseEvent(QKeyEvent *event)
{
    if (!event->isAutoRepeat()) held.remove(event->key());
}

// 统一接管菜单画布上的绘制与命中测试，原生滑块和表格仍处理自己的事件。
bool MainWindow::eventFilter(QObject *watched, QEvent *event)
{
    if (watched == game && event->type() == QEvent::Paint && page == Playing) ++paints;
    if (watched != menu) return false;
    if (event->type() == QEvent::Paint) {
        paintMenu();
        return true;
    }
    if (event->type() == QEvent::Resize) placeControls();
    if (event->type() == QEvent::MouseMove || event->type() == QEvent::MouseButtonPress) {
        auto *m = static_cast<QMouseEvent *>(event);
        const QPointF point = layoutTransform().inverted().map(m->position());
        for (int i = 0; i < itemCount(); ++i) {
            if (!itemRect(i).contains(point)) continue;
            menu->setCursor(Qt::PointingHandCursor);
            select(i);
            if (m->button() == Qt::LeftButton) activate();
            return true;
        }
        menu->unsetCursor();
    }
    return false;
}

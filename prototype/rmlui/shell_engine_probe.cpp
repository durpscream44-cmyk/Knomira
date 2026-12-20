// PLAY-01F: original engine bridge for an explicitly isolated desktop probe.
// The target compiling this file MUST carry KNOMIRA_ISOLATED_TEST_DATA_ROOT.
#include "shell_engine_probe.h"

#include "../../src/base/config.h"
#include "../../src/base/db.h"
#include "../../src/base/global.h"
#include "../../src/base/io.h"
#include "../../src/base/io_data_root.h"
#include "../../src/game/gamemanager.h"
#include "../../src/game/game.h"
#include "../../src/game/jobmanager.h"
#include "../../src/game/newgamesettings.h"
#include "../../src/gui/eventconnector.h"
#include "../../src/gui/strings.h"

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QTemporaryDir>
#include <QThread>

#ifndef KNOMIRA_ISOLATED_TEST_DATA_ROOT
#error The shell-engine probe must never use the production save root
#endif

namespace {
bool fail(QString* error, const QString& detail) {
    if (error) *error = detail;
    return false;
}
}

KnomiraShellEngineProbe::KnomiraShellEngineProbe() = default;

KnomiraShellEngineProbe::~KnomiraShellEngineProbe() {
    // Manager owns EventConnector and all original aggregator QObjects.
    manager_.reset();
    Global::cfg = nullptr;
    config_.reset();
    root_.reset();
    qunsetenv("KNOMIRA_TEST_DATA_ROOT");
}

bool KnomiraShellEngineProbe::prepare(QString* error) {
    if (manager_) return true;
    if (config_ || root_)
        return fail(error, QStringLiteral("An earlier engine bootstrap failed; restart this probe."));

    qputenv("ALSOFT_DRIVERS", "null");
    root_ = std::make_unique<QTemporaryDir>();
    if (!root_->isValid())
        return fail(error, QStringLiteral("Could not allocate a disposable test directory."));
    QFile marker(root_->filePath(QStringLiteral(".knomira-isolated-test-root")));
    if (!marker.open(QIODevice::WriteOnly) || marker.write("PLAY-01F\n") != 9)
        return fail(error, QStringLiteral("Could not mark the disposable test directory."));
    marker.close();

    const QString root = QDir(root_->path()).canonicalPath();
    if (root.isEmpty() ||
        !qputenv("KNOMIRA_TEST_DATA_ROOT", root.toLocal8Bit()) ||
        Knomira::DataPaths::validateIsolatedTestRoot(root) != root ||
        IO::getDataFolder() != root)
        return fail(error, QStringLiteral("Isolated engine data-root validation failed."));

    config_ = std::make_unique<Config>();
    if (!config_->valid())
        return fail(error, QStringLiteral("Original game configuration did not initialize."));
    Global::cfg = config_.get();
    if (!DB::init())
        return fail(error, QStringLiteral("Original game database did not initialize."));
    DB::initStructs();
    if (!Strings::gi().init())
        return fail(error, QStringLiteral("Original game strings did not initialize."));

    manager_ = std::make_unique<GameManager>();
    if (!manager_->eventConnector() || !Global::newGameSettings ||
        manager_->game() || manager_->thread() != QThread::currentThread())
        return fail(error, QStringLiteral("Original GameManager failed the UI-thread bootstrap."));
    return true;
}

bool KnomiraShellEngineProbe::startNewGame(QString* error) {
    QString content = qEnvironmentVariable("KNOMIRA_TEST_CONTENT_DIR");
    if (content.isEmpty()) {
        const QString adjacentTestContent = QDir::cleanPath(
            QCoreApplication::applicationDirPath() + QStringLiteral("/test-content"));
        if (QFileInfo::exists(adjacentTestContent + QStringLiteral("/tilesheet/default.png")))
            content = adjacentTestContent;
    }
    if (content.isEmpty())
        return fail(error, QStringLiteral(
            "No test tilesheets supplied. Set KNOMIRA_TEST_CONTENT_DIR or stage authorized assets in test-content beside the executable."));
    if (!QDir::isAbsolutePath(content) ||
        !QFileInfo::exists(content + QStringLiteral("/tilesheet/default.png")))
        return fail(error, QStringLiteral("Authorized test content directory is invalid."));
    if (!prepare(error))
        return false;
    if (manager_->game())
        return fail(error, QStringLiteral("A test colony is already running."));

    const QString assetDir = QDir(content).canonicalPath();
    if (assetDir.isEmpty())
        return fail(error, QStringLiteral("Test asset directory could not be resolved."));
    qInfo() << "Isolated probe content directory:" << assetDir;

    // The original world renderer reads these GLSL files from cfg->dataPath.
    // Fail before creating a test colony: tilesheets alone are not sufficient
    // to initialize the real OpenGL renderer. Names are fixed repo assets.
    for (const char* shaderName : {
             "world_v.glsl", "world_f.glsl", "worldupdate_c.glsl",
             "thoughtbubble_v.glsl", "thoughtbubble_f.glsl",
             "selection_v.glsl", "selection_f.glsl",
             "axle_v.glsl", "axle_f.glsl" }) {
        const QString relativePath =
            QStringLiteral("shaders/") + QString::fromLatin1(shaderName);
        QFile shader(assetDir + QStringLiteral("/") + relativePath);
        if (!shader.open(QIODevice::ReadOnly) || shader.size() <= 0)
            return fail(error, QStringLiteral("Required renderer shader missing, unreadable or empty: ")
                               + relativePath);
    }

    for (const auto& aiId : DB::ids("AI")) {
        const QString xmlName = DB::select("BehaviorTree", "AI", aiId).toString();
        const QString relativePath = QStringLiteral("ai/") + xmlName;
        if (xmlName.isEmpty() || QFileInfo(xmlName).fileName() != xmlName ||
            !QFileInfo::exists(assetDir + QStringLiteral("/") + relativePath))
            return fail(error, QStringLiteral("Required behavior tree missing or invalid: ")
                               + relativePath);
    }

    for (const char* jsonName : {"newgame.json", "profs.json"}) {
        const QString relativePath = QStringLiteral("JSON/") + QString::fromLatin1(jsonName);
        QFile jsonFile(assetDir + QStringLiteral("/") + relativePath);
        if (!jsonFile.open(QIODevice::ReadOnly) || jsonFile.size() <= 0)
            return fail(error, QStringLiteral("Required game configuration missing, unreadable or empty: ")
                               + relativePath);
    }

    for (const auto& row : DB::selectRows("BaseSprites")) {
        const QString tilesheet = row.value("Tilesheet").toString();
        if (tilesheet.isEmpty() || QFileInfo(tilesheet).fileName() != tilesheet ||
            !QFileInfo::exists(assetDir + QStringLiteral("/tilesheet/") + tilesheet))
            return fail(error, QStringLiteral("Required original tilesheet missing or invalid: ") + tilesheet);
    }

    // These are explicit *test-only* embark parameters, not player defaults.
    // A real New Game configuration screen must precede shipping integration.
    config_->set("dataPath", assetDir);
    config_->set("CurrentVersion", QStringLiteral("0.9.0.0"));
    auto* embark = Global::newGameSettings;
    // NewGameSettings setters report *whether a value changed*, not whether
    // the assignment succeeded. A repeated value is valid and must not block.
    const QString colonyName = QStringLiteral("RmlUi Probe Colony");
    const QString colonySeed = QStringLiteral("120531");
    embark->setKingdomName(colonyName);
    embark->setSeed(colonySeed);
    if (embark->kingdomName() != colonyName || embark->seed() != colonySeed)
        return fail(error, QStringLiteral("Test embark values could not be applied."));
    embark->setWorldSize(64);
    embark->setZLevels(130);
    embark->setGround(100);
    embark->setNumGnomes(1);
    embark->setPeaceful(true);
    embark->setOceanSize(0);
    embark->setRivers(0);

    // This calls the same original EventConnector path as PLAY-01E's smoke.
    // Synchronous on the UI thread for this controlled proof; do not claim
    // it is responsive game-thread or world-renderer integration.
    manager_->eventConnector()->onStartNewGame();
    if (!manager_->game())
        return fail(error, QStringLiteral("Original engine did not create a test colony."));
    manager_->eventConnector()->onSetPause(true);
    return true;
}

bool KnomiraShellEngineProbe::hasGame() const {
    return manager_ && manager_->game();
}

bool KnomiraShellEngineProbe::paused() const {
    return !manager_ || manager_->thread() != QThread::currentThread() ||
           manager_->paused();
}

bool KnomiraShellEngineProbe::fast() const {
    return manager_ && manager_->thread() == QThread::currentThread() &&
           manager_->gameSpeed() == GameSpeed::Fast;
}

bool KnomiraShellEngineProbe::setPaused(bool paused) {
    if (!manager_ || manager_->thread() != QThread::currentThread() || !hasGame())
        return false;
    manager_->eventConnector()->onSetPause(paused);
    return manager_->paused() == paused;
}

bool KnomiraShellEngineProbe::setFast(bool fast) {
    if (!manager_ || manager_->thread() != QThread::currentThread() || !hasGame())
        return false;
    const auto speed = fast ? GameSpeed::Fast : GameSpeed::Normal;
    manager_->eventConnector()->onSetGameSpeed(speed);
    return manager_->gameSpeed() == speed;
}

QString KnomiraShellEngineProbe::saveRoot() const {
    return root_ && root_->isValid()
        ? root_->path() + QStringLiteral("/save")
        : QString();
}

int KnomiraShellEngineProbe::jobCount() const {
    if (!manager_ || manager_->thread() != QThread::currentThread() ||
        !manager_->game() || !manager_->game()->jm())
        return -1;
    return int(manager_->game()->jm()->allJobs().size());
}

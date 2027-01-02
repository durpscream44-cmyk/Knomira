// Original engine bridge. A target compiling this file carries exactly one of
// KNOMIRA_ISOLATED_TEST_DATA_ROOT (tests, disposable folder) and KNOMIRA_PLAYER (the game).
#include "shell_engine_probe.h"
#include "session_archive.h"
#include "embark_world.h"

#include "../../src/base/config.h"
#include "../../src/base/db.h"
#include "../../src/base/global.h"
#include "../../src/base/io.h"
#include "../../src/base/io_data_root.h"
#include "../../src/game/gamemanager.h"
#include "../../src/game/game.h"
#include "../../src/game/gnome.h"
#include "../../src/game/gnomemanager.h"
#include "../../src/game/militarymanager.h"
#include "../../src/game/jobmanager.h"
#include "../../src/game/newgamesettings.h"
#include "../../src/gui/eventconnector.h"
#include "../../src/gui/strings.h"

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QTemporaryDir>
#include <QSet>
#include <QThread>
#include <algorithm>

#if defined(KNOMIRA_ISOLATED_TEST_DATA_ROOT) == defined(KNOMIRA_PLAYER)
#error Choose the test root or the player's folder, never both or neither
#endif

namespace {
bool fail(QString* error, const QString& detail) {
    if (error) *error = detail;
    return false;
}

#ifdef KNOMIRA_PLAYER
constexpr auto SimplePictures = "/simple-tiles";

bool hasAllSheets(const QString& folder) {
    if (folder.isEmpty() || !QDir(folder).exists()) return false;
    QSet<QString> sheets;
    for (const auto& row : DB::selectRows("BaseSprites")) sheets.insert(row.value("Tilesheet").toString());
    return !sheets.isEmpty() && std::all_of(sheets.cbegin(), sheets.cend(), [&](const QString& name) {
        return !name.isEmpty() && QFileInfo(folder + QLatin1Char('/') + name).isFile(); });
}

// The player's choice, then the places a tilesheet folder usually is, then the simple set of this repository.
QString findPictures(Config* config, const QString& content) {
    QStringList places{config->get("picturesChosen").toString(), content + QStringLiteral("/tilesheet"),
                       IO::getDataFolder() + QStringLiteral("/tilesheet")};
#ifdef Q_OS_WIN
    for (const char* variable : {"ProgramFiles(x86)", "ProgramFiles"})
        if (const QString programs = qEnvironmentVariable(variable); !programs.isEmpty())
            places << QDir::fromNativeSeparators(programs) + QStringLiteral("/Steam/steamapps/common/Ingnomia/content/tilesheet");
#endif
    places << content + QLatin1String(SimplePictures);
    for (const auto& place : places)
        if (hasAllSheets(place)) return QDir(place).canonicalPath();
    return {};
}
#endif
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

bool KnomiraShellEngineProbe::openDataRoot(QString* error) {
#ifdef KNOMIRA_PLAYER
    const QString folder = IO::getDataFolder();
    if (folder.isEmpty() || !QDir().mkpath(folder + QStringLiteral("/save")))
        return fail(error, QStringLiteral("The folder for saved games cannot be created: ") + folder);
    dataRoot_ = QDir(folder).canonicalPath();
    if (dataRoot_.isEmpty())
        return fail(error, QStringLiteral("The folder for saved games cannot be opened: ") + folder);
#else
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
    dataRoot_ = root;
#endif
    return true;
}

bool KnomiraShellEngineProbe::prepare(QString* error) {
    if (manager_) return true;
    if (config_ || root_)
        return fail(error, QStringLiteral("An earlier engine bootstrap failed; restart this probe."));

    if (!openDataRoot(error)) return false;

    config_ = std::make_unique<Config>();
    if (!config_->valid())
        return fail(error, QStringLiteral("Original game configuration did not initialize."));
    Global::cfg = config_.get();
#ifdef KNOMIRA_PLAYER
    // Settings a new player has never seen. An older settings file keeps what it says.
    const auto usual = [this](const char* key, const QVariant& value) {
        if (!config_->get(key).isValid()) config_->set(key, value);
    };
    usual("AutoSaveContinue", true);
    usual("AudioMasterVolume", 0.5);
    usual("lightMin", 0.3);
#endif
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

bool KnomiraShellEngineProbe::startNewGame(QString* error, const QString& colonyName,
                                         const QString& colonySeed, int settlers, const Overworld* world) {
    if (colonyName.trimmed().isEmpty() || colonyName.size() > 48 ||
        colonyName.contains('/') || colonyName.contains('\\') || colonyName.contains(':') ||
        colonyName == "." || colonyName == ".." || colonySeed.isEmpty() || colonySeed.size() > 12 ||
        !std::all_of(colonySeed.cbegin(), colonySeed.cend(), [](QChar c) { return c.isDigit(); }) ||
        settlers < 1 || settlers > MaxSettlers)
        return fail(error, QStringLiteral("Invalid colony setup."));
    if (!prepare(error) || !prepareContent(error)) return false;
    if (manager_->game())
        return fail(error, QStringLiteral("A colony is already running."));

    auto* embark = Global::newGameSettings;
    // Setters report whether a value changed. Repeated values are valid.
#ifdef KNOMIRA_PLAYER
    const QString name = freeColonyName(colonyName);
#else
    const QString name = colonyName;
#endif
    embark->setKingdomName(name);
    embark->setSeed(colonySeed);
    if (embark->kingdomName() != name || embark->seed() != colonySeed)
        return fail(error, QStringLiteral("Test embark values could not be applied."));
    configureEmbarkWorld(embark, settlers);
    Overworld::chosen.clear();
    if (world && world->settled()) {
        applyClimate(embark, *world);
        Overworld::chosen = world->serialize();
    }
    manager_->eventConnector()->onStartNewGame();
    if (!manager_->game())
        return fail(error, QStringLiteral("The world could not be made."));
    manager_->eventConnector()->onSetPause(true);
    if (manager_->game()->gm()->gnomes().size() != settlers)
        return fail(error, QStringLiteral("Colony started with an unexpected population."));
    return true;
}

bool KnomiraShellEngineProbe::prepareContent(QString* error) {
#ifdef KNOMIRA_PLAYER
    const QString content = QDir(QCoreApplication::applicationDirPath() + QStringLiteral("/content")).absolutePath();
    const QString assetDir = QDir(content).canonicalPath();
    if (assetDir.isEmpty())
        return fail(error, QStringLiteral("The content folder beside the game is missing. Unpack the whole download again."));
#else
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
    const QString assetDir = QDir(content).canonicalPath();
    if (assetDir.isEmpty())
        return fail(error, QStringLiteral("Test asset directory could not be resolved."));
#endif
    qInfo() << "Content directory:" << assetDir;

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

#ifdef KNOMIRA_PLAYER
    const QString sheets = findPictures(config_.get(), assetDir);
    if (sheets.isEmpty())
        return fail(error, QStringLiteral("The pictures of the game are missing. Choose their folder in the main menu, Pictures."));
    config_->set("tilesheetPath", sheets);
    // Sounds usually lie beside the pictures: content/tilesheet and content/audio.
    const QString sounds = QDir::cleanPath(sheets + QStringLiteral("/../audio"));
    config_->set("audioPath", QFileInfo(sounds).isDir() ? sounds : QString());
#else
    for (const auto& row : DB::selectRows("BaseSprites")) {
        const QString tilesheet = row.value("Tilesheet").toString();
        if (tilesheet.isEmpty() || QFileInfo(tilesheet).fileName() != tilesheet ||
            !QFileInfo::exists(assetDir + QStringLiteral("/tilesheet/") + tilesheet))
            return fail(error, QStringLiteral("Required original tilesheet missing or invalid: ") + tilesheet);
    }
#endif

    config_->set("dataPath", assetDir);
    config_->set("CurrentVersion", QStringLiteral("0.9.0.0"));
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
    return dataRoot_.isEmpty() ? QString() : dataRoot_ + QStringLiteral("/save");
}

int KnomiraShellEngineProbe::jobCount() const {
    if (!manager_ || manager_->thread() != QThread::currentThread() ||
        !manager_->game() || !manager_->game()->jm())
        return -1;
    return int(manager_->game()->jm()->allJobs().size());
}

// Resolve live objects on the owning thread. Never retain pointers across loads.
QString KnomiraShellEngineProbe::squadStatus() const {
    if (!manager_ || manager_->thread() != QThread::currentThread() || !manager_->game())
        return QStringLiteral("No test colony.");
    auto* game = manager_->game();
    auto* military = game->mil();
    auto* gnomes = game->gm();
    if (!military || !gnomes) return QStringLiteral("Squads unavailable.");
    for (auto* gnome : gnomes->gnomes()) {
        if (!gnome || gnome->id() != selectedSettler_) continue;
        const auto* squad = military->getSquadForGnome(selectedSettler_);
        return QStringLiteral("%1 (#%2) | %3 | Mood: %5 | Squads: %4")
            .arg(gnome->name()).arg(selectedSettler_)
            .arg(squad ? squad->name : QStringLiteral("Unassigned"))
            .arg(military->squads().size())
            .arg(Mood::word(gnome->need("Happiness")).toLower());
    }
    return QStringLiteral("Select a settler | %1 squads").arg(military->squads().size());
}

unsigned int KnomiraShellEngineProbe::selectedSquadId() const {
    if (!manager_ || manager_->thread() != QThread::currentThread() || !manager_->game() ||
        !manager_->game()->mil() || !selectedSettler_) return 0;
    const auto* squad = manager_->game()->mil()->getSquadForGnome(selectedSettler_);
    return squad ? squad->id : 0;
}

bool KnomiraShellEngineProbe::selectNextSettler() {
    if (!manager_ || manager_->thread() != QThread::currentThread() ||
        !manager_->game() || !manager_->game()->gm()) return false;
    QList<unsigned int> ids;
    for (auto* gnome : manager_->game()->gm()->gnomes())
        if (gnome) ids.append(gnome->id());
    if (ids.isEmpty()) { selectedSettler_ = 0; return false; }
    std::sort(ids.begin(), ids.end());
    auto next = std::upper_bound(ids.begin(), ids.end(), selectedSettler_);
    selectedSettler_ = next == ids.end() ? ids.first() : *next;
    return true;
}

bool KnomiraShellEngineProbe::addTestSquad() {
    if (!manager_ || manager_->thread() != QThread::currentThread() ||
        !manager_->game() || !manager_->game()->mil()) return false;
    manager_->game()->mil()->addSquad();
    return true;
}

bool KnomiraShellEngineProbe::moveSelectedSettler(bool forward) {
    if (!manager_ || manager_->thread() != QThread::currentThread() ||
        !manager_->game() || !manager_->game()->mil() || !manager_->game()->gm() ||
        !selectedSettler_) return false;
    bool exists = false;
    for (auto* gnome : manager_->game()->gm()->gnomes())
        if (gnome && gnome->id() == selectedSettler_) { exists = true; break; }
    if (!exists) return false;
    auto* military = manager_->game()->mil();
    const auto& squads = military->squads();
    const auto* current = military->getSquadForGnome(selectedSettler_);
    // The legacy move-down method can duplicate a member at the last
    // boundary. Only invoke it when there is a next squad.
    if (forward && current && (!squads.size() || squads.last().id == current->id))
        return false;
    return forward ? military->moveGnomeDown(selectedSettler_)
                   : military->moveGnomeUp(selectedSettler_);
}

bool KnomiraShellEngineProbe::unassignSelectedSettler() {
    if (!manager_ || manager_->thread() != QThread::currentThread() ||
        !manager_->game() || !manager_->game()->mil() || !selectedSettler_) return false;
    return manager_->game()->mil()->removeGnome(selectedSettler_);
}

// Only whole saves below the save folder of this session or player.
bool KnomiraShellEngineProbe::validSlot(const QString& slot) const {
    if (dataRoot_.isEmpty() || slot.isEmpty()) return false;
#ifndef KNOMIRA_PLAYER
    if (Knomira::DataPaths::validateIsolatedTestRoot(dataRoot_) != dataRoot_) return false;
#endif
    const QString canonicalSlot = QDir(slot).canonicalPath();
    const QString savePath = QDir(saveRoot()).canonicalPath();
    if (savePath.isEmpty() || canonicalSlot.isEmpty() ||
        !savePath.startsWith(dataRoot_ + QLatin1Char('/')) ||
        !canonicalSlot.startsWith(savePath + QLatin1Char('/')))
        return false;
    for (const char* name : {"game.json", "world.dat"}) {
        const QFileInfo file(canonicalSlot + QLatin1Char('/') + QString::fromLatin1(name));
        if (!file.isFile() || file.size() <= 0 ||
            !file.canonicalFilePath().startsWith(canonicalSlot + QLatin1Char('/')))
            return false;
    }
    return true;
}

bool KnomiraShellEngineProbe::deleteSave(const QString& slot, QString* error) {
    const QString path = QDir(slot).canonicalPath();
    QDir colony(path);
    // <save>/<colony>/<slot>, nothing above and nothing else.
    if (!validSlot(slot) || !colony.cdUp() || QFileInfo(colony.path()).canonicalPath() != QDir(saveRoot()).canonicalPath())
        return fail(error, QStringLiteral("This is not a save of the game."));
    if (!QDir(path).removeRecursively())
        return fail(error, QStringLiteral("The save could not be deleted whole. Another program may be using it."));
    if (lastTestSave_ == path) lastTestSave_.clear();
    QDir().rmdir(colony.path());   // only when it was the last one
    return true;
}

QString KnomiraShellEngineProbe::freeColonyName(const QString& wanted) const {
    const auto taken = [this](const QString& name) {
        // IO::save names the folder after the colony, without spaces.
        return QDir(saveRoot() + QLatin1Char('/') + name.simplified().remove(QLatin1Char(' '))).exists();
    };
    QString name = wanted.simplified();
    for (int i = 2; taken(name); ++i) name = wanted.simplified() + QLatin1Char(' ') + QString::number(i);
    return name;
}

bool KnomiraShellEngineProbe::choosePictures(const QString& folder, QString* error) {
#ifdef KNOMIRA_PLAYER
    if (!config_) return fail(error, QStringLiteral("The game has not started yet."));
    QString found;
    for (const char* inside : {"", "/tilesheet", "/content/tilesheet"})
        if (!folder.isEmpty() && found.isEmpty() && hasAllSheets(folder + QLatin1String(inside)))
            found = QDir(folder + QLatin1String(inside)).canonicalPath();
    if (!folder.isEmpty() && found.isEmpty())
        return fail(error, QStringLiteral("That folder does not hold all the pictures of the game (terrain.png, gnomes.png and the others)."));
    config_->set("picturesChosen", found);
    return prepareContent(error);
#else
    Q_UNUSED(folder);
    return fail(error, QStringLiteral("Test builds take their pictures from KNOMIRA_TEST_CONTENT_DIR."));
#endif
}

QString KnomiraShellEngineProbe::pictures() const {
#ifdef KNOMIRA_PLAYER
    if (!config_) return {};
    const QString path = findPictures(config_.get(), QDir(QCoreApplication::applicationDirPath() + QStringLiteral("/content")).canonicalPath());
    return path.endsWith(QLatin1String(SimplePictures)) ? QStringLiteral("simple") : path;
#else
    return {};
#endif
}

bool KnomiraShellEngineProbe::saveTestColony(QString* error, bool automatic) {
    if (!manager_ || manager_->thread() != QThread::currentThread() || !manager_->game())
        return fail(error, QStringLiteral("There is no colony to save."));
    const bool wasPaused = manager_->paused();
    manager_->setPaused(true);
    // The engine's IO returns the actual numbered slot. All writes use the
    // already validated temporary data root, including internal autosaves.
    IO io(manager_->game(), nullptr);
    const QString slot = io.save(automatic);
    manager_->setPaused(wasPaused);
    if (!validSlot(slot))
        return fail(error, QStringLiteral("The colony could not be saved. Is the disk full? The save before this one was kept."));
    lastTestSave_ = QDir(slot).canonicalPath();
    return true;
}

bool KnomiraShellEngineProbe::hasTestSave() const {
    return validSlot(lastTestSave_);
}

QString KnomiraShellEngineProbe::exportSession(const QString& parent, QString* error) {
    if (!hasTestSave()) {
        fail(error, QStringLiteral("Save the colony before exporting."));
        return {};
    }
    const QString root = dataRoot_;
    const QString dest = QDir(parent).canonicalPath();
    if (dest.isEmpty() || dest == root || dest.startsWith(root + QLatin1Char('/'))) {
        fail(error, QStringLiteral("Choose a folder outside the game's own folder."));
        return {};
    }
    const QString result = Knomira::SessionArchive::exportSlot(lastTestSave_, dest);
    if (result.isEmpty()) fail(error, QStringLiteral("Could not export the session archive."));
    return result;
}

QString KnomiraShellEngineProbe::importSession(const QString& archive, QString* error) {
    if (dataRoot_.isEmpty() || !manager_ || manager_->game() ||
        manager_->thread() != QThread::currentThread() || !Knomira::SessionArchive::isArchive(archive)) {
        fail(error, QStringLiteral("Choose a Knomira session archive from the main menu."));
        return {};
    }
    const QString saves = saveRoot();
    if (!QDir().mkpath(saves)) {
        fail(error, QStringLiteral("Could not create the save folder."));
        return {};
    }
    QTemporaryDir imported(QDir(saves).filePath(QStringLiteral("Imported-XXXXXX")));
    const QString slot = imported.filePath(QStringLiteral("1"));
    if (!imported.isValid() || !Knomira::SessionArchive::importSlot(archive, slot) || !validSlot(slot)) {
        fail(error, QStringLiteral("Could not import the session archive."));
        return {};
    }
    imported.setAutoRemove(false); // The enclosing disposable root owns the copy.
    return QDir(slot).canonicalPath();
}

bool KnomiraShellEngineProbe::loadTestColony(QString* error) {
    return loadTestColonyFrom(lastTestSave_, error);
}

bool KnomiraShellEngineProbe::endTestColony(QString* error) {
    if (!manager_ || manager_->thread() != QThread::currentThread() || !manager_->game())
        return fail(error, QStringLiteral("There is no colony to save."));
    manager_->setPaused(true);
    manager_->endCurrentGame();
    selectedSettler_ = 0;
    return !manager_->game();
}

bool KnomiraShellEngineProbe::loadTestColonyFrom(const QString& requestedSlot, QString* error) {
    if (!manager_ || manager_->thread() != QThread::currentThread() ||
        !validSlot(requestedSlot) || !IO::saveCompatible(requestedSlot))
        return fail(error, QStringLiteral("This save cannot be opened. It is damaged or comes from a version that is too old."));
    if (!prepareContent(error)) return false;
    const QString slot = QDir(requestedSlot).canonicalPath();
    bool loaded = false;
    const auto result = QObject::connect(manager_->eventConnector(), &EventConnector::signalLoadGameDone,
                                         manager_.get(), [&](bool success) { loaded = success; });
    manager_->eventConnector()->onLoadGame(slot);
    QObject::disconnect(result);
    if (!loaded || !manager_->game()) {
        manager_->endCurrentGame();
        return fail(error, QStringLiteral("The save could not be loaded. Try an older one."));
    }
    manager_->setPaused(true);
    lastTestSave_ = slot;
    selectedSettler_ = 0;
    return true;
}

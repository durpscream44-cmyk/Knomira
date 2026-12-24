// Copyright (C) 2026 Knomira contributors.
// PLAY-01B2: initialize real Config, DB, workshop/job caches and Strings
// without linking a fake GameManager or running a world. All filesystem
// writes by real Config/IO are confined to a marked QTemporaryDir.
#include "../../src/base/config.h"
#include "../../src/base/db.h"
#include "../../src/base/global.h"
#include "../../src/base/io.h"
#include "../../src/base/io_data_root.h"
#include "../../src/gui/strings.h"

#include <QCoreApplication>
#include <QDebug>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QTemporaryDir>
#include <QSqlQuery>

// Minimal static game-global symbols used by actual DB/Strings/Position
// methods when deliberately linking without the complete GameManager.
// These are NOT substitute database, configuration, or simulation objects.
Config* Global::cfg = nullptr;
int Global::dimX = 100;
int Global::dimY = 100;
int Global::dimZ = 100;

int main(int argc, char** argv)
{
    QCoreApplication app(argc, argv);
    QTemporaryDir sandbox;
    if (!sandbox.isValid())
        return 1;
    QFile marker(sandbox.filePath(QStringLiteral(".knomira-isolated-test-root")));
    if (!marker.open(QIODevice::WriteOnly) ||
        marker.write("Knomira real engine DB bootstrap test\n") <= 0)
        return 2;
    marker.close();

    const QString expected = QDir(sandbox.path()).canonicalPath();
    if (!qputenv("KNOMIRA_TEST_DATA_ROOT", expected.toLocal8Bit()) ||
        Knomira::DataPaths::validateIsolatedTestRoot(expected) != expected ||
        IO::getDataFolder() != expected) {
        qCritical() << "Refusing engine DB startup outside isolated directory";
        return 3;
    }

    Config config;
    if (!config.valid()) {
        qCritical() << "Real configuration initialization failed";
        return 4;
    }
    Global::cfg = &config;
    if (!QFileInfo::exists(config.get(QStringLiteral("dataPath")).toString() +
                           QStringLiteral("/db/ingnomia.db.sql"))) {
        qCritical() << "The original game SQL asset is not packaged";
        Global::cfg = nullptr;
        return 5;
    }

    // A bad packaged-data path must fail explicitly, rather than silently
    // reporting successful initialization with empty game definitions.
    const QString gameDataPath = config.get(QStringLiteral("dataPath")).toString();
    config.object().insert(QStringLiteral("dataPath"),
                           QDir(expected).filePath(QStringLiteral("missing-game-data")));
    if (DB::init()) {
        qCritical() << "Missing game database was incorrectly accepted";
        Global::cfg = nullptr;
        return 16;
    }

    // A partial SQL import must be rolled back before the normal original
    // database is loaded. Use a deliberately malformed fixture in temp.
    const QString badPath = QDir(expected).filePath(QStringLiteral("bad-asset"));
    if (!QDir().mkpath(badPath + QStringLiteral("/db"))) {
        Global::cfg = nullptr;
        return 17;
    }
    QFile badSql(badPath + QStringLiteral("/db/ingnomia.db.sql"));
    if (!badSql.open(QIODevice::WriteOnly | QIODevice::Text) ||
        badSql.write("BEGIN TRANSACTION; CREATE TABLE KNOMIRA_FAILED_IMPORT(value INTEGER); "
                     "THIS IS INVALID SQL; COMMIT;") <= 0) {
        Global::cfg = nullptr;
        return 18;
    }
    badSql.close();
    config.object().insert(QStringLiteral("dataPath"), badPath);
    if (DB::init() ||
        DB::tables().contains(QStringLiteral("KNOMIRA_FAILED_IMPORT"))) {
        qCritical() << "Corrupt SQL was accepted or partially committed";
        Global::cfg = nullptr;
        return 19;
    }

    config.object().insert(QStringLiteral("dataPath"), gameDataPath);
    if (!DB::init()) {
        qCritical() << "Real original game SQL failed after recovery";
        Global::cfg = nullptr;
        return 20;
    }
    const int itemCount = DB::numRows(QStringLiteral("Items"));
    const int jobCount = DB::numRows(QStringLiteral("Jobs"));
    const int translationCount = DB::numRows(QStringLiteral("Translation"));
    if (itemCount <= 0 || jobCount <= 0 || translationCount <= 0) {
        qCritical() << "Original DB::init did not populate game data"
                    << itemCount << jobCount << translationCount;
        Global::cfg = nullptr;
        return 6;
    }

    // Actual game startup initializes DB caches after importing base SQL.
    DB::initStructs();
    const QList<QString> jobIds = DB::jobIds();
    if (jobIds.isEmpty() || DB::job(jobIds.first()).isNull()) {
        qCritical() << "Original job struct cache failed to initialize";
        Global::cfg = nullptr;
        return 7;
    }
    const auto workshops = DB::selectRows(QStringLiteral("Workshops"));
    if (workshops.isEmpty() ||
        DB::workshop(workshops.first().value(QStringLiteral("ID")).toString()).isNull()) {
        qCritical() << "Original workshop struct cache failed to initialize";
        Global::cfg = nullptr;
        return 8;
    }

    if (!Strings::gi().init()) {
        qCritical() << "Original game localization initialization failed";
        Global::cfg = nullptr;
        return 9;
    }
    const auto translations = DB::selectRows(QStringLiteral("Translation"));
    if (translations.isEmpty()) {
        Global::cfg = nullptr;
        return 10;
    }
    const QString id = translations.first().value(QStringLiteral("ID")).toString();
    const QString expectedText = translations.first().value(QStringLiteral("Text")).toString();
    if (id.isEmpty() || Strings::s(id) != expectedText) {
        qCritical() << "Original Strings lookup did not match actual DB row" << id;
        Global::cfg = nullptr;
        return 11;
    }

    // Regression: DB::initStructs must not attach ALL Jobs_Tasks and
    // Jobs_SpriteID rows to every cached job. Both tables have an ID column
    // naming the owner job. This previously multiplied cached tasks and
    // sprite records and could make unrelated job actions execute.
    const auto rawJobs = DB::selectRows(QStringLiteral("Jobs"));
    qint64 cachedTaskCount = 0;
    qint64 cachedSpriteCount = 0;
    for (const auto& rawJob : rawJobs) {
        const QString jobId = rawJob.value(QStringLiteral("ID")).toString();
        const auto cachedJob = DB::job(jobId);
        if (cachedJob.isNull()) {
            qCritical() << "Missing cached job" << jobId;
            Global::cfg = nullptr;
            return 13;
        }
        const int expectedTasks = DB::selectRows(QStringLiteral("Jobs_Tasks"), jobId).size();
        const int expectedSprites = DB::selectRows(QStringLiteral("Jobs_SpriteID"), jobId).size();
        if (cachedJob->tasks.size() != expectedTasks ||
            cachedJob->sprites.size() != expectedSprites) {
            qCritical() << "Job cache includes another job's tasks/sprites"
                        << jobId << "tasks" << cachedJob->tasks.size() << expectedTasks
                        << "sprites" << cachedJob->sprites.size() << expectedSprites;
            Global::cfg = nullptr;
            return 14;
        }
        cachedTaskCount += cachedJob->tasks.size();
        cachedSpriteCount += cachedJob->sprites.size();
    }
    const qint64 actualTaskCount = DB::numRows(QStringLiteral("Jobs_Tasks"));
    const qint64 actualSpriteCount = DB::numRows(QStringLiteral("Jobs_SpriteID"));
    if (cachedTaskCount != actualTaskCount ||
        cachedSpriteCount != actualSpriteCount) {
        qCritical() << "Job cache task/sprite totals differ from raw DB"
                    << cachedTaskCount << actualTaskCount
                    << cachedSpriteCount << actualSpriteCount;
        Global::cfg = nullptr;
        return 15;
    }
    qInfo() << "Verified per-job task/sprite scope across" << rawJobs.size()
            << "jobs:" << cachedTaskCount << "tasks,"
            << cachedSpriteCount << "sprites";

    // PLAY-02R1: deterministic naming regression. All SQL changes are confined
    // to this process's original in-memory DB and rolled back. Each fixture has
    // exactly one possible valid result, independent of the wall-clock RNG.
    const auto execSql = [](const QString& sql) {
        bool ok = false;
        DB::execQuery3(sql, ok);
        return ok;
    };
    if (!execSql("BEGIN TRANSACTION")) {
        qCritical() << "Could not begin name fixture transaction";
        Global::cfg = nullptr;
        return 21;
    }
    const bool namesOk = [&] {
        if (!execSql("ALTER TABLE Namerules_Rule RENAME TO KnomiraR1OriginalRules") ||
            !execSql("CREATE TABLE Namerules_Rule(ID TEXT, Part TEXT)") ||
            !execSql("CREATE TABLE Words_KnomiraR1Fixture(Word TEXT)") ||
            !execSql("INSERT INTO Namerules_Rule VALUES('Faction','KnomiraR1Fixture')") ||
            !execSql("INSERT INTO Words_KnomiraR1Fixture(rowid,Word) VALUES(1,'stone')"))
            return false;
        // The previous zero-based rowid lookup deterministically selected 0.
        if (Strings::gi().randomKingdomName() != "Stone")
            return false;
        if (!execSql("DELETE FROM Words_KnomiraR1Fixture") ||
            !execSql("INSERT INTO Words_KnomiraR1Fixture(rowid,Word) VALUES(17,'oak'),(25,''),(42,NULL)"))
            return false;
        if (Strings::gi().randomKingdomName() != "Oak")
            return false;
        if (!execSql("UPDATE Namerules_Rule SET Part='Compound_KnomiraR1Fixture_Singular'") ||
            Strings::gi().randomKingdomName() != "Oakoak")
            return false;
        if (!execSql("UPDATE Namerules_Rule SET Part='KnomiraR1Fixture_Missing'") ||
            Strings::gi().randomKingdomName() != "Unnamed Kingdom")
            return false;
        if (!execSql("UPDATE Namerules_Rule SET Part='Malformed_A_B_C'") ||
            Strings::gi().randomKingdomName() != "Unnamed Kingdom")
            return false;
        if (!execSql("UPDATE Namerules_Rule SET Part='KnomiraR1Fixture'") ||
            !execSql("DELETE FROM Words_KnomiraR1Fixture WHERE rowid=17") ||
            Strings::gi().randomKingdomName() != "Unnamed Kingdom")
            return false;
        if (!execSql("DELETE FROM Words_KnomiraR1Fixture") ||
            Strings::gi().randomKingdomName() != "Unnamed Kingdom")
            return false;
        return execSql("DELETE FROM Namerules_Rule") &&
               Strings::gi().randomKingdomName() == "Unnamed Kingdom";
    }();
    const bool restored = execSql("ROLLBACK");
    if (!namesOk || !restored || DB::numRows("Namerules_Rule", "Faction") <= 0 ||
        DB::tables().contains("Words_KnomiraR1Fixture")) {
        qCritical() << "Name generation fixture or rollback failed" << namesOk << restored;
        Global::cfg = nullptr;
        return 22;
    }
    qInfo() << "Verified name generation: existing rowids, gaps, empty pools and malformed rules";

    // Config/DB reads must not create a test save; the sandbox is disposable.
    if (!QDir(QDir(expected).filePath(QStringLiteral("save"))).isEmpty()) {
        qCritical() << "Engine service bootstrap unexpectedly created a save";
        Global::cfg = nullptr;
        return 12;
    }
    Global::cfg = nullptr;
    qInfo() << "Original Config/DB::init/DB::initStructs/Strings::init passed"
            << "items" << itemCount << "jobs" << jobCount
            << "translations" << translationCount;
    return 0;
}

// Test-only roundtrip through the same disposable bridge used by the world HUD.
#include "shell_engine_probe.h"
#include "save_catalog.h"
#include "auto_snapshot_schedule.h"
#include "../../src/base/gamestate.h"
#include "../../src/base/global.h"
#include "../../src/game/newgamesettings.h"

#include <QApplication>
#include <QDir>
#include <QTemporaryDir>
#include <QProcess>
#include <QFileInfo>
#include <QDebug>

int main(int argc, char** argv) {
    qputenv("QT_QPA_PLATFORM", "offscreen");
    QApplication app(argc, argv);
    AutoSnapshotSchedule schedule;
    if (schedule.due(0)) return 20;
    schedule.enable("test-folder", 100);
    if (!schedule.due(100) || schedule.folder() != "test-folder") return 21;
    schedule.scheduleNext(100);
    if (schedule.due(100 + AutoSnapshotSchedule::IntervalMs - 1) ||
        !schedule.due(100 + AutoSnapshotSchedule::IntervalMs)) return 22;
    schedule.disable();
    if (schedule.due(1000000)) return 23;
    if (app.arguments().size() == 5 && app.arguments()[1] == "--load-archive") {
        KnomiraShellEngineProbe fresh;
        QString error;
        if (!fresh.prepare(&error)) return 18;
        const QString slot = fresh.importSession(app.arguments()[2], &error);
        if (slot.isEmpty() || !fresh.loadTestColonyFrom(slot, &error) || !fresh.paused() ||
            GameState::tick != app.arguments()[3].toULongLong() || fresh.jobCount() != app.arguments()[4].toInt()) {
            qCritical() << "Fresh-process archive load failed:" << error;
            return 19;
        }
        return 0;
    }
    QString root;
    {
        KnomiraShellEngineProbe probe;
        QString error;
        if (!probe.prepare(&error)) {
            qCritical() << error;
            return 1;
        }
        root = QDir(probe.saveRoot()).absolutePath();
        if (probe.hasTestSave() || probe.saveTestColony(&error) ||
            probe.loadTestColony(&error)) {
            qCritical() << "Empty probe accepted a save or load";
            return 2;
        }
        if (qEnvironmentVariableIsEmpty("KNOMIRA_TEST_CONTENT_DIR")) {
            qInfo() << "SKIP: authorized test content is required for a real roundtrip";
            // The probe destructor removes the temporary root on return.
            return 77;
        }
        if (probe.startNewGame(&error, "../invalid", "234567", 1) ||
            probe.startNewGame(&error, "Cedar Hollow", "invalid", 1) ||
            probe.startNewGame(&error, "Cedar Hollow", "234567", 0) ||
            probe.startNewGame(&error, "Cedar Hollow", "234567", 11) || probe.hasGame()) {
            qCritical() << "Invalid colony setup was accepted";
            return 14;
        }
        if (!probe.startNewGame(&error, "Cedar Hollow", "234567") || !probe.setPaused(false) ||
            !Global::newGameSettings || Global::newGameSettings->kingdomName() != "Cedar Hollow" ||
            Global::newGameSettings->seed() != "234567" || Global::newGameSettings->numGnomes() != 10) {
            qCritical() << "Could not start disposable colony:" << error;
            return 3;
        }
        // Exercise the same bridge used by the disposable HUD.
        if (!probe.selectNextSettler() || !probe.addTestSquad() ||
            !probe.moveSelectedSettler(true)) {
            qCritical() << "Could not assign a test settler to a squad";
            return 8;
        }
        const auto firstSquad = probe.selectedSquadId();
        if (!firstSquad || !probe.moveSelectedSettler(true)) {
            qCritical() << "Could not move the settler to the next squad";
            return 9;
        }
        const auto secondSquad = probe.selectedSquadId();
        if (!secondSquad || secondSquad == firstSquad ||
            probe.moveSelectedSettler(true) || !probe.moveSelectedSettler(false) ||
            probe.selectedSquadId() != firstSquad || !probe.unassignSelectedSettler() ||
            probe.selectedSquadId() || !probe.moveSelectedSettler(true)) {
            qCritical() << "Squad movement or boundary validation failed";
            return 10;
        }
        if (probe.selectedSquadId() != firstSquad) {
            qCritical() << "Reassignment changed the wrong squad";
            return 11;
        }
        if (!probe.saveTestColony(&error) || probe.paused() || !probe.hasTestSave()) {
            qCritical() << "Save failed or did not restore running state:" << error;
            return 4;
        }
        const auto tick = GameState::tick;
        const int jobs = probe.jobCount();
        if (jobs < 0 || !probe.loadTestColony(&error) || !probe.paused() ||
            GameState::tick != tick || probe.jobCount() != jobs) {
            qCritical() << "Reload changed tick/job count or failed to pause:" << error;
            return 5;
        }
        if (!probe.selectNextSettler() || probe.selectedSquadId() != firstSquad) {
            qCritical() << "Squad assignment did not survive reload";
            return 12;
        }
        if (!probe.saveTestColony(&error) || !probe.hasTestSave()) {
            qCritical() << "Second disposable save failed:" << error;
            return 6;
        }
        QTemporaryDir archiveFolder;
        const QString archive = probe.exportSession(archiveFolder.path(), &error);
        if (!archiveFolder.isValid() || archive.isEmpty() ||
            !probe.importSession(archive, &error).isEmpty()) {
            qCritical() << "Archive export or active-session guard failed:" << error;
            return 15;
        }
        schedule.enable(archiveFolder.path(), 0);
        schedule.scheduleNext(0);
        if (!schedule.due(AutoSnapshotSchedule::IntervalMs)) return 24;
        const QString nextArchive = probe.exportSession(schedule.folder(), &error);
        if (nextArchive.isEmpty() || nextArchive == archive || !QFileInfo::exists(archive + "/world.dat")) {
            qCritical() << "Repeated snapshot overwrote or failed to create an archive:" << error;
            return 25;
        }
        schedule.disable();
        QProcess freshProcess;
        freshProcess.start(QCoreApplication::applicationFilePath(),
            {"--load-archive", archive, QString::number(tick), QString::number(jobs)});
        if (!freshProcess.waitForFinished(180000) || freshProcess.exitStatus() != QProcess::NormalExit ||
            freshProcess.exitCode() != 0) {
            qCritical() << "Fresh-process archive regression failed:" << freshProcess.exitCode()
                        << freshProcess.readAllStandardError();
            return 20;
        }
        const auto saves = findIngnomiaSavesInRoot(probe.saveRoot());
        if (saves.isEmpty() || !probe.endTestColony(&error) || probe.hasGame() ||
            probe.loadTestColonyFrom(QDir::tempPath(), &error) ||
            !probe.loadTestColonyFrom(saves.first().absolutePath, &error) ||
            !probe.hasGame() || !probe.paused() || GameState::tick != tick) {
            qCritical() << "Return to menu and catalog load failed:" << error;
            return 13;
        }
        if (!probe.endTestColony(&error) || !probe.importSession(archiveFolder.path(), &error).isEmpty()) {
            qCritical() << "Archive import validation failed:" << error;
            return 16;
        }
        const QString imported = probe.importSession(archive, &error);
        if (imported.isEmpty() || !probe.loadTestColonyFrom(imported, &error) || GameState::tick != tick ||
            !probe.paused() || probe.jobCount() != jobs) {
            qCritical() << "Exported archive did not restore the colony:" << error;
            return 17;
        }
        qInfo() << "Disposable probe save/load roundtrip passed";
    }
    if (QFileInfo::exists(root)) {
        qCritical() << "Disposable save directory survived probe cleanup";
        return 7;
    }
    return 0;
}

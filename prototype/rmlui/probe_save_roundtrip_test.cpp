// Test-only roundtrip through the same disposable bridge used by the world HUD.
#include "shell_engine_probe.h"
#include "../../src/base/gamestate.h"

#include <QApplication>
#include <QDir>
#include <QFileInfo>
#include <QDebug>

int main(int argc, char** argv) {
    qputenv("QT_QPA_PLATFORM", "offscreen");
    QApplication app(argc, argv);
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
        if (!probe.startNewGame(&error) || !probe.setPaused(false)) {
            qCritical() << "Could not start disposable colony:" << error;
            return 3;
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
        if (!probe.saveTestColony(&error) || !probe.hasTestSave()) {
            qCritical() << "Second disposable save failed:" << error;
            return 6;
        }
        qInfo() << "Disposable probe save/load roundtrip passed";
    }
    if (QFileInfo::exists(root)) {
        qCritical() << "Disposable save directory survived probe cleanup";
        return 7;
    }
    return 0;
}

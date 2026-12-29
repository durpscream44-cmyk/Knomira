// Copyright (C) 2026 Knomira contributors.
// PLAY-01F: development-only bridge to the *original* game services.
// This is not a shipping save path, a world renderer, or an automated agent.
#pragma once

#include <QString>
#include <memory>

class Config;
class GameManager;
class QTemporaryDir;

class KnomiraShellEngineProbe final {
public:
    static constexpr int DefaultSettlers = 10;
    static constexpr int MaxSettlers = 10;
    KnomiraShellEngineProbe();
    ~KnomiraShellEngineProbe();
    KnomiraShellEngineProbe(const KnomiraShellEngineProbe&) = delete;
    KnomiraShellEngineProbe& operator=(const KnomiraShellEngineProbe&) = delete;

    // Creates a marked disposable root and the original Config/DB/GameManager.
    // No world generation and no reads of production player-save directories.
    bool prepare(QString* error);
    // Requires explicitly supplied, authorized tilesheets; test colony only.
    // Deliberately synchronous while rendering/thread integration is unverified.
    bool startNewGame(QString* error, const QString& colonyName = QStringLiteral("RmlUi Probe Colony"),
                      const QString& seed = QStringLiteral("120531"), int settlers = DefaultSettlers,
                      const class Overworld* world = nullptr);   // settled at the chosen place
    bool hasGame() const;
    // Test-only controls: valid only on the current probe's owning UI thread.
    bool paused() const;
    bool fast() const;
    bool setPaused(bool paused);
    bool setFast(bool fast);
    QString saveRoot() const;
    // UI-thread snapshot of the original job manager, or -1 if unavailable.
    int jobCount() const;
    // Disposable squad controls. IDs are resolved again after every load.
    QString squadStatus() const;
    unsigned int selectedSquadId() const;
    unsigned int selectedSettler() const { return selectedSettler_; }
    bool selectNextSettler();
    bool addTestSquad();
    bool moveSelectedSettler(bool forward);
    bool unassignSelectedSettler();
    // Only slots written by this probe in its marked temporary root may load.
    bool saveTestColony(QString* error);
    bool loadTestColony(QString* error);
    bool loadTestColonyFrom(const QString& slot, QString* error);
    bool endTestColony(QString* error);
    bool hasTestSave() const;
    QString exportSession(const QString& parent, QString* error);
    QString importSession(const QString& archive, QString* error);

private:
    bool prepareContent(QString* error);
    unsigned int selectedSettler_ = 0;
    QString lastTestSave_;
    std::unique_ptr<QTemporaryDir> root_;
    std::unique_ptr<Config> config_;
    std::unique_ptr<GameManager> manager_;
};

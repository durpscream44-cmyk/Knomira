// Copyright (C) 2026 Knomira contributors.
// Qt/OpenGL-hosted RmlUi proof of concept. No game state or Noesis dependency.
// The final game adapter should reuse the existing MainWindow QOpenGLContext.
#ifdef KNOMIRA_SHELL_WORLD_RENDERER
// MSVC/Qt may include system GL/gl.h from QOpenGLContext. Our original
// renderer uses GLAD 4.3, so its API header MUST come first (CI C1189).
// This guard keeps the regular RmlUi-only menus on their existing loader.
#include <glad/gl.h>
#endif
#include <RmlUi/Core.h>
#include <RmlUi/Core/Context.h>
#include <RmlUi/Core/ElementDocument.h>
#include <RmlUi/Core/EventListener.h>
#include <RmlUi/Core/SystemInterface.h>
#include <RmlUi_Renderer_GL3.h>

#include <QClipboard>
#include <QCoreApplication>
#include <QDebug>
#include <QDir>
#include <QElapsedTimer>
#include <QEvent>
#include <QExposeEvent>
#include <QCursor>
#include <QFile>
#include <QGuiApplication>
#include <QHash>
#include <QKeyEvent>
#include <QMouseEvent>
#include <QOpenGLContext>
#include <QRandomGenerator>
#include <QResizeEvent>
#include <QSet>
#include <QSurfaceFormat>
#include <QTimer>
#include <QWheelEvent>
#include <QWindow>
#ifdef KNOMIRA_SHELL_ENGINE_PROBE
#include "shell_engine_probe.h"
#include "chronicle_board.h"
#include <QApplication>
#include <QFileDialog>
#include <QInputDialog>
#include <QLineEdit>
#include <QLockFile>
#include <QMessageBox>
#include <QFileInfo>
#include "session_archive.h"
#endif
#include <QCloseEvent>
#ifdef KNOMIRA_SHELL_WORLD_RENDERER
// This is a separate, opt-in original-engine world-rendering proof target.
// Do not add it to the shipping menu or the existing engine-only probe.
#include "../../src/gui/mainwindowrenderer.h"
#include "../../src/gui/eventconnector.h"
#include "../../src/gui/aggregatorselection.h"
#include "../../src/gui/aggregatortileinfo.h"
#include "../../src/base/config.h"
#include "../../src/base/global.h"
#include "../../src/base/gamestate.h"
#include "../../src/base/io.h"
#include "../../src/base/selection.h"
#include "../../src/game/caravans.h"
#include "../../src/game/legends.h"
#include "../../src/game/game.h"
#include "../../src/game/stockpilemanager.h"
#include "../../src/game/farmingmanager.h"
#include "../../src/game/farm.h"
#include "../../src/game/pasture.h"
#include "pasture_choices.h"
#include "auto_snapshot_schedule.h"
#include "world_probe_actions.h"
#include "colony_work_orders.h"
#include "item_limits.h"
#include "gear.h"
#include "bell_controls.h"
#include "squad_board.h"
#include "squad_grid.h"
#include "build_menu.h"
#include "colony_alerts.h"
#include "colony_shelter.h"
#include "combat_controls.h"
#include "work_priorities.h"
#include "jobs_grid.h"
#include "line_chart.h"
#include "atlas.h"
#include "resource_board.h"
#include "grow_manager.h"
#include "stockpile_defaults.h"
#include "family_board.h"
#include "first_steps.h"
#include "../../src/game/roommanager.h"
#include "../../src/game/workshopmanager.h"
#include "../../src/game/workshop.h"
#include "../../src/game/inventory.h"
#include "../../src/base/db.h"
#include <QImage>
#endif
#ifdef KNOMIRA_GAME_SHELL
#include "save_catalog.h"
#include "input_bindings.h"
#include "controls_hit_test.h"
#include <QSet>
#include <vector>
#include <algorithm>
#endif

#ifdef _WIN32
// Windows SDK XInput.h depends on Windows architecture definitions and must
// be included *after* Windows.h (otherwise winnt.h emits "No Target Architecture").
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <Windows.h>
#include <Xinput.h>
#endif

#include <cmath>
#include <array>
#ifdef KNOMIRA_SHELL_ENGINE_PROBE
#include <QDateTime>
#include <QFile>
#include <QMutex>
#include <QMutexLocker>
#include <QTextStream>
#endif
#include <memory>
#include <string>

namespace {

class QtSystemInterface final : public Rml::SystemInterface {
public:
    QtSystemInterface() { clock_.start(); }
    double GetElapsedTime() override { return clock_.elapsed() / 1000.0; }
    void SetClipboardText(const Rml::String& text) override {
        QGuiApplication::clipboard()->setText(QString::fromUtf8(text.data(), int(text.size())));
    }
    void GetClipboardText(Rml::String& text) override {
        const QByteArray utf8 = QGuiApplication::clipboard()->text().toUtf8();
        text.assign(utf8.constData(), size_t(utf8.size()));
    }
private:
    QElapsedTimer clock_;
};

int Modifiers(Qt::KeyboardModifiers modifiers) {
    int result = 0;
    if (modifiers & Qt::ShiftModifier) result |= Rml::Input::KM_SHIFT;
    if (modifiers & Qt::ControlModifier) result |= Rml::Input::KM_CTRL;
    if (modifiers & Qt::AltModifier) result |= Rml::Input::KM_ALT;
    if (modifiers & Qt::MetaModifier) result |= Rml::Input::KM_META;
    return result;
}

#ifdef KNOMIRA_SHELL_WORLD_RENDERER
std::string EscapeRmlText(const QString& text) {
    std::string escaped = text.toUtf8().toStdString();
    auto replaceAll = [&escaped](const std::string& from, const std::string& to) {
        size_t offset = 0;
        while ((offset = escaped.find(from, offset)) != std::string::npos) {
            escaped.replace(offset, from.size(), to);
            offset += to.size();
        }
    };
    replaceAll("&", "&amp;");
    replaceAll("<", "&lt;");
    replaceAll(">", "&gt;");
    return escaped;
}

std::string FormatTileInfo(const GuiTileInfo& info) {
    QStringList lines;
    for (const QString* detail : {&info.wall, &info.floor, &info.embedded,
                                  &info.plant, &info.water, &info.constructed}) {
        if (!detail->isEmpty()) lines.append(*detail);
    }
    if (!info.designationName.isEmpty()) lines.append("Marked: " + info.designationName);
    if (!info.jobName.isEmpty()) lines.append("Job: " + info.jobName);
    if (info.numGnomes || info.numAnimals || info.numMonsters)
        lines.append(QString("Creatures: %1 (Gnomes %2, animals %3, monsters %4)")
            .arg(info.numGnomes + info.numAnimals + info.numMonsters)
            .arg(info.numGnomes).arg(info.numAnimals).arg(info.numMonsters));
    if (info.numItems) lines.append(QString("Items: %1").arg(info.numItems));
    for (int i = 0; i < qMin(3, info.creatures.size()); ++i)
        lines.append(info.creatures[i].text);
    for (int i = 0; i < qMin(3, info.items.size()); ++i)
        lines.append(info.items[i].text);
    if (lines.isEmpty()) lines.append("Nothing here.");

    std::string result;
    for (const QString& line : lines) {
        if (!result.empty()) result += "<br/>";
        result += EscapeRmlText(line);
    }
    return result;
}
#endif

Rml::Input::KeyIdentifier Key(int qtKey) {
    using namespace Rml::Input;
    if (qtKey >= Qt::Key_A && qtKey <= Qt::Key_Z)
        return static_cast<KeyIdentifier>(KI_A + qtKey - Qt::Key_A);
    if (qtKey >= Qt::Key_0 && qtKey <= Qt::Key_9)
        return static_cast<KeyIdentifier>(KI_0 + qtKey - Qt::Key_0);
    switch (qtKey) {
    case Qt::Key_Escape: return KI_ESCAPE;
    case Qt::Key_Return: return KI_RETURN;
    case Qt::Key_Enter: return KI_NUMPADENTER;
    case Qt::Key_Space: return KI_SPACE;
    case Qt::Key_Tab: return KI_TAB;
    case Qt::Key_Backspace: return KI_BACK;
    case Qt::Key_Delete: return KI_DELETE;
    case Qt::Key_Insert: return KI_INSERT;
    case Qt::Key_Left: return KI_LEFT;
    case Qt::Key_Right: return KI_RIGHT;
    case Qt::Key_Up: return KI_UP;
    case Qt::Key_Down: return KI_DOWN;
    case Qt::Key_Home: return KI_HOME;
    case Qt::Key_End: return KI_END;
    case Qt::Key_PageUp: return KI_PRIOR;
    case Qt::Key_PageDown: return KI_NEXT;
    case Qt::Key_Shift: return KI_LSHIFT;
    case Qt::Key_Control: return KI_LCONTROL;
    case Qt::Key_Alt: return KI_LMENU;
    case Qt::Key_F1: return KI_F1;
    case Qt::Key_F2: return KI_F2;
    case Qt::Key_F3: return KI_F3;
    case Qt::Key_F4: return KI_F4;
    case Qt::Key_F5: return KI_F5;
    case Qt::Key_F6: return KI_F6;
    case Qt::Key_F7: return KI_F7;
    case Qt::Key_F8: return KI_F8;
    case Qt::Key_F9: return KI_F9;
    case Qt::Key_F10: return KI_F10;
    case Qt::Key_F11: return KI_F11;
    case Qt::Key_F12: return KI_F12;
    default: return KI_UNKNOWN;
    }
}

int MouseButton(Qt::MouseButton button) {
    switch (button) {
    case Qt::LeftButton: return 0;
    case Qt::RightButton: return 1;
    case Qt::MiddleButton: return 2;
    default: return -1;
    }
}

bool LoadFont() {
#ifdef _WIN32
    const char* candidates[] = {
        "C:/Windows/Fonts/segoeui.ttf",
        "C:/Windows/Fonts/arial.ttf"
    };
#else
    const char* candidates[] = {
        "/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf",
        "/usr/share/fonts/truetype/liberation2/LiberationSans-Regular.ttf"
    };
#endif
    for (const char* path : candidates) {
        // Under the one name that the screens ask for, whichever font it is.
        if (QFile::exists(QString::fromUtf8(path)) && Rml::LoadFontFace(path, "Segoe UI", Rml::Style::FontStyle::Normal))
            return true;
    }
    return false;
}

constexpr std::array<const char*, 5> MenuButtonIds{"continue_game", "new_game", "load_game", "settings", "quit"};
#ifdef KNOMIRA_SHELL_WORLD_RENDERER
// Lists with one button below the other: the settings of the game and the menu inside a colony.
constexpr std::array<const char*, 7> OptionButtonIds{"opt_volume", "opt_light", "opt_autosave", "opt_fullscreen", "opt_pictures", "opt_controls", "opt_back"};
constexpr std::array<const char*, 6> GameMenuIds{"game_resume", "game_save", "game_reload", "game_export", "game_main", "game_quit"};
#endif
constexpr std::array<const char*, 7> TabNames{"build", "farm", "craft", "stock", "people", "defense", "history"};
#ifdef KNOMIRA_PLAYER
constexpr bool PlayerBuild = true;    // the game: saves stay, sound is on
#else
constexpr bool PlayerBuild = false;   // test builds: everything happens in a temporary folder
#endif
#ifdef KNOMIRA_SHELL_WORLD_RENDERER
// The last ones, from the threat on, are only there while the settings are open.
constexpr std::array<const char*, 45> EmbarkButtonIds{
    "embark_start", "embark_settlers", "embark_name", "embark_back", "embark_seed", "atlas_more", "atlas_copy", "atlas_paste", "atlas_suggest",
    "atlas_place", "atlas_realms", "atlas_legends", "atlas_history", "atlas_options",
    "atlas_threat", "atlas_monsters", "atlas_wildlife", "atlas_size", "atlas_kingdoms", "atlas_people", "atlas_years", "atlas_plain",
    "atlas_race_0", "atlas_race_1", "atlas_race_2", "atlas_race_3", "atlas_race_4", "atlas_race_5", "atlas_race_6", "atlas_race_7", "atlas_race_8", "atlas_race_9", "atlas_race_10", "atlas_race_11", "atlas_race_12", "atlas_race_13", "atlas_race_14", "atlas_race_15", "atlas_race_16", "atlas_race_17", "atlas_race_18", "atlas_race_19", "atlas_race_20", "atlas_race_21", "atlas_race_22"};
constexpr int EmbarkAlways = 14;
constexpr std::array<const char*, 8> AtlasButtonIds{"atlas_place", "atlas_realms", "atlas_legends", "atlas_history", "atlas_home", "atlas_caravan", "atlas_share", "atlas_close"};
constexpr std::array<const char*, 4> EmbarkNames{
    "Knomira Colony", "Cedar Hollow", "Amber Vale", "Stonebrook"};
#endif

// Load the Windows XInput system DLL at runtime instead of requiring an SDK
// import library on CI machines. Windows 10/11 provide xinput1_4.dll; older
// supported builds may provide xinput9_1_0.dll.
#ifdef _WIN32
DWORD ReadControllerState(DWORD controller, XINPUT_STATE* state) {
    using GetState = DWORD (WINAPI*)(DWORD, XINPUT_STATE*);
    static const GetState getState = []() -> GetState {
        HMODULE dll = LoadLibraryW(L"xinput1_4.dll");
        if (!dll)
            dll = LoadLibraryW(L"xinput9_1_0.dll");
        if (!dll)
            return nullptr;
        return reinterpret_cast<GetState>(GetProcAddress(dll, "XInputGetState"));
    }();
    return getState ? getState(controller, state) : ERROR_DEVICE_NOT_CONNECTED;
}
#endif

class QtMenuWindow;

class MenuEvents final : public Rml::EventListener {
public:
    explicit MenuEvents(QtMenuWindow* window) : window_(window) {}
    void ProcessEvent(Rml::Event& event) override;
private:
    QtMenuWindow* window_ = nullptr;
};

// This shape deliberately matches the real game's QWindow + QOpenGLContext host.
// No GLFW window is constructed; RmlUi draws directly to the Qt swap chain.
class QtMenuWindow final : public QWindow {
public:
#ifdef KNOMIRA_SHELL_ENGINE_PROBE
    explicit QtMenuWindow(KnomiraShellEngineProbe* engineProbe)
        : events_(this), engineProbe_(engineProbe) {
#else
    QtMenuWindow() : events_(this) {
#endif
        QSurfaceFormat format;
        format.setRenderableType(QSurfaceFormat::OpenGL);
        format.setProfile(QSurfaceFormat::CoreProfile);
        format.setVersion(4, 3); // Same context profile requested by game MainWindow.
        format.setDepthBufferSize(24);
        format.setStencilBufferSize(8);
        format.setSwapBehavior(QSurfaceFormat::DoubleBuffer);
        format.setSwapInterval(1);
        setSurfaceType(QSurface::OpenGLSurface);
        setFormat(format);
#ifdef KNOMIRA_SHELL_WORLD_RENDERER
        setTitle(PlayerBuild ? QStringLiteral("Knomira") : QStringLiteral("Knomira | Test build, saves are temporary"));
#elif defined(KNOMIRA_GAME_SHELL)
        setTitle(QStringLiteral("Knomira | Noesis-Free Shell"));
#else
        setTitle(QStringLiteral("Knomira | Qt + RmlUi Host"));
#endif
        setMinimumSize(QSize(1024, 680));
        resize(1280, 800);

#ifdef KNOMIRA_GAME_SHELL
        QString bindingsError;
        if (!controls_.load(&bindingsError))
            qWarning() << "Controls profile invalid; safe defaults used:" << bindingsError;
#endif
#ifdef KNOMIRA_SHELL_WORLD_RENDERER
        // The test probe owns the original engine on this UI thread and
        // outlives the window. A queued delivery to the window acknowledges
        // progress only when the GUI event loop is processing events.
        if (auto* connector = Global::eventConnector) {
            QObject::connect(connector, &EventConnector::signalHeartbeat, this,
                             [this, connector](int value) {
                if (failed_ || !engineProbe_ || !engineProbe_->hasGame()) return;
                connector->onHeartbeatResponse(value);
                if (worldViewActive_) RefreshSimulationStatus();
            }, Qt::QueuedConnection);
        }
#endif
        pollClock_.start();
        QObject::connect(&timer_, &QTimer::timeout, this, [this] {
            PollGamepad();
#ifdef KNOMIRA_SHELL_WORLD_RENDERER
            PanWithHeldKeys();
            MaybeAutoSnapshot();
#endif
            if (isExposed()) requestUpdate();
        });
        timer_.setInterval(16); // UI demonstration only; NOT simulation ticks.
        timer_.start();
    }

#ifdef KNOMIRA_SHELL_WORLD_RENDERER
    void ReleaseWorldRenderer() {
        orders_ = {};
        limits_ = {};
        gather_ = {};
        gear_ = {};
        build_ = {};
        coverage_ = {};
        coverageCheck_ = 0;
        shelter_ = {};
        if (document_)
            if (auto* alert = document_->GetElementById("raid_alert")) alert->SetProperty("display", "none");
        work_ = {};
        planGame_ = nullptr;
        CloseJobs();
        CloseSquads();
        CloseAtlas();
        CloseGameMenu(false);
        questions_.clear();
        fallen_ = false;
        AskNext();
        heldKeys_.clear();
        board_ = {};
        historyPage_ = 0;
        historyMode_ = 0;
        historyRefresh_ = 0;
        autoSnapshots_.disable();
        designationActive_ = false;
        selectedFarmTile_ = 0;
        recipeShop_ = 0;
        frameChecked_ = false;
        frameCountdown_ = 30;
        if (!worldRenderer_) return;
        worldViewActive_ = false;
        // Qt's native surface may already be gone in the destructor.
        // The closeEvent path calls this while the window is still valid.
        if (glContext_ && glContext_->makeCurrent(this)) {
            worldRenderer_->cleanupWorld(); // releases current context
            if (glContext_->makeCurrent(this)) {
                worldRenderer_->cleanup(); // releases current context again
            } else {
                qWarning() << "Could not restore GL context for renderer cleanup";
            }
        } else {
            qWarning() << "No GL context available for world renderer teardown";
        }
        // QObject disconnects from the original EventConnector before the
        // marked QTemporaryDir / GameManager is destroyed.
        worldRenderer_.reset();
    }
#endif

    void ReleaseRml() {
        // closeEvent already released these resources while the native surface
        // was valid. Do not retry makeCurrent() from the later destructor.
        if (!rmlInitialised_ && !renderer_ && !glLoaderInitialised_) return;
        if (!glContext_ || !glContext_->makeCurrent(this)) {
            qWarning() << "No GL context available for RmlUi teardown";
            return;
        }
        // Shutdown while the QWindow surface still exists. Once closeEvent
        // reaches QWindow::closeEvent, Qt may retire that surface before the
        // destructor can make the context current again.
        if (rmlInitialised_) {
            // Queued engine notifications may still be delivered between
            // closeEvent() and QObject destruction. Make their UI callbacks
            // harmless before RmlUi invalidates the document and context.
            document_ = nullptr;
            context_ = nullptr;
            Rml::Shutdown();
            rmlInitialised_ = false;
        }
        renderer_.reset();
        if (glLoaderInitialised_) {
            RmlGL3::Shutdown();
            glLoaderInitialised_ = false;
        }
        glContext_->doneCurrent();
    }

    ~QtMenuWindow() override {
        timer_.stop();
#ifdef KNOMIRA_SHELL_WORLD_RENDERER
        ReleaseWorldRenderer(); // fallback if closeEvent was not delivered
#endif
        ReleaseRml();
    }

    void SetStatus(const char* message) {
        if (document_) {
            if (Rml::Element* status = document_->GetElementById("status"))
                status->SetInnerRML(message);
        }
        requestUpdate();
    }

#ifdef KNOMIRA_SHELL_WORLD_RENDERER
    void SetSimulationPaused(bool paused) {
        if (failed_ || !worldViewActive_ || !engineProbe_) return;
        if (!engineProbe_->setPaused(paused))
            qWarning() << "Isolated simulation pause command refused";
        RefreshSimulationStatus();
        requestUpdate();
    }

    void SetSimulationFast(bool fast) {
        if (failed_ || !worldViewActive_ || !engineProbe_) return;
        if (!engineProbe_->setFast(fast))
            qWarning() << "Isolated simulation speed command refused";
        RefreshSimulationStatus();
        requestUpdate();
    }

    // Targets and gates belong to a colony and are stored with its save.
    void RestorePlans(Game* game) {
        if (!game || planGame_ == game) return;
        planGame_ = game;
        ShowTab("build");
        orders_.restore();
        // A new colony cooks and brews by itself. One from an older save keeps what the player had.
        if (GameState::tick < 600 && !GameState::colonyPlan.contains("Needs")) { orders_.enabled = true; orders_.save(); }
        limits_.restore();
        gather_.restore();
        mines_.restore();
        gather_.mines = &mines_;
        build_.restore();
        RefreshBuildMenu();
        shelter_.restore();
        work_.restore();
        fields_.restore();
        alerts_.restore();
        stores_.orders = &orders_;
        stores_.restore();
        grow_.restore();
    }

    void OpenJobs() {
        auto* game = Global::eventConnector ? Global::eventConnector->game() : nullptr;
        if (!worldViewActive_ || !document_ || worldIoPending_ || !game || game->gm()->gnomes().isEmpty()) return;
        RestorePlans(game);
        jobsOpen_ = true;
        jobsHover_ = {};
        jobsMessage_.clear();
        jobsCell_ = 0; // Rebuild for the current window size.
        jobs_.row = jobs_.col = 0;
        worldHudIndex_ = -1;
        worldPointerPressed_ = false;
        if (auto* screen = document_->GetElementById("jobs_screen")) screen->SetProperty("display","block");
        RefreshJobs();
        requestUpdate();
    }

    void CloseJobs() {
        jobsOpen_ = false;
        if (document_)
            if (auto* screen = document_->GetElementById("jobs_screen")) screen->SetProperty("display","none");
        requestUpdate();
    }

    Gnome* JobsGnome(Game* game, int row) const {
        if (!game || row < 0 || row >= int(jobs_.rows.size())) return nullptr;
        for (auto* gnome : game->gm()->gnomes()) if (gnome->id() == jobs_.rows[size_t(row)].id) return gnome;
        return nullptr;
    }

    void RefreshJobs() {
        auto* game = Global::eventConnector ? Global::eventConnector->game() : nullptr;
        if (!jobsOpen_ || !document_ || !context_) return;
        if (!game || game->gm()->gnomes().isEmpty()) { CloseJobs(); return; }
        std::vector<JobsGrid::Row> rows;
        for (auto* gnome : game->gm()->gnomes()) {
            const auto plan = work_.planFor(gnome);
            JobsGrid::Row row{gnome->id(),EscapeRmlText(gnome->name()),EscapeRmlText(plan.job),{},{}};
            for (const auto& skill : WorkPriorities::skills()) {
                row.levels.push_back(plan.levels.value(skill));
                row.skills.push_back(gnome->getSkillLevel(skill));
            }
            rows.push_back(std::move(row));
        }
        const int cell = JobsGrid::CellSize(context_->GetDimensions().x,int(WorkPriorities::skills().size()));
        // Rebuild when settlers arrive, leave or the window changes. Otherwise repaint.
        if (auto* body = document_->GetElementById("jobs_body"))
            body->SetProperty("max-height",std::to_string(JobsGrid::BodyHeight(context_->GetDimensions().y)) + "px");
        const bool rebuild = cell != jobsCell_ || !(rows == jobs_.rows);
        jobs_.rows = std::move(rows);
        if (rebuild) {
            jobsCell_ = cell;
            jobs_.columns.clear();
            for (const auto& skill : WorkPriorities::skills()) jobs_.columns.push_back(EscapeRmlText(RecipeLabel(skill)));
            jobs_.Move(0,0); // Keep the cursor on a settler who still exists.
            jobsHover_ = {};
            if (auto* header = document_->GetElementById("jobs_header")) header->SetInnerRML(jobs_.Header(cell));
            if (auto* body = document_->GetElementById("jobs_body")) body->SetInnerRML(jobs_.Body(cell));
        }
        jobs_.Paint(document_);
        if (auto* detail = document_->GetElementById("jobs_detail")) {
            const auto text = jobsMessage_.empty() ? JobsDetail(game) : jobsMessage_;
            if (detail->GetInnerRML() != text) detail->SetInnerRML(text);
        }
    }

    std::string JobsDetail(Game* game) const {
        const auto at = jobsHover_.kind == JobsGrid::Target::None ? jobs_.Cursor() : jobsHover_;
        if (at.kind == JobsGrid::Target::Head && at.col < int(jobs_.columns.size()))
            return jobs_.columns[size_t(at.col)] + " for everyone";
        auto* gnome = JobsGnome(game,at.row);
        if (!gnome) return {};
        const auto plan = work_.planFor(gnome);
        if (at.kind == JobsGrid::Target::Job) return EscapeRmlText(gnome->name() + ": " + plan.job + ". Click for the next job, right-click for the previous one.");
        if (at.kind != JobsGrid::Target::Cell || at.col >= int(jobs_.columns.size())) return {};
        const auto& skill = WorkPriorities::skills().at(at.col);
        return EscapeRmlText(QString("%1, %2: %3. Skill %4.").arg(gnome->name(),RecipeLabel(skill),
            WorkPriorities::meaning(plan.levels.value(skill))).arg(gnome->getSkillLevel(skill)));
    }

    // step raises or lowers. level, when not negative, sets the number directly.
    void ApplyJobs(const JobsGrid::Target& at, int step, int level = -1) {
        auto* game = Global::eventConnector ? Global::eventConnector->game() : nullptr;
        if (!jobsOpen_ || worldIoPending_ || !game) return;
        jobsMessage_.clear();
        const auto set = [&](Gnome* gnome, const QString& skill) {
            work_.setLevel(game,gnome,skill,level >= 0 ? level : work_.planFor(gnome).levels.value(skill) + step);
        };
        switch (at.kind) {
        case JobsGrid::Target::Close: CloseJobs(); return;
        case JobsGrid::Target::Head:
            if (at.col < WorkPriorities::skills().size())
                for (auto* gnome : game->gm()->gnomes()) set(gnome,WorkPriorities::skills().at(at.col));
            break;
        case JobsGrid::Target::Cell:
            if (auto* gnome = JobsGnome(game,at.row); gnome && at.col < WorkPriorities::skills().size())
                set(gnome,WorkPriorities::skills().at(at.col));
            break;
        case JobsGrid::Target::Job:
            if (auto* gnome = JobsGnome(game,at.row); gnome && level < 0) work_.changeJob(game,gnome,step);
            break;
        case JobsGrid::Target::Save:
        case JobsGrid::Target::Forget:
            if (auto* gnome = JobsGnome(game,jobs_.row))
                jobsMessage_ = EscapeRmlText(at.kind == JobsGrid::Target::Save ? work_.saveJob(game,gnome) : work_.forgetJob(game,gnome));
            else jobsMessage_ = "Select a settler first.";
            break;
        case JobsGrid::Target::None: return;
        }
        RefreshJobs();
        requestUpdate();
    }

    void MoveJobs(int down, int right) {
        jobs_.Move(down,right);
        jobsHover_ = {};
        jobsMessage_.clear();
        pendingJobsScroll_ = true;
        RefreshJobs();
        requestUpdate();
    }

    // The open screen owns the keyboard, so map and exit keys cannot fire behind it.
    void JobsKey(QKeyEvent* event) {
        const int key = event->key();
        if (key == Qt::Key_Up) MoveJobs(-1,0);
        else if (key == Qt::Key_Down) MoveJobs(1,0);
        else if (key == Qt::Key_Left) MoveJobs(0,-1);
        else if (key == Qt::Key_Right) MoveJobs(0,1);
        else if (event->isAutoRepeat()) return;
        else if (key == Qt::Key_Escape || key == Qt::Key_J) CloseJobs();
        else if (key >= Qt::Key_0 && key <= Qt::Key_9) {
            jobsHover_ = {};
            ApplyJobs(jobs_.Cursor(),0,jobs_.Digit(key - Qt::Key_0,QDateTime::currentMSecsSinceEpoch()));
        } else if (key == Qt::Key_Return || key == Qt::Key_Enter || key == Qt::Key_Space || key == Qt::Key_Plus || key == Qt::Key_Equal) {
            jobsHover_ = {};
            ApplyJobs(jobs_.Cursor(),1);
        } else if (key == Qt::Key_Backspace || key == Qt::Key_Minus) {
            jobsHover_ = {};
            ApplyJobs(jobs_.Cursor(),-1);
        } else if (key == Qt::Key_S) ApplyJobs({JobsGrid::Target::Save},0);
        else if (key == Qt::Key_Delete) ApplyJobs({JobsGrid::Target::Forget},0);
    }

    // D-pad or left stick moves, A raises, X lowers, Y saves the job, B closes.
    void JobsPad(const QSet<QString>& held, const QSet<QString>& pressed, qint64 now) {
        const auto on = [&](const char* a, const char* b) { return held.contains(a) || held.contains(b); };
        const int direction = on("DPadUp","LSUp") ? 1 : on("DPadDown","LSDown") ? 2 : on("DPadLeft","LSLeft") ? 3 : on("DPadRight","LSRight") ? 4 : 0;
        if (direction && (direction != jobsPadHeld_ || now >= jobsPadRepeatMs_)) {
            jobsPadRepeatMs_ = now + (direction == jobsPadHeld_ ? 90 : 300);
            MoveJobs(direction == 1 ? -1 : direction == 2 ? 1 : 0,direction == 3 ? -1 : direction == 4 ? 1 : 0);
        }
        jobsPadHeld_ = direction;
        if (pressed.contains("A")) ApplyJobs(jobs_.Cursor(),1);
        else if (pressed.contains("X")) ApplyJobs(jobs_.Cursor(),-1);
        else if (pressed.contains("Y")) ApplyJobs({JobsGrid::Target::Save},0);
        else if (pressed.contains("B")) CloseJobs();
    }

    void ColonyHistory(const std::string& action = {}) {
        if (!worldViewActive_ || !document_ || worldIoPending_) return;
        auto* game = Global::eventConnector ? Global::eventConnector->game() : nullptr;
        RestorePlans(game);
        if (action == "auto_orders") orders_.toggle();
        if (action == "shelter_gate") shelter_.toggleGate(game, selectedFarmTile_ ? Position(selectedFarmTile_) : Position());
        if (action == "shelter_toggle") shelter_.toggle(game);
        if (action == "shelter_auto") shelter_.toggleAutomatic();
        if (game && action.rfind("bell_",0) == 0)
            bellNote_ = BellControls::act(game,QString::fromStdString(action),engineProbe_ ? engineProbe_->selectedSettler() : 0,selectedFarmTile_ ? Position(selectedFarmTile_) : Position());
        if (action == "work_open") OpenJobs();
        if (game && action == "work_keep") workNote_ = work_.keepAll(game);
        if (game && action == "work_back") workNote_ = work_.bringBack(game);
        if (action.rfind("need_",0) == 0)
            orders_.adjust(game,action.rfind("need_food",0) == 0,
                           action.find("_more") != std::string::npos ? 1 : -1);
        if (action == "limit_prev" || action == "limit_next") limits_.browse(game,action == "limit_next" ? 1 : -1);
        if (action == "limit_less" || action == "limit_more") limits_.adjust(action == "limit_more" ? 1 : -1,game);
        if (action == "limit_stop_less" || action == "limit_stop_more") limits_.adjustStop(action == "limit_stop_more" ? 1 : -1);
        if (action == "limit_gather") gather_.toggle();
        if (game && action == "haul_beasts") game->packs()->automatic = !game->packs()->automatic;
        if (action == "history_colony" || action == "history_battle" || action == "history_chronicle") {
            const int mode = action == "history_colony" ? 1 : action == "history_battle" ? 2 : 3;
            historyMode_ = historyMode_ == mode ? 0 : mode;
            historyPage_ = 0;
        }
        if (action == "history_newer") --historyPage_;
        if (action == "history_older") ++historyPage_;
        // A loaded colony can be at an earlier tick than the last one shown.
        if (action.empty() && GameState::tick < historyRefresh_ && historyRefresh_ <= GameState::tick + 60) return;
        historyRefresh_ = GameState::tick + 60;
        const auto label = [&](const char* id, const std::string& value) {
            if (auto* e = document_->GetElementById(id))
                if (e->GetInnerRML() != value) e->SetInnerRML(value);
        };
        label("auto_orders", orders_.enabled ? "Auto food and drink ON" : "Auto food and drink OFF");
        if (game) {
            const int settlers = int(game->gm()->gnomes().size());
            const auto have = ColonyWorkOrders::stock(game->inv(),ColonyShelter::base(game));
            const auto need = [&](const std::string& id, const std::string& name, int stock, int minimum) {
                const int percent = ColonyNeeds::percent(stock,minimum);
                label((id+"_label").c_str(), name+": "+std::to_string(stock)+
                      (minimum ? " / keep at least "+std::to_string(minimum) : " / no minimum"));
                if (auto* fill = document_->GetElementById(id+"_fill")) {
                    fill->SetProperty("width",std::to_string(percent)+"%");
                    fill->SetClass("need_low",percent < 100 && percent >= 35);
                    fill->SetClass("need_critical",percent < 35);
                }
            };
            RefreshSteps(game);
            WatchFallen(game);
            label("top_food","Food " + std::to_string(have.food));
            label("top_drink","Drink " + std::to_string(have.drink));
            label("top_settlers","Settlers " + std::to_string(settlers));
            const auto shade = [&](const char* id, int stock, int minimum) {
                const int percent = ColonyNeeds::percent(stock,minimum);
                if (auto* e = document_->GetElementById(id)) { e->SetClass("short",percent < 100 && percent >= 35); e->SetClass("empty",percent < 35); }
            };
            shade("top_food",have.food,orders_.needs.foodMinimum(settlers));
            shade("top_drink",have.drink,orders_.needs.drinkMinimum(settlers));
            if (tab_ == "craft") RefreshShops();
            if (tab_ == "people") RefreshFamilies();
            need("need_food","Food",have.food,orders_.needs.foodMinimum(settlers));
            need("need_drink","Drink",have.drink,orders_.needs.drinkMinimum(settlers));
            if (limits_.selected.isEmpty()) limits_.browse(game,0);
            if (limits_.selected.isEmpty()) {
                label("need_limit_label","Build a workshop to set item limits.");
                label("limit_status","");
            } else {
                const int minimum = limits_.minimums.value(limits_.selected);
                need("need_limit",EscapeRmlText(RecipeLabel(limits_.selected)),
                     int(game->inv()->reachableCount(limits_.selected,ColonyShelter::base(game))),minimum);
                const auto note = limits_.notes.value(limits_.selected);
                label("limit_status",EscapeRmlText(QString("%1%2 limits set. %3")
                    .arg(minimum ? (limits_.days.contains(limits_.selected) ? QString("Enough for %1 days. ").arg(limits_.days.value(limits_.selected)) : QString()) + QString("Stops at %1. ").arg(limits_.stopLevel(limits_.selected)) : QString()).arg(limits_.minimums.size()).arg(note)));
            }
        }
        if (game) {
            const auto coverage = coverage_.text();
            label("work_status",EscapeRmlText(!workNote_.isEmpty() ? workNote_ : !coverage.isEmpty() ? coverage : QString("Choose who does what, and what comes first.")));
            if (action.empty()) workNote_.clear();   // shown until the next refresh
        }
        label("limit_gather",gather_.enabled ? "Gather near home ON" : "Gather near home OFF");
        if (game) label("haul_beasts",game->packs()->automatic ? "Animals pull carts ON" : "Animals pull carts OFF");
        if (jobsOpen_) RefreshJobs();
        if (squadsOpen_) RefreshSquads();
        if (atlasOpen_ && atlasEvents_ != AtlasWorld().events().size()) RefreshAtlas();
        label("fields_swap",fields_.swap ? "Swap spare fields for a farmstead ON" : "Swap spare fields for a farmstead OFF");
        label("fields_extra",fields_.surplus ? "Fields grow " + std::to_string(fields_.surplus) + " percent more than needed." : std::string("Fields grow what the colony needs."));
        label("grow_surplus",grow_.enabled ? "Large workshops use leftovers ON" : "Large workshops use leftovers OFF");
        label("grow_status",EscapeRmlText(grow_.status));
        label("fields_status",EscapeRmlText(fields_.status + (fields_.zone.isEmpty() ? QString() : QString(" Zone: %1 tiles.").arg(fields_.zone.size()))));
        if (worldRenderer_) {
            QMap<unsigned int,int> zones;
            if (showZones_) for (auto id : fields_.zone) zones.insert(id,MainWindowRenderer::FARM_ZONE);
            if (showZones_ && game) for (auto id : mines_.zone) zones.insert(id,game->w()->getTile(Position(id)).wallType ? MainWindowRenderer::MINE_ZONE : MainWindowRenderer::MINED_ZONE);
            if (showZones_ && game) for (const auto& place : game->mil()->places())
                for (const auto& tile : place.tiles) zones.insert(tile.toInt(),place.patrol ? MainWindowRenderer::PATROL_ZONE : MainWindowRenderer::DEFEND_ZONE);
            if (showZones_) for (const auto& tile : game->bell()->ground()) zones.insert(tile.toInt(),MainWindowRenderer::GATHER_ZONE);
            worldRenderer_->setZones(zones);
        }
        label("zones_show",showZones_ ? "Show zones ON" : "Show zones OFF");
        label("mines_status",EscapeRmlText(mines_.status + (mines_.zone.isEmpty() ? QString() : QString(" Reserve: %1 tiles.").arg(mines_.zone.size()))));
        label("mines_zone",drawingMine_ ? "Stop drawing" : "Draw reserve");
        if (game) {
            const auto quarries = MineManager::quarries(game);
            label("mines_keep",quarries.isEmpty() ? "No quarry yet." : EscapeRmlText(QString("The quarry keeps %1 %2 in stock.").arg(quarries.first()->keep()).arg(S::s("$MaterialName_" + quarries.first()->bed()).toLower())));
        }
        label("fields_auto",fields_.enabled ? "Self-running ON" : "Self-running OFF");
        label("fields_home",fields_.useHome ? "Near home ON" : "Near home OFF");
        label("fields_zone",drawingZone_ ? "Stop drawing" : "Draw farm zone");
        auto* chosen = game && selectedFarmTile_ ? game->fm()->getFarmAtPos(Position(selectedFarmTile_)) : nullptr;
        label("fields_lock",chosen && fields_.locked.contains(chosen->id()) ? "Unlock selected farm" : "Lock selected farm");
        label("alert_status",alerts_.list.isEmpty() ? std::string() : EscapeRmlText(alerts_.list.first().text));
        if (auto* alert = document_->GetElementById("top_alert")) alert->SetProperty("visibility",alerts_.list.isEmpty() ? "hidden" : "visible");
        label("alert_pause",alerts_.pause ? "Alert pause ON" : "Alert pause OFF");
        label("shelter_status",EscapeRmlText(shelter_.status));
        label("shelter_toggle",shelter_.active() ? "Open gates" : "Call home and close gates");
        label("shelter_auto",shelter_.automatic ? "Close for raids ON" : "Close for raids OFF");
        if (game) {
            const auto* bell = game->bell();
            label("bell_status",EscapeRmlText(!bellNote_.isEmpty() ? bellNote_ : bell->status()));
            label("bell_ring",bell->state() == TownBell::QUIET ? "Ring the bell" : bell->state() == TownBell::ORDERED ? "Do not ring" : "All clear");
            label("bell_home",bell->hasPlace() ? "Gather at bell" : "Gathers at bell");
            if (action.empty()) bellNote_.clear();
        }
        label("raid_alert",EscapeRmlText(shelter_.warning));
        if (auto* alert = document_->GetElementById("raid_alert"))
            alert->SetProperty("display", shelter_.warning.isEmpty() ? "none" : "block");
        label("history_colony", historyMode_ == 1 ? "Close events" : "Events");
        label("history_chronicle", historyMode_ == 3 ? "Close chronicle" : "Chronicle of the colony");
        if (game) {
            std::string foes;
            for (const auto& line : ChronicleBoard::enemies(game)) foes += (foes.empty() ? "" : "<br/>") + EscapeRmlText(line);
            label("sworn_enemies",foes);
        }
        label("history_battle", historyMode_ == 2 ? "Close battles" : "Battles");
        if (auto* panel = document_->GetElementById("history_panel"))
            panel->SetProperty("display", historyMode_ ? "block" : "none");
        if (!historyMode_) return;
        if (historyMode_ == 3) {
            if (!game) return;
            historyPage_ = std::clamp(historyPage_,0,ChronicleBoard::pages(game)-1);
            std::string told;
            for (const auto& line : ChronicleBoard::page(game,historyPage_)) told += (told.empty() ? "" : "<br/>") + EscapeRmlText(line);
            label("history_entries",told);
            return;
        }
        const auto entries = Global::logger().history(historyMode_ == 2);
        const int pages = std::max(1,(int(entries.size())+11)/12);
        historyPage_ = std::clamp(historyPage_,0,pages-1);
        std::string text = entries.empty() ? "Nothing has happened yet." :
            "Page " + std::to_string(historyPage_+1) + "/" + std::to_string(pages);
        for (int i=12*historyPage_; i<std::min(int(entries.size()),12*historyPage_+12); ++i) {
            const auto& entry = entries[i];
            text += "<br/>" + EscapeRmlText(entry.dateTime + "  " + entry.message);
        }
        label("history_entries",text);
    }

    void GoTo(const Position& at) {
        if (!worldViewActive_ || !worldRenderer_ || at.isZero()) return;
        worldRenderer_->onCenterCameraPosition(at);
        GameState::viewLevel = ViewLevelFor(at);
        worldRenderer_->onRenderParamsChanged();
        UpdateProbeRenderParams();
        RefreshWorldCameraStatus();
        requestUpdate();
    }

    void ColonyFields(const std::string& action) {
        auto* game = Global::eventConnector ? Global::eventConnector->game() : nullptr;
        if (!worldViewActive_ || !document_ || !game) return;
        RestorePlans(game);
        if (action == "alert_goto") { if (!alerts_.list.isEmpty()) GoTo(alerts_.list.first().at); }
        else if (action == "alert_pause") alerts_.togglePause();
        else if (action == "fields_auto") fields_.toggle();
        else if (action == "grow_surplus") grow_.toggle();
        else if (action == "fields_swap") fields_.toggleSwap();
        else if (action == "fields_extra_less" || action == "fields_extra_more") fields_.adjustSurplus(action == "fields_extra_more" ? 1 : -1);
        else if (action == "fields_home") fields_.toggleHome();
        else if (action == "fields_clear") fields_.clearZone();
        else if (action == "zones_show") showZones_ = !showZones_;
        else if (action == "mines_clear") mines_.clearZone();
        else if (action == "mines_less" || action == "mines_more") MineManager::adjustKeep(game,action == "mines_more" ? 1 : -1);
        else if (action == "mines_zone" && Global::sel) {
            const bool stop = drawingMine_;
            Global::sel->clear();
            designationActive_ = drawingMine_ = !stop;
            if (!stop) Global::sel->setAction("Mine");
            RefreshDesignationMode();
        }
        else if (action == "fields_lock") {
            if (auto* farm = selectedFarmTile_ ? game->fm()->getFarmAtPos(Position(selectedFarmTile_)) : nullptr) fields_.toggleLock(farm->id());
            else fields_.status = "Select a farm tile first.";
        } else if (action == "fields_zone" && Global::sel) {
            const bool stop = drawingZone_;
            if (Global::sel->action() == "CreateFarm") Global::sel->clear();
            designationActive_ = false;
            if (!stop) ToggleFarmDesignation();
            drawingZone_ = !stop && designationActive_;
            RefreshDesignationMode();
        }
        historyRefresh_ = 0;   // show it even while paused
        ColonyHistory();
    }

    void RefreshSimulationStatus() {
        if (!document_ || !engineProbe_ || !engineProbe_->hasGame()) return;
        if (worldViewActive_ && !worldIoPending_ && !engineProbe_->paused() && Global::eventConnector)
        {
            auto* game = Global::eventConnector->game();
            RestorePlans(game);
            orders_.update(game,limits_.minimums);
            gather_.danger = mines_.danger = shelter_.danger();
            if (GameState::tick >= minesLook_ || GameState::tick + 1200 < minesLook_) {
                minesLook_ = GameState::tick + 600;
                mines_.home = mines_.zone.isEmpty() ? QSet<unsigned int>() : shelter_.homeGround(game);
                mines_.gates = shelter_.gates;
            }
            // Asked for only when a limit is due, because it counts the whole stock.
            if (!limits_.minimums.isEmpty() && GameState::tick >= limits_.nextCheck)
                limits_.update(game,gather_,GatherManager::shortOfFood(game,orders_));
            if (!build_.wanted.isEmpty() && GameState::tick >= build_.nextCheck) {
                build_.update(game,gather_,GatherManager::shortOfFood(game,orders_));
                RefreshBuildMenu();
            }
            if (Gear::makes() && GameState::tick >= gear_.nextCheck)
                gear_.update(game,gather_,GatherManager::shortOfFood(game,orders_));
            gather_.feed(game,orders_);
            shelter_.watch(game);
            BellControls::follow(game,shelter_);
            fields_.update(game, orders_.enabled, orders_.needs, shelter_);
            grow_.update(game, limits_, GatherManager::shortOfFood(game,orders_), gather_.danger);
            if (GameState::tick >= coverageCheck_ || GameState::tick + 1200 < coverageCheck_) {
                coverageCheck_ = GameState::tick + 600;
                coverage_ = WorkerCoverage::check(game, work_);
            }
            stores_.adviser.update(game, limits_, coverage_);
            if (const auto sold = stores_.trade.update(game,limits_,gather_,game->tactics()->raidAlert()); !sold.isEmpty()) Global::logger().log(LogType::COLONY,sold,0);
            if (const auto alert = alerts_.update(game, fields_, coverage_); alert && alerts_.pause) {
                SetSimulationPaused(true);
                GoTo(alert->at);
                historyRefresh_ = 0;       // paused time does not refresh the panel
            }
            // The shelter borrows the selection tool. Wait while the player is using it.
            if (Global::sel && Global::sel->action().isEmpty()) shelter_.update(game);
        }
        ColonyHistory();
        RefreshSquadStatus();
        if (selectedFarmTile_ || recipeShop_) WorkshopMenu();
        if (auto* status = document_->GetElementById("simulation_status")) {
            const bool paused = engineProbe_->paused(), fast = engineProbe_->fast();
            for (const auto& [id, on] : {std::pair{"world_pause", paused}, std::pair{"world_normal", !paused && !fast}, std::pair{"world_fast", !paused && fast}})
                if (auto* button = document_->GetElementById(id)) button->SetClass("chosen", on);
            const std::string text = EscapeRmlText(QString("%1 %2, year %3   %4:%5").arg(GameState::seasonString).arg(GameState::day).arg(GameState::year)
                .arg(GameState::hour,2,10,QChar('0')).arg(GameState::minute,2,10,QChar('0')));
            if (text == simulationStatus_) return;
            status->SetInnerRML(text);
            simulationStatus_ = text;
        }
    }

    void RefreshSquadStatus() {
        auto* game = worldViewActive_ && Global::eventConnector ? Global::eventConnector->game() : nullptr;
        if (!document_ || !game) return;
        const auto status = EscapeRmlText(SquadBoard::summary(game));
        if (auto* element = document_->GetElementById("squad_status"))
            if (element->GetInnerRML() != status) element->SetInnerRML(status);
        const auto advice = EscapeRmlText(stores_.summary());
        if (auto* element = document_->GetElementById("resource_status"))
            if (element->GetInnerRML() != advice) element->SetInnerRML(advice);
    }

    // ---- the world: chosen before there is a colony, looked at afterwards

    const Overworld& AtlasWorld() const {
        auto* game = Global::eventConnector ? Global::eventConnector->game() : nullptr;
        return atlasOpen_ && game ? *game->overworld() : atlas_.draft;
    }

    void OpenAtlas() {
        auto* game = Global::eventConnector ? Global::eventConnector->game() : nullptr;
        if (!worldViewActive_ || !document_ || worldIoPending_ || !game || game->overworld()->isEmpty()) return;
        if (jobsOpen_) CloseJobs();
        if (squadsOpen_) CloseSquads();
        atlasOpen_ = true;
        atlasButton_ = 0;
        atlas_.note.clear();
        atlas_.x = game->overworld()->homeX(); atlas_.y = game->overworld()->homeY();
        atlas_.tab = Atlas::Place;
        heldKeys_.clear();
        worldHudIndex_ = -1;
        worldPointerPressed_ = false;
        if (auto* screen = document_->GetElementById("atlas_screen")) screen->SetProperty("display","block");
        RefreshAtlas();
        FocusAtlas();
    }

    void CloseAtlas() {
        if (!atlasOpen_) return;
        atlasOpen_ = false;
        if (document_)
            if (auto* screen = document_->GetElementById("atlas_screen")) screen->SetProperty("display","none");
        requestUpdate();
    }

    void FocusAtlas() {
        if (auto* button = document_ ? document_->GetElementById(AtlasButtonIds[size_t(atlasButton_)]) : nullptr) button->Focus(true);
        requestUpdate();
    }

    void RefreshAtlas(bool map = true) {
        if (!document_ || !context_ || (!atlasOpen_ && !showingEmbark_)) return;
        const auto& world = AtlasWorld();
        if (world.isEmpty()) return;
        const auto put = [&](const char* id, const std::string& text) { if (auto* e = document_->GetElementById(id)) if (e->GetInnerRML() != text) e->SetInnerRML(text); };
        const auto show = [&](const char* id, const char* how) { if (auto* e = document_->GetElementById(id)) e->SetProperty("display",how); };
        show("atlas_setup",atlasOpen_ ? "none" : "block");
        show("atlas_view",atlasOpen_ ? "flex" : "none");
        put("atlas_title",atlasOpen_ ? "The world, year " + std::to_string(world.year()) : "Choose a place in the world");
        const auto window = context_->GetDimensions();
        const float room = float(window.y) - 56.f - (atlasOpen_ ? 60.f : 102.f);
        const float high = std::min(room,float(window.x) * .64f * float(world.height()) / float(world.width())), wide = high * float(world.width()) / float(world.height());
        const auto size = [&](const char* id, float w, float h) { if (auto* e = document_->GetElementById(id)) { e->SetProperty("width",std::to_string(int(w)) + "px"); e->SetProperty("height",std::to_string(int(h)) + "px"); } };
        size("atlas_box",wide,high);
        size("atlas_side",float(window.x) - wide - 42.f,room);
        if (auto* foot = document_->GetElementById("atlas_foot")) foot->SetProperty("top",std::to_string(window.y - (atlasOpen_ ? 50 : 92)) + "px");
        atlasWindow_ = window;
        if (map) {
            auto* game = Global::eventConnector ? Global::eventConnector->game() : nullptr;
            atlas_.keepers.clear();
            atlas_.treaties.clear();
            if (atlasOpen_ && game) for (const auto& one : game->nm()->kingdoms()) if (game->diplomacy()->peace(one.realm)) atlas_.treaties[one.realm] = game->diplomacy()->lasting(one.realm) ? QString("at peace with you") : QString("a truce with you for %1").arg(KingdomBoard::days(game->diplomacy()->truceEnds(one.realm)));
            atlas_.announced.clear();
            if (atlasOpen_ && game) {
                for (int i = 0; i < world.artifacts().size(); ++i) if (world.artifacts()[i].held) atlas_.keepers[i] = game->legends()->keeper(i);
                if (game->legends()->coming() >= 0) atlas_.announced = game->legends()->announcement() + (game->legends()->arrival() > quint64(GameState::tick) ? QString(", is on its way to you. It will be here in %1.").arg(TradeBoard::hours(game->legends()->arrival() - GameState::tick)) : QString(", is here."));
            }
            atlas_.travellers = atlasOpen_ && game ? game->caravans()->places() : QList<QPair<double,double>>();
            if (auto* element = WorldMap::From(document_->GetElementById("atlas_map"))) element->Set(atlas_.picture(world));
            std::string labels;
            for (const auto& realm : world.realms()) {
                if (realm.fell >= 0) continue;
                const auto& seat = world.towns()[realm.capital];
                labels += "<div class='atlas_label' style='left:" + std::to_string((seat.x + .5f) * 100.f / float(world.width())) + "%;top:" + std::to_string((seat.y + 1.4f) * 100.f / float(world.height())) + "%;'>" + EscapeRmlText(realm.people) + "</div>";
            }
            if (world.settled()) labels += "<div class='atlas_label' style='left:" + std::to_string((world.homeX() + .5f) * 100.f / float(world.width())) + "%;top:" + std::to_string((world.homeY() + 1.6f) * 100.f / float(world.height())) + "%;color:#ffd84a;'>" + EscapeRmlText(world.homeName()) + "</div>";
            put("atlas_labels",labels);
            atlasEvents_ = world.events().size();
        }
        const bool options = !atlasOpen_ && atlas_.tab == Atlas::Options;
        put("atlas_text",atlas_.text(world));
        show("atlas_text",options ? "none" : "block");
        show("atlas_choices",options ? "block" : "none");
        show("atlas_options",atlasOpen_ ? "none" : "block");
        put("atlas_help",atlas_.note.isEmpty() ? std::string("Click the map, or Shift and the arrow keys, or the right stick.") : EscapeRmlText(atlas_.note));
        static constexpr std::array<const char*, 5> tabs{"atlas_place", "atlas_realms", "atlas_legends", "atlas_history", "atlas_options"};
        for (int i = 0; i < 5; ++i) if (auto* e = document_->GetElementById(tabs[size_t(i)])) e->SetClass("atlas_on",atlas_.tab == i);
        if (!atlasOpen_) {
            for (const char* id : EmbarkButtonIds) if (const auto text = atlas_.label(id); !text.isEmpty()) put(id,EscapeRmlText(text));
            put("atlas_threat_text",EscapeRmlText(atlas_.threatText()));
            for (int i = 0; i < 24; ++i) if (auto* race = document_->GetElementById("atlas_race_" + std::to_string(i))) {
                const bool there = i < People::table().size();
                race->SetProperty("display",there ? "block" : "none");
                race->SetClass("atlas_off",there && !atlas_.settings.folk(i));
                race->SetClass("atlas_much",there && atlas_.settings.folk(i) == 3);
            }
            put("embark_name",std::string("Name: ") + EmbarkNames[size_t(embarkNameIndex_)]);
            put("embark_settlers","Settlers: " + std::to_string(embarkSettlers_));
            if (auto* start = document_->GetElementById("embark_start")) start->SetClass("atlas_no",!world.refusal(atlas_.x,atlas_.y).isEmpty());
        }
        requestUpdate();
    }

    void AtlasAct(const std::string& id) {
        if (id == "atlas_open") { OpenAtlas(); return; }
        if (!atlasOpen_ && !showingEmbark_) return;
        if (id == "atlas_close") { CloseAtlas(); return; }
        if (id == "atlas_home") { atlas_.x = AtlasWorld().homeX(); atlas_.y = AtlasWorld().homeY(); atlas_.tab = Atlas::Place; }
        else if (id == "atlas_place") atlas_.tab = Atlas::Place;
        else if (id == "atlas_realms") atlas_.tab = Atlas::Realms;
        else if (id == "atlas_legends") atlas_.tab = Atlas::Legends;
        else if (id == "atlas_history") atlas_.tab = Atlas::History;
        else if (id == "atlas_caravan") {
            auto* game = Global::eventConnector ? Global::eventConnector->game() : nullptr;
            if (!atlasOpen_ || !game) return;
            const int town = AtlasWorld().townAt(atlas_.x,atlas_.y);
            atlas_.note = town < 0 ? QString("Click a town first.") : game->caravans()->closed(town);
            if (!atlas_.note.isEmpty()) { RefreshAtlas(false); return; }
            OpenResources();
            stores_.list = ResourceBoard::Roads;
            stores_.caravan.town = town;
            stores_.caravan.wishes.clear();
            stores_.caravan.save();
            stores_.save();
            squadsWidth_ = 0;
            RefreshSquads();
            return;
        }
        else if (id == "atlas_copy" || id == "atlas_share") {
            const auto code = atlasOpen_ ? AtlasWorld().code() : atlas_.code();
            QGuiApplication::clipboard()->setText(code);
            atlas_.note = "Copied: " + code;
            RefreshAtlas(false);
            return;
        }
        else if (atlasOpen_) return;
        else if (id == "atlas_options") atlas_.tab = Atlas::Options;
        else if (id == "atlas_paste") atlas_.paste(QGuiApplication::clipboard()->text());
        else if (id == "atlas_suggest") atlas_.suggest();
        else atlas_.change(QString::fromStdString(id));
        RefreshAtlas();
        if (auto* text = document_->GetElementById("atlas_text"); text && !id.starts_with("atlas_race")) text->SetScrollTop(0.f);
    }

    void AtlasPick(int x, int y) {
        if (!AtlasWorld().inside(x,y)) return;
        atlas_.x = x; atlas_.y = y;
        atlas_.tab = Atlas::Place;
        atlas_.note.clear();
        RefreshAtlas();
        if (auto* text = document_->GetElementById("atlas_text")) text->SetScrollTop(0.f);
    }

    // Moves the chosen place with Shift and the arrows. In the colony the screen also owns every other key.
    bool AtlasKey(QKeyEvent* event) {
        const int key = event->key();
        const int dx = key == Qt::Key_Left ? -1 : key == Qt::Key_Right ? 1 : 0, dy = key == Qt::Key_Up ? -1 : key == Qt::Key_Down ? 1 : 0;
        if ((event->modifiers() & Qt::ShiftModifier) && (dx || dy)) { AtlasPick(atlas_.x + dx,atlas_.y + dy); return true; }
        if (!atlasOpen_) return false;
        if (dx || dy || key == Qt::Key_Tab || key == Qt::Key_Backtab) AtlasMove(dx + dy < 0 || key == Qt::Key_Backtab ? -1 : 1);
        else if (event->isAutoRepeat()) return true;
        else if (key == Qt::Key_Escape || controls_.keyMatches("world_map",KnomiraInput::Profile::normalizeKey(key,int(event->modifiers() & ~Qt::KeypadModifier)))) CloseAtlas();
        else if (key == Qt::Key_Return || key == Qt::Key_Enter || key == Qt::Key_Space) AtlasAct(AtlasButtonIds[size_t(atlasButton_)]);
        return true;
    }

    void AtlasMove(int direction) {
        atlasButton_ = (atlasButton_ + direction + int(AtlasButtonIds.size())) % int(AtlasButtonIds.size());
        FocusAtlas();
    }

    // The right stick moves the chosen place.
    void AtlasStick(const QSet<QString>& held, qint64 now) {
        const int direction = held.contains("RSUp") ? 1 : held.contains("RSDown") ? 2 : held.contains("RSLeft") ? 3 : held.contains("RSRight") ? 4 : 0;
        if (direction && (direction != atlasStick_ || now >= atlasStickMs_)) {
            atlasStickMs_ = now + (direction == atlasStick_ ? 70 : 260);
            AtlasPick(atlas_.x + (direction == 4) - (direction == 3),atlas_.y + (direction == 2) - (direction == 1));
        }
        atlasStick_ = direction;
    }

    void AtlasPad(const QSet<QString>& held, const QSet<QString>& pressed, qint64 now) {
        AtlasStick(held,now);
        const auto on = [&](const char* a, const char* b, const char* c, const char* d) { return held.contains(a) || held.contains(b) || held.contains(c) || held.contains(d); };
        if (const int direction = Repeat(on("DPadUp","LSUp","DPadLeft","LSLeft") ? -1 : on("DPadDown","LSDown","DPadRight","LSRight") ? 1 : 0,now)) AtlasMove(direction);
        if (pressed.contains("A")) AtlasAct(AtlasButtonIds[size_t(atlasButton_)]);
        else if (pressed.contains("B")) CloseAtlas();
    }

    // Draws a defend position (1) or patrol area (2) on the map, for the squad chosen on the squad screen.
    void DrawPlace(int kind) {
        if (failed_ || !worldViewActive_ || !Global::sel) return;
        Global::sel->clear();
        designationActive_ = false;
        ToggleStockpileDesignation();
        drawingPlace_ = kind;
        RefreshDesignationMode();
        if (auto* status = document_ ? document_->GetElementById("action_status") : nullptr)
            status->SetInnerRML(kind == 2 ? "Patrol area: click two corners. Right-click cancels." : "Defend position: click two corners. Right-click cancels.");
    }

    // Squads and resources share the frame, the buttons and the cursor.
    void OpenResources() { OpenSquads(true); }

    void OpenSquads(bool resources = false) {
        auto* game = Global::eventConnector ? Global::eventConnector->game() : nullptr;
        if (!worldViewActive_ || !document_ || worldIoPending_ || !game || game->gm()->gnomes().isEmpty()) return;
        if (jobsOpen_) CloseJobs();
        CloseAtlas();
        RestorePlans(game);
        squadsOpen_ = true;
        showsResources_ = resources;
        chartDrawn_ = 0;
        const auto put = [&](const char* id, const char* text) { if (auto* e = document_->GetElementById(id)) e->SetInnerRML(text); };
        put("squads_title",resources ? "Resources" : "Squads");
        put("squads_help",resources
            ? "Click a name to draw it on the chart. Click a target for more, right-click for less. Or use the arrow keys, Enter and Backspace. Controller: A next, X previous, B closes."
            : "Click for the next choice, right-click for the previous one. Green is on or worn, red is hurt or still missing. Or use the arrow keys, Enter and Backspace. Controller: A next, X previous, B closes.");
        if (resources) stores_.adviser.update(game,limits_,coverage_,true);
        if (auto* chart = document_->GetElementById("squads_chart")) chart->SetProperty("display",resources ? "block" : "none");
        squadsHover_ = false;
        squadsMessage_.clear();
        squadsWidth_ = 0;
        board_.deleting = 0;
        grid_.row = 2; grid_.col = 0;   // first squad, or the first settler
        worldHudIndex_ = -1;
        worldPointerPressed_ = false;
        if (auto* screen = document_->GetElementById("squads_screen")) screen->SetProperty("display","block");
        RefreshSquads();
        grid_.Follow({},{});
        RefreshSquads();
        requestUpdate();
    }

    void CloseSquads() {
        squadsOpen_ = false;
        if (document_)
            if (auto* screen = document_->GetElementById("squads_screen")) screen->SetProperty("display","none");
        requestUpdate();
    }

    void RefreshSquads() {
        auto* game = Global::eventConnector ? Global::eventConnector->game() : nullptr;
        if (!squadsOpen_ || !document_ || !context_) return;
        if (!game || game->gm()->gnomes().isEmpty()) { CloseSquads(); return; }
        const int settlers = int(game->gm()->gnomes().size());
        const int food = orders_.needs.foodMinimum(settlers), drink = orders_.needs.drinkMinimum(settlers);
        // A price list needs the room more than a chart nobody compares it with.
        if (auto* chart = document_->GetElementById("squads_chart"); chart && showsResources_) chart->SetProperty("display",stores_.plain() ? "none" : "block");
        auto rows = showsResources_ ? stores_.rows(game,limits_,food,drink) : board_.rows(game);
        const auto size = context_->GetDimensions();
        int above = 0;
        if (showsResources_) {
            const int high = SquadGrid::ChartHeight(size.y);
            for (const auto& row : rows) above += row.region == SquadGrid::Top ? SquadGrid::RowHeight : 0;
            above += (stores_.plain() ? 0 : high + 4) - 2 * SquadGrid::RowHeight;
            const quint64 hour = GameState::tick / 600 + 1;
            if (auto* chart = document_->GetElementById("squads_chart"); chart && (chartDrawn_ != hour || squadsWidth_ != size.x)) {
                chartDrawn_ = hour;
                chart->SetProperty("height",std::to_string(high) + "px");
                auto picture = stores_.picture(game,limits_,food,drink);
                chart->SetInnerRML(ResourceBoard::frame(picture));
                if (auto* lines = LineChart::From(document_->GetElementById("resource_chart"))) lines->Set(std::move(picture.data));
            }
        }
        auto* body = document_->GetElementById("squads_body");
        if (body) body->SetProperty("max-height",std::to_string(SquadGrid::BodyHeight(size.y - above)) + "px");
        const bool rebuild = squadsWidth_ != size.x || !grid_.SameBoxes(rows);
        const auto* at = grid_.At(grid_.row,grid_.col);
        const std::string key = at ? grid_.rows[size_t(grid_.row)].key : std::string(), act = at ? at->act : std::string();
        grid_.rows = std::move(rows);
        if (at) grid_.Follow(key,act);
        if (rebuild) {
            squadsWidth_ = size.x;
            const float scrolled = body ? body->GetScrollTop() : 0.f;
            for (int region = 0; region < SquadGrid::Regions; ++region)
                if (auto* box = document_->GetElementById(SquadGrid::Container(region))) box->SetInnerRML(grid_.Html(region,size.x));
            if (body) { context_->Update(); body->SetScrollTop(scrolled); }
            squadsHover_ = false;
        }
        grid_.Paint(document_);
        if (auto* detail = document_->GetElementById("squads_detail")) {
            const int r = squadsHover_ ? squadsHoverRow_ : grid_.row, c = squadsHover_ ? squadsHoverCol_ : grid_.col;
            const auto* cell = grid_.At(r,c);
            const auto text = !squadsMessage_.isEmpty() ? EscapeRmlText(squadsMessage_)
                : cell && !cell->act.empty() ? EscapeRmlText(showsResources_ ? stores_.hint(game,grid_.rows[size_t(r)].key,cell->act) : board_.hint(game,grid_.rows[size_t(r)].key,cell->act)) : std::string();
            if (detail->GetInnerRML() != text) detail->SetInnerRML(text);
        }
    }

    void ApplySquads(int step) {
        auto* game = Global::eventConnector ? Global::eventConnector->game() : nullptr;
        const auto* cell = grid_.At(grid_.row,grid_.col);
        if (!squadsOpen_ || worldIoPending_ || !game || !SquadGrid::Usable(cell)) return;
        const auto act = cell->act, key = grid_.rows[size_t(grid_.row)].key;
        if (act == "close") { CloseSquads(); return; }
        if (showsResources_) {
            chartDrawn_ = 0;
            stores_.life.tile = selectedFarmTile_ ? Position(selectedFarmTile_) : Position();
            squadsMessage_ = stores_.act(game,limits_,key,act,step);
            if (squadsMessage_ == "jobs") { CloseSquads(); OpenJobs(); return; }
            if (squadsMessage_ == "goto") { const auto at = ResourceBoard::place(game,key); CloseSquads(); GoTo(at); return; }
            RefreshSquads();
            pendingSquadsScroll_ = !squadsHover_;
            requestUpdate();
            return;
        }
        if (act == "draw_defend" || act == "draw_patrol") {
            CloseSquads();
            DrawPlace(act == "draw_patrol" ? 2 : 1);
            return;
        }
        if (act == "squad_name") {
            const auto id = QString::fromStdString(key).section(':',1,1).toUInt();
            const auto* squad = game->mil()->squad(id);
            if (!squad) return;
            board_.squad = id;
            const auto before = squad->name;
            bool ok = false;
            const auto name = QInputDialog::getText(nullptr,"Squad name","Name of the squad:",QLineEdit::Normal,before,&ok).simplified().left(18);
            // The colony may have changed while the window was open.
            game = Global::eventConnector ? Global::eventConnector->game() : nullptr;
            if (ok && !name.isEmpty() && game && game->mil()->squad(id)) game->mil()->renameSquad(id,name);
            requestActivate();
        } else squadsMessage_ = board_.act(game,key,act,step);
        RefreshSquads();
        pendingSquadsScroll_ = !squadsHover_;
        historyRefresh_ = 0;   // places on the map
        requestUpdate();
    }

    void MoveSquads(int down, int right) {
        grid_.Move(down,right);
        squadsHover_ = false;
        squadsMessage_.clear();
        board_.deleting = 0;
        pendingSquadsScroll_ = true;
        RefreshSquads();
        requestUpdate();
    }

    // The open screen owns the keyboard, so map and exit keys cannot fire behind it.
    void SquadsKey(QKeyEvent* event) {
        const int key = event->key();
        if (key == Qt::Key_Up) MoveSquads(-1,0);
        else if (key == Qt::Key_Down) MoveSquads(1,0);
        else if (key == Qt::Key_Left) MoveSquads(0,-1);
        else if (key == Qt::Key_Right) MoveSquads(0,1);
        else if (event->isAutoRepeat()) return;
        else if (key == Qt::Key_Escape || controls_.keyMatches(showsResources_ ? "resources" : "squads",KnomiraInput::Profile::normalizeKey(key,int(event->modifiers() & ~Qt::KeypadModifier)))) CloseSquads();
        else if (key == Qt::Key_Return || key == Qt::Key_Enter || key == Qt::Key_Space || key == Qt::Key_Plus || key == Qt::Key_Equal) { squadsHover_ = false; ApplySquads(1); }
        else if (key == Qt::Key_Backspace || key == Qt::Key_Minus) { squadsHover_ = false; ApplySquads(-1); }
    }

    void SquadsPad(const QSet<QString>& held, const QSet<QString>& pressed, qint64 now) {
        const auto on = [&](const char* a, const char* b) { return held.contains(a) || held.contains(b); };
        const int direction = on("DPadUp","LSUp") ? 1 : on("DPadDown","LSDown") ? 2 : on("DPadLeft","LSLeft") ? 3 : on("DPadRight","LSRight") ? 4 : 0;
        if (direction && (direction != jobsPadHeld_ || now >= jobsPadRepeatMs_)) {
            jobsPadRepeatMs_ = now + (direction == jobsPadHeld_ ? 90 : 300);
            MoveSquads(direction == 1 ? -1 : direction == 2 ? 1 : 0,direction == 3 ? -1 : direction == 4 ? 1 : 0);
        }
        jobsPadHeld_ = direction;
        if (pressed.contains("A") || pressed.contains("X")) {
            // Outside the controller poll, because renaming opens a window.
            const int step = pressed.contains("A") ? 1 : -1;
            QMetaObject::invokeMethod(this, [this, step] { ApplySquads(step); }, Qt::QueuedConnection);
        } else if (pressed.contains("B")) CloseSquads();
    }

    bool SquadsTarget(const QPointF& position, int& r, int& c) const {
        const double scale = devicePixelRatio();
        return SquadGrid::Resolve(context_->GetElementAtPoint(
            Rml::Vector2f(float(std::lround(position.x() * scale)),float(std::lround(position.y() * scale)))),r,c);
    }





    void ToggleStockpileDesignation() {
        if (!worldViewActive_ || !Global::sel || !document_) return;
        const bool turnOff = Global::sel->action() == "CreateStockpile" && designationActive_;
        designationActive_ = !turnOff;
        if (turnOff) Global::sel->clear();
        else Global::sel->setAction("CreateStockpile");
        RefreshDesignationMode();
    }

    void ToggleFarmDesignation() {
        if (!worldViewActive_ || !Global::sel || !document_) return;
        const bool turnOff = Global::sel->action() == "CreateFarm" && designationActive_;
        designationActive_ = !turnOff;
        if (turnOff) Global::sel->clear();
        else Global::sel->setAction("CreateFarm");
        RefreshDesignationMode();
    }



    void RefreshPastureStatus() {
        if (!document_) return;
        auto* status = document_->GetElementById("pasture_animal_status");
        auto* game = Global::eventConnector ? Global::eventConnector->game() : nullptr;
        auto* pasture = game && selectedFarmTile_ ? game->fm()->getPastureAtPos(Position(selectedFarmTile_)) : nullptr;
        if (status) status->SetInnerRML(pasture ? "Pasture animal: " + (pasture->animalType().isEmpty()
            ? std::string("none") : pasture->animalType().toHtmlEscaped().toStdString()) : "Inspect a pasture tile to change its animal.");
    }

    void CyclePastureAnimal() {
        if (!worldViewActive_ || !document_) return;
        auto* game = Global::eventConnector ? Global::eventConnector->game() : nullptr;
        auto* pasture = game && selectedFarmTile_ ? game->fm()->getPastureAtPos(Position(selectedFarmTile_)) : nullptr;
        if (pasture) {
            const auto next = nextPastureAnimal(pasture->animalType());
            if (!next.isEmpty()) pasture->setAnimalType(next);
        }
        RefreshPastureStatus();
    }

    void RefreshFarmCropStatus() {
        if (!document_) return;
        auto* status = document_->GetElementById("farm_crop_status");
        auto* game = Global::eventConnector ? Global::eventConnector->game() : nullptr;
        auto* farm = game && selectedFarmTile_ ? game->fm()->getFarmAtPos(Position(selectedFarmTile_)) : nullptr;
        if (!status) return;
        if (!farm) { status->SetInnerRML("Inspect a farm tile to change its crop."); return; }
        std::string text = "Farm crop: " + (farm->plantType().isEmpty() ? std::string("none") : farm->plantType().toHtmlEscaped().toStdString()) +
            (farm->harvest() ? " | Harvest on" : " | Harvest off");
        if (const auto* crop = FarmManager::crop(farm->plantType())) {
            const auto fit = FarmManager::fit(game, *crop);
            text += "<br/>" + QString("%1 days to harvest, %2 food per 4x4, %3 seeds.").arg(crop->first).arg(16 * crop->amount * crop->value)
                .arg(FarmManager::seeds(game, *crop)).toStdString();
            if (fit != FarmManager::Fit::Good) text += "<br/><span style='color: #e07a5f;'>Will not work now: " + FarmManager::why(fit).toStdString() + ".</span>";
        }
        status->SetInnerRML(text);
    }

    void CycleFarmCrop() {
        if (!worldViewActive_ || !document_) return;
        auto* game = Global::eventConnector ? Global::eventConnector->game() : nullptr;
        auto* farm = game && selectedFarmTile_ ? game->fm()->getFarmAtPos(Position(selectedFarmTile_)) : nullptr;
        if (farm) {
            const auto& crops = FarmManager::crops();
            int at = -1;
            for (int i = 0; i < crops.size(); ++i) if (crops[i].id == farm->plantType()) at = i;
            if (!crops.isEmpty()) farm->setPlantType(crops[(at + 1) % crops.size()].id);
        }
        RefreshFarmCropStatus();
    }

    void ToggleFarmHarvest() {
        if (!worldViewActive_ || !document_) return;
        auto* game = Global::eventConnector ? Global::eventConnector->game() : nullptr;
        auto* farm = game && selectedFarmTile_ ? game->fm()->getFarmAtPos(Position(selectedFarmTile_)) : nullptr;
        if (farm) farm->setHarvest(!farm->harvest());
        RefreshFarmCropStatus();
    }

    static QString RecipeLabel(const QString& id) {
        if (id == "FlourKitchen") return "Mill flour";
        if (id == "Wine") return "Berry wine";
        QString text;
        for (const auto c : id) {
            if (c.isUpper() && !text.isEmpty()) text += ' ';
            text += c;
        }
        return text;
    }

    void WorkshopMenu(const std::string& action = {}) {
        if (!worldViewActive_ || !document_) return;
        auto* game = Global::eventConnector ? Global::eventConnector->game() : nullptr;
        auto* shop = game && selectedFarmTile_ ? game->wsm()->workshopAt(Position(selectedFarmTile_)) : nullptr;
        const auto write = [&](const char* id, const std::string& text) {
            if (auto* element = document_->GetElementById(id))
                if (element->GetInnerRML() != text) element->SetInnerRML(text);
        };
        if (!shop || shop->crafts().isEmpty()) {
            recipeShop_ = 0;
            write("recipe_title", "Click a workshop on the map to see its recipes.");
            write("recipe_inputs", "Choose a workshop to see its ingredients.");
            write("recipe_status", "");
            FillList("recipe_list", "");
            if (auto* part = document_->GetElementById("recipe_part")) part->SetProperty("display", "none");
            return;
        }
        if (auto* part = document_->GetElementById("recipe_part")) part->SetProperty("display", "block");
        const bool changed = recipeShop_ != shop->id() || !shop->crafts().contains(recipeId_);
        if (changed || action == "recipe_prev" || action == "recipe_next") {
            recipeShop_ = shop->id();
            recipeId_ = WorkshopOrder::browse(shop, changed ? QString() : recipeId_,
                                              changed ? 0 : action == "recipe_next" ? 1 : -1);
            recipePins_.clear();
            recipeQuality_ = 0;
            ingredientSlot_ = 0;
            recipeMessage_.clear();
            if (changed && !action.empty()) { WorkshopMenu(); return; }
        }
        if (action.rfind("recipe_pick_",0) == 0) {
            const int pick = QString::fromStdString(action.substr(12)).toInt();
            if (pick >= 0 && pick < shop->crafts().size()) recipeId_ = shop->crafts().at(pick);
            recipePins_.clear();
            recipeQuality_ = 0;
            ingredientSlot_ = 0;
        }
        if (!action.empty()) recipeMessage_.clear();
        std::string picks;
        for (int i = 0; i < shop->crafts().size(); ++i) picks += ListButton("recipe_pick_" + std::to_string(i), RecipeLabel(shop->crafts().at(i)), shop->crafts().at(i) == recipeId_, "chip");
        FillList("recipe_list", picks);
        if (action == "recipe_auto") { recipePins_.clear(); recipeQuality_ = 0; }
        if (action == "recipe_quality") recipeQuality_ = (recipeQuality_ + 1) % qMax(1, DB::numRows("Quality"));
        auto order = WorkshopOrder::resolve(shop, game->inv(), recipeId_, recipePins_, recipeQuality_);
        if (order.ingredients.isEmpty()) {
            write("recipe_title", "Recipe unavailable");
            write("recipe_inputs", "");
            write("recipe_status", "Choose another recipe.");
            return;
        }
        if (action == "recipe_slot") ingredientSlot_ = (ingredientSlot_ + 1) % order.ingredients.size();
        if (action == "recipe_material") {
            const auto& input = order.ingredients.at(ingredientSlot_);
            if (!input.choices.isEmpty()) {
                const int next = (input.choices.indexOf(input.material) + 1) % input.choices.size();
                recipePins_[ingredientSlot_] = input.choices[next];
                order = WorkshopOrder::resolve(shop, game->inv(), recipeId_, recipePins_, recipeQuality_);
            } else recipeMessage_ = "No suitable material in stock.";
        } else if (action == "recipe_once" || action == "recipe_repeat") {
            const bool repeat = action == "recipe_repeat";
            switch (WorkshopOrder::queue(shop, game->inv(), recipeId_, recipePins_, repeat, recipeQuality_)) {
            case WorkshopOrder::Result::Missing: recipeMessage_ = "Missing ingredients."; break;
            case WorkshopOrder::Result::Repeating: recipeMessage_ = "Already repeating."; break;
            case WorkshopOrder::Result::Queued:
                recipeMessage_ = repeat ? "Made again and again." : "Order added.";
                break;
            }
        } else if (action == "recipe_stop") {
            recipeMessage_ = WorkshopOrder::stopRepeat(shop, recipeId_) ? "Stopped." : "This recipe was not repeating.";
        }
        write("recipe_title", EscapeRmlText(shop->name() + ": " + RecipeLabel(recipeId_)));
        std::string details = EscapeRmlText(QString("Makes %1 %2. In stock / needed:").arg(order.yieldCount).arg(RecipeLabel(order.output)));
        int slot = 0;
        for (const auto& input : order.ingredients) {
            details += "<br/>";
            if (slot == ingredientSlot_) details += "&gt; ";
            const auto material = input.material.isEmpty()
                ? (input.requirement.isEmpty() ? QString("any") : input.requirement) : RecipeLabel(input.material);
            details += EscapeRmlText(QString("%1%2 (%3) %4/%5").arg(RecipeLabel(input.item))
                .arg(recipePins_.contains(slot) ? " fixed" : "").arg(material)
                .arg(input.available).arg(input.amount));
            ++slot;
        }
        details += "<br/>Part quality: " + EscapeRmlText(WorkshopOrder::qualityName(recipeQuality_));
        write("recipe_inputs", details);
        int batches = 0;
        bool repeating = false;
        for (const auto& job : shop->jobList()) if (job.craftID == recipeId_) {
            if (job.mode == CraftMode::Repeat) repeating = true;
            else ++batches;
        }
        write("recipe_status", EscapeRmlText(QString("%1. %2 ordered%3. %4")
              .arg(order.ready() ? "Ready" : "Parts are missing").arg(batches)
              .arg(repeating ? ", repeating" : "").arg(recipeMessage_)));
    }

    // After the click is over, because the list of recipes may be drawn again.
    void QueueRecipe(const std::string& action) { QMetaObject::invokeMethod(this, [this, action] { WorkshopMenu(action); requestUpdate(); }, Qt::QueuedConnection); }

    void RefreshBuildMenu() {
        if (!worldViewActive_ || !document_) return;
        auto* game = Global::eventConnector ? Global::eventConnector->game() : nullptr;
        const auto write = [&](const char* id, const QString& text) {
            const auto rml = EscapeRmlText(text);
            if (auto* element = document_->GetElementById(id)) if (element->GetInnerRML() != rml) element->SetInnerRML(rml);
        };
        const auto& entry = build_.entry();
        std::string chips, rows;
        for (int i = 0; i < BuildMenu::kinds().size(); ++i) chips += ListButton("build_kind_" + std::to_string(i), BuildMenu::kinds().at(i).name, i == build_.kind, "chip");
        for (int i = 0; i < build_.at().entries.size(); ++i) rows += ListButton("build_item_" + std::to_string(i), build_.at().entries.at(i).name,
            designationActive_ && build_.active() && i == build_.chosen.value(build_.kind), "row");
        FillList("build_kinds", chips);
        FillList("build_items", rows);
        write("build_name", entry.name);
        write("build_status", build_.status(game));
        write("build_material", "Material: " + (build_.material == "any" ? QString("any") : S::s("$MaterialName_" + build_.material)));
        write("build_place", designationActive_ && build_.active() ? "Stop" : "Start");
        write("build_turn", QString("Turn (%1)").arg(Global::sel ? Global::sel->rotation() : 0));
    }

    void QueueBuildAction(const std::string& action) {
        QMetaObject::invokeMethod(this, [this, action] {
            if (!worldViewActive_ || !Global::sel || !document_) return;
            auto* game = Global::eventConnector ? Global::eventConnector->game() : nullptr;
            const bool placing = designationActive_ && build_.active();
            bool pick = false;
            if (action.rfind("build_kind_",0) == 0) {
                build_.turnKind(QString::fromStdString(action.substr(11)).toInt() - build_.kind);
                if (placing) { Global::sel->clear(); designationActive_ = false; }
            }
            else if (action.rfind("build_item_",0) == 0) {
                // Choosing is starting. Choosing the same thing again stops.
                const int item = QString::fromStdString(action.substr(11)).toInt();
                pick = true;
                if (placing && item == build_.chosen.value(build_.kind)) { Global::sel->clear(); designationActive_ = false; }
                else { build_.browse(item - build_.chosen.value(build_.kind)); designationActive_ = true; build_.place(); }
            }
            else if (action == "build_material") build_.turnMaterial(game);
            else if (action == "build_turn") Global::sel->rotate();
            else if (action == "build_parts" && game) build_.askForParts(game);
            // While placing, another choice takes effect right away.
            const bool changed = action == "build_material";
            if (pick) {}
            else if (action == "build_place" || (placing && changed)) {
                designationActive_ = !(action == "build_place" && placing);
                if (designationActive_) build_.place(); else Global::sel->clear();
            }
            RefreshDesignationMode();
        }, Qt::QueuedConnection);
    }









    void RefreshDesignationMode() {
        if (!Global::sel || Global::sel->action() != "CreateFarm" || !designationActive_) drawingZone_ = false;
        if (!Global::sel || Global::sel->action() != "CreateStockpile" || !designationActive_) drawingPlace_ = 0;
        if (!Global::sel || Global::sel->action() != "Mine" || !designationActive_) drawingMine_ = false;
        QString text;
        if (!designationActive_) text = "Click anything on the map to look at it.";
        else if (drawingZone_) text = "Farm zone: click two corners on soil.";
        else if (drawingMine_) text = "Mining reserve: click two corners in rock.";
        else if (drawingPlace_) text = "Squad area: click two corners.";
        else if (build_.active()) text = build_.entry().name + ": " + build_.entry().hint;
        if (designationActive_) text += " Right-click stops.";
        if (auto* status = document_->GetElementById("action_status")) status->SetInnerRML(EscapeRmlText(text));
        if (auto* card = document_->GetElementById("action_status")) card->SetClass("tool_on",designationActive_);
        RefreshBuildMenu();
        if (hasWorldPointerPosition_)
            UpdateProbeMouse(lastWorldPointerPosition_, Qt::NoModifier);
        requestUpdate();
    }
#endif

    // Keyboard and Xbox controllers share a single, deterministic menu cursor.
    // The same navigation actions can later be routed to the real game UI.
    void Navigate(int direction) {
        if (!document_ || direction == 0) return;
#ifdef KNOMIRA_SHELL_WORLD_RENDERER
        if (showingOptions_) {
            optionIndex_ = (optionIndex_ + direction + int(OptionButtonIds.size())) % int(OptionButtonIds.size());
            FocusSelected();
            return;
        }
#endif
        int buttonCount = int(MenuButtonIds.size());
#ifdef KNOMIRA_GAME_SHELL
        if (captureAction_ >= 0) return;
        if (showingSettings_) buttonCount = int(settingsButtonIds_.size());
        if (showingSaves_) {
            buttonCount = int(saves_.size()) + 1; // Back button
#ifdef KNOMIRA_SHELL_WORLD_RENDERER
            ++buttonCount; // Import archive
            ++buttonCount; // Browse session folder
#endif
        }
#ifdef KNOMIRA_SHELL_WORLD_RENDERER
        if (showingEmbark_) buttonCount = atlas_.tab == Atlas::Options ? int(EmbarkButtonIds.size()) : EmbarkAlways;
#endif
        if (confirmingExit_) buttonCount = 2; // Cancel (default), Confirm
#endif
        selectedButton_ = (selectedButton_ + direction + buttonCount) % buttonCount;
        // "Continue" is only there when there is something to continue.
        if (SelectedId() == "continue_game" && !CanContinue()) selectedButton_ = (selectedButton_ + direction + buttonCount) % buttonCount;
        FocusSelected();
    }

#ifdef KNOMIRA_SHELL_WORLD_RENDERER
    // Every button on show, in the order of the page. Hidden tabs are left out.
    std::vector<Rml::Element*> HudButtons() const {
        std::vector<Rml::Element*> out;
        if (!questions_.isEmpty() && document_) {
            for (const char* id : {"ask_yes", "ask_no"}) if (auto* button = document_->GetElementById(id)) out.push_back(button);
            return out;
        }
        for (const char* panel : {"top_bar", "world_hud", "step_card"}) {
            auto* root = document_ ? document_->GetElementById(panel) : nullptr;
            if (!root) continue;
            Rml::ElementList found;
            root->GetElementsByTagName(found, "button");
            for (auto* button : found) if (button->IsVisible(true)) out.push_back(button);
        }
        return out;
    }

    Rml::Element* HudButton() const {
        for (auto* button : HudButtons()) if (button->GetId() == hudId_) return button;
        return nullptr;
    }

    void NavigateWorldHud(int direction) {
        if (!document_ || !direction) return;
        const auto buttons = HudButtons();
        if (buttons.empty()) return;
        const int count = int(buttons.size());
        int at = -1;
        for (int i = 0; i < count; ++i) if (buttons[size_t(i)]->GetId() == hudId_) at = i;
        // After a click on the map, continue from the button used last.
        if (at < 0) at = direction > 0 ? 0 : count - 1;
        else if (worldHudIndex_ >= 0) at = (at + direction + count) % count;
        worldHudIndex_ = at;
        hudId_ = buttons[size_t(at)]->GetId();
        buttons[size_t(at)]->Focus(true);
        pendingWorldScroll_ = true;
        requestUpdate();
    }

    void ActivateWorldHud() {
        if (!document_ || worldHudIndex_ < 0) return;
        if (auto* button = HudButton()) button->Click();
        requestUpdate();
    }

    // ---- the panel on the left: one subject at a time

    void ShowTab(const std::string& name) {
        if (!document_) return;
        tab_ = name;
        for (const char* one : TabNames) {
            if (auto* page = document_->GetElementById(std::string("page_") + one)) page->SetProperty("display", name == one ? "block" : "none");
            if (auto* button = document_->GetElementById(std::string("tab_") + one)) button->SetClass("chosen", name == one);
        }
        if (auto* hud = document_->GetElementById("world_hud")) hud->SetScrollTop(0);
        if (name == "craft") RefreshShops();
        if (name == "people") RefreshFamilies();
        if (name == "stock") RefreshPile();
        historyMode_ = name == "history" && !historyMode_ ? 1 : historyMode_;
        historyRefresh_ = 0;
        ColonyHistory();
        requestUpdate();
    }

    // Fills a list of buttons, and only when it changed: a list that is rebuilt under the pointer loses clicks.
    void FillList(const char* id, const std::string& markup) {
        auto* list = document_ ? document_->GetElementById(id) : nullptr;
        if (!list || lists_.value(id) == markup) return;
        lists_.insert(id, markup);
        list->SetInnerRML(markup);
        Rml::ElementList found;
        list->GetElementsByTagName(found, "button");
        for (auto* button : found) button->AddEventListener("click", &events_);
    }
    static std::string ListButton(const std::string& id, const QString& text, bool chosen, const char* kind = "") {
        return "<button id='" + id + "' class='" + kind + (chosen ? " chosen" : "") + "'>" + EscapeRmlText(text) + "</button>";
    }

    Stockpile* SelectedPile() const {
        auto* game = worldViewActive_ && Global::eventConnector ? Global::eventConnector->game() : nullptr;
        if (!game || !selectedFarmTile_) return nullptr;
        Position at(selectedFarmTile_);
        return game->spm()->getStockpileAtPos(at);
    }
    static bool PileTakes(Filter& filter, const QString& category) {
        for (const auto& group : filter.groups(category)) for (const auto& item : filter.items(category, group)) for (const auto& material : filter.materials(category, group, item))
            if (filter.getCheckState(category, group, item, material)) return true;
        return false;
    }

    // What the selected stockpile takes, one button for each kind of goods.
    void RefreshPile() {
        auto* pile = SelectedPile();
        if (auto* part = document_ ? document_->GetElementById("pile_part") : nullptr) part->SetProperty("display", pile ? "block" : "none");
        if (auto* hint = document_ ? document_->GetElementById("pile_hint") : nullptr)
            hint->SetInnerRML(pile ? "Green goods are brought here. Click to change." : "Click a stockpile on the map to choose what it takes.");
        if (!pile) return;
        std::string chips;
        const auto categories = pile->pFilter()->categories();
        for (int i = 0; i < categories.size(); ++i)
            chips += ListButton("pile_kind_" + std::to_string(i), categories.at(i), PileTakes(*pile->pFilter(), categories.at(i)), "chip");
        FillList("pile_kinds", chips);
        if (auto* button = document_->GetElementById("pile_first")) button->SetInnerRML(pile->priority() == 0 ? "Filled first" : "Fill this one first");
    }

    void PileAction(const std::string& action) {
        QMetaObject::invokeMethod(this, [this, action] {
            auto* pile = SelectedPile();
            if (!pile) return;
            const auto categories = pile->pFilter()->categories();
            if (action == "pile_all" || action == "pile_none") { for (const auto& one : categories) pile->setCheckState(action == "pile_all", one); }
            else if (action == "pile_first") Global::eventConnector->game()->spm()->setPriority(pile->id(), 0);
            else if (const int i = QString::fromStdString(action.substr(10)).toInt(); action.rfind("pile_kind_",0) == 0 && i < categories.size())
                pile->setCheckState(!PileTakes(*pile->pFilter(), categories.at(i)), categories.at(i));
            RefreshPile();
            requestUpdate();
        }, Qt::QueuedConnection);
    }

    // ---- questions from the game, one at a time

    struct Question { unsigned int id = 0; QString title, text, yes, no; };

    void AskNext() {
        auto* card = document_ ? document_->GetElementById("ask_card") : nullptr;
        if (!card) return;
        if (questions_.isEmpty()) { card->SetProperty("display", "none"); return; }
        const auto& one = questions_.first();
        const auto put = [&](const char* id, const QString& text) { if (auto* e = document_->GetElementById(id)) e->SetInnerRML(EscapeRmlText(text)); };
        put("ask_title", one.title);
        put("ask_text", one.text);
        put("ask_yes", one.yes);
        put("ask_no", one.no);
        card->SetProperty("display", "block");
        worldHudIndex_ = 0;
        hudId_ = "ask_yes";
        if (auto* yes = document_->GetElementById("ask_yes")) yes->Focus(true);
        requestUpdate();
    }

    // The event asks again every tick until it is answered, so the same question is kept once.
    void Ask(const Question& question) {
        if (!worldViewActive_) return;
        for (const auto& one : std::as_const(questions_)) if (one.id == question.id) return;
        if (questions_.isEmpty()) askPaused_ = !engineProbe_ || engineProbe_->paused();
        questions_.append(question);
        SetSimulationPaused(true);
        if (questions_.size() == 1) AskNext();
    }

    void Answer(bool yes) {
        QMetaObject::invokeMethod(this, [this, yes] {
            if (questions_.isEmpty() || !worldViewActive_ || !Global::eventConnector) return;
            const auto one = questions_.takeFirst();
            AskNext();
            if (one.id == Fallen) { if (yes) { CloseGameMenu(false); QueueProbeSaveOperation(true); } return; }
            auto* game = Global::eventConnector->game();
            const int before = game ? int(game->gm()->gnomes().size()) : 0;
            Global::eventConnector->onAnswer(one.id, yes);
            if (game && int(game->gm()->gnomes().size()) > before) GoTo(game->gm()->gnomes().last()->getPos());
            if (questions_.isEmpty() && !askPaused_) SetSimulationPaused(false);
            historyRefresh_ = 0;
            ColonyHistory();
        }, Qt::QueuedConnection);
    }

    // The last settler is gone. Newcomers may still come in the next season.
    void WatchFallen(Game* game) {
        if (!game->gm()->gnomes().isEmpty()) { fallen_ = false; return; }
        if (fallen_) return;
        fallen_ = true;
        Ask({Fallen, "The colony has fallen", "None of your settlers is left. You can go back to your last save, or wait: newcomers may find the place in the next season.", "Load the last save", "Wait for newcomers"});
    }
    static constexpr unsigned int Fallen = 0xffffffffu;
    FamilyBoard families_;

    void RefreshSteps(Game* game) {
        step_ = FirstSteps::next(game);
        if (auto* card = document_->GetElementById("step_card")) card->SetProperty("display", step_.text.isEmpty() ? "none" : "block");
        if (auto* text = document_->GetElementById("step_text")) if (const auto rml = EscapeRmlText(step_.text); text->GetInnerRML() != rml) text->SetInnerRML(rml);
    }

    void StepAction(const std::string& action) {
        QMetaObject::invokeMethod(this, [this, action] {
            auto* game = worldViewActive_ && Global::eventConnector ? Global::eventConnector->game() : nullptr;
            if (!game) return;
            if (action == "step_hide") FirstSteps::hide();
            else if (step_.screen == "squads") OpenSquads();
            else if (build_.select(step_.action, step_.item)) {
                ShowTab("build");
                designationActive_ = true;
                build_.place();
                RefreshDesignationMode();
            }
            RefreshSteps(game);
            requestUpdate();
        }, Qt::QueuedConnection);
    }

    // All workshops of the colony. A click goes there and opens its recipes.
    void RefreshShops() {
        auto* game = worldViewActive_ && Global::eventConnector ? Global::eventConnector->game() : nullptr;
        if (!game || tab_ != "craft") return;
        std::string rows;
        for (auto* shop : game->wsm()->workshops()) {
            const int jobs = int(shop->jobList().size());
            rows += ListButton("shop_" + std::to_string(shop->id()), QString("%1%2").arg(shop->name()).arg(jobs ? QString(", %1 orders").arg(jobs) : QString(", no orders")), shop->id() == recipeShop_, "row");
        }
        FillList("shop_list", rows.empty() ? "<p class='hint'>No workshops yet. Choose one under Build, Workshops.</p>" : rows);
    }

    // Everybody who lives here, and the one who was chosen with the family around them.
    void RefreshFamilies() {
        auto* game = worldViewActive_ && Global::eventConnector ? Global::eventConnector->game() : nullptr;
        if (!game || !document_ || tab_ != "people") return;
        const auto text = [&](const char* id, const QString& what) {
            if (auto* e = document_->GetElementById(id)) { auto rml = EscapeRmlText(what); for (size_t at; (at = rml.find('\n')) != std::string::npos; ) rml.replace(at, 1, "<br/>"); if (e->GetInnerRML() != rml) e->SetInnerRML(rml); }
        };
        const auto button = [](const std::string& id, const QString& what, bool chosen) { return ListButton(id, what, chosen, "row"); };
        game->families()->meet(); // also before the first step of a new colony
        text("family_status", FamilyBoard::status(game));
        FillList("family_list", families_.list(game, button));
        text("family_text", families_.text(game));
        const auto tree = families_.tree(game, button);
        FillList("family_tree", tree);
        if (auto* e = document_->GetElementById("family_tree")) e->SetProperty("display", tree.empty() ? "none" : "block");
        const auto* one = game->families()->person(families_.person);
        text("family_story", one ? one->story.join("\n") : QString());
        if (auto* e = document_->GetElementById("family_learn")) e->SetProperty("display", families_.learns(game) ? "block" : "none");
        text("family_children", game->families()->children ? "Children welcome ON" : "Children welcome OFF");
    }

    void FamilyAction(const std::string& id) {
        QMetaObject::invokeMethod(this, [this, id] {
            auto* game = worldViewActive_ && Global::eventConnector ? Global::eventConnector->game() : nullptr;
            if (!game) return;
            const auto said = families_.act(game, id);
            if (id.rfind("family_see_", 0) == 0) {
                if (auto* gnome = game->gm()->gnome(families_.person); gnome && !gnome->isOnMission()) GoTo(gnome->getPos());
            }
            RefreshFamilies();
            if (!said.isEmpty()) if (auto* e = document_->GetElementById("family_status")) e->SetInnerRML(EscapeRmlText(said));
            requestUpdate();
        }, Qt::QueuedConnection);
    }

    void OpenShop(unsigned int id) {
        QMetaObject::invokeMethod(this, [this, id] {
            auto* game = worldViewActive_ && Global::eventConnector ? Global::eventConnector->game() : nullptr;
            auto* shop = game ? game->wsm()->workshop(id) : nullptr;
            if (!shop) return;
            selectedFarmTile_ = shop->pos().toInt();
            GoTo(shop->pos());
            WorkshopMenu();
            RefreshShops();
        }, Qt::QueuedConnection);
    }
#endif

    void ActivateSelected() {
        if (!document_) return;
        const std::string id = SelectedId();
        if (Rml::Element* button = document_->GetElementById(id))
            button->Click();
    }

    void BackToMenu() {
#ifdef KNOMIRA_GAME_SHELL
        if (captureAction_ >= 0) {
            CancelCapture();
            return;
        }
        showingSettings_ = false;
        showingSaves_ = false;
        confirmingExit_ = false;
#ifdef KNOMIRA_SHELL_WORLD_RENDERER
        showingEmbark_ = false;
        showingOptions_ = false;
        deleteArmed_ = -1;
        if (document_) if (auto* options = document_->GetElementById("options_panel")) options->SetProperty("display", "none");
#endif
        if (document_) {
            if (auto* main = document_->GetElementById("menu_panel"))
                main->SetProperty("display", "block");
            if (auto* browser = document_->GetElementById("save_browser"))
                browser->SetProperty("display", "none");
            if (auto* embark = document_->GetElementById("atlas_screen"))
                embark->SetProperty("display", "none");
            if (auto* confirm = document_->GetElementById("exit_confirm"))
                confirm->SetProperty("display", "none");
            if (auto* settings = document_->GetElementById("settings_panel"))
                settings->SetProperty("display", "none");
        }
#endif
        RefreshContinue();
        selectedButton_ = CanContinue() ? 0 : 1;
        FocusSelected();
        SetStatus("Arrow keys, mouse or controller. Enter or A selects.");
    }

    // ---- continue the newest save

#ifdef KNOMIRA_SHELL_ENGINE_PROBE
    bool CanContinue() const { return !newest_.isEmpty(); }
    void RefreshContinue() {
        newest_.clear();
        const auto saves = engineProbe_ && !engineProbe_->saveRoot().isEmpty() ? findIngnomiaSavesInRoot(engineProbe_->saveRoot()) : QVector<KnomiraSaveEntry>();
        if (!saves.isEmpty()) newest_ = saves.first().absolutePath;
        if (auto* button = document_ ? document_->GetElementById("continue_game") : nullptr) {
            button->SetProperty("display", newest_.isEmpty() ? "none" : "block");
            if (!saves.isEmpty()) button->SetInnerRML(("Continue " + saves.first().kingdomName).toHtmlEscaped().toUtf8().toStdString());
        }
    }
#else
    bool CanContinue() const { return false; }
    void RefreshContinue() { if (auto* button = document_ ? document_->GetElementById("continue_game") : nullptr) button->SetProperty("display", "none"); }
#endif

#ifdef KNOMIRA_SHELL_WORLD_RENDERER
    // ---- settings of the game

    void ShowOptions() {
        if (!document_) return;
        BackToMenu();
        showingOptions_ = true;
        optionIndex_ = 0;
        if (auto* menu = document_->GetElementById("menu_panel")) menu->SetProperty("display", "none");
        if (auto* panel = document_->GetElementById("options_panel")) panel->SetProperty("display", "block");
        RefreshOptions();
        FocusSelected();
        SetStatus("Changes are kept at once.");
    }

    void RefreshOptions() {
        const auto put = [&](const char* id, const QString& text) { if (auto* e = document_->GetElementById(id)) e->SetInnerRML(text.toHtmlEscaped().toUtf8().toStdString()); };
        const int volume = int(std::lround(Global::cfg->get("AudioMasterVolume").toDouble() * 100)), light = int(std::lround(Global::cfg->get("lightMin").toDouble() * 100));
        const int days = Global::cfg->get("AutoSaveInterval").toInt();
        put("opt_volume", volume ? QString("Sound: %1 percent").arg(volume) : QString("Sound: off"));
        put("opt_light", QString("Light at night: %1 percent").arg(light));
        put("opt_autosave", days == 1 ? QString("Autosave: every day") : QString("Autosave: every %1 days").arg(days));
        put("opt_fullscreen", visibility() == QWindow::FullScreen ? "Full screen: on (F11)" : "Full screen: off (F11)");
        const QString pictures = engineProbe_ ? engineProbe_->pictures() : QString();
        put("opt_pictures", pictures == "simple" ? "Pictures: simple set. Choose a tilesheet folder" : pictures.isEmpty() ? "Pictures: choose a tilesheet folder" : "Pictures: " + QDir::toNativeSeparators(pictures));
    }

    void ChangeOption(const std::string& id) {
        if (!document_ || !Global::cfg) return;
        const auto next = [](double now, std::initializer_list<double> steps) { for (double step : steps) if (step > now + .001) return step; return *steps.begin(); };
        const auto index = std::find(OptionButtonIds.begin(), OptionButtonIds.end(), id);
        if (index != OptionButtonIds.end()) optionIndex_ = int(index - OptionButtonIds.begin());
        if (id == "opt_volume") Global::cfg->set("AudioMasterVolume", next(Global::cfg->get("AudioMasterVolume").toDouble(), {0, .1, .25, .5, .75, 1}));
        else if (id == "opt_light") Global::cfg->set("lightMin", next(Global::cfg->get("lightMin").toDouble(), {.1, .2, .3, .4, .5, .7}));
        else if (id == "opt_autosave") {
            Global::cfg->set("AutoSaveInterval", int(next(Global::cfg->get("AutoSaveInterval").toDouble(), {1, 2, 3, 6, 12})));
            Global::cfg->set("DaysToNextAutoSave", qMin(Global::cfg->get("DaysToNextAutoSave").toInt(), Global::cfg->get("AutoSaveInterval").toInt() - 1));
        }
        else if (id == "opt_fullscreen") ToggleFullScreen();
        else if (id == "opt_controls") { ShowSettings(); return; }
        else if (id == "opt_back") { BackToMenu(); return; }
        else if (id == "opt_pictures") {
            QMetaObject::invokeMethod(this, [this] {
                const QString folder = QFileDialog::getExistingDirectory(nullptr, QStringLiteral("Choose the tilesheet folder. Cancel keeps the pictures in use."));
                if (folder.isEmpty() || !engineProbe_) return;
                QString error;
                SetStatusText(engineProbe_->choosePictures(folder, &error) ? QStringLiteral("These pictures are used from now on.") : error);
                RefreshOptions();
            }, Qt::QueuedConnection);
            return;
        }
        RefreshOptions();
        requestUpdate();
    }

    void ToggleFullScreen() {
        const bool full = visibility() != QWindow::FullScreen;
        if (full) showFullScreen(); else showMaximized();
        if (Global::cfg) Global::cfg->set("fullscreen", full);
        if (showingOptions_) QTimer::singleShot(200, this, [this] { if (showingOptions_ && document_) RefreshOptions(); });
    }

    // ---- the menu inside a colony

    void OpenGameMenu() {
        if (!worldViewActive_ || !document_ || worldIoPending_ || gameMenu_) return;
        CloseJobs(); CloseSquads(); CloseAtlas();
        gameMenu_ = true;
        wasPaused_ = !engineProbe_ || engineProbe_->paused();
        SetSimulationPaused(true);
        gameMenuIndex_ = 0;
        reloadArmed_ = false;
        heldKeys_.clear();
        if (auto* menu = document_->GetElementById("game_menu")) menu->SetProperty("display", "block");
        if (auto* button = document_->GetElementById("game_reload")) button->SetInnerRML("Load the last save");
        SetGameMenuNote(PlayerBuild ? "The colony is saved by itself when you leave." : "Test build: nothing is kept after you leave, unless you export it.");
        FocusGameMenu();
    }

    void CloseGameMenu(bool resume = true) {
        if (!gameMenu_) return;
        gameMenu_ = false;
        if (document_) if (auto* menu = document_->GetElementById("game_menu")) menu->SetProperty("display", "none");
        if (resume && !wasPaused_) SetSimulationPaused(false);
        requestUpdate();
    }

    void SetGameMenuNote(const QString& text) {
        if (auto* note = document_ ? document_->GetElementById("game_note") : nullptr) note->SetInnerRML(EscapeRmlText(text));
        requestUpdate();
    }

    void FocusGameMenu() {
        if (auto* button = document_ ? document_->GetElementById(GameMenuIds[size_t(gameMenuIndex_)]) : nullptr) button->Focus(true);
        requestUpdate();
    }

    void MoveGameMenu(int by) {
        gameMenuIndex_ = (gameMenuIndex_ + by + int(GameMenuIds.size())) % int(GameMenuIds.size());
        FocusGameMenu();
    }

    void GameMenu(const std::string& id) {
        if (!gameMenu_) return;
        const auto index = std::find(GameMenuIds.begin(), GameMenuIds.end(), id);
        if (index != GameMenuIds.end()) gameMenuIndex_ = int(index - GameMenuIds.begin());
        if (id == "game_reload" && !reloadArmed_) {
            // What happened since the last save is lost, so it takes a second click.
            reloadArmed_ = true;
            if (auto* button = document_->GetElementById("game_reload")) button->SetInnerRML("Sure? Click again to go back to the last save");
            return;
        }
        if (id == "game_resume") CloseGameMenu();
        else if (id == "game_save") QueueProbeSaveOperation(false);
        else if (id == "game_reload") { CloseGameMenu(false); QueueProbeSaveOperation(true); }
        else if (id == "game_export") QueueExportSession();
        else if (id == "game_main") { CloseGameMenu(false); QueueSaveAndReturnToMenu(); }
        else if (id == "game_quit") QMetaObject::invokeMethod(this, [this] { close(); }, Qt::QueuedConnection);
    }

    void DeleteSave(int index) {
        if (!engineProbe_ || worldViewActive_ || index < 0 || index >= saves_.size()) return;
        if (deleteArmed_ != index) {
            deleteArmed_ = index;
            for (int i = 0; i < saves_.size(); ++i)
                if (auto* button = document_->GetElementById("save_delete_" + std::to_string(i))) button->SetInnerRML(i == index ? "Sure?" : "Delete");
            SetStatusText("Click again to delete " + SaveLabel(saves_[index]) + ". This cannot be undone.");
            return;
        }
        // The list is rebuilt, which must not happen inside its own click.
        QMetaObject::invokeMethod(this, [this, slot = saves_[index].absolutePath] {
            QString error;
            const bool done = engineProbe_ && engineProbe_->deleteSave(slot, &error);
            ShowSaveBrowser();
            SetStatusText(done ? QStringLiteral("The save is deleted.") : error);
        }, Qt::QueuedConnection);
    }

    static QString SaveLabel(const KnomiraSaveEntry& entry) {
        const QString slot = entry.slotName == "autosave" ? QStringLiteral("autosave") : QStringLiteral("save ") + entry.slotName;
        const QString when = entry.year ? QString(", %1 %2, year %3").arg(entry.season).arg(entry.day).arg(entry.year) : QString();
        return QString("%1: %2%3 (%4)").arg(entry.kingdomName, slot, when, entry.modifiedAt.toString("d MMM yyyy, HH:mm"));
    }

    // A held key moves the map evenly, as long as it is down.
    void PanWithHeldKeys() {
        const qint64 now = pollClock_.elapsed(), passed = qMin<qint64>(now - panMs_, 50);
        panMs_ = now;
        if (heldKeys_.isEmpty() || !worldViewActive_ || !worldRenderer_ || gameMenu_ || jobsOpen_ || squadsOpen_ || atlasOpen_) return;
        float x = 0, y = 0;
        for (int key : std::as_const(heldKeys_)) {
            const int chord = KnomiraInput::Profile::normalizeKey(key, 0);
            if (controls_.keyMatches("camera_up", chord) || key == Qt::Key_Up) y += 1;
            else if (controls_.keyMatches("camera_down", chord) || key == Qt::Key_Down) y -= 1;
            else if (controls_.keyMatches("camera_left", chord) || key == Qt::Key_Left) x += 1;
            else if (controls_.keyMatches("camera_right", chord) || key == Qt::Key_Right) x -= 1;
        }
        if (!x && !y) return;
        worldRenderer_->move(x * float(passed) * .9f, y * float(passed) * .9f);
        UpdateProbeRenderParams();
        RefreshWorldCameraStatus();
    }
    bool IsPanKey(int key) const {
        const int chord = KnomiraInput::Profile::normalizeKey(key, 0);
        return key == Qt::Key_Up || key == Qt::Key_Down || key == Qt::Key_Left || key == Qt::Key_Right || controls_.keyMatches("camera_up", chord) ||
               controls_.keyMatches("camera_down", chord) || controls_.keyMatches("camera_left", chord) || controls_.keyMatches("camera_right", chord);
    }
#endif

    void SelectFromClick(const Rml::String& id) {
#ifdef KNOMIRA_GAME_SHELL
#ifdef KNOMIRA_SHELL_WORLD_RENDERER
        if (showingEmbark_) {
            const auto selected = std::find(EmbarkButtonIds.begin(), EmbarkButtonIds.end(), std::string(id));
            if (selected != EmbarkButtonIds.end()) selectedButton_ = int(selected - EmbarkButtonIds.begin());
            return;
        }
#endif
        if (showingSettings_) {
            const auto selected = std::find(settingsButtonIds_.begin(), settingsButtonIds_.end(), std::string(id));
            if (selected != settingsButtonIds_.end()) {
                selectedButton_ = int(selected - settingsButtonIds_.begin());
                // Mouse already focuses the clicked element. Calling FocusSelected
                // here would auto-scroll while the click is still in progress.
            }
            return;
        }
        if (confirmingExit_) {
            if (id == "exit_cancel" || id == "exit_yes") {
                selectedButton_ = (id == "exit_yes") ? 1 : 0;
                FocusSelected();
            }
            return;
        }
        if (showingSaves_) {
#ifdef KNOMIRA_SHELL_WORLD_RENDERER
            if (id == "save_import") {
                selectedButton_ = int(saves_.size()) + 1;
                return;
            }
            if (id == "save_library") {
                selectedButton_ = int(saves_.size()) + 2;
                return;
            }
#endif
            if (id == "save_back") {
                selectedButton_ = int(saves_.size());
                FocusSelected();
                return;
            }
            if (id.rfind("save_entry_", 0) == 0) {
                const QString suffix = QString::fromStdString(id.substr(11));
                bool ok = false;
                const int position = suffix.toInt(&ok);
                if (ok && position >= 0 && position < saves_.size()) {
                    selectedButton_ = position;
                    FocusSelected();
                }
                return;
            }
        }
#endif
        for (size_t i = 0; i < MenuButtonIds.size(); ++i) {
            if (id == MenuButtonIds[i]) {
                selectedButton_ = int(i);
                FocusSelected();
                return;
            }
        }
    }

#ifdef KNOMIRA_GAME_SHELL
#ifdef KNOMIRA_SHELL_ENGINE_PROBE
#ifdef KNOMIRA_SHELL_WORLD_RENDERER
    void ShowHud(bool on) {
        for (const char* id : {"world_hud", "top_bar", "tile_card"})
            if (auto* part = document_ ? document_->GetElementById(id) : nullptr) part->SetProperty("display", on ? "block" : "none");
        if (!on && document_) if (auto* card = document_->GetElementById("step_card")) card->SetProperty("display", "none");
    }

    // The level to look from: over the trees in the open, the level itself underground.
    static int ViewLevelFor(const Position& at) {
        auto* game = Global::eventConnector ? Global::eventConnector->game() : nullptr;
        constexpr int Above = 6;
        if (!game || at.z + Above >= Global::dimZ) return at.z;
        for (int z = at.z + 1; z <= at.z + Above; ++z) {
            const auto& tile = game->w()->getTile(at.x, at.y, z);
            if (tile.floorType || tile.wallType) return at.z;
        }
        return at.z + Above;
    }

    void AttachWorldRenderer(const Position* requestedCenter) {
        // Only this opt-in Windows probe uses the original GL renderer.
        // GameManager is already attached to the marked disposable data root.
        if (!glContext_ || !glContext_->makeCurrent(this)) {
            SetStatus("The colony was made, but the graphics card did not answer. Restart the game.");
            return;
        }
        // The one game GLAD loader was initialized before RmlUi, on this
        // exact same QOpenGLContext. Never load or unload a second loader here.
        if (!worldRenderer_) {
            worldRenderer_ = std::make_unique<MainWindowRenderer>(this, glContext_.get());
            QObject::connect(worldRenderer_.get(), &MainWindowRenderer::redrawRequired,
                             this, [this] { requestUpdate(); });
            // The world renderer installs a GL debug callback on this shared
            // context. Restore the UI's previous callback if initialization
            // fails, before rendering the menu again.
            void* previousCallback = nullptr;
            void* previousUserParam = nullptr;
            glGetPointerv(GL_DEBUG_CALLBACK_FUNCTION, &previousCallback);
            glGetPointerv(GL_DEBUG_CALLBACK_USER_PARAM, &previousUserParam);
            const GLboolean debugEnabled = glIsEnabled(GL_DEBUG_OUTPUT);
            if (!worldRenderer_->initializeGL()) {
                // Failed initialization deleted its candidates before creating
                // any geometry. Disconnect the incomplete renderer immediately.
                worldRenderer_.reset();
                glDebugMessageCallback(reinterpret_cast<GLDEBUGPROC>(previousCallback), previousUserParam);
                if (debugEnabled) glEnable(GL_DEBUG_OUTPUT);
                else glDisable(GL_DEBUG_OUTPUT);
                // RmlUi composites onto the window framebuffer. Reestablish
                // the state it expects after the failed world initialization.
                glBindFramebuffer(GL_FRAMEBUFFER, glContext_->defaultFramebufferObject());
                glUseProgram(0);
                glBindVertexArray(0);
                glDisable(GL_SCISSOR_TEST);
                glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
                glContext_->doneCurrent();
                qWarning() << "World renderer initialization failed; returning to menu";
                SetStatus("The graphics card could not start the map. It needs OpenGL 4.3. See log.txt.");
                return;
            }
            if (!worldHudConnected_) {
                QObject::connect(Global::eventConnector->aggregatorSelection(),
                                 &AggregatorSelection::signalCursorPos, this,
                                 [this](const QString& position) {
                    if (!document_) return;
                    if (auto* cursor = document_->GetElementById("cursor_status")) {
                        const bool zoned = position.split(' ',Qt::SkipEmptyParts).size() == 3 && fields_.zone.contains(Position(position).toInt());
                        const auto at = position.split(' ',Qt::SkipEmptyParts);
                        cursor->SetInnerRML((at.size() == 3 ? "Pointing at " + (at[0] + ", " + at[1]).toStdString() + ". " + LevelName(at[2].toInt()) : std::string()) + (zoned ? ". Farm zone" : ""));
                    }
                }, Qt::QueuedConnection);
                QObject::connect(Global::eventConnector->aggregatorSelection(),
                                 &AggregatorSelection::signalSelectTile, this,
                                 [this](unsigned int tileId) {
                    if (!document_ || !worldViewActive_) return;
                    selectedFarmTile_ = tileId;
                    WorkshopMenu();
                    RefreshFarmCropStatus();
                    RefreshPastureStatus();
                    if (auto* game = Global::eventConnector->game(); game && tileId && !designationActive_) {
                        const Position at(tileId);
                        RefreshPile();
                        if (SelectedPile()) ShowTab("stock");
                        else if (const auto here = game->gm()->gnomesAtPosition(at); !here.isEmpty() && game->families()->person(here.first()->id())) { families_.person = here.first()->id(); ShowTab("people"); }
                        else if (game->wsm()->workshopAt(at)) { ShowTab("craft"); RefreshShops(); }
                        else if (game->fm()->getFarmAtPos(at) || game->fm()->getPastureAtPos(at)) ShowTab("farm");
                    }
                    if (auto* selection = document_->GetElementById("selection_status"))
                        selection->SetInnerRML("Selected: " + std::to_string(Position(tileId).x) + ", " + std::to_string(Position(tileId).y) + ". " + LevelName(Position(tileId).z));
                }, Qt::QueuedConnection);
                QObject::connect(Global::eventConnector->aggregatorTileInfo(),
                                 &AggregatorTileInfo::signalUpdateTileInfo, this,
                                 [this](const GuiTileInfo& info) {
                    if (!document_) return;
                    if (auto* details = document_->GetElementById("tile_info"))
                        details->SetInnerRML(FormatTileInfo(info));
                }, Qt::QueuedConnection);
                QObject::connect(Global::eventConnector, &EventConnector::signalEvent, this,
                                 [this](unsigned int id, const QString& title, const QString& text, bool, bool yesno) {
                    if (yesno) Ask({id, title, text + (Global::eventConnector->game() ? " " + FirstSteps::supplies(Global::eventConnector->game()) : QString()), "Welcome them", "Send them away"});
                    else if (!text.isEmpty()) Global::logger().log(LogType::COLONY, text, 0);
                }, Qt::QueuedConnection);
                worldHudConnected_ = true;
            }
        }
        const QSize pixels = size() * devicePixelRatio();
        worldRenderer_->resize(pixels.width(), pixels.height());
        // GameManager already emitted signalInitView() before this renderer
        // existed. Recover the real original camera state, as the legacy
        // MainWindow::onInitViewAfterLoad() does after New Game/Load Game.
        worldRenderer_->setMove(GameState::moveX, GameState::moveY);
        worldRenderer_->setScale(GameState::scale);
        worldRenderer_->setViewLevel(GameState::viewLevel);
        if (requestedCenter) {
            worldRenderer_->onCenterCameraPosition(*requestedCenter);
            // The original center callback updates renderer offsets only.
            // Persist them before a save can capture GameState's old view.
            worldRenderer_->setMove(worldRenderer_->moveX(), worldRenderer_->moveY());
            GameState::viewLevel = ViewLevelFor(*requestedCenter);
        }
        // GameManager signalled gameplay before the renderer existed.
        // First paint calls MainWindowRenderer::initWorld(), which already
        // emits fullDataRequired() after allocating the GPU tile buffer.
        // Do not request the entire map twice (expensive for large colonies).
        worldRenderer_->onSetInMenu(false);
        if (document_) {
            if (auto* menu = document_->GetElementById("screen"))
                menu->SetProperty("display", "none");
            if (auto* panel = document_->GetElementById("atlas_screen")) panel->SetProperty("display", "none");
            ShowHud(true);
        }
        worldViewActive_ = true;
        WorkshopMenu();
        RefreshAutoSnapshotButton();
        showingEmbark_ = false;
        RefreshPadHelp();
        RefreshSquadStatus();
        RefreshSimulationStatus();
        UpdateProbeRenderParams();
        RefreshWorldCameraStatus();
        glContext_->doneCurrent();
        requestUpdate();
        qInfo() << "Experimental original world render bridge enabled; GPU output NOT yet verified";
    }

    void QueueProbeSaveOperation(bool load) {
        if (worldIoPending_ || !worldViewActive_ || !engineProbe_) return;
        worldIoPending_ = true;
        QMetaObject::invokeMethod(this, [this, load] {
            worldIoPending_ = false;
            if (failed_ || !worldViewActive_ || !engineProbe_) return;
            QString error;
            if (!load) {
                const bool saved = engineProbe_->saveTestColony(&error);
                SetProbeIoStatus(saved ? QStringLiteral("Saved.") : error);
                SetGameMenuNote(saved ? QStringLiteral("Saved.") : error);
                return;
            }
            if (!engineProbe_->hasTestSave()) {
                SetProbeIoStatus(QStringLiteral("There is no save of this colony yet."));
                return;
            }
            // The renderer holds connections and GPU data for the old Game.
            // Release it before the engine destroys that Game during load.
            engineProbe_->setPaused(true);
            ReleaseWorldRenderer();
            if (!engineProbe_->loadTestColony(&error)) {
                if (document_) {
                    ShowHud(false);
                    if (auto* menu = document_->GetElementById("screen"))
                        menu->SetProperty("display", "flex");
                }
                SetStatusText(error);
                return;
            }
            AttachWorldRenderer(nullptr);
            if (worldViewActive_) {
                SetProbeIoStatus(QStringLiteral("Loaded. The game is paused."));
            } else if (document_) {
                ShowHud(false);
                if (auto* menu = document_->GetElementById("screen"))
                    menu->SetProperty("display", "flex");
            }
        }, Qt::QueuedConnection);
    }

    void QueueSaveAndReturnToMenu() {
        if (worldIoPending_ || !worldViewActive_ || !engineProbe_) return;
        worldIoPending_ = true;
        QMetaObject::invokeMethod(this, [this] {
            worldIoPending_ = false;
            if (failed_ || !worldViewActive_ || !engineProbe_) return;
            QString error;
            if (!engineProbe_->saveTestColony(&error)) {
                SetProbeIoStatus(error);
                return;
            }
            engineProbe_->setPaused(true);
            ReleaseWorldRenderer();
            if (!engineProbe_->endTestColony(&error)) {
                SetStatusText(error);
                return;
            }
            worldHudIndex_ = -1;
            if (document_) {
                ShowHud(false);
                if (auto* menu = document_->GetElementById("screen")) menu->SetProperty("display", "flex");
            }
            BackToMenu();
            SetStatus(PlayerBuild ? "The colony is saved." : "Colony saved for this session only. Export it to keep it.");
        }, Qt::QueuedConnection);
    }

    void RefreshAutoSnapshotButton() {
        if (document_)
            if (auto* button = document_->GetElementById("auto_snapshots"))
                button->SetInnerRML(autoSnapshots_.enabled() ? "Copies every five minutes ON" : "Copies every five minutes OFF");
    }

    void ToggleAutoSnapshots() {
        if (!worldViewActive_ || !engineProbe_ || worldIoPending_) return;
        if (autoSnapshots_.enabled()) {
            autoSnapshots_.disable();
            RefreshAutoSnapshotButton();
            SetProbeIoStatus(QStringLiteral("Automatic snapshots disabled."));
            return;
        }
        worldIoPending_ = true;
        const bool wasPaused = engineProbe_->paused();
        engineProbe_->setPaused(true);
        const QString folder = QFileDialog::getExistingDirectory(nullptr, QStringLiteral("Choose folder for automatic snapshots every five minutes"));
        if (!folder.isEmpty()) {
            autoSnapshots_.enable(folder, pollClock_.elapsed());
            RefreshAutoSnapshotButton();
            SetProbeIoStatus(QStringLiteral("Automatic snapshots enabled. A new archive is created every five minutes while running."));
        }
        engineProbe_->setPaused(wasPaused);
        worldIoPending_ = false;
        RefreshSimulationStatus();
    }

    void MaybeAutoSnapshot() {
        if (!worldViewActive_ || !engineProbe_ || worldIoPending_ || engineProbe_->paused() ||
            !autoSnapshots_.due(pollClock_.elapsed())) return;
        autoSnapshots_.scheduleNext(pollClock_.elapsed());
        worldIoPending_ = true;
        QMetaObject::invokeMethod(this, [this] {
            if (!worldViewActive_ || !engineProbe_ || !autoSnapshots_.enabled()) { worldIoPending_ = false; return; }
            QString error;
            const bool saved = engineProbe_->saveTestColony(&error);
            const QString archive = saved ? engineProbe_->exportSession(autoSnapshots_.folder(), &error) : QString();
            if (archive.isEmpty()) {
                autoSnapshots_.disable();
                RefreshAutoSnapshotButton();
                SetProbeIoStatus(QStringLiteral("Automatic snapshots stopped. %1").arg(error));
            } else SetProbeIoStatus(QStringLiteral("Automatic snapshot: %1").arg(QFileInfo(archive).fileName()));
            worldIoPending_ = false;
        }, Qt::QueuedConnection);
    }

    void QueueExportSession() {
        if (worldIoPending_ || !worldViewActive_ || !engineProbe_) return;
        worldIoPending_ = true;
        QMetaObject::invokeMethod(this, [this] {
            worldIoPending_ = false;
            if (failed_ || !worldViewActive_ || !engineProbe_) return;
            const bool wasPaused = engineProbe_->paused();
            engineProbe_->setPaused(true);
            const QString parent = QFileDialog::getExistingDirectory(nullptr, QStringLiteral("Choose a folder for a copy of this colony"));
            QString error;
            if (!parent.isEmpty()) {
                const bool saved = engineProbe_->saveTestColony(&error);
                const QString archive = saved ? engineProbe_->exportSession(parent, &error) : QString();
                SetProbeIoStatus(archive.isEmpty() ? error : QStringLiteral("Exported archive: %1").arg(QFileInfo(archive).fileName()));
            }
            engineProbe_->setPaused(wasPaused);
            RefreshSimulationStatus();
        }, Qt::QueuedConnection);
    }

    void QueueImportSession(bool browseFolder = false) {
        if (worldIoPending_ || worldViewActive_ || !engineProbe_) return;
        worldIoPending_ = true;
        QMetaObject::invokeMethod(this, [this, browseFolder] {
            worldIoPending_ = false;
            if (failed_ || worldViewActive_ || !engineProbe_ || engineProbe_->hasGame()) return;
            QString archive = QFileDialog::getExistingDirectory(nullptr, browseFolder
                ? QStringLiteral("Choose a folder containing Knomira sessions")
                : QStringLiteral("Choose a Knomira session archive"));
            if (archive.isEmpty()) return;
            if (browseFolder) {
                const QStringList archives = Knomira::SessionArchive::listArchives(archive);
                if (archives.isEmpty()) {
                    SetStatus("No Knomira session archives found in that folder.");
                    return;
                }
                QStringList names;
                for (const auto& path : archives) names.append(QFileInfo(path).fileName());
                bool accepted = false;
                const QString choice = QInputDialog::getItem(nullptr, QStringLiteral("Choose a session"),
                    QStringLiteral("Session archive"), names, 0, false, &accepted);
                const int index = names.indexOf(choice);
                if (!accepted || index < 0) return;
                archive = archives[index];
            }
            QString error;
            if (engineProbe_->importSession(archive, &error).isEmpty()) SetStatusText(error);
            else {
                ShowSaveBrowser();
                SetStatus("Session imported. Select its save to load it.");
            }
        }, Qt::QueuedConnection);
    }

    void QueueLoadFromBrowser(int index) {
        if (worldIoPending_ || worldViewActive_ || !engineProbe_ || engineProbe_->hasGame() ||
            index < 0 || index >= saves_.size()) return;
        QueueLoad(saves_[index].absolutePath);
    }

    void QueueContinue() {
        if (worldIoPending_ || worldViewActive_ || !engineProbe_ || engineProbe_->hasGame() || newest_.isEmpty()) return;
        QueueLoad(newest_);
    }

    void QueueLoad(const QString& slot) {
        worldIoPending_ = true;
        SetStatus("Loading the colony...");
        QMetaObject::invokeMethod(this, [this, slot] {
            worldIoPending_ = false;
            if (failed_ || worldViewActive_ || !engineProbe_ || engineProbe_->hasGame()) return;
            QString error;
            if (!engineProbe_->loadTestColonyFrom(slot, &error)) {
                SetStatusText(error);
                return;
            }
            BackToMenu();
            AttachWorldRenderer(nullptr);
            if (worldViewActive_) SetProbeIoStatus(QStringLiteral("Loaded. The game is paused."));
        }, Qt::QueuedConnection);
    }

    void SetProbeIoStatus(const QString& message) {
        if (document_) {
            if (auto* status = document_->GetElementById("world_io_status"))
                status->SetInnerRML(EscapeRmlText(message));
        }
        requestUpdate();
    }

    void QueueIsolatedColony() {
        // Finish RmlUi's click dispatch before starting the engine or touching
        // the shared GL context. Multiple clicks before delivery are ignored.
        if (startPending_) return;
        startPending_ = true;
        QMetaObject::invokeMethod(this, [this] {
            startPending_ = false;
            StartIsolatedColony();
        }, Qt::QueuedConnection);
    }

#ifdef KNOMIRA_SHELL_WORLD_RENDERER
    void ShowEmbarkSetup() {
        SetStatus("");
        if (!document_) return;
        showingEmbark_ = true;
        if (auto* menu = document_->GetElementById("menu_panel")) menu->SetProperty("display", "none");
        if (auto* panel = document_->GetElementById("atlas_screen")) panel->SetProperty("display", "block");
        if (atlas_.draft.isEmpty() || atlas_.draft.settled()) atlas_.make();
        RefreshAtlas();
        selectedButton_ = 0;
        FocusSelected();
    }

    void ChangeEmbarkOption(const std::string& id) {
        if (id == "embark_name") embarkNameIndex_ = (embarkNameIndex_ + 1) % int(EmbarkNames.size());
        else if (id == "embark_settlers") embarkSettlers_ = embarkSettlers_ == KnomiraShellEngineProbe::MaxSettlers ? 1 : embarkSettlers_ + 1;
        RefreshAtlas(false);
    }
#endif

#endif

    void StartIsolatedColony() {
        QString error;
#ifdef KNOMIRA_SHELL_WORLD_RENDERER
        if (engineProbe_ && engineProbe_->hasGame() && !worldViewActive_) {
            SetStatus("A colony is already running. Restart the game; see log.txt.");
            return;
        }
        // The original GameManager broadcasts its initial camera position
        // DURING New Game and then clears GameState::initialCameraTarget.
        // This renderer is constructed later (after the authorized dataPath
        // is set), so retain only the initial center position for replay.
        Position requestedCenter;
        bool hasRequestedCenter = false;
        QMetaObject::Connection centerCapture;
        if (engineProbe_ && Global::eventConnector) {
            centerCapture = QObject::connect(
                Global::eventConnector->aggregatorRenderer(),
                &AggregatorRenderer::signalCenterCamera, this,
                [&](const Position& position) {
                    requestedCenter = position;
                    hasRequestedCenter = true;
                });
        }
        // The colony gets a copy, so that a start that fails can be tried again.
        auto world = atlas_.draft;
        const auto colony = QString::fromLatin1(EmbarkNames[size_t(embarkNameIndex_)]);
        if (!world.isEmpty()) {
            if (!world.refusal(atlas_.x,atlas_.y).isEmpty()) return;   // the panel says why
            world.settle(atlas_.x,atlas_.y,colony);
        }
        // Another place is another map, in the same world.
        const auto seed = QString::number((quint64(atlas_.settings.seed) + quint64(qMax(0,atlas_.x)) * 1000003u + quint64(qMax(0,atlas_.y)) * 7919u) % 1000000000u);
        const bool started = engineProbe_ && engineProbe_->startNewGame(&error, colony, seed, embarkSettlers_, &world);
        if (centerCapture)
            QObject::disconnect(centerCapture);
        if (!started) {
#else
        if (!engineProbe_ || !engineProbe_->startNewGame(&error)) {
#endif
            BackToMenu();   // the message is below the menu
            SetStatusText(error);
            return;
        }
#ifdef KNOMIRA_SHELL_WORLD_RENDERER
        AttachWorldRenderer(hasRequestedCenter ? &requestedCenter : nullptr);
#else
        SetStatus("Original test colony created and paused in a disposable root. World rendering is NOT connected.");
#endif
    }
#endif

    void SetStatusText(const QString& plain) {
        const QByteArray utf8 = plain.toHtmlEscaped().toUtf8();
        SetStatus(utf8.constData());
    }

    // A compact, readable table inspired by category-based game keybind menus.
    // Only one category and one input device are shown at a time, so labels
    // and button targets are large enough for mouse and controller users.
    void ShowSettings() {
        if (!document_) return;
        showingSettings_ = true;
        confirmingExit_ = false;
        showingSaves_ = false;
        settingsCategory_ = 0;
        settingsGamepad_ = false;
        if (auto* menu = document_->GetElementById("menu_panel"))
            menu->SetProperty("display", "none");
        if (auto* saves = document_->GetElementById("save_browser"))
            saves->SetProperty("display", "none");
        if (auto* confirm = document_->GetElementById("exit_confirm"))
            confirm->SetProperty("display", "none");
        if (auto* settings = document_->GetElementById("settings_panel"))
            settings->SetProperty("display", "block");
        selectedButton_ = 0;
        RebuildSettings();
        FocusSelected();
        SetStatus("Click a binding once to edit it, or navigate with the controller. Menu and World inputs are active.");
    }

    QString SettingsGroup() const {
        static const char* groups[] = {"Menu", "World", "Panels (planned)", "System (planned)"};
        return QString::fromUtf8(groups[settingsCategory_]);
    }

    void ChangeSettingsView(const Rml::String& id) {
        const int previousCategory = settingsCategory_;
        const bool previousDevice = settingsGamepad_;
        if (id == "controls_tab_menu") settingsCategory_ = 0;
        else if (id == "controls_tab_world") settingsCategory_ = 1;
        else if (id == "controls_tab_panels") settingsCategory_ = 2;
        else if (id == "controls_tab_system") settingsCategory_ = 3;
        else if (id == "controls_device_keyboard") settingsGamepad_ = false;
        else if (id == "controls_device_xbox") settingsGamepad_ = true;
        else return;
        RebuildSettings();
        // New category/device should start at the first row, not inherit
        // a previous panel's scroll position.
        if (previousCategory != settingsCategory_ || previousDevice != settingsGamepad_) {
            if (auto* list = document_->GetElementById("bindings_list"))
                list->SetScrollTop(0.f);
        }
        SetStatus(settingsCategory_ <= 1
            ? "These controls take effect immediately. Select a key to change it."
            : "These controls are saved for the full game; gameplay actions are not connected yet.");
    }

    void RebuildSettings() {
        if (!document_) return;
        const std::string oldSelection = SelectedId();
        settingsButtonIds_.clear();
        for (const char* tab : {"controls_tab_menu", "controls_tab_world",
                                "controls_tab_panels", "controls_tab_system",
                                "controls_device_keyboard", "controls_device_xbox"})
            settingsButtonIds_.push_back(tab);

        if (auto* list = document_->GetElementById("bindings_list")) {
            std::string markup;
            const auto& actions = controls_.actions();
            for (int i = 0; i < actions.size(); ++i) {
                const auto& action = actions[i];
                if (action.group != SettingsGroup()) continue;

                markup += "<div class='binding-row'><div class='binding-info'>";
                markup += "<p class='binding-name'>" +
                    action.label.toHtmlEscaped().toUtf8().toStdString() + "</p>";
                markup += action.activeInShell
                    ? (settingsCategory_ == 0 ? "<p class='binding-detail'>ACTIVE IN MENU</p>" : "<p class='binding-detail'>ACTIVE IN COLONY</p>")
                    : "<p class='binding-planned'>AVAILABLE IN FUTURE GAMEPLAY</p>";
                markup += "</div>";

                for (int slot = 0; slot < 2; ++slot) {
                    const std::string id = std::string(settingsGamepad_ ? "control_p_" : "control_k_") +
                        std::to_string(i) + "_" + std::to_string(slot);
                    settingsButtonIds_.push_back(id);
                    const QString label = settingsGamepad_
                        ? KnomiraInput::Profile::padLabel(action.pads[slot])
                        : KnomiraInput::Profile::keyLabel(action.keys[slot]);
                    const bool unbound = settingsGamepad_ ? action.pads[slot].isEmpty() : action.keys[slot] == 0;
                    // The assignment is visible as a separate, high-contrast
                    // readout rather than relying on a button caption. The
                    // button always says Change and remains the click target.
                    // After FinishCapture(), RebuildSettings() refreshes both
                    // this readout and the active action's input behavior.
                    const QString shown = unbound ? QStringLiteral("Not assigned") : label;
                    markup += "<div class='binding-slot' id='binding_slot_" + id + "'>";
                    markup += "<p class='binding-value";
                    if (unbound) markup += " unbound";
                    markup += "'>" + shown.toHtmlEscaped().toUtf8().toStdString() + "</p>";
                    markup += "<button class='bind-button' id='" + id + "'>";
                    markup += "Change";
                    markup += "</button></div>";
                }
                markup += "</div>";
            }
            list->SetInnerRML(markup);
            for (const auto& id : settingsButtonIds_) {
                // The first six buttons are statically authored and attached
                // once in Initialise. Only generated fields need listeners.
                if (id.rfind("control_", 0) != 0) continue;
                if (auto* button = document_->GetElementById(id)) {
                    // Mouse input is resolved directly in mousePressEvent,
                    // before RmlUi moves focus or scrolls the list.
                    button->AddEventListener("click", &events_); // Xbox/keyboard Click()
                }
            }
        }

        for (int i = 0; i < 4; ++i) {
            static const char* categoryIds[] = {
                "controls_tab_menu", "controls_tab_world", "controls_tab_panels", "controls_tab_system"
            };
            if (auto* button = document_->GetElementById(categoryIds[i]))
                button->SetClass("tab-selected", i == settingsCategory_);
        }
        if (auto* button = document_->GetElementById("controls_device_keyboard"))
            button->SetClass("tab-selected", !settingsGamepad_);
        if (auto* button = document_->GetElementById("controls_device_xbox"))
            button->SetClass("tab-selected", settingsGamepad_);

        if (auto* tip = document_->GetElementById("controls_tip")) {
            const QString message = settingsCategory_ == 0
                ? QStringLiteral("Menu: changes work immediately. Click Primary or Alternate, then press the new input.")
                : QStringLiteral("Planned gameplay action: the assignment saves now and activates when the engine is connected.");
            tip->SetInnerRML(message.toHtmlEscaped().toUtf8().toStdString());
        }
        settingsButtonIds_.push_back("controls_reset");
        settingsButtonIds_.push_back("controls_back");
        auto old = std::find(settingsButtonIds_.begin(), settingsButtonIds_.end(), oldSelection);
        selectedButton_ = old == settingsButtonIds_.end() ? 0 : int(old - settingsButtonIds_.begin());
        requestUpdate();
        // Do NOT call FocusSelected() here. Forcing ScrollIntoView while a mouse
        // button is held moves the target between down/up and loses its click.
        // Keyboard/Xbox navigation calls FocusSelected() independently.
    }

    bool IsCapturing() const { return captureAction_ >= 0; }

    void BeginCapture(const Rml::String& id) {
        if (!showingSettings_ || captureAction_ >= 0) return;
        const QStringList parts = QString::fromStdString(id).split('_');
        if (parts.size() != 4 || parts[0] != "control") return;
        bool indexOk = false, slotOk = false;
        const int index = parts[2].toInt(&indexOk);
        const int slot = parts[3].toInt(&slotOk);
        if (!indexOk || !slotOk || slot < 0 || slot > 1 ||
            index < 0 || index >= controls_.actions().size()) return;
        if (parts[1] != "k" && parts[1] != "p") return;
        captureAction_ = index;
        captureSlot_ = slot;
        captureController_ = (parts[1] == "p");
        pendingScrollToFocus_ = false; // Do not move the clicked binding.
        const auto& action = controls_.actions()[index];
        const QString current = captureController_
            ? KnomiraInput::Profile::padLabel(action.pads[slot])
            : KnomiraInput::Profile::keyLabel(action.keys[slot]);
        const QString device = captureController_ ? "Xbox controller" : "keyboard";
        if (auto* title = document_->GetElementById("capture_action_name"))
            title->SetInnerRML(action.label.toHtmlEscaped().toUtf8().toStdString());
        if (auto* previous = document_->GetElementById("capture_current")) {
            const QString caption = QStringLiteral("%1 / %2 binding: %3")
                .arg(device, slot == 0 ? QStringLiteral("Primary") : QStringLiteral("Alternate"), current);
            previous->SetInnerRML(caption.toHtmlEscaped().toUtf8().toStdString());
        }
        if (auto* prompt = document_->GetElementById("capture_prompt")) {
            const QString caption = captureController_
                ? QStringLiteral("Press the Xbox button, trigger or stick direction you want to use.")
                : QStringLiteral("Press the key or combination you want to use.");
            prompt->SetInnerRML(caption.toHtmlEscaped().toUtf8().toStdString());
        }
        if (auto* error = document_->GetElementById("capture_error"))
            error->SetInnerRML("");
        if (auto* modal = document_->GetElementById("binding_capture"))
            modal->SetProperty("display", "block");
        SetStatus("Listening for a new input. Escape or Cancel Change keeps the old binding.");
        requestUpdate();
    }

    void ReportCaptureError(const QString& reason) {
        const QByteArray escaped = reason.toHtmlEscaped().toUtf8();
        if (auto* warning = document_->GetElementById("capture_error"))
            warning->SetInnerRML(escaped.constData());
        SetStatusText(reason);
    }

    void CancelCapture() {
        captureAction_ = -1;
        captureSlot_ = -1;
        captureController_ = false;
        if (document_) {
            if (auto* panel = document_->GetElementById("binding_capture"))
                panel->SetProperty("display", "none");
        }
        FocusSelected();
        SetStatus("Binding capture cancelled. Choose another input or return to menu.");
    }

    void ApplyCapturedKey(int code) {
        if (captureAction_ < 0 || captureController_) return;
        QString issue;
        if (!controls_.bindKey(captureAction_, captureSlot_, code, &issue)) {
            ReportCaptureError("That keyboard shortcut cannot be used: " + issue);
            return;
        }
        FinishCapture();
    }

    void ApplyCapturedPad(const QString& token) {
        if (captureAction_ < 0 || !captureController_) return;
        QString issue;
        if (!controls_.bindPad(captureAction_, captureSlot_, token, &issue)) {
            ReportCaptureError("That controller input cannot be used: " + issue);
            return;
        }
        FinishCapture();
    }

    void ClearCapture() {
        if (captureAction_ < 0) return;
        if (captureController_) ApplyCapturedPad(QString());
        else ApplyCapturedKey(0);
    }

    void FinishCapture() {
        const auto& action = controls_.actions()[captureAction_];
        const QString actionLabel = action.label;
        const QString device = captureController_ ? QStringLiteral("Xbox") : QStringLiteral("Keyboard");
        const QString slot = captureSlot_ == 0 ? QStringLiteral("Primary") : QStringLiteral("Alternate");
        const QString assignment = captureController_
            ? (action.pads[captureSlot_].isEmpty() ? QStringLiteral("Not assigned")
                                                   : KnomiraInput::Profile::padLabel(action.pads[captureSlot_]))
            : (action.keys[captureSlot_] == 0 ? QStringLiteral("Not assigned")
                                               : KnomiraInput::Profile::keyLabel(action.keys[captureSlot_]));
        captureAction_ = -1;
        captureSlot_ = -1;
        captureController_ = false;
        if (auto* panel = document_->GetElementById("binding_capture"))
            panel->SetProperty("display", "none");
        QString error;
        if (!controls_.save(&error))
            SetStatusText("Changed " + actionLabel + " / " + device + " / " + slot +
                          " to " + assignment + ", but saving failed: " + error);
        else
            SetStatusText("Saved " + actionLabel + " / " + device + " / " + slot +
                          ": " + assignment + ". The value is now shown in the table.");
        RebuildSettings();
        FocusSelected(); // Only after capture completes, not during mouse-down.
    }

    void ResetControls() {
        controls_.resetDefaults();
        QString error;
        if (!controls_.save(&error))
            SetStatusText("Default controls restored in memory, but saving failed: " + error);
        else
            SetStatus("All controls restored to defaults and saved.");
        RebuildSettings();
    }

    void OpenExitConfirm() {
        if (!document_) return;
        confirmingExit_ = true;
        showingSaves_ = false;
        showingSettings_ = false;
        if (auto* main = document_->GetElementById("menu_panel"))
            main->SetProperty("display", "none");
        if (auto* browser = document_->GetElementById("save_browser"))
            browser->SetProperty("display", "none");
        if (auto* settings = document_->GetElementById("settings_panel"))
            settings->SetProperty("display", "none");
        if (auto* confirm = document_->GetElementById("exit_confirm"))
            confirm->SetProperty("display", "block");
        selectedButton_ = 0; // Always default to Cancel, including gamepad A.
        FocusSelected();
        SetStatus("Leave the game?");
    }

    void ShowSaveBrowser() {
#ifdef KNOMIRA_SHELL_ENGINE_PROBE
        // The probe must not even browse the player's real save directories.
        saves_ = engineProbe_ && !engineProbe_->saveRoot().isEmpty()
            ? findIngnomiaSavesInRoot(engineProbe_->saveRoot())
            : QVector<KnomiraSaveEntry>();
#else
        saves_ = findIngnomiaSaves();
#endif
        showingSaves_ = true;
        confirmingExit_ = false;
        showingSettings_ = false;
        if (auto* main = document_->GetElementById("menu_panel"))
            main->SetProperty("display", "none");
        if (auto* browser = document_->GetElementById("save_browser"))
            browser->SetProperty("display", "block");
#ifdef KNOMIRA_SHELL_WORLD_RENDERER
        if (auto* import = document_->GetElementById("save_import")) import->SetProperty("display", "block");
        if (auto* library = document_->GetElementById("save_library")) library->SetProperty("display", "block");
#endif
        if (auto* list = document_->GetElementById("save_list")) {
            std::string markup;
            if (saves_.isEmpty()) {
#ifdef KNOMIRA_SHELL_ENGINE_PROBE
                markup = "<p>No saved colonies yet.</p>";
#else
                markup = "<p>No Ingnomia saves found in Documents/My Games/Ingnomia/save.</p>";
#endif
            }
            for (int i = 0; i < saves_.size(); ++i) {
                const auto& entry = saves_[i];
#ifdef KNOMIRA_SHELL_WORLD_RENDERER
                markup += "<div class='save_row'><button class='save_load' id='save_entry_" + std::to_string(i) + "'>" + EscapeRmlText(SaveLabel(entry)) +
                    "</button><button class='save_delete' id='save_delete_" + std::to_string(i) + "'>Delete</button></div>";
                continue;
#endif
                const QString text = (entry.kingdomName + " / " + entry.slotName
                    + " (" + entry.version + ")").toHtmlEscaped();
                markup += "<button id='save_entry_" + std::to_string(i) + "'>"
                    + text.toUtf8().toStdString() + "</button>";
            }
            list->SetInnerRML(markup);
            for (int i = 0; i < saves_.size(); ++i) {
                const std::string id = "save_entry_" + std::to_string(i);
                if (auto* button = document_->GetElementById(id))
                    button->AddEventListener("click", &events_);
                if (auto* button = document_->GetElementById("save_delete_" + std::to_string(i)))
                    button->AddEventListener("click", &events_);
            }
        }
#ifdef KNOMIRA_SHELL_WORLD_RENDERER
        deleteArmed_ = -1;
#endif
        selectedButton_ = 0;
        FocusSelected();
#ifdef KNOMIRA_SHELL_WORLD_RENDERER
        SetStatus("Choose a save to load. Delete removes one.");
#else
        SetStatus("Read-only save browser. Selecting a save shows its details.");
#endif
    }

    void ShowSaveDetail(int index) {
        if (index < 0 || index >= saves_.size()) return;
        const auto& entry = saves_[index];
        const QString info = "Selected: " + entry.kingdomName + " / " + entry.slotName
            + " | Version: " + entry.version + " | Path: " + entry.absolutePath
            + " | Read-only preview; game engine not connected.";
        const QByteArray escaped = info.toHtmlEscaped().toUtf8();
        SetStatus(escaped.constData());
    }
#endif

protected:
    void closeEvent(QCloseEvent* event) override {
        // RmlUi must be shut down before Qt disposes the native surface; the
        // destructor may no longer be able to make its GL context current.
#ifdef KNOMIRA_PLAYER
        // Whatever way the window closes, the colony is on disk before it goes.
        if (worldViewActive_ && engineProbe_ && engineProbe_->hasGame() && !worldIoPending_) {
            QString error;
            engineProbe_->setPaused(true);
            if (!engineProbe_->saveTestColony(&error, true) &&
                QMessageBox::warning(nullptr, QStringLiteral("Knomira"), error + QStringLiteral("\n\nLeave anyway? What happened since the last save is lost."),
                                     QMessageBox::Yes | QMessageBox::No, QMessageBox::No) != QMessageBox::Yes) {
                event->ignore();
                return;
            }
        }
#endif
        timer_.stop();
        failed_ = true;
#ifdef KNOMIRA_SHELL_WORLD_RENDERER
        // Stop live simulation before releasing its renderer and HUD.
        if (engineProbe_ && engineProbe_->hasGame())
            engineProbe_->setPaused(true);
        ReleaseWorldRenderer();
#endif
        ReleaseRml();
        QWindow::closeEvent(event);
    }
    void exposeEvent(QExposeEvent* event) override {
        QWindow::exposeEvent(event);
        if (isExposed()) requestUpdate();
    }

    void resizeEvent(QResizeEvent* event) override {
        QWindow::resizeEvent(event);
        ResizeUi();
#ifdef KNOMIRA_SHELL_WORLD_RENDERER
        if (worldRenderer_) {
            const QSize pixels = size() * devicePixelRatio();
            if (pixels.width() > 0 && pixels.height() > 0)
                worldRenderer_->resize(pixels.width(), pixels.height());
        }
        UpdateProbeRenderParams();
#endif
        requestUpdate();
    }

    bool event(QEvent* event) override {
        if (event->type() == QEvent::UpdateRequest) {
            Render();
            return true;
        }
        return QWindow::event(event);
    }

    void mouseMoveEvent(QMouseEvent* event) override {
#ifdef KNOMIRA_SHELL_WORLD_RENDERER
        if (worldViewActive_ && worldPointerPressed_ && worldRenderer_) {
            if (!worldPanning_ && (event->position() - worldPressPosition_).manhattanLength() >= 5.0)
                worldPanning_ = true;
            if (worldPanning_) {
                const QPointF delta = (event->position() - lastWorldPanPosition_) * devicePixelRatio();
                worldRenderer_->move(float(delta.x()), float(delta.y()));
                lastWorldPanPosition_ = event->position();
                UpdateProbeRenderParams();
                RefreshWorldCameraStatus();
                requestUpdate();
                event->accept();
                return;
            }
        }
        if (worldViewActive_ && !IsWorldHudPointer(Rml::Vector2f(
                float(std::lround(event->position().x() * devicePixelRatio())),
                float(std::lround(event->position().y() * devicePixelRatio()))))) {
            lastWorldPointerPosition_ = event->position();
            hasWorldPointerPosition_ = true;
            UpdateProbeMouse(event->position(), event->modifiers());
        }
        if (squadsOpen_ && context_) {
            int r = 0, c = 0;
            const bool over = SquadsTarget(event->position(),r,c) && SquadGrid::Usable(grid_.At(r,c));
            if (over != squadsHover_ || (over && (r != squadsHoverRow_ || c != squadsHoverCol_))) {
                squadsHover_ = over; squadsHoverRow_ = r; squadsHoverCol_ = c;
                if (over) squadsMessage_.clear();
                RefreshSquads();
            }
        }
        if (jobsOpen_ && context_) {
            const auto target = JobsTarget(event->position());
            if (target.kind != jobsHover_.kind || target.row != jobsHover_.row || target.col != jobsHover_.col) {
                jobsHover_ = target;
                RefreshJobs();
            }
        }
#endif
        if (context_) {
            const double scale = devicePixelRatio();
            context_->ProcessMouseMove(
                int(std::lround(event->position().x() * scale)),
                int(std::lround(event->position().y() * scale)),
                Modifiers(event->modifiers()));
        }
        requestUpdate();
    }

    void mousePressEvent(QMouseEvent* event) override {
#ifdef KNOMIRA_GAME_SHELL
        pendingScrollToFocus_ = false; // Never auto-scroll under a mouse click.
#endif
#ifdef KNOMIRA_SHELL_WORLD_RENDERER
        if ((atlasOpen_ || showingEmbark_) && document_ && event->button() == Qt::LeftButton) {
            const float scale = float(devicePixelRatio());
            int x = 0, y = 0;
            auto* map = WorldMap::From(document_->GetElementById("atlas_map"));
            if (map && map->Cell({float(event->position().x()) * scale,float(event->position().y()) * scale},x,y)) {
                AtlasPick(x,y);
                event->accept();
                return;
            }
        }
        if (squadsOpen_ && context_ && (event->button() == Qt::LeftButton || event->button() == Qt::RightButton)) {
            int r = 0, c = 0;
            if (SquadsTarget(event->position(),r,c) && SquadGrid::Usable(grid_.At(r,c))) {
                grid_.row = r; grid_.col = c;
                squadsHover_ = true; squadsHoverRow_ = r; squadsHoverCol_ = c;
                const int step = event->button() == Qt::LeftButton ? 1 : -1;
                QMetaObject::invokeMethod(this, [this, step] { ApplySquads(step); }, Qt::QueuedConnection);
                event->accept();
                return;
            }
        }
        if (jobsOpen_ && context_ && (event->button() == Qt::LeftButton || event->button() == Qt::RightButton)) {
            const auto target = JobsTarget(event->position());
            if (target.kind != JobsGrid::Target::None) {
                jobs_.Place(target);
                jobsHover_ = target;
                ApplyJobs(target,event->button() == Qt::LeftButton ? 1 : -1);
                event->accept();
                return;
            }
        }
        if (worldViewActive_ && event->button() == Qt::LeftButton) {
            worldHudIndex_ = -1;
            pendingWorldScroll_ = false;
        }
        if (worldViewActive_ && (event->button() == Qt::LeftButton || event->button() == Qt::RightButton) && context_) {
            const double scale = devicePixelRatio();
            const Rml::Vector2f pointer{
                float(std::lround(event->position().x() * scale)),
                float(std::lround(event->position().y() * scale))};
            if (!IsWorldHudPointer(pointer)) {
                if (event->button() == Qt::RightButton && designationActive_ && Global::sel) {
                    UpdateProbeMouse(event->position(), event->modifiers());
                    QMetaObject::invokeMethod(this, [this] {
                        if (!worldViewActive_ || !Global::sel || !Global::eventConnector) return;
                        Global::eventConnector->aggregatorSelection()->onRightClick();
                        if (!Global::sel->hasAction()) designationActive_ = false;
                        RefreshDesignationMode();
                    }, Qt::QueuedConnection);
                    event->accept();
                    requestUpdate();
                    return;
                }
                if (event->button() == Qt::RightButton && Global::sel && !Global::sel->hasAction() &&
                    Global::eventConnector) {
                    selectedFarmTile_ = 0;
                    WorkshopMenu();
                    RefreshFarmCropStatus();
                    RefreshPastureStatus();
                    UpdateProbeMouse(event->position(), event->modifiers());
                    QMetaObject::invokeMethod(Global::eventConnector->aggregatorSelection(), "onRightClick",
                                              Qt::QueuedConnection);
                    if (document_) {
                        if (auto* selected = document_->GetElementById("selection_status"))
                            selected->SetInnerRML("");
                        if (auto* details = document_->GetElementById("tile_info"))
                            details->SetInnerRML("");
                    }
                    event->accept();
                    requestUpdate();
                    return;
                }
                worldPointerPressed_ = event->button() == Qt::LeftButton;
                worldPanning_ = false;
                worldPressPosition_ = event->position();
                lastWorldPanPosition_ = event->position();
                event->accept();
                return;
            }
        }
#endif
        if (context_) {
            const double scale = devicePixelRatio();
#ifdef KNOMIRA_GAME_SHELL
            // RmlUi normally focuses (and can scroll) an element before its
            // mousedown event is delivered. A number of controls can therefore
            // move out from under the pointer before their click fires.
            //
            // A direct left-click on a binding value OR its Change button
            // should always open the intended capture dialog. Resolve the
            // hovered target first, without relying on RmlUi's focus/click
            // event dispatch. Keep other menu buttons using normal RmlUi.
            if (event->button() == Qt::LeftButton && showingSettings_ &&
                captureAction_ < 0) {
                // Render() already refreshes the RmlUi layout every frame
                // with the GL context current. Do not invoke Update() from
                // input handling without a current GL context.
                const Rml::Vector2f pointer{
                    float(std::lround(event->position().x() * scale)),
                    float(std::lround(event->position().y() * scale))};
                // Use RmlUi's direct geometry hit-test, not its mouse hover
                // events. Those can change focus and initiate scrolling.
                const std::string binding = KnomiraInput::FindBindingIdAtHover(
                    context_->GetElementAtPoint(pointer));
                if (!binding.empty()) {
                    SelectFromClick(binding);
                    BeginCapture(binding);
                    swallowBindingMouseRelease_ = true;
                    event->accept();
                    requestUpdate();
                    return; // Do not trigger RmlUi mouse focus/auto-scroll.
                }
            }
#endif
            context_->ProcessMouseMove(
                int(std::lround(event->position().x() * scale)),
                int(std::lround(event->position().y() * scale)),
                Modifiers(event->modifiers()));
            const int button = MouseButton(event->button());
            if (button >= 0)
                context_->ProcessMouseButtonDown(button, Modifiers(event->modifiers()));
        }
        requestUpdate();
    }

    void mouseReleaseEvent(QMouseEvent* event) override {
#ifdef KNOMIRA_SHELL_WORLD_RENDERER
        if (worldViewActive_ && worldPanning_ && event->button() == Qt::LeftButton) {
            worldPanning_ = false;
            worldPointerPressed_ = false;
            event->accept();
            requestUpdate();
            return;
        }
        if (worldViewActive_ && worldPointerPressed_ && event->button() == Qt::LeftButton) {
            worldPointerPressed_ = false;
            if (!worldPanning_) {
                const bool miningPreview = Global::sel && Global::sel->action() == "Mine" && !designationActive_;
                const bool order = Global::sel && designationActive_ &&
                    (isWorldProbeDesignation(Global::sel->action()) || BuildMenu::known(Global::sel->action()));
                const QString orderAction = order ? Global::sel->action() : QString();
                if (Global::sel && !Global::sel->hasAction() &&
                    qEnvironmentVariable("KNOMIRA_PROBE_FRAME_CHECK") == "1") {
                    frameChecked_ = false;
                    frameCountdown_ = 30;
                }
                const int jobsBefore = miningPreview && engineProbe_ ? engineProbe_->jobCount() : -1;
                UpdateProbeMouse(event->position(), event->modifiers());
                if (miningPreview) {
                    const int jobsAfter = engineProbe_ ? engineProbe_->jobCount() : -1;
                    qInfo() << "Mining preview job count at click:" << jobsBefore << "->" << jobsAfter;
                    if (document_ && jobsBefore >= 0 && jobsAfter >= 0) {
                        if (auto* status = document_->GetElementById("action_status"))
                            status->SetInnerRML("Mining preview | Jobs at click: " +
                                std::to_string(jobsBefore) + " -> " + std::to_string(jobsAfter));
                    }
                }
                if (!order && (Global::sel && !Global::sel->hasAction()))
                    QMetaObject::invokeMethod(Global::eventConnector->aggregatorSelection(), "onLeftClick",
                        Qt::QueuedConnection,
                        Q_ARG(bool, bool(event->modifiers() & Qt::ShiftModifier)),
                        Q_ARG(bool, bool(event->modifiers() & Qt::ControlModifier)));
                if (order) {
                    // Process the queued mouse position before validating the anchor.
                    const bool shift = bool(event->modifiers() & Qt::ShiftModifier);
                    const bool ctrl = bool(event->modifiers() & Qt::ControlModifier);
                    QMetaObject::invokeMethod(this, [this, shift, ctrl, orderAction] {
                        if (!worldViewActive_ || !engineProbe_ || !document_ || !Global::sel ||
                            !Global::eventConnector || !designationActive_ || Global::sel->action() != orderAction) return;
                        auto* status = document_->GetElementById("action_status");
                        const auto& selection = Global::sel->getSelection();
                        if (!Global::sel->hasFirstClick() &&
                            (selection.isEmpty() || !selection.first().second)) {
                            if (status) status->SetInnerRML(build_.active() && orderAction != "Mine" ? EscapeRmlText(build_.entry().name + " is not possible here.") : orderAction == "Mine"
                                ? "Cannot mine this tile. Select a mineable wall."
                                : orderAction == "FellTree" ? "Cannot fell this tile. Select a tree."
                                : orderAction == "CreateFarm" ? "Cannot create a farm here. Select walkable soil."
                                : orderAction == "BuildItem" ? "Select a clear floor tile for the bed." :
                                orderAction == "CreateDorm" ? "Select clear floor for the dorm." :
                                orderAction == "CreateRoom" ? "Cannot create a room here. Select clear floor."
                                : orderAction == "BuildFloor" ? "Cannot build here. Select a clear floor location."
                                : orderAction == "BuildWall" ? "Cannot build a wall here. Select clear floor."
                                : orderAction == "CreatePasture" ? "Cannot create a pasture here. Select walkable soil."
                                : orderAction == "BuildWorkshop" ? "Cannot build a workshop here. Select clear floor."
                                : "Cannot create a stockpile here. Select walkable floor.");
                            return;
                        }
                        if (drawingPlace_ && Global::sel->hasFirstClick()) {
                            QList<Position> tiles;
                            for (const auto& tile : selection) if (tile.second) tiles.append(tile.first);
                            auto* game = Global::eventConnector->game();
                            const auto id = game->mil()->addPlace(tiles, drawingPlace_ == 2);
                            const auto* place = game->mil()->place(id);
                            // Send the selected settler's squad there right away.
                            const auto* squad = board_.squad ? game->mil()->squad(board_.squad) : nullptr;
                            if (place && squad) game->mil()->setDuty(squad->id, {place->patrol ? SquadDuty::PATROL : SquadDuty::DEFEND, id}, false);
                            Global::sel->clear();
                            designationActive_ = false;
                            RefreshDesignationMode();
                            if (status && place) status->SetInnerRML(EscapeRmlText(place->name() + (squad ? " drawn. " + squad->name + " goes there." : " drawn. Choose it as a squad's duty.")));
                            historyRefresh_ = 0;
                            ColonyHistory();
                            return;
                        }
                        if (drawingMine_ && Global::sel->hasFirstClick()) {
                            QList<Position> tiles;
                            for (const auto& tile : selection) if (tile.second) tiles.append(tile.first);
                            mines_.addZone(tiles);
                            Global::sel->clear();
                            designationActive_ = false;
                            RefreshDesignationMode();
                            if (status) status->SetInnerRML(tiles.isEmpty() ? "There is no rock to mine there." : "Mining reserve drawn. It is mined when something needs stone or ore.");
                            historyRefresh_ = 0;
                            ColonyHistory();
                            return;
                        }
                        if (drawingZone_ && Global::sel->hasFirstClick()) {
                            QList<Position> tiles;
                            for (const auto& tile : selection) if (tile.second) tiles.append(tile.first);
                            fields_.addZone(tiles);
                            Global::sel->clear();
                            designationActive_ = false;
                            RefreshDesignationMode();
                            if (status) status->SetInnerRML("Farm zone drawn. The colony plants it when food runs short.");
                            historyRefresh_ = 0;
                            ColonyHistory();
                            return;
                        }
                        const int before = engineProbe_->jobCount();
                        Position farmCandidate;
                        bool haveFarmCandidate = false;
                        auto* game = Global::eventConnector->game();
                        const int farmsBefore = game ? game->fm()->countFarms() : 0;
                        const Position stockpileSpot = selection.isEmpty() ? Position() : selection.first().first;
                        const auto stockpilesBefore = game && orderAction == "CreateStockpile"
                            ? game->spm()->allStockpiles() : QList<unsigned int>();
                        if (orderAction == "CreateFarm" && Global::sel->hasFirstClick()) {
                            for (const auto& tile : selection) {
                                if (tile.second) {
                                    farmCandidate = tile.first;
                                    haveFarmCandidate = true;
                                    break;
                                }
                            }
                        }
                        Global::eventConnector->aggregatorSelection()->onLeftClick(shift, ctrl);
                        if (game && orderAction == "CreateStockpile") {
                            for (const auto id : game->spm()->allStockpiles()) {
                                if (!stockpilesBefore.contains(id)) {
                                    if (auto* stockpile = game->spm()->getStockpile(id)) {
                                        // It takes everything. What it takes can be changed on the Stock tab.
                                        configureNewShellStockpile(*stockpile, *game->inv());
                                        selectedFarmTile_ = stockpileSpot.toInt();
                                        ShowTab("stock");
                                        RefreshPile();
                                    }
                                }
                            }
                        }
                        if (haveFarmCandidate && game && game->fm()->countFarms() > farmsBefore) {
                            if (auto* farm = game->fm()->getFarmAtPos(farmCandidate)) farm->setPlantType("Wheat");
                        }
                        if (!status) return;
                        if (Global::sel->hasFirstClick()) {
                            status->SetInnerRML("Now click the opposite corner. Right-click cancels.");
                        } else {
                            const int added = engineProbe_->jobCount() - before;
                            RefreshBuildMenu();
                            // Areas are marked one at a time, so the next click does not start another.
                            const bool area = orderAction.startsWith("Create");
                            const QString name = build_.active() ? build_.entry().name : QString("That");
                            status->SetInnerRML(EscapeRmlText(name + (added > 0 ? QString(": %1 new %2. Your settlers will get to it. Right-click stops.").arg(added).arg(added == 1 ? "order" : "orders")
                                : area ? QString(" is marked.") : QString(" is not possible there."))));
                            if (area) {
                                const auto done = status->GetInnerRML();
                                Global::sel->clear();
                                designationActive_ = false;
                                RefreshDesignationMode();
                                status->SetInnerRML(done);
                            }
                        }
                    }, Qt::QueuedConnection);
                }
            }
            event->accept();
            requestUpdate();
            return;
        }
#endif
#ifdef KNOMIRA_GAME_SHELL
        if (event->button() == Qt::LeftButton && swallowBindingMouseRelease_) {
            // The corresponding down was handled directly. Do not forward an
            // orphaned up to the new capture dialog (Clear/Cancel buttons).
            swallowBindingMouseRelease_ = false;
            event->accept();
            requestUpdate();
            return;
        }
#endif
        if (context_) {
            // RmlUi's click requires down/up over the same element. Update
            // cursor coordinates even when Qt did not emit a move in between.
            const double scale = devicePixelRatio();
            context_->ProcessMouseMove(
                int(std::lround(event->position().x() * scale)),
                int(std::lround(event->position().y() * scale)),
                Modifiers(event->modifiers()));
            const int button = MouseButton(event->button());
            if (button >= 0)
                context_->ProcessMouseButtonUp(button, Modifiers(event->modifiers()));
        }
        requestUpdate();
    }

    void wheelEvent(QWheelEvent* event) override {
#ifdef KNOMIRA_SHELL_WORLD_RENDERER
        if (worldViewActive_ && worldRenderer_) {
            const QPointF position = event->position() * devicePixelRatio();
            const int delta = event->angleDelta().y() != 0
                ? event->angleDelta().y() : event->pixelDelta().y();
            if (IsWorldHudPointer(Rml::Vector2f(float(position.x()), float(position.y())))) {
                context_->ProcessMouseWheel(
                    Rml::Vector2f(0.f, -float(delta) / 120.f),
                    Modifiers(event->modifiers()));
            } else {
                if (delta != 0) {
                    // Match the original game's default wheel convention:
                    // Ctrl+wheel zooms; wheel alone changes the visible floor.
                    if (event->modifiers() & Qt::ControlModifier) {
                        worldRenderer_->scale(std::pow(1.002f, float(delta)));
                        UpdateProbeRenderParams();
                    } else {
                        const int level = qBound(0, GameState::viewLevel + (delta > 0 ? 1 : -1),
                                                 qMax(0, Global::dimZ - 1));
                        if (level != GameState::viewLevel) {
                            GameState::viewLevel = level;
                            worldRenderer_->onRenderParamsChanged();
                            UpdateProbeRenderParams();
                        }
                    }
                }
            }
            RefreshWorldCameraStatus();
            requestUpdate();
            event->accept();
            return;
        }
#endif
        if (context_) {
            const QPoint delta = event->angleDelta();
            context_->ProcessMouseWheel(
                Rml::Vector2f(-delta.x() / 120.f, -delta.y() / 120.f),
                Modifiers(event->modifiers()));
        }
        requestUpdate();
    }

    void keyPressEvent(QKeyEvent* event) override {
#ifdef KNOMIRA_SHELL_WORLD_RENDERER
        // The only in-world UI is the test HUD. Do not navigate/activate
        // controls belonging to the now-hidden main menu.
        if ((showingEmbark_ || (worldViewActive_ && atlasOpen_)) && AtlasKey(event)) {
            event->accept();
            return;
        }
        if (worldViewActive_ && gameMenu_) {
            const int key = event->key();
            if (key == Qt::Key_Up || key == Qt::Key_Backtab) MoveGameMenu(-1);
            else if (key == Qt::Key_Down || key == Qt::Key_Tab) MoveGameMenu(1);
            else if (event->isAutoRepeat()) {}
            else if (key == Qt::Key_Escape) CloseGameMenu();
            else if (key == Qt::Key_Return || key == Qt::Key_Enter || key == Qt::Key_Space) GameMenu(GameMenuIds[size_t(gameMenuIndex_)]);
            event->accept();
            return;
        }
        if (worldViewActive_ && squadsOpen_) {
            SquadsKey(event);
            event->accept();
            return;
        }
        if (worldViewActive_ && jobsOpen_) {
            JobsKey(event);
            event->accept();
            return;
        }
        if (worldViewActive_) {
            if (!event->isAutoRepeat()) {
                if (event->key() == Qt::Key_Tab || event->key() == Qt::Key_Backtab) {
                    NavigateWorldHud(event->key() == Qt::Key_Backtab ||
                        (event->modifiers() & Qt::ShiftModifier) ? -1 : 1);
                    event->accept();
                    return;
                }
                if (worldHudIndex_ >= 0 && (event->key() == Qt::Key_Return ||
                    event->key() == Qt::Key_Enter || event->key() == Qt::Key_Space)) {
                    ActivateWorldHud();
                    event->accept();
                    return;
                }
                const int chord = KnomiraInput::Profile::normalizeKey(event->key(), int(event->modifiers() & ~Qt::KeypadModifier));
                const auto on = [&](const char* action) { return controls_.keyMatches(action,chord); };
                const int key = event->key();
                if (on("cancel_tool") && CancelTool()) {}
                else if (key == Qt::Key_Escape) OpenGameMenu();
                else if (key == Qt::Key_F11) ToggleFullScreen();
                else if (key == Qt::Key_F5) QueueProbeSaveOperation(false);
                else if (!event->modifiers().testFlag(Qt::ControlModifier) && IsPanKey(key)) heldKeys_.insert(key);
                else if (on("rotate_left")) worldRenderer_->rotate(-1);
                else if (on("rotate_right")) worldRenderer_->rotate(1);
                else if (on("zoom_in") || key == Qt::Key_Plus) worldRenderer_->scale(1.2f);
                else if (on("zoom_out")) worldRenderer_->scale(1.f / 1.2f);
                else if (on("level_up") || on("level_down")) ChangeLevel(on("level_up") ? 1 : -1);
                else if (on("pause")) SetSimulationPaused(engineProbe_ && !engineProbe_->paused());
                else if (on("speed_up") || on("speed_down")) SetSimulationFast(on("speed_up"));
                else if (on("jobs")) OpenJobs();
                else if (on("squads")) OpenSquads();
                else if (on("resources")) OpenResources();
                else if (on("world_map")) OpenAtlas();
            }
            UpdateProbeRenderParams();
            RefreshWorldCameraStatus();
            event->accept();
            return;
        }
#endif
#ifdef KNOMIRA_GAME_SHELL
        if (captureAction_ >= 0) {
            if (!event->isAutoRepeat()) {
                if (event->key() == Qt::Key_Escape) {
                    CancelCapture();
                } else if (!captureController_) {
                    switch (event->key()) {
                    case Qt::Key_Shift:
                    case Qt::Key_Control:
                    case Qt::Key_Alt:
                    case Qt::Key_Meta:
                        break; // Wait for a complete chord.
                    default:
                        ApplyCapturedKey(KnomiraInput::Profile::normalizeKey(
                            event->key(), int(event->modifiers())));
                        break;
                    }
                }
            }
            event->accept();
            return;
        }
        if (!event->isAutoRepeat()) {
            const int chord = KnomiraInput::Profile::normalizeKey(
                event->key(), int(event->modifiers()));
            if (event->key() == Qt::Key_Escape) BackToMenu(); // always recover
#ifdef KNOMIRA_SHELL_WORLD_RENDERER
            else if (event->key() == Qt::Key_F11) ToggleFullScreen();
            else if (event->key() == Qt::Key_Delete && showingSaves_ && selectedButton_ < saves_.size()) DeleteSave(selectedButton_);
#endif
            else if (event->key() == Qt::Key_Tab || event->key() == Qt::Key_Backtab)
                Navigate((event->key() == Qt::Key_Backtab ||
                          (event->modifiers() & Qt::ShiftModifier)) ? -1 : 1);
            else if (controls_.keyMatches("menu_prev", chord)) Navigate(-1);
            else if (controls_.keyMatches("menu_next", chord)) Navigate(1);
            else if (controls_.keyMatches("menu_accept", chord)) ActivateSelected();
            else if (controls_.keyMatches("menu_back", chord)) BackToMenu();
            else {
                event->ignore();
                return;
            }
        }
        event->accept();
        return;
#else
        if (!event->isAutoRepeat()) {
            switch (event->key()) {
            case Qt::Key_Tab:
                Navigate(event->modifiers() & Qt::ShiftModifier ? -1 : 1);
                event->accept();
                return;
            case Qt::Key_Backtab:
                Navigate(-1);
                event->accept();
                return;
            case Qt::Key_Up:
            case Qt::Key_Left:
                Navigate(-1);
                event->accept();
                return;
            case Qt::Key_Down:
            case Qt::Key_Right:
                Navigate(1);
                event->accept();
                return;
            case Qt::Key_Return:
            case Qt::Key_Enter:
            case Qt::Key_Space:
                ActivateSelected();
                event->accept();
                return;
            case Qt::Key_Escape:
                BackToMenu();
                event->accept();
                return;
            default:
                break;
            }
        }
        if (context_) {
            const int modifiers = Modifiers(event->modifiers());
            const auto key = Key(event->key());
            if (key != Rml::Input::KI_UNKNOWN)
                context_->ProcessKeyDown(key, modifiers);
            if (!(event->modifiers() & (Qt::ControlModifier | Qt::AltModifier | Qt::MetaModifier))
                && !event->text().isEmpty()) {
                context_->ProcessTextInput(event->text().toUtf8().toStdString());
            }
        }
        requestUpdate();
#endif
    }

    void keyReleaseEvent(QKeyEvent* event) override {
#ifdef KNOMIRA_SHELL_WORLD_RENDERER
        if (!event->isAutoRepeat()) heldKeys_.remove(event->key());
#endif
        if (context_) {
            const auto key = Key(event->key());
            if (key != Rml::Input::KI_UNKNOWN)
                context_->ProcessKeyUp(key, Modifiers(event->modifiers()));
        }
        requestUpdate();
    }

private:
#ifdef KNOMIRA_SHELL_WORLD_RENDERER
    JobsGrid::Target JobsTarget(const QPointF& position) const {
        const double scale = devicePixelRatio();
        return JobsGrid::Resolve(context_->GetElementAtPoint(
            Rml::Vector2f(float(std::lround(position.x() * scale)),float(std::lround(position.y() * scale)))));
    }
#endif

    bool IsWorldHudPointer(const Rml::Vector2f& position) const {
#ifdef KNOMIRA_SHELL_WORLD_RENDERER
        if (!context_) return false;
        for (Rml::Element* element = context_->GetElementAtPoint(position);
             element; element = element->GetParentNode()) {
            if (element->GetId() == "world_hud" || element->GetId() == "top_bar" || element->GetId() == "tile_card" || element->GetId() == "step_card" || element->GetId() == "ask_card" || element->GetId() == "game_menu" || element->GetId() == "jobs_screen" || element->GetId() == "squads_screen" || element->GetId() == "atlas_screen") return true;
        }
#else
        Q_UNUSED(position);
#endif
        return false;
    }

    void UpdateProbeRenderParams() {
#ifdef KNOMIRA_SHELL_WORLD_RENDERER
        if (!worldRenderer_ || !Global::eventConnector) return;
        const QSize pixels = size() * devicePixelRatio();
        QMetaObject::invokeMethod(Global::eventConnector->aggregatorSelection(), "onRenderParams",
            Qt::QueuedConnection,
            Q_ARG(int, pixels.width()), Q_ARG(int, pixels.height()),
            Q_ARG(int, worldRenderer_->moveX()), Q_ARG(int, worldRenderer_->moveY()),
            Q_ARG(float, worldRenderer_->scale()), Q_ARG(int, worldRenderer_->rotation()));
#endif
    }

    void UpdateProbeMouse(const QPointF& position, Qt::KeyboardModifiers modifiers) {
#ifdef KNOMIRA_SHELL_WORLD_RENDERER
        if (!worldRenderer_ || !Global::eventConnector) return;
        UpdateProbeRenderParams();
        const double dpr = devicePixelRatio();
        QMetaObject::invokeMethod(Global::eventConnector->aggregatorSelection(), "onMouse",
            Qt::QueuedConnection,
            Q_ARG(int, int(std::lround(position.x() * dpr))),
            Q_ARG(int, int(std::lround(position.y() * dpr))),
            Q_ARG(bool, bool(modifiers & Qt::ShiftModifier) ||
                (designationActive_ && Global::sel && Global::sel->action() == "BuildFloor")),
            Q_ARG(bool, bool(modifiers & Qt::ControlModifier)));
#else
        Q_UNUSED(position);
        Q_UNUSED(modifiers);
#endif
    }

#ifdef KNOMIRA_SHELL_WORLD_RENDERER
    static std::string LevelName(int level) {
        const int up = level - GameState::groundLevel;
        return up > 0 ? "Level: " + std::to_string(up) + " above ground" : up < 0 ? "Level: " + std::to_string(-up) + " below ground" : std::string("Level: ground");
    }
#endif

    void RefreshWorldCameraStatus() {
#ifdef KNOMIRA_SHELL_WORLD_RENDERER
        if (!document_ || !worldRenderer_) return;
        if (Rml::Element* status = document_->GetElementById("camera_status")) {
            const std::string text =
                LevelName(GameState::viewLevel);
            if (text == worldCameraStatus_) return;
            status->SetInnerRML(text);
            worldCameraStatus_ = text;
        }
#endif
    }

    std::string SelectedId() const {
#ifdef KNOMIRA_GAME_SHELL
#ifdef KNOMIRA_SHELL_WORLD_RENDERER
        if (showingOptions_) return OptionButtonIds[size_t(optionIndex_)];
        if (showingEmbark_ && selectedButton_ >= 0 && selectedButton_ < int(EmbarkButtonIds.size()))
            return EmbarkButtonIds[size_t(selectedButton_)];
#endif
        if (confirmingExit_)
            return selectedButton_ == 1 ? "exit_yes" : "exit_cancel";
        if (showingSaves_) {
            if (selectedButton_ < saves_.size())
                return "save_entry_" + std::to_string(selectedButton_);
#ifdef KNOMIRA_SHELL_WORLD_RENDERER
            if (selectedButton_ == saves_.size() + 1) return "save_import";
            if (selectedButton_ == saves_.size() + 2) return "save_library";
#endif
            return "save_back";
        }
        if (showingSettings_ && selectedButton_ >= 0 && selectedButton_ < int(settingsButtonIds_.size()))
            return settingsButtonIds_[size_t(selectedButton_)];
#endif
        return MenuButtonIds[size_t(selectedButton_)];
    }

    void FocusSelected() {
        if (!document_) return;
        const std::string id = SelectedId();
        if (Rml::Element* button = document_->GetElementById(id)) {
            button->Focus(true); // Enables CSS :focus-visible highlight.
#ifdef KNOMIRA_GAME_SHELL
            if (showingSettings_) pendingScrollToFocus_ = true;
#ifdef KNOMIRA_SHELL_WORLD_RENDERER
            if (showingEmbark_ && selectedButton_ >= EmbarkAlways) button->ScrollIntoView(Rml::ScrollIntoViewOptions(Rml::ScrollAlignment::Nearest));
#endif
#endif
        }
        requestUpdate();
    }

    // Every input as a name and a strength from 0 to 1. False without a pad.
    bool ReadPad(QHash<QString,float>& input, qint64 now) {
        // Tests: a file with one line of inputs for each frame. Lines are used up from the top.
        static const QString testPad = qEnvironmentVariable("KNOMIRA_TEST_PAD");
        if (!testPad.isEmpty()) {
            QFile file(testPad);
            if (!file.open(QIODevice::ReadWrite)) return false;
            const QString line = QString::fromUtf8(file.readLine()).trimmed();
            const QByteArray rest = file.readAll();
            file.resize(0);
            file.seek(0);
            file.write(rest);
            for (const auto& word : line.split(' ',Qt::SkipEmptyParts)) {
                const auto parts = word.split(':');
                input[parts[0]] = parts.size() > 1 ? parts[1].toFloat() : 1.f;
            }
            return true;
        }
#ifdef _WIN32
        XINPUT_STATE state{};
        DWORD result = ERROR_DEVICE_NOT_CONNECTED;
        if (controllerIndex_ < XUSER_MAX_COUNT) result = ReadControllerState(controllerIndex_, &state);
        if (result != ERROR_SUCCESS) {
            controllerIndex_ = XUSER_MAX_COUNT;
            if (now < nextScanMs_) return false;
            nextScanMs_ = now + 250; // Cheap polling when no gamepad exists.
            for (DWORD i = 0; i < XUSER_MAX_COUNT && result != ERROR_SUCCESS; ++i)
                if ((result = ReadControllerState(i, &state)) == ERROR_SUCCESS) controllerIndex_ = i;
        }
        if (result != ERROR_SUCCESS) return false;
        const auto& pad = state.Gamepad;
        // These exact names are persisted in controls.json.
        static constexpr std::pair<WORD,const char*> buttons[] = {
            {XINPUT_GAMEPAD_DPAD_UP,"DPadUp"}, {XINPUT_GAMEPAD_DPAD_DOWN,"DPadDown"},
            {XINPUT_GAMEPAD_DPAD_LEFT,"DPadLeft"}, {XINPUT_GAMEPAD_DPAD_RIGHT,"DPadRight"},
            {XINPUT_GAMEPAD_A,"A"}, {XINPUT_GAMEPAD_B,"B"}, {XINPUT_GAMEPAD_X,"X"}, {XINPUT_GAMEPAD_Y,"Y"},
            {XINPUT_GAMEPAD_LEFT_SHOULDER,"LB"}, {XINPUT_GAMEPAD_RIGHT_SHOULDER,"RB"},
            {XINPUT_GAMEPAD_BACK,"Back"}, {XINPUT_GAMEPAD_START,"Start"},
            {XINPUT_GAMEPAD_LEFT_THUMB,"LThumb"}, {XINPUT_GAMEPAD_RIGHT_THUMB,"RThumb"}};
        for (const auto& [mask,name] : buttons)
            if (pad.wButtons & mask) input[QString::fromLatin1(name)] = 1.f;
        const auto axis = [&](int value, int drift, int limit, const char* name) {
            if (value > drift) input[QString::fromLatin1(name)] = qMin(1.f,float(value - drift) / float(limit - drift));
        };
        constexpr int drift = 8000, limit = 32767;
        axis(pad.sThumbLY,drift,limit,"LSUp");    axis(-pad.sThumbLY,drift,limit,"LSDown");
        axis(-pad.sThumbLX,drift,limit,"LSLeft"); axis(pad.sThumbLX,drift,limit,"LSRight");
        axis(pad.sThumbRY,drift,limit,"RSUp");    axis(-pad.sThumbRY,drift,limit,"RSDown");
        axis(-pad.sThumbRX,drift,limit,"RSLeft"); axis(pad.sThumbRX,drift,limit,"RSRight");
        axis(pad.bLeftTrigger,30,255,"LT");       axis(pad.bRightTrigger,30,255,"RT");
        return true;
#else
        Q_UNUSED(now);
        return false;
#endif
    }

    void PollGamepad() {
        QHash<QString,float> input;
        const qint64 now = pollClock_.elapsed();
        const float seconds = float(qBound(qint64(0), now - lastPadMs_, qint64(50))) / 1000.f;
        lastPadMs_ = now;
        // Another program in front must not receive or leak any input.
        QWindow* dialog = QGuiApplication::modalWindow();
        const bool ours = QGuiApplication::applicationState() == Qt::ApplicationActive && (dialog || isActive());
        const bool connected = document_ && ours && ReadPad(input,now);
        if (connected != padConnected_ && (connected || ours)) {
            padConnected_ = connected;
#ifdef KNOMIRA_GAME_SHELL
            if (connected) SetStatus("Xbox controller detected. Custom bindings available in Settings / Controls.");
#else
            if (connected) SetStatus("Xbox controller detected. D-pad / left stick: navigate; A: select; B: back.");
#endif
#ifdef KNOMIRA_SHELL_WORLD_RENDERER
            RefreshPadHelp();
#endif
        }
        if (!connected) {
            lastPadTokens_.clear();
            heldDirection_ = 0;
            return;
        }

        // A stick or trigger counts as a button only when pushed well in.
        QSet<QString> held;
        for (auto it = input.cbegin(); it != input.cend(); ++it)
            if (it.value() >= (it.key() == "LT" || it.key() == "RT" ? 0.49f : 0.32f)) held.insert(it.key());
        QSet<QString> justPressed = held;
        justPressed.subtract(lastPadTokens_);
        lastPadTokens_ = held;

        if (dialog) {
            PadDialog(dialog,held,justPressed,now);
            return;
        }

#ifdef KNOMIRA_GAME_SHELL
        if (captureAction_ >= 0) {
            if (captureController_) {
                // Use deterministic order if a player presses multiple inputs.
                for (const QString& token : KnomiraInput::Profile::availablePadTokens()) {
                    if (justPressed.contains(token)) {
                        ApplyCapturedPad(token);
                        break;
                    }
                }
            } else if (justPressed.contains("B") || justPressed.contains("Back")) {
                // A controller can escape keyboard-only capture without a
                // physical keyboard. Controller captures still allow B/Back.
                CancelCapture();
            }
            return;
        }

#ifdef KNOMIRA_SHELL_WORLD_RENDERER
        if (worldViewActive_) {
            if (worldIoPending_) return;
            if (jobsOpen_) JobsPad(held, justPressed, now);
            else if (squadsOpen_) SquadsPad(held, justPressed, now);
            else if (atlasOpen_) AtlasPad(held, justPressed, now);
            else WorldPad(input, held, justPressed, now, seconds);
            return;
        }
#endif
#ifdef KNOMIRA_SHELL_WORLD_RENDERER
        if (showingEmbark_) AtlasStick(held, now);
#endif
        const auto on = [&](const char* action, const QSet<QString>& tokens) { return controls_.padMatches(action,tokens); };
#else
        // Unmodified Qt host prototype keeps its verified fixed XInput controls.
        const auto on = [](const char* action, const QSet<QString>& tokens) {
            const std::string id = action;
            return id == "menu_prev" ? tokens.contains("DPadUp") || tokens.contains("LSUp")
                 : id == "menu_next" ? tokens.contains("DPadDown") || tokens.contains("LSDown")
                 : tokens.contains(id == "menu_accept" ? "A" : "B");
        };
#endif
        Q_UNUSED(seconds);
        if (const int direction = Repeat(on("menu_prev",held) ? -1 : on("menu_next",held) ? 1 : 0,now)) Navigate(direction);
        // Queued: a dialog opened from here must not stop the pad from being read.
        if (on("menu_accept",justPressed)) QMetaObject::invokeMethod(this, [this] { ActivateSelected(); }, Qt::QueuedConnection);
        else if (on("menu_back",justPressed)) BackToMenu();
    }

    // A held direction acts at once, then repeats.
    int Repeat(int direction, qint64 now) {
        if (direction == heldDirection_ && (!direction || now < nextRepeatMs_)) return 0;
        nextRepeatMs_ = now + (direction == heldDirection_ ? 140 : 360);
        heldDirection_ = direction;
        return direction;
    }

    // Choice boxes: up and down change the choice, A accepts, B cancels.
    void PadDialog(QWindow* dialog, const QSet<QString>& held, const QSet<QString>& pressed, qint64 now) {
        const auto press = [dialog](int key) {
            for (const auto type : {QEvent::KeyPress, QEvent::KeyRelease})
                QCoreApplication::postEvent(dialog,new QKeyEvent(type,key,Qt::NoModifier));
        };
        const int direction = Repeat(held.contains("DPadUp") || held.contains("LSUp") ? -1
                                   : held.contains("DPadDown") || held.contains("LSDown") ? 1 : 0, now);
        if (direction) press(direction < 0 ? Qt::Key_Up : Qt::Key_Down);
        if (pressed.contains("A")) press(Qt::Key_Return);
        else if (pressed.contains("B")) press(Qt::Key_Escape);
    }

#ifdef KNOMIRA_SHELL_WORLD_RENDERER
    void ChangeLevel(int direction) {
        const int level = qBound(0, GameState::viewLevel + direction, qMax(0, Global::dimZ - 1));
        if (level == GameState::viewLevel) return;
        GameState::viewLevel = level;
        worldRenderer_->onRenderParamsChanged();
        UpdateProbeRenderParams();
    }

    bool CancelTool() {
        if (!Global::sel || !Global::sel->hasAction()) return false;
        Global::sel->clear();
        designationActive_ = false;
        RefreshDesignationMode();
        return true;
    }

    void RefreshPadHelp() {
        auto* help = document_ ? document_->GetElementById("pad_help") : nullptr;
        if (!help) return;
        help->SetProperty("display",padConnected_ ? "block" : "none");
        const auto name = [this](const char* id) {
            for (const auto& action : controls_.actions())
                if (action.id == id) return KnomiraInput::Profile::padLabel(action.pads[0].isEmpty() ? action.pads[1] : action.pads[0]).remove("Xbox ");
            return QString();
        };
        help->SetInnerRML(EscapeRmlText(QString("Controller: %1 / %2 pick a button, right stick points, %3 selects, %4 cancels, left stick moves the map, %5 / %6 zoom, %7 / %8 floor, %9 pauses, %10 opens jobs, %11 squads, %12 resources.")
            .arg(name("hud_prev"),name("hud_next"),name("select_tile"),name("cancel_tool"),name("zoom_out"),name("zoom_in"),name("level_down"),name("level_up"),name("pause")).arg(name("jobs"),name("squads"),name("resources"))));
    }

    // The pad moves the real pointer and clicks with it, so tools, panels and
    // tile selection take exactly the same path as with a mouse.
    QPointF PadPointer() const {
        const QPointF at = mapFromGlobal(QPointF(QCursor::pos()));
        if (QRectF(QPointF(),QSizeF(size())).contains(at)) return at;
        return {width() / 2.0, height() / 2.0};
    }

    void PadClick(Qt::MouseButton button) {
        const QPointF at = PadPointer();
        QCursor::setPos(mapToGlobal(at).toPoint());
        QMetaObject::invokeMethod(this, [this, at, button] {
            const QPointF global = mapToGlobal(at);
            QMouseEvent move(QEvent::MouseMove,at,global,Qt::NoButton,Qt::NoButton,Qt::NoModifier);
            QMouseEvent down(QEvent::MouseButtonPress,at,global,button,button,Qt::NoModifier);
            QMouseEvent up(QEvent::MouseButtonRelease,at,global,button,Qt::NoButton,Qt::NoModifier);
            for (auto* event : {&move,&down,&up}) QCoreApplication::sendEvent(this,event);
        }, Qt::QueuedConnection);
    }

    void WorldPad(const QHash<QString,float>& input, const QSet<QString>& held, const QSet<QString>& pressed, qint64 now, float seconds) {
        if (!worldRenderer_ || !engineProbe_) return;
        const auto strength = [&](const char* id) {
            float most = 0;
            for (const auto& action : controls_.actions())
                if (action.id == id) for (const auto& token : action.pads) most = qMax(most,input.value(token));
            return most;
        };
        const auto on = [&](const char* id) { return controls_.padMatches(id,pressed); };

        // Squaring the push makes small movements precise.
        const float dx = strength("pointer_right") - strength("pointer_left"), dy = strength("pointer_down") - strength("pointer_up");
        if (dx || dy) {
            worldHudIndex_ = -1;
            const QPointF at = PadPointer();
            // Whole pixels only: carry what is left over to the next frame.
            padCarry_ += QPointF(dx * std::abs(dx), dy * std::abs(dy)) * (double(height()) * 1.1 * seconds);
            const QPoint step(int(padCarry_.x()),int(padCarry_.y()));
            padCarry_ -= step;
            const QPointF next(qBound(0.0,at.x() + step.x(),width() - 1.0),qBound(0.0,at.y() + step.y(),height() - 1.0));
            QCursor::setPos(mapToGlobal(next).toPoint());
        }
        const float mapX = strength("camera_left") - strength("camera_right"), mapY = strength("camera_up") - strength("camera_down");
        const QPointF pointer = PadPointer() * devicePixelRatio();
        bool cameraMoved = false;
        if (mapY && IsWorldHudPointer(Rml::Vector2f(float(pointer.x()),float(pointer.y())))) {
            // Pointing at the panel: the same stick scrolls it.
            context_->ProcessMouseWheel(Rml::Vector2f(0.f,-mapY * seconds * 14.f),0);
        } else if (mapX || mapY) {
            const float pixels = float(height() * devicePixelRatio()) * 1.1f * seconds;
            worldRenderer_->move(mapX * pixels,mapY * pixels);
            cameraMoved = true;
        }
        if (const float zoom = strength("zoom_in") - strength("zoom_out")) {
            worldRenderer_->scale(std::pow(2.5f,zoom * seconds));
            cameraMoved = true;
        }
        if (on("rotate_left") || on("rotate_right")) {
            worldRenderer_->rotate(on("rotate_left") ? -1 : 1);
            cameraMoved = true;
        }
        if (on("level_up") || on("level_down")) {
            ChangeLevel(on("level_up") ? 1 : -1);
            cameraMoved = true;
        }
        if (cameraMoved) {
            UpdateProbeRenderParams();
            RefreshWorldCameraStatus();
            requestUpdate();
        }
        if (on("pause")) SetSimulationPaused(!engineProbe_->paused());
        if (on("speed_up") || on("speed_down")) SetSimulationFast(on("speed_up"));
        if (const int direction = Repeat(controls_.padMatches("hud_prev",held) ? -1 : controls_.padMatches("hud_next",held) ? 1 : 0,now))
            NavigateWorldHud(direction);
        if (on("jobs")) OpenJobs();
        else if (on("squads")) OpenSquads();
        else if (on("resources")) OpenResources();
        else if (on("world_map")) OpenAtlas();
        else if (on("select_tile")) {
            if (worldHudIndex_ < 0) PadClick(Qt::LeftButton);
            else QMetaObject::invokeMethod(this, [this] {
                ActivateWorldHud();
                if (designationActive_) worldHudIndex_ = -1; // The next press uses the tool.
            }, Qt::QueuedConnection);
        } else if (on("cancel_tool") && !CancelTool()) {
            if (worldHudIndex_ >= 0) worldHudIndex_ = -1;
            else PadClick(Qt::RightButton);
        }
    }
#endif

    void ResizeUi() {
        if (!context_ || !renderer_) return;
        const QSize pixels = size() * devicePixelRatio();
        if (pixels.width() <= 0 || pixels.height() <= 0) return;
        context_->SetDimensions(Rml::Vector2i(pixels.width(), pixels.height()));
        context_->SetDensityIndependentPixelRatio(float(devicePixelRatio()));
        renderer_->SetViewport(pixels.width(), pixels.height());
#ifdef KNOMIRA_SHELL_WORLD_RENDERER
        RefreshJobs(); // Columns are sized to the window.
#endif
    }

    bool Initialise() {
        glContext_ = std::make_unique<QOpenGLContext>();
        glContext_->setFormat(format());
        if (!glContext_->create() || !glContext_->makeCurrent(this)) {
            qCritical() << "Cannot create a Qt OpenGL context.";
            return false;
        }
#ifdef KNOMIRA_SHELL_WORLD_RENDERER
        // RmlUi's GL3 backend uses RMLUI_GL3_CUSTOM_LOADER=<glad/gl.h>
        // in this single opt-in target. Load original GLAD while the Qt GL
        // context is current *before* constructing any RmlUi GL3 objects.
        // Do not initialize a second loader when switching to the world.
        const auto gladLoader = [](const char* name) -> GLADapiproc {
            return reinterpret_cast<GLADapiproc>(
                QOpenGLContext::currentContext()->getProcAddress(name));
        };
        const int loadedGL = gladLoadGL(gladLoader);
        if (!loadedGL || !GLAD_GL_VERSION_4_3) {
            qCritical() << "Original game renderer requires OpenGL 4.3:"
                        << glContext_->format();
            glContext_->doneCurrent();
            return false;
        }
        qInfo() << "Original GLAD initialized for RmlUi and world renderer:"
                << glContext_->format();
#endif
        Rml::String glMessage;
        if (!RmlGL3::Initialize(&glMessage)) {
            qCritical() << "RmlUi OpenGL function loader failed.";
            return false;
        }
        glLoaderInitialised_ = true;
        renderer_ = std::make_unique<RenderInterface_GL3>();
        if (!*renderer_) {
            qCritical() << "RmlUi GL3 renderer setup failed.";
            return false;
        }
        Rml::SetSystemInterface(&system_);
        Rml::SetRenderInterface(renderer_.get());
        if (!Rml::Initialise()) {
            qCritical() << "RmlUi initialization failed.";
            return false;
        }
        rmlInitialised_ = true;
#ifdef KNOMIRA_SHELL_WORLD_RENDERER
        LineChart::Register();
        WorldMap::Register();
#endif
        context_ = Rml::CreateContext("knomira-qt-host", Rml::Vector2i(1280, 800));
        if (!context_ || !LoadFont()) {
            qCritical() << "RmlUi context/font setup failed.";
            return false;
        }
        ResizeUi();
#ifdef KNOMIRA_GAME_SHELL
        const QString filePath = QDir::fromNativeSeparators(
            QCoreApplication::applicationDirPath() + "/game_shell.rml");
#else
        const QString filePath = QDir::fromNativeSeparators(
            QCoreApplication::applicationDirPath() + "/main_menu.rml");
#endif
        document_ = context_->LoadDocument(filePath.toStdString());
        if (!document_) {
            qCritical() << "Cannot load main menu:" << filePath;
            return false;
        }
        for (const char* id : MenuButtonIds) {
            if (Rml::Element* element = document_->GetElementById(id))
                element->AddEventListener("click", &events_);
        }
        document_->Show();
        if (Rml::Element* footer = document_->GetElementById("footer"))
#ifdef KNOMIRA_SHELL_WORLD_RENDERER
            footer->SetInnerRML(PlayerBuild ? "Early version. Saves are kept in My Games/Knomira." : "Test build. Saves are gone when it closes, unless you export them.");
#elif defined(KNOMIRA_SHELL_ENGINE_PROBE)
            footer->SetInnerRML("Engine test build only | Disposable saves | World rendering and gameplay controls not connected.");
#elif defined(KNOMIRA_GAME_SHELL)
            footer->SetInnerRML("Noesis-free shell | Original game simulation not connected yet.");
#else
            footer->SetInnerRML("Proof of concept: Qt 6 + RmlUi + OpenGL; no NoesisGUI.");
#endif
#ifdef KNOMIRA_GAME_SHELL
        if (auto* back = document_->GetElementById("save_back"))
            back->AddEventListener("click", &events_);
        for (const char* id : {"exit_cancel", "exit_yes",
#ifdef KNOMIRA_SHELL_WORLD_RENDERER
                               "save_import", "save_library",
#endif
                               "controls_reset", "controls_back",
                               "controls_tab_menu", "controls_tab_world",
                               "controls_tab_panels", "controls_tab_system",
                               "controls_device_keyboard", "controls_device_xbox",
                               "capture_clear", "capture_cancel"}) {
            if (auto* option = document_->GetElementById(id))
                option->AddEventListener("click", &events_);
        }
#ifdef KNOMIRA_SHELL_WORLD_RENDERER
        for (const char* id : OptionButtonIds)
            if (auto* option = document_->GetElementById(id)) option->AddEventListener("click", &events_);
        for (const char* id : GameMenuIds)
            if (auto* option = document_->GetElementById(id)) option->AddEventListener("click", &events_);
        for (const char* id : EmbarkButtonIds)
            if (auto* option = document_->GetElementById(id)) option->AddEventListener("click", &events_);
        for (const char* id : {"ask_yes", "ask_no", "atlas_home", "atlas_caravan", "atlas_share", "atlas_close"})
            if (auto* option = document_->GetElementById(id)) option->AddEventListener("click", &events_);
        for (const char* panel : {"top_bar", "world_hud", "step_card"})
            if (auto* root = document_->GetElementById(panel)) {
                Rml::ElementList found;
                root->GetElementsByTagName(found, "button");
                for (auto* button : found) button->AddEventListener("click", &events_);
            }
#endif
#endif
        SetStatus("Arrow keys, mouse or controller. Enter or A selects.");
        RefreshContinue();
        selectedButton_ = CanContinue() ? 0 : 1;
        FocusSelected();
        glContext_->doneCurrent();
        qInfo() << "Knomira Qt-hosted RmlUi menu initialized.";
        return true;
    }

    void Render() {
        if (!isExposed() || failed_) return;
        if (!glContext_) {
            if (!Initialise()) {
                failed_ = true;
                return;
            }
        }
        if (!context_ || !glContext_->makeCurrent(this)) return;
#ifdef KNOMIRA_SHELL_WORLD_RENDERER
        if ((atlasOpen_ || showingEmbark_) && atlasWindow_ != context_->GetDimensions()) RefreshAtlas(false);
#endif
        context_->Update();
#ifdef KNOMIRA_GAME_SHELL
        // Layout must be computed before scrolling to a dynamically-generated
        // row. This keeps every binding reachable with only an Xbox controller.
        if (pendingScrollToFocus_ && document_) {
            const std::string id = SelectedId();
            if (Rml::Element* button = document_->GetElementById(id))
                button->ScrollIntoView();
            pendingScrollToFocus_ = false;
        }
#ifdef KNOMIRA_SHELL_WORLD_RENDERER
        if (pendingWorldScroll_ && document_) {
            if (worldHudIndex_ >= 0)
                if (auto* button = HudButton())
                    KnomiraInput::ScrollWorldControl(button);
            pendingWorldScroll_ = false;
        }
        if (pendingSquadsScroll_ && document_) {
            if (squadsOpen_)
                if (auto* cell = document_->GetElementById(SquadGrid::Id(grid_.row,grid_.col))) {
                    Rml::ScrollIntoViewOptions options;
                    options.vertical = options.horizontal = Rml::ScrollAlignment::Nearest;
                    cell->ScrollIntoView(options);
                }
            pendingSquadsScroll_ = false;
        }
        if (pendingJobsScroll_ && document_) {
            if (jobsOpen_ && jobs_.row >= 0)
                if (auto* line = document_->GetElementById(JobsGrid::Id("row",jobs_.row,0))) {
                    Rml::ScrollIntoViewOptions options;
                    options.vertical = options.horizontal = Rml::ScrollAlignment::Nearest;
                    line->ScrollIntoView(options);
                }
            pendingJobsScroll_ = false;
        }
#endif
#endif
#ifdef KNOMIRA_SHELL_WORLD_RENDERER
        if (worldViewActive_ && worldRenderer_) {
            // Same OpenGL context and framebuffer: world first, transparent
            // RmlUi HUD second. Do not call the RmlUi Clear() in this path.
            const QSize pixels = size() * devicePixelRatio();
            glViewport(0, 0, pixels.width(), pixels.height());
            worldRenderer_->paintWorld();
        } else {
            renderer_->Clear();
        }
#else
        renderer_->Clear();
#endif
        renderer_->BeginFrame();
        context_->Render();
        renderer_->EndFrame();
#ifdef KNOMIRA_SHELL_WORLD_RENDERER
        // Optional desktop diagnostic. Read the actual back buffer once before
        // swapping, so a capture tool's black window can be checked against GL.
        if (worldViewActive_ && !frameChecked_ && qEnvironmentVariable("KNOMIRA_PROBE_FRAME_CHECK") == "1" &&
            --frameCountdown_ <= 0) {
            const QSize pixels = size() * devicePixelRatio();
            if (pixels.width() > 0 && pixels.height() > 0 &&
                pixels.width() <= 8192 && pixels.height() <= 8192) {
                frameChecked_ = true;
                QImage frame(pixels, QImage::Format_RGBA8888);
                if (frame.isNull()) {
                    qWarning() << "Probe framebuffer capture allocation failed";
                    glContext_->doneCurrent();
                    return;
                }
                GLint previousReadBuffer = GL_BACK;
                glGetIntegerv(GL_READ_BUFFER, &previousReadBuffer);
                glReadBuffer(GL_BACK);
                glReadPixels(0, 0, pixels.width(), pixels.height(), GL_RGBA, GL_UNSIGNED_BYTE, frame.bits());
                glReadBuffer(previousReadBuffer);
                qsizetype nonBlack = 0;
                for (int y = 0; y < frame.height(); ++y) {
                    const auto* row = frame.constScanLine(y);
                    for (int x = 0; x < frame.width(); ++x)
                        if (row[4*x] || row[4*x+1] || row[4*x+2]) ++nonBlack;
                }
                const QString path = QCoreApplication::applicationDirPath() + "/probe-world-frame.png";
                const bool saved = frame.mirrored(false, true).save(path);
                qInfo() << "Probe framebuffer:" << pixels << "nonblack pixels" << nonBlack
                        << "capture saved" << saved << path;
            }
        }
#endif
        glContext_->swapBuffers(this);
        glContext_->doneCurrent();
    }

    QtSystemInterface system_;
    MenuEvents events_;
    QTimer timer_;
    QElapsedTimer pollClock_;
    int selectedButton_ = 0;
#ifdef KNOMIRA_GAME_SHELL
    QVector<KnomiraSaveEntry> saves_;
    bool showingSaves_ = false;
    bool confirmingExit_ = false;
    bool showingSettings_ = false;
    int settingsCategory_ = 0; // Menu, World, Panels, System
    bool settingsGamepad_ = false; // Keyboard or Xbox columns
    KnomiraInput::Profile controls_;
    std::vector<std::string> settingsButtonIds_;
    int captureAction_ = -1;
    int captureSlot_ = -1;
    bool captureController_ = false;
    bool pendingScrollToFocus_ = false;
#ifdef KNOMIRA_SHELL_WORLD_RENDERER
    int worldHudIndex_ = -1;     // 0 or more while the keyboard or controller is on a button
    std::string hudId_, tab_ = "build";
    QHash<QString,std::string> lists_;
    FirstSteps::Step step_;
    QList<Question> questions_;
    bool askPaused_ = true, fallen_ = false;
    bool pendingWorldScroll_ = false;
    bool showingOptions_ = false;
    int optionIndex_ = 0;
    int deleteArmed_ = -1;      // the save that the next click on Delete removes
    bool gameMenu_ = false, wasPaused_ = true, reloadArmed_ = false;
    int gameMenuIndex_ = 0;
    QSet<int> heldKeys_;        // keys that move the map
    qint64 panMs_ = 0;
    bool showingEmbark_ = false;
    int embarkNameIndex_ = 0;
    int embarkSettlers_ = KnomiraShellEngineProbe::DefaultSettlers;
    Atlas atlas_;
    bool atlasOpen_ = false;
    int atlasButton_ = 0, atlasStick_ = 0;
    qint64 atlasStickMs_ = 0;
    qsizetype atlasEvents_ = -1;
    Rml::Vector2i atlasWindow_{0, 0};
#endif
    bool swallowBindingMouseRelease_ = false;
#endif
    QSet<QString> lastPadTokens_;
    QPointF padCarry_;
    bool padConnected_ = false;
    int heldDirection_ = 0;
    qint64 nextRepeatMs_ = 0;
    qint64 lastPadMs_ = 0;
#ifdef _WIN32
    DWORD controllerIndex_ = XUSER_MAX_COUNT;
    qint64 nextScanMs_ = 0;
#endif
#ifdef KNOMIRA_SHELL_ENGINE_PROBE
    KnomiraShellEngineProbe* engineProbe_ = nullptr; // outlives QtMenuWindow
    QString newest_;   // folder of the newest save, empty without one
#endif
#ifdef KNOMIRA_SHELL_WORLD_RENDERER
    std::unique_ptr<MainWindowRenderer> worldRenderer_;
    QString squadStatus_;
    bool designationActive_ = false;
    bool frameChecked_ = false;
    int frameCountdown_ = 30;
    bool worldViewActive_ = false;
    unsigned int selectedFarmTile_ = 0;
    unsigned int recipeShop_ = 0;
    QString recipeId_, recipeMessage_;
    int ingredientSlot_ = 0;
    int recipeQuality_ = 0; // Any
    QMap<int, QString> recipePins_;
    bool startPending_ = false;
    bool worldHudConnected_ = false;
    bool worldIoPending_ = false;
    AutoSnapshotSchedule autoSnapshots_;
    bool worldPointerPressed_ = false;
    bool worldPanning_ = false;
    bool hasWorldPointerPosition_ = false;
    QPointF lastWorldPointerPosition_;
    QPointF worldPressPosition_;
    QPointF lastWorldPanPosition_;
    std::string worldCameraStatus_;
    ColonyWorkOrders orders_;
    ItemLimits limits_;
    WorkerCoverage::Report coverage_;
    quint64 coverageCheck_ = 0;
    QString workNote_, bellNote_;
    GatherManager gather_;
    Gear gear_;
    BuildMenu build_;
    ColonyShelter shelter_;
    FarmManager fields_;
    ColonyAlerts alerts_;
    bool drawingZone_ = false;
    bool drawingMine_ = false;
    MineManager mines_;
    quint64 minesLook_ = 0;
    int drawingPlace_ = 0;    // 1 a defend position, 2 a patrol area
    bool showZones_ = true;   // on this screen only, not saved
    WorkPriorities work_;
    JobsGrid jobs_;
    JobsGrid::Target jobsHover_;
    std::string jobsMessage_;
    bool jobsOpen_ = false;
    SquadGrid grid_;
    SquadBoard board_;
    ResourceBoard stores_;
    GrowManager grow_;
    bool showsResources_ = false;
    quint64 chartDrawn_ = 0;   // hour of the chart on screen
    QString squadsMessage_;
    bool squadsOpen_ = false, squadsHover_ = false, pendingSquadsScroll_ = false;
    int squadsHoverRow_ = 0, squadsHoverCol_ = 0, squadsWidth_ = 0;
    bool pendingJobsScroll_ = false;
    int jobsCell_ = 0;
    int jobsPadHeld_ = 0;
    qint64 jobsPadRepeatMs_ = 0;
    QPointer<Game> planGame_; // Colony the plans above were restored for.
    int historyMode_ = 0, historyPage_ = 0;
    quint64 historyRefresh_ = 0;
    std::string simulationStatus_;
#endif
    std::unique_ptr<QOpenGLContext> glContext_;
    std::unique_ptr<RenderInterface_GL3> renderer_;
    Rml::Context* context_ = nullptr;
    Rml::ElementDocument* document_ = nullptr;
    bool glLoaderInitialised_ = false;
    bool rmlInitialised_ = false;
    bool failed_ = false;
};

void MenuEvents::ProcessEvent(Rml::Event& event) {
    if (!window_) return;
    Rml::Element* element = event.GetCurrentElement();
    if (!element) return;
    const Rml::String& id = element->GetId();

#ifdef KNOMIRA_GAME_SHELL
    // Native mouse input selects bindings directly from geometry in
    // QtMenuWindow::mousePressEvent. Only synthetic/keyboard/controller Click()
    // events are handled here; these never depend on pointer focus.
    if (event.GetType() != "click") return;
    if (window_->IsCapturing()) {
        // The modal owns input. Underlying controls must not activate.
        if (id == "capture_cancel") window_->CancelCapture();
        else if (id == "capture_clear") window_->ClearCapture();
        return;
    }
#endif

    window_->SelectFromClick(id);
    if (id == "quit") {
#ifdef KNOMIRA_GAME_SHELL
        window_->OpenExitConfirm();
#else
        window_->close();
#endif
    } else if (id == "exit_world_probe") {
#ifdef KNOMIRA_SHELL_WORLD_RENDERER
        window_->OpenGameMenu();
#endif
#ifdef KNOMIRA_SHELL_WORLD_RENDERER
    } else if (id == "auto_orders" || id.rfind("history_",0) == 0 || id.rfind("need_",0) == 0 || id.rfind("limit_",0) == 0 || id.rfind("shelter_",0) == 0 || id.rfind("bell_",0) == 0 || id.rfind("work_",0) == 0) {
        window_->ColonyHistory(id);
    } else if (id == "world_pause" || id == "world_resume") {
        window_->SetSimulationPaused(id == "world_pause");
    } else if (id == "world_normal" || id == "world_fast") {
        window_->SetSimulationFast(id == "world_fast");
        window_->SetSimulationPaused(false);
    } else if (id == "world_save_test" || id == "world_reload_test") {
        window_->QueueProbeSaveOperation(id == "world_reload_test");
    } else if (id == "world_save_menu") {
        window_->QueueSaveAndReturnToMenu();
    } else if (id == "world_export") {
        window_->QueueExportSession();
    } else if (id.rfind("game_", 0) == 0) {
        window_->GameMenu(id);
    } else if (id.rfind("opt_", 0) == 0) {
        window_->ChangeOption(id);
    } else if (id.rfind("save_delete_", 0) == 0) {
        window_->DeleteSave(QString::fromStdString(id.substr(12)).toInt());
    } else if (id == "continue_game") {
        window_->QueueContinue();
    } else if (id == "save_import") {
        window_->QueueImportSession();
    } else if (id == "save_library") {
        window_->QueueImportSession(true);
    } else if (id.rfind("tab_", 0) == 0) {
        window_->ShowTab(id.substr(4));
    } else if (id.rfind("pile_", 0) == 0) {
        window_->PileAction(id);
    } else if (id == "ask_yes" || id == "ask_no") {
        window_->Answer(id == "ask_yes");
    } else if (id.rfind("step_", 0) == 0) {
        window_->StepAction(id);
    } else if (id.rfind("family_", 0) == 0) {
        window_->FamilyAction(id);
    } else if (id.rfind("shop_", 0) == 0) {
        window_->OpenShop(QString::fromStdString(id.substr(5)).toUInt());
    } else if (id == "squads_open") {
        window_->OpenSquads();
    } else if (id == "resources_open") {
        window_->OpenResources();
    } else if (id.rfind("build_", 0) == 0) {
        window_->QueueBuildAction(id);
    } else if (id.rfind("fields_", 0) == 0 || id.rfind("grow_", 0) == 0 || id.rfind("mines_", 0) == 0 || id.rfind("zones_", 0) == 0 || id.rfind("alert_", 0) == 0) {
        window_->ColonyFields(id);
    } else if (id == "cycle_farm_crop") {
        window_->CycleFarmCrop();
    } else if (id == "toggle_farm_harvest") {
        window_->ToggleFarmHarvest();
    } else if (id.rfind("recipe_", 0) == 0) {
        window_->QueueRecipe(id);
    } else if (id == "auto_snapshots") {
        window_->ToggleAutoSnapshots();
    } else if (id == "cycle_pasture_animal") {
        window_->CyclePastureAnimal();
#endif
    } else if (id == "new_game") {
#ifdef KNOMIRA_SHELL_WORLD_RENDERER
        window_->ShowEmbarkSetup();
#elif defined(KNOMIRA_SHELL_ENGINE_PROBE)
        window_->StartIsolatedColony();
#else
        window_->SetStatus("New Game: world generation will be wired after simulation bootstrap.");
#endif
    } else if (id == "load_game") {
#ifdef KNOMIRA_GAME_SHELL
        window_->ShowSaveBrowser();
#else
        window_->SetStatus("Qt host: Load Game clicked; saves not connected.");
#endif
    } else if (id == "settings") {
#ifdef KNOMIRA_SHELL_WORLD_RENDERER
        window_->ShowOptions();
#elif defined(KNOMIRA_GAME_SHELL)
        window_->ShowSettings();
#else
        window_->SetStatus("Settings: engine settings adapter not connected yet.");
#endif
#ifdef KNOMIRA_GAME_SHELL
#ifdef KNOMIRA_SHELL_WORLD_RENDERER
    } else if (id == "embark_name" || id == "embark_settlers") {
        window_->ChangeEmbarkOption(id);
    } else if (id == "embark_seed" || id.rfind("atlas_", 0) == 0) {
        window_->AtlasAct(id);
    } else if (id == "embark_start") {
        window_->QueueIsolatedColony();
    } else if (id == "embark_back") {
        window_->BackToMenu();
#endif
    } else if (id == "save_back" || id == "exit_cancel" || id == "controls_back") {
        window_->BackToMenu();
    } else if (id == "controls_reset") {
        window_->ResetControls();
    } else if (id == "capture_cancel") {
        window_->CancelCapture();
    } else if (id == "capture_clear") {
        window_->ClearCapture();
    } else if (id.rfind("controls_tab_", 0) == 0 ||
               id.rfind("controls_device_", 0) == 0) {
        window_->ChangeSettingsView(id);
    } else if (id.rfind("control_", 0) == 0) {
        window_->BeginCapture(id); // Controller/keyboard activation (Click).
    } else if (id == "exit_yes") {
        // Defer close until RmlUi has returned from this event dispatch.
        QMetaObject::invokeMethod(window_, [window = window_] { window->close(); },
                                  Qt::QueuedConnection);
    } else if (id.rfind("save_entry_", 0) == 0) {
        bool valid = false;
        const int index = QString::fromStdString(id.substr(11)).toInt(&valid);
        if (valid) {
#ifdef KNOMIRA_SHELL_WORLD_RENDERER
            window_->QueueLoadFromBrowser(index);
#else
            window_->ShowSaveDetail(index);
#endif
        }
#endif
    }
}

} // namespace

#ifdef KNOMIRA_SHELL_ENGINE_PROBE
namespace {
QFile probeDiagnosticLog;
QMutex probeDiagnosticMutex;

void ProbeDiagnosticMessageHandler(QtMsgType type, const QMessageLogContext& context,
                                   const QString& message) {
    {
        QMutexLocker lock(&probeDiagnosticMutex);
        if (probeDiagnosticLog.isOpen()) {
            QTextStream stream(&probeDiagnosticLog);
            stream << QDateTime::currentDateTimeUtc().toString(Qt::ISODateWithMs)
                   << " [" << int(type) << "] " << message << Qt::endl;
            stream.flush();
        }
    }
    Q_UNUSED(context);
}
}
#endif

int main(int argc, char** argv) {
#ifdef KNOMIRA_SHELL_ENGINE_PROBE
    QApplication application(argc, argv);
#ifdef KNOMIRA_PLAYER
    // Two games at once would write over each other's saves.
    QDir().mkpath(IO::getDataFolder());
    static QLockFile onlyOne(IO::getDataFolder() + QStringLiteral("/running.lock"));
    onlyOne.setStaleLockTime(0);
    if (!onlyOne.tryLock(200)) {
        QMessageBox::information(nullptr, QStringLiteral("Knomira"), QStringLiteral("Knomira is already running."));
        return 0;
    }
    // The log of this run and of the one before it, for a report after a crash.
    QDir().mkpath(IO::getDataFolder());
    const QString logFile = IO::getDataFolder() + QStringLiteral("/log.txt"), earlier = IO::getDataFolder() + QStringLiteral("/log-previous.txt");
    QFile::remove(earlier);
    QFile::rename(logFile, earlier);
    probeDiagnosticLog.setFileName(logFile);
#else
    probeDiagnosticLog.setFileName(QCoreApplication::applicationDirPath() +
                                   QStringLiteral("/knomira-world-probe.log"));
#endif
    if (probeDiagnosticLog.open(QIODevice::WriteOnly | QIODevice::Append | QIODevice::Text))
        qInstallMessageHandler(ProbeDiagnosticMessageHandler);
    else
        qWarning() << "Could not open isolated probe diagnostic log:"
                   << probeDiagnosticLog.fileName();
#else
    QGuiApplication application(argc, argv);
#endif
#ifdef KNOMIRA_GAME_SHELL
    QCoreApplication::setOrganizationName(QStringLiteral("Knomira"));
    QCoreApplication::setApplicationName(QStringLiteral("Knomira"));
#endif
#ifdef KNOMIRA_SHELL_ENGINE_PROBE
    KnomiraShellEngineProbe probe;
    QString engineError;
    if (!probe.prepare(&engineError)) {
        qCritical() << "Engine bootstrap failed:" << engineError;
#ifdef KNOMIRA_PLAYER
        QMessageBox::critical(nullptr, QStringLiteral("Knomira"), engineError);
#endif
        return 2;
    }
#ifdef KNOMIRA_PLAYER
    // For the build server, which has no graphics card: make a colony, save it, load it, and remove it again.
    if (application.arguments().contains(QStringLiteral("--check"))) {
        const bool fine = probe.startNewGame(&engineError, QStringLiteral("Build check"), QStringLiteral("120531")) &&
                          probe.saveTestColony(&engineError) && probe.loadTestColony(&engineError);
        for (const auto& save : findIngnomiaSavesInRoot(probe.saveRoot()))
            if (QString error; save.kingdomName.startsWith(QStringLiteral("Build check"))) probe.deleteSave(save.absolutePath, &error);
        if (!fine) qCritical() << "Check failed:" << engineError;
        else qInfo() << "Check passed, pictures:" << probe.pictures();
        probeDiagnosticLog.flush();
        return fine ? 0 : 3;
    }
#endif
    QtMenuWindow window(&probe);
#else
    QtMenuWindow window;
#endif
#ifdef KNOMIRA_PLAYER
    if (Global::cfg->get("fullscreen").toBool()) window.showFullScreen();
    else window.showMaximized();
#else
    window.show();
#endif
    return application.exec();
}

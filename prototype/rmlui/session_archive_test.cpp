// Asset-free coverage of portable session copies. All files are disposable.
#include "session_archive.h"

#include <QCoreApplication>
#include <QDebug>

namespace {
bool writeFile(const QString& path, const QByteArray& bytes) {
    QFile file(path);
    return file.open(QIODevice::WriteOnly) && file.write(bytes) == bytes.size();
}

QByteArray readFile(const QString& path) {
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) return {};
    return file.readAll();
}
}

int main(int argc, char** argv) {
    QCoreApplication app(argc, argv);
    QTemporaryDir temp;
    if (!temp.isValid()) return 1;
    const QDir root(temp.path());
    const QString source = root.filePath("source");
    if (!root.mkpath("source/nested") || !root.mkdir("exports") || !root.mkdir("imports") ||
        !writeFile(source + "/game.json", "metadata") || !writeFile(source + "/world.dat", "world") ||
        !writeFile(source + "/nested/items.dat", "items")) return 2;
    const QString archive = Knomira::SessionArchive::exportSlot(source, root.filePath("exports"));
    if (archive.isEmpty() || !Knomira::SessionArchive::isArchive(archive)) return 3;
    const QStringList listed = Knomira::SessionArchive::listArchives(root.filePath("exports"));
    if (listed.size() != 1 || listed.first() != archive ||
        !Knomira::SessionArchive::listArchives(root.filePath("missing")).isEmpty()) return 11;
    const QString destination = root.filePath("imports/slot");
    if (!Knomira::SessionArchive::importSlot(archive, destination) ||
        readFile(destination + "/nested/items.dat") != "items" ||
        readFile(destination + "/world.dat") != "world") return 4;
    if (Knomira::SessionArchive::importSlot(archive, destination) ||
        readFile(destination + "/game.json") != "metadata") return 5;
    if (Knomira::SessionArchive::importSlot(archive, archive + "/child") ||
        !Knomira::SessionArchive::exportSlot(source, source).isEmpty()) return 6;
    if (!writeFile(archive + "/" + Knomira::SessionArchive::Marker, "invalid") ||
        Knomira::SessionArchive::importSlot(archive, root.filePath("imports/rejected")) ||
        QFileInfo::exists(root.filePath("imports/rejected"))) return 7;
#ifndef Q_OS_WIN
    // An unsafe nested link must fail without publishing a partial slot.
    if (!writeFile(archive + "/" + Knomira::SessionArchive::Marker, Knomira::SessionArchive::Signature) ||
        !QFile::link(source + "/world.dat", archive + "/nested/link")) return 8;
    if (Knomira::SessionArchive::importSlot(archive, root.filePath("imports/rejected")) ||
        QFileInfo::exists(root.filePath("imports/rejected")) ||
        !QDir(root.filePath("imports")).entryList(QDir::AllEntries | QDir::Hidden | QDir::NoDotAndDotDot)
             .contains(QStringLiteral("slot"))) return 9;
    if (QDir(root.filePath("imports")).entryList(QDir::AllEntries | QDir::Hidden | QDir::NoDotAndDotDot).size() != 1)
        return 10;
#endif
    qInfo() << "PASS: session archive copy, rejection and cleanup";
    return 0;
}

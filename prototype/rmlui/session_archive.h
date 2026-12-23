// Copyright (C) 2026 Knomira contributors.
// Portable copies of probe saves. The caller owns the destination lifetime.
#pragma once

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QTemporaryDir>
#include <QStringList>

namespace Knomira::SessionArchive {
inline constexpr auto Marker = ".knomira-session-archive";
inline constexpr auto Signature = "Knomira session archive 1\n";

inline bool hasSaveFiles(const QString& path) {
    for (const auto* name : {"game.json", "world.dat"}) {
        const QFileInfo file(QDir(path).filePath(QString::fromLatin1(name)));
        if (!file.isFile() || file.isSymLink() || file.isJunction() || file.size() <= 0) return false;
    }
    return true;
}

inline bool isArchive(const QString& path) {
    if (QFileInfo(path).isSymLink() || QFileInfo(path).isJunction()) return false;
    const QFileInfo info(QDir(path).filePath(QString::fromLatin1(Marker)));
    if (!info.isFile() || info.isSymLink() || info.isJunction()) return false;
    QFile marker(info.absoluteFilePath());
    return marker.open(QIODevice::ReadOnly) && marker.read(64) == Signature && marker.atEnd() && hasSaveFiles(path);
}

// Browse one explicitly chosen folder. Never recurse into arbitrary folders.
inline QStringList listArchives(const QString& parent) {
    QStringList result;
    const QDir folder(parent);
    if (!folder.exists()) return result;
    const auto entries = folder.entryInfoList(QDir::Dirs | QDir::NoDotAndDotDot | QDir::NoSymLinks,
                                               QDir::Time);
    for (const auto& entry : entries)
        if (!entry.isJunction() && isArchive(entry.absoluteFilePath()))
            result.push_back(entry.absoluteFilePath());
    return result;
}

inline bool copyContents(const QString& source, const QString& destination) {
    const QString root = QDir(source).canonicalPath();
    if (root.isEmpty() || QFileInfo(source).isSymLink() || QFileInfo(source).isJunction()) return false;
    const QDir from(root);
    const auto entries = from.entryInfoList(QDir::AllEntries | QDir::NoDotAndDotDot | QDir::Hidden | QDir::System);
    for (const auto& entry : entries) {
        if (entry.fileName() == QLatin1String(Marker)) continue;
        if (entry.isSymLink() || entry.isJunction() || !entry.canonicalFilePath().startsWith(root + QLatin1Char('/')))
            return false;
        const QString target = QDir(destination).filePath(entry.fileName());
        if (entry.isDir()) {
            if (!QDir().mkdir(target) || !copyContents(entry.absoluteFilePath(), target)) return false;
        } else if (!entry.isFile() || !QFile::copy(entry.absoluteFilePath(), target)) return false;
    }
    return true;
}

// Creates a new directory only. Existing user files are never overwritten.
inline QString exportSlot(const QString& slot, const QString& parent) {
    const QString source = QDir(slot).canonicalPath();
    const QString destination = QDir(parent).canonicalPath();
    if (source.isEmpty() || destination.isEmpty() || !hasSaveFiles(source) ||
        destination == source || destination.startsWith(source + QLatin1Char('/'))) return {};
    QTemporaryDir archive(QDir(destination).filePath(QStringLiteral("Knomira-XXXXXX")));
    if (!archive.isValid() || !copyContents(source, archive.path())) return {};
    QFile marker(archive.filePath(QString::fromLatin1(Marker)));
    if (!marker.open(QIODevice::WriteOnly) || marker.write(Signature) != qint64(sizeof("Knomira session archive 1\n") - 1)) return {};
    marker.close();
    const QString path = archive.path();
    archive.setAutoRemove(false);
    return path;
}

// Destination must be a new directory beneath a caller-owned temporary root.
inline bool importSlot(const QString& archive, const QString& destination) {
    if (!isArchive(archive) || QFileInfo(destination).exists() || QFileInfo(destination).isSymLink()
        || QFileInfo(destination).isJunction()) return false;
    const QString source = QDir(archive).canonicalPath();
    const QString parent = QFileInfo(destination).dir().canonicalPath();
    if (source.isEmpty() || parent.isEmpty() || parent == source || parent.startsWith(source + QLatin1Char('/')))
        return false;
    // Publish only a complete copy. The staging directory lives beside the
    // destination so the final rename stays on the same filesystem.
    QTemporaryDir staging(QDir(parent).filePath(QStringLiteral(".knomira-import-XXXXXX")));
    if (!staging.isValid()) return false;
    const QString stagedSlot = staging.filePath(QStringLiteral("slot"));
    if (!QDir().mkdir(stagedSlot) || !copyContents(source, stagedSlot) || !hasSaveFiles(stagedSlot))
        return false;
    // QDir::rename refuses an existing destination. Never replace a save.
    return QDir().rename(stagedSlot, destination);
}
} // namespace Knomira::SessionArchive

// Copyright (C) 2026 Knomira contributors.
#pragma once

#include <QString>

class AutoSnapshotSchedule {
public:
    static constexpr qint64 IntervalMs = 5 * 60 * 1000;
    void enable(const QString& folder, qint64 now) { folder_ = folder; next_ = now; }
    void disable() { folder_.clear(); }
    bool enabled() const { return !folder_.isEmpty(); }
    bool due(qint64 now) const { return enabled() && now >= next_; }
    void scheduleNext(qint64 now) { next_ = now + IntervalMs; }
    const QString& folder() const { return folder_; }
private:
    QString folder_;
    qint64 next_ = 0;
};

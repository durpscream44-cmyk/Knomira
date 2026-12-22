// Copyright (C) 2026 Knomira contributors.
#pragma once

#include "../../src/base/db.h"

inline QString nextPastureAnimal(const QString& current) {
    auto ids = DB::ids("Animals");
    ids.sort();
    QStringList eligible;
    for (const auto& id : ids) {
        const auto row = DB::selectRow("Animals", id);
        if (row.value("Pasture").toBool() && row.value("PastureSize").toInt() > 0)
            eligible.append(id);
    }
    if (eligible.isEmpty()) return {};
    const auto index = eligible.indexOf(current);
    return eligible.at((index + 1) % eligible.size());
}

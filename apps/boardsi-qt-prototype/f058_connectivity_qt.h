#pragma once
#include "f051_snapshot_qt.h"
#include <QJsonArray>
#include <QStringList>

namespace f058 {
inline QString report(QJsonObject r, const QString &source, const QJsonObject &port,
                      const QJsonObject &profile, bool readOnly) {
    if (r.value("action") != "preflight-connectivity") return {};
    const auto status = r.take("connectivity_status");
    const auto issues = r.take("issues");
    r.insert("action", "capture-run-snapshot");
    const bool differential = port.value("type") == "Differential";
    if (!f051::validReceipt(r, source, port, profile, readOnly) ||
        (!differential && port.value("type") != "SingleEnded") || !issues.isArray())
        return {};

    const auto rows = issues.toArray();
    if (rows.size() > (differential ? 5 : 2)) return {};
    QStringList lines{
        "Connectivity: " + status.toString() + " / Solver NOT_RUN; Physical SI NOT_RUN",
        "Explicit graph paths only. Missing evidence does not prove an open or isolation.",
        "Port: " + port.value("configuration_id").toString() + " | Sweep: " +
            profile.value("profile_id").toString() + " | Revision: " + profile.value("revision").toString(),
        "Snapshot SHA-256: " + r.value("run_configuration_snapshot_sha256").toString()
    };
    if (status == "BLOCKED") {
        if (rows.size() != 1) return {};
        const auto issue = rows.at(0).toObject();
        if (issue.size() != 1 || issue.value("code") != "INVALID_INPUT") return {};
        lines << "INVALID_INPUT";
    } else {
        if (status != (rows.isEmpty() ? "PASS" : "INDETERMINATE")) return {};
        // F056 orders signal roles first, then references relative to port 1.
        int previous = -1;
        for (const auto &entry : rows) {
            const auto issue = entry.toObject();
            if (issue.size() != 2) return {};
            const auto code = issue.value("code").toString();
            int rank = -1;
            if (code == "MISSING_SIGNAL") {
                const auto role = issue.value("role").toString();
                if (!differential && role == "SINGLE") rank = 0;
                if (differential && role == "POSITIVE") rank = 0;
                if (differential && role == "NEGATIVE") rank = 1;
                lines << code + " / " + role;
            } else if (code == "MISSING_REFERENCE" || code == "DIFFERENT_REFERENCE") {
                rank = issue.value("port").toInt(-1);
                if (rank < 2 || rank > (differential ? 4 : 2)) return {};
                lines << code + " / Port " + QString::number(rank);
            }
            if (rank <= previous) return {};
            previous = rank;
        }
    }
    return lines.join('\n');
}
}

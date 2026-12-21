#pragma once
#include "f051_snapshot_qt.h"
#include <QJsonArray>
#include <QStringList>

namespace f061 {
// Contact order in F059 is signal then reference for each physical port.
inline int contactIndex(const QJsonValue &value, int count) {
    const auto c = value.toObject();
    const int n = c.value("port").toInt(-1);
    const auto role = c.value("role").toString();
    if (c.size() != 2 || n < 1 || n > count || (role != "SIGNAL" && role != "REFERENCE"))
        return -1;
    return 2 * (n - 1) + (role == "REFERENCE" ? 1 : 0);
}
inline QString contactLabel(int index) {
    return "Port " + QString::number(index / 2 + 1) + (index % 2 ? " REFERENCE" : " SIGNAL");
}

inline QString report(QJsonObject r, const QString &source, const QJsonObject &port,
                      const QJsonObject &profile, bool readOnly) {
    if (r.value("action") != "preflight-physical-port") return {};
    const auto status = r.take("physical_port_status");
    const auto issues = r.take("issues");
    r.insert("action", "capture-run-snapshot");
    const bool differential = port.value("type") == "Differential";
    if (!f051::validReceipt(r, source, port, profile, readOnly) ||
        (!differential && port.value("type") != "SingleEnded") || !issues.isArray())
        return {};

    const auto rows = issues.toArray();
    const int count = differential ? 4 : 2;
    // At most C(2n,2) collisions, n layer checks and two differential planes.
    if (rows.size() > (differential ? 34 : 8)) return {};
    QStringList lines{
        "Physical port: " + status.toString() + " / Solver NOT_RUN; Physical SI NOT_RUN",
        "Stored contact points and terminal planes only. No solver authorization.",
        "Port: " + port.value("configuration_id").toString() + " | Sweep: " +
            profile.value("profile_id").toString() + " | Revision: " + profile.value("revision").toString(),
        "Snapshot SHA-256: " + r.value("run_configuration_snapshot_sha256").toString()
    };
    bool blocked = false;
    int previous = -1;
    for (const auto &entry : rows) {
        const auto issue = entry.toObject();
        const auto code = issue.value("code").toString();
        int rank = -1;
        if (code == "INVALID_INPUT") {
            if (rows.size() != 1 || issue.size() != 1) return {};
            blocked = true;
            lines << code;
            break;
        } else if (code == "COINCIDENT_CONTACTS") {
            const int first = contactIndex(issue.value("first"), count);
            const int second = contactIndex(issue.value("second"), count);
            if (issue.size() != 3 || first < 0 || first >= second) return {};
            // Each new contact is compared with all earlier contacts in order.
            rank = second * 8 + first;
            blocked = true;
            lines << code + " / " + contactLabel(first) + " + " + contactLabel(second);
        } else if (code == "CROSS_LAYER") {
            const int n = issue.value("port").toInt(-1);
            if (issue.size() != 2 || n < 1 || n > count) return {};
            rank = 64 + n;
            lines << code + " / Port " + QString::number(n);
        } else if (code == "OFFSET_PLANES" || code == "UNRESOLVED_PLANE") {
            const auto end = issue.value("endpoint").toString();
            if (!differential || issue.size() != 2 || (end != "NEAR" && end != "FAR")) return {};
            rank = end == "NEAR" ? 69 : 70;
            if (code == "OFFSET_PLANES") blocked = true;
            lines << code + " / " + end;
        } else return {};
        if (rank <= previous) return {};
        previous = rank;
    }
    if (status != (blocked ? "BLOCKED" : rows.isEmpty() ? "PASS" : "INDETERMINATE")) return {};
    return lines.join('\n');
}
}

#pragma once
#include "f055_preflight_qt.h"
#include "f058_connectivity_qt.h"
#include "f061_physical_port_qt.h"

namespace f065 {
inline QString report(QJsonObject r, const QString &source, const QJsonObject &port,
                      const QJsonObject &profile, bool readOnly) {
    const auto remaining = f055::physicalChecks().mid(2);
    if (r.value("action") != "assess-solver-readiness" ||
        r.take("physical_not_evaluated") != QJsonValue(QJsonArray::fromStringList(remaining)))
        return {};
    const auto status = r.take("assessment_status");
    const auto input = r.take("input").toObject();
    const auto connectivity = r.take("connectivity").toObject();
    const auto physical = r.take("physical_ports").toObject();
    r.insert("action", "capture-run-snapshot");
    if (!f051::validReceipt(r, source, port, profile, readOnly)) return {};

    // Validate each section against the same capture. No nested identity overrides.
    const auto section = [&](const QJsonObject &fields, const QString &action, auto render) {
        auto receipt = r;
        receipt.insert("action", action);
        for (auto it = fields.constBegin(); it != fields.constEnd(); ++it) {
            if (receipt.contains(it.key())) return QString{};
            receipt.insert(it.key(), it.value());
        }
        return render(receipt, source, port, profile, readOnly);
    };
    const auto a = section(input, "preflight-solver-input", f055::report);
    const auto b = section(connectivity, "preflight-connectivity", f058::report);
    const auto c = section(physical, "preflight-physical-port", f061::report);
    if (a.isEmpty() || b.isEmpty() || c.isEmpty()) return {};

    const auto paths = connectivity.value("connectivity_status");
    const auto contacts = physical.value("physical_port_status");
    const bool blocked = input.value("preflight_status") == "BLOCKED" ||
                         paths == "BLOCKED" || contacts == "BLOCKED";
    const bool incomplete = paths == "INDETERMINATE" || contacts == "INDETERMINATE";
    if (status != (blocked ? "BLOCKED" : incomplete ? "INDETERMINATE" : "PREFLIGHTS_PASSED"))
        return {};
    return QStringList{
        "Assessment: " + status.toString() + " / Solver NOT_RUN; Physical SI NOT_RUN",
        "Preflight evidence only. No solver authorization.",
        "Input: " + input.value("preflight_status").toString() +
            " | Connectivity: " + paths.toString() + " | Physical port: " + contacts.toString(),
        "Not evaluated overall (6): " + remaining.join(", "),
        "\nConnectivity details", b, "\nPhysical port details", c,
        "\nInput details (exclusions apply to input alone)", a
    }.join('\n');
}
}

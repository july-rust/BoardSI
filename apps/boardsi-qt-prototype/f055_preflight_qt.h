#pragma once
#include "f051_snapshot_qt.h"
#include <QJsonArray>
#include <QStringList>

namespace f055 {
inline QStringList physicalChecks() {
    return {"ELECTRICAL_CONNECTIVITY", "PHYSICAL_PORT_VALIDITY", "REFERENCE_PLANE_CONTINUITY",
            "RETURN_PATH", "COUPLED_LINE_EXTRACTION", "VIA_AND_THREE_DIMENSIONAL_MODEL",
            "RLGC_EXTRACTION", "PHYSICAL_SOLVER_MODEL_QUALIFICATION"};
}

// Return no displayable text unless the complete F054 receipt is consistent.
inline QString report(QJsonObject r, const QString &source, const QJsonObject &port,
                      const QJsonObject &profile, bool readOnly) {
    if (r.value("action") != "preflight-solver-input" ||
        r.take("physical_not_evaluated") != QJsonValue(QJsonArray::fromStringList(physicalChecks())))
        return {};
    const auto status = r.take("preflight_status");
    const auto issues = r.take("issues");
    const auto layers = r.take("layer_diagnostics");
    const int total = r.take("layer_count").toInt(-1);
    const int blocked = r.take("blocked_layer_count").toInt(-1);
    const int omitted = r.take("omitted_layer_count").toInt(-1);
    const auto truncated = r.take("diagnostics_truncated");
    r.insert("action", "capture-run-snapshot");
    if (!f051::validReceipt(r, source, port, profile, readOnly) ||
        !issues.isArray() || !layers.isArray() || blocked < 0 || blocked > total ||
        layers.toArray().size() != qMin(128, blocked) || omitted != blocked - qMin(128, blocked) ||
        !truncated.isBool() || truncated.toBool() != (omitted > 0))
        return {};

    const QStringList allowed{"MISSING_STACKUP", "MISSING_COPPER", "MISSING_DIELECTRIC", "FREQUENCY_BOUNDARY"};
    QStringList reasons;
    for (const auto &issue : issues.toArray()) {
        if (!allowed.contains(issue.toString()) || reasons.contains(issue.toString())) return {};
        reasons.append(issue.toString());
    }
    if (reasons.contains("MISSING_STACKUP") != (total == 0) ||
        (total == 0 && (!reasons.contains("MISSING_COPPER") || !reasons.contains("MISSING_DIELECTRIC"))) ||
        (total < 2 && !reasons.contains("MISSING_COPPER") && !reasons.contains("MISSING_DIELECTRIC")) ||
        status != (blocked || !reasons.isEmpty() ? "BLOCKED" : "CHECKS_PASSED"))
        return {};

    QStringList lines{
        status.toString() + " / Solver NOT_RUN; Physical SI NOT_RUN",
        QString("Layers: %1 | Blocked: %2 | Omitted: %3").arg(total).arg(blocked).arg(omitted),
        "Global issues: " + (reasons.isEmpty() ? QString("none") : reasons.join(", ")),
        "Port: " + port.value("configuration_id").toString() + " | Sweep: " +
            profile.value("profile_id").toString() + " | Revision: " + profile.value("revision").toString(),
        "Snapshot SHA-256: " + r.value("run_configuration_snapshot_sha256").toString()
    };
    const QStringList materials{"MISSING_MATERIAL", "UNSUPPORTED_LAYER", "FREQUENCY_BOUNDARY",
                                "MISSING_REQUIRED_DATA", "INVALID_MATERIAL", "OUTSIDE_VALID_BAND",
                                "UNSUPPORTED_LOSS_MODEL"};
    int previous = -1;
    for (const auto &entry : layers.toArray()) {
        const auto layer = entry.toObject();
        const int index = layer.value("layer_index").toInt(-1);
        const auto dim = layer.value("dimensions"), mat = layer.value("material");
        if (layer.size() != 3 || index <= previous || index >= total - omitted ||
            (dim.isNull() && mat.isNull()) ||
            (!dim.isNull() && dim != "MISSING_DIMENSIONS" && dim != "INVALID_DIMENSIONS") ||
            (!mat.isNull() && !materials.contains(mat.toString()))) return {};
        previous = index;
        lines << QString("Layer[%1]  Dimensions: %2 | Material: %3")
                     .arg(index).arg(dim.toString("OK"), mat.toString("OK"));
    }
    lines << "Physical checks not evaluated (8)" << physicalChecks();
    return lines.join('\n');
}
}

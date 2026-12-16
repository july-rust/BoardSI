// F051: bounded scalar F050 receipt validation, not a Solver authorization.
#pragma once
#include <QJsonObject>
#include <QRegularExpression>
#include <QString>

namespace f051 {
inline bool digest(const QJsonValue &v) {
    return v.isString() && QRegularExpression("\\A[0-9a-f]{64}\\z").match(v.toString()).hasMatch();
}
inline bool id(const QJsonValue &v) {
    if(!v.isString())return false;
    bool ok=false;const auto n=v.toString().toULongLong(&ok);
    return ok && n!=0 && QString::number(n)==v.toString();
}
inline bool integer(const QJsonValue &v,int n) {
    return v.isDouble() && v.toDouble()==double(n);
}
inline bool profileValid(const QJsonObject &p) {
    const int n=p.value("point_count").toInt(-1);
    return id(p.value("profile_id")) && p.value("revision").isString() &&
        !p.value("revision").toString().isEmpty() &&
        (p.value("mode")=="Linear" || p.value("mode")=="Logarithmic") &&
        n>=2 && n<=100000 && integer(p.value("point_count"),n) &&
        p.value("include_dc").isBool() && p.value("status")=="CONFIGURED_NOT_RUN";
}
inline bool validReceipt(const QJsonObject &r,const QString &source,
                         const QJsonObject &port,const QJsonObject &profile,bool readOnly) {
    if(r.size()!=22 || !digest(QJsonValue(source)) || !profileValid(profile) ||
       !id(port.value("configuration_id")) || !id(port.value("signal_definition_id")))return false;
    for(const auto &key:{"native_document_sha256","board_model_sha256",
        "run_configuration_snapshot_sha256","port_configuration_digest",
        "signal_definition_digest","frequency_grid_snapshot_sha256"})
        if(!digest(r.value(QString::fromLatin1(key))))return false;
    const int total=profile.value("point_count").toInt()+
        ((profile.value("mode")=="Logarithmic" && profile.value("include_dc").toBool())?1:0);
    return r.value("protocol")=="BSI_NATIVE_FILE_V1" &&
        r.value("action")=="capture-run-snapshot" && r.value("native_document_sha256")==source &&
        integer(r.value("board_model_digest_schema_version"),1) &&
        integer(r.value("run_configuration_snapshot_schema_version"),2) &&
        integer(r.value("frequency_grid_snapshot_schema_version"),1) &&
        r.value("port_configuration_id")==port.value("configuration_id") &&
        r.value("signal_definition_id")==port.value("signal_definition_id") &&
        r.value("frequency_profile_id")==profile.value("profile_id") &&
        r.value("frequency_profile_revision")==profile.value("revision") &&
        integer(r.value("frequency_grid_point_count"),total) &&
        r.value("include_dc").isBool() && r.value("include_dc")==profile.value("include_dc") &&
        r.value("native_read_only").isBool() && r.value("native_read_only").toBool()==readOnly &&
        r.value("drill_evidence_present").isBool() &&
        r.value("run_configuration_status")=="RUN_CONFIGURATION_SNAPSHOT_CAPTURED_NOT_RUN" &&
        r.value("solver_readiness")=="NOT_RUN" && r.value("physical_si")=="NOT_RUN";
}
}

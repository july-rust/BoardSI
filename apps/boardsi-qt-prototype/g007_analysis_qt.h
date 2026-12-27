#pragma once
#include "f051_snapshot_qt.h"
#include <QStringList>
#include <cmath>

namespace g007 {
inline bool closeValue(double actual,double expected) {
    return actual>0 && std::isfinite(actual) && std::abs(actual/expected-1)<=1e-10;
}

inline bool meshValid(const QJsonObject &mesh,int n) {
    if(mesh.size()!=7 || mesh.value("nx").toInt()!=3*n || mesh.value("nz").toInt()!=n ||
       !closeValue(mesh.value("dx_m").toDouble(),0.0008/n))return false;
    for(auto key:{"dielectric_residual","vacuum_residual"}) {
        const double r=mesh.value(key).toDouble(-1);
        if(!(r>=0 && r<=1e-8))return false;
    }
    return true;
}

inline QString report(QJsonObject receipt,const QString &source,const QJsonObject &port,
                      const QJsonObject &profile,bool readOnly,const QString &structure) {
    if(receipt.value("action")!="execute-solver")return {};
    const auto p=receipt.take("result").toObject();
    receipt.insert("action","capture-run-snapshot");
    if(!f051::validReceipt(receipt,source,port,profile,readOnly) ||
       p.value("schema")!="BSI_LOSSLESS_COUPON_V1" || p.value("structure")!=structure ||
       p.value("assumptions")!="2D_LOSSLESS_QUASI_TEM_PEC")return {};
    const bool outer=structure=="microstrip-top" || structure=="microstrip-bottom";
    const auto model=p.value("model").toString();
    if(outer ? model!="PH-07A" : (structure!="stripline" || (model!="PH-05" && model!="PH-06A")))return {};
    const auto boundary=p.value("boundary").toString();
    if(boundary!=(outer?"GROUND_NEUMANN_TOP_SIDES":"TWO_PLANES_NEUMANN_SIDES"))return {};
    const auto trace=p.value("trace").toObject();
    const auto id=trace.value("source_object").toString();
    const auto part=trace.value("part").toString();
    if(id.isEmpty() || !trace.value("part").isString() ||
       (id+part).contains(QRegularExpression("[\\x00-\\x1f\\x7f]")))return {};
    const auto value=[&](const char *key){return p.value(key).toDouble();};
    const double length=value("length_m");
    if(!(length>0 && std::isfinite(length)) || !closeValue(value("width_m"),0.0003) ||
       !closeValue(value("thickness_m"),0.00005) || !closeValue(value("half_span_m"),0.0012) ||
       !closeValue(value("domain_height_m"),0.0008) || !closeValue(value("dk"),3.4) ||
       !closeValue(value("lower_gap_m"),outer?0.0002:model=="PH-05"?0.000375:0.000275) ||
       (outer?!p.value("upper_gap_m").isNull():
        !closeValue(value("upper_gap_m"),model=="PH-05"?0.000375:0.000475)))return {};
    const auto coarse=p.value("coarse").toObject(),fine=p.value("fine").toObject();
    if(!meshValid(coarse,64) || !meshValid(fine,128))return {};
    for(auto key:{"c_f_per_m","c0_f_per_m"}) {
        const double base=coarse.value(key).toDouble();
        if(!(base>0 && std::isfinite(base)) || !closeValue(value(key),fine.value(key).toDouble()) ||
           std::abs(value(key)/base-1)>(outer?0.02:0.015))return {};
    }
    const double c=value("c_f_per_m"),c0=value("c0_f_per_m"),er=c/c0;
    const double l=value("lext_h_per_m"),delay=value("delay_s_per_m");
    if((outer?!(er>1 && er<3.4):std::abs(er/3.4-1)>0.001) ||
       !closeValue(value("epsilon_effective"),er) ||
       !closeValue(l,1.25663706127e-6*8.8541878188e-12/c0) ||
       !closeValue(value("z0_ohm"),std::sqrt(l/c)) || !closeValue(delay,std::sqrt(l*c)) ||
       !closeValue(value("delay_s"),delay*length))return {};

    const auto number=[](double x){return QString::number(x,'g',12);};
    QStringList lines;
    lines << structure+" / "+model+" / 2D lossless quasi-TEM, PEC"
          << "Z0 = "+number(value("z0_ohm"))+" Ω    Total delay = "+number(value("delay_s")*1e12)+" ps"
          << "Delay = "+number(delay*1e9)+" ns/m    Effective permittivity = "+number(er)
          << "C' = "+number(c*1e12)+" pF/m    C0' = "+number(c0*1e12)+" pF/m"
          << "External L' = "+number(l*1e9)+" nH/m"
          << "Length = "+number(length*1e3)+" mm    Dk = "+number(value("dk"))
          << "Width / thickness (µm) = "+number(value("width_m")*1e6)+" / "+number(value("thickness_m")*1e6)
          << "Local gaps (µm) = "+number(value("lower_gap_m")*1e6)+" / "+
             (outer?QString("air"):number(value("upper_gap_m")*1e6))
          << "Boundary = "+boundary;
    for(const auto &m:{coarse,fine})
        lines << QString("%1 × %2   residual (dielectric / vacuum) = ").arg(m.value("nx").toInt())
            .arg(m.value("nz").toInt())+number(m.value("dielectric_residual").toDouble())+" / "+
            number(m.value("vacuum_residual").toDouble());
    lines << "Trace = "+id+" / "+part
          << "Port = "+port.value("configuration_id").toString()+"    Profile = "+
             profile.value("profile_id").toString()+" / "+profile.value("revision").toString()
          << "Document SHA-256 = "+source
          << "Snapshot SHA-256 = "+receipt.value("run_configuration_snapshot_sha256").toString();
    return lines.join('\n');
}
}

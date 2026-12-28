#pragma once
#include "g007_analysis_qt.h"
#include <QHeaderView>
#include <QJsonArray>
#include <QTableWidget>
#include <QVector>

namespace h006 {
inline double rational(const QJsonValue &v) {
    const auto r=v.toObject();
    const double d=r.value("denominator").toString().toDouble();
    bool ok=false;
    const double n=r.value("numerator").toString().toDouble(&ok);
    return ok && d>0 ? n/d : -1;
}

// Preserve row-major port order even for asymmetric test data.
inline QStringList formatPoint(const QJsonObject &point) {
    const auto matrix=point.value("s").toArray();
    if(matrix.size()!=2)return {};
    QStringList cells{QString::number(point.value("frequency_hz").toDouble(),'g',17)};
    for(const auto &row:matrix) {
        const auto entries=row.toArray();
        if(entries.size()!=2)return {};
        for(const auto &entry:entries) {
            const auto z=entry.toArray();
            if(z.size()!=2 || !z.at(0).isDouble() || !z.at(1).isDouble())return {};
            const double x=z.at(0).toDouble(),y=z.at(1).toDouble();
            const double mag=std::hypot(x,y);
            if(!std::isfinite(mag) || mag>1.000001)return {};
            cells << QString::number(mag,'g',10)
                  << (mag==0 ? QStringLiteral("undefined") :
                      QString::number(std::atan2(y,x)*(180.0/std::acos(-1.0)),'f',6));
        }
    }
    return cells;
}

inline QVector<QStringList> validate(QJsonObject receipt,const QJsonObject &capture,
                                     const QString &request,const QJsonObject &port,
                                     const QJsonObject &profile,bool readOnly,const QString &structure) {
    if(request.isEmpty() || receipt.value("action")!="execute-s-parameters" ||
       receipt.take("request_id")!=request)return {};
    const auto sweep=receipt.take("s_parameters").toObject();
    receipt.insert("action","execute-solver");
    if(g007::report(receipt,capture.value("native_document_sha256").toString(),
                    port,profile,readOnly,structure).isEmpty())return {};
    receipt.remove("result");
    receipt.insert("action","capture-run-snapshot");
    if(receipt!=capture || sweep.value("schema")!="BSI_LOSSLESS_TWO_PORT_V1")return {};
    const double ref=sweep.value("reference_ohm").toDouble();
    const auto ports=port.value("ports").toArray();
    if(ports.size()!=2 || !(ref>0 && std::isfinite(ref)))return {};
    for(const auto &p:ports)
        if(!g007::closeValue(ref,rational(p.toObject().value("zref_ohms"))))return {};
    const auto points=sweep.value("points").toArray();
    if(points.size()!=capture.value("frequency_grid_point_count").toInt(-1))return {};
    const bool dc=profile.value("include_dc").toBool();
    const int startIndex=dc && profile.value("mode")=="Logarithmic" ? 1 : 0;
    const double start=rational(profile.value("start_hz")),stop=rational(profile.value("stop_hz"));
    double previous=-1;
    QVector<QStringList> rows;
    for(qsizetype i=0;i<points.size();++i) {
        const auto point=points.at(i).toObject();
        const double hz=point.value("frequency_hz").toDouble(-1);
        if(!std::isfinite(hz) || hz<=previous || (hz==0)!=(dc && i==0) ||
           (i==startIndex && hz!=start && !g007::closeValue(hz,start)) ||
           (i==points.size()-1 && !g007::closeValue(hz,stop)))return {};
        previous=hz;
        const auto cells=formatPoint(point);
        if(cells.isEmpty())return {};
        rows.append(cells);
    }
    return rows;
}

inline QTableWidget *makeTable(QWidget *parent) {
    auto *table=new QTableWidget(0,9,parent);
    table->setObjectName("h006Table");
    QStringList labels{"Frequency (Hz)"};
    for(const auto *s:{"S11","S12","S21","S22"})
        labels << QString("|%1|").arg(s) << QString("%1 (°)").arg(s);
    table->setHorizontalHeaderLabels(labels);
    table->setEditTriggers(QAbstractItemView::NoEditTriggers);
    table->horizontalHeader()->setSectionResizeMode(QHeaderView::ResizeToContents);
    table->setMaximumHeight(210);
    table->hide();
    return table;
}
}

#pragma once
#include "h006_display_qt.h"
#include <QCheckBox>
#include <QComboBox>
#include <QDialog>
#include <QDialogButtonBox>
#include <QFormLayout>
#include <QJsonDocument>
#include <QLineEdit>
#include <QLabel>
#include <QPushButton>

namespace i006 {
struct Request {
    QString mode;
    QJsonObject evidence;
    QStringList arguments() const {
        const auto number=[&](const char *key){return QString::number(evidence.value(key).toDouble(),'g',17);};
        const auto flag=[&](const char *key){return evidence.value(key).toBool()?"true":"false";};
        return {mode,evidence.value("source").toString(),number("temperature_c"),
                flag("dc_properties_supported"),evidence.value("leakage").toString(),
                number("lower_width_m"),evidence.value("upper_width_m").isNull()?
                QStringLiteral("-"):number("upper_width_m"),flag("parallel_at_both_ends")};
    }
};

inline Request prompt(QWidget *parent,bool dual,bool dc) {
    QDialog dialog(parent);
    dialog.setObjectName("i006Dialog");
    dialog.setWindowTitle("Lossy Analysis");
    QFormLayout form(&dialog);
    form.addRow(new QLabel("Uniform current only. No skin effect or dispersion.\nUse documented local return widths (up to 0.0024 m) and material temperature."));
    QComboBox mode,leakage;
    mode.addItem("Conductor only","conductor");
    if(dual)mode.addItem("Conductor and dielectric","combined");
    form.addRow("Loss model",&mode);
    QLineEdit source,temp,lower,upper;
    form.addRow("Evidence source",&source);
    form.addRow("Temperature (°C)",&temp);
    form.addRow("Lower return width (m)",&lower);
    QCheckBox parallel("Returns connected in parallel at both ends");
    if(dual) {
        form.addRow("Upper return width (m)",&upper);
        form.addRow(&parallel);
    }
    QCheckBox supported("DC properties supported");
    form.addRow(&supported);
    leakage.addItems({"unknown","none","finite"});
    form.addRow("DC leakage",&leakage);
    if(dc)form.addRow(new QLabel("DC requires supported properties and no leakage."));
    QDialogButtonBox buttons(QDialogButtonBox::Ok|QDialogButtonBox::Cancel);
    form.addRow(&buttons);
    QObject::connect(&buttons,&QDialogButtonBox::accepted,&dialog,&QDialog::accept);
    QObject::connect(&buttons,&QDialogButtonBox::rejected,&dialog,&QDialog::reject);
    const auto valid=[&]{
        bool ok=false;
        const double t=temp.text().toDouble(&ok);
        const auto width=[](const QLineEdit &edit){
            const double w=edit.text().toDouble();
            return w>0 && w<=0.0024;
        };
        const auto text=source.text().trimmed();
        buttons.button(QDialogButtonBox::Ok)->setEnabled(!text.isEmpty() && text.toUtf8().size()<=512 &&
            ok && std::isfinite(t) && t> -273.15 && width(lower) &&
            (!dual || (width(upper) && parallel.isChecked())) &&
            (!dc || (supported.isChecked() && leakage.currentText()=="none")));
    };
    for(auto *edit:{&source,&temp,&lower,&upper})
        QObject::connect(edit,&QLineEdit::textChanged,&dialog,valid);
    for(auto *box:{&parallel,&supported})QObject::connect(box,&QCheckBox::toggled,&dialog,valid);
    QObject::connect(&leakage,&QComboBox::currentIndexChanged,&dialog,valid);
    valid();
    if(dialog.exec()!=QDialog::Accepted || !buttons.button(QDialogButtonBox::Ok)->isEnabled())return {};
    return {mode.currentData().toString(),{{"source",source.text().trimmed()},
        {"temperature_c",temp.text().toDouble()},{"dc_properties_supported",supported.isChecked()},
        {"leakage",leakage.currentText()},{"lower_width_m",lower.text().toDouble()},
        {"upper_width_m",dual?QJsonValue(upper.text().toDouble()):QJsonValue(QJsonValue::Null)},
        {"parallel_at_both_ends",parallel.isChecked()}}};
}

inline QJsonObject decode(const QByteArray &bytes) {
    if(bytes.size()>=59000 || !bytes.endsWith('\n') || bytes.count('\n')!=1)return {};
    return QJsonDocument::fromJson(bytes).object();
}

inline QVector<QStringList> validate(QJsonObject receipt,const QJsonObject &capture,
    const QString &id,const QJsonObject &port,const QJsonObject &profile,bool readOnly,
    const QString &structure,const Request &request) {
    if(id.isEmpty() || receipt.value("action")!="execute-lossy" || receipt.take("request_id")!=id ||
       receipt.take("structure")!=structure)return {};
    const auto section=receipt.take("section_model").toString();
    const bool dual=structure=="stripline";
    if(dual ? (section!="PH-05" && section!="PH-06A") :
       (section!="PH-07A" || (structure!="microstrip-top" && structure!="microstrip-bottom")))return {};
    const auto data=receipt.take("lossy").toObject();
    receipt.insert("action","capture-run-snapshot");
    const bool combined=request.mode=="combined";
    if(receipt!=capture || !f051::validReceipt(capture,capture.value("native_document_sha256").toString(),
       port,profile,readOnly) || data.value("schema")!="BSI_LOSSY_TWO_PORT_V1" ||
       data.value("model")!="Approximate uniform-current RLGC v1" ||
       data.value("mode")!=request.mode || (combined?!dual:request.mode!="conductor") ||
       data.value("evidence")!=request.evidence || !(data.value("length_m").toDouble()>0))return {};
    const auto ports=port.value("ports").toArray();
    if(ports.size()!=2)return {};
    for(const auto &p:ports)
        if(!g007::closeValue(data.value("reference_ohm").toDouble(),
                            h006::rational(p.toObject().value("zref_ohms"))))return {};
    const auto band=data.value("band_hz").toArray(),points=data.value("points").toArray();
    if(band.size()!=2 || band.at(0).toDouble(-1)<0 || band.at(1).toDouble(-1)>30e9 ||
       points.size()!=capture.value("frequency_grid_point_count").toInt())return {};
    const bool logGrid=profile.value("mode")=="Logarithmic",dc=profile.value("include_dc").toBool();
    const int extra=logGrid && dc ? 1 : 0;
    const double start=h006::rational(profile.value("start_hz")),stop=h006::rational(profile.value("stop_hz"));
    if(start<0 || stop<=start || (logGrid && start==0))return {};
    QVector<QStringList> rows;
    double previous=-1;
    for(qsizetype i=0;i<points.size();++i) {
        const auto point=points.at(i).toObject();
        const double hz=point.value("frequency_hz").toDouble(-1);
        const double fraction=double(i-extra)/double(points.size()-extra-1);
        const double expected=i<extra?0:logGrid?start*std::pow(stop/start,fraction):start+(stop-start)*fraction;
        if(hz<=previous || (hz==0)!=(dc && i==0) || hz<band.at(0).toDouble() || hz>band.at(1).toDouble() ||
           std::abs(hz-expected)>expected*1e-12+(logGrid?0x1p-32:0))return {};
        previous=hz;
        auto cells=h006::formatPoint(point);
        if(cells.isEmpty())return {};
        for(auto key:{"r_ohm_per_m","l_h_per_m","g_s_per_m","c_f_per_m"}) {
            const double value=point.value(key).toDouble(-1);
            const bool zero=QStringLiteral("g_s_per_m")==key && (!combined || hz==0);
            if(!std::isfinite(value) || (zero?value!=0:value<=0))return {};
            cells << QString::number(value,'g',17);
        }
        rows.append(cells);
    }
    return rows;
}
}

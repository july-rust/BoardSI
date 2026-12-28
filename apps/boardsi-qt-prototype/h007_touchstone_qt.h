#pragma once
#include "h006_display_qt.h"
#include <QFileInfo>
#include <QSaveFile>
#include <limits>

namespace h007 {
inline QByteArray number(double x) {
    return QByteArray::number(x,'g',std::numeric_limits<double>::max_digits10);
}

// The caller validates the complete sweep against its capture before encoding.
inline QByteArray encode(const QJsonObject &sweep) {
    const double ref=sweep.value("reference_ohm").toDouble();
    const auto points=sweep.value("points").toArray();
    if(!(ref>0 && std::isfinite(ref)) || points.isEmpty())return {};
    QByteArray bytes="# Hz S RI R "+number(ref)+'\n';
    double previous=-1;
    for(const auto &value:points) {
        const auto point=value.toObject();
        const double hz=point.value("frequency_hz").toDouble(-1);
        if(!std::isfinite(hz) || hz<0 || hz<=previous)return {};
        previous=hz;
        bytes+=number(hz);
        const auto matrix=point.value("s").toArray();
        if(matrix.size()!=2)return {};
        // Touchstone two-port order is column major, unlike the display.
        for(int input=0;input<2;++input) {
            for(const auto &row:matrix) {
                const auto entries=row.toArray();
                if(entries.size()!=2)return {};
                const auto pair=entries.at(input).toArray();
                if(pair.size()!=2)return {};
                for(const auto &part:pair) {
                    if(!part.isDouble() || !std::isfinite(part.toDouble()))return {};
                    bytes+=' ';
                    bytes+=number(part.toDouble());
                }
            }
        }
        bytes+='\n';
    }
    return bytes;
}

template<class Writer>
inline bool save(const QString &path,const QByteArray &bytes,Writer writeBytes) {
    const QFileInfo target(path);
    if(bytes.isEmpty() || !path.endsWith(".s2p",Qt::CaseInsensitive) ||
       target.isSymLink() || (target.exists() && !target.isFile()))return false;
    QSaveFile file(path);
    file.setDirectWriteFallback(false);
    if(!file.open(QIODevice::WriteOnly))return false;
    if(writeBytes(file,bytes)!=bytes.size()) {
        file.cancelWriting();
        return false;
    }
    return file.commit();
}

}
#ifdef BOARDSI_RUNTIME_TEST
#include <QTemporaryDir>
#include <sstream>
#include <locale>
namespace h007 {
inline bool verifyFile(const QString &path,const QJsonObject &expected,double &worst) {
    QFile file(path);
    if(!file.open(QIODevice::ReadOnly))return false;
    std::istringstream lines(file.readAll().toStdString());
    std::string line,tag,unit,type,format,r,extra;
    if(!std::getline(lines,line))return false;
    std::istringstream header(line);
    header.imbue(std::locale::classic());
    double ref;
    if(!(header>>tag>>unit>>type>>format>>r>>ref) || header>>extra ||
       tag!="#" || unit!="Hz" || type!="S" || format!="RI" || r!="R" ||
       ref!=expected.value("reference_ohm").toDouble())return false;
    worst=0;
    const auto points=expected.value("points").toArray();
    for(const auto &value:points) {
        if(!std::getline(lines,line))return false;
        std::istringstream fields(line);
        fields.imbue(std::locale::classic());
        double hz;
        const auto point=value.toObject();
        if(!(fields>>hz) || hz!=point.value("frequency_hz").toDouble())return false;
        const auto s=point.value("s").toArray();
        const auto first=s.at(0).toArray(),second=s.at(1).toArray();
        for(const auto &entry:{first.at(0),second.at(0),first.at(1),second.at(1)}) {
            double x,y;
            if(!(fields>>x>>y))return false;
            const auto z=entry.toArray();
            const double error=std::hypot(x-z.at(0).toDouble(),y-z.at(1).toDouble());
            if(!(error<=1e-12))return false;
            if(error>worst)worst=error;
        }
        if(fields>>extra)return false;
    }
    return !points.isEmpty() && !std::getline(lines,line);
}
}
#endif

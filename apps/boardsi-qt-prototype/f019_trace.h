// Bounded, opt-in timing observation. Never changes the regular F013 gate.
#pragma once
#ifdef BOARDSI_RUNTIME_TEST
#include <QElapsedTimer>
#include <QJsonArray>
#include <QJsonObject>
#include <QVector>
struct F019Trace {
    struct Span { const char *name; qint64 begin; qint64 end; };
    QElapsedTimer clock;
    QVector<Span> spans;
    bool overflow=false;
    explicit F019Trace(bool enabled=true) { if(enabled)spans.reserve(8192); clock.start(); }
    qint64 now() const { return clock.nsecsElapsed()/1000; }
    void record(const char *name,qint64 begin,qint64 end) {
        if(spans.size()>=8192) { overflow=true; return; }
        spans.append(Span{name,begin,end});
    }
    void mark(const char *name) { const auto t=now(); record(name,t,t); }
    QJsonArray json() const {
        QJsonArray result;
        for(const auto &s:spans)
            result.append(QJsonObject{{"phase",QString::fromLatin1(s.name)},
                {"begin_us",s.begin},{"end_us",s.end}});
        return result;
    }
};
inline F019Trace *f019ActiveTrace=nullptr; // GUI thread only; explicit diagnostic CLI only.
struct F019Scope {
    F019Trace *trace=f019ActiveTrace;
    const char *name;
    qint64 begin;
    explicit F019Scope(const char *label):name(label),begin(trace?trace->now():0) {}
    ~F019Scope() { if(trace)trace->record(name,begin,trace->now()); }
    F019Scope(const F019Scope &)=delete;
    F019Scope &operator=(const F019Scope &)=delete;
};
#define BOARDSI_F019_SCOPE(label) F019Scope f019Scope(label)
#else
#define BOARDSI_F019_SCOPE(label) ((void)0)
#endif

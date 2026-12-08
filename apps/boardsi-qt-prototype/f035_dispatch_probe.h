// F035 qualification-only observation of exact Qt WinEventAct dispatch.
// This is not the kernel I/O completion timestamp.
#pragma once
#if defined(BOARDSI_RUNTIME_TEST) && defined(Q_OS_WIN) && defined(Q_PROCESSOR_X86_64)
#include <QApplication>
#include <QEvent>
#include <QJsonObject>
#include <QPointer>
#include <QProcess>
#include <QtCore/qt_windows.h>
#include <cstring>

namespace F035Dispatch {
struct Trace {
    QPointer<QProcess> worker;
    bool active=false, observed=false;
    DWORD tid=0;
    qint64 current=0, dispatch=0, callback=0;
};
inline Trace &trace() {
    static thread_local Trace value;
    return value;
}
inline qint64 tick() {
    LARGE_INTEGER value{};
    return QueryPerformanceCounter(&value) ? value.QuadPart : 0;
}
inline bool enabled() {
    return qEnvironmentVariable("BOARDSI_F035_DISPATCH") == QStringLiteral("1");
}
inline void begin(QProcess *worker) {
    auto &t=trace();
    t=Trace{};
    if(!enabled() || !worker)return;
    t.worker=worker;
    t.tid=GetCurrentThreadId();
    t.active=true;
}
inline void readyRead(QProcess *worker) {
    auto &t=trace();
    if(!t.active || t.observed || t.worker.data()!=worker)return;
    t.observed=true;
    t.dispatch=t.current;
    t.callback=tick();
}
inline QJsonObject end() {
    auto &t=trace();
    QJsonObject result;
    if(t.active) {
        result=QJsonObject{
            {"schema","boardsi-f035-qt-dispatch-v1"},
            {"gui_tid",QString::number(t.tid)},
            {"event","QEvent::WinEventAct"},
            {"dispatch_tick",QString::number(t.dispatch)},
            {"callback_tick",QString::number(t.callback)},
            {"matched",t.observed && t.dispatch>0 && t.callback>=t.dispatch},
            {"native_completion","NOT VERIFIED"}};
    }
    t=Trace{};
    return result;
}
class Application final : public QApplication {
public:
    using QApplication::QApplication;
    bool notify(QObject *receiver,QEvent *event) override {
        auto &t=trace();
        if(!t.active)return QApplication::notify(receiver,event);
        // A nested event must not inherit the outer reader's identity.
        struct Restore {
            Trace &trace;
            qint64 previous;
            ~Restore(){trace.current=previous;}
        } restore{t,t.current};
        t.current=0;
        if(receiver && event && t.worker && receiver->parent()==t.worker.data()
           && event->type()==QEvent::WinEventAct
           && std::strcmp(receiver->metaObject()->className(),"QWindowsPipeReader")==0)
            t.current=tick();
        return QApplication::notify(receiver,event);
    }
};
}
#endif

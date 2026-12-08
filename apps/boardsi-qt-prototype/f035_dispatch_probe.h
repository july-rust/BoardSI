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
// Windows guest-accounted CPU time and cycles, not hardware execution proof.
// Two samples bracket the original F034 send and readyRead marks.
struct CpuSample {
    qint64 before=0, after=0;
    quint64 creation=0, kernel=0, user=0, cycles=0;
    DWORD tid=0;
    bool timeOk=false, cyclesOk=false;
};
struct Trace {
    QPointer<QProcess> worker;
    bool active=false, observed=false;
    DWORD tid=0;
    qint64 current=0, dispatch=0, callback=0;
    CpuSample sendCpu, readyCpu;
    bool cpuEnabled=false, sendSampled=false;
};
inline Trace &trace() {
    static thread_local Trace value;
    return value;
}
inline qint64 tick() {
    LARGE_INTEGER value{};
    return QueryPerformanceCounter(&value) ? value.QuadPart : 0;
}
inline quint64 fileTimeValue(const FILETIME &f) {
    return (quint64(f.dwHighDateTime)<<32) | quint64(f.dwLowDateTime);
}
inline CpuSample sampleCpu() {
    CpuSample s;
    s.before=tick();
    s.tid=GetCurrentThreadId();
    FILETIME creation{}, exit{}, kernel{}, user{};
    s.timeOk=GetThreadTimes(GetCurrentThread(),&creation,&exit,&kernel,&user)!=FALSE;
    if(s.timeOk) {
        s.creation=fileTimeValue(creation);
        s.kernel=fileTimeValue(kernel);
        s.user=fileTimeValue(user);
    }
    ULONG64 cycles=0;
    s.cyclesOk=QueryThreadCycleTime(GetCurrentThread(),&cycles)!=FALSE;
    if(s.cyclesOk) s.cycles=cycles;
    s.after=tick();
    return s;
}
inline QJsonObject cpuJson(const CpuSample &s) {
    return {{"before",QString::number(s.before)},{"after",QString::number(s.after)},
            {"tid",QString::number(s.tid)},{"creation_100ns",QString::number(s.creation)},
            {"kernel_100ns",QString::number(s.kernel)},{"user_100ns",QString::number(s.user)},
            {"cycles",QString::number(s.cycles)},{"time_ok",s.timeOk},{"cycles_ok",s.cyclesOk}};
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
    t.cpuEnabled=qEnvironmentVariable("BOARDSI_F035_CPU")==QStringLiteral("1");
}
inline void beforeSend(QProcess *worker) {
    auto &t=trace();
    if(t.active && t.cpuEnabled && !t.sendSampled && t.worker.data()==worker) {
        t.sendSampled=true;
        t.sendCpu=sampleCpu();
    }
}
inline void readyRead(QProcess *worker) {
    auto &t=trace();
    if(!t.active || t.observed || t.worker.data()!=worker)return;
    t.observed=true;
    t.dispatch=t.current;
    t.callback=tick();
    if(t.cpuEnabled) t.readyCpu=sampleCpu();
}
inline QJsonObject cpuReceipt() {
    const auto &t=trace();
    if(!t.active || !t.cpuEnabled)return {};
    return {{"schema","boardsi-f035-guest-thread-accounting-v1"},
            {"send_sampled",t.sendSampled},{"ready_sampled",t.observed},
            {"send",cpuJson(t.sendCpu)},{"ready",cpuJson(t.readyCpu)},
            {"physical_execution","NOT VERIFIED"},{"native_completion","NOT VERIFIED"}};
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

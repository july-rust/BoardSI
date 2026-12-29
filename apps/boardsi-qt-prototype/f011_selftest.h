// Actual Main Qt and Native Worker qualification; no mock GUI or CAD claim.
#pragma once
#include <QVector>
#include <QPair>
#include <QMap>
#include <QSaveFile>
#include <QAbstractEventDispatcher>
#include <QApplication>
#include <QMessageBox>
#include <QTableWidget>

// Owner-approved provisional F013-only acceptance; preserve 100 ms target.
static constexpr int f013GuiGapLimitMs=200;
static constexpr int f013GuiGapWarningMs=100;
#if defined(Q_OS_MACOS)
#include <libproc.h>
#include <sys/proc_info.h>
#endif

// Samples are lower bounds on the live worker peak, not a claim that no
// higher transient allocation occurred. Windows/Linux expose OS high-water
// values when the worker still exists; macOS samples current resident bytes.
static qint64 f011ResidentSample(qint64 pid,bool highWater=true) {
    if(pid<=0)return -1;
#ifdef Q_OS_WIN
    HANDLE process=OpenProcess(PROCESS_QUERY_INFORMATION|PROCESS_VM_READ,FALSE,DWORD(pid));
    if(!process)return -1;
    PROCESS_MEMORY_COUNTERS counters{};
    counters.cb=sizeof(counters);
    const bool ok=GetProcessMemoryInfo(process,&counters,sizeof(counters));
    CloseHandle(process);
    return ok?qint64(highWater?counters.PeakWorkingSetSize:counters.WorkingSetSize):-1;
#elif defined(Q_OS_MACOS)
    Q_UNUSED(highWater);
    struct proc_taskinfo info{};
    const int result=proc_pidinfo(int(pid),PROC_PIDTASKINFO,0,&info,sizeof(info));
    return result==sizeof(info)?qint64(info.pti_resident_size):-1;
#elif defined(Q_OS_LINUX)
    QFile status(QString("/proc/%1/status").arg(pid));
    if(status.open(QIODevice::ReadOnly)) {
        const auto match=QRegularExpression(
            highWater?"VmHWM:\\s+(\\d+)\\s+kB":"VmRSS:\\s+(\\d+)\\s+kB")
            .match(QString::fromLatin1(status.readAll()));
        if(match.hasMatch())return match.captured(1).toLongLong()*1024;
    }
    return -1;
#else
    Q_UNUSED(highWater);
    return -1;
#endif
}


// F019: independent fresh-process diagnostic; the mandatory F011/F013 suite
// still runs unchanged. A/B changes only per-timer-callback Worker RSS sampling.
static int runF019ColdOpen(const QString &nativeBinary,const QString &file,
                           const QString &fixture,const QString &mode,const QString &output) {
    if((fixture!="1000-trace" && fixture!="10000-trace" && fixture!="10000-mixed") ||
       (mode!="sample" && mode!="no-sample" && mode!="trace-on" && mode!="trace-off"))return 2;
    const bool traceEnabled=mode!="trace-off";
    const bool sampleRss=mode!="no-sample";
    const int count=fixture=="1000-trace"?1000:10000;
    auto digest=[&]() {
        QFile input(file);
        if(!input.open(QIODevice::ReadOnly))return QString();
        QCryptographicHash hash(QCryptographicHash::Sha256);
        if(!hash.addData(&input))return QString();
        return QString::fromLatin1(hash.result().toHex());
    };
    const QString before=digest();
    if(before.size()!=64)return 2;
    PreviewWindow window(QString(),QString(),QString(),QString(),nativeBinary);
    window.show();
    auto *panel=window.nativePanel();
    auto *view=panel->findChild<QGraphicsView *>("f006KiCadArtwork");
    auto *category=panel->findChild<QComboBox *>("f012InspectionCategory");
    auto *inspector=static_cast<F012Inspector *>(category?category->parentWidget():nullptr);
    auto *dispatcher=QAbstractEventDispatcher::instance();
    if(!view || !inspector || !dispatcher)return 2;
    QEventLoop loop;
    QTimer timer;
    timer.setInterval(10); // same default timer type as the existing F013 finish()
    // Same minimal timer oracle in both arms; the disabled arm allocates no
    // phase timeline, installs no dispatcher hooks and records no phase spans.
    QVector<qint64> callbackTimes;
    callbackTimes.reserve(8192);
    bool callbackOverflow=false;
    F019Trace trace(traceEnabled);
    f019ActiveTrace=traceEnabled?&trace:nullptr;
    if(traceEnabled) {
        QObject::connect(dispatcher,&QAbstractEventDispatcher::aboutToBlock,&loop,[&] {
            trace.mark("dispatcher_about_to_block");
        });
        QObject::connect(dispatcher,&QAbstractEventDispatcher::awake,&loop,[&] {
            trace.mark("dispatcher_awake");
        });
    }
    qint64 arm=0,last=0,maximum=-1,worstBegin=0,worstEnd=0,rss=-1;
    int callbacks=0;
    bool timedOut=false;
    QObject::connect(&timer,&QTimer::timeout,&loop,[&] {
        const auto now=trace.now();
        const auto gap=(now-arm)/1000-(last-arm)/1000;
        if(gap>maximum) { maximum=gap; worstBegin=last; worstEnd=now; }
        last=now;
        ++callbacks;
        if(callbackTimes.size()<8192)callbackTimes.append(now);
        else callbackOverflow=true;
        if(traceEnabled)trace.record("timer_callback",now,now);
        if(sampleRss) {
            F019Scope sample("rss_sample");
            rss=qMax(rss,f011ResidentSample(panel->workerPidForTest()));
        }
        timedOut=now-arm>120000000;
        if((!panel->busy() && !panel->artworkPaintPendingForTest()) || timedOut)loop.quit();
    });
    const auto start=trace.now();
    bool started=false;
    {
        F019Scope synchronous("open_candidate");
        started=window.openNativeCandidate(file);
    }
    arm=trace.now();last=arm;
    if(started && (panel->busy() || panel->artworkPaintPendingForTest())) {
        timer.start();loop.exec();timer.stop();
    }
    const auto finish=trace.now();
    f019ActiveTrace=nullptr;
    QObject::disconnect(dispatcher,nullptr,&loop,nullptr);
    const auto ready=panel->openSessionReceiptForTest();
    const bool accepted=started && !timedOut && !panel->busy() &&
        !panel->artworkPaintPendingForTest() && panel->loadedPath()==file &&
        panel->status().startsWith("COMPLETED") && inspector->inspectionSessionReadyForTest() &&
        inspector->inspectionWorkerPidForTest()>0 && ready.value("native_loads").toInt(-1)==1 &&
        view->isVisible() && view->viewport()->updatesEnabled() && view->isInteractive() &&
        view->scene() && view->scene()->items().size()==count;
    const QString after=digest();
    const bool valid=accepted && callbacks>0 && !trace.overflow && !callbackOverflow && before==after;
    QJsonArray callbackReceipt;
    for(const auto timestamp:callbackTimes)callbackReceipt.append(timestamp);
    const QJsonObject receipt{
        {"schema","boardsi-f019-cold-open-v1"},{"source_sha",qEnvironmentVariable("BOARDSI_SOURCE_HEAD_SHA")},
        {"fixture",fixture},{"mode",mode},{"fixture_sha_before",before},{"fixture_sha_after",after},
        {"qt_backend",QGuiApplication::platformName()},{"qt_version",QString::fromLatin1(qVersion())},
        {"host_arch",QSysInfo::currentCpuArchitecture()},{"pid",QCoreApplication::applicationPid()},
        {"accepted",accepted},{"native_loads",ready.value("native_loads")},{"callbacks",callbacks},
        {"timeline_overflow",trace.overflow},{"timed_out",timedOut},
        {"trace_enabled",traceEnabled},{"callback_overflow",callbackOverflow},
        {"callback_timestamps_us",callbackReceipt},
        {"start_us",start},{"arm_us",arm},{"finish_us",finish},
        {"worst_begin_us",worstBegin},{"worst_end_us",worstEnd},{"max_gap_ms",maximum},
        {"cold_open_ms",(finish-start)/1000},{"worker_sampled_rss_bytes",rss},
        {"cold_gui_gate_pass",maximum>=0 && maximum<=f013GuiGapLimitMs},
        {"gui_timer_gap_limit_ms",f013GuiGapLimitMs},
        {"cold_open_gate_pass",(finish-start)/1000<=20000},
        {"phase_maxima",panel->openSlicesForTest()},{"timeline",trace.json()},
        {"physical_si","NOT_RUN"},{"diagnostic_valid",valid}};
    QSaveFile out(output);
    const auto bytes=QJsonDocument(receipt).toJson(QJsonDocument::Compact);
    if(!out.open(QIODevice::WriteOnly) || out.write(bytes)!=bytes.size() || !out.commit())return 2;
    return valid?0:1;
}

static bool f011StreamNegativeSelftest() {
    const QString token="0123456789abcdef0123456789abcdef";
    auto frame=[&](QJsonObject obj) {
        obj.insert("protocol","BSI_ARTWORK_STREAM_V1");
        obj.insert("request",token);
        return QJsonDocument(obj).toJson(QJsonDocument::Compact)+"\n";
    };
    const auto begin=frame(QJsonObject{{"kind","begin"},{"item_count",1},
        {"receipt",QJsonObject{{"artwork_status","RENDERABLE"},
                               {"artwork",QJsonObject{{"units","integer-nm"}}}}}});
    const auto batch=frame(QJsonObject{{"kind","batch"},{"sequence",0},
        {"items",QJsonArray{QJsonObject{{"id","trace/1"}}}}});
    const auto digest=QString::fromLatin1(QCryptographicHash::hash(
        begin+batch,QCryptographicHash::Sha256).toHex());
    const auto end=frame(QJsonObject{{"kind","end"},{"batch_count",1},
        {"item_count",1},{"sha256",digest}});
    const auto good=begin+batch+end;
    F011ArtworkStream decoder;
    QJsonObject receipt;
    decoder.reset(token);
    for(qsizetype n=0;n<good.size();n+=7)
        if(!decoder.feed(good.mid(n,7)))return false;
    if(!decoder.finish(receipt) ||
       receipt.value("artwork").toObject().value("items").toArray().size()!=1)return false;
    QByteArray wrongRequest=good;
    wrongRequest.replace(token.toLatin1(),QByteArray(32,'a'));
    QByteArray wrongSequence=batch;
    wrongSequence.replace("\"sequence\":0","\"sequence\":1");
    QByteArray wrongHash=end;
    wrongHash.replace(digest.toLatin1(),QByteArray(64,'0'));
    for(const auto &bad:{begin+end,begin+batch+batch+end,begin+wrongSequence+end,
                         wrongRequest,begin+batch+wrongHash,good+"x",begin+batch,
                         QByteArray(60000,'x')}) {
        decoder.reset(token);
        if(decoder.feed(bad) && decoder.finish(receipt))return false;
    }
    return true;
}

// Run in a separate real window after inherited F011 measurements; no shadowed locals.
static bool runF036MaterialQualification(const QString &nativeBinary,
                                         const QTemporaryDir &dir,
                                         QJsonObject &f036Evidence) {
    PreviewWindow window(QString(),QString(),QString(),QString(),nativeBinary);
    window.show();
    auto *panel=window.nativePanel();
    auto *toggle=panel->findChild<QPushButton *>("f012InspectorToggle");
    auto *category=panel->findChild<QComboBox *>("f012InspectionCategory");
    auto *query=panel->findChild<QPushButton *>("f012InspectionQuery");
    auto *status=panel->findChild<QLabel *>("f012InspectionStatus");
    auto *inspector=static_cast<F012Inspector *>(category?category->parentWidget():nullptr);
    if(!toggle || !category || !query || !status || !inspector)return false;
    const auto file=dir.filePath("f036-original.bsi"), target=dir.filePath("f036-edited.bsi");
    QProcess seed;
    auto env=QProcessEnvironment::systemEnvironment();
    env.remove("BOARDSI_ARTWORK_REQUEST");
    seed.setProcessEnvironment(env);
    seed.start(nativeBinary,{"f036-seed",file});
    if(!seed.waitForStarted(15000) || !seed.waitForFinished(60000) ||
       seed.exitStatus()!=QProcess::NormalExit || seed.exitCode()!=0) {
        qCritical()<<"F043 FAIL seed"<<seed.errorString()<<seed.exitStatus()<<seed.exitCode()
                   <<"file"<<file<<"stdout"<<seed.readAllStandardOutput()<<"stderr"<<seed.readAllStandardError();
        return false;
    }
    qInfo()<<"F043 seed PASS"<<file<<QFileInfo::exists(file);
    const auto digestOf=[](const QString &path){
        QFile f(path);
        if(!f.open(QIODevice::ReadOnly))return QByteArray();
        QCryptographicHash hash(QCryptographicHash::Sha256);
        return hash.addData(&f)?hash.result():QByteArray();
    };
    const auto before=digestOf(file);
    auto *fields=panel->findChild<QTreeWidget *>("f012InspectionFields");
    auto *edit=panel->findChild<QPushButton *>("f036MaterialEdit");
    if(before.size()!=32 || !fields || !edit)return false;
    const auto until=[&](const std::function<bool()> &condition){
        if(condition())return true;
        QEventLoop loop;QTimer timer;QElapsedTimer clock;clock.start();timer.setInterval(5);
        QObject::connect(&timer,&QTimer::timeout,&loop,[&]{
            if(condition() || clock.elapsed()>=12000)loop.quit();
        });
        timer.start();loop.exec();timer.stop();return condition();
    };
    const auto select=[&]{
        if(!toggle->isChecked())toggle->click();
        category->setCurrentIndex(category->findData("materials"));
        query->click();
        if(!until([&]{return query->isEnabled() && fields->topLevelItemCount()==1 &&
                              status->text().startsWith("Native snapshot /");}))return false;
        fields->setCurrentItem(fields->topLevelItem(0));
        return !inspector->selectedMaterial().isEmpty() && edit->isEnabled();
    };
    const auto finish=[&]{
        return until([&]{return !panel->busy();}) &&
            panel->status().startsWith("COMPLETED");
    };
    if(!window.openNativeCandidate(file) || !finish() || !select())return false;
    bool cancelled=false;
    QTimer::singleShot(0,panel,[&]{
        if(auto *dialog=panel->findChild<QDialog *>("f036MaterialDialog")) {
            cancelled=true;dialog->reject();
        }
    });
    edit->click();
    if(!cancelled || panel->busy() || digestOf(file)!=before ||
       QFileInfo::exists(target) || inspector->selectedMaterial().isEmpty())return false;
    // Drive the actual editor acceptance path; only the file chooser's
    // destination is injected in the qualification build.
    panel->setMaterialTargetForTest(target);
    bool accepted=false;
    QTimer::singleShot(0,panel,[&]{
        auto *dialog=panel->findChild<QDialog *>("f036MaterialDialog");
        if(!dialog)return;
        auto *dk=dialog->findChild<QLineEdit *>("f036Dk");
        auto *df=dialog->findChild<QLineEdit *>("f036Df");
        auto *doc=dialog->findChild<QLineEdit *>("f036Document");
        auto *rev=dialog->findChild<QLineEdit *>("f036Revision");
        if(!dk || !df || !doc || !rev){dialog->reject();return;}
        dk->setText("4.2");df->setText("0.015");doc->setText("synthetic-datasheet");rev->setText("A");
        accepted=true;dialog->accept();
    });
    edit->click();
    if(!accepted || !finish() || panel->loadedPath()!=target || digestOf(file)!=before)return false;
    if(!window.openNativeCandidate(target) || !finish() || !select())return false;
    const auto row=inspector->selectedMaterial();
    const auto dk=row.value("dk").toObject(), df=row.value("df").toObject();
    if(dk.value("state")!="ASSUMED" || df.value("state")!="ASSUMED" ||
       dk.value("value").toDouble()!=4.2 || df.value("value").toDouble()!=0.015 ||
       dk.value("source").toObject().value("document")!="synthetic-datasheet" ||
       df.value("source").toObject().value("revision")!="A")return false;
    panel->forget();
    if(!until([&]{return inspector->inspectionIdleForTest();}))return false;
    f036Evidence={{"dialog_cancel",true},{"dialog_accept",true},{"save_as",true},
                  {"source_unchanged",true},{"reopen_exact",true}};
    qInfo()<<"F036 actual Main Qt Material selection, dialog cancel/accept, Save As and reopen PASS";

    return true;
}

static bool runF037ThicknessQualification(const QString &nativeBinary,
                                         const QTemporaryDir &dir,
                                         QJsonObject &f037Evidence) {
    PreviewWindow window(QString(),QString(),QString(),QString(),nativeBinary);
    window.show();
    auto *panel=window.nativePanel();
    auto *toggle=panel->findChild<QPushButton *>("f012InspectorToggle");
    auto *category=panel->findChild<QComboBox *>("f012InspectionCategory");
    auto *query=panel->findChild<QPushButton *>("f012InspectionQuery");
    auto *status=panel->findChild<QLabel *>("f012InspectionStatus");
    auto *inspector=static_cast<F012Inspector *>(category?category->parentWidget():nullptr);
    if(!toggle || !category || !query || !status || !inspector)return false;
    const auto file=dir.filePath("f037-original.bsi"), target=dir.filePath("f037-edited.bsi");
    QProcess seed;
    auto env=QProcessEnvironment::systemEnvironment();
    env.remove("BOARDSI_ARTWORK_REQUEST");
    seed.setProcessEnvironment(env);
    seed.start(nativeBinary,{"f036-seed",file});
    if(!seed.waitForStarted(15000) || !seed.waitForFinished(60000) ||
       seed.exitStatus()!=QProcess::NormalExit || seed.exitCode()!=0) {
        qCritical()<<"F043 FAIL seed"<<seed.errorString()<<seed.exitStatus()<<seed.exitCode()
                   <<"file"<<file<<"stdout"<<seed.readAllStandardOutput()<<"stderr"<<seed.readAllStandardError();
        return false;
    }
    qInfo()<<"F043 seed PASS"<<file<<QFileInfo::exists(file);
    const auto digestOf=[](const QString &path){
        QFile f(path);
        if(!f.open(QIODevice::ReadOnly))return QByteArray();
        QCryptographicHash hash(QCryptographicHash::Sha256);
        return hash.addData(&f)?hash.result():QByteArray();
    };
    const auto before=digestOf(file);
    auto *fields=panel->findChild<QTreeWidget *>("f012InspectionFields");
    auto *edit=panel->findChild<QPushButton *>("f037ThicknessEdit");
    if(before.size()!=32 || !fields || !edit)return false;
    const auto until=[&](const std::function<bool()> &condition){
        if(condition())return true;
        QEventLoop loop;QTimer timer;QElapsedTimer clock;clock.start();timer.setInterval(5);
        QObject::connect(&timer,&QTimer::timeout,&loop,[&]{
            if(condition() || clock.elapsed()>=12000)loop.quit();
        });
        timer.start();loop.exec();timer.stop();return condition();
    };
    const auto select=[&]{
        if(!toggle->isChecked())toggle->click();
        category->setCurrentIndex(category->findData("layers"));
        query->click();
        if(!until([&]{return query->isEnabled() && fields->topLevelItemCount()==2 &&
                              status->text().startsWith("Native snapshot /");}))return false;
        fields->setCurrentItem(fields->topLevelItem(1));
        return !inspector->selectedDielectricLayer().isEmpty() && edit->isEnabled();
    };
    const auto finish=[&]{
        return until([&]{return !panel->busy();}) &&
            panel->status().startsWith("COMPLETED");
    };
    if(!window.openNativeCandidate(file) || !finish() || !select())return false;
    bool cancelled=false;
    QTimer::singleShot(0,panel,[&]{
        if(auto *dialog=panel->findChild<QDialog *>("f037ThicknessDialog")) {
            cancelled=true;dialog->reject();
        }
    });
    edit->click();
    if(!cancelled || panel->busy() || digestOf(file)!=before ||
       QFileInfo::exists(target) || inspector->selectedDielectricLayer().isEmpty())return false;
    // Drive the actual editor acceptance path; only the file chooser's
    // destination is injected in the qualification build.
    panel->setThicknessTargetForTest(target);
    bool accepted=false;
    QTimer::singleShot(0,panel,[&]{
        auto *dialog=panel->findChild<QDialog *>("f037ThicknessDialog");
        if(!dialog)return;
        auto *thickness=dialog->findChild<QLineEdit *>("f037ThicknessMm");
        auto *doc=dialog->findChild<QLineEdit *>("f037Document");
        auto *rev=dialog->findChild<QLineEdit *>("f037Revision");
        auto *buttons=dialog->findChild<QDialogButtonBox *>();
        if(!thickness || !doc || !rev || !buttons){dialog->reject();return;}
        thickness->setText("0");doc->setText("synthetic-datasheet");rev->setText("A");
        if(buttons->button(QDialogButtonBox::Ok)->isEnabled()){dialog->reject();return;}
        thickness->setText("0.125");
        if(!buttons->button(QDialogButtonBox::Ok)->isEnabled()){dialog->reject();return;}
        accepted=true;dialog->accept();
    });
    edit->click();
    if(!accepted || !finish() || panel->loadedPath()!=target || digestOf(file)!=before)return false;
    if(!window.openNativeCandidate(target) || !finish() || !select())return false;
    const auto row=inspector->selectedDielectricLayer();
    const auto thickness=row.value("thickness_m").toObject();
    const auto value=thickness.value("value").toObject();
    if(thickness.value("state")!="ASSUMED" ||
       value.value("numerator")!="1" || value.value("denominator")!="8000" ||
       thickness.value("source").toObject().value("document")!="synthetic-datasheet" ||
       thickness.value("source").toObject().value("revision")!="A")return false;
    panel->forget();
    if(!until([&]{return inspector->inspectionIdleForTest();}))return false;
    f037Evidence={{"dialog_cancel",true},{"dialog_accept",true},{"save_as",true},
                  {"source_unchanged",true},{"reopen_exact",true}};
    qInfo()<<"F037 actual Main Qt Thickness selection, dialog cancel/accept, Save As and reopen PASS";

    return true;
}

static bool runF038StackupReflowQualification(const QString &nativeBinary,
                                             const QTemporaryDir &dir,
                                             QJsonObject &f038Evidence) {
    PreviewWindow window(QString(),QString(),QString(),QString(),nativeBinary);
    window.resize(1024,768);
    window.show();
    auto *panel=window.nativePanel();
    auto *toggle=panel->findChild<QPushButton *>("f012InspectorToggle");
    auto *category=panel->findChild<QComboBox *>("f012InspectionCategory");
    auto *query=panel->findChild<QPushButton *>("f012InspectionQuery");
    auto *status=panel->findChild<QLabel *>("f012InspectionStatus");
    auto *inspector=static_cast<F012Inspector *>(category?category->parentWidget():nullptr);
    if(!toggle || !category || !query || !status || !inspector)return false;
    const auto file=dir.filePath("f038-original.bsi"), target=dir.filePath("f038-reflowed.bsi");
    QProcess seed;
    auto env=QProcessEnvironment::systemEnvironment();
    env.remove("BOARDSI_ARTWORK_REQUEST");
    seed.setProcessEnvironment(env);
    seed.start(nativeBinary,{"f038-seed",file});
    if(!seed.waitForStarted(15000) || !seed.waitForFinished(60000) ||
       seed.exitStatus()!=QProcess::NormalExit || seed.exitCode()!=0)return false;
    const auto digestOf=[](const QString &path){
        QFile f(path);
        if(!f.open(QIODevice::ReadOnly))return QByteArray();
        QCryptographicHash hash(QCryptographicHash::Sha256);
        return hash.addData(&f)?hash.result():QByteArray();
    };
    const auto before=digestOf(file);
    auto *fields=panel->findChild<QTreeWidget *>("f012InspectionFields");
    auto *edit=panel->findChild<QPushButton *>("f038StackupReflow");
    if(before.size()!=32 || !fields || !edit)return false;
    const auto until=[&](const std::function<bool()> &condition){
        if(condition())return true;
        QEventLoop loop;QTimer timer;QElapsedTimer clock;clock.start();timer.setInterval(5);
        QObject::connect(&timer,&QTimer::timeout,&loop,[&]{
            if(condition() || clock.elapsed()>=12000)loop.quit();
        });
        timer.start();loop.exec();timer.stop();return condition();
    };
    const auto select=[&]{
        if(!toggle->isChecked())toggle->click();
        category->setCurrentIndex(category->findData("layers"));
        query->click();
        if(!until([&]{return query->isEnabled() && fields->topLevelItemCount()==5 &&
                              status->text().startsWith("Native snapshot /");}))return false;
        fields->setCurrentItem(fields->topLevelItem(1));
        return !inspector->selectedDielectricLayerForReflow().isEmpty() && edit->isEnabled();
    };
    const auto finish=[&]{
        return until([&]{return !panel->busy();}) &&
            panel->status().startsWith("COMPLETED");
    };
    if(!window.openNativeCandidate(file) || !finish() || !select())return false;
    bool cancelled=false;
    QTimer::singleShot(0,panel,[&]{
        if(auto *dialog=panel->findChild<QDialog *>("f038StackupReflowDialog")) {
            cancelled=true;dialog->reject();
        }
    });
    edit->click();
    if(!cancelled || panel->busy() || digestOf(file)!=before ||
       QFileInfo::exists(target) || inspector->selectedDielectricLayerForReflow().isEmpty())return false;

    panel->setReflowTargetForTest(target);
    bool accepted=false, previewExact=false, stalePreviewRejected=false;
    QTimer::singleShot(0,panel,[&]{
        auto *dialog=panel->findChild<QDialog *>("f038StackupReflowDialog");
        if(!dialog)return;
        auto *thickness=dialog->findChild<QLineEdit *>("f038ThicknessMm");
        auto *doc=dialog->findChild<QLineEdit *>("f038Document");
        auto *rev=dialog->findChild<QLineEdit *>("f038Revision");
        auto *preview=dialog->findChild<QPushButton *>("f038Preview");
        auto *previewText=dialog->findChild<QPlainTextEdit *>("f038PreviewResult");
        auto *buttons=dialog->findChild<QDialogButtonBox *>();
        if(!thickness || !doc || !rev || !preview || !previewText || !buttons) {
            dialog->reject();return;
        }
        thickness->setText("0.125");
        doc->setText("synthetic-stackup-source");
        rev->setText("A");
        // Mutate an input while the preview Worker is in flight. The old
        // result must not authorize Save As for the changed request.
        qputenv("BOARDSI_F038_PREVIEW_DELAY_MS","250");
        QTimer::singleShot(0,dialog,[rev]{rev->setText("B");});
        preview->click();
        qunsetenv("BOARDSI_F038_PREVIEW_DELAY_MS");
        stalePreviewRejected=!buttons->button(QDialogButtonBox::Ok)->isEnabled() &&
            previewText->toPlainText().contains("inputs changed");
        if(!stalePreviewRejected){dialog->reject();return;}
        rev->setText("A");
        preview->click();
        const auto text=previewText->toPlainText();
        const bool compactLayout=dialog->width()<=1024 && dialog->height()<=768 &&
            dialog->rect().contains(buttons->geometry()) &&
            dialog->rect().contains(previewText->geometry()) &&
            buttons->isVisible() && previewText->isVisible();
        previewExact=compactLayout && buttons->button(QDialogButtonBox::Ok)->isEnabled() &&
            text.contains("1/6250 m") && text.contains("39/200000 m") &&
            text.contains("79/200000 m") && text.contains("43/100000 m") &&
            text.contains("Dielectric(Core) | Thickness ASSUMED / 1/10000 m -> ASSUMED / 1/8000 m") &&
            text.contains("MISSING -> ASSUMED / 79/200000 m | DERIVED_ASSUMED") &&
            text.contains("Copper | Thickness CONFIRMED / 7/200000 m -> CONFIRMED / 7/200000 m") &&
            text.contains("Previous total: 81/200000 m") &&
            text.contains("Thickness delta: 1/40000 m");
        if(!previewExact){dialog->reject();return;}
        accepted=true;
        buttons->button(QDialogButtonBox::Ok)->click();
    });
    edit->click();
    if(!accepted || !previewExact || !finish() || panel->loadedPath()!=target ||
       digestOf(file)!=before)return false;
    if(!window.openNativeCandidate(target) || !finish() || !select())return false;
    const auto checkLayer=[&](int index,const QString &numerator,const QString &denominator){
        const auto row=fields->topLevelItem(index)->data(0,Qt::UserRole+2).value<QJsonObject>();
        const auto z=row.value("z_m").toObject();
        const auto value=z.value("value").toObject();
        return z.value("state")=="ASSUMED" &&
            value.value("numerator").toString()==numerator &&
            value.value("denominator").toString()==denominator;
    };
    const auto selected=inspector->selectedDielectricLayerForReflow();
    const auto selectedThickness=selected.value("thickness_m").toObject();
    const auto selectedValue=selectedThickness.value("value").toObject();
    if(selectedThickness.value("state")!="ASSUMED" ||
       selectedValue.value("numerator").toString()!="1" ||
       selectedValue.value("denominator").toString()!="8000" ||
       !checkLayer(2,"1","6250") || !checkLayer(3,"39","200000") ||
       !checkLayer(4,"79","200000"))return false;
    panel->forget();
    if(!until([&]{return inspector->inspectionIdleForTest();}))return false;
    f038Evidence={{"dialog_cancel",true},{"stale_preview_rejected",stalePreviewRejected},
                  {"exact_preview",true},{"dialog_accept",true},{"save_as",true},
                  {"source_unchanged",true},{"reopen_exact",true}};
    qInfo()<<"F038 actual Main Qt exact Stackup Z preview, reflow, Save As and reopen PASS";
    return true;
}

static bool runF039CopperQualification(const QString &nativeBinary,
                                             const QTemporaryDir &dir,
                                             QJsonObject &f039Evidence) {
    PreviewWindow window(QString(),QString(),QString(),QString(),nativeBinary);
    window.show();
    auto *panel=window.nativePanel();
    auto *toggle=panel->findChild<QPushButton *>("f012InspectorToggle");
    auto *category=panel->findChild<QComboBox *>("f012InspectionCategory");
    auto *query=panel->findChild<QPushButton *>("f012InspectionQuery");
    auto *status=panel->findChild<QLabel *>("f012InspectionStatus");
    auto *inspector=static_cast<F012Inspector *>(category?category->parentWidget():nullptr);
    if(!toggle || !category || !query || !status || !inspector)return false;
    const auto file=dir.filePath("f039-original.bsi"), target=dir.filePath("f039-reflowed.bsi");
    QProcess seed;
    auto env=QProcessEnvironment::systemEnvironment();
    env.remove("BOARDSI_ARTWORK_REQUEST");
    seed.setProcessEnvironment(env);
    seed.start(nativeBinary,{"f039-seed",file});
    if(!seed.waitForStarted(15000) || !seed.waitForFinished(60000) ||
       seed.exitStatus()!=QProcess::NormalExit || seed.exitCode()!=0)return false;
    const auto digestOf=[](const QString &path){
        QFile f(path);
        if(!f.open(QIODevice::ReadOnly))return QByteArray();
        QCryptographicHash hash(QCryptographicHash::Sha256);
        return hash.addData(&f)?hash.result():QByteArray();
    };
    const auto before=digestOf(file);
    auto *fields=panel->findChild<QTreeWidget *>("f012InspectionFields");
    auto *edit=panel->findChild<QPushButton *>("f038StackupReflow");
    if(before.size()!=32 || !fields || !edit)return false;
    const auto until=[&](const std::function<bool()> &condition){
        if(condition())return true;
        QEventLoop loop;QTimer timer;QElapsedTimer clock;clock.start();timer.setInterval(5);
        QObject::connect(&timer,&QTimer::timeout,&loop,[&]{
            if(condition() || clock.elapsed()>=12000)loop.quit();
        });
        timer.start();loop.exec();timer.stop();return condition();
    };
    const auto select=[&]{
        if(!toggle->isChecked())toggle->click();
        category->setCurrentIndex(category->findData("layers"));
        query->click();
        if(!until([&]{return query->isEnabled() && fields->topLevelItemCount()==5 &&
                              status->text().startsWith("Native snapshot /");}))return false;
        fields->setCurrentItem(fields->topLevelItem(2));
        return !inspector->selectedCopperLayerForReflow().isEmpty() && edit->isEnabled();
    };
    const auto finish=[&]{
        return until([&]{return !panel->busy();}) &&
            panel->status().startsWith("COMPLETED");
    };
    if(!window.openNativeCandidate(file) || !finish() || !select())return false;
    bool cancelled=false;
    QTimer::singleShot(0,panel,[&]{
        if(auto *dialog=panel->findChild<QDialog *>("f038StackupReflowDialog")) {
            cancelled=true;dialog->reject();
        }
    });
    edit->click();
    if(!cancelled || panel->busy() || digestOf(file)!=before ||
       QFileInfo::exists(target) || inspector->selectedCopperLayerForReflow().isEmpty())return false;

    panel->setReflowTargetForTest(target);
    bool accepted=false, previewExact=false, stalePreviewRejected=false;
    QTimer::singleShot(0,panel,[&]{
        auto *dialog=panel->findChild<QDialog *>("f038StackupReflowDialog");
        if(!dialog)return;
        auto *thickness=dialog->findChild<QLineEdit *>("f038ThicknessMm");
        auto *doc=dialog->findChild<QLineEdit *>("f038Document");
        auto *rev=dialog->findChild<QLineEdit *>("f038Revision");
        auto *preview=dialog->findChild<QPushButton *>("f038Preview");
        auto *previewText=dialog->findChild<QPlainTextEdit *>("f038PreviewResult");
        auto *buttons=dialog->findChild<QDialogButtonBox *>();
        if(!thickness || !doc || !rev || !preview || !previewText || !buttons) {
            dialog->reject();return;
        }
        thickness->setText("0.035");
        doc->setText("synthetic-stackup-source");
        rev->setText("A");
        // Mutate an input while the preview Worker is in flight. The old
        // result must not authorize Save As for the changed request.
        qputenv("BOARDSI_F038_PREVIEW_DELAY_MS","250");
        QTimer::singleShot(0,dialog,[rev]{rev->setText("B");});
        preview->click();
        qunsetenv("BOARDSI_F038_PREVIEW_DELAY_MS");
        stalePreviewRejected=!buttons->button(QDialogButtonBox::Ok)->isEnabled() &&
            previewText->toPlainText().contains("inputs changed");
        if(!stalePreviewRejected){dialog->reject();return;}
        rev->setText("A");
        preview->click();
        const auto text=previewText->toPlainText();
        previewExact=buttons->button(QDialogButtonBox::Ok)->isEnabled() &&
            text.contains("Copper | Thickness ASSUMED / 9/500000 m -> ASSUMED / 7/200000 m") &&
            text.contains("ASSUMED / 153/1000000 m -> ASSUMED / 17/100000 m | DERIVED_ASSUMED") &&
            text.contains("Dielectric(Prepreg) | Thickness CONFIRMED / 1/5000 m -> CONFIRMED / 1/5000 m") &&
            text.contains("37/100000 m") &&
            text.contains("81/200000 m") && text.contains("7/200000 m") &&
            text.contains("17/1000000 m") && text.contains("97/250000 m");
        if(!previewExact){dialog->reject();return;}
        accepted=true;
        buttons->button(QDialogButtonBox::Ok)->click();
    });
    edit->click();
    if(!accepted || !previewExact || !finish() || panel->loadedPath()!=target ||
       digestOf(file)!=before)return false;
    if(!window.openNativeCandidate(target) || !finish() || !select())return false;
    const auto checkLayer=[&](int index,const QString &numerator,const QString &denominator){
        const auto row=fields->topLevelItem(index)->data(0,Qt::UserRole+2).value<QJsonObject>();
        const auto z=row.value("z_m").toObject();
        const auto value=z.value("value").toObject();
        return z.value("state")=="ASSUMED" &&
            value.value("numerator").toString()==numerator &&
            value.value("denominator").toString()==denominator;
    };
    const auto selected=inspector->selectedCopperLayerForReflow();
    const auto selectedThickness=selected.value("thickness_m").toObject();
    const auto selectedValue=selectedThickness.value("value").toObject();
    if(selectedThickness.value("state")!="ASSUMED" ||
       selectedValue.value("numerator").toString()!="7" ||
       selectedValue.value("denominator").toString()!="200000" ||
       !checkLayer(2,"27","200000") || !checkLayer(3,"17","100000") ||
       !checkLayer(4,"37","100000"))return false;
    panel->forget();
    if(!until([&]{return inspector->inspectionIdleForTest();}))return false;
    f039Evidence={{"dialog_cancel",true},{"stale_preview_rejected",stalePreviewRejected},
                  {"exact_preview",true},{"dialog_accept",true},{"save_as",true},
                  {"source_unchanged",true},{"reopen_exact",true}};
    qInfo()<<"F039 actual Main Qt copper thickness and exact Stackup Z preview, reflow, Save As and reopen PASS";
    return true;
}

static bool runF041ReferenceQualification(const QString &nativeBinary,
                                          const QTemporaryDir &dir,
                                          QJsonObject &evidence) {
    PreviewWindow window(QString(),QString(),QString(),QString(),nativeBinary);
    window.resize(1024,768);window.show();
    auto *panel=window.nativePanel();
    auto *toggle=panel->findChild<QPushButton *>("f012InspectorToggle");
    auto *category=panel->findChild<QComboBox *>("f012InspectionCategory");
    auto *query=panel->findChild<QPushButton *>("f012InspectionQuery");
    auto *status=panel->findChild<QLabel *>("f012InspectionStatus");
    auto *fields=panel->findChild<QTreeWidget *>("f012InspectionFields");
    auto *searchText=panel->findChild<QLineEdit *>("f014NetSearchText");
    auto *searchMode=panel->findChild<QComboBox *>("f014NetSearchMode");
    auto *search=panel->findChild<QPushButton *>("f014NetSearch");
    auto *edit=panel->findChild<QPushButton *>("f041ReferenceEdit");
    auto *inspector=static_cast<F012Inspector *>(category?category->parentWidget():nullptr);
    if(!toggle || !category || !query || !status || !fields || !searchText ||
       !searchMode || !search || !edit || !inspector)return false;
    const auto file=dir.filePath("f041-original.bsi"), assigned=dir.filePath("f041-assigned.bsi"),
        twice=dir.filePath("f041-twice.bsi"), removed=dir.filePath("f041-removed.bsi"),
        stale=dir.filePath("f041-stale.bsi");
    QProcess seed;
    auto env=QProcessEnvironment::systemEnvironment();env.remove("BOARDSI_ARTWORK_REQUEST");
    seed.setProcessEnvironment(env);
    seed.start(nativeBinary,{"f024-net-seed",file,"3"});
    if(!seed.waitForStarted(15000) || !seed.waitForFinished(60000) ||
       seed.exitStatus()!=QProcess::NormalExit || seed.exitCode()!=0)return false;
    const auto digestOf=[](const QString &path) {
        QFile f(path);if(!f.open(QIODevice::ReadOnly))return QByteArray();
        QCryptographicHash hash(QCryptographicHash::Sha256);
        return hash.addData(&f)?hash.result():QByteArray();
    };
    const auto before=digestOf(file);
    if(before.size()!=32)return false;
    const auto until=[&](const std::function<bool()> &condition) {
        if(condition())return true;
        QEventLoop loop;QTimer timer;QElapsedTimer clock;clock.start();timer.setInterval(5);
        QObject::connect(&timer,&QTimer::timeout,&loop,[&]{
            if(condition() || clock.elapsed()>=12000)loop.quit();
        });
        timer.start();loop.exec();timer.stop();return condition();
    };
    const auto finish=[&] {
        return until([&]{return !panel->busy();}) && panel->status().startsWith("COMPLETED");
    };
    const auto selectSearch=[&](int index) {
        if(!toggle->isChecked())toggle->click();
        searchText->setText("F024_NET");
        searchMode->setCurrentIndex(searchMode->findData("exact"));
        search->click();
        if(!until([&]{return query->isEnabled() && fields->topLevelItemCount()==2 &&
                              status->text().startsWith("Net Search /");}))return false;
        fields->setCurrentItem(fields->topLevelItem(index));
        return !inspector->selectedReferenceRow().isEmpty() && edit->isEnabled();
    };
    const auto selectList=[&](int count,int index) {
        if(!toggle->isChecked())toggle->click();
        category->setCurrentIndex(category->findData("reference-nets"));
        query->click();
        if(!until([&]{return query->isEnabled() && fields->topLevelItemCount()==count &&
                              status->text().startsWith("Native snapshot /");}))return false;
        if(index>=0)fields->setCurrentItem(fields->topLevelItem(index));
        return index<0 || !inspector->selectedReferenceRow().isEmpty();
    };
    if(!window.openNativeCandidate(file) || !finish() || !selectList(0,-1) || !selectSearch(0))return false;
    const auto firstRef=inspector->selectedReferenceRow().value("reference").toObject();
    fields->setCurrentItem(fields->topLevelItem(1));
    const auto secondRef=inspector->selectedReferenceRow().value("reference").toObject();
    fields->setCurrentItem(fields->topLevelItem(0));
    if(firstRef.isEmpty() || secondRef.isEmpty() || firstRef==secondRef)return false;
    bool cancelled=false;
    QTimer::singleShot(0,panel,[&]{
        if(auto *dialog=panel->findChild<QDialog *>("f041ReferenceDialog")) {
            cancelled=true;dialog->reject();
        }
    });
    edit->click();
    if(!cancelled || panel->busy() || digestOf(file)!=before)return false;
    // A selection ABA inside the modal loop must not authorize the old edit.
    panel->setReferenceTargetForTest(stale);
    bool changedSelection=false;
    QTimer::singleShot(0,panel,[&]{
        auto *dialog=panel->findChild<QDialog *>("f041ReferenceDialog");
        if(!dialog)return;
        fields->setCurrentItem(fields->topLevelItem(1));
        fields->setCurrentItem(fields->topLevelItem(0));
        changedSelection=true;dialog->accept();
    });
    edit->click();
    if(!changedSelection || panel->busy() || QFileInfo::exists(stale) ||
       digestOf(file)!=before || !selectSearch(0))return false;
    panel->setReferenceTargetForTest(assigned);
    bool compact=false;
    QTimer::singleShot(0,panel,[&]{
        auto *dialog=panel->findChild<QDialog *>("f041ReferenceDialog");
        if(!dialog)return;
        auto *doc=dialog->findChild<QLineEdit *>("f041ReferenceDocument");
        auto *rev=dialog->findChild<QLineEdit *>("f041ReferenceRevision");
        auto *buttons=dialog->findChild<QDialogButtonBox *>();
        if(!doc || !rev || !buttons){dialog->reject();return;}
        doc->setText("F041 synthetic");rev->setText("A");
        compact=dialog->width()<=1024 && dialog->height()<=768 &&
            dialog->rect().contains(buttons->geometry()) && buttons->isVisible();
        if(!compact){dialog->reject();return;}
        buttons->button(QDialogButtonBox::Ok)->click();
    });
    edit->click();
    if(!compact || !finish() || panel->loadedPath()!=assigned || digestOf(file)!=before)return false;
    if(!window.openNativeCandidate(assigned) || !finish() || !selectList(1,0))return false;
    const auto first=inspector->selectedReferenceRow();
    if(first.value("reference")!=firstRef || first.value("document")!="F041 synthetic" ||
       first.value("revision")!="A" || first.value("physical_contact")!="NOT_VERIFIED")return false;
    if(panel->saveSelectedReferenceAs(twice,"assign","F041 synthetic","B") ||
       QFileInfo::exists(twice) || !selectSearch(1))return false;
    if(inspector->selectedReferenceRow().value("reference")!=secondRef ||
       inspector->selectedReferenceRow().value("reference_assigned").toBool())return false;
    const auto firstSha=digestOf(assigned);
    if(!panel->saveSelectedReferenceAs(twice,"assign","F041 synthetic","B") ||
       !finish() || digestOf(assigned)!=firstSha || !selectList(2,0))return false;
    if(inspector->selectedReferenceRow().value("reference")!=firstRef)return false;
    const auto twiceSha=digestOf(twice);
    if(!panel->saveSelectedReferenceAs(removed,"remove","","") || !finish() ||
       digestOf(twice)!=twiceSha || !window.openNativeCandidate(removed) ||
       !finish() || !selectList(1,0))return false;
    if(inspector->selectedReferenceRow().value("reference")!=secondRef ||
       inspector->selectedReferenceRow().value("revision")!="B" || digestOf(file)!=before)return false;
    panel->forget();
    if(!until([&]{return inspector->inspectionIdleForTest();}))return false;
    evidence={{"duplicate_names_distinct",true},{"dialog_cancel",true},{"selection_aba_rejected",true},
        {"logical_layout",compact},{"assign_remove",true},{"repeat_assignment",true},
        {"source_unchanged",true},{"source_free_reopen",true},{"physical_si","NOT_RUN"}};
    qInfo()<<"F041 actual Native Qt Reference Net assign/remove, ABA protection and reopen PASS";
    return true;
}

static bool runF042SignalQualification(const QString &nativeBinary,
                                          const QTemporaryDir &dir,
                                          QJsonObject &evidence) {
    PreviewWindow window(QString(),QString(),QString(),QString(),nativeBinary);
    window.resize(1024,768);window.show();
    auto *panel=window.nativePanel();
    auto *toggle=panel->findChild<QPushButton *>("f012InspectorToggle");
    auto *category=panel->findChild<QComboBox *>("f012InspectionCategory");
    auto *query=panel->findChild<QPushButton *>("f012InspectionQuery");
    auto *status=panel->findChild<QLabel *>("f012InspectionStatus");
    auto *fields=panel->findChild<QTreeWidget *>("f012InspectionFields");
    auto *searchText=panel->findChild<QLineEdit *>("f014NetSearchText");
    auto *searchMode=panel->findChild<QComboBox *>("f014NetSearchMode");
    auto *search=panel->findChild<QPushButton *>("f014NetSearch");
    auto *edit=panel->findChild<QPushButton *>("f042SignalEdit");
    auto *capture=panel->findChild<QPushButton *>("f042SignalCapture");
    auto *inspector=static_cast<F012Inspector *>(category?category->parentWidget():nullptr);
    if(!toggle || !category || !query || !status || !fields || !searchText ||
       !searchMode || !search || !edit || !capture || !inspector)return false;
    const auto file=dir.filePath("f042-original.bsi"), assigned=dir.filePath("f042-single.bsi"),
        twice=dir.filePath("f042-pair.bsi"), removed=dir.filePath("f042-removed.bsi"),
        stale=dir.filePath("f042-stale.bsi");
    QProcess seed;
    auto env=QProcessEnvironment::systemEnvironment();env.remove("BOARDSI_ARTWORK_REQUEST");
    seed.setProcessEnvironment(env);
    seed.start(nativeBinary,{"f024-net-seed",file,"3"});
    if(!seed.waitForStarted(15000) || !seed.waitForFinished(60000) ||
       seed.exitStatus()!=QProcess::NormalExit || seed.exitCode()!=0)return false;
    const auto digestOf=[](const QString &path) {
        QFile f(path);if(!f.open(QIODevice::ReadOnly))return QByteArray();
        QCryptographicHash hash(QCryptographicHash::Sha256);
        return hash.addData(&f)?hash.result():QByteArray();
    };
    const auto before=digestOf(file);
    if(before.size()!=32)return false;
    const auto until=[&](const std::function<bool()> &condition) {
        if(condition())return true;
        QEventLoop loop;QTimer timer;QElapsedTimer clock;clock.start();timer.setInterval(5);
        QObject::connect(&timer,&QTimer::timeout,&loop,[&]{
            if(condition() || clock.elapsed()>=12000)loop.quit();
        });
        timer.start();loop.exec();timer.stop();return condition();
    };
    const auto finish=[&] {
        return until([&]{return !panel->busy();}) && panel->status().startsWith("COMPLETED");
    };
    const auto selectSearch=[&](int index) {
        if(!toggle->isChecked())toggle->click();
        searchText->setText("F024_NET");
        searchMode->setCurrentIndex(searchMode->findData("exact"));
        search->click();
        if(!until([&]{return query->isEnabled() && fields->topLevelItemCount()==2 &&
                              status->text().startsWith("Net Search /");}))return false;
        fields->setCurrentItem(fields->topLevelItem(index));
        return !inspector->selectedReferenceRow().isEmpty() && edit->isEnabled();
    };
    const auto selectList=[&](int count,int index) {
        if(!toggle->isChecked())toggle->click();
        category->setCurrentIndex(category->findData("signal-definitions"));
        query->click();
        if(!until([&]{return query->isEnabled() && fields->topLevelItemCount()==count &&
                              status->text().startsWith("Native snapshot /");}))return false;
        if(index>=0)fields->setCurrentItem(fields->topLevelItem(index));
        return index<0 || !inspector->selectedSignalDefinitionRow().isEmpty();
    };
    const auto swapped=dir.filePath("f042-swapped.bsi"), rejected=dir.filePath("f042-rejected.bsi");
    if(!window.openNativeCandidate(file) || !finish() || !selectList(0,-1) || !selectSearch(0))return false;
    const auto first=inspector->selectedReferenceRow().value("reference");
    fields->setCurrentItem(fields->topLevelItem(1));
    const auto second=inspector->selectedReferenceRow().value("reference");
    fields->setCurrentItem(fields->topLevelItem(0));
    if(first==second || !first.isObject() || !second.isObject())return false;
    bool cancelled=false;
    QTimer::singleShot(0,panel,[&]{
        if(auto *dialog=panel->findChild<QDialog *>("f042SignalDialog")) {
            cancelled=true;dialog->reject();
        }
    });
    edit->click();
    if(!cancelled || panel->busy() || digestOf(file)!=before)return false;
    bool aba=false;
    panel->setSignalTargetForTest(stale);
    QTimer::singleShot(0,panel,[&]{
        if(auto *dialog=panel->findChild<QDialog *>("f042SignalDialog")) {
            auto *id=dialog->findChild<QLineEdit *>("f042SignalId");
            if(!id){dialog->reject();return;}
            id->setText("1");
            fields->setCurrentItem(fields->topLevelItem(1));
            fields->setCurrentItem(fields->topLevelItem(0));
            aba=true;dialog->accept();
        }
    });
    edit->click();
    if(!aba || panel->busy() || QFileInfo::exists(stale) || digestOf(file)!=before)return false;
    const auto operate=[&](const QString &target,const QString &action,const QString &idText) {
        bool selected=false;
        panel->setSignalTargetForTest(target);
        QTimer::singleShot(0,panel,[&]{
            auto *dialog=panel->findChild<QDialog *>("f042SignalDialog");
            if(!dialog)return;
            auto *mode=dialog->findChild<QComboBox *>("f042SignalMode");
            auto *id=dialog->findChild<QLineEdit *>("f042SignalId");
            auto *buttons=dialog->findChild<QDialogButtonBox *>();
            if(!mode || !id || !buttons || mode->findData(action)<0){dialog->reject();return;}
            mode->setCurrentIndex(mode->findData(action));
            if(id->isEnabled())id->setText(idText);
            selected=dialog->width()<=1024 && dialog->height()<=768 &&
                dialog->rect().contains(buttons->geometry()) && buttons->isVisible();
            if(!selected){dialog->reject();return;}
            buttons->button(QDialogButtonBox::Ok)->click();
        });
        edit->click();return selected;
    };
    if(!selectSearch(0) || !operate(assigned,"add-single","1") || !finish() ||
       panel->loadedPath()!=assigned || !window.openNativeCandidate(assigned) || !finish() ||
       !selectList(1,0))return false;
    const auto single=inspector->selectedSignalDefinitionRow();
    if(single.value("type")!="Single" || single.value("definition_id")!="1" ||
       single.value("nets").toArray().at(0).toObject().value("reference")!=first)return false;
    capture->click();
    if(!selectSearch(0))return false;
    capture->click();
    if(!selectSearch(1) || !operate(twice,"edit-pair","") || !finish() || !selectList(1,0))return false;
    const auto pair=inspector->selectedSignalDefinitionRow();
    const auto nets=pair.value("nets").toArray();
    if(pair.value("definition_id")!="1" || pair.value("type")!="Differential" ||
       nets.size()!=2 || nets.at(0).toObject().value("reference")!=first ||
       nets.at(1).toObject().value("reference")!=second)return false;
    if(!operate(swapped,"swap","") || !finish() ||
       !window.openNativeCandidate(swapped) || !finish() || !selectList(1,0))return false;
    const auto swappedNets=inspector->selectedSignalDefinitionRow().value("nets").toArray();
    if(swappedNets.size()!=2 || swappedNets.at(0).toObject().value("reference")!=second ||
       swappedNets.at(1).toObject().value("reference")!=first)return false;
    const auto swappedSha=digestOf(swapped);
    if(!selectSearch(0) || !operate(rejected,"add-single","2") ||
       !until([&]{return !panel->busy();}) || !panel->status().startsWith("FAILED") ||
       QFileInfo::exists(rejected) || digestOf(swapped)!=swappedSha ||
       !window.openNativeCandidate(swapped) || !finish() || !selectList(1,0))return false;
    if(!operate(removed,"remove","") || !finish() || !window.openNativeCandidate(removed) ||
       !finish() || !selectList(0,-1) || digestOf(file)!=before ||
       digestOf(swapped)!=swappedSha)return false;
    panel->forget();
    if(!until([&]{return inspector->inspectionIdleForTest();}))return false;
    evidence={{"single_pair_edit",true},{"pn_swap",true},{"duplicate_rejected",true},
        {"selection_aba_rejected",true},{"dialog_cancel",true},{"remove",true},
        {"source_unchanged",true},{"source_free_reopen",true},{"physical_si","NOT_RUN"}};
    qInfo()<<"F042 actual Native Qt signal definition, P/N swap, fail-closed and reopen PASS";
    return true;
}

static bool runF043PortQualification(const QString &nativeBinary,
                                      const QTemporaryDir &dir,
                                      QJsonObject &evidence) {
    qInfo()<<"F043 START"<< "tempdir"<<dir.path()<<"valid"<<dir.isValid()<<"native"<<nativeBinary;
    if(!dir.isValid()){qCritical()<<"F043 FAIL invalid temporary directory";return false;}
    PreviewWindow window(QString(),QString(),QString(),QString(),nativeBinary);
    window.resize(1024,768);window.show();
    auto *panel=window.nativePanel();
    auto *toggle=panel->findChild<QPushButton *>("f012InspectorToggle");
    auto *category=panel->findChild<QComboBox *>("f012InspectionCategory");
    auto *query=panel->findChild<QPushButton *>("f012InspectionQuery");
    auto *status=panel->findChild<QLabel *>("f012InspectionStatus");
    auto *fields=panel->findChild<QTreeWidget *>("f012InspectionFields");
    auto *edit=panel->findChild<QPushButton *>("f043PortEdit");
    auto *remove=panel->findChild<QPushButton *>("f043PortRemove");
    auto *inspector=static_cast<F012Inspector *>(category?category->parentWidget():nullptr);
    if(!toggle || !category || !query || !status || !fields || !edit || !remove || !inspector)return false;

    const auto file=dir.filePath("f043-original.bsi"), differential=dir.filePath("f043-differential.bsi"),
        differentialEdited=dir.filePath("f043-differential-edited.bsi"),
        staleEdit=dir.filePath("f043-stale-edit-must-not-exist.bsi"),
        wrongIdEdit=dir.filePath("f043-wrong-id-edit-must-not-exist.bsi"),
        wrongIdOverwrite=dir.filePath("f043-wrong-id-overwrite-must-not-exist.bsi"),
        single=dir.filePath("f043-single.bsi"), removedDifferential=dir.filePath("f043-removed-differential.bsi"),
        removedSingle=dir.filePath("f043-removed-single.bsi"), rejected=dir.filePath("f043-rejected.bsi"),
        rejectedUnassigned=dir.filePath("f043-rejected-unassigned-contact.bsi");
    QProcess seed;
    auto env=QProcessEnvironment::systemEnvironment();env.remove("BOARDSI_ARTWORK_REQUEST");
    seed.setProcessEnvironment(env);
    seed.start(nativeBinary,{"f043-port-seed",file});
    if(!seed.waitForStarted(15000) || !seed.waitForFinished(60000) ||
       seed.exitStatus()!=QProcess::NormalExit || seed.exitCode()!=0)return false;
    const auto digestOf=[](const QString &path) {
        QFile f(path);if(!f.open(QIODevice::ReadOnly))return QByteArray();
        QCryptographicHash hash(QCryptographicHash::Sha256);
        return hash.addData(&f)?hash.result():QByteArray();
    };
    const auto before=digestOf(file);
    qInfo()<<"F043 source digest"<<before.size()<<file;
    if(before.size()!=32){qCritical()<<"F043 FAIL source digest"<<file;return false;}
    if(!window.openNativeCandidate(file)){qCritical()<<"F043 FAIL open Native source"<<file;return false;}
    const auto until=[&](const std::function<bool()> &condition) {
        if(condition())return true;
        QEventLoop loop;QTimer timer;QElapsedTimer clock;clock.start();timer.setInterval(5);
        QObject::connect(&timer,&QTimer::timeout,&loop,[&]{
            if(condition() || clock.elapsed()>=12000)loop.quit();
        });
        timer.start();loop.exec();timer.stop();return condition();
    };
    const auto finish=[&] {
        return until([&]{return !panel->busy();}) && panel->status().startsWith("COMPLETED");
    };
    if(!finish()){qCritical()<<"F043 FAIL initial Native load"<<panel->status();return false;}
    qInfo()<<"F043 Native source load PASS";
    const auto selectCategory=[&](const QString &name,int count,int index) {
        if(!toggle->isChecked())toggle->click();
        const int selected=category->findData(name);
        if(selected<0){qCritical()<<"F043 FAIL category missing"<<name;return false;}
        category->setCurrentIndex(selected);query->click();
        if(!until([&]{return query->isEnabled() && fields->topLevelItemCount()==count &&
                              status->text().startsWith("Native snapshot /");})){
            qCritical()<<"F043 FAIL category query"<<name<<"expected"<<count
                       <<"actual"<<fields->topLevelItemCount()<<"status"<<status->text()
                       <<"queryEnabled"<<query->isEnabled();
            return false;
        }
        if(index>=0)fields->setCurrentItem(fields->topLevelItem(index));
        return true;
    };
    QMap<QString,int> contacts;
    bool unassignedContactSeen=false;
    if(!selectCategory("connectivity-nodes",9,-1))return false;
    qInfo()<<"F043 connectivity node page PASS"<<fields->topLevelItemCount();
    for(int i=0;i<fields->topLevelItemCount();++i) {
        fields->setCurrentItem(fields->topLevelItem(i));
        const auto row=inspector->selectedConnectivityNodeRow();
        if(row.isEmpty()){qCritical()<<"F043 FAIL selected connectivity node row"<<i;return false;}
        const auto name=row.value("meta").toObject().value("id").toObject()
            .value("source_object").toString();
        const int index=row.value("reference").toObject().value("index").toInt(-1);
        if(name.isEmpty() || index<0 || contacts.contains(name)){
            qCritical()<<"F043 FAIL contact identity"<<i<<name<<index<<row;
            return false;
        }
        if(name=="floating-contact") {
            const auto net=row.value("net").toObject();
            unassignedContactSeen=net.value("name")=="UNASSIGNED" && net.value("reference").isNull();
        }
        contacts.insert(name,index);
    }
    if(contacts.size()!=9 || !unassignedContactSeen) {
        qCritical()<<"F043 FAIL unassigned contact inspection"<<contacts<<unassignedContactSeen;
        return false;
    }
    for(const auto &name:{"p-near","n-near","p-far","n-far","se-near","se-far","gnd-near","gnd-far"})
        if(!contacts.contains(QString::fromLatin1(name))){
            qCritical()<<"F043 FAIL missing fixture contact"<<name<<contacts;
            return false;
        }
    qInfo()<<"F043 contact identity map PASS"<<contacts;

    const auto selectSignal=[&](const QString &id,const QString &type) {
        if(!selectCategory("signal-definitions",2,-1))return false;
        for(int i=0;i<fields->topLevelItemCount();++i) {
            fields->setCurrentItem(fields->topLevelItem(i));
            const auto row=inspector->selectedSignalDefinitionRow();
            if(row.value("definition_id").toString()==id &&
               row.value("type").toString()==type)return true;
        }
        qCritical()<<"F043 FAIL signal definition not found"<<id<<type;
        return false;
    };
    const auto create=[&](const QString &signalId,const QString &signalType,const QString &configId,
                          const QStringList &signalNames,const QStringList &referenceNames,
                          const QStringList &directions,const QString &target) {
        if(!selectSignal(signalId,signalType)){qCritical()<<"F043 FAIL select signal"<<signalId<<signalType;return false;}
        panel->setPortTargetForTest(target);
        bool compact=false;
        QTimer::singleShot(0,panel,[&]{
            auto *dialog=panel->findChild<QDialog *>("f043PortDialog");
            if(!dialog)return;
            auto *id=dialog->findChild<QLineEdit *>("f043PortId");
            auto *doc=dialog->findChild<QLineEdit *>("f043PortDocument");
            auto *rev=dialog->findChild<QLineEdit *>("f043PortRevision");
            auto *table=dialog->findChild<QTableWidget *>("f043PortTable");
            auto *buttons=dialog->findChild<QDialogButtonBox *>();
            if(!id || !doc || !rev || !table || !buttons ||
               signalNames.size()!=table->rowCount() ||
               referenceNames.size()!=table->rowCount() ||
               directions.size()!=table->rowCount()) {dialog->reject();return;}
            id->setText(configId);doc->setText("F043 synthetic");rev->setText("A");
            for(int row=0;row<table->rowCount();++row) {
                auto *signal=qobject_cast<QLineEdit *>(table->cellWidget(row,1));
                auto *reference=qobject_cast<QLineEdit *>(table->cellWidget(row,2));
                auto *zref=qobject_cast<QLineEdit *>(table->cellWidget(row,3));
                auto *normalX=qobject_cast<QLineEdit *>(table->cellWidget(row,4));
                auto *normalY=qobject_cast<QLineEdit *>(table->cellWidget(row,5));
                auto *direction=qobject_cast<QComboBox *>(table->cellWidget(row,6));
                if(!signal || !reference || !zref || !normalX || !normalY || !direction) {
                    dialog->reject();return;
                }
                signal->setText(QString::number(contacts.value(signalNames.at(row),-1)));
                reference->setText(QString::number(contacts.value(referenceNames.at(row),-1)));
                zref->setText("50");normalX->setText("1");normalY->setText("0");
                const int directionIndex=direction->findData(directions.at(row));
                if(directionIndex<0){dialog->reject();return;}
                direction->setCurrentIndex(directionIndex);
            }
            compact=dialog->width()<=1024 && dialog->height()<=768 &&
                dialog->rect().contains(buttons->geometry()) && buttons->isVisible();
            if(compact)buttons->button(QDialogButtonBox::Ok)->click();
            else dialog->reject();
        });
        edit->click();
        const bool completed=compact && finish() && panel->loadedPath()==target;
        if(!completed)qCritical()<<"F043 FAIL create port configuration"<<configId
                                 <<"compact"<<compact<<"status"<<panel->status()
                                 <<"loaded"<<panel->loadedPath()<<"target"<<target;
        else qInfo()<<"F043 create port configuration PASS"<<configId<<signalType;
        return completed;
    };
    const auto inspectConfig=[&](const QString &path,int count,int index) {
        if(!window.openNativeCandidate(path) || !finish() ||
           !selectCategory("port-configurations",count,index))return QJsonObject();
        return inspector->selectedPortConfigurationRow();
    };
    if(!create("1","Differential","1",
        {"p-near","n-near","p-far","n-far"},
        {"gnd-near","gnd-near","gnd-far","gnd-far"},
        {"Source","Source","Load","Load"},differential))return false;
    const auto diff=inspectConfig(differential,1,0);
    const auto diffPorts=diff.value("ports").toArray();
    if(diff.value("configuration_id")!="1" || diff.value("type")!="Differential" ||
       diff.value("status")!="CONFIGURED_UNVALIDATED" || diff.value("physical_si")!="NOT_RUN" ||
       diff.value("physical_contact")!="NOT_VERIFIED" || diffPorts.size()!=4 ||
       diffPorts.at(0).toObject().value("signal_role")!="Positive" ||
       diffPorts.at(1).toObject().value("signal_role")!="Negative" ||
       diffPorts.at(2).toObject().value("endpoint")!="Far" ||
       diffPorts.at(0).toObject().value("zref_ohms").toObject().value("numerator")!="50" ||
       digestOf(file)!=before)return false;

    // An edit dialog opened from a now-invalidated Inspector selection must
    // not dispatch a Worker request or create a Save As destination.
    const auto differentialSha=digestOf(differential);
    if(differentialSha.size()!=32 || !selectCategory("port-configurations",1,0))return false;
    panel->setPortTargetForTest(staleEdit);
    bool staleDialogOpened=false;
    QTimer::singleShot(0,panel,[&]{
        auto *dialog=panel->findChild<QDialog *>("f043PortDialog");
        if(!dialog)return;
        staleDialogOpened=true;
        inspector->cancelSelection();
        dialog->accept();
    });
    edit->click();
    if(!staleDialogOpened || QFileInfo::exists(staleEdit) ||
       digestOf(differential)!=differentialSha) {
        qCritical()<<"F043 FAIL stale selection edit was not rejected";
        return false;
    }

    // Configuration identity is immutable during Edit, even if a caller
    // programmatically changes the read-only field before accepting the dialog.
    if(!selectCategory("port-configurations",1,0))return false;
    panel->setPortTargetForTest(wrongIdEdit);
    bool immutableId=false;
    QTimer::singleShot(0,panel,[&]{
        auto *dialog=panel->findChild<QDialog *>("f043PortDialog");
        auto *id=dialog?dialog->findChild<QLineEdit *>("f043PortId"):nullptr;
        if(!dialog || !id){if(dialog)dialog->reject();return;}
        immutableId=id->isReadOnly();
        id->setText("2");
        dialog->accept();
    });
    edit->click();
    if(!immutableId || QFileInfo::exists(wrongIdEdit) ||
       digestOf(differential)!=differentialSha) {
        qCritical()<<"F043 FAIL immutable configuration ID guard"<<immutableId;
        return false;
    }

    // Exercise the actual Qt Edit path and verify exact wide-i128 Zref persistence.
    if(!selectCategory("port-configurations",1,0))return false;
    panel->setPortTargetForTest(differentialEdited);
    const QString wideZref="50000000000000000001/1000000000000000000";
    bool compactEdit=false;
    QTimer::singleShot(0,panel,[&]{
        auto *dialog=panel->findChild<QDialog *>("f043PortDialog");
        if(!dialog)return;
        auto *table=dialog->findChild<QTableWidget *>("f043PortTable");
        auto *buttons=dialog->findChild<QDialogButtonBox *>();
        if(!table || !buttons || table->rowCount()!=4){dialog->reject();return;}
        for(int row=0;row<table->rowCount();++row) {
            auto *zref=qobject_cast<QLineEdit *>(table->cellWidget(row,3));
            if(!zref){dialog->reject();return;}
            zref->setText(wideZref);
        }
        compactEdit=dialog->width()<=1024 && dialog->height()<=768 &&
            dialog->rect().contains(buttons->geometry()) && buttons->isVisible();
        if(compactEdit)buttons->button(QDialogButtonBox::Ok)->click();
        else dialog->reject();
    });
    edit->click();
    if(!compactEdit || !finish() || panel->loadedPath()!=differentialEdited) {
        qCritical()<<"F043 FAIL Qt edit round trip"<<compactEdit<<panel->status();
        return false;
    }
    const auto editedDiff=inspectConfig(differentialEdited,1,0);
    const auto editedDiffPorts=editedDiff.value("ports").toArray();
    if(editedDiff.value("configuration_id")!="1" || editedDiffPorts.size()!=4 ||
       editedDiffPorts.at(0).toObject().value("zref_ohms").toObject().value("numerator")!="50000000000000000001" ||
       editedDiffPorts.at(0).toObject().value("zref_ohms").toObject().value("denominator")!="1000000000000000000" ||
       digestOf(file)!=before)return false;
    qInfo()<<"F043 Qt differential edit PASS";

    if(!create("2","Single","2",{"se-near","se-far"},{"gnd-near","gnd-far"},
               {"Source","Load"},single))return false;
    const auto retainedDiff=inspectConfig(single,2,0);
    const auto retainedDiffPorts=retainedDiff.value("ports").toArray();
    if(retainedDiff.value("configuration_id")!="1" || retainedDiffPorts.size()!=4 ||
       retainedDiffPorts.at(0).toObject().value("zref_ohms").toObject().value("numerator")!="50000000000000000001" ||
       retainedDiffPorts.at(0).toObject().value("zref_ohms").toObject().value("denominator")!="1000000000000000000")
        return false;
    const auto singleRow=inspectConfig(single,2,1);
    const auto singlePorts=singleRow.value("ports").toArray();
    if(singleRow.value("configuration_id")!="2" || singleRow.value("type")!="SingleEnded" ||
       singlePorts.size()!=2 || singlePorts.at(0).toObject().value("signal_role")!="Single" ||
       singlePorts.at(0).toObject().value("endpoint")!="Near" ||
       singlePorts.at(1).toObject().value("endpoint")!="Far" ||
       digestOf(file)!=before)return false;

    // An invalid Reference Contact must fail closed and preserve the accepted source.
    const auto singleSha=digestOf(single);
    if(singleSha.size()!=32)return false;

    // Changing Differential ID 1 to the already-existing Single-Ended ID 2
    // must not overwrite the other configuration.
    if(!selectCategory("port-configurations",2,0))return false;
    panel->setPortTargetForTest(wrongIdOverwrite);
    bool overwriteIdReadOnly=false;
    QTimer::singleShot(0,panel,[&]{
        auto *dialog=panel->findChild<QDialog *>("f043PortDialog");
        auto *id=dialog?dialog->findChild<QLineEdit *>("f043PortId"):nullptr;
        if(!dialog || !id){if(dialog)dialog->reject();return;}
        overwriteIdReadOnly=id->isReadOnly();
        id->setText("2");
        dialog->accept();
    });
    edit->click();
    if(!overwriteIdReadOnly || QFileInfo::exists(wrongIdOverwrite) ||
       digestOf(single)!=singleSha) {
        qCritical()<<"F043 FAIL edit ID overwrite guard"<<overwriteIdReadOnly;
        return false;
    }

    if(!selectCategory("port-configurations",2,1))return false;
    panel->setPortTargetForTest(rejected);
    QTimer::singleShot(0,panel,[&]{
        auto *dialog=panel->findChild<QDialog *>("f043PortDialog");
        if(!dialog)return;
        auto *reference=dialog->findChild<QLineEdit *>("f043ReferenceContact_1");
        auto *buttons=dialog->findChild<QDialogButtonBox *>();
        if(!reference || !buttons){dialog->reject();return;}
        reference->setText(QString::number(contacts.value("p-near")));
        buttons->button(QDialogButtonBox::Ok)->click();
    });
    edit->click();
    if(!until([&]{return !panel->busy() && panel->status().startsWith("FAILED");}) ||
       QFileInfo::exists(rejected) || digestOf(single)!=singleSha ||
       digestOf(file)!=before || !window.openNativeCandidate(single) || !finish())return false;

    // An explicitly unassigned contact remains visible in inspection but is
    // rejected when used as a physical Reference Contact.
    if(!selectCategory("port-configurations",2,1))return false;
    panel->setPortTargetForTest(rejectedUnassigned);
    QTimer::singleShot(0,panel,[&]{
        auto *dialog=panel->findChild<QDialog *>("f043PortDialog");
        if(!dialog)return;
        auto *reference=dialog->findChild<QLineEdit *>("f043ReferenceContact_1");
        auto *buttons=dialog->findChild<QDialogButtonBox *>();
        if(!reference || !buttons){dialog->reject();return;}
        reference->setText(QString::number(contacts.value("floating-contact")));
        buttons->button(QDialogButtonBox::Ok)->click();
    });
    edit->click();
    if(!until([&]{return !panel->busy() && panel->status().startsWith("FAILED");}) ||
       QFileInfo::exists(rejectedUnassigned) || digestOf(single)!=singleSha ||
       digestOf(file)!=before || !window.openNativeCandidate(single) || !finish())return false;

    // Remove the Differential configuration while preserving the Single-Ended one.
    if(!selectCategory("port-configurations",2,0))return false;
    panel->setPortTargetForTest(removedDifferential);
    bool confirmed=false;
    QTimer::singleShot(0,&window,[&]{
        for(auto *widget:QApplication::topLevelWidgets()) {
            if(auto *box=qobject_cast<QMessageBox *>(widget)) {
                if(auto *yes=box->button(QMessageBox::Yes)){confirmed=true;yes->click();return;}
            }
        }
    });
    remove->click();
    if(!confirmed || !finish() || panel->loadedPath()!=removedDifferential)return false;
    const auto remaining=inspectConfig(removedDifferential,1,0);
    if(remaining.value("configuration_id")!="2" || digestOf(file)!=before)return false;

    // Remove the remaining Single-Ended configuration and verify an empty page after reopen.
    if(!selectCategory("port-configurations",1,0))return false;
    panel->setPortTargetForTest(removedSingle);
    confirmed=false;
    QTimer::singleShot(0,&window,[&]{
        for(auto *widget:QApplication::topLevelWidgets()) {
            if(auto *box=qobject_cast<QMessageBox *>(widget)) {
                if(auto *yes=box->button(QMessageBox::Yes)){confirmed=true;yes->click();return;}
            }
        }
    });
    remove->click();
    if(!confirmed || !finish() || panel->loadedPath()!=removedSingle ||
       !window.openNativeCandidate(removedSingle) || !finish() ||
       !selectCategory("port-configurations",0,-1) || digestOf(file)!=before)return false;

    panel->forget();
    if(!until([&]{return inspector->inspectionIdleForTest();}))return false;
    evidence={{"single_ended_two_port",true},{"differential_four_port_pn_order",true},
        {"wide_i128_zref_round_trip",true},{"immutable_configuration_id",true},
        {"configuration_id_collision_overwrite_rejected",true},
        {"unassigned_contact_visible_but_not_port_eligible",true},{"qt_edit_round_trip",true},
        {"stale_selection_edit_rejected",true},{"invalid_reference_contact_fail_closed",true},
        {"remove_and_source_free_reopen",true},{"source_unchanged",true},
        {"physical_si","NOT_RUN"},{"physical_contact","NOT_VERIFIED"}};
    qInfo()<<"F043 actual Native Qt Single-Ended/Differential Port create/remove/fail-closed/reopen PASS";
    return true;
}


static bool runF044FrequencyQualification(const QString &nativeBinary,
                                           const QTemporaryDir &dir,
                                           QJsonObject &evidence) {
    const auto file=dir.filePath("f044-original.bsi");
    const auto linear=dir.filePath("f044-linear.bsi");
    const auto logarithmic=dir.filePath("f044-logarithmic.bsi");
    const auto invalid=dir.filePath("f044-invalid-log-must-not-exist.bsi");
    QProcess seed;
    auto env=QProcessEnvironment::systemEnvironment();env.remove("BOARDSI_ARTWORK_REQUEST");
    seed.setProcessEnvironment(env);seed.start(nativeBinary,{"f043-port-seed",file});
    if(!seed.waitForStarted(15000) || !seed.waitForFinished(60000) ||
       seed.exitStatus()!=QProcess::NormalExit || seed.exitCode()!=0)return false;
    const auto digestOf=[](const QString &path) {
        QFile f(path);if(!f.open(QIODevice::ReadOnly))return QByteArray();
        QCryptographicHash hash(QCryptographicHash::Sha256);
        return hash.addData(&f)?hash.result():QByteArray();
    };
    const auto sourceDigest=digestOf(file);
    if(sourceDigest.size()!=32)return false;
    PreviewWindow window(QString(),QString(),QString(),QString(),nativeBinary);
    window.resize(1024,768);window.show();
    auto *panel=window.nativePanel();
    auto *toggle=panel->findChild<QPushButton *>("f012InspectorToggle");
    auto *category=panel->findChild<QComboBox *>("f012InspectionCategory");
    auto *query=panel->findChild<QPushButton *>("f012InspectionQuery");
    auto *status=panel->findChild<QLabel *>("f012InspectionStatus");
    auto *fields=panel->findChild<QTreeWidget *>("f012InspectionFields");
    auto *edit=panel->findChild<QPushButton *>("f044FrequencyEdit");
    auto *inspector=static_cast<F012Inspector *>(category?category->parentWidget():nullptr);
    if(!toggle || !category || !query || !status || !fields || !edit || !inspector)return false;
    if(!window.openNativeCandidate(file))return false;
    const auto until=[&](const std::function<bool()> &condition) {
        if(condition())return true;
        QEventLoop loop;QTimer timer;QElapsedTimer clock;clock.start();timer.setInterval(5);
        QObject::connect(&timer,&QTimer::timeout,&loop,[&]{if(condition() || clock.elapsed()>=12000)loop.quit();});
        timer.start();loop.exec();timer.stop();return condition();
    };
    const auto finish=[&]{return until([&]{return !panel->busy();}) && panel->status().startsWith("COMPLETED");};
    if(!finish() || !edit->isEnabled())return false;
    if(!toggle->isChecked())toggle->click();
    const int categoryIndex=category->findData("frequency-sweep");
    if(categoryIndex<0)return false;
    category->setCurrentIndex(categoryIndex);query->click();
    if(!until([&]{return query->isEnabled() && fields->topLevelItemCount()==0 && status->text().startsWith("Native snapshot /");}))return false;
    const auto configure=[&](const QString &target,const QString &mode,const QString &start,const QString &startUnit,
                             const QString &stop,const QString &stopUnit,int points,bool dc,bool expectSuccess) {
        panel->setFrequencyTargetForTest(target);
        QTimer::singleShot(0,panel,[=]{
            auto *dialog=panel->findChild<QDialog *>("f044FrequencyDialog");if(!dialog)return;
            auto *modeBox=dialog->findChild<QComboBox *>("f044Mode");
            auto *startEdit=dialog->findChild<QLineEdit *>("f044Start");
            auto *startUnits=dialog->findChild<QComboBox *>("f044StartUnit");
            auto *stopEdit=dialog->findChild<QLineEdit *>("f044Stop");
            auto *stopUnits=dialog->findChild<QComboBox *>("f044StopUnit");
            auto *count=dialog->findChild<QSpinBox *>("f044PointCount");
            auto *dcBox=dialog->findChild<QComboBox *>("f044IncludeDc");
            if(!modeBox || !startEdit || !startUnits || !stopEdit || !stopUnits || !count || !dcBox)return;
            modeBox->setCurrentIndex(modeBox->findData(mode));startEdit->setText(start);
            startUnits->setCurrentIndex(startUnits->findText(startUnit));stopEdit->setText(stop);
            stopUnits->setCurrentIndex(stopUnits->findText(stopUnit));count->setValue(points);
            dcBox->setCurrentIndex(dcBox->findData(dc));dialog->accept();
        });
        edit->click();
        if(expectSuccess)return finish();
        return until([&]{return !panel->busy();}) && panel->status().startsWith("FAILED");
    };
    if(!configure(linear,"Linear","0","Hz","30","GHz",31,true,true) || !QFileInfo::exists(linear) || digestOf(file)!=sourceDigest)return false;
    if(!window.openNativeCandidate(linear) || !finish())return false;
    category->setCurrentIndex(category->findData("frequency-sweep"));query->click();
    if(!until([&]{return query->isEnabled() && fields->topLevelItemCount()==1 && status->text().startsWith("Native snapshot /");}))return false;
    const auto unselectedTarget=dir.filePath("f044-unselected-edit-must-not-overwrite.bsi");
    panel->setFrequencyTargetForTest(unselectedTarget);edit->click();
    if(QFileInfo::exists(unselectedTarget) || panel->findChild<QDialog *>("f044FrequencyDialog"))return false;
    fields->setCurrentItem(fields->topLevelItem(0));
    auto row=inspector->selectedFrequencySweepRow();
    if(row.value("mode")!="Linear" || row.value("profile_id")!="1" || row.value("point_count").toInt(-1)!=31 ||
       !row.value("include_dc").toBool() || row.value("status")!="CONFIGURED_NOT_RUN" || row.value("physical_si")!="NOT_RUN")return false;
    if(!configure(logarithmic,"Logarithmic","1.25","MHz","30","GHz",61,true,true) || !QFileInfo::exists(logarithmic) || digestOf(file)!=sourceDigest)return false;
    if(!window.openNativeCandidate(logarithmic) || !finish())return false;
    category->setCurrentIndex(category->findData("frequency-sweep"));query->click();
    if(!until([&]{return query->isEnabled() && fields->topLevelItemCount()==1 && status->text().startsWith("Native snapshot /");}))return false;
    fields->setCurrentItem(fields->topLevelItem(0));row=inspector->selectedFrequencySweepRow();
    if(row.value("mode")!="Logarithmic" || row.value("point_count").toInt(-1)!=61 ||
       row.value("start_hz").toObject().value("numerator")!="1250000" ||
       row.value("stop_hz").toObject().value("numerator")!="30000000000")return false;
    auto *gridPreview=panel->findChild<QPushButton *>("f045FrequencyPreview");
    auto *nativeSummary=panel->findChild<QPlainTextEdit *>("f0031NativeSummary");
    if(!gridPreview || !nativeSummary || !gridPreview->isEnabled())return false;
    const auto logarithmicDigest=digestOf(logarithmic);
    if(logarithmicDigest.size()!=32)return false;
    gridPreview->click();
    if(!finish() || !panel->status().contains("Frequency Grid Preview") ||
       !nativeSummary->toPlainText().contains("FREQUENCY GRID / IMMUTABLE SNAPSHOT") ||
       !nativeSummary->toPlainText().contains("Solver NOT_RUN") ||
       !QRegularExpression("Snapshot SHA-256: [0-9a-f]{64}")
            .match(nativeSummary->toPlainText()).hasMatch() || digestOf(logarithmic)!=logarithmicDigest)return false;
    category->setCurrentIndex(category->findData("frequency-sweep"));
    query->click();
    if(!until([&]{return query->isEnabled() && fields->topLevelItemCount()==1 &&
                         status->text().startsWith("Native snapshot /");}))return false;
    fields->setCurrentItem(fields->topLevelItem(0));
    if(!configure(invalid,"Logarithmic","0","Hz","30","GHz",31,true,false) || QFileInfo::exists(invalid) || digestOf(file)!=sourceDigest)return false;
    category->setCurrentIndex(category->findData("frequency-sweep"));
    query->click();
    if(!until([&]{return query->isEnabled() && fields->topLevelItemCount()==1 &&
                         status->text().startsWith("Native snapshot /");}))return false;
    fields->setCurrentItem(fields->topLevelItem(0));
    if(!inspector->sourceWatchValid())return false;
    const auto sourceWatchGeneration=inspector->sourceWatchGeneration();
    gridPreview->click();
    if(!panel->busy())return false;
    inspector->invalidateSourceWatchForTest();
    if(!until([&]{return !panel->busy() && panel->status().startsWith("FAILED");}) ||
       !panel->status().contains("source watch invalidated") ||
       panel->status().contains("COMPLETED") || inspector->sourceWatchValid() ||
       inspector->sourceWatchGeneration()==sourceWatchGeneration)return false;
    evidence=QJsonObject{{"linear_round_trip",true},{"logarithmic_round_trip",true},
        {"frequency_grid_preview",true},{"immutable_snapshot_digest",true},
        {"stale_preview_rejected_after_source_watch_invalidation",true},
        {"invalid_log_zero_rejected",true},{"save_as_new_only",true},{"source_sha_unchanged",true},
        {"physical_si","NOT_RUN"},{"profile_status","CONFIGURED_NOT_RUN"}};
    qInfo()<<"F045 actual Native Qt grid preview, source-watch stale rejection and F044 profile regression PASS";
    return true;
}

// F051 actual Qt controls and F050 subprocess, with shared wide-ID fixture.
static bool runF051SnapshotQualification(const QString &nativeBinary,const QTemporaryDir &dir,QJsonObject &evidence) {
    const QString portId="9007199254740993",profileId="9007199254740995";
    auto env=QProcessEnvironment::systemEnvironment();env.remove("BOARDSI_ARTWORK_REQUEST");
    const auto invoke=[&](const QStringList &args,QByteArray &out) {
        QProcess process;process.setProcessEnvironment(env);process.start(nativeBinary,args);
        if(!process.waitForStarted(15000) || !process.waitForFinished(60000) ||
           process.exitStatus()!=QProcess::NormalExit || process.exitCode()!=0)return false;
        out=process.readAllStandardOutput();return true;
    };
    const auto digestOf=[](const QString &path) {
        QFile file(path);if(!file.open(QIODevice::ReadOnly))return QString();
        QCryptographicHash hash(QCryptographicHash::Sha256);
        return hash.addData(&file)?QString::fromLatin1(hash.result().toHex()):QString();
    };
    PreviewWindow window(QString(),QString(),QString(),QString(),nativeBinary);
    window.resize(1024,768);window.show();
    auto *panel=window.nativePanel();
    auto *toggle=panel->findChild<QPushButton *>("f012InspectorToggle");
    auto *category=panel->findChild<QComboBox *>("f012InspectionCategory");
    auto *query=panel->findChild<QPushButton *>("f012InspectionQuery");
    auto *status=panel->findChild<QLabel *>("f012InspectionStatus");
    auto *fields=panel->findChild<QTreeWidget *>("f012InspectionFields");
    auto *port=panel->findChild<QPushButton *>("f051SnapshotPort");
    auto *capture=panel->findChild<QPushButton *>("f051SnapshotCapture");
    auto *label=panel->findChild<QLabel *>("f051SnapshotStatus");
    auto *inspector=static_cast<F012Inspector *>(category?category->parentWidget():nullptr);
    if(!toggle || !category || !query || !status || !fields || !port || !capture || !label || !inspector)return false;
    const auto until=[&](const std::function<bool()> &condition) {
        if(condition())return true;
        QEventLoop loop;QTimer timer;QElapsedTimer clock;clock.start();timer.setInterval(5);
        QObject::connect(&timer,&QTimer::timeout,&loop,[&]{if(condition() || clock.elapsed()>=12000)loop.quit();});
        timer.start();loop.exec();timer.stop();return condition();
    };
    const auto select=[&](const QString &name,int count=1) {
        if(!toggle->isChecked())toggle->click();
        const int index=category->findData(name);if(index<0)return false;
        // Capture deliberately suspends and retires the previous Inspector
        // session. Its asynchronous exit may still be pending when the
        // panel's busy flag clears. A disabled QPushButton::click is a no-op.
        if(!until([&]{return category->isEnabled() && query->isEnabled();})) {
            qCritical()<<"F051 FAIL inspector not ready before query"<<name<<status->text()<<panel->status();
            return false;
        }
        category->setCurrentIndex(index);
        if(!until([&]{return query->isEnabled();})) {
            qCritical()<<"F051 FAIL query disabled after category selection"<<name<<status->text();return false;
        }
        query->click();
        if(!until([&]{return query->isEnabled() && fields->topLevelItemCount()==count &&
                             status->text().startsWith("Native snapshot /");})) {
            qCritical()<<"F051 FAIL inspection publication"<<name<<"expected"<<count
                       <<"actual"<<fields->topLevelItemCount()<<status->text()<<panel->status();
            return false;
        }
        qInfo()<<"F051 inspection page PASS"<<name<<count;
        if(count>0)fields->setCurrentItem(fields->topLevelItem(0));
        return true;
    };
    const auto finished=[&]{return until([&]{return !panel->busy();});};
    const auto opened=[&](const QString &path) {
        const bool ok=window.openNativeCandidate(path) && finished() && panel->status().startsWith("COMPLETED");
        if(!ok)qCritical()<<"F051 FAIL open"<<path<<panel->status();
        return ok;
    };
    int cases=0;
    qint64 maxCaptureGap=0;
    for(const bool differential:{false,true})for(const bool dc:{false,true}) {
        const auto path=dir.filePath(QString("f051-%1-%2.bsi").arg(int(differential)).arg(int(dc)));
        qInfo()<<"F051 START case"<<differential<<dc;
        QByteArray output;
        if(!invoke({"f051-snapshot-seed",path,differential?"differential":"single",dc?"dc":"no-dc"},output)){
            qCritical()<<"F051 FAIL seed";return false;
        }
        const auto before=digestOf(path);
        if(before.size()!=64 || !opened(path) || capture->isEnabled())return false;
        if(!select("port-configurations") || !port->isEnabled() || capture->isEnabled())return false;
        const auto portRow=inspector->selectedPortConfigurationRow();
        if(portRow.value("configuration_id")!=portId ||
           portRow.value("type")!=(differential?"Differential":"SingleEnded"))return false;
        port->click();
        if(capture->isEnabled() || !select("frequency-sweep") || !capture->isEnabled())return false;
        const auto profile=inspector->selectedFrequencySweepRow();
        if(profile.value("profile_id")!=profileId || profile.value("include_dc").toBool()!=dc ||
           profile.value("mode")!=(differential?"Logarithmic":"Linear"))return false;
        if(!invoke({"capture-run-snapshot",path,before,portId,profileId,"A"},output))return false;
        const auto receipt=QJsonDocument::fromJson(output).object();
        if(!f051::validReceipt(receipt,before,portRow,profile,panel->isReadOnly()))return false;
        for(const auto &key:receipt.keys()) {
            auto invalid=receipt;invalid.remove(key);
            if(f051::validReceipt(invalid,before,portRow,profile,panel->isReadOnly()))return false;
        }
        for(const auto &key:{"port_configuration_id","frequency_profile_id","signal_definition_id",
                             "frequency_profile_revision","native_document_sha256","run_configuration_status"}) {
            auto invalid=receipt;invalid.insert(QString::fromLatin1(key),"wrong");
            if(f051::validReceipt(invalid,before,portRow,profile,panel->isReadOnly()))return false;
        }
        auto wrongSchema=receipt;wrongSchema.insert("run_configuration_snapshot_schema_version",3);
        auto wrongId=receipt;wrongId.insert("port_configuration_id",9007199254740992.0);
        if(f051::validReceipt(wrongSchema,before,portRow,profile,panel->isReadOnly()) ||
           f051::validReceipt(wrongId,before,portRow,profile,panel->isReadOnly()))return false;
        QElapsedTimer captureClock;captureClock.start();qint64 lastBeat=0;
        QTimer heartbeat;heartbeat.setInterval(10);heartbeat.setTimerType(Qt::PreciseTimer);
        QObject::connect(&heartbeat,&QTimer::timeout,&heartbeat,[&]{
            const auto now=captureClock.elapsed();maxCaptureGap=qMax(maxCaptureGap,now-lastBeat);lastBeat=now;
        });
        heartbeat.start();capture->click();
        const bool entered=panel->busy() && label->text().startsWith("Capturing");
        const bool done=finished();heartbeat.stop();
        maxCaptureGap=qMax(maxCaptureGap,captureClock.elapsed()-lastBeat);
        if(!entered || !done ||
           !panel->status().startsWith("COMPLETED") || !label->text().startsWith("Captured /") ||
           !label->text().contains(receipt.value("run_configuration_snapshot_sha256").toString()) ||
           !label->text().contains(portId) || !label->text().contains(profileId) ||
           !label->text().contains("Solver NOT_RUN; Physical SI NOT_RUN") || digestOf(path)!=before) {
            qCritical()<<"F051 FAIL actual capture"<<entered<<done<<panel->status()<<label->text();return false;
        }
        qInfo()<<"F051 actual capture PASS"<<differential<<dc;
        category->setCurrentIndex(category->findData("port-configurations"));
        category->setCurrentIndex(category->findData("frequency-sweep"));
        if(label->text().startsWith("Captured /") || panel->status().startsWith("COMPLETED"))return false;
        if(!select("frequency-sweep") || !capture->isEnabled())return false;
        capture->click();if(!panel->busy())return false;
        panel->cancel();
        if(!finished() || !label->text().startsWith("Cancelled") || digestOf(path)!=before) {
            qCritical()<<"F051 FAIL cancellation"<<panel->status()<<label->text();return false;
        }
        qInfo()<<"F051 cancellation PASS";
        if(!select("frequency-sweep") || !capture->isEnabled())return false;
        capture->click();if(!panel->busy())return false;
        category->setCurrentIndex(category->findData("port-configurations"));
        category->setCurrentIndex(category->findData("frequency-sweep"));
        if(!finished() || !label->text().startsWith("Failed") || digestOf(path)!=before) {
            qCritical()<<"F051 FAIL ABA rejection"<<panel->status()<<label->text();return false;
        }
        qInfo()<<"F051 ABA rejection PASS";
        if(!select("frequency-sweep") || !capture->isEnabled())return false;
        capture->click();if(!panel->busy())return false;
        inspector->invalidateSourceWatchForTest();
        if(!finished() || !label->text().startsWith("Failed") || capture->isEnabled() ||
           digestOf(path)!=before)return false;
        ++cases;qInfo()<<"F051 case PASS"<<cases;
    }
    if(!opened(dir.filePath("f043-single.bsi")) || !select("port-configurations",2) ||
       !port->isEnabled())return false;
    port->click();
    if(!select("frequency-sweep",0) || capture->isEnabled())return false;
    if(!opened(dir.filePath("f044-linear.bsi")) || !select("port-configurations",0) || port->isEnabled() ||
       !select("frequency-sweep") || capture->isEnabled())return false;
    panel->forget();
    if(capture->isEnabled() || port->isEnabled() || label->text().startsWith("Captured /"))return false;
    qInfo()<<"F051 GUI capture max event gap ms"<<maxCaptureGap;
    if(maxCaptureGap>200)return false;
    evidence={{"actual_worker_capture_cases",cases},{"wide_decimal_ids",true},
              {"gui_max_event_gap_ms",maxCaptureGap},{"missing_port_blocked",true},
              {"receipt_validation_negatives",true},{"selection_aba_rejected",true},
              {"cancelled_receipt_not_accepted",true},{"source_watch_stale_rejected",true},
              {"missing_sweep_blocked",true},{"source_preserved",true},
              {"solver_readiness","NOT_RUN"},{"physical_si","NOT_RUN"}};
    auto *check=panel->findChild<QPushButton *>("f055CheckInput");
    auto *report=panel->findChild<QPlainTextEdit *>("f055InputReport");
    if(!check || !report || !report->isReadOnly())return false;
    auto *readiness=panel->findChild<QPushButton *>("f065AssessReadiness");
    if(!readiness)return false;
    int preflightCases=0;
    qint64 maxPreflightGap=0;
    for(const QString &kind:QStringList{"pass","differential","missing","band","many"}) {
        qInfo()<<"F055 START"<<kind;
        const auto path=dir.filePath("f055-"+kind+".bsi");
        QByteArray output;
        if(!invoke({"f055-preflight-seed",path,kind},output))return false;
        const auto before=digestOf(path);
        if(!opened(path) || readiness->isEnabled() || check->isEnabled() || !report->toPlainText().isEmpty() ||
           !select("port-configurations") || !port->isEnabled())return false;
        const auto row=inspector->selectedPortConfigurationRow();
        port->click();
        if(check->isEnabled() || !select("frequency-sweep") || !check->isEnabled())return false;
        const auto sweep=inspector->selectedFrequencySweepRow();
        if(!invoke({"preflight-solver-input",path,before,portId,profileId,"A"},output))return false;
        const auto cli=QJsonDocument::fromJson(output).object();
        const auto render=[&](const QJsonObject &r){
            return f055::report(r,before,row,sweep,panel->isReadOnly());
        };
        const auto expected=render(cli);
        const bool pass=kind=="pass" || kind=="differential";
        if(!expected.startsWith(pass?"CHECKS_PASSED":"BLOCKED") ||
           !expected.contains("Solver NOT_RUN; Physical SI NOT_RUN") ||
           !expected.contains(cli.value("run_configuration_snapshot_sha256").toString()))return false;
        for(const auto &key:cli.keys()){
            auto invalid=cli;invalid.remove(key);
            if(!render(invalid).isEmpty())return false;
        }
        for(const auto &key:{"action","port_configuration_id","frequency_profile_id",
                            "frequency_profile_revision","native_document_sha256","solver_readiness",
                            "physical_si","run_configuration_snapshot_sha256","physical_not_evaluated"}){
            auto invalid=cli;invalid.insert(QString::fromLatin1(key),"wrong");
            if(!render(invalid).isEmpty())return false;
        }
        auto invalid=cli;invalid.insert("preflight_status",pass?"BLOCKED":"CHECKS_PASSED");
        if(!render(invalid).isEmpty())return false;
        if(kind=="missing" && (!expected.contains("MISSING_DIMENSIONS") ||
           !expected.contains("MISSING_MATERIAL") || !expected.contains("MISSING_DIELECTRIC")))return false;
        if(kind=="band" && !expected.contains("OUTSIDE_VALID_BAND"))return false;
        if(kind=="many"){
            if(expected.count("Layer[")!=128 || !expected.contains("Blocked: 130 | Omitted: 2"))return false;
            for(const auto &key:{"diagnostics_truncated","blocked_layer_count","omitted_layer_count"}){
                invalid=cli;invalid.insert(QString::fromLatin1(key),0);
                if(!render(invalid).isEmpty())return false;
            }
            auto rows=cli.value("layer_diagnostics").toArray();
            rows.replace(1,rows.at(0));invalid=cli;invalid.insert("layer_diagnostics",rows);
            if(!render(invalid).isEmpty())return false;
        }
        QElapsedTimer clock;clock.start();qint64 last=0;
        QTimer beat;beat.setInterval(10);beat.setTimerType(Qt::PreciseTimer);
        QObject::connect(&beat,&QTimer::timeout,&beat,[&]{
            const auto now=clock.elapsed();maxPreflightGap=qMax(maxPreflightGap,now-last);last=now;
        });
        beat.start();check->click();
        if(!panel->busy() || check->isEnabled() || !label->text().startsWith("Checking input"))return false;
        const bool done=finished();beat.stop();
        maxPreflightGap=qMax(maxPreflightGap,clock.elapsed()-last);
        if(!done || !panel->status().startsWith("COMPLETED") || report->isHidden() ||
           report->toPlainText()!=expected || digestOf(path)!=before){
            qCritical()<<"F055 result mismatch"<<kind<<panel->status()<<label->text();return false;
        }
        qInfo()<<"F065 START"<<kind;
        // The previous request retired the Inspector page. Query it again before clicking.
        if(!select("frequency-sweep") || !readiness->isEnabled() ||
           !invoke({"assess-solver-readiness",path,before,portId,profileId,"A"},output))return false;
        const auto assessment=QJsonDocument::fromJson(output).object();
        const auto assess=[&](const QJsonObject &r){
            return f065::report(r,before,row,sweep,panel->isReadOnly());
        };
        const auto details=assess(assessment);
        const QString result=pass?"INDETERMINATE":"BLOCKED";
        if(!details.startsWith("Assessment: "+result+" / Solver NOT_RUN; Physical SI NOT_RUN") ||
           !details.endsWith(expected) || !details.contains("Not evaluated overall (6)") ||
           !details.contains("Connectivity: INDETERMINATE") || !details.contains("Physical port: PASS"))return false;
        for(const auto &key:assessment.keys()){
            auto bad=assessment;bad.remove(key);
            if(!assess(bad).isEmpty())return false;
        }
        for(const QString &key:QStringList{"input","connectivity","physical_ports"}){
            auto bad=assessment;
            auto sectionFields=bad.value(key).toObject();
            sectionFields.insert("action","capture-run-snapshot");bad.insert(key,sectionFields);
            if(!assess(bad).isEmpty())return false;
            sectionFields.remove("action");sectionFields.insert("issues",false);bad.insert(key,sectionFields);
            if(!assess(bad).isEmpty())return false;
        }
        auto changed=assessment;
        changed.insert("assessment_status","PREFLIGHTS_PASSED");
        if(!assess(changed).isEmpty())return false;
        changed.insert("connectivity",QJsonObject{{"connectivity_status","PASS"},{"issues",QJsonArray{}}});
        if(assess(changed).startsWith("Assessment: PREFLIGHTS_PASSED /")!=pass)return false;
        clock.restart();last=0;beat.start();readiness->click();
        if(!panel->busy() || readiness->isEnabled() || check->isEnabled() ||
           !report->toPlainText().isEmpty() || !label->text().startsWith("Assessing"))return false;
        const bool assessed=finished();beat.stop();
        maxPreflightGap=qMax(maxPreflightGap,clock.elapsed()-last);
        if(!assessed || panel->status()!="COMPLETED / Solver Readiness (NOT_RUN)" ||
           report->isHidden() || report->toPlainText()!=details || digestOf(path)!=before)return false;
        qInfo()<<"F065 PASS"<<kind<<result;
        if(kind=="differential"){
            for(int mode=0;mode<3;++mode){
                if(!select("frequency-sweep") || !readiness->isEnabled())return false;
                readiness->click();if(!panel->busy())return false;
                if(mode==0)panel->cancel();
                if(mode==1){
                    category->setCurrentIndex(category->findData("port-configurations"));
                    category->setCurrentIndex(category->findData("frequency-sweep"));
                }
                if(mode==2)inspector->invalidateSourceWatchForTest();
                if(!finished() || !label->text().startsWith(mode==0?"Cancelled":"Failed") ||
                   !report->toPlainText().isEmpty() || digestOf(path)!=before)return false;
            }
        }
        if(kind=="pass"){
            category->setCurrentIndex(category->findData("port-configurations"));
            if(!report->isHidden() || !report->toPlainText().isEmpty())return false;
            for(int mode=0;mode<3;++mode){
                if(!select("frequency-sweep") || !check->isEnabled())return false;
                check->click();if(!panel->busy())return false;
                if(mode==0)panel->cancel();
                if(mode==1){
                    category->setCurrentIndex(category->findData("port-configurations"));
                    category->setCurrentIndex(category->findData("frequency-sweep"));
                }
                if(mode==2)inspector->invalidateSourceWatchForTest();
                if(!finished() || !label->text().startsWith(mode==0?"Cancelled":"Failed") ||
                   !report->toPlainText().isEmpty() || digestOf(path)!=before)return false;
            }
        }
        ++preflightCases;qInfo()<<"F055 PASS"<<kind;
    }
    panel->forget();
    if(!report->toPlainText().isEmpty() || check->isEnabled() || maxPreflightGap>200)return false;
    evidence.insert("readiness_worker_cases",preflightCases);
    evidence.insert("preflight_worker_cases",preflightCases);
    evidence.insert("preflight_max_event_gap_ms",maxPreflightGap);
    qInfo()<<"F055 actual Qt preflight PASS; maximum event gap ms"<<maxPreflightGap;
    auto *connectivity=panel->findChild<QPushButton *>("f058CheckConnectivity");
    if(!connectivity)return false;
    int connectivityCases=0;
    qint64 maxConnectivityGap=0;
    for(const QString &kind:QStringList{"single","differential"}) {
        qInfo()<<"F058 START"<<kind;
        const auto path=dir.filePath("f058-"+kind+".bsi");
        QByteArray output;
        if(!invoke({"f051-snapshot-seed",path,kind,"dc"},output))return false;
        const auto before=digestOf(path);
        if(!opened(path) || connectivity->isEnabled() || !report->toPlainText().isEmpty() ||
           !select("port-configurations") || !port->isEnabled())return false;
        const auto row=inspector->selectedPortConfigurationRow();
        port->click();
        if(connectivity->isEnabled() || !select("frequency-sweep") || !connectivity->isEnabled())return false;
        const auto sweep=inspector->selectedFrequencySweepRow();
        if(!invoke({"preflight-connectivity",path,before,portId,profileId,"A"},output))return false;
        const auto cli=QJsonDocument::fromJson(output).object();
        const auto render=[&](const QJsonObject &r){
            return f058::report(r,before,row,sweep,panel->isReadOnly());
        };
        const auto expected=render(cli);
        const bool pair=kind=="differential";
        if(!expected.startsWith("Connectivity: INDETERMINATE / Solver NOT_RUN; Physical SI NOT_RUN") ||
           !expected.contains(pair?"MISSING_SIGNAL / POSITIVE\nMISSING_SIGNAL / NEGATIVE":"MISSING_SIGNAL / SINGLE") ||
           !expected.contains(pair?"MISSING_REFERENCE / Port 3\nMISSING_REFERENCE / Port 4":"MISSING_REFERENCE / Port 2"))
            return false;
        for(const auto &key:cli.keys()){
            auto invalid=cli;invalid.remove(key);
            if(!render(invalid).isEmpty())return false;
        }
        for(const auto &key:{"action","port_configuration_id","frequency_profile_id",
                            "frequency_profile_revision","native_document_sha256","solver_readiness",
                            "physical_si","run_configuration_snapshot_sha256","connectivity_status"}){
            auto invalid=cli;invalid.insert(QString::fromLatin1(key),"wrong");
            if(!render(invalid).isEmpty())return false;
        }
        const auto simulate=[&](const QString &result,const QJsonArray &rows){
            auto changed=cli;changed.insert("connectivity_status",result);changed.insert("issues",rows);
            return render(changed);
        };
        auto issues=cli.value("issues").toArray();
        const QJsonObject blocked{{"code","INVALID_INPUT"}};
        if(!simulate("PASS",{}).startsWith("Connectivity: PASS /") ||
           !simulate("BLOCKED",{blocked}).endsWith("INVALID_INPUT") ||
           !simulate("PASS",issues).isEmpty() || !simulate("BLOCKED",{}).isEmpty() ||
           !simulate("INDETERMINATE",{blocked}).isEmpty() || !simulate("INDETERMINATE",{}).isEmpty())
            return false;
        if(pair){
            issues.insert(2,QJsonObject{{"code","DIFFERENT_REFERENCE"},{"port",2}});
            if(!simulate("INDETERMINATE",issues).contains("DIFFERENT_REFERENCE / Port 2"))return false;
        }
        const QJsonValue first=issues.at(0),tail=issues.at(issues.size()-1);
        if(!simulate("INDETERMINATE",{tail,first}).isEmpty() ||
           !simulate("INDETERMINATE",{first,first}).isEmpty())return false;
        for(const QJsonObject &bad:QList<QJsonObject>{
            {{"code","UNKNOWN"},{"port",2}},
            {{"code","MISSING_SIGNAL"},{"role",pair?"SINGLE":"NEGATIVE"}},
            {{"code","MISSING_REFERENCE"},{"port",1}},
            {{"code","MISSING_REFERENCE"},{"port",pair?5:3}},
            {{"code","MISSING_REFERENCE"},{"port","2"}},
            {{"code","MISSING_REFERENCE"},{"port",2},{"extra",true}}})
            if(!simulate("INDETERMINATE",{bad}).isEmpty())return false;
        QElapsedTimer clock;clock.start();qint64 last=0;
        QTimer beat;beat.setInterval(10);beat.setTimerType(Qt::PreciseTimer);
        QObject::connect(&beat,&QTimer::timeout,&beat,[&]{
            const auto now=clock.elapsed();maxConnectivityGap=qMax(maxConnectivityGap,now-last);last=now;
        });
        beat.start();connectivity->click();
        if(!panel->busy() || check->isEnabled() || connectivity->isEnabled() || !label->text().startsWith("Checking connectivity"))return false;
        const bool done=finished();beat.stop();
        maxConnectivityGap=qMax(maxConnectivityGap,clock.elapsed()-last);
        if(!done || !panel->status().startsWith("COMPLETED") || report->isHidden() ||
           report->toPlainText()!=expected || digestOf(path)!=before){
            qCritical()<<"F058 result mismatch"<<kind<<panel->status()<<label->text();return false;
        }
        if(kind=="single"){
            category->setCurrentIndex(category->findData("port-configurations"));
            if(!report->isHidden() || !report->toPlainText().isEmpty())return false;
            for(int mode=0;mode<3;++mode){
                if(!select("frequency-sweep") || !connectivity->isEnabled())return false;
                connectivity->click();if(!panel->busy())return false;
                if(mode==0)panel->cancel();
                if(mode==1){
                    category->setCurrentIndex(category->findData("port-configurations"));
                    category->setCurrentIndex(category->findData("frequency-sweep"));
                }
                if(mode==2)inspector->invalidateSourceWatchForTest();
                if(!finished() || !label->text().startsWith(mode==0?"Cancelled":"Failed") ||
                   !report->toPlainText().isEmpty() || digestOf(path)!=before)return false;
            }
        }
        ++connectivityCases;qInfo()<<"F058 PASS"<<kind;
    }
    panel->forget();
    if(!report->toPlainText().isEmpty() || connectivity->isEnabled() || maxConnectivityGap>200)return false;
    evidence.insert("connectivity_worker_cases",connectivityCases);
    evidence.insert("connectivity_max_event_gap_ms",maxConnectivityGap);
    qInfo()<<"F058 actual Qt connectivity PASS; maximum event gap ms"<<maxConnectivityGap;
    auto *physicalPort=panel->findChild<QPushButton *>("f061CheckPhysicalPort");
    if(!physicalPort)return false;
    int physicalPortCases=0;
    qint64 maxPhysicalPortGap=0;
    const QStringList layers{"CROSS_LAYER / Port 1","CROSS_LAYER / Port 2"};
    const QStringList planes{"OFFSET_PLANES / NEAR","OFFSET_PLANES / FAR"};
    struct PhysicalCase { QString kind, status; bool pair; QStringList diagnostics; };
    const PhysicalCase physicalCases[]{
        {"single","PASS",false,{}},
        {"differential","PASS",true,{}},
        {"collision","BLOCKED",false,{"COINCIDENT_CONTACTS / Port 1 SIGNAL + Port 1 REFERENCE"}},
        {"offset","BLOCKED",true,planes},
        {"cross-layer","INDETERMINATE",false,layers},
        {"shared","PASS",true,{}},
        {"mixed","BLOCKED",true,layers + QStringList{"CROSS_LAYER / Port 3","CROSS_LAYER / Port 4"} + planes}
    };
    QJsonObject physicalResults;
    QSet<QString> snapshots;
    for(const auto &test:physicalCases) {
        const auto &kind=test.kind;
        qInfo()<<"F062 START"<<kind;
        const auto path=dir.filePath("f062-"+kind+".bsi");
        QByteArray output;
        if(!invoke({"f062-physical-port-seed",path,kind},output))return false;
        const auto before=digestOf(path);
        if(!opened(path) || physicalPort->isEnabled() || !report->toPlainText().isEmpty() ||
           !select("port-configurations") || !port->isEnabled())return false;
        const auto row=inspector->selectedPortConfigurationRow();
        port->click();
        if(physicalPort->isEnabled() || !select("frequency-sweep") || !physicalPort->isEnabled())return false;
        const auto sweep=inspector->selectedFrequencySweepRow();
        if(row.value("type")!=(test.pair?"Differential":"SingleEnded") ||
           !invoke({"capture-run-snapshot",path,before,portId,profileId,"A"},output))return false;
        auto snapshot=QJsonDocument::fromJson(output).object();
        if(!f051::validReceipt(snapshot,before,row,sweep,panel->isReadOnly()))return false;
        const auto sha=snapshot.value("run_configuration_snapshot_sha256").toString();
        if(snapshots.contains(sha))return false;
        snapshots.insert(sha);
        if(!invoke({"preflight-physical-port",path,before,portId,profileId,"A"},output))return false;
        const auto cli=QJsonDocument::fromJson(output).object();
        const auto render=[&](const QJsonObject &r){
            return f061::report(r,before,row,sweep,panel->isReadOnly());
        };
        // Check the complete capture independently of the physical-port renderer.
        auto actual=cli;
        actual.remove("issues");
        actual.remove("physical_port_status");
        snapshot.insert("action","preflight-physical-port");
        if(actual!=snapshot || cli.value("physical_port_status")!=test.status)return false;
        QStringList lines{
            "Physical port: "+test.status+" / Solver NOT_RUN; Physical SI NOT_RUN",
            "Stored contact points and terminal planes only. No solver authorization.",
            "Port: "+portId+" | Sweep: "+profileId+" | Revision: A",
            "Snapshot SHA-256: "+sha
        };
        lines.append(test.diagnostics);
        const auto expected=lines.join('\n');
        if(render(cli)!=expected){
            qCritical()<<"F062 CLI mismatch"<<kind<<cli<<expected;return false;
        }
        const bool pair=test.pair;
        if(test.status=="PASS"){
            for(const auto &key:cli.keys()){
                auto invalid=cli;invalid.remove(key);
                if(!render(invalid).isEmpty())return false;
            }
            for(const auto &key:{"action","port_configuration_id","frequency_profile_id",
                                "frequency_profile_revision","native_document_sha256","solver_readiness",
                                "physical_si","run_configuration_snapshot_sha256","physical_port_status"}){
                auto invalid=cli;invalid.insert(QString::fromLatin1(key),"wrong");
                if(!render(invalid).isEmpty())return false;
            }
            const auto simulate=[&](const QString &result,const QJsonArray &rows){
                auto changed=cli;changed.insert("physical_port_status",result);changed.insert("issues",rows);
                return render(changed);
            };
            const QJsonObject invalidInput{{"code","INVALID_INPUT"}};
            const QJsonObject signal{{"port",1},{"role","SIGNAL"}};
            const QJsonObject reference{{"port",1},{"role","REFERENCE"}};
            const QJsonObject collision{{"code","COINCIDENT_CONTACTS"},{"first",signal},{"second",reference}};
            const QJsonObject layer{{"code","CROSS_LAYER"},{"port",2}};
            const QJsonObject offset{{"code","OFFSET_PLANES"},{"endpoint","NEAR"}};
            const QJsonObject unresolved{{"code","UNRESOLVED_PLANE"},{"endpoint","FAR"}};
            if(!simulate("BLOCKED",{invalidInput}).endsWith("INVALID_INPUT") ||
               !simulate("BLOCKED",{collision,layer}).contains("Port 1 SIGNAL + Port 1 REFERENCE\nCROSS_LAYER / Port 2") ||
               !simulate("INDETERMINATE",{layer}).endsWith("CROSS_LAYER / Port 2") ||
               !simulate("PASS",{layer}).isEmpty() || !simulate("BLOCKED",{layer}).isEmpty() ||
               !simulate("INDETERMINATE",{collision}).isEmpty() || !simulate("INDETERMINATE",{}).isEmpty() ||
               !simulate("BLOCKED",{invalidInput,layer}).isEmpty() || !simulate("BLOCKED",{layer,collision}).isEmpty() ||
               !simulate("INDETERMINATE",{layer,layer}).isEmpty())return false;
            if(pair){
                if(!simulate("BLOCKED",{layer,offset,unresolved}).endsWith("OFFSET_PLANES / NEAR\nUNRESOLVED_PLANE / FAR") ||
                   !simulate("INDETERMINATE",{unresolved}).endsWith("UNRESOLVED_PLANE / FAR") ||
                   !simulate("BLOCKED",{unresolved,offset}).isEmpty() ||
                   !simulate("BLOCKED",{offset,offset}).isEmpty())return false;
            }else if(!simulate("BLOCKED",{offset}).isEmpty() || !simulate("INDETERMINATE",{unresolved}).isEmpty())return false;
            for(const QJsonObject &bad:QList<QJsonObject>{
                {{"code","UNKNOWN"},{"port",2}},
                {{"code","CROSS_LAYER"},{"port",pair?5:3}},
                {{"code","CROSS_LAYER"},{"port","2"}},
                {{"code","CROSS_LAYER"},{"port",2},{"extra",true}},
                {{"code","OFFSET_PLANES"},{"endpoint","SIDE"}},
                {{"code","COINCIDENT_CONTACTS"},{"first",reference},{"second",signal}},
                {{"code","COINCIDENT_CONTACTS"},{"first",signal},{"second",signal}},
                {{"code","COINCIDENT_CONTACTS"},{"first",QJsonObject{{"port",1},{"role","OTHER"}}},{"second",reference}}})
                if(!simulate("INDETERMINATE",{bad}).isEmpty() || !simulate("BLOCKED",{bad}).isEmpty())return false;
        }
        QElapsedTimer clock;clock.start();qint64 last=0;
        QTimer beat;beat.setInterval(10);beat.setTimerType(Qt::PreciseTimer);
        QObject::connect(&beat,&QTimer::timeout,&beat,[&]{
            const auto now=clock.elapsed();maxPhysicalPortGap=qMax(maxPhysicalPortGap,now-last);last=now;
        });
        beat.start();physicalPort->click();
        if(!panel->busy() || check->isEnabled() || connectivity->isEnabled() || physicalPort->isEnabled() || !label->text().startsWith("Checking physical port"))return false;
        const bool done=finished();beat.stop();
        maxPhysicalPortGap=qMax(maxPhysicalPortGap,clock.elapsed()-last);
        if(!done || !panel->status().startsWith("COMPLETED") || report->isHidden() ||
           report->toPlainText()!=expected || digestOf(path)!=before){
            qCritical()<<"F061 result mismatch"<<kind<<panel->status()<<label->text();return false;
        }
        if(kind=="single"){
            category->setCurrentIndex(category->findData("port-configurations"));
            if(!report->isHidden() || !report->toPlainText().isEmpty())return false;
            for(int mode=0;mode<3;++mode){
                if(!select("frequency-sweep") || !physicalPort->isEnabled())return false;
                physicalPort->click();if(!panel->busy())return false;
                if(mode==0)panel->cancel();
                if(mode==1){
                    category->setCurrentIndex(category->findData("port-configurations"));
                    category->setCurrentIndex(category->findData("frequency-sweep"));
                }
                if(mode==2)inspector->invalidateSourceWatchForTest();
                if(!finished() || !label->text().startsWith(mode==0?"Cancelled":"Failed") ||
                   !report->toPlainText().isEmpty() || digestOf(path)!=before)return false;
            }
        }
        physicalResults.insert(kind,QJsonObject{{"status",test.status},{"snapshot",sha},
                                                 {"issues",cli.value("issues")}});
        ++physicalPortCases;qInfo()<<"F062 PASS"<<kind<<test.status<<test.diagnostics;
    }
    panel->forget();
    if(!report->toPlainText().isEmpty() || physicalPort->isEnabled() || maxPhysicalPortGap>200)return false;
    if(physicalPortCases!=7 || physicalResults.size()!=7)return false;
    evidence.insert("f062_physical_port_results",physicalResults);
    evidence.insert("physical_port_worker_cases",physicalPortCases);
    evidence.insert("physical_port_max_event_gap_ms",maxPhysicalPortGap);
    qInfo()<<"F061 actual Qt physical port PASS; maximum event gap ms"<<maxPhysicalPortGap;
    QJsonObject readinessResults;
    qint64 maxReadinessGap=0;
    snapshots.clear();
    struct ReadinessCase { QString kind, status; };
    const ReadinessCase assessments[]{
        {"single","PREFLIGHTS_PASSED"}, {"differential","PREFLIGHTS_PASSED"},
        {"missing-paths","INDETERMINATE"}, {"material","BLOCKED"},
        {"collision","BLOCKED"}, {"incomplete","BLOCKED"}, {"mixed","BLOCKED"}
    };
    for(const auto &test:assessments){
        const auto &kind=test.kind;
        qInfo()<<"F066 START"<<kind;
        const auto path=dir.filePath("f066-"+kind+".bsi");
        QByteArray output;
        if(!invoke({"f066-readiness-seed",path,kind},output))return false;
        const auto before=digestOf(path);
        if(before.isEmpty() || !opened(path) || readiness->isEnabled() ||
           !report->toPlainText().isEmpty() || !select("port-configurations") || !port->isEnabled())return false;
        const auto row=inspector->selectedPortConfigurationRow();
        port->click();
        if(readiness->isEnabled() || !select("frequency-sweep") || !readiness->isEnabled())return false;
        const auto sweep=inspector->selectedFrequencySweepRow();
        const auto run=[&](const QString &action){
            if(!invoke({action,path,before,portId,profileId,"A"},output))return QJsonObject{};
            return QJsonDocument::fromJson(output).object();
        };
        const auto saved=run("capture-run-snapshot");
        if(!f051::validReceipt(saved,before,row,sweep,panel->isReadOnly()))return false;
        const auto sha=saved.value("run_configuration_snapshot_sha256").toString();
        if(snapshots.contains(sha))return false;
        snapshots.insert(sha);
        auto expected=saved;
        expected.insert("action","assess-solver-readiness");
        expected.insert("assessment_status",test.status);
        expected.insert("physical_not_evaluated",QJsonArray::fromStringList(f055::physicalChecks().mid(2)));
        const auto appendSection=[&](const QString &name,const QString &action){
            auto part=run(action);
            if(part.value("action")!=action)return false;
            for(auto it=saved.constBegin();it!=saved.constEnd();++it){
                const auto value=part.take(it.key());
                if(it.key()!="action" && value!=it.value())return false;
            }
            expected.insert(name,part);
            return true;
        };
        if(!appendSection("input","preflight-solver-input") ||
           !appendSection("connectivity","preflight-connectivity") ||
           !appendSection("physical_ports","preflight-physical-port") ||
           run("assess-solver-readiness")!=expected)return false;
        const auto render=[&](const QJsonObject &r){
            return f065::report(r,before,row,sweep,panel->isReadOnly());
        };
        const auto details=render(expected);
        if(!details.startsWith("Assessment: "+test.status+" / Solver NOT_RUN; Physical SI NOT_RUN") ||
           !details.contains(sha))return false;
        auto bad=expected;
        bad.insert("assessment_status",test.status=="BLOCKED"?"PREFLIGHTS_PASSED":"BLOCKED");
        if(!render(bad).isEmpty())return false;
        QElapsedTimer clock;clock.start();qint64 last=0;
        QTimer beat;beat.setInterval(10);beat.setTimerType(Qt::PreciseTimer);
        QObject::connect(&beat,&QTimer::timeout,&beat,[&]{
            const auto now=clock.elapsed();maxReadinessGap=qMax(maxReadinessGap,now-last);last=now;
        });
        beat.start();readiness->click();
        if(!panel->busy() || readiness->isEnabled() || !report->toPlainText().isEmpty())return false;
        const bool done=finished();beat.stop();
        maxReadinessGap=qMax(maxReadinessGap,clock.elapsed()-last);
        if(!done || panel->status()!="COMPLETED / Solver Readiness (NOT_RUN)" ||
           report->isHidden() || report->toPlainText()!=details || digestOf(path)!=before)return false;
        if(kind=="single"){
            if(!select("frequency-sweep") || !readiness->isEnabled())return false;
            readiness->click();if(!panel->busy())return false;
            panel->cancel();
            if(!finished() || !label->text().startsWith("Cancelled") ||
               !report->toPlainText().isEmpty() || digestOf(path)!=before)return false;
        }
        readinessResults.insert(kind,expected);
        qInfo()<<"F066 PASS"<<kind<<test.status;
    }
    panel->forget();
    if(readinessResults.size()!=7 || maxReadinessGap>200 || readiness->isEnabled() ||
       !report->toPlainText().isEmpty())return false;
    evidence.insert("f066_readiness_results",readinessResults);
    evidence.insert("f066_max_event_gap_ms",maxReadinessGap);
    qInfo()<<"F066 actual Qt readiness PASS; maximum event gap ms"<<maxReadinessGap;
    auto *analyze=panel->findChild<QPushButton *>("g007Analyze");
    auto *structure=panel->findChild<QComboBox *>("g007Structure");
    if(!analyze || !structure || analyze->isEnabled())return false;
    struct CouponCase {QString name;int index;double impedance;};
    const CouponCase coupons[]={{"PH-05",0,54.809271},{"PH-06A",0,52.410964},
                                {"top",1,61.508485},{"bottom",2,61.508485}};
    QJsonObject analysis;
    for(const auto &test:coupons) {
        qInfo()<<"G007 START"<<test.name;
        const auto path=dir.filePath("g007-"+test.name+".bsi");
        QByteArray output;
        if(!invoke({"g007-coupon-seed",path,test.name},output))return false;
        const auto before=digestOf(path);
        if(before.isEmpty() || !opened(path) || !select("port-configurations") || !port->isEnabled())return false;
        const auto row=inspector->selectedPortConfigurationRow();
        port->click();
        if(!select("frequency-sweep") || !analyze->isEnabled())return false;
        const auto sweep=inspector->selectedFrequencySweepRow();
        if(!invoke({"capture-run-snapshot",path,before,portId,profileId,"A"},output))return false;
        const auto saved=QJsonDocument::fromJson(output).object();
        structure->setCurrentIndex(test.index);
        analyze->click();
        if(!panel->busy() || analyze->isEnabled() || structure->isEnabled() ||
           !report->toPlainText().isEmpty())return false;
        if(!finished() || panel->status()!="COMPLETED / Lossless coupon" ||
           report->isHidden() || digestOf(path)!=before) {
            qCritical()<<"G007 failed"<<panel->status()<<label->text();return false;
        }
        const auto result=panel->analysisReceiptForTest();
        auto captureOnly=result;
        auto values=captureOnly.take("result").toObject();
        captureOnly.insert("action","capture-run-snapshot");
        const auto shown=report->toPlainText();
        if(captureOnly!=saved || std::abs(values.value("z0_ohm").toDouble()-test.impedance)>0.000001 ||
           !shown.contains(saved.value("run_configuration_snapshot_sha256").toString()))return false;
        struct Display {QString key,prefix,unit;double scale;};
        const Display units[]={{"z0_ohm","Z0 = "," Ω",1},{"delay_s","Total delay = "," ps",1e12},
            {"delay_s_per_m","Delay = "," ns/m",1e9},{"epsilon_effective","Effective permittivity = ","",1},
            {"c_f_per_m","C' = "," pF/m",1e12},{"c0_f_per_m","C0' = "," pF/m",1e12},
            {"lext_h_per_m","External L' = "," nH/m",1e9}};
        for(const auto &field:units) {
            const auto expected=QString::number(values.value(field.key).toDouble()*field.scale,'g',12);
            if(!shown.contains(field.prefix+expected+field.unit))return false;
        }
        analysis.insert(test.name,QJsonObject{{"worker",result},{"display",shown}});
        auto bad=result;
        values.insert("z0_ohm",-1);
        bad.insert("result",values);
        if(!g007::report(bad,before,row,sweep,panel->isReadOnly(),structure->currentData().toString()).isEmpty())return false;
        structure->setCurrentIndex(test.index==0?1:0);
        if(!report->toPlainText().isEmpty() || !report->isHidden())return false;
        if(test.index==1) {
            if(!select("frequency-sweep") || !analyze->isEnabled())return false;
            analyze->click();
            if(!finished() || !panel->status().startsWith("FAILED") || !report->toPlainText().isEmpty())return false;
            structure->setCurrentIndex(test.index);
            if(!select("frequency-sweep") || !analyze->isEnabled())return false;
            analyze->click();
            if(!panel->busy())return false;
            panel->cancel();
            if(!finished() || !label->text().startsWith("Cancelled") || !report->toPlainText().isEmpty())return false;
        }
        if(digestOf(path)!=before)return false;
        qInfo()<<"G007 PASS"<<test.name<<shown;
        structure->setCurrentIndex(test.index);
        auto *runSweep=panel->findChild<QPushButton *>("h006Run");
        auto *gridTable=panel->findChild<QTableWidget *>("h006Table");
        auto *exportButton=panel->findChild<QPushButton *>("h007Export");
        if(!exportButton)return false;
        const auto cleared=[&]{return !exportButton->isEnabled() && gridTable->isHidden() && !gridTable->rowCount() &&
                                      panel->sweepReceiptForTest().isEmpty();};
        if(!runSweep || !gridTable || !cleared() || !select("frequency-sweep") ||
           !runSweep->isEnabled())return false;
        runSweep->click();
        if(!panel->busy() || runSweep->isEnabled() || !finished() ||
           panel->status()!="COMPLETED / S-parameters" || gridTable->isHidden() ||
           !label->text().contains("Zref = 50 Ω") || digestOf(path)!=before) {
            qCritical()<<"H006 failed"<<test.name<<panel->status()<<label->text();return false;
        }
        const auto response=panel->sweepReceiptForTest();
        const auto data=response.value("s_parameters").toObject();
        const auto points=data.value("points").toArray();
        const auto request=response.value("request_id").toString();
        const auto valid=[&](QJsonObject candidate,QString token) {
            return !h006::validate(candidate,saved,token,row,sweep,panel->isReadOnly(),
                                    structure->currentData().toString()).isEmpty();
        };
        if(!valid(response,request) || valid(response,request+"0") || points.size()!=31 ||
           gridTable->rowCount()!=31 || gridTable->columnCount()!=9)return false;
        auto corrupt=response;
        corrupt.insert("frequency_grid_snapshot_sha256",QString(64,'x'));
        if(valid(corrupt,request))return false;
        auto truncated=data;
        auto missing=points;
        missing.removeLast();
        truncated.insert("points",missing);
        corrupt=response;
        corrupt.insert("s_parameters",truncated);
        if(valid(corrupt,request))return false;
        const auto checkDisplay=[&](const QJsonArray &values) {
            if(values.size()!=31)return false;
            for(int i=0;i<31;++i) {
                const auto point=values.at(i).toObject();
                const auto matrix=point.value("s").toArray();
                if(gridTable->item(i,0)->text().toDouble()!=point.value("frequency_hz").toDouble())return false;
                for(int j=0;j<4;++j) {
                    const auto z=matrix.at(j/2).toArray().at(j%2).toArray();
                    const double x=z.at(0).toDouble(),y=z.at(1).toDouble();
                    const double amplitude=std::sqrt(x*x+y*y);
                    const auto phase=gridTable->item(i,2*j+2)->text();
                    bool ok=false;
                    const double displayed=gridTable->item(i,2*j+1)->text().toDouble(&ok);
                    if(!ok)return false;
                    if(amplitude==0) {
                        if(displayed!=0 || phase!="undefined")return false;
                    } else {
                        const double unit=std::pow(10.0,std::floor(std::log10(amplitude))-9);
                        const double degrees=phase.toDouble(&ok);
                        if(!ok || std::abs(displayed-amplitude)>0.5*unit+3e-16 ||
                           std::abs(degrees-std::atan2(y,x)*180/std::acos(-1.0))>0.500001e-6)return false;
                    }
                }
            }
            return true;
        };
        if(!checkDisplay(points))return false;
        const auto asymmetric=QJsonDocument::fromJson(
            R"({"frequency_hz":1,"s":[[[0,0],[0,1]],[[-1,0],[0,-1]]]})").object();
        if(h006::formatPoint(asymmetric)!=QStringList{"1","0","undefined","1","90.000000",
                                                        "1","180.000000","1","-90.000000"})return false;
        QTemporaryDir exportDir;
        const auto outputPath=exportDir.filePath("coupon.s2p");
        double worstError=0;
        if(!exportDir.isValid() || !exportButton->isEnabled() ||
           panel->exportForTest(outputPath,request+"0") || QFileInfo::exists(outputPath) ||
           panel->exportForTest(exportDir.filePath("wrong.bsi"),request) ||
           !panel->exportForTest(outputPath,request) ||
           !h007::verifyFile(outputPath,data,worstError))return false;
        const auto exportedDigest=digestOf(outputPath);
        if(exportedDigest.isEmpty() || h007::save(outputPath,"replacement",
           [](QSaveFile &out,const QByteArray &bytes){return out.write(bytes.left(3));}) ||
           digestOf(outputPath)!=exportedDigest)return false;
        const QJsonObject fixture{{"reference_ohm",72.125},{"points",QJsonArray{asymmetric}}};
        double fixtureError=0;
        if(!h007::save(outputPath,h007::encode(fixture),
            [](QSaveFile &out,const QByteArray &bytes){return out.write(bytes);}) ||
           !h007::verifyFile(outputPath,fixture,fixtureError) || fixtureError!=0)return false;
        structure->setCurrentIndex(test.index==0?1:0);
        if(!cleared() || panel->exportForTest(outputPath,request) ||
           !h007::verifyFile(outputPath,fixture,fixtureError) || digestOf(path)!=before)return false;
        qInfo()<<"H007 PASS"<<test.name<<"31 points, max complex error"<<worstError;
        if(test.index==1) {
            if(!select("frequency-sweep"))return false;
            runSweep->click();
            if(!finished() || !panel->status().startsWith("FAILED") || !cleared())return false;
            structure->setCurrentIndex(test.index);
            if(!select("frequency-sweep"))return false;
            runSweep->click();
            if(!until([&]{return panel->status()=="RUNNING / Native execute-s-parameters";}))return false;
            panel->cancel();
            if(!finished() || !label->text().startsWith("Cancelled") || !cleared())return false;
        }
        if(before!=digestOf(path))return false;
        qInfo()<<"H006 PASS"<<test.name<<"31 frequencies, 124 magnitude/phase pairs";
        auto *lossy=panel->findChild<QPushButton *>("i006Run");
        const bool dual=test.index==0;
        const auto launchLoss=[&](QString temperature) {
            structure->setCurrentIndex(test.index);
            if(!lossy || !select("frequency-sweep") || !lossy->isEnabled())return false;
            QTimer::singleShot(0,panel,[panel,temperature,dual]{
                auto *dialog=panel->findChild<QDialog *>("i006Dialog");
                if(!dialog)return;
                const auto edits=dialog->findChildren<QLineEdit *>();
                const auto modes=dialog->findChildren<QComboBox *>();
                if(edits.size()!=(dual?4:3) || modes.size()!=2) {dialog->reject();return;}
                edits.at(0)->setText("I006 synthetic coupon");
                edits.at(1)->setText(temperature);
                edits.at(2)->setText("0.0002");
                if(dual)edits.at(3)->setText("0.0004");
                modes.at(0)->setCurrentIndex(dual?1:0);
                modes.at(1)->setCurrentText("none");
                for(auto *box:dialog->findChildren<QCheckBox *>())box->setChecked(true);
                dialog->accept();
            });
            lossy->click();
            return panel->busy() && cleared() && !lossy->isEnabled();
        };
        if(!launchLoss("23") || !finished() || panel->status()!="COMPLETED / Lossy analysis" ||
           !label->text().contains("No skin effect") || gridTable->isHidden() ||
           gridTable->columnCount()!=13 || gridTable->rowCount()!=31 || !exportButton->isEnabled()) {
            qCritical()<<"I006 failed"<<test.name<<panel->status()<<label->text();return false;
        }
        const auto lossResult=panel->sweepReceiptForTest();
        const auto loss=lossResult.value("lossy").toObject();
        const auto samples=loss.value("points").toArray();
        const auto lossId=lossResult.value("request_id").toString();
        const i006::Request expected{dual?"combined":"conductor",loss.value("evidence").toObject()};
        const auto accepted=[&](QJsonObject candidate,const QString &id) {
            return !i006::validate(candidate,saved,id,row,sweep,panel->isReadOnly(),
                                    structure->currentData().toString(),expected).isEmpty();
        };
        if(!accepted(lossResult,lossId) || accepted(lossResult,request) ||
           !checkDisplay(samples) || samples.size()!=31)return false;
        for(auto key:{"model","evidence","points","band_hz","reference_ohm"}) {
            auto broken=loss;
            broken.remove(key);
            auto candidate=lossResult;
            candidate.insert("lossy",broken);
            if(accepted(candidate,lossId))return false;
        }
        for(int i=0;i<31;++i) {
            int column=9;
            for(auto key:{"r_ohm_per_m","l_h_per_m","g_s_per_m","c_f_per_m"}) {
                bool ok=false;
                const double v=gridTable->item(i,column++)->text().toDouble(&ok);
                if(!ok || v!=samples.at(i).toObject().value(key).toDouble(-1))return false;
            }
        }
        const auto lossPath=exportDir.filePath("lossy.s2p");
        const auto prior=digestOf(outputPath);
        double lossError=0;
        if(panel->exportForTest(outputPath,request) || panel->exportForTest(path,lossId) ||
           h007::save(outputPath,h007::encode(loss),
               [](QSaveFile &out,const QByteArray &bytes){return out.write(bytes.left(17));}) ||
           prior.isEmpty() || digestOf(outputPath)!=prior ||
           !panel->exportForTest(lossPath,lossId) || !h007::verifyFile(lossPath,loss,lossError) ||
           digestOf(path)!=before)return false;
        const auto lossDigest=digestOf(lossPath);
        auto truncatedLoss=loss;
        truncatedLoss.insert("points",QJsonArray{samples.at(0)});
        auto incomplete=lossResult;
        incomplete.insert("lossy",truncatedLoss);
        if(accepted(incomplete,lossId) || lossDigest.isEmpty())return false;
        structure->setCurrentIndex(dual?1:0);
        if(!cleared() || panel->exportForTest(outputPath,lossId))return false;
        if(test.index==1) {
            if(!launchLoss("24") || !finished() || !panel->status().startsWith("FAILED") || !cleared())return false;
            if(!launchLoss("23") || !until([&]{return panel->status()=="RUNNING / Native execute-lossy";}))return false;
            panel->cancel();
            if(!finished() || !label->text().startsWith("Cancelled") || !cleared())return false;
        }
        if(digestOf(path)!=before || !h007::verifyFile(outputPath,fixture,fixtureError))return false;
        if(panel->exportForTest(outputPath,lossId) || digestOf(outputPath)!=prior ||
           digestOf(lossPath)!=lossDigest)return false;
        qInfo()<<"I007 PASS"<<test.name<<expected.mode<<"31 frequencies, 124 complex values, max error"<<lossError;
        qInfo()<<"I006 PASS"<<test.name<<expected.mode<<"31 frequencies, 124 RLGC values and 124 S pairs";
        panel->forget();
    }
    evidence.insert("g007_analysis",analysis);
    qInfo()<<"F051 actual Qt Snapshot Capture, wide IDs and fail-closed lifecycle PASS";
    return cases==4;
}

static int runF011LargeArtworkSelftest(const QString &nativeBinary) {
    if(!f011StreamNegativeSelftest())return 1;
    QTemporaryDir dir;
    if(!dir.isValid())return 2;
    PreviewWindow window(QString(),QString(),QString(),QString(),nativeBinary);
    window.show();
    auto *panel=window.nativePanel();
    auto *view=panel->findChild<QGraphicsView *>("f006KiCadArtwork");
    auto *filter=panel->findChild<QComboBox *>("f006KiCadLayerFilter");
    auto *summary=panel->findChild<QPlainTextEdit *>("f0031NativeSummary");
    auto *fit=panel->findChild<QPushButton *>("f011NativeFit");
    if(!view || !filter || !summary || !fit)return 2;
    auto *toggle=panel->findChild<QPushButton *>("f012InspectorToggle");
    auto *category=panel->findChild<QComboBox *>("f012InspectionCategory");
    auto *query=panel->findChild<QPushButton *>("f012InspectionQuery");
    auto *offset=panel->findChild<QSpinBox *>("f012InspectionOffset");
    auto *parentIndex=panel->findChild<QSpinBox *>("f012InspectionParent");
    auto *status=panel->findChild<QLabel *>("f012InspectionStatus");
    auto *raw=panel->findChild<QPlainTextEdit *>("f012InspectionDetails");
    auto *inspector=static_cast<F012Inspector *>(category?category->parentWidget():nullptr);
    if(!toggle || !category || !query || !offset || !parentIndex || !status || !raw || !inspector)return 2;
    QJsonArray measurements,transportAB,closeSamples,inspectionMeasurements,f013Performance,f013AB,f013Mixed;
    QJsonObject f013Stress;
    QJsonArray f015Highlight;
    QJsonObject f015Lifecycle,f016ViewRestore,f017LayerSummary,f018LayerNavigation;
    QJsonArray f018Timings, f020Timings;
    QJsonObject f020MemberReveal, f021Return;
    QJsonArray f021Cases, f022Cases;
    QJsonObject f022Return;
    QJsonArray f023Cases, f023Boundaries, f024Boundaries, f024Large;
    QJsonObject f024Negative, f025State, f026State, f027State, f027Evidence, f028State, f028Evidence;
    QJsonObject f029State, f029Evidence, f030State, f030Evidence, f031Evidence, f032Evidence;
    QJsonObject f033Evidence;
    const auto f033Path=dir.filePath("f033-worker-timing.json");
    QJsonObject f023Negative;
    QJsonObject inspectionLifecycle;
    qint64 workerRss=-1;
    auto finish=[&](qint64 &elapsedMs,qint64 &maxGap) {
        workerRss=-1;
        QEventLoop loop;
        QTimer timer;
        QElapsedTimer elapsed;elapsed.start();
        qint64 last=0;
        timer.setInterval(10);
        QObject::connect(&timer,&QTimer::timeout,&loop,[&] {
            const auto now=elapsed.elapsed();
            maxGap=qMax(maxGap,now-last);last=now;
            workerRss=qMax(workerRss,f011ResidentSample(panel->workerPidForTest()));
            // Include the first actual paint of a newly accepted visible
            // scene, not merely the receipt/state transition.
            if((!panel->busy() && !panel->artworkPaintPendingForTest()) || now>120000)loop.quit();
        });
        if(panel->busy() || panel->artworkPaintPendingForTest()) {timer.start();loop.exec();timer.stop();}
        elapsedMs=elapsed.elapsed();
        return !panel->busy() && !panel->artworkPaintPendingForTest() &&
            view->viewport()->updatesEnabled() && view->isInteractive() &&
            panel->status().startsWith("COMPLETED");
    };
    const auto inspect=[&](int count,bool mixed) {
        if(!view->isVisible() || filter->count()!=3 ||
           view->scene()->items().size()!=count)return false;
        QVector<bool> seen(count,false);
        for(auto *graphics:view->scene()->items()) {
            if(!(graphics->flags() & QGraphicsItem::ItemIsSelectable))return false;
            if(const auto *ring=qgraphicsitem_cast<QGraphicsPathItem *>(graphics)) {
                if(!mixed)return false;
                const auto box=ring->path().boundingRect();
                const auto x=qRound(box.center().x()),y=qRound(box.center().y());
                const auto i=y*100+x;
                if(i<0 || i>=count || i%2!=1 || x<0 || x>=100 || seen.at(i) ||
                   qAbs(box.center().x()-x)>1e-9 || qAbs(box.center().y()-y)>1e-9 ||
                   qAbs(box.width()-0.6)>1e-9 || qAbs(box.height()-0.6)>1e-9 ||
                   ring->path().contains(QPointF(x,y)) ||
                   !ring->path().contains(QPointF(x+0.225,y)) ||
                   ring->data(0).toString()!="*" ||
                   !ring->data(1).toStringList().contains("F.Cu") ||
                   !ring->data(1).toStringList().contains("B.Cu") ||
                   !ring->toolTip().contains(QString("f011-synthetic-%1 /").arg(i)))
                    return false;
                seen[i]=true;
                continue;
            }
            const auto *line=qgraphicsitem_cast<QGraphicsLineItem *>(graphics);
            if(!line)return false;
            const auto p=line->line();
            const auto x=qRound(p.x1()),y=qRound(p.y1());
            const auto i=y*100+x;
            if(i<0 || i>=count || x<0 || x>=100 || seen.at(i) || (mixed && i%2!=0) ||
               qAbs(p.x1()-x)>1e-9 || qAbs(p.y1()-y)>1e-9 ||
               qAbs(p.x2()-x-0.25)>1e-9 || qAbs(p.y2()-y)>1e-9 ||
               qAbs(line->pen().widthF()-0.1)>1e-9 ||
               line->data(0).toString()!=(i%2 ? "B.Cu":"F.Cu") ||
               !line->toolTip().contains(QString("f011-synthetic-%1#0 /").arg(i)))
                return false;
            seen[i]=true;
        }
        filter->setCurrentIndex(filter->findText("F.Cu"));
        int visible=0;
        for(auto *item:view->scene()->items())if(item->isVisible())++visible;
        if(visible!=(mixed?count:(count+1)/2))return false;
        filter->setCurrentIndex(filter->findText("B.Cu"));
        visible=0;
        for(auto *item:view->scene()->items())if(item->isVisible())++visible;
        if(visible!=count/2)return false;
        filter->setCurrentIndex(0);
        auto *picked=view->scene()->itemAt(QPointF(0.125,0),QTransform());
        if(!picked || !picked->toolTip().contains("f011-synthetic-0#0 /"))return false;
        picked->setSelected(true);
        if(view->scene()->selectedItems().size()!=1 || !fit->isVisible())return false;
        const auto before=view->transform().m11();
        const QPoint local(80,80);
        const QPoint global=view->viewport()->mapToGlobal(local);
        auto *bar=view->horizontalScrollBar();
        // The viewport aspect ratio is platform-dependent. Establish the
        // actual scrollable range instead of assuming a fixed zoom factor.
        for(int n=0;n<40 && (n==0 || bar->maximum()<=bar->minimum()+20);++n) {
            QWheelEvent wheel(QPointF(local),QPointF(global),QPoint(),QPoint(0,120),
                Qt::NoButton,Qt::NoModifier,Qt::NoScrollPhase,false);
            QCoreApplication::sendEvent(view->viewport(),&wheel);
        }
        const auto zoomed=view->transform().m11();
        if(!(zoomed>before) || bar->maximum()<=bar->minimum()+20)return false;
        bar->setValue(bar->minimum()+(bar->maximum()-bar->minimum())/2);
        const int offset=bar->value();
        QMouseEvent press(QEvent::MouseButtonPress,QPointF(local),QPointF(global),
            Qt::MiddleButton,Qt::MiddleButton,Qt::NoModifier);
        QMouseEvent move(QEvent::MouseMove,QPointF(local+QPoint(10,0)),
            QPointF(global+QPoint(10,0)),Qt::NoButton,Qt::MiddleButton,Qt::NoModifier);
        QMouseEvent release(QEvent::MouseButtonRelease,QPointF(local+QPoint(10,0)),
            QPointF(global+QPoint(10,0)),Qt::MiddleButton,Qt::NoButton,Qt::NoModifier);
        QCoreApplication::sendEvent(view->viewport(),&press);
        QCoreApplication::sendEvent(view->viewport(),&move);
        QCoreApplication::sendEvent(view->viewport(),&release);
        if(bar->value()>=offset)return false;
        fit->click();
        return view->transform().m11()<zoomed;
    };
    const QList<QPair<int,bool>> cases={{128,false},{129,false},{1000,false},
        {10000,false},{10000,true},{10001,false},{100000,false},
        {128,true},{129,true},{1000,true},{10001,true},{100000,true}};
    for(const auto &entry:cases) {
        const int count=entry.first;
        const bool mixed=entry.second;
        const auto file=dir.filePath(QString("fixture-%1-%2.bsi").arg(count).arg(mixed?1:0));
        QProcess seed;
        auto env=QProcessEnvironment::systemEnvironment();
        env.remove("BOARDSI_ARTWORK_REQUEST");
        seed.setProcessEnvironment(env);
        QStringList arguments={"f011-seed",file,QString::number(count)};
        if(mixed)arguments<<"mixed";
        seed.start(nativeBinary,arguments);
        if(!seed.waitForStarted(15000) || !seed.waitForFinished(mixed && count==100000?240000:120000) ||
           seed.exitStatus()!=QProcess::NormalExit || seed.exitCode()!=0) {
            qWarning().noquote()<<"F011 fixture seed"<<count<<"mixed"<<mixed
                <<"state"<<seed.state()<<"error"<<seed.errorString()
                <<"exit"<<seed.exitCode()<<seed.readAllStandardError();
            return 1;
        }
        const auto legacy=QJsonDocument::fromJson(seed.readAllStandardOutput()).object();
        if(legacy.value("traces").toInt()!=(mixed?(count+1)/2:count) ||
           legacy.value("vias").toInt()!=(mixed?count/2:0) ||
           (count>128 && legacy.value("artwork_status").toString()!="NOT_RENDERED"))
            return 1;
        if(count==128 && !mixed) {
            // Controlled same-binary, same-file transport A/B: alternate order,
            // three pairs. Legacy and reconstructed framed receipts must agree
            // exactly. This does not claim an old-vs-new GUI speedup.
            const QString token="0123456789abcdef0123456789abcdef";
            for(int repeat=0;repeat<3;++repeat) {
                QJsonObject receipts[2];
                qint64 times[2]={0,0},sizes[2]={0,0};
                for(int order=0;order<2;++order) {
                    const int mode=(order+repeat)%2;
                    QProcess worker;
                    auto e=QProcessEnvironment::systemEnvironment();
                    e.remove("BOARDSI_ARTWORK_REQUEST");
                    if(mode==1)e.insert("BOARDSI_ARTWORK_REQUEST",token);
                    worker.setProcessEnvironment(e);
                    QElapsedTimer clock;clock.start();
                    worker.start(nativeBinary,{"open",file});
                    if(!worker.waitForStarted(15000) || !worker.waitForFinished(60000) ||
                       worker.exitStatus()!=QProcess::NormalExit || worker.exitCode()!=0)return 1;
                    const auto bytes=worker.readAllStandardOutput();
                    times[mode]=clock.elapsed();sizes[mode]=bytes.size();
                    if(mode==0) {
                        QJsonParseError parse;
                        const auto doc=QJsonDocument::fromJson(bytes,&parse);
                        if(parse.error!=QJsonParseError::NoError || !doc.isObject())return 1;
                        receipts[mode]=doc.object();
                    } else {
                        F011ArtworkStream decoder;decoder.reset(token);
                        if(!decoder.feed(bytes) || !decoder.finish(receipts[mode]))return 1;
                    }
                }
                if(receipts[0]!=receipts[1] ||
                   receipts[0].value("artwork_status").toString()!="RENDERABLE")return 1;
                transportAB.append(QJsonObject{{"repeat",repeat+1},
                    {"legacy_ms",times[0]},{"framed_ms",times[1]},
                    {"legacy_bytes",sizes[0]},{"framed_bytes",sizes[1]},
                    {"exact_receipt_equal",true}});
            }
        }
        qint64 elapsed=0,gap=0;
        QElapsedTimer coldClock;coldClock.start();
        // Arm only the existing Mixed 10K open-session, not later sessions.
        const bool f033=mixed && count==10000;
        if(f033) {
            if(QFileInfo::exists(f033Path) || qEnvironmentVariableIsSet("BOARDSI_F033_TRACE_PATH") ||
               !qputenv("BOARDSI_F033_TRACE_PATH",QFile::encodeName(f033Path)))return 1;
#if defined(Q_OS_WIN) && defined(Q_PROCESSOR_X86_64)
            if(qEnvironmentVariableIsSet("BOARDSI_F034_GUI_PID") ||
               !qputenv("BOARDSI_F034_GUI_PID",QByteArray::number(QCoreApplication::applicationPid())))return 1;
#endif
        }
        const bool opened=window.openNativeCandidate(file) && finish(elapsed,gap);
        if(f033) {
            qunsetenv("BOARDSI_F033_TRACE_PATH");
#if defined(Q_OS_WIN) && defined(Q_PROCESSOR_X86_64)
            qunsetenv("BOARDSI_F034_GUI_PID");
#endif
        }
        if(!opened || panel->loadedPath()!=file) {
            qWarning().noquote()<<"F011 open"<<count<<panel->status();return 1;
        }
        const auto coldMs=coldClock.elapsed();
        const auto openSession=panel->openSessionReceiptForTest();
        const auto initialPid=inspector->inspectionWorkerPidForTest();
        if(!inspector->inspectionSessionReadyForTest() || initialPid<=0 ||
           openSession.value("native_loads").toInt(-1)!=1 ||
           coldMs>(count<=10000?20000:60000)) {
            qWarning().noquote()<<"F013 cold open"<<count<<coldMs<<initialPid
                <<QJsonDocument(openSession).toJson(QJsonDocument::Compact);return 1;
        }
        if(count<=10000) {
            if(count==10000) {
                // Verify the actual cached image, not only the existence of
                // the original vector scene. The synthetic geometry is known.
                if(!panel->artworkHasOverviewForTest() ||
                   !panel->artworkOverviewActiveForTest() ||
                   panel->artworkOverviewPixelForTest(QPointF(0.125,0)).alpha()==0 ||
                   (mixed && (panel->artworkOverviewPixelForTest(QPointF(1,0)).alpha()!=0 ||
                              panel->artworkOverviewPixelForTest(QPointF(1.225,0)).alpha()==0))) {
                    qWarning().noquote()<<"F013 dense overview pixel oracle failed"<<mixed;
                    return 1;
                }
                filter->setCurrentIndex(filter->findText("F.Cu"));
                if(panel->artworkOverviewActiveForTest())return 1;
                filter->setCurrentIndex(0);
                if(!panel->artworkOverviewActiveForTest())return 1;
                // Wheel detail zoom must use the original exact vectors.
                const QPoint local(80,80);
                const QPoint global=view->viewport()->mapToGlobal(local);
                for(int i=0;i<40 && panel->artworkOverviewActiveForTest();++i) {
                    QWheelEvent wheel(QPointF(local),QPointF(global),QPoint(),QPoint(0,120),
                        Qt::NoButton,Qt::NoModifier,Qt::NoScrollPhase,false);
                    QCoreApplication::sendEvent(view->viewport(),&wheel);
                }
                if(panel->artworkOverviewActiveForTest())return 1;
                fit->click();
                if(!panel->artworkOverviewActiveForTest())return 1;
                f013Stress[mixed?"dense_mixed_overview":"dense_trace_overview"]=true;
            }
            if(!inspect(count,mixed))return 1;
        } else if(view->isVisible() || !view->scene()->items().isEmpty() ||
                  !summary->toPlainText().contains("ARTWORK NOT_RENDERED"))return 1;
        qint64 peak=boardSiPeakResidentBytes();
#ifdef Q_OS_LINUX
        peak=f011ResidentSample(QCoreApplication::applicationPid());
#endif
        const QJsonObject measurement{
            {"schema","boardsi-f011-large-artwork-v1"},{"count",count},
            {"rendered",count<=10000},{"mixed",mixed},
            {"open_ms",elapsed},{"max_timer_gap_ms",gap},
            {"worker_and_transfer_ms",panel->workerMsForTest()},
            {"scene_ms",panel->sceneMsForTest()},
            {"open_gui_slices",panel->openSlicesForTest()},
            {"stream_bytes",qint64(panel->streamBytesForTest())},
            {"batch_count",panel->streamBatchesForTest()},
            {"qt_process_peak_rss_bytes",peak},
            {"worker_sampled_peak_rss_bytes",workerRss},
            {"worker_rss_scope","sampled while process alive; -1 means unavailable"},
            {"host_arch",QSysInfo::currentCpuArchitecture()},
            {"source_absent",true},{"physical_si","NOT_RUN"}};
        measurements.append(measurement);
        qInfo().noquote()<<QJsonDocument(measurement).toJson(QJsonDocument::Compact);
        // F013 cold responsiveness applies to every fixture, including the
        // trace-only 129/10001 boundaries outside the warm sample matrix.
        if(gap>f013GuiGapWarningMs)
            qWarning().noquote()<<"F013 cold GUI target exceeded"<<count<<mixed<<gap;
        if(gap>f013GuiGapLimitMs) {
            qWarning().noquote()<<"F013 cold GUI gate failed"<<count<<"mixed"<<mixed<<gap
                <<QJsonDocument(panel->openSlicesForTest()).toJson(QJsonDocument::Compact);
            return 1;
        }
        if(!mixed) {
            // F013 uses a retained read-only Worker. Preserve F012's historical
            // cold-query bounds and check that subsequent queries reuse its PID:
            // <=10k: 20 s; larger structural board: 60 s; event gap <=500 ms,
            // reply <60k bytes, sampled Worker RSS <=1 GiB, Qt peak <=1 GiB.
            // Compare initial / near-tail / repeat query on identical bytes.
            view->scene()->clearSelection();
            toggle->click();
            category->setCurrentIndex(category->findData("traces"));
            QFile snapshot(file);
            if(!snapshot.open(QIODevice::ReadOnly))return 1;
            const auto digest=QCryptographicHash::hash(snapshot.readAll(),QCryptographicHash::Sha256);
            snapshot.close();
            // Native Writer assigns object IDs in structural ObjectId order;
            // source_object is a string, so 127 is not the final lexical ID.
            // Build an independent expected sequence from the fixture names.
            QStringList expectedIds;
            expectedIds.reserve(count);
            for(int i=0;i<count;++i)expectedIds<<QString("f011-synthetic-%1").arg(i);
            std::sort(expectedIds.begin(),expectedIds.end());
            QJsonArray firstPage;
            int sample=0;
            qint64 sessionPid=0;
            for(int start:{0,qMax(0,count-1),0}) {
                offset->setValue(start);
                if(!query->isEnabled())return 1;
                QElapsedTimer clock;clock.start();
                qint64 last=0,inspectionGap=0,sampledRss=-1;
                QEventLoop loop;
                QTimer poll;poll.setInterval(10);
                QObject::connect(&poll,&QTimer::timeout,&loop,[&] {
                    const auto now=clock.elapsed();
                    inspectionGap=qMax(inspectionGap,now-last);last=now;
                    sampledRss=qMax(sampledRss,f011ResidentSample(inspector->inspectionWorkerPidForTest()));
                    if(query->isEnabled() || now>65000)loop.quit();
                });
                query->click();
                if(!query->isEnabled()) {poll.start();loop.exec();poll.stop();}
                const auto page=QJsonDocument::fromJson(raw->toPlainText().toUtf8()).array();
                const auto elapsedMs=clock.elapsed();
                const auto qtRss=f011ResidentSample(QCoreApplication::applicationPid());
                const auto bytes=inspector->inspectionBytesForTest();
                bool exactPage=true;
                for(qsizetype n=0;n<page.size();++n) {
                    const auto row=page.at(n).toObject();
                    const auto identity=row.value("meta").toObject().value("id").toObject()
                        .value("source_object").toString();
                    bool ok=false;
                    const auto index=identity.mid(QString("f011-synthetic-").size()).toInt(&ok);
                    const auto ticks=row.value("start").toObject().value("ticks").toArray();
                    const auto end=row.value("end").toObject().value("ticks").toArray();
                    if(start+n>=expectedIds.size() || identity!=expectedIds.at(start+n) || !ok ||
                       ticks.size()!=2 || end.size()!=2 ||
                       ticks.at(0).toString()!=QString::number(qint64(index%100)*1000000) ||
                       ticks.at(1).toString()!=QString::number(qint64(index/100)*1000000) ||
                       end.at(0).toString()!=QString::number(qint64(index%100)*1000000+250000) ||
                       end.at(1)!=ticks.at(1))exactPage=false;
                }
                if(sample==0) {
                    firstPage=page;sessionPid=inspector->inspectionWorkerPidForTest();
                }
                if(sessionPid<=0 || inspector->inspectionWorkerPidForTest()!=sessionPid)return 1;
                if(sample==2 && page!=firstPage)exactPage=false;
                ++sample;
                if(!query->isEnabled() || !status->text().startsWith("Native snapshot /") ||
                   page.isEmpty() || page.size()>128 || (start==count-1 && page.size()!=1) ||
                   !exactPage ||
                   bytes<=0 || bytes>=60000 || elapsedMs>(count<=10000?20000:60000) ||
                   inspectionGap>500 || sampledRss>1073741824 || qtRss<=0 || qtRss>1073741824 ||
                   (count>=10000 && sampledRss<=0)) {
                    qWarning().noquote()<<"F012 bounded query failure"<<count<<start<<status->text()
                       <<elapsedMs<<inspectionGap<<bytes<<sampledRss<<qtRss
                       <<"exactPage"<<exactPage<<"rows"<<page.size();return 1;
                }
                const QJsonObject record{{"count",count},{"offset",start},
                    {"page_ms",elapsedMs},{"max_timer_gap_ms",inspectionGap},
                    {"response_bytes",qint64(bytes)},{"rows",page.size()},
                    {"worker_sampled_peak_rss_bytes",sampledRss},{"qt_peak_or_sampled_rss_bytes",qtRss},
                    {"mode","persistent-read-only-worker"},{"session_pid",sessionPid},{"physical_si","NOT_RUN"}};
                inspectionMeasurements.append(record);
                qInfo().noquote()<<QJsonDocument(record).toJson(QJsonDocument::Compact);
                // Controlled same-run A/B on the original F012 query set.
                // Fresh is worker-only; warm includes Qt publication.
                if(count==1000 || count==10000 || count==100000) {
                    QProcess fresh;
                    auto environment=QProcessEnvironment::systemEnvironment();
                    environment.remove("BOARDSI_ARTWORK_REQUEST");
                    fresh.setProcessEnvironment(environment);
                    QElapsedTimer freshClock;freshClock.start();
                    fresh.start(nativeBinary,{"inspect",file,QString::fromLatin1(digest.toHex()),
                        "0123456789abcdef0123456789abcdef","traces",QString::number(start),"128"});
                    if(!fresh.waitForStarted(15000) || !fresh.waitForFinished(60000) ||
                       fresh.exitStatus()!=QProcess::NormalExit || fresh.exitCode()!=0)return 1;
                    const auto freshMs=freshClock.elapsed();
                    const auto oldPage=QJsonDocument::fromJson(fresh.readAllStandardOutput()).object()
                        .value("rows").toArray();
                    if(oldPage!=page)return 1;
                    f013AB.append(QJsonObject{{"count",count},{"offset",start},
                        {"fresh_worker_cli_ms",freshMs},{"persistent_qt_page_ms",elapsedMs},
                        {"exact_rows_equal",true}});
                }
            }
            if(sessionPid!=initialPid)return 1;
            if(count==128 || count==1000 || count==10000 || count==100000) {
                const int repeats=count==128?1000:100;
                QVector<qint64> times;
                QJsonArray observations;
                qint64 maxGap=0,maxWorker=0,maxQt=0,maxBytes=0;
                for(int i=0;i<repeats;++i) {
                    const bool detail=i%4==3;
                    const int object=(i%4==0)?0:(i%4==1)?count/2:(i%4==2)?count-1:(i*7919)%count;
                    category->setCurrentIndex(category->findData(detail?"trace-points:":"traces"));
                    parentIndex->setValue(detail?object:0);
                    offset->setValue(detail?1:object);
                    if(!query->isEnabled())return 1;
                    QElapsedTimer timer;timer.start();
                    QEventLoop loop;QTimer poll;
                    poll.setTimerType(Qt::PreciseTimer);poll.setInterval(5);
                    qint64 previous=0,queryGap=0;
                    QObject::connect(&poll,&QTimer::timeout,&loop,[&]{
                        const auto now=timer.elapsed();
                        queryGap=qMax(queryGap,now-previous);previous=now;
                        if(query->isEnabled() || now>60000)loop.quit();
                    });
                    poll.start();query->click();
                    if(!query->isEnabled())loop.exec();
                    poll.stop();
                    const auto ms=timer.elapsed();
                    const auto page=QJsonDocument::fromJson(raw->toPlainText().toUtf8()).array();
                    if(!query->isEnabled() || !status->text().startsWith("Native snapshot /") ||
                       page.isEmpty() || inspector->inspectionWorkerPidForTest()!=initialPid)return 1;
                    if(detail) {
                        bool ok=false;
                        const auto expected=expectedIds.at(object).mid(QString("f011-synthetic-").size()).toInt(&ok);
                        const auto ticks=page.at(0).toObject().value("ticks").toArray();
                        if(!ok || page.size()!=1 || ticks.size()!=2 ||
                           ticks.at(0).toString()!=QString::number(qint64(expected%100)*1000000+250000) ||
                           ticks.at(1).toString()!=QString::number(qint64(expected/100)*1000000))return 1;
                    } else {
                        const auto id=page.at(0).toObject().value("meta").toObject()
                            .value("id").toObject().value("source_object").toString();
                        if(id!=expectedIds.at(object))return 1;
                    }
                    const auto bytes=inspector->inspectionBytesForTest();
                    const auto workerSample=f011ResidentSample(initialPid);
                    const auto qtSample=f011ResidentSample(QCoreApplication::applicationPid());
                    if(bytes<=0 || bytes>=60000 || workerSample<=0 || qtSample<=0)return 1;
                    if(queryGap>f013GuiGapWarningMs)
                        qWarning().noquote()<<"F013 warm GUI gap"<<count<<i<<object<<queryGap<<ms
                            <<QJsonDocument(inspector->publicationTimingForTest()).toJson(QJsonDocument::Compact);
                    maxGap=qMax(maxGap,queryGap);
                    maxBytes=qMax(maxBytes,qint64(bytes));
                    maxWorker=qMax(maxWorker,workerSample);maxQt=qMax(maxQt,qtSample);
                    times.append(ms);observations.append(ms);
                }
                std::sort(times.begin(),times.end());
                const auto p95=times.at((95*repeats+99)/100-1);
                const auto maximum=times.last();
                const qint64 limit=count<=1000?100:count<=10000?250:500;
                QJsonObject perf{{"count",count},{"samples",repeats},
                    {"warm_ms",observations},{"median_ms",times.at(repeats/2)},
                    {"p95_ms",p95},{"maximum_ms",maximum},{"max_timer_gap_ms",maxGap},
                    {"cold_open_ms",coldMs},{"cold_open_timer_gap_ms",gap},
                    {"worker_sampled_rss_bytes",maxWorker},{"qt_peak_or_sampled_rss_bytes",maxQt},
                    {"max_response_bytes",maxBytes},{"session_pid",initialPid},
                    {"native_loads",openSession.value("native_loads")},
                    {"load_ms",openSession.value("load_ms")},{"index_ms",openSession.value("index_ms")},
                    {"integrity_ms",openSession.value("integrity_ms")},{"artwork_ms",openSession.value("artwork_ms")},
                    {"physical_si","NOT_RUN"}};
                qInfo().noquote()<<QJsonDocument(perf).toJson(QJsonDocument::Compact);
                if(p95>limit || (count==100000 && maximum>1000) || maxGap>f013GuiGapLimitMs ||
                   gap>f013GuiGapLimitMs || maxWorker>1073741824 || maxQt>1073741824)return 1;
                f013Performance.append(perf);
                category->setCurrentIndex(category->findData("traces"));offset->setValue(0);
            }
            if(!snapshot.open(QIODevice::ReadOnly) ||
               QCryptographicHash::hash(snapshot.readAll(),QCryptographicHash::Sha256)!=digest)return 1;
            snapshot.close();
            if(count==128) {
                auto *cancel=panel->findChild<QPushButton *>("f012InspectionCancel");
                auto *fields=panel->findChild<QTreeWidget *>("f012InspectionFields");
                if(!cancel || !fields)return 1;
                const auto baseline=summary->toPlainText();
                auto *scene=view->scene();
                const auto until=[&](const std::function<bool()> &condition,int limit=12000) {
                    if(condition())return true;
                    QEventLoop loop;QTimer poll;QElapsedTimer elapsed;elapsed.start();
                    poll.setInterval(10);
                    QObject::connect(&poll,&QTimer::timeout,&loop,[&]{
                        if(condition() || elapsed.elapsed()>=limit)loop.quit();
                    });
                    poll.start();loop.exec();return condition();
                };
                const auto clearFault=[]{
                    qunsetenv("BOARDSI_F012_QUAL_MODE");qunsetenv("BOARDSI_F012_QUAL_MARKER");
                };
                const auto sameDocument=[&]{
                    return panel->loadedPath()==file && summary->toPlainText()==baseline &&
                        view->scene()==scene && scene->items().size()==128;
                };
                const auto emptyDetails=[&]{return raw->toPlainText().isEmpty() &&
                    fields->topLevelItemCount()==0;};
                const auto retry=[&] {
                    if(!query->isEnabled())return false;
                    query->click();
                    return until([&]{return query->isEnabled();}) &&
                        status->text().startsWith("Native snapshot /") && !emptyDetails() &&
                        sameDocument();
                };
                const auto pause=[&](const QString &tag) {
                    const auto marker=dir.filePath("f012-"+tag+".signal");
                    QFile::remove(marker);
                    qputenv("BOARDSI_F012_QUAL_MODE","pause-before-inspect");
                    qputenv("BOARDSI_F012_QUAL_MARKER",QFile::encodeName(marker));
                    query->click();
                    const bool ok=until([&]{return QFileInfo::exists(marker);},5000) &&
                        inspector->inspectionWorkerPidForTest()>0 && cancel->isEnabled() &&
                        emptyDetails();
                    clearFault();
                    return ok;
                };
                // Exercise cancellation AFTER an actual validated reply and
                // during a partially built page, with no additional worker load.
                const auto publicationPid=inspector->inspectionWorkerPidForTest();
                inspector->holdPublicationForTest(true);
                query->click();
                if(!until([&]{return inspector->publishingForTest() &&
                        inspector->publicationTimingForTest().value("slices").toInt()>0;}) ||
                   query->isEnabled() || !cancel->isEnabled() ||
                   raw->updatesEnabled() || fields->updatesEnabled())return 1;
                inspector->cancelSelection();
                inspector->holdPublicationForTest(false);
                if(!query->isEnabled() || !emptyDetails() || !raw->updatesEnabled() ||
                   !fields->updatesEnabled() || !retry() ||
                   inspector->inspectionWorkerPidForTest()!=publicationPid)return 1;
                f013Stress["partial_publication_cancel"]=true;
                if(!pause("cancel"))return 1;
                cancel->click();
                if(!until([&]{return query->isEnabled();}) ||
                   !status->text().startsWith("CANCELLED") || !emptyDetails() ||
                   !sameDocument() || !retry())return 1;
                inspectionLifecycle["cancel"]=true;
                inspector->setInspectionTimeoutForTest(2500);
                if(!pause("timeout") || !until([&]{return query->isEnabled();},6000) ||
                   !status->text().contains("inspection timeout") || !emptyDetails() ||
                   !sameDocument())return 1;
                inspector->setInspectionTimeoutForTest(60000);
                if(!retry())return 1;
                inspectionLifecycle["timeout"]=true;
                if(!pause("crash"))return 1;
                inspector->killInspectionWorkerForTest();
                if(!until([&]{return query->isEnabled();}) ||
                   !status->text().startsWith("FAILED") || !emptyDetails() ||
                   !sameDocument() || !retry())return 1;
                inspectionLifecycle["crash"]=true;
                if(!pause("close"))return 1;
                panel->forget();
                if(!until([&]{return inspector->inspectionIdleForTest();}) ||
                   panel->hasLoaded() || query->isEnabled() || !emptyDetails() ||
                   !view->scene()->items().isEmpty())return 1;
                if(!window.openNativeCandidate(file) || !finish(elapsed,gap) ||
                   panel->loadedPath()!=file)return 1;
                if(!toggle->isChecked())toggle->click();
                view->scene()->clearSelection();
                if(!until([&]{return query->isEnabled();}))return 1;
                category->setCurrentIndex(category->findData("traces"));
                query->click();
                if(!until([&]{return query->isEnabled();}) ||
                   !status->text().startsWith("Native snapshot /") || emptyDetails())return 1;
                inspectionLifecycle["close_reopen"]=true;
                if(!snapshot.open(QIODevice::ReadOnly) ||
                   QCryptographicHash::hash(snapshot.readAll(),QCryptographicHash::Sha256)!=digest)return 1;
                snapshot.close();
                inspectionLifecycle["unchanged_sha"]=true;
                qInfo().noquote()<<QJsonDocument(inspectionLifecycle).toJson(QJsonDocument::Compact);

                // Burst real Artwork selection transitions, then validate the
                // final full identity and ensure the worker is still the same.
                const auto burstPid=inspector->inspectionWorkerPidForTest();
                QJsonObject lastRef;
                int stalePublications=0,publications=0;
                bool burstFinished=false;
                const auto observed=QObject::connect(raw,&QPlainTextEdit::textChanged,raw,[&]{
                    const auto rows=QJsonDocument::fromJson(raw->toPlainText().toUtf8()).array();
                    if(rows.isEmpty())return;
                    ++publications;
                    if(!burstFinished || rows.size()!=1 ||
                       rows.at(0).toObject().value("meta").toObject().value("id")!=lastRef.value("id"))
                        ++stalePublications;
                });
                const auto items=view->scene()->items();
                for(int i=0;i<100;++i) {
                    view->scene()->clearSelection();
                    auto *item=items.at(i%items.size());
                    item->setSelected(true);
                    lastRef=item->data(2).value<QJsonObject>();
                }
                burstFinished=true;
                const bool burstReady=until([&]{return query->isEnabled();});
                QObject::disconnect(observed);
                if(lastRef.isEmpty() || !burstReady || publications!=1 || stalePublications!=0 ||
                   inspector->inspectionWorkerPidForTest()!=burstPid)return 1;
                const auto finalPage=QJsonDocument::fromJson(raw->toPlainText().toUtf8()).array();
                if(finalPage.size()!=1 ||
                   finalPage.at(0).toObject().value("meta").toObject().value("id")!=lastRef.value("id"))
                    return 1;
                f013Stress["rapid_selections"]=100;
                f013Stress["burst_publications"]=publications;
                f013Stress["stale_publications"]=stalePublications;
                view->scene()->clearSelection();
                for(int i=0;i<20;++i) {
                    panel->forget();
                    if(!until([&]{return inspector->inspectionIdleForTest();}) ||
                       panel->hasLoaded() || !view->scene()->items().isEmpty())return 1;
                    elapsed=0;gap=0;
                    if(!window.openNativeCandidate(file) || !finish(elapsed,gap) ||
                       !inspector->inspectionSessionReadyForTest() || !panel->hasLoaded())return 1;
                }
                f013Stress["close_reopen"]=20;
                f013Stress["closed_worker_count"]=0;
            }
            if(toggle->isChecked())toggle->click();
        }
        if(mixed) {
            // The mixed fixture has independent even trace / odd via IDs and
            // one drill per via. Query every category using the actual main Qt
            // Inspector, including the large board's NOT_RENDERED path.
            // The rendering oracle above selects a trace. Clear it before
            // enabling the Inspector so syncInspectorPicking cannot start
            // an asynchronous selection request ahead of the first page.
            view->scene()->clearSelection();
            if(!toggle->isChecked())toggle->click();
            if(!query->isEnabled() || !inspector->inspectionSessionReadyForTest()) {
                qWarning().noquote()<<"F013 mixed initial query unavailable"<<count<<status->text();
                return 1;
            }
            QStringList traceIds,viaIds,drillIds;
            for(int i=0;i<count;++i) {
                const auto id=QString("f011-synthetic-%1").arg(i);
                if(i%2) {
                    viaIds<<id;
                    drillIds<<QString("f011-synthetic-drill-%1").arg(i);
                } else traceIds<<id;
            }
            std::sort(traceIds.begin(),traceIds.end());
            std::sort(viaIds.begin(),viaIds.end());
            std::sort(drillIds.begin(),drillIds.end());
            // F031: retain every original mixed-10K ask() timer sample's per-request maximum.
            // This observes the existing gate, not the unmeasured time between asks.
            const bool f031=count==10000;
            bool f031Warm=false;
            QJsonArray f031PreRequests,f031WarmRequests;
            const auto f031Digest=[&] {
                QFile f(file);QCryptographicHash hash(QCryptographicHash::Sha256);
                if(!f.open(QIODevice::ReadOnly) || !hash.addData(&f))return QByteArray();
                return hash.result().toHex();
            };
            const auto f031Before=f031?f031Digest():QByteArray();
            if(f031 && f031Before.size()!=64)return 1;
            const auto ask=[&](const QString &kind,int parent,int first,QJsonArray &page,
                               qint64 &ms,qint64 &queryGap)->bool {
                const int index=category->findData(kind);
                if(index<0)return false;
                category->setCurrentIndex(index);
                parentIndex->setValue(parent);offset->setValue(first);
                if(!query->isEnabled())return false;
                const int actualParent=parentIndex->value(),actualOffset=offset->value();
                if(f031 && f031PreRequests.size()+f031WarmRequests.size()>=256)return false;
                QElapsedTimer timer;timer.start();
                QEventLoop loop;QTimer poll;poll.setTimerType(Qt::PreciseTimer);poll.setInterval(5);
                qint64 previous=0,requestGap=0;
                const bool f032=f031 && !f031Warm && f031PreRequests.size()==2;
                QJsonArray f032Callbacks;
                bool f032CallbackOverflow=false;
                if(f032)inspector->beginF032ForTest(timer);
                QObject::connect(&poll,&QTimer::timeout,&loop,[&] {
                    const auto now=timer.elapsed();
                    requestGap=qMax(requestGap,now-previous);previous=now;
                    if(f032) {
                        if(f032Callbacks.size()<4096)f032Callbacks.append(now);
                        else f032CallbackOverflow=true;
                    }
                    if(query->isEnabled() || now>60000)loop.quit();
                });
                poll.start();query->click();
                if(!query->isEnabled())loop.exec();
                poll.stop();ms=timer.elapsed();
                if(f032) {
                    f032Evidence=inspector->endF032ForTest();
                    f032Evidence["callbacks_ms"]=f032Callbacks;
                    f032Evidence["callback_overflow"]=f032CallbackOverflow;
                    f032Evidence["elapsed_ms"]=ms;
                    f032Evidence["max_gap_ms"]=requestGap;
                    f032Evidence["sequence"]=3;
                    f032Evidence["parent_index"]=actualParent;
                    f032Evidence["offset"]=actualOffset;
                    f032Evidence["category"]=kind;
                    f032Evidence["source_sha"]=qEnvironmentVariable("BOARDSI_SOURCE_HEAD_SHA");
                    f032Evidence["worker_pid"]=QString::number(inspector->inspectionWorkerPidForTest());
                    f032Evidence["sha_before"]=QString::fromLatin1(f031Before);
                }
                // Preserve the original cumulative maximum exactly, including pre-warm asks.
                queryGap=qMax(queryGap,requestGap);
                if(f031) {
                    auto &requests=f031Warm?f031WarmRequests:f031PreRequests;
                    requests.append(QJsonObject{
                        {"phase",f031Warm?"warm":"pre_warm"},
                        {"sequence",f031PreRequests.size()+f031WarmRequests.size()+1},
                        {"category",kind},{"parent_index",actualParent},{"offset",actualOffset},
                        {"max_gap_ms",requestGap},{"elapsed_ms",ms},
                        {"worker_pid",QString::number(inspector->inspectionWorkerPidForTest())}});
                }
                page=QJsonDocument::fromJson(raw->toPlainText().toUtf8()).array();
                const bool valid=query->isEnabled() && status->text().startsWith("Native snapshot /") &&
                    !page.isEmpty() && inspector->inspectionWorkerPidForTest()==initialPid;
                if(!valid)qWarning().noquote()<<"F013 mixed page failure"<<count<<kind<<parent<<first
                    <<status->text()<<ms<<page.size();
                return valid;
            };
            QJsonArray page;
            qint64 ms=0,queryGap=0;
            if(!ask("nets",0,0,page,ms,queryGap))return 1;
            int net=-1;
            for(int i=0;i<page.size();++i)
                if(page.at(i).toObject().value("name").toString()=="CLK")net=i;
            if(net<0)return 1;
            if(count==128 || count==1000 || count==10000 || count==100000) {
                auto *searchText=panel->findChild<QLineEdit *>("f014NetSearchText");
                auto *searchMode=panel->findChild<QComboBox *>("f014NetSearchMode");
                auto *search=panel->findChild<QPushButton *>("f014NetSearch");
                auto *fields=panel->findChild<QTreeWidget *>("f012InspectionFields");
                auto *highlight=panel->findChild<QPushButton *>("f015HighlightNet");
                auto *fitNet=panel->findChild<QPushButton *>("f015FitNet");
                auto *clearHighlight=panel->findChild<QPushButton *>("f015ClearHighlight");
                auto *highlightStatus=panel->findChild<QLabel *>("f015HighlightStatus");
                auto *layerSummary=panel->findChild<QTreeWidget *>("f017NetArtworkLayerSummary");
                auto *showLayer=panel->findChild<QPushButton *>("f018ShowSelectedLayer");
                auto *showAll=panel->findChild<QPushButton *>("f018ShowAllLayers");
                if(!showLayer || !showAll)return 1;
                const auto chooseLayer=[&](const QString &name) {
                    for(int i=0;i<layerSummary->topLevelItemCount();++i)
                        if(layerSummary->topLevelItem(i)->text(0)==name) {
                            layerSummary->setCurrentItem(layerSummary->topLevelItem(i));return true;
                        }
                    return false;
                };
                const auto rowMatches=[&](const QString &name,int matched,int visible) {
                    if(!layerSummary)return false;
                    int matches=0;
                    for(int row=0;row<layerSummary->topLevelItemCount();++row) {
                        const auto *entry=layerSummary->topLevelItem(row);
                        if(entry->text(0)!=name)continue;
                        if(entry->text(1)!=QString::number(matched) ||
                           entry->text(2)!=QString::number(visible) ||
                           entry->text(3)!=QString::number(matched-visible))return false;
                        ++matches;
                    }
                    return matches==1;
                };
                auto *nativeView=static_cast<F011NativeArtworkView *>(view);
                if(!layerSummary || !searchText || !searchMode || !search || !fields || !highlight ||
                   !fitNet || !clearHighlight || !highlightStatus)return 1;
                // Diagnostic only: keep the existing end-to-end timing gate and
                // retain bounded phase evidence if a macOS timer outlier recurs.
                QJsonArray highlightTimingDiagnostics;
                auto wait=[&](const std::function<bool()> &done,qint64 &maxGap,qint64 &maxBytes,
                              qint64 &rss,qint64 &qtRss,QElapsedTimer &clock,const QString &phase) {
                    QEventLoop loop;QTimer poll;poll.setTimerType(Qt::PreciseTimer);poll.setInterval(5);
                    const auto synchronousEntryMs=clock.elapsed();
                    qint64 previous=0,phaseMaxGap=0,maxPollWorkMs=0;
                    QObject::connect(&poll,&QTimer::timeout,&loop,[&]{
                        const auto now=clock.elapsed();phaseMaxGap=qMax(phaseMaxGap,now-previous);
                        maxGap=qMax(maxGap,now-previous);previous=now;
                        maxBytes=qMax(maxBytes,qint64(inspector->inspectionBytesForTest()));
                        rss=qMax(rss,f011ResidentSample(initialPid));
                        qtRss=qMax(qtRss,f011ResidentSample(QCoreApplication::applicationPid()));
                        if(done() || now>60000)loop.quit();
                        maxPollWorkMs=qMax(maxPollWorkMs,clock.elapsed()-now);
                    });
                    if(!done()) {poll.start();loop.exec();poll.stop();}
                    const auto elapsed=clock.elapsed();
                    phaseMaxGap=qMax(phaseMaxGap,elapsed-previous);
                    maxGap=qMax(maxGap,elapsed-previous);
                    highlightTimingDiagnostics.append(QJsonObject{
                        {"phase",phase},{"elapsed_ms",elapsed},{"entry_ms",synchronousEntryMs},
                        {"max_timer_gap_ms",phaseMaxGap},{"max_poll_work_ms",maxPollWorkMs},
                        {"max_paint_ms",nativeView->maxPaintMs()},{"paint_count",nativeView->paintCount()}});
                    return done();
                };
                qint64 maxGap=0,maxBytes=0,rss=0,qtRss=0;
                QElapsedTimer clock;clock.start();
                searchText->setText("CLK");searchMode->setCurrentIndex(searchMode->findData("exact"));search->click();
                if(!wait([&]{return query->isEnabled();},maxGap,maxBytes,rss,qtRss,clock,"initial-search") ||
                   fields->topLevelItemCount()!=1) {
                    qWarning().noquote()<<"F015 initial search"<<count<<status->text();return 1;
                }
                fields->setCurrentItem(fields->topLevelItem(0));
                if(!highlight->isEnabled()) {
                    qWarning().noquote()<<"F015 initial button"<<count<<status->text();return 1;
                }
                if(count==100000) {
                    highlight->click();
                    if(!highlightStatus->text().startsWith("NOT_RENDERED") ||
                       fitNet->isEnabled() || !nativeView->netHighlightForTest().isEmpty() ||
                       layerSummary->topLevelItemCount()!=1 ||
                       layerSummary->topLevelItem(0)->text(0)!="NOT_RENDERED")return 1;
                    if(showLayer->isEnabled() || showAll->isEnabled())return 1;
                    f018LayerNavigation["not_rendered"]=true;
                    f017LayerSummary["not_rendered"]=true;
                } else {
                    QFile beforeFile(file);
                    if(!beforeFile.open(QIODevice::ReadOnly))return 1;
                    QCryptographicHash beforeHash(QCryptographicHash::Sha256);
                    if(!beforeHash.addData(&beforeFile))return 1;
                    const auto digest=beforeHash.result();beforeFile.close();
                    QSet<QString> expected;
                    for(const auto &id:traceIds)expected.insert("Trace/"+id);
                    for(const auto &id:viaIds)expected.insert("Via/"+id);
                    QVector<qint64> times;QJsonArray samples;
                    maxGap=0;maxBytes=0;rss=0;qtRss=0;
                    highlightTimingDiagnostics=QJsonArray();
                    for(int n=0;n<30;++n) {
                        if(!highlight->isEnabled()) {
                            qWarning().noquote()<<"F015 repeat button"<<count<<n<<highlightStatus->text();return 1;
                        }
                        nativeView->resetPaintTiming();
                        clock.restart();highlight->click();
                        if(!wait([&]{return fitNet->isEnabled() && nativeView->netHighlightPaintedForTest();},
                                 maxGap,maxBytes,rss,qtRss,clock,QString("highlight-%1").arg(n))) {
                            qWarning().noquote()<<"F015 highlight did not complete"<<count<<highlightStatus->text();return 1;
                        }
                        const auto highlightElapsed=clock.elapsed();
                        times.append(highlightElapsed);samples.append(highlightElapsed);
                        maxBytes=qMax(maxBytes,qint64(inspector->highlightMaxBytesForTest()));
                        if(inspector->inspectionWorkerPidForTest()!=initialPid)return 1;
                        QSet<QString> observed;
                        for(auto *item:nativeView->netHighlightForTest()) {
                            const auto id=item->data(2).value<QJsonObject>().value("id").toObject();
                            observed.insert(id.value("kind").toString()+"/"+id.value("source_object").toString());
                        }
                        if(observed!=expected || nativeView->netHighlightForTest().size()!=count ||
                           !highlightStatus->text().contains(QString("Stored members %1").arg(count))) {
                            qWarning().noquote()<<"F015 exact oracle"<<count<<n<<observed.size()<<highlightStatus->text();return 1;
                        }
                        clearHighlight->click();
                        if(!nativeView->netHighlightForTest().isEmpty() || fitNet->isEnabled())return 1;
                    }
                    nativeView->resetPaintTiming();
                    clock.restart();highlight->click();
                    if(!wait([&]{return fitNet->isEnabled() && nativeView->netHighlightPaintedForTest();},
                             maxGap,maxBytes,rss,qtRss,clock,"pre-fit")) {
                        qWarning().noquote()<<"F015 pre-fit wait"<<count<<highlightStatus->text();return 1;
                    }
                    fitNet->click();
                    const auto fitted=view->mapToScene(view->viewport()->rect()).boundingRect();
                    for(auto *item:nativeView->netHighlightForTest()) {
                        if(item->isVisible() && !fitted.contains(item->sceneBoundingRect())) {
                            qWarning().noquote()<<"F015 fit containment"<<count<<fitted<<item->sceneBoundingRect()
                                <<view->viewport()->size()<<highlightStatus->text();return 1;
                        }
                    }
                    if(layerSummary->topLevelItemCount()!=4 ||
                       !rowMatches("Layer: F.Cu",int(traceIds.size()),int(traceIds.size())) ||
                       !rowMatches("Layer: B.Cu",0,0) ||
                       !rowMatches("Shared / multi-layer (*)",int(viaIds.size()),int(viaIds.size())) ||
                       !rowMatches("Total",count,count))return 1;
                    // Hide front traces while vias remain visible on both layers.
                    const int back=filter->findText("B.Cu");
                    if(back<0)return 1;
                    filter->setCurrentIndex(back);
                    if(!highlightStatus->text().contains(QString("highlighted primitives %1").arg(viaIds.size()))) {
                        qWarning().noquote()<<"F015 hidden layer count"<<count<<highlightStatus->text();return 1;
                    }
                    if(!rowMatches("Layer: F.Cu",int(traceIds.size()),0) ||
                       !rowMatches("Layer: B.Cu",0,0) ||
                       !rowMatches("Shared / multi-layer (*)",int(viaIds.size()),int(viaIds.size())) ||
                       !rowMatches("Total",count,int(viaIds.size())))return 1;
                    filter->setCurrentIndex(0);
                    if(!rowMatches("Total",count,count))return 1;
                    f017LayerSummary["layer_and_shared_filter_oracle"]=true;
                    QJsonArray navigationMs;
                    const auto navTransform=view->transform();
                    const auto navCenter=view->mapToScene(view->viewport()->rect().center());
                    const auto navPid=inspector->inspectionWorkerPidForTest();
                    for(int repeat=0;repeat<5;++repeat) {
                        if(!chooseLayer("Layer: B.Cu") || !showLayer->isEnabled())return 1;
                        QElapsedTimer navigationClock;navigationClock.start();
                        showLayer->click();
                        navigationMs.append(double(navigationClock.elapsed()));
                        if(filter->currentIndex()!=back ||
                           !rowMatches("Layer: F.Cu",int(traceIds.size()),0) ||
                           !rowMatches("Shared / multi-layer (*)",int(viaIds.size()),int(viaIds.size())) ||
                           !rowMatches("Total",count,int(viaIds.size())) ||
                           !layerSummary->currentItem() ||
                           layerSummary->currentItem()->text(0)!="Layer: B.Cu" ||
                           !showAll->isEnabled())return 1;
                        navigationClock.restart();showAll->click();
                        navigationMs.append(double(navigationClock.elapsed()));
                        if(filter->currentIndex()!=0 || !rowMatches("Total",count,count) ||
                           view->transform()!=navTransform ||
                           view->mapToScene(view->viewport()->rect().center())!=navCenter ||
                           inspector->inspectionWorkerPidForTest()!=navPid)return 1;
                    }
                    for(const auto &name:QStringList{"Shared / multi-layer (*)","Total"}) {
                        if(!chooseLayer(name) || showLayer->isEnabled())return 1;
                        showLayer->click();
                        if(filter->currentIndex()!=0)return 1;
                    }
                    f018Timings.append(QJsonObject{{"count",count},{"action_ms",navigationMs}});
                    f018LayerNavigation["filter_and_shared_oracle"]=true;
                    f018LayerNavigation["invalid_rows"]=true;
                    clearHighlight->click();
                    if(layerSummary->topLevelItemCount()!=1 ||
                       layerSummary->topLevelItem(0)->text(0)!="No Highlight")return 1;
                    if(showLayer->isEnabled() || showAll->isEnabled())return 1;
                    f018LayerNavigation["clear"]=true;
                    // A clear immediately after request must suppress the late receipt.
                    nativeView->resetPaintTiming();
                    clock.restart();highlight->click();clearHighlight->click();
                    if(!wait([&]{return query->isEnabled();},maxGap,maxBytes,rss,qtRss,clock,"in-flight-clear") ||
                       !nativeView->netHighlightForTest().isEmpty() || fitNet->isEnabled()) {
                        qWarning().noquote()<<"F015 in-flight clear"<<count<<highlightStatus->text();return 1;
                    }
                    QFile afterFile(file);
                    if(!afterFile.open(QIODevice::ReadOnly))return 1;
                    QCryptographicHash afterHash(QCryptographicHash::Sha256);
                    if(!afterHash.addData(&afterFile) || afterHash.result()!=digest)return 1;
                    std::sort(times.begin(),times.end());
                    const auto p95=times.at(28),maximum=times.last();
                    const QJsonObject record{{"count",count},{"samples",30},{"warm_ms",samples},
                        {"p95_ms",p95},{"maximum_ms",maximum},{"max_timer_gap_ms",maxGap},
                        {"max_response_bytes",maxBytes},{"worker_sampled_rss_bytes",rss},
                        {"qt_peak_or_sampled_rss_bytes",qtRss},{"same_worker",true},
                        {"exact_oracle",true},{"unchanged_sha",true}};
                    qInfo().noquote()<<"F015 actual Qt highlight"<<QJsonDocument(record).toJson(QJsonDocument::Compact);
                    if(p95>500 || maximum>1000 || maxGap>100 || maxBytes<=0 || maxBytes>=60000 ||
                       rss<=0 || rss>1073741824 || qtRss<=0 || qtRss>1073741824) {
                        qWarning().noquote()<<"F015 highlight phase timing diagnostics"
                            <<QJsonDocument(highlightTimingDiagnostics).toJson(QJsonDocument::Compact);
                        return 1;
                    }
                    f015Highlight.append(record);
                    // F027 runs outside the existing F015 performance sample.
                    if(count==10000) {
                        if(!fields->currentItem())return 1;
                        const auto pageBefore=raw->toPlainText();
                        const auto refBefore=fields->currentItem()->data(0,Qt::UserRole).value<QJsonObject>();
                        qsizetype stagedBefore=0;
                        bool hookRan=false,hookValid=false;
                        inspector->afterHighlightBatchForTest([&]{
                            hookRan=true;stagedBefore=panel->highlightStagedCountForTest();
                            hookValid=stagedBefore>0 && stagedBefore<count &&
                                inspector->highlightInFlightForTest() &&
                                panel->highlightAcceptedCountForTest()==0 &&
                                nativeView->netHighlightForTest().isEmpty();
                            searchText->setText("absent-F027");searchText->setText("CLK");
                        });
                        QElapsedTimer f027Clock;f027Clock.start();highlight->click();
                        QEventLoop f027Loop;QTimer f027Poll;f027Poll.setInterval(5);
                        QObject::connect(&f027Poll,&QTimer::timeout,&f027Loop,[&]{
                            if(query->isEnabled() || f027Clock.elapsed()>=60000)f027Loop.quit();
                        });
                        if(!query->isEnabled()){f027Poll.start();f027Loop.exec();f027Poll.stop();}
                        inspector->afterHighlightBatchForTest({});
                        if(!hookRan || !hookValid || !query->isEnabled() ||
                           inspector->highlightInFlightForTest() || inspector->highlightPendingForTest() ||
                           panel->highlightStagedCountForTest()!=0 || panel->highlightAcceptedCountForTest()!=0 ||
                           panel->highlightMatchedCountForTest()!=0 || !nativeView->netHighlightForTest().isEmpty() ||
                           fitNet->isEnabled() || raw->toPlainText()!=pageBefore || !fields->currentItem() ||
                           fields->currentItem()->data(0,Qt::UserRole).value<QJsonObject>()!=refBefore ||
                           inspector->inspectionWorkerPidForTest()!=initialPid) {
                            qWarning()<<"F027 multibatch abort";return 1;
                        }
                        QFile finalFile(file);QCryptographicHash finalHash(QCryptographicHash::Sha256);
                        if(!finalFile.open(QIODevice::ReadOnly) || !finalHash.addData(&finalFile) ||
                           finalHash.result()!=digest)return 1;
                        f027Evidence["multibatch"]=QJsonObject{{"fixture_count",count},
                            {"staged_before",double(stagedBefore)},{"staged_after",double(panel->highlightStagedCountForTest())},
                            {"committed_after",double(panel->highlightAcceptedCountForTest())},
                            {"matched_after",double(panel->highlightMatchedCountForTest())},
                            {"same_worker",true},{"unchanged_sha",true}};
                        f027State["multibatch_staging_abort"]=true;
                    }
                }
            }
            if(count==128 || count==100000) {
                auto *searchText=panel->findChild<QLineEdit *>("f014NetSearchText");
                auto *searchMode=panel->findChild<QComboBox *>("f014NetSearchMode");
                auto *search=panel->findChild<QPushButton *>("f014NetSearch");
                auto *clear=panel->findChild<QPushButton *>("f014NetClear");
                auto *fields=panel->findChild<QTreeWidget *>("f012InspectionFields");
                auto *navigation=panel->findChild<QLabel *>("f014NavigationStatus");
                if(!searchText || !searchMode || !search || !clear || !fields || !navigation)return 1;
                const auto waitSearch=[&]() {
                    QElapsedTimer timer;timer.start();
                    QEventLoop loop;QTimer poll;poll.setInterval(5);
                    QObject::connect(&poll,&QTimer::timeout,&loop,[&]{
                        if(query->isEnabled() || timer.elapsed()>60000)loop.quit();
                    });
                    if(!query->isEnabled()) {poll.start();loop.exec();poll.stop();}
                    return query->isEnabled() && inspector->inspectionWorkerPidForTest()==initialPid;
                };
                searchText->setText("CLK");
                searchMode->setCurrentIndex(searchMode->findData("exact"));
                search->click();
                if(!waitSearch() || !status->text().startsWith("Net Search /"))return 1;
                auto found=QJsonDocument::fromJson(raw->toPlainText().toUtf8()).array();
                if(found.size()!=1 ||
                   found.at(0).toObject().value("name").toString()!="CLK" ||
                   found.at(0).toObject().value("reference").toObject().value("index").toInt(-1)!=net ||
                   fields->topLevelItemCount()!=1)return 1;
                fields->itemDoubleClicked(fields->topLevelItem(0),0);
                if(!waitSearch())return 1;
                auto members=QJsonDocument::fromJson(raw->toPlainText().toUtf8()).array();
                if(members.isEmpty() || fields->topLevelItemCount()!=members.size())return 1;
                const auto reference=members.at(0).toObject().value("reference").toObject();
                fields->itemDoubleClicked(fields->topLevelItem(0),0);
                if(!waitSearch())return 1;
                const auto detail=QJsonDocument::fromJson(raw->toPlainText().toUtf8()).array();
                if(detail.size()!=1 ||
                   detail.at(0).toObject().value("meta").toObject().value("id")!=reference.value("id"))return 1;
                if(count==128) {
                    const auto selected=view->scene()->selectedItems();
                    if(selected.size()!=1 || selected.front()->data(2).value<QJsonObject>()!=reference ||
                       !navigation->text().startsWith("Selected stored object"))return 1;
                } else if(!navigation->text().startsWith("NOT_RENDERED") ||
                          !view->scene()->selectedItems().isEmpty())return 1;
                if(count==128) {
                    // Hide the first stored Trace's actual layer and repeat
                    // navigation. Inspection stays exact, no hidden selection.
                    const auto selected=view->scene()->selectedItems();
                    const auto actualLayer=selected.front()->data(0).toString();
                    int other=-1;
                    for(int k=1;k<filter->count();++k)
                        if(filter->itemText(k)!=actualLayer) {other=k;break;}
                    if(other<0)return 1;
                    filter->setCurrentIndex(other);
                    if(!waitSearch())return 1;
                    searchText->setText("CLK");search->click();
                    if(!waitSearch() || fields->topLevelItemCount()!=1)return 1;
                    fields->itemDoubleClicked(fields->topLevelItem(0),0);
                    if(!waitSearch() || fields->topLevelItemCount()==0)return 1;
                    fields->itemDoubleClicked(fields->topLevelItem(0),0);
                    if(!waitSearch() || !navigation->text().contains("hidden or unselectable") ||
                       !view->scene()->selectedItems().isEmpty())return 1;
                    filter->setCurrentIndex(0);
                }
                // Submit a second search before processing the first reply.
                searchText->setText("CLK");search->click();
                searchText->setText("absent-F014");search->click();
                if(!waitSearch() || !status->text().startsWith("Net Search /") ||
                   QJsonDocument::fromJson(raw->toPlainText().toUtf8()).array().size()!=0)return 1;
                // Clear during a live request, then wait for its stale reply.
                searchText->setText("CLK");search->click();clear->click();
                if(!waitSearch() || !raw->toPlainText().isEmpty() ||
                   !searchText->text().isEmpty())return 1;
                // Reject empty input without a reload, then recover.
                search->click();
                if(!status->text().contains("1–512 UTF-8 bytes") ||
                   inspector->inspectionWorkerPidForTest()!=initialPid)return 1;
                searchText->setText(QString(513,QChar('a')));search->click();
                if(!status->text().contains("1–512 UTF-8 bytes") ||
                   inspector->inspectionWorkerPidForTest()!=initialPid)return 1;
                clear->click();
                {
                    const QSignalBlocker block(view->scene());
                    view->scene()->clearSelection();
                }
                qInfo().noquote()<<"F014 actual Qt search, membership, navigation, latest query PASS"<<count;
            }
            if(count==128 || count==10000 || count==100000) {
                auto *fields=panel->findChild<QTreeWidget *>("f012InspectionFields");
                auto *reveal=panel->findChild<QPushButton *>("f020ShowMemberLayer");
                auto *navigation=panel->findChild<QLabel *>("f014NavigationStatus");
                auto *clear=panel->findChild<QPushButton *>("f014NetClear");
                auto *search=panel->findChild<QPushButton *>("f014NetSearch");
                auto *searchText=panel->findChild<QLineEdit *>("f014NetSearchText");
                auto *searchMode=panel->findChild<QComboBox *>("f014NetSearchMode");
                auto *highlight=panel->findChild<QPushButton *>("f015HighlightNet");
                auto *fitNet=panel->findChild<QPushButton *>("f015FitNet");
                auto *layerSummary=panel->findChild<QTreeWidget *>("f017NetArtworkLayerSummary");
                if(!fields || !reveal || !navigation || !clear || !search || !searchText ||
                   !searchMode || !highlight || !fitNet || !layerSummary)return 1;
                auto *nativeView=static_cast<F011NativeArtworkView *>(view);
                const auto waitIdle=[&] {
                    QElapsedTimer clock;clock.start();QEventLoop loop;QTimer poll;poll.setInterval(5);
                    QObject::connect(&poll,&QTimer::timeout,&loop,[&]{
                        if(query->isEnabled() || clock.elapsed()>60000)loop.quit();
                    });
                    if(!query->isEnabled()) {poll.start();loop.exec();poll.stop();}
                    return query->isEnabled() && inspector->inspectionWorkerPidForTest()==initialPid;
                };
                const auto digestOf=[&] {
                    QFile f(file);QCryptographicHash h(QCryptographicHash::Sha256);
                    if(!f.open(QIODevice::ReadOnly) || !h.addData(&f))return QByteArray();
                    return h.result();
                };
                const auto before=digestOf();
                if(before.size()!=32)return 1;
                if(count<=10000) {
                    filter->setCurrentIndex(0);
                    searchText->setText("CLK");searchMode->setCurrentIndex(searchMode->findData("exact"));
                    search->click();
                    if(!waitIdle() || fields->topLevelItemCount()!=1)return 1;
                    fields->setCurrentItem(fields->topLevelItem(0));highlight->click();
                    if(!waitIdle() || !fitNet->isEnabled())return 1;
                    fitNet->click();
                    if(!nativeView->canRestoreBeforeNetFit())return 1;
                }
                const auto highlightBefore=nativeView->netHighlightForTest();
                const bool checkpoint=nativeView->canRestoreBeforeNetFit();
                if(!ask("net-members:",net,0,page,ms,queryGap))return 1;
                QTreeWidgetItem *trace=nullptr,*via=nullptr;
                for(int row=0;row<fields->topLevelItemCount();++row) {
                    auto *item=fields->topLevelItem(row);
                    const auto ref=item->data(0,Qt::UserRole).value<QJsonObject>();
                    if(!trace && ref.value("category")=="traces")trace=item;
                    if(!via && ref.value("category")=="vias")via=item;
                }
                if(!trace)return 1;
                fields->setCurrentItem(trace);
                if(reveal->isEnabled())return 1;
                if(count==100000) {
                    f020MemberReveal["not_rendered"]=true;
                } else {
                    const auto reference=trace->data(0,Qt::UserRole).value<QJsonObject>();
                    QGraphicsItem *target=nullptr;
                    for(auto *item:view->scene()->items())
                        if(item->data(2).value<QJsonObject>()==reference) {
                            if(target)return 1;
                            target=item;
                        }
                    if(!target || target->data(0).toString()!="F.Cu")return 1;
                    const int front=filter->findText("F.Cu"),back=filter->findText("B.Cu");
                    if(front<1 || back<1 || front==back)return 1;
                    const auto zoom=view->transform();
                    const auto memberPage=raw->toPlainText();
                    QJsonArray revealElapsed;
                    for(int trial=0;trial<5;++trial) {
                        {const QSignalBlocker block(view->scene());view->scene()->clearSelection();}
                        filter->setCurrentIndex(back);
                        if(target->isVisible() || !reveal->isEnabled())return 1;
                        if(trial==0) {
                            // Corrupt only the UI row, not the accepted page. The
                            // already-enabled action must recheck the exact row.
                            trace->setData(0,Qt::UserRole,QVariant::fromValue(QJsonObject{}));
                            const auto center=view->mapToScene(view->viewport()->rect().center());
                            reveal->click();
                            if(filter->currentIndex()!=back || reveal->isEnabled() ||
                               view->mapToScene(view->viewport()->rect().center())!=center ||
                               !view->scene()->selectedItems().isEmpty())return 1;
                            trace->setData(0,Qt::UserRole,QVariant::fromValue(reference));
                            fields->setCurrentItem(nullptr);fields->setCurrentItem(trace);
                            if(!reveal->isEnabled())return 1;
                            target->setFlag(QGraphicsItem::ItemIsSelectable,false);
                            reveal->click();
                            if(filter->currentIndex()!=back || reveal->isEnabled() ||
                               !view->scene()->selectedItems().isEmpty())return 1;
                            target->setFlag(QGraphicsItem::ItemIsSelectable,true);
                            fields->setCurrentItem(nullptr);fields->setCurrentItem(trace);
                            if(!reveal->isEnabled())return 1;
                            target->setData(0,QString("F020-invalid-layer"));
                            reveal->click();
                            if(filter->currentIndex()!=back || reveal->isEnabled() ||
                               !view->scene()->selectedItems().isEmpty())return 1;
                            target->setData(0,QString("F.Cu"));
                            fields->setCurrentItem(nullptr);fields->setCurrentItem(trace);
                            if(!reveal->isEnabled())return 1;
                            if(via) {
                                fields->setCurrentItem(via);
                                if(reveal->isEnabled())return 1;
                                fields->setCurrentItem(trace);
                            }
                        }
                        QElapsedTimer clock;clock.start();reveal->click();
                        revealElapsed.append(clock.elapsed());
                        const auto selected=view->scene()->selectedItems();
                        if(filter->currentIndex()!=front || selected.size()!=1 || selected.front()!=target ||
                           !navigation->text().startsWith("Selected stored object / revealed") ||
                           reveal->isEnabled() || view->transform()!=zoom ||
                           !view->viewport()->rect().contains(view->mapFromScene(target->sceneBoundingRect().center())) ||
                           fields->currentItem()!=trace || raw->toPlainText()!=memberPage ||
                           inspector->inspectionWorkerPidForTest()!=initialPid ||
                           nativeView->netHighlightForTest()!=highlightBefore ||
                           nativeView->canRestoreBeforeNetFit()!=checkpoint)return 1;
                        bool active=false;
                        for(int row=0;row<layerSummary->topLevelItemCount();++row) {
                            const auto *item=layerSummary->topLevelItem(row);
                            if(item->data(0,Qt::UserRole).toString()=="F.Cu" &&
                               item==layerSummary->currentItem() && item->text(2).toInt()>0)active=true;
                        }
                        if(!active)return 1;
                    }
                    // Large pages can contain only traces; inspect the first
                    // Via page explicitly instead of assuming a mixed first page.
                    {const QSignalBlocker block(view->scene());view->scene()->clearSelection();}
                    if(!via) {
                        if(!ask("net-members:",net,count/2,page,ms,queryGap))return 1;
                        for(int row=0;row<fields->topLevelItemCount();++row) {
                            auto *item=fields->topLevelItem(row);
                            if(item->data(0,Qt::UserRole).value<QJsonObject>().value("category")=="vias") {
                                via=item;break;
                            }
                        }
                    }
                    if(!via)return 1;
                    fields->setCurrentItem(via);
                    if(reveal->isEnabled())return 1;
                    f020Timings.append(QJsonObject{{"count",count},{"action_ms",revealElapsed},
                        {"same_worker",true},{"exact_reference",true},{"state_preserved",true}});
                    f020MemberReveal["rejected_stale_unselectable_invalid_layer"]=true;
                    f020MemberReveal["shared_via_disabled"]=true;
                    f020MemberReveal["highlight_and_checkpoint"]=true;
                }
                // F021 actual search -> members -> original exact page.
                auto *backToSearch=panel->findChild<QPushButton *>("f021BackToNetSearch");
                if(!backToSearch || backToSearch->isEnabled())return 1;
                {const QSignalBlocker block(view->scene());view->scene()->clearSelection();}
                filter->setCurrentIndex(0);
                searchText->setText(count==100000?"CL":"CLK");
                searchMode->setCurrentIndex(searchMode->findData(count==100000?"partial":"exact"));
                search->click();
                if(!waitIdle() || fields->topLevelItemCount()!=1)return 1;
                const auto searchPage=raw->toPlainText();
                auto *netRow=fields->topLevelItem(0);
                const auto netRef=netRow->data(0,Qt::UserRole).value<QJsonObject>();
                fields->setCurrentItem(netRow);
                if(count<=10000) {
                    highlight->click();
                    if(!waitIdle() || !fitNet->isEnabled())return 1;
                    fitNet->click();
                    if(!nativeView->canRestoreBeforeNetFit())return 1;
                    filter->setCurrentIndex(filter->findText("B.Cu"));
                }
                fields->itemDoubleClicked(netRow,0);
                if(!waitIdle() || !backToSearch->isEnabled())return 1;
                if(count<=10000) {
                    fields->setCurrentItem(fields->topLevelItem(0));
                    if(!reveal->isEnabled())return 1;
                    reveal->click();
                    if(filter->currentText()!="F.Cu" || view->scene()->selectedItems().size()!=1)return 1;
                }
                auto *backToMembers=panel->findChild<QPushButton *>("f022BackToNetMembers");
                if(!backToMembers || backToMembers->isEnabled())return 1;
                auto *previousPage=panel->findChild<QPushButton *>("f023PreviousMemberPage");
                auto *nextPage=panel->findChild<QPushButton *>("f012InspectionNext");
                auto *range=panel->findChild<QLabel *>("f023MemberPageStatus");
                if(!previousPage || !nextPage || !range || previousPage->isEnabled() ||
                   range->text()!=QString("1–%1 / %2").arg(fields->topLevelItemCount()).arg(count))return 1;
                const auto firstPage=raw->toPlainText();
                const int firstSize=fields->topLevelItemCount();
                const auto pageLayer=filter->currentIndex();
                const auto pageZoom=view->transform();
                const auto pageCenter=view->mapToScene(view->viewport()->rect().center());
                const auto pageHighlight=nativeView->netHighlightForTest();
                const bool pageCheckpoint=nativeView->canRestoreBeforeNetFit();
                if(count>128) {
                    if(!nextPage->isEnabled())return 1;
                    nextPage->click();
                    if(!waitIdle() || !previousPage->isEnabled() || !backToSearch->isEnabled() ||
                       offset->value()!=firstSize || range->text()!=QString("%1–%2 / %3")
                           .arg(firstSize+1).arg(firstSize+fields->topLevelItemCount()).arg(count))return 1;
                    const auto secondPage=raw->toPlainText();
                    const int secondSize=fields->topLevelItemCount();
                    if(!nextPage->isEnabled())return 1;
                    nextPage->click();
                    if(!waitIdle() || offset->value()!=firstSize+secondSize)return 1;
                    previousPage->click();
                    if(!waitIdle() || offset->value()!=firstSize || raw->toPlainText()!=secondPage)return 1;
                    previousPage->click();
                    if(!waitIdle() || offset->value()!=0 || raw->toPlainText()!=firstPage || previousPage->isEnabled())return 1;
                    nextPage->click();
                    if(!waitIdle() || raw->toPlainText()!=secondPage || !previousPage->isEnabled())return 1;
                } else if(nextPage->isEnabled())return 1;
                if(filter->currentIndex()!=pageLayer || view->transform()!=pageZoom ||
                   view->mapToScene(view->viewport()->rect().center())!=pageCenter ||
                   nativeView->netHighlightForTest()!=pageHighlight ||
                   nativeView->canRestoreBeforeNetFit()!=pageCheckpoint || digestOf()!=before)return 1;
                const auto memberPage=raw->toPlainText();
                auto *memberRow=fields->topLevelItem(0);
                if(!memberRow)return 1;
                const auto memberRef=memberRow->data(0,Qt::UserRole).value<QJsonObject>();
                fields->itemDoubleClicked(memberRow,0);
                if(!waitIdle() || !backToMembers->isEnabled() || backToSearch->isEnabled())return 1;
                const auto detail=QJsonDocument::fromJson(raw->toPlainText().toUtf8()).array();
                if(detail.size()!=1 || detail.at(0).toObject().value("meta").toObject().value("id")!=memberRef.value("id"))return 1;
                const auto memberLayer=filter->currentIndex();
                const auto memberZoom=view->transform();
                const auto memberCenter=view->mapToScene(view->viewport()->rect().center());
                const auto memberSelection=view->scene()->selectedItems();
                const auto memberHighlight=nativeView->netHighlightForTest();
                const bool memberCheckpoint=nativeView->canRestoreBeforeNetFit();
                backToMembers->click();
                if(!waitIdle() || backToMembers->isEnabled() || !backToSearch->isEnabled() ||
                   raw->toPlainText()!=memberPage || !fields->currentItem() ||
                   fields->currentItem()->data(0,Qt::UserRole).value<QJsonObject>()!=memberRef ||
                   filter->currentIndex()!=memberLayer || view->transform()!=memberZoom ||
                   view->mapToScene(view->viewport()->rect().center())!=memberCenter ||
                   view->scene()->selectedItems()!=memberSelection ||
                   nativeView->netHighlightForTest()!=memberHighlight ||
                   nativeView->canRestoreBeforeNetFit()!=memberCheckpoint ||
                   inspector->inspectionWorkerPidForTest()!=initialPid || digestOf()!=before)return 1;
                if(count>128 && (!previousPage->isEnabled() || offset->value()!=firstSize))return 1;
                f023Cases.append(QJsonObject{{"count",count},{"first_size",firstSize},
                    {"bidirectional",true},{"range_verified",true},{"state_and_sha",true},{"member_return",true}});
                f022Cases.append(QJsonObject{{"count",count},{"exact_detail_and_page",true},
                    {"artwork_state_preserved",true},{"same_worker",true},{"unchanged_sha",true},
                    {"search_context_restored",true}});
                const auto returnLayer=filter->currentIndex();
                const auto returnZoom=view->transform();
                const auto returnCenter=view->mapToScene(view->viewport()->rect().center());
                const auto returnSelection=view->scene()->selectedItems();
                const auto returnHighlight=nativeView->netHighlightForTest();
                const bool returnCheckpoint=nativeView->canRestoreBeforeNetFit();
                backToSearch->click();
                if(!waitIdle() || backToSearch->isEnabled() ||
                   !status->text().startsWith("Net Search /") || raw->toPlainText()!=searchPage ||
                   !fields->currentItem() ||
                   fields->currentItem()->data(0,Qt::UserRole).value<QJsonObject>()!=netRef ||
                   searchText->text()!=(count==100000?"CL":"CLK") ||
                   searchMode->currentData()!=(count==100000?"partial":"exact") ||
                   filter->currentIndex()!=returnLayer || view->transform()!=returnZoom ||
                   view->mapToScene(view->viewport()->rect().center())!=returnCenter ||
                   view->scene()->selectedItems()!=returnSelection ||
                   nativeView->netHighlightForTest()!=returnHighlight ||
                   nativeView->canRestoreBeforeNetFit()!=returnCheckpoint ||
                   digestOf()!=before)return 1;
                f021Cases.append(QJsonObject{{"count",count},{"mode",searchMode->currentData().toString()},
                    {"exact_page_and_reference",true},{"artwork_state_preserved",true},
                    {"same_worker",true},{"unchanged_sha",true}});
                clear->click();
                if(reveal->isEnabled() || digestOf()!=before)return 1;
                {const QSignalBlocker block(view->scene());view->scene()->clearSelection();}
                filter->setCurrentIndex(0);
                f020MemberReveal["clear_and_sha"]=true;
                if(count==10000) {
                    const auto direct=[&](int first) {
                        if(!ask("net-members:",net,first,page,ms,queryGap) ||
                           backToSearch->isEnabled() || backToMembers->isEnabled())return false;
                        auto *row=fields->topLevelItem(0);
                        if(!row)return false;
                        fields->itemDoubleClicked(row,0);
                        return waitIdle() && backToMembers->isEnabled() && !backToSearch->isEnabled();
                    };
                    if(!ask("net-members:",net,128,page,ms,queryGap))return 1;
                    const auto original=raw->toPlainText();
                    const auto exact=fields->topLevelItem(0)->data(0,Qt::UserRole).value<QJsonObject>();
                    fields->itemDoubleClicked(fields->topLevelItem(0),0);
                    if(!waitIdle() || !backToMembers->isEnabled())return 1;
                    backToMembers->click();
                    if(!waitIdle() || raw->toPlainText()!=original || offset->value()!=128 ||
                       !fields->currentItem() || fields->currentItem()->data(0,Qt::UserRole).value<QJsonObject>()!=exact ||
                       backToSearch->isEnabled() || backToMembers->isEnabled())return 1;
                    f022Return["nonzero_offset_direct"]=true;
                    for(int fault=1;fault<=2;++fault) {
                        if(!direct(128))return 1;
                        inspector->setMemberReturnFaultForTest(fault);
                        backToMembers->click();
                        if(!waitIdle() || backToMembers->isEnabled() || backToSearch->isEnabled() ||
                           !raw->toPlainText().isEmpty() || !status->text().startsWith("FAILED"))return 1;
                    }
                    f022Return["missing_and_duplicate_rejected"]=true;
                    if(!direct(128))return 1;
                    backToMembers->click();
                    searchText->setText("absent-F022");search->click();
                    if(!waitIdle() || backToMembers->isEnabled() || backToSearch->isEnabled() ||
                       fields->topLevelItemCount()!=0 || !status->text().startsWith("Net Search /"))return 1;
                    f022Return["superseded_return"]=true;
                    if(!direct(128))return 1;
                    inspector->cancelSelection();
                    if(backToMembers->isEnabled() || backToSearch->isEnabled() || digestOf()!=before)return 1;
                    f022Return["external_selection_clear"]=true;
                }
            }
            if(!ask("layers",0,0,page,ms,queryGap))return 1;
            int front=-1;
            for(int i=0;i<page.size();++i)
                if(page.at(i).toObject().value("name").toString()=="F.Cu")front=i;
            if(front<0)return 1;
            const int repeats=100;
            QVector<qint64> times;QJsonArray observations;
            const qint64 f031PreMax=queryGap;
            qint64 f031WarmMax=0;
            f031Warm=true;
            qint64 maxGap=queryGap,maxWorker=0,maxQt=0,maxBytes=0;
            for(int i=0;i<repeats;++i) {
                const int mode=i%6;
                const int size=mode==0 || mode==3 || mode==5?traceIds.size():
                    mode==1 || mode==2?viaIds.size():count;
                const int first=(i/6%3==0)?0:(i/6%3==1)?size/2:size-1;
                const QString kind=mode==0?"traces":mode==1?"vias":mode==2?"drills":
                    mode==3?"trace-points:":mode==4?"net-members:":"layer-members:";
                const int parent=mode==3?first:mode==4?net:mode==5?front:0;
                queryGap=0;
                if(!ask(kind,parent,mode==3?1:first,page,ms,queryGap))return 1;
                const auto row=page.at(0).toObject();
                if(i==0) {
                    // Exact JSON remains complete while collapsed rows are
                    // cheap; expand the first actual trace row and its meta
                    // object, verify immediate/nested fields against the page.
                    auto *fields=panel->findChild<QTreeWidget *>("f012InspectionFields");
                    if(!fields || fields->topLevelItemCount()!=page.size())return 1;
                    auto *root=fields->topLevelItem(0);
                    if(page.size()>1 && root->childCount()!=0)return 1;
                    root->setExpanded(true);
                    if(root->childCount()!=row.size())return 1;
                    QTreeWidgetItem *meta=nullptr;
                    for(int j=0;j<root->childCount();++j)
                        if(root->child(j)->text(0)=="meta")meta=root->child(j);
                    if(!meta)return 1;
                    meta->setExpanded(true);
                    if(meta->childCount()!=row.value("meta").toObject().size())return 1;
                    QTreeWidgetItem *id=nullptr;
                    for(int j=0;j<meta->childCount();++j)
                        if(meta->child(j)->text(0)=="id")id=meta->child(j);
                    if(!id)return 1;
                    id->setExpanded(true);
                    bool exact=false;
                    for(int j=0;j<id->childCount();++j)
                        if(id->child(j)->text(0)=="source_object" &&
                           id->child(j)->text(1)==row.value("meta").toObject()
                               .value("id").toObject().value("source_object").toString())exact=true;
                    if(!exact)return 1;
                    root->setExpanded(false);
                }
                const auto idOf=[](const QJsonObject &r) {
                    return r.value("meta").toObject().value("id").toObject()
                        .value("source_object").toString();
                };
                if(mode==0 || mode==1) {
                    const auto expected=(mode==0?traceIds:viaIds).at(first);
                    bool ok=false;
                    const auto n=expected.mid(QString("f011-synthetic-").size()).toInt(&ok);
                    const auto ticks=row.value(mode==0?"start":"position").toObject().value("ticks").toArray();
                    if(!ok || idOf(row)!=expected || ticks.size()!=2 ||
                        ticks.at(0).toString()!=QString::number(qint64(n%100)*1000000) ||
                        ticks.at(1).toString()!=QString::number(qint64(n/100)*1000000))return 1;
                    if(mode==1) {
                        const auto diameter=row.value("drill_details").toObject().value("diameter_m").toObject();
                        if(diameter.value("numerator").toString()!="3" ||
                            diameter.value("denominator").toString()!="10000" ||
                            row.value("drill").toObject().value("source_object").toString()!=
                                QString("f011-synthetic-drill-%1").arg(n))return 1;
                    }
                } else if(mode==2) {
                    if(idOf(row)!=drillIds.at(first))return 1;
                } else if(mode==3) {
                    bool ok=false;
                    const auto n=traceIds.at(first).mid(QString("f011-synthetic-").size()).toInt(&ok);
                    const auto ticks=row.value("ticks").toArray();
                    if(!ok || page.size()!=1 || ticks.size()!=2 ||
                        ticks.at(0).toString()!=QString::number(qint64(n%100)*1000000+250000) ||
                        ticks.at(1).toString()!=QString::number(qint64(n/100)*1000000))return 1;
                } else {
                    // Stored Net membership is traces followed by vias; F.Cu
                    // membership starts with all even traces, before padstack entries.
                    const bool trace=mode==5 || first<traceIds.size();
                    const auto expected=trace?traceIds.at(first):viaIds.at(first-traceIds.size());
                    const auto ref=row.value("reference").toObject();
                    if(ref.value("id").toObject().value("source_object").toString()!=expected ||
                       ref.value("category").toString()!=(trace?"traces":"vias") ||
                       ref.value("index").toInt(-1)!=(trace?first:first-traceIds.size()) ||
                       row.value("basis").toString()!=(mode==4?"stored_net":"stored_layer") ||
                       row.value("physical_contact").toString()!="NOT_VERIFIED")return 1;
                }
                const auto bytes=inspector->inspectionBytesForTest();
                const auto workerSample=f011ResidentSample(initialPid);
                const auto qtSample=f011ResidentSample(QCoreApplication::applicationPid());
                if(bytes<=0 || bytes>=60000 || workerSample<=0 || qtSample<=0)return 1;
                if(queryGap>f013GuiGapWarningMs)
                    qWarning().noquote()<<"F013 mixed warm GUI gap"<<count<<i<<kind<<queryGap<<ms
                        <<QJsonDocument(inspector->publicationTimingForTest()).toJson(QJsonDocument::Compact);
                f031WarmMax=qMax(f031WarmMax,queryGap);
                maxGap=qMax(maxGap,queryGap);maxBytes=qMax(maxBytes,qint64(bytes));
                maxWorker=qMax(maxWorker,workerSample);maxQt=qMax(maxQt,qtSample);
                times.append(ms);observations.append(ms);
            }
            std::sort(times.begin(),times.end());
            const auto p95=times.at((95*repeats+99)/100-1);
            const auto maximum=times.last();
            const qint64 limit=count<=1000?100:count<=10000?250:500;
            const QJsonObject perf{{"count",count},{"mixed",true},{"samples",repeats},
                {"traces",traceIds.size()},{"vias",viaIds.size()},{"drills",drillIds.size()},
                {"warm_ms",observations},{"median_ms",times.at(repeats/2)},
                {"p95_ms",p95},{"maximum_ms",maximum},{"max_timer_gap_ms",maxGap},
                {"cold_open_ms",coldMs},{"cold_open_timer_gap_ms",gap},
                {"worker_sampled_rss_bytes",maxWorker},{"qt_peak_or_sampled_rss_bytes",maxQt},
                {"max_response_bytes",maxBytes},{"session_pid",initialPid},
                {"native_loads",openSession.value("native_loads")},{"exact_oracle",true},
                {"physical_si","NOT_RUN"}};
            qInfo().noquote()<<QJsonDocument(perf).toJson(QJsonDocument::Compact);
            if(f031) {
                // Earliest request wins ties. Raw per-request observations permit independent recomputation.
                const auto maximumRequest=[](const QJsonArray &requests) {
                    QJsonObject best;
                    qint64 maximum=-1;
                    for(const auto &entry:requests) {
                        const auto record=entry.toObject();
                        const auto value=record.value("max_gap_ms").toInteger(-1);
                        if(value>maximum){maximum=value;best=record;}
                    }
                    return best;
                };
                const auto prePeak=maximumRequest(f031PreRequests);
                const auto warmPeak=maximumRequest(f031WarmRequests);
                const auto after=f031Digest();
                f031Evidence=QJsonObject{{"fixture_count",count},
                    {"source_sha",qEnvironmentVariable("BOARDSI_SOURCE_HEAD_SHA")},
                    {"pre_warm_requests",f031PreRequests},{"warm_requests",f031WarmRequests},
                    {"pre_warm_max_gap_ms",f031PreMax},{"warm_max_gap_ms",f031WarmMax},
                    {"combined_max_gap_ms",maxGap},{"pre_warm_peak",prePeak},{"warm_peak",warmPeak},
                    {"sha_before",QString::fromLatin1(f031Before)},{"sha_after",QString::fromLatin1(after)},
                    {"worker_pid",QString::number(initialPid)}};
                // Emit before the inherited gate can return early; never manufacture a success receipt.
                f032Evidence["sha_after"]=QString::fromLatin1(after);
                // Read only after the existing warm requests have completed:
                // no polling, extra requests, or file I/O in the target ask.
                QFile workerTrace(f033Path);
                if(!workerTrace.open(QIODevice::ReadOnly) || workerTrace.size()<=0 ||
                   workerTrace.size()>=4096)return 1;
                QJsonParseError traceError;
                const auto traceDoc=QJsonDocument::fromJson(workerTrace.read(4096),&traceError);
                if(traceError.error!=QJsonParseError::NoError || !traceDoc.isObject())return 1;
                f033Evidence=traceDoc.object();
                qInfo().noquote()<<"F033 Worker timing evidence"
                    <<QJsonDocument(f033Evidence).toJson(QJsonDocument::Compact);
                qInfo().noquote()<<"F032 target page timing evidence"
                    <<QJsonDocument(f032Evidence).toJson(QJsonDocument::Compact);
                qInfo().noquote()<<"F031 mixed 10K timing evidence"
                    <<QJsonDocument(f031Evidence).toJson(QJsonDocument::Compact);
                if(f031PreRequests.size()!=9 || f031WarmRequests.size()!=repeats ||
                   prePeak.value("max_gap_ms").toInteger(-1)!=f031PreMax ||
                   warmPeak.value("max_gap_ms").toInteger(-1)!=f031WarmMax ||
                   maxGap!=qMax(f031PreMax,f031WarmMax) || after!=f031Before)return 1;
            }
            if(maxGap>f013GuiGapWarningMs)
                qWarning().noquote()<<"F013 mixed combined GUI target exceeded"<<count<<maxGap;
            if(p95>limit || (count==100000 && maximum>1000) || maxGap>f013GuiGapLimitMs ||
                gap>f013GuiGapLimitMs || maxWorker>1073741824 || maxQt>1073741824) {
                qWarning().noquote()<<"F013 mixed performance gate failed"<<count
                    <<p95<<maximum<<maxGap<<gap<<maxWorker<<maxQt;
                return 1;
            }
            f013Mixed.append(perf);
            // F028 fault cases intentionally invalidate the Worker, so run
            // after the inherited same-PID and performance gates.
            if(count==10000) {
                auto *search=panel->findChild<QPushButton *>("f014NetSearch");
                auto *searchText=panel->findChild<QLineEdit *>("f014NetSearchText");
                auto *searchMode=panel->findChild<QComboBox *>("f014NetSearchMode");
                auto *fields=panel->findChild<QTreeWidget *>("f012InspectionFields");
                auto *highlight=panel->findChild<QPushButton *>("f015HighlightNet");
                auto *clearHighlight=panel->findChild<QPushButton *>("f015ClearHighlight");
                auto *fitNet=panel->findChild<QPushButton *>("f015FitNet");
                auto *f028Summary=panel->findChild<QTreeWidget *>("f017NetArtworkLayerSummary");
                auto *nativeView=static_cast<F011NativeArtworkView *>(view);
                if(!search || !searchText || !searchMode || !fields || !highlight || !clearHighlight || !fitNet || !f028Summary)return 1;
                const auto wait028=[&](const std::function<bool()> &done) {
                    QElapsedTimer clock;clock.start();QEventLoop loop;QTimer poll;poll.setInterval(5);
                    QObject::connect(&poll,&QTimer::timeout,&loop,[&]{if(done() || clock.elapsed()>=60000)loop.quit();});
                    if(!done()){poll.start();loop.exec();poll.stop();}return done();
                };
                const auto hash028=[&] {
                    QFile f(file);QCryptographicHash h(QCryptographicHash::Sha256);
                    if(!f.open(QIODevice::ReadOnly) || !h.addData(&f))return QByteArray();
                    return h.result();
                };
                const auto digest028=hash028();if(digest028.size()!=32)return 1;
                const auto search028=[&] {
                    searchText->setText("CLK");searchMode->setCurrentIndex(searchMode->findData("exact"));search->click();
                    if(!wait028([&]{return query->isEnabled();}) || !inspector->inspectionSessionReadyForTest() ||
                       fields->topLevelItemCount()!=1 || !status->text().startsWith("Net Search /"))return false;
                    fields->setCurrentItem(fields->topLevelItem(0));return highlight->isEnabled();
                };
                for(int fault=2;fault<=4;++fault) {
                    if(!search028())return 1;
                    const int frames=inspector->highlightFramesForTest(),commits=inspector->highlightCommitsForTest();
                    const auto pid=inspector->inspectionWorkerPidForTest();
                    qsizetype staged=0;bool hookRan=false,hookValid=false;
                    inspector->afterHighlightBatchForTest([&]{
                        hookRan=true;staged=panel->highlightStagedCountForTest();
                        hookValid=staged>0 && staged<count && inspector->highlightInFlightForTest() &&
                            panel->highlightAcceptedCountForTest()==0 && nativeView->netHighlightForTest().isEmpty();
                        clearHighlight->click();inspector->setCancelledHighlightFaultForTest(fault);
                    });
                    highlight->click();
                    const bool idle=wait028([&]{return inspector->inspectionIdleForTest();});
                    inspector->afterHighlightBatchForTest({});
                    const QString reason=fault==2?"FAILED / Net highlight grouped receipt":
                        fault==3?"FAILED / Net highlight membership receipt":"FAILED / Net highlight compact receipt";
                    if(!idle || !hookRan || !hookValid || status->text()!=reason ||
                       inspector->inspectionSessionReadyForTest() || inspector->highlightInFlightForTest() ||
                       inspector->highlightPendingForTest() || inspector->highlightFramesForTest()-frames!=2 ||
                       inspector->highlightCommitsForTest()!=commits || fitNet->isEnabled() ||
                       panel->highlightStagedCountForTest()!=0 || panel->highlightAcceptedCountForTest()!=0 ||
                       panel->highlightMatchedCountForTest()!=0 || !nativeView->netHighlightForTest().isEmpty() ||
                       f028Summary->topLevelItemCount()!=1 || f028Summary->topLevelItem(0)->text(0)!="SESSION INVALIDATED" ||
                       inspector->inspectionWorkerPidForTest()!=0 || hash028()!=digest028) {
                        qWarning()<<"F028 cancelled multibatch"<<fault<<status->text()<<staged;return 1;
                    }
                    const QString key=fault==2?"group":fault==3?"total":"order";
                    f028Evidence[key]=QJsonObject{{"fixture_count",count},{"staged_before",double(staged)},
                        {"staged_after",double(panel->highlightStagedCountForTest())},
                        {"committed_after",double(panel->highlightAcceptedCountForTest())},
                        {"matched_after",double(panel->highlightMatchedCountForTest())},
                        {"frames",inspector->highlightFramesForTest()-frames},
                        {"commits",inspector->highlightCommitsForTest()-commits},
                        {"same_worker",inspector->inspectionWorkerPidForTest()==pid},
                        {"session_ready",inspector->inspectionSessionReadyForTest()},
                        {"pending",inspector->highlightPendingForTest()},{"reason",status->text()},
                        {"unchanged_sha",hash028()==digest028}};
                    f028State[fault==2?"invalid_cancelled_group_fail_closed":fault==3?
                        "invalid_cancelled_multibatch_total_fail_closed":"invalid_cancelled_multibatch_order_fail_closed"]=true;
                }
                // Recover only through a fresh explicit query.
                if(!search028())return 1;
            }
            if(toggle->isChecked())toggle->click();
        }
        if(count==10000) {
            // Hold the *actual* renderer after its first batch while keeping
            // the prior scene visible, then cancel via the production slot.
            const QString oldPath=panel->loadedPath();
            auto *oldScene=view->scene();
            panel->holdRenderForTest(true);
            if(!window.openNativeCandidate(file))return 1;
            QEventLoop cancelLoop;
            QTimer poll;
            QElapsedTimer cancelClock;cancelClock.start();
            bool cancelled=false;
            poll.setInterval(5);
            QObject::connect(&poll,&QTimer::timeout,&cancelLoop,[&]{
                if(panel->stagedCountForTest()>0) {
                    if(view->scene()==oldScene && panel->loadedPath()==oldPath) {
                        panel->cancel();cancelled=panel->status().startsWith("CANCELLED");
                    }
                    cancelLoop.quit();
                } else if(!panel->busy() || cancelClock.elapsed()>60000)cancelLoop.quit();
            });
            poll.start();cancelLoop.exec();poll.stop();
            if(panel->busy())panel->cancel();
            panel->holdRenderForTest(false);
            if(!cancelled || panel->busy() || panel->loadedPath()!=oldPath ||
               view->scene()!=oldScene || view->scene()->items().size()!=count)return 1;
            const auto copy=dir.filePath(mixed?"mixed-copy.bsi":"copy.bsi");
            elapsed=0;gap=0;
            if(!window.copyNativeCandidate(copy) || !finish(elapsed,gap) ||
               !window.openNativeCandidate(copy) || !finish(elapsed,gap) ||
               !inspect(count,mixed))return 1;
            // Close and reopen the same native snapshot; assert no stale
            // scene objects or identity survive the explicit close.
            for(int repeat=0;repeat<2;++repeat) {
                panel->forget();
                if(panel->hasLoaded() || !view->scene()->items().isEmpty() ||
                   view->isVisible())return 1;
                QCoreApplication::sendPostedEvents(nullptr,QEvent::DeferredDelete);
                const auto closedRss=f011ResidentSample(QCoreApplication::applicationPid(),false);
                elapsed=0;gap=0;
                if(!window.openNativeCandidate(copy) || !finish(elapsed,gap) ||
                   !inspect(count,mixed))return 1;
                closeSamples.append(QJsonObject{{"mixed",mixed},{"repeat",repeat+1},
                    {"closed_scene_items",0},{"closed_resident_bytes",closedRss},
                    {"reopen_resident_bytes",f011ResidentSample(QCoreApplication::applicationPid(),false)},
                    {"reopen_ms",elapsed},{"max_timer_gap_ms",gap}});
            }
        }
    }
    // Independent deterministic distinct-Net workload, not a geometry count.
    QJsonArray f014Search;
    QJsonObject f014Lifecycle;
    auto *searchText=panel->findChild<QLineEdit *>("f014NetSearchText");
    auto *searchMode=panel->findChild<QComboBox *>("f014NetSearchMode");
    auto *search=panel->findChild<QPushButton *>("f014NetSearch");
    auto *clearSearch=panel->findChild<QPushButton *>("f014NetClear");
    auto *nextSearch=panel->findChild<QPushButton *>("f012InspectionNext");
    if(!searchText || !searchMode || !search || !clearSearch || !nextSearch)return 1;
    for(const int netCount:{1000,10000,100000}) {
        panel->forget();
        const auto file=dir.filePath(QString("f014-nets-%1.bsi").arg(netCount));
        QProcess seed;
        auto env=QProcessEnvironment::systemEnvironment();
        env.remove("BOARDSI_ARTWORK_REQUEST");
        seed.setProcessEnvironment(env);
        seed.start(nativeBinary,{"f014-net-seed",file,QString::number(netCount)});
        if(!seed.waitForStarted(15000) || !seed.waitForFinished(240000) ||
           seed.exitStatus()!=QProcess::NormalExit || seed.exitCode()!=0) {
            qWarning().noquote()<<"F014 Net seed failure"<<netCount<<seed.readAllStandardError();
            return 1;
        }
        const auto receipt=QJsonDocument::fromJson(seed.readAllStandardOutput()).object();
        if(receipt.value("nets").toInt()!=netCount)return 1;
        qint64 cold=0,coldGap=0;
        if(!window.openNativeCandidate(file) || !finish(cold,coldGap))return 1;
        if(!toggle->isChecked())toggle->click();
        if(!query->isEnabled() || !inspector->inspectionSessionReadyForTest())return 1;
        const auto pid=inspector->inspectionWorkerPidForTest();
        if(pid<=0)return 1;
        const auto digestBefore=[&](){
            QFile f(file);
            if(!f.open(QIODevice::ReadOnly))return QByteArray();
            QCryptographicHash h(QCryptographicHash::Sha256);
            if(!h.addData(&f))return QByteArray();
            return h.result();
        }();
        if(digestBefore.size()!=32)return 1;
        QVector<qint64> times;
        qint64 maxGap=0,maxBytes=0,maxWorker=0,maxQt=0;
        auto timedSearch=[&](QPushButton *button,qint64 &elapsed) {
            QElapsedTimer timer;timer.start();
            QEventLoop loop;QTimer poll;poll.setTimerType(Qt::PreciseTimer);poll.setInterval(5);
            qint64 last=0;
            QObject::connect(&poll,&QTimer::timeout,&loop,[&]{
                const auto now=timer.elapsed();
                maxGap=qMax(maxGap,now-last);last=now;
                if(query->isEnabled() || now>1000)loop.quit();
            });
            button->click();
            if(!query->isEnabled()) {poll.start();loop.exec();poll.stop();}
            elapsed=timer.elapsed();
            maxGap=qMax(maxGap,elapsed-last);
            maxBytes=qMax(maxBytes,qint64(inspector->inspectionBytesForTest()));
            const auto worker=f011ResidentSample(pid);
            const auto qt=f011ResidentSample(QCoreApplication::applicationPid());
            if(worker<=0 || qt<=0)return false;
            maxWorker=qMax(maxWorker,worker);maxQt=qMax(maxQt,qt);
            return query->isEnabled() && elapsed<=1000 &&
                status->text().startsWith("Net Search /") &&
                inspector->inspectionWorkerPidForTest()==pid;
        };
        for(int i=0;i<100;++i) {
            const int target=1+(i*7919)%(netCount-1);
            const auto name=QString("F014_NET_%1").arg(target,6,10,QChar('0'));
            const int mode=i%4;
            searchMode->setCurrentIndex(searchMode->findData(mode==0 || mode==3?"exact":"partial"));
            searchText->setText(mode==0?name:mode==1?"F014_NET_":mode==2?name.mid(5):"absent-F014");
            qint64 elapsed=0;
            if(!timedSearch(search,elapsed)) {
                qWarning().noquote()<<"F014 warm search failed"<<netCount<<i<<elapsed<<status->text();
                return 1;
            }
            times.append(elapsed);
            const auto page=QJsonDocument::fromJson(raw->toPlainText().toUtf8()).array();
            const int expected=mode==3?0:mode==1?netCount-1:1;
            const int size=page.size();
            if(size>128 || (expected==0?size!=0:size<=0) ||
               !status->text().contains(QString("of %1 stored names").arg(expected)))return 1;
            if(mode==1 && size!=qMin(128,expected))return 1;
            if((mode==0 || mode==2) && size!=1)return 1;
            for(int j=0;j<size;++j) {
                const int number=mode==1?j+1:target;
                const auto row=page.at(j).toObject();
                const auto ref=row.value("reference").toObject();
                if(row.value("name").toString()!=QString("F014_NET_%1").arg(number,6,10,QChar('0')) ||
                   ref.value("category")!="nets" ||
                   ref.value("id").toObject().value("kind")!="Net" ||
                   ref.value("id").toObject().value("source_object").toString()!=
                       QString("f014-net-%1").arg(number,6,10,QChar('0')))return 1;
            }
            if(mode==1 && i==1) {
                if(!nextSearch->isEnabled() || !timedSearch(nextSearch,elapsed))return 1;
                const auto nextPage=QJsonDocument::fromJson(raw->toPlainText().toUtf8()).array();
                if(nextPage.isEmpty() || nextPage.at(0).toObject().value("name").toString()!=
                    QString("F014_NET_%1").arg(size+1,6,10,QChar('0')))return 1;
            }
        }
        std::sort(times.begin(),times.end());
        if(times.size()!=100 || times.at(94)>500 || times.back()>1000 ||
           maxGap>100 || maxBytes<=0 || maxBytes>=60000 ||
           maxWorker>1073741824LL || maxQt>1073741824LL)return 1;
        clearSearch->click();
        if(!raw->toPlainText().isEmpty())return 1;
        QFile f(file);
        if(!f.open(QIODevice::ReadOnly))return 1;
        QCryptographicHash hash(QCryptographicHash::Sha256);
        if(!hash.addData(&f) || hash.result()!=digestBefore)return 1;
        f.close();
        QJsonArray samples;
        for(const auto time:times)samples.append(time);
        const QJsonObject row{{"net_count",netCount},{"samples",100},{"warm_ms",samples},
            {"p95_ms",times.at(94)},{"maximum_ms",times.back()},{"max_timer_gap_ms",maxGap},
            {"max_response_bytes",maxBytes},{"worker_sampled_rss_bytes",maxWorker},
            {"qt_peak_or_sampled_rss_bytes",maxQt},{"same_worker",true},{"exact_oracle",true},
            {"unchanged_sha",true},{"cold_open_ms",cold},{"cold_open_timer_gap_ms",coldGap}};
        f014Search.append(row);
        qInfo().noquote()<<"F014 distinct-Net search receipt"<<QJsonDocument(row).toJson(QJsonDocument::Compact);
        if(netCount==1000) {
            auto *cancel=panel->findChild<QPushButton *>("f012InspectionCancel");
            auto *fields=panel->findChild<QTreeWidget *>("f012InspectionFields");
            if(!cancel || !fields)return 1;
            const auto until=[&](const std::function<bool()> &condition,int limit=12000) {
                if(condition())return true;
                QEventLoop loop;QTimer poll;QElapsedTimer clock;clock.start();poll.setInterval(5);
                QObject::connect(&poll,&QTimer::timeout,&loop,[&]{
                    if(condition() || clock.elapsed()>=limit)loop.quit();
                });
                poll.start();loop.exec();poll.stop();return condition();
            };
            auto *backToSearch=panel->findChild<QPushButton *>("f021BackToNetSearch");
            if(!backToSearch)return 1;
            searchText->setText("F014_NET_");searchMode->setCurrentIndex(searchMode->findData("partial"));
            search->click();
            if(!until([&]{return query->isEnabled();}) || !nextSearch->isEnabled())return 1;
            nextSearch->click();
            if(!until([&]{return query->isEnabled();}) || fields->topLevelItemCount()<2)return 1;
            const auto secondPage=raw->toPlainText();
            auto *secondRow=fields->topLevelItem(1);
            const auto secondRef=secondRow->data(0,Qt::UserRole).value<QJsonObject>();
            fields->itemDoubleClicked(secondRow,0);
            if(!until([&]{return query->isEnabled();}) || !backToSearch->isEnabled())return 1;
            // Unsubmitted edits must not replace the saved search.
            searchText->setText("other");searchMode->setCurrentIndex(searchMode->findData("exact"));
            backToSearch->click();
            if(!until([&]{return query->isEnabled();}) || backToSearch->isEnabled() ||
               raw->toPlainText()!=secondPage || !fields->currentItem() ||
               fields->currentItem()->data(0,Qt::UserRole).value<QJsonObject>()!=secondRef ||
               searchText->text()!="F014_NET_" || searchMode->currentData()!="partial" ||
               inspector->inspectionWorkerPidForTest()!=pid)return 1;
            f021Return["nonzero_offset_and_search_edits"]=true;
            fields->itemDoubleClicked(fields->currentItem(),0);
            if(!until([&]{return query->isEnabled();}) || !backToSearch->isEnabled())return 1;
            backToSearch->click();
            searchText->setText("absent-F021");search->click();
            if(!until([&]{return query->isEnabled();}) || backToSearch->isEnabled() ||
               !status->text().startsWith("Net Search /") || fields->topLevelItemCount()!=0 ||
               inspector->inspectionWorkerPidForTest()!=pid)return 1;
            f021Return["superseded_return"]=true;
            const auto empty=[&]{return raw->toPlainText().isEmpty() && fields->topLevelItemCount()==0;};
            const auto retry=[&]{
                searchText->setText("F014_NET_000001");
                searchMode->setCurrentIndex(searchMode->findData("exact"));
                search->click();
                if(!until([&]{return query->isEnabled();}))return false;
                const auto page=QJsonDocument::fromJson(raw->toPlainText().toUtf8()).array();
                return status->text().startsWith("Net Search /") && page.size()==1 &&
                    page.at(0).toObject().value("name")=="F014_NET_000001";
            };
            const auto pause=[&](const QString &tag) {
                const auto marker=dir.filePath("f014-"+tag+".signal");
                QFile::remove(marker);
                qputenv("BOARDSI_F012_QUAL_MODE","pause-before-inspect");
                qputenv("BOARDSI_F012_QUAL_MARKER",QFile::encodeName(marker));
                searchText->setText("F014_NET_");search->click();
                const bool ok=until([&]{return QFileInfo::exists(marker);},5000) &&
                    cancel->isEnabled() && empty();
                qunsetenv("BOARDSI_F012_QUAL_MODE");
                qunsetenv("BOARDSI_F012_QUAL_MARKER");
                return ok;
            };
            if(!pause("cancel"))return 1;
            cancel->click();
            if(!until([&]{return query->isEnabled();}) || !empty() ||
               !status->text().startsWith("CANCELLED") || !retry())return 1;
            f014Lifecycle["cancel"]=true;
            inspector->setInspectionTimeoutForTest(2500);
            if(!pause("timeout") || !until([&]{return query->isEnabled();},6000) ||
               !status->text().contains("inspection timeout") || !empty())return 1;
            inspector->setInspectionTimeoutForTest(60000);
            if(!retry())return 1;
            f014Lifecycle["timeout"]=true;
            if(!pause("crash"))return 1;
            inspector->killInspectionWorkerForTest();
            if(!until([&]{return query->isEnabled();}) || !empty() ||
               !status->text().startsWith("FAILED") || !retry())return 1;
            f014Lifecycle["crash"]=true;
            if(!pause("close"))return 1;
            panel->forget();
            if(!until([&]{return inspector->inspectionIdleForTest();}) || !empty() ||
               panel->hasLoaded() || search->isEnabled())return 1;
            cold=0;coldGap=0;
            if(!window.openNativeCandidate(file) || !finish(cold,coldGap))return 1;
            if(!toggle->isChecked())toggle->click();
            if(!retry())return 1;
            f014Lifecycle["close_reopen"]=true;
            QFile check(file);
            if(!check.open(QIODevice::ReadOnly))return 1;
            QCryptographicHash checked(QCryptographicHash::Sha256);
            if(!checked.addData(&check) || checked.result()!=digestBefore)return 1;
            f014Lifecycle["unchanged_sha"]=true;
        }
    }
    // Separate synthetic duplicate-name, nonmember and multi-primitive oracle,
    // plus actual paused/crashed Worker and document lifecycle for Highlight.
    {
        panel->forget();
        const auto file=dir.filePath("f015-duplicates.bsi");
        QProcess seed;
        auto env=QProcessEnvironment::systemEnvironment();
        env.remove("BOARDSI_ARTWORK_REQUEST");
        seed.setProcessEnvironment(env);
        seed.start(nativeBinary,{"f015-seed",file});
        if(!seed.waitForStarted(15000) || !seed.waitForFinished(120000) ||
           seed.exitStatus()!=QProcess::NormalExit || seed.exitCode()!=0)return 1;
        auto *fields=panel->findChild<QTreeWidget *>("f012InspectionFields");
        auto *highlight=panel->findChild<QPushButton *>("f015HighlightNet");
        auto *fitNet=panel->findChild<QPushButton *>("f015FitNet");
        auto *restoreNet=panel->findChild<QPushButton *>("f016RestoreNetView");
        auto *clearHighlight=panel->findChild<QPushButton *>("f015ClearHighlight");
        auto *highlightStatus=panel->findChild<QLabel *>("f015HighlightStatus");
        auto *cancel=panel->findChild<QPushButton *>("f012InspectionCancel");
        auto *layerSummary=panel->findChild<QTreeWidget *>("f017NetArtworkLayerSummary");
        auto *showLayer=panel->findChild<QPushButton *>("f018ShowSelectedLayer");
        auto *showAll=panel->findChild<QPushButton *>("f018ShowAllLayers");
        if(!showLayer || !showAll)return 1;
        const auto summaryRow=[&](const QString &name,int matched,int visible) {
            if(!layerSummary)return false;
            for(int row=0;row<layerSummary->topLevelItemCount();++row) {
                const auto *entry=layerSummary->topLevelItem(row);
                if(entry->text(0)==name)return entry->text(1)==QString::number(matched) &&
                    entry->text(2)==QString::number(visible) && entry->text(3)==QString::number(matched-visible);
            }
            return false;
        };
        const auto summaryState=[&](const QString &state) {
            return layerSummary && layerSummary->topLevelItemCount()==1 &&
                layerSummary->topLevelItem(0)->text(0)==state;
        };
        auto *nativeView=static_cast<F011NativeArtworkView *>(view);
        if(!layerSummary || !fields || !highlight || !fitNet || !restoreNet || !clearHighlight || !highlightStatus || !cancel)return 1;
        const auto until=[&](const std::function<bool()> &condition,int limit=12000) {
            if(condition())return true;
            QEventLoop loop;QTimer poll;QElapsedTimer clock;clock.start();poll.setInterval(5);
            QObject::connect(&poll,&QTimer::timeout,&loop,[&]{
                if(condition() || clock.elapsed()>=limit)loop.quit();
            });
            poll.start();loop.exec();poll.stop();return condition();
        };
        const auto digestOf=[&](){
            QFile f(file);
            if(!f.open(QIODevice::ReadOnly))return QByteArray();
            QCryptographicHash h(QCryptographicHash::Sha256);
            if(!h.addData(&f))return QByteArray();
            return h.result();
        };
        const auto digest=digestOf();
        if(digest.size()!=32)return 1;
        const auto open=[&]{
            qint64 cold=0,gap=0;
            if(!window.openNativeCandidate(file) || !finish(cold,gap))return false;
            if(!toggle->isChecked())toggle->click();
            return view->isVisible() && view->scene()->items().size()==5 &&
                inspector->inspectionSessionReadyForTest();
        };
        const auto findNet=[&](const QString &suffix) {
            for(int i=0;i<fields->topLevelItemCount();++i) {
                auto *item=fields->topLevelItem(i);
                const auto ref=item->data(0,Qt::UserRole).value<QJsonObject>();
                if(ref.value("id").toObject().value("source_object").toString()=="f015-net-"+suffix) {
                    fields->setCurrentItem(item);return highlight->isEnabled();
                }
            }
            return false;
        };
        const auto searchDup=[&]{
            searchMode->setCurrentIndex(searchMode->findData("exact"));
            searchText->setText("DUP");search->click();
            return until([&]{return query->isEnabled();}) &&
                status->text().startsWith("Net Search /") && fields->topLevelItemCount()==2;
        };
        const auto exact=[&](const QString &suffix,int n) {
            if(!fitNet->isEnabled() || nativeView->netHighlightForTest().size()!=n ||
               !highlightStatus->text().contains("f015-net-"+suffix))return false;
            for(auto *item:nativeView->netHighlightForTest()) {
                const auto ref=item->data(2).value<QJsonObject>();
                const auto id=ref.value("id").toObject();
                if(ref.value("category")!="traces" || id.value("kind")!="Trace" ||
                   id.value("source_index").toInt(-1)!=0 ||
                   id.value("source_object")!="f015-trace-"+suffix)return false;
            }
            return highlightStatus->text().contains("Stored members 1 / rendered objects 1");
        };
        const auto retry=[&]{
            if(!searchDup() || !findNet("a"))return false;
            highlight->click();
            return until([&]{return fitNet->isEnabled() && nativeView->netHighlightPaintedForTest();}) &&
                exact("a",2);
        };
        if(!open() || !retry() || restoreNet->isEnabled() ||
           !summaryRow("Layer: F.Cu",2,2) || !summaryRow("Layer: B.Cu",0,0) ||
           !summaryRow("Total",2,2))return 1;
        // Exercise both selectionChanged (hidden item) and the explicit
        // picking synchronization (still-visible item) during navigation.
        const auto selectSceneTrace=[&](const QString &source) {
            view->scene()->clearSelection();
            for(auto *item:view->scene()->items()) {
                const auto ref=item->data(2).value<QJsonObject>();
                if(ref.value("id").toObject().value("source_object")==source &&
                   item->isVisible() && item->flags().testFlag(QGraphicsItem::ItemIsSelectable)) {
                    item->setSelected(true);
                    return item->isSelected() && until([&]{return query->isEnabled();});
                }
            }
            return false;
        };
        for(const auto &source:QStringList{"f015-trace-a","f015-trace-b"}) {
            if(!selectSceneTrace(source) || !retry() ||
               view->scene()->selectedItems().size()!=1)return 1;
            const auto selectedRef=fields->currentItem()->data(0,Qt::UserRole);
            const auto pid=inspector->inspectionWorkerPidForTest();
            QTreeWidgetItem *backRow=nullptr;
            for(int i=0;i<layerSummary->topLevelItemCount();++i)
                if(layerSummary->topLevelItem(i)->data(0,Qt::UserRole).toString()=="B.Cu")
                    backRow=layerSummary->topLevelItem(i);
            if(!backRow)return 1;
            layerSummary->setCurrentItem(backRow);
            if(!showLayer->isEnabled())return 1;
            showLayer->click();
            if(filter->currentText()!="B.Cu" || !showAll->isEnabled() ||
               !summaryRow("Total",2,0) || !fields->currentItem() ||
               fields->currentItem()->data(0,Qt::UserRole)!=selectedRef ||
               inspector->inspectionWorkerPidForTest()!=pid ||
               view->scene()->selectedItems().size()!=(source.endsWith("-b")?1:0))return 1;
            showAll->click();
            if(filter->currentIndex()!=0 || !exact("a",2) || !showAll->isEnabled() ||
               !fields->currentItem() || fields->currentItem()->data(0,Qt::UserRole)!=selectedRef ||
               inspector->inspectionWorkerPidForTest()!=pid)return 1;
        }
        view->scene()->clearSelection();
        if(!until([&]{return query->isEnabled();}) || !retry())return 1;
        f018LayerNavigation["existing_scene_selection"]=true;
        auto *invalidItem=nativeView->netHighlightForTest().first();
        const auto validLayer=invalidItem->data(0);
        invalidItem->setData(0,QString("F017-invalid-layer"));
        filter->setCurrentIndex(filter->findText("B.Cu"));
        if(!summaryState("ERROR / invalid Artwork layer reference") ||
           showLayer->isEnabled() || showAll->isEnabled())return 1;
        f018LayerNavigation["invalid_layer"]=true;
        invalidItem->setData(0,validLayer);
        filter->setCurrentIndex(0);
        if(!summaryRow("Total",2,2))return 1;
        f017LayerSummary["invalid_layer_fail_closed"]=true;
        const auto beforeView=QTransform::fromScale(240.0,240.0);
        view->setTransform(beforeView);
        view->centerOn(view->sceneRect().center()+QPointF(0.1,0.3));
        const auto centerPixel=view->viewport()->rect().center();
        const auto beforeCenter=view->mapToScene(centerPixel);
        const auto backLayer=filter->findText("B.Cu");
        if(backLayer<=0)return 1;
        filter->setCurrentIndex(backLayer);
        fitNet->click();
        if(restoreNet->isEnabled() || view->transform()!=beforeView ||
           !highlightStatus->text().contains("No visible stored Net Artwork"))return 1;
        if(!summaryRow("Total",2,0) || layerSummary->topLevelItemCount()!=5 ||
           layerSummary->topLevelItem(4)->text(0)!="All matched Artwork hidden")return 1;
        f016ViewRestore["failed_fit_no_checkpoint"]=true;
        filter->setCurrentIndex(0);
        fitNet->click();
        if(!restoreNet->isEnabled() || view->transform()==beforeView)return 1;
        view->scale(2.0,2.0);
        fitNet->click(); // Keep the original checkpoint, not the intermediate zoom.
        restoreNet->click();
        const auto centerError=view->mapFromScene(beforeCenter)-centerPixel;
        if(restoreNet->isEnabled() || view->transform()!=beforeView ||
           qAbs(centerError.x())>2 || qAbs(centerError.y())>2 || !exact("a",2)) {
            qWarning().noquote()<<"F016 pre-fit view restoration"<<centerError<<view->transform();
            return 1;
        }
        if(!summaryRow("Total",2,2))return 1;
        f017LayerSummary["fit_restore_invariant"]=true;
        f016ViewRestore["first_fit_restores_zoom_and_center_once"]=true;
        fitNet->click();
        if(!restoreNet->isEnabled() || !findNet("b") || fitNet->isEnabled() ||
           restoreNet->isEnabled() || !nativeView->netHighlightForTest().isEmpty())return 1;
        if(!summaryState("No Highlight"))return 1;
        if(showLayer->isEnabled() || showAll->isEnabled())return 1;
        f018LayerNavigation["net_switch"]=true;
        f016ViewRestore["net_switch_discards_checkpoint"]=true;
        // Switching Nets must not silently pan. Fit the entire board so
        // the next paint assertion observes B rather than inspecting an
        // offscreen highlight while the viewport is still zoomed to A.
        fit->click();
        highlight->click();
        if(!until([&]{return fitNet->isEnabled() && nativeView->netHighlightPaintedForTest();}) ||
           !exact("b",1)) {
            qWarning().noquote()<<"F016 Net B highlight after Fit to View"<<highlightStatus->text();
            return 1;
        }
        if(!summaryRow("Layer: B.Cu",1,1) || !summaryRow("Layer: F.Cu",0,0) ||
           !summaryRow("Total",1,1))return 1;
        f017LayerSummary["duplicate_and_multi_primitive"]=true;
        fitNet->click();
        if(!restoreNet->isEnabled())return 1;
        clearHighlight->click();
        if(!summaryState("No Highlight"))return 1;
        if(restoreNet->isEnabled() || !findNet("a"))return 1;
        f016ViewRestore["clear_discards_checkpoint"]=true;
        fit->click(); // Restore the full board for the existing F015 paint checks.
        highlight->click();
        if(!findNet("b"))return 1;
        highlight->click();
        if(!until([&]{return fitNet->isEnabled() && nativeView->netHighlightPaintedForTest();}) ||
           !exact("b",1))return 1;
        f015Lifecycle["duplicate_latest_nonmember_multi_primitive"]=true;
        // A in flight -> queue B -> select A without another Highlight.
        // No nested event processing between clicks: the old response cannot
        // drain until the final selection has already invalidated queued B.
        clearHighlight->click();
        if(!findNet("a"))return 1;
        highlight->click();
        if(!findNet("b"))return 1;
        highlight->click();
        if(!findNet("a"))return 1;
        if(!until([&]{return query->isEnabled();}) ||
           !nativeView->netHighlightForTest().isEmpty() || fitNet->isEnabled() ||
           !highlightStatus->text().isEmpty()) {
            qWarning().noquote()<<"F015 stale queued target after A/B/A"<<highlightStatus->text();return 1;
        }
        // A cleared search-row selection must also suppress an in-flight reply.
        highlight->click();
        fields->setCurrentItem(nullptr);
        if(!until([&]{return query->isEnabled();}) ||
           !nativeView->netHighlightForTest().isEmpty() || fitNet->isEnabled())return 1;
        if(!retry())return 1;
        f015Lifecycle["queued_selection_invalidation"]=true;
        // F027: actual controls, no event pumping between request and ABA edits.
        if(!fields->currentItem())return 1;
        const auto f027Pid=inspector->inspectionWorkerPidForTest();
        const auto f027Page=raw->toPlainText();
        const auto f027Ref=fields->currentItem()->data(0,Qt::UserRole).value<QJsonObject>();
        const auto f027Committed=nativeView->netHighlightForTest();
        fitNet->click();
        if(!restoreNet->isEnabled())return 1;
        const auto f027Transform=view->transform();
        searchText->setText("absent-F027");
        if(fitNet->isEnabled() || nativeView->netHighlightForTest()!=f027Committed)return 1;
        searchText->setText("DUP");
        if(!exact("a",2) || !restoreNet->isEnabled() || view->transform()!=f027Transform ||
           nativeView->netHighlightForTest()!=f027Committed || !summaryRow("Total",2,2))return 1;
        restoreNet->click();
        f027State["committed_state_preserved"]=true;
        const auto f027Rejected=[&]{
            return until([&]{return query->isEnabled();}) &&
                !inspector->highlightInFlightForTest() && !inspector->highlightPendingForTest() &&
                panel->highlightStagedCountForTest()==0 && panel->highlightAcceptedCountForTest()==0 &&
                panel->highlightMatchedCountForTest()==0 && nativeView->netHighlightForTest().isEmpty() &&
                !fitNet->isEnabled() && !restoreNet->isEnabled() && summaryState("No Highlight") &&
                raw->toPlainText()==f027Page && fields->currentItem() &&
                fields->currentItem()->data(0,Qt::UserRole).value<QJsonObject>()==f027Ref &&
                inspector->inspectionWorkerPidForTest()==f027Pid;
        };
        clearHighlight->click();highlight->click();
        if(!inspector->highlightInFlightForTest())return 1;
        searchText->setText("absent-F027");searchText->setText("DUP");
        if(!f027Rejected()){qWarning()<<"F027 text ABA";return 1;}
        f027State["highlight_text_aba"]=true;
        highlight->click();
        if(!inspector->highlightInFlightForTest())return 1;
        searchMode->setCurrentIndex(searchMode->findData("partial"));
        searchMode->setCurrentIndex(searchMode->findData("exact"));
        if(!f027Rejected()){qWarning()<<"F027 mode ABA";return 1;}
        f027State["highlight_mode_aba"]=true;
        highlight->click();highlight->click();
        if(!inspector->highlightInFlightForTest() || !inspector->highlightPendingForTest())return 1;
        searchText->setText("absent-F027");searchText->setText("DUP");
        if(!f027Rejected()){qWarning()<<"F027 pending ABA";return 1;}
        f027State["pending_highlight_aba"]=true;
        highlight->click();
        if(!until([&]{return fitNet->isEnabled() && nativeView->netHighlightPaintedForTest();}) ||
           !exact("a",2) || inspector->inspectionWorkerPidForTest()!=f027Pid)return 1;
        QJsonArray actualRefs;
        for(auto *item:nativeView->netHighlightForTest())actualRefs.append(item->data(2).value<QJsonObject>());
        f027Evidence["fresh"]=QJsonObject{{"net",f027Ref},{"members",actualRefs},
            {"same_worker",true},{"matched",double(panel->highlightMatchedCountForTest())}};
        f027State["fresh_highlight"]=true;
        clearHighlight->click();highlight->click();
        if(!inspector->highlightInFlightForTest())return 1;
        searchText->setText(searchText->text());searchMode->setCurrentIndex(searchMode->currentIndex());
        if(!until([&]{return fitNet->isEnabled() && nativeView->netHighlightPaintedForTest();}) ||
           !exact("a",2) || inspector->inspectionWorkerPidForTest()!=f027Pid)return 1;
        f027State["same_value_no_invalidation"]=true;
        // F028: Clear Highlight drains the real reply; Inspector Cancel
        // intentionally retains its existing hard session cancellation.
        const auto f028Counts=[&](int frames,int commits) {
            return QJsonObject{{"frames",inspector->highlightFramesForTest()-frames},
                {"commits",inspector->highlightCommitsForTest()-commits},
                {"staged_after",double(panel->highlightStagedCountForTest())},
                {"committed_after",double(panel->highlightAcceptedCountForTest())},
                {"matched_after",double(panel->highlightMatchedCountForTest())},
                {"same_worker",inspector->inspectionWorkerPidForTest()==f027Pid},
                {"unchanged_sha",digestOf()==digest}};
        };
        int f028Frames=inspector->highlightFramesForTest(),f028Commits=inspector->highlightCommitsForTest();
        highlight->click();if(!inspector->highlightInFlightForTest())return 1;
        clearHighlight->click();
        if(!f027Rejected() || inspector->highlightFramesForTest()-f028Frames!=1 ||
           inspector->highlightCommitsForTest()!=f028Commits || digestOf()!=digest)return 1;
        f028Evidence["cancel"]=f028Counts(f028Frames,f028Commits);
        f028State["valid_cancel_discard"]=true;
        f028Frames=inspector->highlightFramesForTest();f028Commits=inspector->highlightCommitsForTest();
        highlight->click();highlight->click();
        if(!inspector->highlightInFlightForTest() || !inspector->highlightPendingForTest())return 1;
        if(!until([&]{return fitNet->isEnabled() && nativeView->netHighlightPaintedForTest();}) ||
           !exact("a",2) || inspector->highlightFramesForTest()-f028Frames!=2 ||
           inspector->highlightCommitsForTest()-f028Commits!=1 ||
           inspector->inspectionWorkerPidForTest()!=f027Pid || digestOf()!=digest)return 1;
        auto latest=f028Counts(f028Frames,f028Commits);
        latest["net"]=fields->currentItem()->data(0,Qt::UserRole).value<QJsonObject>();
        QJsonArray latestMembers;
        for(auto *item:nativeView->netHighlightForTest())latestMembers.append(item->data(2).value<QJsonObject>());
        latest["members"]=latestMembers;
        f028Evidence["supersession"]=latest;
        f028State["valid_supersession_latest_only"]=true;
        // Queue a replacement, then damage the cancelled frame. It must not
        // dispatch the pending Highlight in the invalidated session.
        f028Frames=inspector->highlightFramesForTest();f028Commits=inspector->highlightCommitsForTest();
        highlight->click();highlight->click();
        if(!inspector->highlightInFlightForTest() || !inspector->highlightPendingForTest())return 1;
        inspector->setCancelledHighlightFaultForTest(1);
        if(!until([&]{return inspector->inspectionIdleForTest();}) ||
           status->text()!="FAILED / Net highlight compact receipt" ||
           inspector->inspectionSessionReadyForTest() || inspector->highlightInFlightForTest() ||
           inspector->highlightPendingForTest() || inspector->highlightFramesForTest()-f028Frames!=1 ||
           inspector->highlightCommitsForTest()!=f028Commits || !summaryState("SESSION INVALIDATED") ||
           !nativeView->netHighlightForTest().isEmpty() || fitNet->isEnabled() ||
           panel->highlightStagedCountForTest()!=0 || panel->highlightAcceptedCountForTest()!=0 ||
           panel->highlightMatchedCountForTest()!=0 || digestOf()!=digest)return 1;
        auto badTuple=f028Counts(f028Frames,f028Commits);
        badTuple["reason"]=status->text();badTuple["session_ready"]=inspector->inspectionSessionReadyForTest();
        badTuple["pending"]=inspector->highlightPendingForTest();
        f028Evidence["tuple"]=badTuple;
        f028State["invalid_cancelled_tuple_fail_closed"]=true;
        if(!retry())return 1;
        const auto pause=[&](const QString &tag) {
            if(!findNet("a"))return false;
            const auto marker=dir.filePath("f015-"+tag+".signal");
            QFile::remove(marker);
            qputenv("BOARDSI_F012_QUAL_MODE","pause-before-inspect");
            qputenv("BOARDSI_F012_QUAL_MARKER",QFile::encodeName(marker));
            highlight->click();
            const bool ok=until([&]{return QFileInfo::exists(marker);},5000) &&
                cancel->isEnabled() && nativeView->netHighlightForTest().isEmpty();
            qunsetenv("BOARDSI_F012_QUAL_MODE");
            qunsetenv("BOARDSI_F012_QUAL_MARKER");
            return ok;
        };
        const auto empty=[&]{return nativeView->netHighlightForTest().isEmpty() && !fitNet->isEnabled()
            && !showLayer->isEnabled() && !showAll->isEnabled();};
        if(!pause("cancel"))return 1;
        cancel->click();
        if(!until([&]{return query->isEnabled();}) || !empty() ||
           !status->text().startsWith("CANCELLED") || !summaryState("No Highlight") || !retry())return 1;
        f015Lifecycle["cancel"]=true;
        inspector->setInspectionTimeoutForTest(2500);
        if(!pause("timeout") || !until([&]{return query->isEnabled();},6000) ||
           !empty() || !status->text().contains("inspection timeout") ||
           !summaryState("SESSION INVALIDATED"))return 1;
        inspector->setInspectionTimeoutForTest(60000);
        if(!retry())return 1;
        f015Lifecycle["timeout"]=true;
        if(!pause("crash"))return 1;
        inspector->killInspectionWorkerForTest();
        if(!until([&]{return query->isEnabled();}) || !empty() ||
           !status->text().startsWith("FAILED") || !summaryState("SESSION INVALIDATED") || !retry())return 1;
        f015Lifecycle["crash"]=true;
        if(!pause("close"))return 1;
        panel->forget();
        if(!until([&]{return inspector->inspectionIdleForTest();}) || !empty() ||
           panel->hasLoaded() || !open() || !retry())return 1;
        f015Lifecycle["close_reopen"]=true;
        fitNet->click();
        if(!restoreNet->isEnabled())return 1;
        panel->forget();
        if(restoreNet->isEnabled() || !until([&]{return inspector->inspectionIdleForTest();}) ||
           !summaryState("No Highlight") || !open() || !retry() ||
           restoreNet->isEnabled() || !summaryRow("Total",2,2) || digestOf()!=digest)return 1;
        f018LayerNavigation["lifecycle_and_sha"]=true;
        f017LayerSummary["lifecycle_and_sha"]=true;
        f016ViewRestore["close_reopen_discards_checkpoint_and_preserves_sha"]=true;
        f015Lifecycle["unchanged_sha"]=true;
        f027State["lifecycle_and_sha"]=digestOf()==digest &&
            f027Evidence.value("multibatch").toObject().value("unchanged_sha").toBool();
        // A same-content file replacement is still a different file identity.
        // Windows holds an actual deny-write/delete handle; Unix must reject
        // the replacement and clear the already published highlight.
        const auto displaced=dir.filePath("f015-displaced.bsi");
#ifdef Q_OS_WIN
        if(QFile::rename(file,displaced) || digestOf()!=digest || !exact("a",2)) {
            qWarning().noquote()<<"F015 Windows read guard did not preserve snapshot";return 1;
        }
        f015Lifecycle["file_replacement"]="DENIED_BY_READ_GUARD";
#else
        if(!QFile::rename(file,displaced) || !QFile::copy(displaced,file) || digestOf()!=digest ||
           !until([&]{return !search->isEnabled() && empty();})) {
            qWarning().noquote()<<"F015 file replacement did not invalidate Highlight"<<status->text();return 1;
        }
        panel->forget();
        if(!until([&]{return inspector->inspectionIdleForTest();}) || !open() || !retry())return 1;
        f015Lifecycle["file_replacement"]="INVALIDATED_ON_REPLACE";
#endif
        // F020 uses the actual duplicate-name Net fixture: A has two
        // primitives for one reference (ambiguous for this narrow action);
        // B has one. Never infer a target from the identical Net label.
        auto *reveal=panel->findChild<QPushButton *>("f020ShowMemberLayer");
        if(!reveal)return 1;
        const auto memberFor=[&](const QString &suffix,const QString &hiddenBy) {
            {const QSignalBlocker block(view->scene());view->scene()->clearSelection();}
            const int layer=filter->findText(hiddenBy);
            if(layer<1)return false;
            filter->setCurrentIndex(layer);
            if(!searchDup() || !findNet(suffix))return false;
            fields->itemDoubleClicked(fields->currentItem(),0);
            if(!until([&]{return query->isEnabled();}) || fields->topLevelItemCount()!=1)return false;
            fields->setCurrentItem(fields->topLevelItem(0));
            return fields->currentItem()->data(0,Qt::UserRole).value<QJsonObject>()
                .value("id").toObject().value("source_object")=="f015-trace-"+suffix;
        };
        if(!memberFor("a","B.Cu") || reveal->isEnabled() ||
           filter->currentText()!="B.Cu" || !view->scene()->selectedItems().isEmpty())return 1;
        if(!memberFor("b","F.Cu") || !reveal->isEnabled())return 1;
        const auto member=fields->currentItem()->data(0,Qt::UserRole).value<QJsonObject>();
        reveal->click();
        if(filter->currentText()!="B.Cu" || reveal->isEnabled() ||
           view->scene()->selectedItems().size()!=1 ||
           view->scene()->selectedItems().front()->data(2).value<QJsonObject>()!=member)return 1;
        f020MemberReveal["duplicate_net_and_ambiguous_primitive"]=true;
        auto *backToSearch=panel->findChild<QPushButton *>("f021BackToNetSearch");
        if(!backToSearch || !backToSearch->isEnabled())return 1;
        const auto duplicatePid=inspector->inspectionWorkerPidForTest();
        const auto duplicateSelection=view->scene()->selectedItems();
        backToSearch->click();
        if(!until([&]{return query->isEnabled();}) || backToSearch->isEnabled() ||
           fields->topLevelItemCount()!=2 || !fields->currentItem() ||
           fields->currentItem()->data(0,Qt::UserRole).value<QJsonObject>()
               .value("id").toObject().value("source_object")!="f015-net-b" ||
           inspector->inspectionWorkerPidForTest()!=duplicatePid ||
           view->scene()->selectedItems()!=duplicateSelection || filter->currentText()!="B.Cu")return 1;
        f021Return["duplicate_exact_identity"]=true;
        // Every new query invalidates the published member before its
        // response. Reuse the real Worker fault mechanism, not mock events.
        const auto pauseMember=[&](const QString &tag) {
            if(!memberFor("b","F.Cu") || !reveal->isEnabled() || !backToSearch->isEnabled())return false;
            const auto marker=dir.filePath("f020-"+tag+".signal");
            QFile::remove(marker);
            qputenv("BOARDSI_F012_QUAL_MODE","pause-before-inspect");
            qputenv("BOARDSI_F012_QUAL_MARKER",QFile::encodeName(marker));
            query->click();
            const bool ok=until([&]{return QFileInfo::exists(marker);},5000) &&
                cancel->isEnabled() && !reveal->isEnabled() && !backToSearch->isEnabled();
            qunsetenv("BOARDSI_F012_QUAL_MODE");qunsetenv("BOARDSI_F012_QUAL_MARKER");
            return ok;
        };
        if(!pauseMember("cancel"))return 1;
        cancel->click();
        if(!until([&]{return query->isEnabled();}) || reveal->isEnabled() ||
           !status->text().startsWith("CANCELLED"))return 1;
        inspector->setInspectionTimeoutForTest(2500);
        if(!pauseMember("timeout") || !until([&]{return query->isEnabled();},6000) ||
           reveal->isEnabled() || !status->text().contains("inspection timeout"))return 1;
        inspector->setInspectionTimeoutForTest(60000);
        if(!pauseMember("crash"))return 1;
        inspector->killInspectionWorkerForTest();
        if(!until([&]{return query->isEnabled();}) || reveal->isEnabled() ||
           !status->text().startsWith("FAILED"))return 1;
        if(!memberFor("b","F.Cu") || !reveal->isEnabled())return 1;
        toggle->click();
        if(reveal->isEnabled())return 1;
        toggle->click();
        if(reveal->isEnabled() || !memberFor("b","F.Cu") || !reveal->isEnabled())return 1;
        panel->forget();
        if(reveal->isEnabled() || !until([&]{return inspector->inspectionIdleForTest();}) ||
           !open() || reveal->isEnabled() || !memberFor("b","F.Cu") || !reveal->isEnabled() ||
           digestOf()!=digest)return 1;
        f020MemberReveal["cancel_timeout_crash_close_reopen"]=true;
        if(!backToSearch->isEnabled())return 1;
        toggle->click();
        if(backToSearch->isEnabled())return 1;
        toggle->click();
        if(backToSearch->isEnabled() || !memberFor("b","F.Cu") || !backToSearch->isEnabled())return 1;
        panel->forget();
        if(backToSearch->isEnabled() || !until([&]{return inspector->inspectionIdleForTest();}) ||
           !open() || backToSearch->isEnabled() || digestOf()!=digest)return 1;
        f021Return["lifecycle_and_sha"]=true;
        auto *backToMembers=panel->findChild<QPushButton *>("f022BackToNetMembers");
        if(!backToMembers || backToMembers->isEnabled())return 1;
        const auto enterDetail=[&](const QString &suffix,const QString &hiddenBy) {
            if(!memberFor(suffix,hiddenBy) || backToMembers->isEnabled())return false;
            const auto ref=fields->currentItem()->data(0,Qt::UserRole).value<QJsonObject>();
            fields->itemDoubleClicked(fields->currentItem(),0);
            if(!until([&]{return query->isEnabled();}) || !backToMembers->isEnabled() ||
               backToSearch->isEnabled())return false;
            const auto detail=QJsonDocument::fromJson(raw->toPlainText().toUtf8()).array();
            return detail.size()==1 && detail.at(0).toObject().value("meta").toObject().value("id")==ref.value("id");
        };
        for(const auto &suffix:QStringList{"a","b"}) {
            if(!memberFor(suffix,suffix=="a"?"B.Cu":"F.Cu"))return 1;
            auto *row=fields->currentItem();
            const auto ref=row->data(0,Qt::UserRole).value<QJsonObject>();
            auto stale=ref;auto id=ref.value("id").toObject();
            id["source_object"]="unpublished-F022";stale["id"]=id;
            row->setData(0,Qt::UserRole,QVariant::fromValue(stale));
            const auto original=raw->toPlainText();
            fields->itemDoubleClicked(row,0);
            if(backToMembers->isEnabled() || raw->toPlainText()!=original || !backToSearch->isEnabled())return 1;
            row->setData(0,Qt::UserRole,QVariant::fromValue(ref));
            fields->itemDoubleClicked(row,0);
            if(!until([&]{return query->isEnabled();}) || !backToMembers->isEnabled())return 1;
            backToMembers->click();
            if(!until([&]{return query->isEnabled();}) || !backToSearch->isEnabled() ||
               !fields->currentItem() || fields->currentItem()->data(0,Qt::UserRole).value<QJsonObject>()!=ref ||
               raw->toPlainText()!=original || backToMembers->isEnabled())return 1;
            backToSearch->click();
            if(!until([&]{return query->isEnabled();}) || !fields->currentItem() ||
               fields->currentItem()->data(0,Qt::UserRole).value<QJsonObject>()
                   .value("id").toObject().value("source_object")!="f015-net-"+suffix)return 1;
        }
        f022Return["duplicate_net_exact_member_and_stale_rejected"]=true;
        if(!enterDetail("b","F.Cu"))return 1;
        backToMembers->click();cancel->click();
        if(!until([&]{return query->isEnabled();}) || backToMembers->isEnabled() ||
           backToSearch->isEnabled() || !status->text().startsWith("CANCELLED"))return 1;
        if(!enterDetail("b","F.Cu"))return 1;
        inspector->setInspectionTimeoutForTest(2500);
        inspector->holdPublicationForTest(true);
        backToMembers->click();
        const bool held=until([&]{return inspector->publishingForTest();},2000);
        const bool timedOut=held && until([&]{return query->isEnabled();},6000);
        inspector->holdPublicationForTest(false);
        inspector->setInspectionTimeoutForTest(60000);
        if(!timedOut || backToMembers->isEnabled() || backToSearch->isEnabled() ||
           !status->text().contains("inspection timeout") || !raw->toPlainText().isEmpty())return 1;
        if(!enterDetail("b","F.Cu"))return 1;
        inspector->killInspectionWorkerForTest();
        if(!until([&]{return !backToMembers->isEnabled() && status->text().startsWith("FAILED");}) ||
           backToSearch->isEnabled())return 1;
        if(!enterDetail("b","F.Cu"))return 1;
        toggle->click();
        if(backToMembers->isEnabled() || backToSearch->isEnabled())return 1;
        toggle->click();
        if(backToMembers->isEnabled() || !enterDetail("b","F.Cu"))return 1;
        panel->forget();
        if(backToMembers->isEnabled() || !until([&]{return inspector->inspectionIdleForTest();}) ||
           !open() || backToMembers->isEnabled() || backToSearch->isEnabled() || digestOf()!=digest)return 1;
        f022Return["cancel_timeout_crash_hide_close_reopen"]=true;
    }
    // F023 targeted actual Worker boundary and byte-budget cases.
    {
        auto *fields=panel->findChild<QTreeWidget *>("f012InspectionFields");
        auto *previous=panel->findChild<QPushButton *>("f023PreviousMemberPage");
        auto *nextPage=panel->findChild<QPushButton *>("f012InspectionNext");
        auto *range=panel->findChild<QLabel *>("f023MemberPageStatus");
        auto *f023Search=panel->findChild<QPushButton *>("f014NetSearch");
        auto *f030Clear=panel->findChild<QPushButton *>("f014NetClear");
        auto *f023SearchText=panel->findChild<QLineEdit *>("f014NetSearchText");
        auto *f023SearchMode=panel->findChild<QComboBox *>("f014NetSearchMode");
        auto *cancel=panel->findChild<QPushButton *>("f012InspectionCancel");
        if(!fields || !previous || !nextPage || !range || !f023Search || !f023SearchText || !f023SearchMode || !cancel || !f030Clear)return 1;
        const auto until=[&](const std::function<bool()> &done,int limit=60000) {
            QElapsedTimer clock;clock.start();QEventLoop loop;QTimer poll;poll.setInterval(5);
            QObject::connect(&poll,&QTimer::timeout,&loop,[&]{if(done() || clock.elapsed()>limit)loop.quit();});
            if(!done()){poll.start();loop.exec();poll.stop();}
            return done();
        };
        const auto idle=[&]{return until([&]{return query->isEnabled();});};
        const auto clearPage=[&]{return !previous->isEnabled() && !nextPage->isEnabled() && range->text().isEmpty() && raw->toPlainText().isEmpty();};
        for(const int fixture:{0,1,127,128,129,255,256,257,300}) {
            panel->forget();
            const bool budget=fixture==300;
            const auto file=dir.filePath(QString("f023-%1.bsi").arg(fixture));
            QProcess seed;
            auto env=QProcessEnvironment::systemEnvironment();env.remove("BOARDSI_ARTWORK_REQUEST");
            seed.setProcessEnvironment(env);
            seed.start(nativeBinary,{fixture==0?"f014-net-seed":budget?"f023-seed":"f011-seed",
                        file,QString::number(fixture==0?2:fixture)});
            if(!seed.waitForStarted(15000) || !seed.waitForFinished(120000) ||
               seed.exitStatus()!=QProcess::NormalExit || seed.exitCode()!=0)return 1;
            const auto digest=[&] {
                QFile f(file);QCryptographicHash hash(QCryptographicHash::Sha256);
                if(!f.open(QIODevice::ReadOnly) || !hash.addData(&f))return QByteArray();
                return hash.result();
            };
            const auto before=digest();
            qint64 ms=0,gap=0;
            if(before.size()!=32 || !window.openNativeCandidate(file) || !finish(ms,gap))return 1;
            if(!toggle->isChecked())toggle->click();
            const auto begin=[&]{
                f023SearchText->setText(fixture==0?"F014_NET_000001":"CLK");
                f023SearchMode->setCurrentIndex(f023SearchMode->findData("exact"));f023Search->click();
                if(!idle() || fields->topLevelItemCount()!=1)return false;
                fields->itemDoubleClicked(fields->topLevelItem(0),0);
                return idle() && status->text().startsWith("Native snapshot /");
            };
            if(!begin())return 1;
            const auto pid=inspector->inspectionWorkerPidForTest();
            QStringList ids;
            for(int i=0;i<fixture;++i)ids<<(budget?QString("f023-budget-%1-").arg(i,6,10,QChar('0'))+QString(460,QChar('x')):
                                                   QString("f011-synthetic-%1").arg(i));
            std::sort(ids.begin(),ids.end());
            const auto check=[&](int first) {
                const auto rows=QJsonDocument::fromJson(raw->toPlainText().toUtf8()).array();
                const int size=int(rows.size());
                if(first<0 || first>fixture || size>128 || size>fixture-first ||
                   (first<fixture && size==0) || (!budget && size!=qMin(128,fixture-first)) ||
                   offset->value()!=first || previous->isEnabled()!=(first>0) ||
                   nextPage->isEnabled()!=(first+size<fixture) ||
                   range->text()!=(size?QString("%1–%2 / %3").arg(first+1).arg(first+size).arg(fixture):
                                        QString("0 / %1").arg(fixture)))return false;
                for(int j=0;j<size;++j) {
                    const auto ref=rows.at(j).toObject().value("reference").toObject();
                    if(ref.value("index").toInt(-1)!=first+j ||
                       ref.value("category")!="traces" ||
                       ref.value("id").toObject().value("source_object")!=ids.at(first+j))return false;
                }
                return inspector->inspectionWorkerPidForTest()==pid && digest()==before;
            };
            QVector<int> starts,sizes;int first=0;
            while(true) {
                if(!check(first)) {qWarning()<<"F023 boundary"<<fixture<<first<<range->text();return 1;}
                starts.append(first);sizes.append(fields->topLevelItemCount());
                if(!nextPage->isEnabled())break;
                first+=fields->topLevelItemCount();nextPage->click();if(!idle())return 1;
            }
            if(budget && (sizes.front()>=128 || starts.size()<3))return 1;
            for(int i=int(starts.size())-2;i>=0;--i) {
                previous->click();if(!idle() || !check(starts.at(i)))return 1;
            }
            QJsonArray offsets,counts;
            for(int i=0;i<starts.size();++i){offsets.append(starts.at(i));counts.append(sizes.at(i));}
            if(fixture==257) {
                offset->setValue(137);
                if(!clearPage())return 1;
                query->click();if(!idle() || !check(137))return 1;
                previous->click();if(!idle() || !check(9))return 1;
                offset->setValue(fixture);query->click();
                if(!idle() || !check(fixture))return 1;
                f023Negative["manual_and_empty_end"]=true;
                if(!begin() || !nextPage->isEnabled())return 1;
                nextPage->click();if(!idle() || !previous->isEnabled())return 1;
                previous->click();f023SearchText->setText("absent-F023");f023Search->click();
                if(!idle() || range->text()!="0 / 0" || previous->isEnabled() ||
                   fields->topLevelItemCount()!=0 || inspector->inspectionWorkerPidForTest()!=pid)return 1;
                f023Negative["superseded"]=true;
                // F030: exercise a real second-page receipt before readyRead can drain it.
                for(int f030Case=0;f030Case<4;++f030Case) {
                    if(!begin() || !nextPage->isEnabled() || range->text()!="1–128 / 257")return 1;
                    const auto workerBefore=inspector->inspectionWorkerPidForTest();
                    const auto shaBefore=digest();
                    const int memberReceipts=inspector->memberReceiptsForTest();
                    const int memberPublications=inspector->memberPublicationsForTest();
                    const int searchReceipts=inspector->searchReceiptsForTest();
                    const int searchPublications=inspector->searchPublicationsForTest();
                    const int searchDispatches=inspector->searchDispatchesForTest();
                    if(workerBefore<=0 || shaBefore!=before)return 1;
                    nextPage->click();
                    if(query->isEnabled() || inspector->publishingForTest() ||
                       inspector->inspectionWorkerPidForTest()!=workerBefore || offset->value()!=128)return 1;
                    const bool replace=f030Case%2!=0, fault=f030Case>=2;
                    if(fault)inspector->setCancelledMemberTotalFaultForTest();
                    if(replace) {
                        f023SearchText->setText("absent-F030");f023Search->click();
                    } else f030Clear->click();
                    if(query->isEnabled() || inspector->publishingForTest() ||
                       inspector->searchPendingForTest()!=replace || !idle())return 1;
                    if(fault && !until([&]{return inspector->inspectionIdleForTest();}))return 1;
                    auto receipt=inspector->cancelledMemberReceiptForTest();
                    const int mr=inspector->memberReceiptsForTest()-memberReceipts;
                    const int mp=inspector->memberPublicationsForTest()-memberPublications;
                    const int sr=inspector->searchReceiptsForTest()-searchReceipts;
                    const int sp=inspector->searchPublicationsForTest()-searchPublications;
                    const int sd=inspector->searchDispatchesForTest()-searchDispatches;
                    const auto workerAfter=inspector->inspectionWorkerPidForTest();
                    const auto shaAfter=digest();
                    const bool same=workerAfter==workerBefore;
                    const bool ready=inspector->inspectionSessionReadyForTest();
                    const bool pending=inspector->searchPendingForTest();
                    const int publishedRows=fields->topLevelItemCount();
                    const int latest=(!fault && replace)?1:0;
                    const auto reason=status->text();
                    if(receipt.value("offset").toInt(-1)!=128 ||
                       receipt.value("expected_total").toInt(-1)!=257 ||
                       receipt.value("received_total").toInt(-1)!=(fault?258:257) ||
                       receipt.value("row_count").toInt(-1)!=128 ||
                       receipt.value("next").toInt(-1)!=256 || shaAfter!=before || pending ||
                       publishedRows!=0 || same==fault || ready==fault || (fault && workerAfter!=0) ||
                       mr!=1 || mp!=0 || sr!=latest || sp!=latest || sd!=latest) {
                        qWarning()<<"F030 receipt"<<f030Case<<receipt<<reason<<mr<<mp<<sr<<sp<<sd;return 1;
                    }
                    if(fault) {
                        if(!clearPage() || reason!="FAILED / inconsistent Net Member total")return 1;
                    } else if(replace) {
                        const auto parsed=QJsonDocument::fromJson(raw->toPlainText().toUtf8());
                        if(range->text()!="0 / 0" || offset->value()!=0 ||
                           previous->isEnabled() || nextPage->isEnabled() ||
                           !reason.startsWith("Net Search /") || !parsed.isArray() || !parsed.array().isEmpty())return 1;
                    } else if(!clearPage() || reason!="Inspection selection cleared")return 1;
                    receipt["member_receipts"]=mr;receipt["member_publications"]=mp;
                    receipt["search_receipts"]=sr;receipt["search_publications"]=sp;receipt["search_dispatches"]=sd;
                    receipt["worker_before"]=QString::number(workerBefore);receipt["worker_after"]=QString::number(workerAfter);
                    receipt["same_worker"]=same;receipt["session_ready"]=ready;receipt["pending"]=pending;
                    receipt["published_rows"]=publishedRows;receipt["range"]=range->text();receipt["reason"]=reason;
                    receipt["sha_before"]=QString::fromLatin1(shaBefore.toHex());
                    receipt["sha_after"]=QString::fromLatin1(shaAfter.toHex());receipt["unchanged_sha"]=shaAfter==shaBefore;
                    if(f030Case==1) {
                        if(!begin() || !check(0) || digest()!=before)return 1;
                        receipt["fresh_exact_member_oracle"]=true;
                    }
                    const QString key=f030Case==0?"valid_cancel":f030Case==1?"latest_submission":
                        f030Case==2?"cancelled_total_mismatch":"superseded_total_mismatch";
                    f030Evidence[key]=receipt;f030State[key]=true;
                }
                const auto second=[&]{
                    if(!begin() || !nextPage->isEnabled())return false;
                    nextPage->click();return idle() && previous->isEnabled();
                };
                for(int fault=1;fault<=3;++fault) {
                    if(!second())return 1;
                    inspector->setMemberPageFaultForTest(fault);previous->click();
                    if(!idle() || !clearPage() || !status->text().startsWith("FAILED"))return 1;
                }
                f023Negative["bad_offset_total_reference"]=true;
                if(!second())return 1;
                previous->click();cancel->click();
                if(!idle() || !clearPage() || !status->text().startsWith("CANCELLED"))return 1;
                if(!second())return 1;
                inspector->setInspectionTimeoutForTest(2500);
                inspector->holdPublicationForTest(true);previous->click();
                const bool held=until([&]{return inspector->publishingForTest();},2000);
                const bool timedOut=held && until([&]{return query->isEnabled();},6000);
                inspector->holdPublicationForTest(false);inspector->setInspectionTimeoutForTest(60000);
                if(!timedOut || !clearPage() || !status->text().contains("inspection timeout"))return 1;
                if(!second())return 1;
                inspector->killInspectionWorkerForTest();
                if(!until([&]{return clearPage() && status->text().startsWith("FAILED");}))return 1;
                if(!second())return 1;
                toggle->click();
                if(!clearPage())return 1;
                toggle->click();if(!second())return 1;
                panel->forget();
                if(!until([&]{return inspector->inspectionIdleForTest();}) || !clearPage() ||
                   !window.openNativeCandidate(file) || !finish(ms,gap) || digest()!=before)return 1;
                if(!toggle->isChecked())toggle->click();
                if(!second())return 1;
                f023Negative["cancel_timeout_crash_hide_close_reopen"]=true;
                // Actual same-content file replacement: platform read guard or watcher invalidation.
                const auto displaced=dir.filePath("f023-displaced.bsi");
#ifdef Q_OS_WIN
                if(QFile::rename(file,displaced) || digest()!=before || !previous->isEnabled())return 1;
                f023Negative["file_replacement"]="DENIED_BY_READ_GUARD";
#else
                if(!QFile::rename(file,displaced) || !QFile::copy(displaced,file) ||
                   !until([&]{return clearPage() && !query->isEnabled();}) || digest()!=before)return 1;
                f023Negative["file_replacement"]="INVALIDATED_ON_REPLACE";
#endif
                f030State["inherited_regression_and_sha"]=digest()==before &&
                    f023Negative.value("cancel_timeout_crash_hide_close_reopen").toBool();
            }
            f023Boundaries.append(QJsonObject{{"total",fixture},{"starts",offsets},{"sizes",counts},
                {"byte_budget",budget},{"exact_rows_and_reverse",true},{"unchanged_sha",digest()==before}});
            if(digest()!=before)return 1;
        }
    }
    // F024 actual Net Search pages: independent deterministic Net identity oracle.
    {
        auto *fields=panel->findChild<QTreeWidget *>("f012InspectionFields");
        auto *previous=panel->findChild<QPushButton *>("f023PreviousMemberPage");
        auto *nextPage=panel->findChild<QPushButton *>("f012InspectionNext");
        auto *range=panel->findChild<QLabel *>("f023MemberPageStatus");
        auto *f024Search=panel->findChild<QPushButton *>("f014NetSearch");
        auto *f029Clear=panel->findChild<QPushButton *>("f014NetClear");
        auto *f024Text=panel->findChild<QLineEdit *>("f014NetSearchText");
        auto *f024Mode=panel->findChild<QComboBox *>("f014NetSearchMode");
        auto *back=panel->findChild<QPushButton *>("f021BackToNetSearch");
        auto *cancel=panel->findChild<QPushButton *>("f012InspectionCancel");
        if(!fields || !previous || !nextPage || !range || !f024Search || !f024Text || !f024Mode || !back || !cancel || !f029Clear)return 1;
        const auto until=[&](const std::function<bool()> &done,int limit=60000) {
            QElapsedTimer clock;clock.start();QEventLoop loop;QTimer poll;poll.setInterval(5);
            QObject::connect(&poll,&QTimer::timeout,&loop,[&]{if(done() || clock.elapsed()>limit)loop.quit();});
            if(!done()){poll.start();loop.exec();poll.stop();}
            return done();
        };
        const auto idle=[&]{return until([&]{return query->isEnabled();});};
        const auto clearPage=[&]{return !previous->isEnabled() && !nextPage->isEnabled() && range->text().isEmpty() && raw->toPlainText().isEmpty();};
        if(!F012Inspector::searchTrailBoundForTest())return 1;
        f024Negative["bounded_trail"]=true;
        for(const int fixture:{0,1,127,128,129,255,256,257,300,10000,99999}) {
            panel->forget();
            const bool budget=fixture==300, large=fixture>=10000;
            const auto file=dir.filePath(QString("f024-%1.bsi").arg(fixture));
            QProcess seed;auto env=QProcessEnvironment::systemEnvironment();env.remove("BOARDSI_ARTWORK_REQUEST");
            seed.setProcessEnvironment(env);
            seed.start(nativeBinary,{large?"f014-net-seed":"f024-net-seed",file,QString::number(fixture+1)});
            if(!seed.waitForStarted(15000) || !seed.waitForFinished(240000) ||
               seed.exitStatus()!=QProcess::NormalExit || seed.exitCode()!=0)return 1;
            const auto digest=[&] {
                QFile f(file);QCryptographicHash hash(QCryptographicHash::Sha256);
                if(!f.open(QIODevice::ReadOnly) || !hash.addData(&f))return QByteArray();
                return hash.result();
            };
            const auto before=digest();qint64 ms=0,gap=0;
            if(before.size()!=32 || !window.openNativeCandidate(file) || !finish(ms,gap))return 1;
            if(!toggle->isChecked())toggle->click();
            const auto begin=[&](bool partial=false){
                f024Text->setText(large?"F014_NET_":partial?"024_NE":"F024_NET");
                f024Mode->setCurrentIndex(f024Mode->findData(large || partial?"partial":"exact"));
                f024Search->click();return idle() && status->text().startsWith("Net Search /");
            };
            if(!begin())return 1;
            const auto pid=inspector->inspectionWorkerPidForTest();
            const auto check=[&](int first) {
                const auto rows=QJsonDocument::fromJson(raw->toPlainText().toUtf8()).array();
                const int size=int(rows.size());
                if(first<0 || first>fixture || size>128 || size>fixture-first ||
                   (first<fixture && size==0) || (!budget && size!=qMin(128,fixture-first)) ||
                   offset->value()!=first || previous->isEnabled()!=(first>0) ||
                   nextPage->isEnabled()!=(first+size<fixture) ||
                   range->text()!=(size?QString("%1–%2 / %3").arg(first+1).arg(first+size).arg(fixture):
                                        QString("0 / %1").arg(fixture)))return false;
                for(int j=0;j<size;++j) {
                    const auto row=rows.at(j).toObject(),ref=row.value("reference").toObject(),id=ref.value("id").toObject();
                    const auto number=QString("%1").arg(first+j+1,6,10,QChar('0'));
                    const auto expected=(large?"f014-net-":"f024-net-")+number+(budget?QString(460,QChar('x')):QString());
                    if(ref.value("category")!="nets" || id.value("kind")!="Net" ||
                       id.value("source_object")!=expected ||
                       row.value("name")!=(large?"F014_NET_"+number:QString("F024_NET")))return false;
                }
                return inspector->inspectionWorkerPidForTest()==pid;
            };
            QVector<int> starts,sizes;QStringList publishedPages;
            QJsonArray pageHashes;
            int first=0;
            while(true) {
                if(!check(first)){qWarning()<<"F024 search boundary"<<fixture<<first<<range->text();return 1;}
                starts.append(first);sizes.append(fields->topLevelItemCount());
                publishedPages.append(raw->toPlainText());
                QCryptographicHash sourceIds(QCryptographicHash::Sha256);
                const auto actualRows=QJsonDocument::fromJson(raw->toPlainText().toUtf8()).array();
                for(const auto &value:actualRows) {
                    const auto id=value.toObject().value("reference").toObject().value("id").toObject();
                    sourceIds.addData(id.value("source_object").toString().toUtf8()+QByteArray("\n"));
                }
                pageHashes.append(QString::fromLatin1(sourceIds.result().toHex()));
                if(!nextPage->isEnabled() || (large && starts.size()==3))break;
                first+=fields->topLevelItemCount();nextPage->click();if(!idle())return 1;
            }
            if(budget && (sizes.front()>=128 || starts.size()<3))return 1;
            for(int i=int(starts.size())-2;i>=0;--i) {
                previous->click();if(!idle() || !check(starts.at(i)) || raw->toPlainText()!=publishedPages.at(i))return 1;
            }
            if(!check(0) || digest()!=before)return 1;
            QJsonArray offsets,counts;
            for(int i=0;i<starts.size();++i){offsets.append(starts.at(i));counts.append(sizes.at(i));}
            if(budget) {
                // Return from a duplicate-name, byte-truncated page and retain exact visited offset.
                if(!begin(true) || !check(0))return 1;
                nextPage->click();if(!idle() || !check(starts.at(1)))return 1;
                nextPage->click();if(!idle() || !check(starts.at(2)))return 1;
                const auto original=raw->toPlainText();
                auto *item=fields->topLevelItem(0);
                if(!item)return 1;
                const auto ref=item->data(0,Qt::UserRole).value<QJsonObject>();
                fields->itemDoubleClicked(item,0);
                if(!idle() || !back->isEnabled())return 1;
                back->click();
                if(!idle() || raw->toPlainText()!=original || !fields->currentItem() ||
                   fields->currentItem()->data(0,Qt::UserRole).value<QJsonObject>()!=ref ||
                   !check(starts.at(2)))return 1;
                previous->click();if(!idle() || !check(starts.at(1)))return 1;
                previous->click();if(!idle() || !check(0))return 1;
                f024Negative["duplicate_partial_return_history"]=true;
            }
            if(fixture==257) {
                offset->setValue(137);if(!clearPage())return 1;
                query->click();if(!idle() || !check(137))return 1;
                previous->click();if(!idle() || !check(9))return 1;
                offset->setValue(fixture);query->click();if(!idle() || !check(fixture))return 1;
                f024Negative["manual_and_empty_end"]=true;
                const auto second=[&]{
                    if(!begin() || !nextPage->isEnabled())return false;
                    nextPage->click();return idle() && previous->isEnabled();
                };
                if(!second())return 1;
                // F025: draft edits must preserve the exact published page but
                // revoke every operation that consumes its Net references.
                auto *f025Highlight=panel->findChild<QPushButton *>("f015HighlightNet");
                if(!f025Highlight || fields->topLevelItemCount()<2)return 1;
                fields->setCurrentItem(fields->topLevelItem(1));
                const auto f025Ref=fields->currentItem()->data(0,Qt::UserRole).value<QJsonObject>();
                const auto f025Page=raw->toPlainText(), f025Range=range->text();
                const auto f025Dirty=[&]{
                    return !previous->isEnabled() && !nextPage->isEnabled() && !f025Highlight->isEnabled() &&
                        !fields->isEnabled() && range->text()=="Previous results / submit Net Search" &&
                        raw->toPlainText()==f025Page && query->text()=="Inspect / First page";
                };
                f024Text->setText("absent-F025");
                if(!f025Dirty())return 1;
                fields->itemDoubleClicked(fields->currentItem(),0);
                if(!f025Dirty() || back->isEnabled() || offset->value()!=128)return 1;
                f024Text->setText("F024_NET");
                if(!check(128) || !fields->isEnabled() || !f025Highlight->isEnabled() ||
                   range->text()!=f025Range || raw->toPlainText()!=f025Page || !fields->currentItem() ||
                   fields->currentItem()->data(0,Qt::UserRole).value<QJsonObject>()!=f025Ref)return 1;
                f025State["text_edit_exact_restore"]=true;
                f024Mode->setCurrentIndex(f024Mode->findData("partial"));
                if(!f025Dirty())return 1;
                f024Mode->setCurrentIndex(f024Mode->findData("exact"));
                if(!check(128) || raw->toPlainText()!=f025Page || !fields->isEnabled() ||
                   !fields->currentItem() || fields->currentItem()->data(0,Qt::UserRole).value<QJsonObject>()!=f025Ref)return 1;
                f025State["mode_edit_exact_restore"]=true;
                // F026: click and edit synchronously, without pumping the event loop.
                // A running persistent session has sent the page but cannot collect
                // its queued readyRead signal until this stack returns.
                const auto inFlight=[&]{
                    return !query->isEnabled() && !inspector->publishingForTest() &&
                           inspector->inspectionWorkerPidForTest()==pid;
                };
                const auto rejected=[&]{
                    return idle() && clearPage() && fields->topLevelItemCount()==0 &&
                           status->text().contains("Search input changed") &&
                           inspector->inspectionWorkerPidForTest()==pid;
                };
                previous->click();
                if(!inFlight())return 1;
                f024Text->setText("absent-F026");
                f024Text->setText("F024_NET");
                if(!inFlight() || !rejected()){qWarning()<<"F026 text ABA";return 1;}
                f026State["text_aba"]=true;
                if(!second())return 1;
                previous->click();
                if(!inFlight())return 1;
                f024Mode->setCurrentIndex(f024Mode->findData("partial"));
                f024Mode->setCurrentIndex(f024Mode->findData("exact"));
                if(!inFlight() || !rejected()){qWarning()<<"F026 mode ABA";return 1;}
                f026State["mode_aba"]=true;
                if(!second())return 1;
                inspector->holdPublicationForTest(true);previous->click();
                const bool f026Held=until([&]{return inspector->publishingForTest();},2000);
                if(f026Held) {
                    f024Text->setText("absent-F026");
                    f024Text->setText("F024_NET");
                }
                inspector->holdPublicationForTest(false);
                if(!f026Held || !rejected()){qWarning()<<"F026 publication ABA";return 1;}
                f026State["publication_aba"]=true;
                // A queued submission is also unfinished until the previous
                // request has drained. Editing it must not revive it on ABA.
                if(!second())return 1;
                previous->click();
                if(!inFlight())return 1;
                f024Text->setText("absent-F026");f024Search->click();
                f024Text->setText("F024_NET");f024Text->setText("absent-F026");
                if(!inFlight() || !rejected()){qWarning()<<"F026 queued ABA";return 1;}
                f026State["queued_aba"]=true;
                f024Text->setText("F024_NET");f024Search->click();
                if(!idle() || !check(0)){qWarning()<<"F026 fresh submit";return 1;}
                f026State["fresh_submission"]=true;
                if(!second())return 1;
                previous->click();
                if(!inFlight())return 1;
                f024Text->setText(f024Text->text());
                f024Mode->setCurrentIndex(f024Mode->currentIndex());
                if(!idle() || !check(0))return 1;
                f026State["same_value_no_invalidation"]=true;
                if(!second())return 1;
                fields->setCurrentItem(fields->topLevelItem(1));
                const auto f026Ref=fields->currentItem()->data(0,Qt::UserRole).value<QJsonObject>();
                const auto f026Page=raw->toPlainText(),f026Range=range->text();
                f024Text->setText("absent-F026");f024Text->setText("F024_NET");
                if(!query->isEnabled() || !check(128) || raw->toPlainText()!=f026Page ||
                   range->text()!=f026Range || !fields->currentItem() ||
                   fields->currentItem()->data(0,Qt::UserRole).value<QJsonObject>()!=f026Ref)return 1;
                fields->itemDoubleClicked(fields->currentItem(),0);
                if(!idle() || !back->isEnabled())return 1;
                f024Text->setText("absent-F026");
                back->click();
                if(!idle() || !check(128) || raw->toPlainText()!=f026Page ||
                   f024Text->text()!="F024_NET" || !fields->currentItem() ||
                   fields->currentItem()->data(0,Qt::UserRole).value<QJsonObject>()!=f026Ref)return 1;
                f026State["completed_restore_and_back"]=true;
                // The Inspect button must use a fresh search rather than the
                // old page's nonzero offset when the draft no longer matches.
                f024Text->setText("absent-F025");query->click();
                if(!idle() || range->text()!="0 / 0" || offset->value()!=0 ||
                   previous->isEnabled() || nextPage->isEnabled() || fields->topLevelItemCount()!=0 ||
                   inspector->inspectionWorkerPidForTest()!=pid)return 1;
                f025State["fresh_submission"]=true;
                if(!second())return 1;
                previous->click();f024Text->setText("absent-F025");
                if(!idle() || !clearPage() || !status->text().contains("Search input changed") ||
                   inspector->inspectionWorkerPidForTest()!=pid)return 1;
                f025State["edit_during_request"]=true;
                if(!second())return 1;
                inspector->holdPublicationForTest(true);previous->click();
                const bool f025Held=until([&]{return inspector->publishingForTest();},2000);
                if(f025Held)f024Text->setText("absent-F025");
                inspector->holdPublicationForTest(false);
                if(!f025Held || !idle() || !clearPage() || !status->text().contains("Search input changed") ||
                   inspector->inspectionWorkerPidForTest()!=pid)return 1;
                f025State["edit_during_publication"]=true;
                if(!second())return 1;
                previous->click();f024Text->setText("absent-F024");f024Search->click();
                if(!idle() || range->text()!="0 / 0" || previous->isEnabled() ||
                   nextPage->isEnabled() || fields->topLevelItemCount()!=0 ||
                   inspector->inspectionWorkerPidForTest()!=pid)return 1;
                f024Negative["superseded"]=true;
                f025State["latest_submission"]=true;
                // F029: actual second-page receipt, cancelled before readyRead.
                // A distinct fault hook survives UI pagination resets.
                for(int f029Case=0;f029Case<4;++f029Case) {
                    if(!begin() || !nextPage->isEnabled() || range->text()!="1–128 / 257")return 1;
                    const auto f029Pid=inspector->inspectionWorkerPidForTest();
                    const int f029Receipts=inspector->searchReceiptsForTest();
                    const int f029Publications=inspector->searchPublicationsForTest();
                    nextPage->click();
                    if(query->isEnabled() || inspector->publishingForTest() ||
                       inspector->inspectionWorkerPidForTest()!=f029Pid || offset->value()!=128)return 1;
                    const bool f029Replace=f029Case%2!=0;
                    const bool f029Fault=f029Case>=2;
                    if(f029Fault)inspector->setCancelledSearchTotalFaultForTest();
                    if(f029Replace) {
                        f024Text->setText("absent-F029");f024Search->click();
                    } else f029Clear->click();
                    if(query->isEnabled() || inspector->publishingForTest() ||
                       inspector->searchPendingForTest()!=f029Replace || !idle())return 1;
                    if(f029Fault && !until([&]{return inspector->inspectionIdleForTest();}))return 1;
                    auto f029Receipt=inspector->cancelledSearchReceiptForTest();
                    const int f029FrameCount=inspector->searchReceiptsForTest()-f029Receipts;
                    const int f029PublishCount=inspector->searchPublicationsForTest()-f029Publications;
                    const bool f029Same=inspector->inspectionWorkerPidForTest()==f029Pid;
                    const bool f029Ready=inspector->inspectionSessionReadyForTest();
                    const bool f029Pending=inspector->searchPendingForTest();
                    const bool f029Sha=digest()==before;
                    const int f029Rows=fields->topLevelItemCount();
                    const bool f029Empty=clearPage();
                    const auto f029Reason=status->text();
                    if(f029Receipt.value("offset").toInt(-1)!=128 ||
                       f029Receipt.value("expected_total").toInt(-1)!=257 ||
                       f029Receipt.value("received_total").toInt(-1)!=(f029Fault?258:257) ||
                       f029Receipt.value("row_count").toInt(-1)!=128 ||
                       f029Receipt.value("next").toInt(-1)!=256 || !f029Sha || f029Pending ||
                       f029Rows!=0 || f029Same==f029Fault || f029Ready==f029Fault ||
                       f029FrameCount!=(!f029Fault && f029Replace?2:1) ||
                       f029PublishCount!=(!f029Fault && f029Replace?1:0)) {
                        qWarning()<<"F029 receipt"<<f029Case<<f029Receipt<<f029Reason;return 1;
                    }
                    if(f029Fault) {
                        if(!f029Empty || f029Reason!="FAILED / inconsistent Net Search total")return 1;
                    } else if(f029Replace) {
                        if(range->text()!="0 / 0" || offset->value()!=0 ||
                           previous->isEnabled() || nextPage->isEnabled() ||
                           !f029Reason.startsWith("Net Search /") ||
                           !QJsonDocument::fromJson(raw->toPlainText().toUtf8()).isArray() ||
                           !QJsonDocument::fromJson(raw->toPlainText().toUtf8()).array().isEmpty())return 1;
                    } else if(!f029Empty || f029Reason!="Inspection selection cleared")return 1;
                    f029Receipt["receipts"]=f029FrameCount;
                    f029Receipt["publications"]=f029PublishCount;
                    f029Receipt["published_rows"]=f029Rows;
                    f029Receipt["range"]=range->text();
                    f029Receipt["same_worker"]=f029Same;
                    f029Receipt["session_ready"]=f029Ready;
                    f029Receipt["pending"]=f029Pending;
                    f029Receipt["unchanged_sha"]=f029Sha;
                    f029Receipt["reason"]=f029Reason;
                    const QString f029Key=f029Case==0?"valid_cancel":f029Case==1?"latest_submission":
                        f029Case==2?"cancelled_total_mismatch":"superseded_total_mismatch";
                    f029Evidence[f029Key]=f029Receipt;
                    f029State[f029Key]=true;
                    if(f029Case==1 && (!begin() || !check(0) || digest()!=before))return 1;
                }
                for(int fault=1;fault<=6;++fault) {
                    if(!second())return 1;
                    inspector->setSearchPageFaultForTest(fault);previous->click();
                    if(!idle() || !clearPage() || !status->text().startsWith("FAILED"))return 1;
                }
                f024Negative["bad_offset_total_reference_query"]=true;
                f025State["malformed_mode_request"]=true;
                if(!second())return 1;
                previous->click();cancel->click();
                if(!idle() || !clearPage() || !status->text().startsWith("CANCELLED"))return 1;
                if(!second())return 1;
                inspector->setInspectionTimeoutForTest(2500);
                inspector->holdPublicationForTest(true);previous->click();
                const bool held=until([&]{return inspector->publishingForTest();},2000);
                const bool timedOut=held && until([&]{return query->isEnabled();},6000);
                inspector->holdPublicationForTest(false);inspector->setInspectionTimeoutForTest(60000);
                if(!timedOut || !clearPage() || !status->text().contains("inspection timeout"))return 1;
                if(!second())return 1;
                inspector->killInspectionWorkerForTest();
                if(!until([&]{return clearPage() && status->text().startsWith("FAILED");}))return 1;
                if(!second())return 1;
                toggle->click();if(!clearPage())return 1;
                toggle->click();if(!second())return 1;
                panel->forget();
                if(!until([&]{return inspector->inspectionIdleForTest();}) || !clearPage() ||
                   !window.openNativeCandidate(file) || !finish(ms,gap) || digest()!=before)return 1;
                if(!toggle->isChecked())toggle->click();
                if(!second())return 1;
                f024Negative["cancel_timeout_crash_hide_close_reopen"]=true;
                f025State["lifecycle_and_sha"]=digest()==before;
                f026State["lifecycle_and_sha"]=digest()==before && f025State.value("lifecycle_and_sha").toBool();
                f029State["inherited_regression_and_sha"]=digest()==before && f026State.value("lifecycle_and_sha").toBool();
                const auto displaced=dir.filePath("f024-displaced.bsi");
#ifdef Q_OS_WIN
                if(QFile::rename(file,displaced) || digest()!=before || !previous->isEnabled())return 1;
                f024Negative["file_replacement"]="DENIED_BY_READ_GUARD";
#else
                if(!QFile::rename(file,displaced) || !QFile::copy(displaced,file) ||
                   !until([&]{return clearPage() && !query->isEnabled();}) || digest()!=before)return 1;
                f024Negative["file_replacement"]="INVALIDATED_ON_REPLACE";
#endif
            }
            const QJsonObject row{{"total",fixture},{"starts",offsets},{"sizes",counts},{"byte_budget",budget},
                {"page_source_id_sha256",pageHashes},{"exact_rows_and_reverse",true},{"same_worker",true},{"unchanged_sha",digest()==before}};
            if(large)f024Large.append(row);else f024Boundaries.append(row);
            if(digest()!=before)return 1;
        }
    }
    panel->forget();
    QJsonObject f036Evidence;
    if(!runF036MaterialQualification(nativeBinary,dir,f036Evidence))return 1;
    QJsonObject f037Evidence;
    if(!runF037ThicknessQualification(nativeBinary,dir,f037Evidence))return 1;
    QJsonObject f038Evidence;
    if(!runF038StackupReflowQualification(nativeBinary,dir,f038Evidence))return 1;
    QJsonObject f039Evidence;
    if(!runF039CopperQualification(nativeBinary,dir,f039Evidence))return 1;
    QJsonObject f041Evidence;
    if(!runF041ReferenceQualification(nativeBinary,dir,f041Evidence))return 1;
    QJsonObject f042Evidence;
    if(!runF042SignalQualification(nativeBinary,dir,f042Evidence))return 1;
    QJsonObject f043Evidence;
    if(!runF043PortQualification(nativeBinary,dir,f043Evidence))return 1;
    QJsonObject f044Evidence;
    if(!runF044FrequencyQualification(nativeBinary,dir,f044Evidence))return 1;
    QJsonObject f051Evidence;
    if(!runF051SnapshotQualification(nativeBinary,dir,f051Evidence))return 1;
    const QJsonObject evidence{{"schema","boardsi-f011-qualification-v1"},{"pass",true},
        {"f013_gui_timer_gap_limit_ms",f013GuiGapLimitMs},
        {"f013_gui_timer_gap_warning_ms",f013GuiGapWarningMs},
        {"host_arch",QSysInfo::currentCpuArchitecture()},
        {"host_os",QSysInfo::productType()},
        {"source_sha",qEnvironmentVariable("BOARDSI_SOURCE_HEAD_SHA")},
        {"cases",measurements},{"transport_ab",transportAB},{"close_reopen",closeSamples},
        {"f012_inspection",inspectionMeasurements},{"f012_lifecycle",inspectionLifecycle},
        {"f013_performance",f013Performance},{"f013_stress",f013Stress},{"f013_ab",f013AB},
        {"f013_mixed",f013Mixed},{"f014_search",f014Search},{"f014_lifecycle",f014Lifecycle},
        {"f015_highlight",f015Highlight},{"f015_lifecycle",f015Lifecycle},
        {"f016_view_restore",f016ViewRestore},{"f017_layer_summary",f017LayerSummary},
        {"f018_layer_navigation",f018LayerNavigation},{"f018_timings",f018Timings},
        {"f020_member_reveal",f020MemberReveal},{"f020_timings",f020Timings},
        {"f021_return",f021Return},{"f021_cases",f021Cases},
        {"f022_return",f022Return},{"f022_cases",f022Cases},{"f023_cases",f023Cases},{"f023_boundaries",f023Boundaries},{"f023_negative",f023Negative},
        {"f024_boundaries",f024Boundaries},{"f024_large",f024Large},{"f024_negative",f024Negative},
        {"f025_state",f025State},{"f026_state",f026State},{"f027_state",f027State},{"f027_evidence",f027Evidence},{"f028_state",f028State},{"f028_evidence",f028Evidence},
        {"f029_state",f029State},{"f029_evidence",f029Evidence},
        {"f030_state",f030State},{"f030_evidence",f030Evidence},
        {"f031_evidence",f031Evidence},{"f032_evidence",f032Evidence},{"f033_evidence",f033Evidence},
        {"f036_evidence",f036Evidence},{"f037_evidence",f037Evidence},
        {"f038_evidence",f038Evidence},{"f039_evidence",f039Evidence},{"f041_evidence",f041Evidence},{"f042_evidence",f042Evidence},{"f043_evidence",f043Evidence},{"f044_evidence",f044Evidence},{"f051_evidence",f051Evidence},{"physical_si","NOT_RUN"}};
    QSaveFile proof("qt-f011-qualification.json");
    const auto encoded=QJsonDocument(evidence).toJson(QJsonDocument::Indented);
    if(!proof.open(QIODevice::WriteOnly) || proof.write(encoded)!=encoded.size() ||
       !proof.commit())return 1;
    qInfo().noquote()<<"F011 actual Main Qt large artwork and stream negative cases PASS";
    return 0;
}

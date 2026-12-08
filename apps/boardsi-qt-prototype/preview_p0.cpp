// BoardSI Developer Preview P0. UI only: no PCB geometry or physical SI solver.
// Reuse the independently regression-tested M0 QProcess IPC state machines verbatim.
// This single-translation-unit adapter is deliberately narrow for the first preview.
#define BOARDSI_RUNTIME_TEST
#include "main.cpp"
#define BOARDSI_MODEL_V2_NO_MAIN
#include "model_v2.cpp"
#include "synthetic_artwork.h"
#include "preview_import.h"
#include "f0031_native_qt.h"
#include "b001_stackup_editor.h"
#include "c005_reference_risk.h"
#include "d001_pad_endpoint_qt.h"
#include "d002_copcut_qt.h"
#include "d003_three_area_qt.h"
#include "d004_endpoint_attachment_qt.h"
#include "d005_pad_trace_area_qt.h"
#include "d006_via_three_area_qt.h"
#include "d007_via_trace_three_area_qt.h"
#include "d008_dual_layer_via_area_qt.h"
#include "d009_dual_layer_via_trace_qt.h"
#include "d010_two_trace_four_area_qt.h"
#include "d011_source_contact_graph_smoke.h"
#include "d012_via_span_provenance_smoke.h"
#include "d013_legacy_barrel_smoke.h"
#include "a019_gpu_benchmark.h"
#include "a019_interaction_validation.h"
#include "a020_explorer_validation.h"

#include <algorithm>
#include <memory>
#include <QAction>
#include <QCloseEvent>
#include <QCryptographicHash>
#include <QDir>
#include <QEventLoop>
#include <QFileDialog>
#include <QInputDialog>
#include <QGroupBox>
#include <QGuiApplication>
#include <QHBoxLayout>
#include <QJsonDocument>
#include <QJsonArray>
#include <QElapsedTimer>
#include <QTemporaryFile>
#include <QTemporaryDir>
#include <QStandardPaths>
#include <QMainWindow>
#include <QPlainTextEdit>
#include <QSplitter>
#include <QStatusBar>
#include <QSysInfo>
#include <QTabWidget>
#include <QTextEdit>
#include <QToolBar>
#include <QTreeWidget>
#include <QVBoxLayout>

class PreviewWindow : public QMainWindow {
    Window *ipc;
    ModelHandoffWindow *identity = nullptr;
    QAction *openAction = nullptr;
    QAction *canonicalOpenAction = nullptr;
    QAction *odbOpenAction = nullptr;
    QAction *kicadOpenAction = nullptr;
    QAction *ipc2581OpenAction = nullptr;
    QAction *gerberDrillOpenAction = nullptr;
    QAction *saveAction = nullptr;
    QAction *nativeOpenAction = nullptr;
    QAction *nativeSaveAsAction = nullptr;
    QAction *nativeCancelAction = nullptr;
    F0031NativePanel *nativeFile = nullptr;
    QTabWidget *viewTabs = nullptr;
    QAction *runAction = nullptr;
    QAction *stopAction = nullptr;
    SyntheticArtworkPanel *artwork = nullptr;
    PreviewImportPanel *importUI = nullptr;
    B001StackupEditor *stackup = nullptr;
    C005ReferenceRiskController *referenceRisk = nullptr;
    QString chosenSourcePath; // pending candidate, never accepted identity
    QString acceptedSourcePath;
    QString pendingOdbStep, acceptedOdbStep;
    QString acceptedFile;
    QString importResultStatus = "NOT IMPORTED";
    QLabel *properties = nullptr;
    QLabel *validation = nullptr;
    QLabel *stateSummary = nullptr;
    QTextEdit *resultSummary = nullptr;
    QPlainTextEdit *log = nullptr;
    QProgressBar *overallProgress = nullptr;
    QString previousStatus;
    QString previousError;
    QString previousIdentity;
    QString chosenFile;
    QString syntheticDetails;
    QString importedDetails;

    static QWidget *unsupportedTab(const QString &message, QWidget *parent) {
        auto *page = new QWidget(parent);
        auto *layout = new QVBoxLayout(page);
        auto *label = new QLabel(message, page);
        label->setWordWrap(true);
        label->setAlignment(Qt::AlignCenter);
        layout->addWidget(label);
        return page;
    }

    // Properties always describe the visible artwork tab, not the other source.
    void refreshProperties() {
        if (!importUI || !properties) return;
        if (!importUI->showingImported()) {
            properties->setText(
                "Source: SYNTHETIC FIXTURE ONLY / NOT IMPORTED\n" +
                (syntheticDetails.isEmpty() ? QString("Illustrative PCB artwork only") : syntheticDetails) +
                "\nPhysical SI: NOT_RUN");
            return;
        }
        const bool canonicalLoaded =
            importUI->imported()->canonicalMode() &&
            importUI->imported()->canonicalGlyphCount()>0 &&
            importUI->acceptedSourceSha256().size()==64;
        const QString sourcePath=canonicalLoaded ? importUI->canonicalAcceptedPath() : QString();
        const QString displayName=sourcePath.isEmpty() ?
            (acceptedFile.isEmpty() ? chosenFile : acceptedFile) :
            QFileInfo(sourcePath).fileName();
        const QString candidate = displayName.isEmpty() ? QString("No PCB candidate selected") :
                                  QString("PCB candidate: ") + displayName;
        const bool legacyLoaded = !canonicalLoaded &&
                            importUI->acceptedSourceSha256().size()==64 &&
                            ((importUI->imported()->segmentCount() + importUI->imported()->viaCount() +
                              importUI->imported()->padCount() + importUI->imported()->arcCount() +
                              importUI->imported()->outlineCount() +
                              importUI->imported()->circleCount() +
                              importUI->imported()->boundaryCount() +
                              importUI->imported()->pourEdgeCount()+
                              importUI->imported()->copperCount()) > 0);
        const bool loaded=canonicalLoaded || legacyLoaded;
        if (!loaded) {
            properties->setText("Source: IMPORTED VIEW / NOTHING IMPORTED\n" +
                                candidate + "\nImport status: " + importResultStatus +
                                "\nStackup, connectivity and SI: NOT_RUN");
            return;
        }
        properties->setText(
            (canonicalLoaded ?
                (importUI->imported()->odbMode() ?
                    QString("Source: ODB++ CANONICAL IPC V1 / GEOMETRY_PARTIAL\n") :
                    QString("Source: CANONICAL PADSTACK / V1 / GEOMETRY_ONLY\n")) :
                QString("Source: IMPORTED PARTIAL / PADS V9.4 MILS\n")) +
            candidate + "\n" + importedDetails +
            "\nPlating UNVERIFIED / electrical connectivity UNKNOWN / SI NOT_RUN");
    }

    void refresh() {
        if(nativeFile) {
            nativeOpenAction->setEnabled(!nativeFile->busy() && !importUI->busy());
            nativeSaveAsAction->setEnabled(!nativeFile->busy() && nativeFile->hasLoaded()
                                          && !nativeFile->isReadOnly());
            nativeCancelAction->setEnabled(nativeFile->busy());
            const bool nativeSourceAllowed=!nativeFile->hasLoaded() &&
                !nativeFile->busy() && !importUI->busy() &&
                importUI->imported()->canonicalMode() &&
                importUI->acceptedSourceSha256().size()==64 &&
                (importUI->imported()->odbMode() ? !acceptedOdbStep.isEmpty() :
                    acceptedSourcePath.endsWith(".asc",Qt::CaseInsensitive));
            saveAction->setEnabled(nativeSourceAllowed);
        }
        openAction->setEnabled(!importUI->busy() && !nativeFile->busy());
        canonicalOpenAction->setEnabled(!importUI->busy() && !nativeFile->busy());
        odbOpenAction->setEnabled(!importUI->busy() && !nativeFile->busy());
        kicadOpenAction->setEnabled(!importUI->busy() && !nativeFile->busy());
        ipc2581OpenAction->setEnabled(!importUI->busy() && !nativeFile->busy());
        gerberDrillOpenAction->setEnabled(!importUI->busy() && !nativeFile->busy());
        runAction->setEnabled(ipc->runButton()->isEnabled());
        stopAction->setEnabled(ipc->cancelButton()->isEnabled());
        overallProgress->setValue(ipc->progressBar()->value());
        const QString status = ipc->statusLabel()->text();
        const QString error = ipc->errorLabel()->text();
        stateSummary->setText("Worker: " + status + " | PCB: " + importResultStatus + " | SI NOT_RUN");
        const QString currentFile=importUI->canonicalAcceptedPath().isEmpty() ?
            (acceptedFile.isEmpty() ? chosenFile : acceptedFile) :
            QFileInfo(importUI->canonicalAcceptedPath()).fileName();
        validation->setText(
            (currentFile.isEmpty() ? QString("PCB: NOT IMPORTED") :
                "PCB candidate: " + currentFile +
                (importResultStatus.startsWith("PARTIAL") ?
                    " (PARTIAL ARTWORK IMPORT)" :
                 importResultStatus.startsWith("CANONICAL SOURCE GEOMETRY") ?
                    " (CANONICAL SOURCE GEOMETRY ONLY)" :
                 importResultStatus.contains("PREVIOUS ARTWORK RETAINED") ?
                    " (PREVIOUS ACCEPTED ARTWORK RETAINED)" : " (NOT IMPORTED)")) +
            "\nSynthetic Artwork UI: DISPLAYED (fixture only)\nImported Artwork: " + importResultStatus + "\nPhysical SI: NOT_RUN\nWorker: " + status +
            (error.isEmpty() ? QString() : "\nWorker error: " + error.left(250)));
        const bool acceptedLegacyArtwork = !importUI->imported()->canonicalMode() &&
            importUI->acceptedSourceSha256().size()==64;
        resultSummary->setPlainText(
            "DEVELOPER PREVIEW P2-L - PARTIAL Import / NOT PCB SI\n\n"
            "Worker: independent Rust process\n" + status + "\n" +
            ipc->resultLabel()->text() +
            (error.isEmpty() ? QString() : "\nERROR: " + error) +
            "\n\nGenerated demonstration numbers are NOT physical PCB S-parameters.\n" +
            ((importResultStatus.startsWith("PARTIAL") || acceptedLegacyArtwork) ?
                "Imported PCB: PARTIAL accepted straight/arc routes, through vias, restricted SMD pads and restricted straight/arc/circular board artwork; other geometry/stackup/connectivity NOT IMPORTED. Physical SI NOT_RUN." :
             importUI->imported()->canonicalMode() &&
             importUI->acceptedSourceSha256().size()==64 ?
                (importUI->imported()->odbMode() ?
                "Imported ODB++ Canonical: SOURCE Trace/Pad geometry only; connectivity, manufacture and SI NOT_VERIFIED." :
                "Imported Canonical Padstack: SOURCE geometry only, physical Layer/Via/Pad/Drill proven by accepted source subset. Actual manufactured plating, connectivity and SI NOT_VERIFIED.") :
                "Synthetic fixture only; no real PCB imported or physical SI analysis performed."));
        if (status != previousStatus) {
            log->appendPlainText("Worker: " + status);
            previousStatus = status;
        }
        if (!error.isEmpty() && error != previousError)
            log->appendPlainText("ERROR: " + error);
        previousError = error;
        if (identity) {
            const QString current = identity->statusLabel()->text();
            if (current != previousIdentity) {
                log->appendPlainText("Canonical A/B: " + current);
                previousIdentity = current;
            }
        }
    }

public:
    PreviewWindow(const QString &workerPath, const QString &firstFrame = QString(),
                  const QString &secondFrame = QString(), const QString &importBinary = QString(),
                  const QString &nativeBinary = QString()) {
        setObjectName("boardsiPreviewP0");
        setWindowTitle("BoardSI Developer Preview P2-L - PARTIAL IMPORT / NOT PCB SI");
        auto *bar = addToolBar("Preview controls");
        bar->setMovable(false);
        openAction = bar->addAction("Open PCB");
        canonicalOpenAction = bar->addAction("Open Canonical PCB");
        odbOpenAction = bar->addAction("Open ODB++");
        odbOpenAction->setToolTip("Local ODB++ directory and STEP, SOURCE geometry only; no SI");
        kicadOpenAction = bar->addAction("Import KiCad → .bsi");
        kicadOpenAction->setToolTip("Source-limited KiCad 9 straight Track/normal Via to Native .bsi. Native summary only; geometry artwork not yet supported.");
        ipc2581OpenAction = bar->addAction("Import IPC-2581C → .bsi");
        ipc2581OpenAction->setToolTip("Source-limited inline Line/Polyline only; unsupported geometry fails closed; no SI");
        gerberDrillOpenAction = bar->addAction("Import Gerber X2 + Drill → .bsi");
        gerberDrillOpenAction->setToolTip("One X2 circular-flash layer + one METRIC Excellon file; source only, plating and connectivity unknown");
        canonicalOpenAction->setToolTip("Source-only Canonical padstack import; no physical SI or material qualification");
        saveAction = bar->addAction("Save Project (.bsi)");
        saveAction->setEnabled(false);
        saveAction->setToolTip("Native save of verified Canonical PADS/ODB++ subsets only; SI NOT_RUN");
        nativeOpenAction = bar->addAction("Open .bsi");
        nativeSaveAsAction = bar->addAction("Native Save As");
        nativeCancelAction = bar->addAction("Cancel File");
        nativeSaveAsAction->setEnabled(false);
        nativeCancelAction->setEnabled(false);
        bar->addSeparator();
        runAction = bar->addAction("Run");
        stopAction = bar->addAction("Stop");
        stopAction->setEnabled(false);
        runAction->setToolTip("Run synthetic progress demonstration (NOT PCB SI)");
        stopAction->setToolTip("Request asynchronous Worker cancellation");

        auto *root = new QWidget(this);
        auto *vertical = new QVBoxLayout(root);
        auto *header = new QLabel(
            "BoardSI PREVIEW P2-K | Layer/Net Explorer / Imported Partial | NOT PCB SI | Developer build",
            root);
        header->setStyleSheet("font-weight: bold; padding: 8px; background: #2b3441; color: #ffffff;");
        vertical->addWidget(header);

        auto *horizontal = new QSplitter(Qt::Horizontal, root);
        auto *tree = new QTreeWidget(horizontal);
        tree->setHeaderLabel("Project / Workflow");
        tree->setMinimumWidth(185);
        auto *project = new QTreeWidgetItem(tree, {"Project"});
        for (const auto &name : {"PCB - PADS V9.4 partial", "Substrate - UNSUPPORTED",
                                 "Imported Layers - PARTIAL", "Imported Nets - DECLARED ONLY"})
            new QTreeWidgetItem(project, {QString::fromLatin1(name)});
        auto *workflow = new QTreeWidgetItem(tree, {"Workflow"});
        for (const auto &name : {"Select PCB file", "Import - PADS V9.4-MILS partial",
                                 "Run synthetic Worker", "Inspect demo status"})
            new QTreeWidgetItem(workflow, {QString::fromLatin1(name)});
        tree->expandAll();

        auto *center = new QWidget(horizontal);
        auto *centerLayout = new QVBoxLayout(center);
        auto *centerTitle = new QLabel("Artwork Viewer - Synthetic or Imported Partial (never mixed)", center);
        centerTitle->setStyleSheet("font-weight: bold;");
        centerLayout->addWidget(centerTitle);
        importUI = new PreviewImportPanel(importBinary, center);
        artwork = importUI->synthetic();
        centerLayout->addWidget(importUI, 3);

        auto *tabs = new QTabWidget(center);
        resultSummary = new QTextEdit(tabs);
        resultSummary->setObjectName("previewResults");
        resultSummary->setReadOnly(true);
        tabs->addTab(resultSummary, "Results");
        nativeFile = new F0031NativePanel(importBinary,nativeBinary,tabs);
        nativeFile->setObjectName("f0031NativeFilePanel");
        tabs->addTab(nativeFile,"Native .bsi");
        viewTabs=tabs;
        stackup = new B001StackupEditor(tabs);
        tabs->addTab(stackup, "Stackup / Reference");
        referenceRisk = new C005ReferenceRiskController(importUI->imported(),importBinary,tabs);
        tabs->addTab(referenceRisk, "Reference Risk (Source)");
        tabs->addTab(unsupportedTab(
            "S-PARAMETERS - NOT AVAILABLE\nSynthetic Worker data are not physical PCB SI results.", tabs),
            "S-Parameters");
        tabs->addTab(unsupportedTab(
            "IMPEDANCE - NOT AVAILABLE\nNo PCB geometry or validated field solve exists in P0.", tabs),
            "Impedance");
        log = new QPlainTextEdit(tabs);
        log->setObjectName("previewLog");
        log->setReadOnly(true);
        log->setMaximumBlockCount(250);
        tabs->addTab(log, "Log");
        ipc = new Window(workerPath);
        ipc->setObjectName("syntheticWorkerControls");
        tabs->addTab(ipc, "Progress");
        centerLayout->addWidget(tabs, 2);

        auto *right = new QWidget(horizontal);
        right->setMinimumWidth(255);
        auto *rightLayout = new QVBoxLayout(right);
        auto *propBox = new QGroupBox("Properties", right);
        auto *propLayout = new QVBoxLayout(propBox);
        properties = new QLabel(
            "Mode: Developer Preview P2-K\n"
            "Source: synthetic or imported partial\n"
            "PCB: NOT LOADED\n"
            "Stackup: NOT LOADED\n"
            "Solver: NOT PCB SI", propBox);
        properties->setWordWrap(true);
        properties->setTextFormat(Qt::PlainText); // Local filenames must never become rich text.
        propLayout->addWidget(properties);
        rightLayout->addWidget(propBox);
        auto *validBox = new QGroupBox("Validation", right);
        auto *validLayout = new QVBoxLayout(validBox);
        validation = new QLabel(
            "PCB import: NOT_RUN\n"
            "Synthetic Artwork UI: DISPLAYED\nImported Artwork: NOT_RUN\n"
            "Physical SI: NOT_RUN\n"
            "Worker: awaiting demo", validBox);
        validation->setWordWrap(true);
        validation->setTextFormat(Qt::PlainText);
        validLayout->addWidget(validation);
        rightLayout->addWidget(validBox);
        nativeFile->setChanged([this] {
            if(log) log->appendPlainText("Native: "+nativeFile->status());
            refresh();
        });
        importUI->setStatusCallback([this](const QString &state) {
            importResultStatus = state;
            const bool legacyAccepted = state.startsWith("PARTIAL");
            const bool canonicalAccepted =
                state.startsWith("CANONICAL SOURCE GEOMETRY") &&
                importUI->imported()->canonicalMode();
            const QByteArray acceptedSha = importUI->acceptedSourceSha256();
            // Pending candidate is not the accepted board. Preserve source
            // filename, stackup and risk evidence across failed ODB replacements.
            const bool newAccepted=(legacyAccepted || canonicalAccepted) &&
                acceptedSha.size()==64 && importUI->importedLayerCount()>0;
            const bool retainedAccepted=acceptedSha.size()==64;
            if(newAccepted) {
                nativeFile->forget();
                acceptedSourcePath=canonicalAccepted ?
                    importUI->canonicalAcceptedPath() : chosenSourcePath;
                acceptedOdbStep=(canonicalAccepted && importUI->imported()->odbMode())
                    ? pendingOdbStep : QString();
                acceptedFile=QFileInfo(acceptedSourcePath).fileName();
                referenceRisk->resetSource(acceptedSourcePath,
                    legacyAccepted ? acceptedSha : QByteArray());
                stackup->resetForImport(acceptedSourcePath,importUI->importedLayerCount(),
                                        acceptedSha);
                if(legacyAccepted)
                    stackup->setSourceCopperInventory(importUI->importedCopperEvidence(),
                                                       importUI->importedNetLabels(),
                                                       importUI->importedNetInventoryComplete());
            } else if(!retainedAccepted &&
                      (state.startsWith("RUNNING") || state.startsWith("FAILED") ||
                       state.startsWith("CANCELLED"))) {
                acceptedSourcePath.clear();acceptedFile.clear();acceptedOdbStep.clear();
                referenceRisk->resetSource(QString(),QByteArray());
                stackup->resetForImport(QString(),0);
            }
            log->appendPlainText("PCB Import: " + state);
            refreshProperties();
            refresh(); // Keep result summary aligned with the accepted scene.
        });
        // Edits to the independent Stackup editor invalidate the source-risk
        // display, never authorize physical Solver readiness.
        connect(stackup->table(),&QTableWidget::itemChanged,this,[this](QTableWidgetItem *) {
            referenceRisk->resetSource(acceptedSourcePath,
                        !importUI->imported()->canonicalMode() ?
                        importUI->acceptedSourceSha256():QByteArray());
        });
        for(const char *name:{"b001AuditFrequencyHz","b001SignalNet","b001ReferenceNet"}) {
            if(auto *field=stackup->findChild<QLineEdit *>(name))
                connect(field,&QLineEdit::textChanged,this,[this](const QString &) {
                    referenceRisk->resetSource(acceptedSourcePath,
                        !importUI->imported()->canonicalMode() ?
                        importUI->acceptedSourceSha256():QByteArray());
                });
        }
        artwork->setDetailsCallback([this](const QString &details) {
            syntheticDetails = details;
            if (!importUI->showingImported()) refreshProperties();
        });
        importUI->imported()->setDetailsCallback([this](const QString &details) {
            importedDetails = details;
            if (importUI->showingImported()) refreshProperties();
        });
        connect(importUI->artworkTabs(), &QTabWidget::currentChanged, this,
                [this](int) { refreshProperties(); });
        refreshProperties();

        ModelFrame a, b;
        if (readModelFrame(firstFrame, a) && readModelFrame(secondFrame, b) &&
            a.run != b.run && a.model != b.model && a.snapshot != b.snapshot) {
            auto *identityBox = new QGroupBox("Canonical Model A/B - SYNTHETIC", right);
            auto *identityLayout = new QVBoxLayout(identityBox);
            identity = new ModelHandoffWindow(workerPath, a, b, false);
            identity->setObjectName("canonicalSyntheticAB");
            identityLayout->addWidget(identity);
            rightLayout->addWidget(identityBox);
        } else {
            rightLayout->addWidget(unsupportedTab(
                "Canonical A/B proof: NOT_RUN\nGenerate the two synthetic fixture frames to enable it.", right));
        }
        rightLayout->addStretch(1);
        horizontal->addWidget(tree);
        horizontal->addWidget(center);
        horizontal->addWidget(right);
        horizontal->setStretchFactor(0, 1);
        horizontal->setStretchFactor(1, 5);
        horizontal->setStretchFactor(2, 2);
        vertical->addWidget(horizontal);
        setCentralWidget(root);

        stateSummary = new QLabel("SYNTHETIC / NOT PCB SI - idle", this);
        overallProgress = new QProgressBar(this);
        overallProgress->setRange(0, 100);
        overallProgress->setMaximumWidth(155);
        statusBar()->addWidget(stateSummary, 1);
        statusBar()->addPermanentWidget(overallProgress);

        connect(saveAction,&QAction::triggered,this,[this] {
            const QString dest=QFileDialog::getSaveFileName(
                this,"Save verified Canonical CAD subset as Native .bsi",QString(),
                "BoardSI Native (*.bsi)");
            if(!dest.isEmpty()) saveNativeCandidate(dest);
        });
        connect(nativeOpenAction,&QAction::triggered,this,[this] {
            const QString src=QFileDialog::getOpenFileName(
                this,"Open Native BoardSI design",QString(),"BoardSI Native (*.bsi)");
            if(!src.isEmpty()) openNativeCandidate(src);
        });
        connect(nativeSaveAsAction,&QAction::triggered,this,[this] {
            const QString dest=QFileDialog::getSaveFileName(
                this,"Native Save As",QString(),"BoardSI Native (*.bsi)");
            if(!dest.isEmpty()) copyNativeCandidate(dest);
        });
        connect(nativeCancelAction,&QAction::triggered,this,[this] {nativeFile->cancel();});
        connect(runAction, &QAction::triggered, this, [this] { ipc->runButton()->click(); });
        connect(stopAction, &QAction::triggered, this, [this] { ipc->cancelButton()->click(); });
        connect(openAction, &QAction::triggered, this, [this] {
            const QString file = QFileDialog::getOpenFileName(
                this, "Open local PADS V9.4-MILS file - partial artwork only", QString(),
                "PCB candidate (*.asc *.ASC);;All files (*)");
            if (file.isEmpty()) return;
            openCandidate(file);
        });
        connect(kicadOpenAction,&QAction::triggered,this,[this] {
            const QString source=QFileDialog::getOpenFileName(
                this,"Import bounded KiCad 9 PCB geometry",QString(),
                "KiCad PCB (*.kicad_pcb)");
            if(source.isEmpty()) return;
            const QString target=QFileDialog::getSaveFileName(
                this,"Save source-qualified KiCad 9 geometry as .bsi",QString(),
                "BoardSI Native (*.bsi)");
            if(!target.isEmpty()) importKiCadCandidate(source,target);
        });
        connect(ipc2581OpenAction,&QAction::triggered,this,[this] {
            const QString source=QFileDialog::getOpenFileName(
                this,"Import IPC-2581C Source-only copper",QString(),
                "IPC-2581C XML (*.xml *.ipc2581);;All files (*)");
            if(source.isEmpty()) return;
            const QString target=QFileDialog::getSaveFileName(
                this,"Save IPC-2581C source-qualified geometry as .bsi",QString(),
                "BoardSI Native (*.bsi)");
            if(!target.isEmpty()) importIpc2581Candidate(source,target);
        });
        connect(gerberDrillOpenAction,&QAction::triggered,this,[this] {
            const QString gerber=QFileDialog::getOpenFileName(
                this,"Import supported Gerber X2 Copper Flash file",QString(),
                "Gerber X2 (*.gbr *.ger *.gtl *.gbl);;All files (*)");
            if(gerber.isEmpty())return;
            const QString drill=QFileDialog::getOpenFileName(
                this,"Select matching Excellon Drill file (alignment unverified)",
                QFileInfo(gerber).absolutePath(),"Excellon (*.drl *.xln *.txt);;All files (*)");
            if(drill.isEmpty())return;
            const QString target=QFileDialog::getSaveFileName(
                this,"Save Gerber/Excellon Source observations as .bsi",QString(),
                "BoardSI Native (*.bsi)");
            if(!target.isEmpty()) importGerberDrillCandidate(gerber,drill,target);
        });
        connect(odbOpenAction,&QAction::triggered,this,[this] {
            const QString root=QFileDialog::getExistingDirectory(
                this,"Open unpacked ODB++ product directory");
            if(root.isEmpty())return;
            bool accepted=false;
            const QString step=QInputDialog::getText(this,"ODB++ STEP",
                "Selected BOARD STEP name",QLineEdit::Normal,"pcb",&accepted);
            if(accepted && !step.isEmpty())openOdbCandidate(root,step);
        });
        connect(canonicalOpenAction, &QAction::triggered, this, [this] {
            const QString file = QFileDialog::getOpenFileName(
                this, "Open Canonical PADS PCB - source geometry only", QString(),
                "PCB candidate (*.asc *.ASC);;All files (*)");
            if (!file.isEmpty()) openCanonicalCandidate(file);
        });
        auto *poll = new QTimer(this);
        poll->setInterval(100);
        connect(poll, &QTimer::timeout, this, [this] { refresh(); });
        poll->start();
        refresh();
        resize(1240, 780);
    }

    // The main Preview uses the same real native process controller as CI.
    bool openNativeCandidate(const QString &file) {
        if(importUI->busy() || nativeFile->busy()) return false;
        const bool started=nativeFile->open(file);
        if(started) viewTabs->setCurrentWidget(nativeFile);
        return started;
    }
    bool saveNativeCandidate(const QString &dest) {
        if(importUI->busy() || nativeFile->busy() || nativeFile->hasLoaded() ||
           !importUI->imported()->canonicalMode() ||
           importUI->acceptedSourceSha256().size()!=64 ||
           (importUI->imported()->odbMode() ? acceptedOdbStep.isEmpty() :
            !acceptedSourcePath.endsWith(".asc",Qt::CaseInsensitive)))
            return false;
        const bool started=importUI->imported()->odbMode() ?
            nativeFile->saveOdb(acceptedSourcePath,acceptedOdbStep,dest,
                                importUI->acceptedSourceSha256()) :
            nativeFile->savePads(acceptedSourcePath,dest,
                                 importUI->acceptedSourceSha256());
        if(started) viewTabs->setCurrentWidget(nativeFile);
        return started;
    }
    // F_006 native candidate import is a single nonblocking process:
    // rejected geometry never publishes a partial preview or replaces a .bsi.
    // Native artwork rendering remains a separately tracked unaccepted feature.
    bool importKiCadCandidate(const QString &source,const QString &dest) {
        if(importUI->busy() || nativeFile->busy() || source.isEmpty() || dest.isEmpty())
            return false;
        QFile input(source);
        if(!input.open(QIODevice::ReadOnly) || input.size()<=0 ||
           input.size()>8*1024*1024) return false;
        const QByteArray raw=input.readAll();
        if(raw.size()!=input.size()) return false;
        const QByteArray sha=QCryptographicHash::hash(raw,QCryptographicHash::Sha256).toHex();
        const bool started=nativeFile->saveKiCad(source,dest,sha);
        if(started) viewTabs->setCurrentWidget(nativeFile);
        return started;
    }
    bool importIpc2581Candidate(const QString &source,const QString &dest) {
        if(importUI->busy() || nativeFile->busy() || source.isEmpty() || dest.isEmpty())
            return false;
        QFile input(source);
        if(!input.open(QIODevice::ReadOnly) || input.size()<=0 ||
           input.size()>8*1024*1024) return false;
        const QByteArray raw=input.readAll();
        if(raw.size()!=input.size()) return false;
        const QByteArray sha=QCryptographicHash::hash(raw,QCryptographicHash::Sha256).toHex();
        const bool started=nativeFile->saveIpc2581(source,dest,sha);
        if(started) viewTabs->setCurrentWidget(nativeFile);
        return started;
    }
    bool importGerberDrillCandidate(const QString &gerber,const QString &drill,
                                    const QString &dest) {
        if(importUI->busy() || nativeFile->busy() || gerber.isEmpty() ||
           drill.isEmpty() || dest.isEmpty())return false;
        auto sourceHash=[](const QString &path)->QByteArray {
            QFile f(path);
            if(!f.open(QIODevice::ReadOnly) || f.size()<=0 || f.size()>8*1024*1024)
                return QByteArray();
            const QByteArray bytes=f.readAll();
            if(bytes.size()!=f.size())return QByteArray();
            return QCryptographicHash::hash(bytes,QCryptographicHash::Sha256).toHex();
        };
        const QByteArray gsha=sourceHash(gerber),dsha=sourceHash(drill);
        if(gsha.size()!=64 || dsha.size()!=64)return false;
        const bool started=nativeFile->saveGerberDrill(gerber,drill,dest,gsha,dsha);
        if(started)viewTabs->setCurrentWidget(nativeFile);
        return started;
    }
    bool copyNativeCandidate(const QString &dest) {
        if(importUI->busy()) return false;
        const bool started=nativeFile->saveNative(dest);
        if(started) viewTabs->setCurrentWidget(nativeFile);
        return started;
    }
    F0031NativePanel *nativePanel() const {return nativeFile;}

    // Production Open PCB and smoke checks share the same provenance path.
    bool openCandidate(const QString &file) {
        if (importUI->busy() || nativeFile->busy()) {
            log->appendPlainText("Open PCB: import already running; active filename retained.");
            return false;
        }
        chosenFile = QFileInfo(file).fileName();
        chosenSourcePath = file;
        pendingOdbStep.clear();
        const bool started = importUI->openPath(file);
        if (!started)
            log->appendPlainText("Open PCB: unsupported PADS source or local executable unavailable.");
        refreshProperties();
        return started;
    }
    bool openCanonicalCandidate(const QString &file) {
        if (importUI->busy() || nativeFile->busy()) return false;
        chosenFile = QFileInfo(file).fileName();
        chosenSourcePath = file;
        pendingOdbStep.clear();
        const bool started = importUI->openCanonicalPath(file);
        if (!started)
            log->appendPlainText("Open Canonical PCB: rejected or importer unavailable.");
        refreshProperties();
        return started;
    }
    bool openOdbCandidate(const QString &root,const QString &step="pcb") {
        if(importUI->busy() || nativeFile->busy())return false;
        chosenFile=QFileInfo(root).fileName();chosenSourcePath=root;
        pendingOdbStep=step;
        const bool started=importUI->openOdbPath(root,step);
        if(!started)log->appendPlainText("Open ODB++: rejected source or importer unavailable.");
        refreshProperties();
        return started;
    }
    QString displayedProperties() const { return properties->text(); }
    QString displayedResultSummary() const { return resultSummary->toPlainText(); }
    Window *workerControls() const { return ipc; }
    ModelHandoffWindow *modelIdentity() const { return identity; }
    QAction *runControl() const { return runAction; }
    QAction *stopControl() const { return stopAction; }
    QAction *openControl() const { return openAction; }
    QAction *saveControl() const { return saveAction; }
    SyntheticArtworkPanel *artworkPanel() const { return artwork; }
    PreviewImportPanel *importPanel() const { return importUI; }
    B001StackupEditor *stackupEditor() const { return stackup; }
    C005ReferenceRiskController *referenceRiskEditor() const {return referenceRisk;}

protected:
    void closeEvent(QCloseEvent *event) override {
        if(nativeFile && nativeFile->busy()) {
            nativeFile->cancel(); event->ignore();
            QTimer::singleShot(200,this,[this] {if(isVisible()) close();});
            return;
        }
        // Preserve the existing nonblocking Worker close/kill discipline.
        if (importUI && importUI->busy()) {
            importUI->stop(); event->ignore();
            QTimer::singleShot(200, this, [this] { if (isVisible()) close(); });
            return;
        }
        if ((identity && !identity->stopForPreviewClose()) || !ipc->close()) {
            event->ignore();
            QTimer::singleShot(200, this, [this] { if (isVisible()) close(); });
            return;
        }
        QMainWindow::closeEvent(event);
    }
};

// A_032_2 exercises the production Qt optional contact-record decoder.
// The file is a synthetic SHA input, not private CAD or an SI test.
static bool a032ContactRecordDecoderRegression() {
    QTemporaryFile source;
    if(!source.open()) return false;
    const QByteArray bytes("synthetic A032 contact decoder evidence\n");
    if(source.write(bytes)!=bytes.size() || !source.flush()) return false;
    const QByteArray hash=QCryptographicHash::hash(bytes,QCryptographicHash::Sha256).toHex();
    const QByteArray preamble=QByteArray("BOARDSI_CONTACT_RECORDS_V1|1|LOCAL_ENDPOINT_ONLY|")
        +hash+"\n";
    ImportedTrack t0,t1;
    t0.layer=1;t0.net="NET_A";t0.x0_nm=0;t0.y0_nm=0;
    t0.x1_nm=2540;t0.y1_nm=0;t0.width_nm=254;
    t1=t0;t1.x0_nm=2540;t1.x1_nm=5080;
    const std::vector<ImportedTrack> traces{t0,t1};
    const QByteArray row("E|S|T|0|1|1|T|1|0|1|2540|0\n");
    const QByteArray tail("BOARDSI_CONTACT_END_V1|1\n");
    const QByteArray audit("BOARDSI_CONTACT_AUDIT_V1|1|0|CONFLICT_DETAIL_NOT_EXPOSED|LOCAL_ENDPOINT_ONLY\n");
    const QByteArray good=preamble+row+tail;
    const QByteArray emptyWire=QByteArray("BOARDSI_CONTACT_RECORDS_V1|0|LOCAL_ENDPOINT_ONLY|")+
        hash+"\nBOARDSI_CONTACT_END_V1|0\n";
    const QByteArray emptyAudit("BOARDSI_CONTACT_AUDIT_V1|0|0|CONFLICT_DETAIL_NOT_EXPOSED|LOCAL_ENDPOINT_ONLY\n");
    std::vector<ImportedContactMarker> emptyMarkers;
    const bool emptyAccepted=a032::decode(emptyWire,source.fileName(),traces,{},{},
        emptyAudit,emptyMarkers) && emptyMarkers.empty();
    std::vector<ImportedContactMarker> markers;
    const bool valid=a032::decode(good,source.fileName(),traces,{},{},audit,markers) &&
        markers.size()==1 && !markers[0].barrel && !markers[0].potentialConflict &&
        markers[0].a.kind=='T' && markers[0].a.site==1 && markers[0].b.site==0 &&
        markers[0].x_nm==2540 && markers[0].y_nm==0;
    QByteArray artwork,parsedWire;
    const QByteArray sourceArt("BOARDSI_P2A_PARTIAL_V1|V9.4-MILS|1\nL|1|TOP\nEND|0|0|CANONICAL_PARTIAL|SI_NOT_RUN\n");
    const bool split=a032::splitWire(sourceArt+good,artwork,parsedWire) &&
        artwork==sourceArt && parsedWire==good;
    QByteArray invalidPoint=good;
    invalidPoint.replace("|2540|0\n","|2541|0\n");
    QByteArray invalidHash=good;
    invalidHash.replace(hash, QByteArray(64,'0'));
    QByteArray invalidTerm=good;
    invalidTerm.replace("BOARDSI_CONTACT_END_V1|1","BOARDSI_CONTACT_END_V1|2");
    QByteArray otherAudit("BOARDSI_CONTACT_AUDIT_V1|0|0|CONFLICT_DETAIL_NOT_EXPOSED|LOCAL_ENDPOINT_ONLY\n");
    auto distinctNets=traces;
    distinctNets[1].net="NET_B";
    const QByteArray conflict=preamble+
        QByteArray("X|C|T|0|1|1|T|1|0|1|2540|0\n")+tail;
    std::vector<ImportedContactMarker> conflictMarkers;
    const bool conflictValid=a032::decode(conflict,source.fileName(),distinctNets,{},{},
        otherAudit,conflictMarkers) && conflictMarkers.size()==1 &&
        conflictMarkers[0].potentialConflict && !conflictMarkers[0].barrel &&
        conflictMarkers[0].net=="NET_A" && conflictMarkers[0].otherNet=="NET_B";
    return valid && split && conflictValid && emptyAccepted &&
        !a032::decode(invalidPoint,source.fileName(),traces,{},{},audit,markers) &&
        !a032::decode(invalidHash,source.fileName(),traces,{},{},audit,markers) &&
        !a032::decode(invalidTerm,source.fileName(),traces,{},{},audit,markers) &&
        !a032::decode(good,source.fileName(),distinctNets,{},{},audit,markers) &&
        !a032::decode(conflict,source.fileName(),traces,{},{},otherAudit,markers);
}

static int runPreviewSmoke(QApplication &app, PreviewWindow &window,
                           const QString &worker, const QString &fixture) {
    app.setQuitOnLastWindowClosed(false);
    QElapsedTimer clock;
    clock.start();
    int phase = 0;
    const bool testImport = !fixture.isEmpty();
    QString failure;
    bool importedGeometryVerified = false;
    bool importSummaryVerified = false;
    bool importFailureRecoveryVerified = false;
    bool crossFileReimportVerified = false;
    bool localContactFilterVerified = false;
    bool localContactRhiPicked = false;
    bool localContactRhiTested = false;
    bool localContactRhiFrameVerified = false;
    // Repository CTest has BOTH source-backed public fixtures. The Windows
    // Qt-bundled standalone smoke deliberately stages one fixture under a
    // different name; keep that single-file release gate intact. The source
    // CTest must never skip its cross-file assertions.
    const bool crossFileSourceFixture =
        QFileInfo(fixture).fileName() == "pads_route_straight_v94.asc";
    auto *tick = new QTimer(&app);
    tick->setInterval(50);
    QObject::connect(tick, &QTimer::timeout, &app, [&] {
        auto *engine = window.workerControls();
        const auto status = engine->statusLabel()->text();
        const auto stopWith = [&](const QString &why) { failure = why; app.exit(1); };
        if (clock.elapsed() > 25000) { stopWith("P0 smoke timed out at phase " + QString::number(phase)); return; }
        if (phase == 0) {
            if (!window.isVisible() || window.saveControl()->isEnabled() ||
                !window.openControl()->isEnabled() || !window.runControl()->isEnabled() ||
                !window.artworkPanel() || window.artworkPanel()->primitiveCount() < 12 ||
                !window.modelIdentity()) {
                stopWith("Preview widgets, unsupported labels or synthetic A/B fixtures missing"); return;
            }
            const QImage rendered = window.grab().toImage();
            if (rendered.isNull() || rendered.width() < 500 || rendered.height() < 350) {
                stopWith("Actual Qt window raster capture failed"); return;
            }
            // Exercise the real P1 Qt scene and controls before the unchanged P0 Worker phases.
            auto *art = window.artworkPanel();
            const int initial = art->visiblePrimitives();
            if (initial != art->primitiveCount() ||
                !art->setLayerVisible("Top", false) ||
                art->visiblePrimitives() >= initial ||
                !art->setLayerVisible("Bottom", false) ||
                art->visiblePrimitives() != 0 ||
                !art->setLayerVisible("Top", true) ||
                !art->selectNet("DATA_P0") ||
                art->highlightedPrimitives() < 3 ||
                art->highlightedPrimitives() >= art->visiblePrimitives()) {
                stopWith("P1 synthetic layer visibility / net highlight failed"); return;
            }
            const qreal beforeZoom = art->canvasScale();
            auto *zoom = window.findChild<QPushButton *>("syntheticZoomIn");
            auto *fit = window.findChild<QPushButton *>("syntheticFit");
            if (!zoom || !fit) { stopWith("P1 zoom controls missing"); return; }
            zoom->click();
            if (art->canvasScale() <= beforeZoom) {
                stopWith("P1 zoom did not change scene transform"); return;
            }
            fit->click();
            const qreal afterFit = art->canvasScale();
            // Fit must restore the original scene transform, not merely exist.
            if (beforeZoom <= 0.0 || qAbs(afterFit - beforeZoom) >
                    qMax(qreal(0.02), beforeZoom * qreal(0.01))) {
                stopWith("P1 Fit did not restore the original scene transform"); return;
            }
            if (!art->selectNet("All nets") ||
                !art->setLayerVisible("Bottom", true) ||
                art->visiblePrimitives() != initial ||
                !window.findChild<QLabel *>("syntheticArtworkStatus")->text().contains("NOT IMPORTED")) {
                stopWith("P1 fixture reset / provenance label failed"); return;
            }
            if (testImport) {
                if (!window.openCandidate(fixture)) {
                    stopWith("P2-A local importer did not start"); return;
                }
                // A second Open during the active QProcess must not alter the
                // accepted filename or the importer state.
                if (window.openCandidate(fixture + ".busy-rejected")) {
                    stopWith("P2-A accepted overlapping import requests"); return;
                }
                phase = 6; return;
            }
            window.runControl()->trigger(); phase = 1; return;
        }
        if (phase == 6 && window.importPanel()->importStatus().startsWith("PARTIAL")) {
            auto *panel = window.importPanel()->imported();
            if (!window.importPanel()->showingImported() ||
                !window.displayedProperties().contains("Source: IMPORTED PARTIAL") ||
                !window.displayedProperties().contains(QFileInfo(fixture).fileName())) {
                stopWith("P2-A imported tab Properties/provenance not synchronized"); return;
            }
            const QString details = window.displayedProperties();
            if (!details.contains("Declared layers: 4") ||
                !details.contains("Layers with straight traces: 2") ||
                !details.contains("Nets with straight traces: 2") ||
                !details.contains("Segments: 3")) {
                stopWith("P2-A imported properties counts do not reflect actual accepted traces"); return;
            }
            auto *layerSelector = window.findChild<QComboBox *>("importedLayerSelect");
            if (!layerSelector || !details.contains("Selected layer: Top")) {
                stopWith("P2-A selected layer missing from imported Properties"); return;
            }
            layerSelector->setCurrentIndex(1); // Declared inner layer has no accepted copper.
            if (!window.displayedProperties().contains("Selected layer: Inner 2")) {
                stopWith("P2-A imported layer selector did not refresh Properties"); return;
            }
            layerSelector->setCurrentIndex(0);
            if (!window.displayedProperties().contains("Selected layer: Top")) {
                stopWith("P2-A imported selected layer not restored"); return;
            }
            importSummaryVerified = true;
            auto *scene = panel->findChild<QGraphicsScene *>();
            int sourceTraceItems = 0;
            int localMarkers = 0;
            if(scene) for (QGraphicsItem *obj : scene->items()) {
                if(qgraphicsitem_cast<QGraphicsLineItem *>(obj)) ++sourceTraceItems;
                if(obj->data(3).toString()=="A032Contact") ++localMarkers;
            }
            // Decoder test covers hostile source hash/endpoint/Net/trailer and
            // explicit cross-Net POTENTIAL_CONFLICT, independent of rendering.
            if (!a032ContactRecordDecoderRegression()) {
                stopWith("A_032 object contact transport hostile decoder regression");
                return;
            }
            // Overlay contact markers do not change the legacy imported
            // THREE physical trace primitives. They are separate evidence.
            if (!scene || sourceTraceItems != 3 || localMarkers != 1 ||
                panel->segmentCount() != 3 || panel->visibleSegments() != 3) {
                stopWith("P2-A imported scene does not contain the expected three tracks"); return;
            }
            // Independent millimetre reference from the PUBLIC synthetic PADS fixture.
            // Verify the *rendered* Qt geometry, Y inversion, net and real pen width,
            // not just the Rust line-protocol strings.
            struct ExpectedLine { const char *net; qreal x0,y0,x1,y1,width; };
            const ExpectedLine reference[] = {
                {"NET_A",  2.54, -5.08,  7.62, -5.08, 0.254},
                {"NET_A",  7.62, -5.08,  7.62,-10.16, 0.254},
                {"NET_B", 25.40, -7.62, 38.10, -7.62, 0.3048}
            };
            const auto near = [](qreal x, qreal y) { return qAbs(x - y) < 0.000001; };
            for (const auto &want : reference) {
                bool found = false;
                for (QGraphicsItem *item : scene->items()) {
                    const auto *line = qgraphicsitem_cast<QGraphicsLineItem *>(item);
                    if (!line || line->data(0).toString() != QString::fromLatin1(want.net)) continue;
                    const QLineF actual = line->line();
                    if (near(actual.x1(), want.x0) && near(actual.y1(), want.y0) &&
                        near(actual.x2(), want.x1) && near(actual.y2(), want.y1) &&
                        near(line->pen().widthF(), want.width)) {
                        found = true;
                        break;
                    }
                }
                if (!found) {
                    stopWith("P2-A Qt scene geometry/net/width differs from independent reference");
                    return;
                }
            }
            if (!panel->selectNet("NET_A") ||
                !window.displayedProperties().contains("Selected net: NET_A")) {
                stopWith("P2-A net selection/Properties callback unavailable"); return;
            }
            window.importPanel()->artworkTabs()->setCurrentIndex(0);
            if (!window.artworkPanel()->selectNet("DATA_P0") ||
                !window.displayedProperties().contains("Source: SYNTHETIC") ||
                window.displayedProperties().contains("PCB candidate:") ||
                window.displayedProperties().contains("Source: IMPORTED PARTIAL")) {
                stopWith("P2-A synthetic Properties leaked imported provenance"); return;
            }
            window.importPanel()->artworkTabs()->setCurrentIndex(1);
            if (!window.displayedProperties().contains("Source: IMPORTED PARTIAL") ||
                !window.displayedProperties().contains("Selected net: NET_A")) {
                stopWith("P2-A imported Properties not restored after tab switch"); return;
            }
            for (QGraphicsItem *item : scene->items()) {
                if (item->data(0).toString() == "NET_B" && !near(item->opacity(), 0.12)) {
                    stopWith("P2-A net highlight opacity mismatch"); return;
                }
            }
            auto *toggle = window.findChild<QPushButton *>("importedLayerToggle");
            auto *fit = window.findChild<QPushButton *>("importedFit");
            auto *zoom = window.findChild<QPushButton *>("importedZoomIn");
            if (!toggle || !fit || !zoom) {
                stopWith("P2-A layer/zoom controls missing"); return;
            }
            toggle->click(); // The initially selected copper layer is Top (1).
            if (!window.displayedProperties().contains("Visible: 1")) {
                stopWith("P2-A imported layer change did not refresh Properties"); return;
            }
            if (panel->visibleSegments() != 1) {
                stopWith("P2-A layer 1 hide does not leave only layer 4 visible"); return;
            }
            toggle->click();
            if (panel->visibleSegments() != 3) {
                stopWith("P2-A layer visibility restore failed"); return;
            }
            // A_034: Qt Quick Zoom/Fit operates on RHI item, not hidden CPU
            // GraphicsView. Test whichever canvas the user actually sees.
            const auto displayedScale = [panel] {
#ifdef BOARDSI_RHI_ARTWORK
                if(panel->rhiCanvasActiveForTest())
                    return panel->rhiViewForTest()->itemForTest()->zoomFactorForTest();
#endif
                return panel->scale();
            };
            fit->click(); // Establish baseline after the tab has become visible.
            const qreal fitScale = displayedScale();
            zoom->click();
            if (displayedScale() <= fitScale) {
                stopWith("P2-A imported zoom did not change the visible canvas"); return;
            }
            fit->click();
            if (fitScale <= 0 || qAbs(displayedScale() - fitScale) >
                                  qMax(qreal(0.02), fitScale * qreal(0.01))) {
                stopWith("P2-A imported Fit did not restore the visible canvas"); return;
            }
            // A_034: production-source contact metadata must follow the very
            // same layer/net filters in QGraphicsScene and (when built) RHI.
            // Use the real source-SHA validated contact, NOT a synthetic
            // injected whole-board connectivity assumption.
            if (!localContactFilterVerified) {
                auto *netOnly=window.findChild<QCheckBox *>("importedNetOnly");
                auto *topToggle=window.findChild<QPushButton *>("importedLayerToggle");
                const auto visibleContacts=[scene] {
                    int n=0;
                    for(auto *item:scene->items())
                        if(item->data(3).toString()=="A032Contact" && item->isVisible()) ++n;
                    return n;
                };
                const auto parity=[&] {
#ifdef BOARDSI_RHI_ARTWORK
                    if(auto *rhi=panel->rhiViewForTest())
                        return rhi->itemForTest()->visibleContactCountForTest()==visibleContacts();
#endif
                    return true; // CPU-only platform: RHI NOT_RUN.
                };
                if(!netOnly || !topToggle || !panel->selectNet("NET_A") ||
                   visibleContacts()!=1 || !parity()) {
                    stopWith("A_034 local source contact setup/CPU-RHI parity invalid");return;
                }
                netOnly->setChecked(true);
                if(!panel->selectNet("NET_B") || visibleContacts()!=0 || !parity()) {
                    stopWith("A_034 Net B retained unrelated NET_A contact marker");return;
                }
                if(!panel->selectNet("NET_A") || visibleContacts()!=1 || !parity()) {
                    stopWith("A_034 Net A failed to restore same-Net contact marker");return;
                }
                topToggle->click();
                if(visibleContacts()!=0 || !parity()) {
                    stopWith("A_034 hidden source layer retained contact marker");return;
                }
                topToggle->click();
                if(visibleContacts()!=1 || !parity()) {
                    stopWith("A_034 layer restore lost local contact marker");return;
                }
                netOnly->setChecked(false);
                if(!panel->selectNet("All nets") || visibleContacts()!=1 || !parity()) {
                    stopWith("A_034 resetting filters changed local contact count");return;
                }
                QGraphicsItem *cpuMarker=nullptr;
                for(auto *item:scene->items())
                    if(item->data(3).toString()=="A032Contact") cpuMarker=item;
                if(!cpuMarker) {stopWith("A_034 source contact marker unavailable");return;}
                cpuMarker->setSelected(true);
                const bool cpuPick=window.displayedProperties().contains(
                    "A_032 verified LOCAL endpoint") &&
                    window.displayedProperties().contains(
                    "complete connectivity NOT_VERIFIED");
                scene->clearSelection();
                if(!cpuPick) {
                    stopWith("A_034 CPU contact picking did not report bounded evidence");return;
                }
#ifdef BOARDSI_RHI_ARTWORK
                if(auto *rhi=panel->rhiViewForTest();rhi && panel->rhiCanvasActiveForTest()) {
                    localContactRhiTested=true;
                    auto *item=rhi->itemForTest();
                    // Require a newly presented RHI frame *after* this
                    // source's SHA-bound contact and layer/net revisions.
                    // A widget that is merely active/PENDING is not proof.
                    // Existing A_019 native render-action gate observes a
                    // frameSwapped after the requested scene revision.
                    const qint64 swappedMs=a019RenderActionToSwap(*rhi,[&] {
                        item->requestFreshFrame();
                    });
                    localContactRhiFrameVerified=swappedMs>=0 &&
                        item->syncedGeneration()==item->sourceGeneration() &&
                        rhi->status().startsWith("RHI_FRAME_") &&
                        !rhi->failed();
                    if(!localContactRhiFrameVerified) {
                        stopWith("A_034 source contact had no revision-matched "
                                 "RHI frame before picking");return;
                    }
                    const QPointF at=item->screenPointForTest(7620000,5080000);
                    QMouseEvent press(QEvent::MouseButtonPress,at,at,at,
                                      Qt::LeftButton,Qt::LeftButton,Qt::NoModifier);
                    QMouseEvent release(QEvent::MouseButtonRelease,at,at,at,
                                        Qt::LeftButton,Qt::NoButton,Qt::NoModifier);
                    QCoreApplication::sendEvent(item,&press);
                    QCoreApplication::sendEvent(item,&release);
                    localContactRhiPicked=window.displayedProperties().contains(
                        "A_032 verified LOCAL endpoint") &&
                        window.displayedProperties().contains(
                        "complete connectivity NOT_VERIFIED");
                    if(!localContactRhiPicked) {
                        stopWith("A_034 RHI contact picking/provenance mismatches CPU");return;
                    }
                }
#endif
                localContactFilterVerified=true;
            }
            importedGeometryVerified = true;
            // A_034: first verify a successful replacement with a DIFFERENT
            // source kind. A_033 independently specifies ten mirrored RF pads.
            // Keep source Net selection and layer visibility deliberately dirty
            // so the second board must reset them rather than reuse old state.
            if (crossFileSourceFixture && !crossFileReimportVerified) {
                auto *netOnly = window.findChild<QCheckBox *>("importedNetOnly");
                auto *hideAll = window.findChild<QPushButton *>("importedHideAllLayers");
                if (!netOnly || !hideAll) {
                    stopWith("A_034 imported filter controls unavailable"); return;
                }
                if(!panel->selectNet("NET_A")) {
                    stopWith("A_034 source Net filter unavailable before board replacement");return;
                }
                netOnly->setChecked(true);
                hideAll->click();
                if (panel->visibleSegments() != 0) {
                    stopWith("A_034 old board layer filter setup did not hide traces"); return;
                }
                const QString second = QFileInfo(fixture).absoluteDir().filePath(
                    "pads_bottom_mirror_v94.asc");
                if (!window.openCandidate(second)) {
                    stopWith("A_034 second distinct PADS board import did not start"); return;
                }
                phase = 9; return;
            }
            // Regression: a failed replacement must not retain the previous board
            // under the misleading "NOTHING IMPORTED" status.
            if (window.openCandidate(fixture + ".missing-board") ||
                panel->segmentCount() != 0 || panel->visibleSegments() != 0 ||
                !window.importPanel()->importStatus().contains("FILE_NOT_FOUND") ||
                !window.displayedProperties().contains("NOTHING IMPORTED") ||
                window.displayedProperties().contains("Source: IMPORTED PARTIAL")) {
                stopWith("P2-A stale geometry or incorrect FILE_NOT_FOUND diagnostic"); return;
            }
            // A real but unrecognized source must fail closed too; it may not
            // resurrect the previous geometry or claim vendor PADS fidelity.
            const QString invalid = QFileInfo(fixture).absoluteDir().filePath("not_a_pcb.asc");
            if (!window.openCandidate(invalid)) {
                stopWith("P2-A invalid-header regression fixture unavailable"); return;
            }
            phase = 8; return;
        }
        if (phase == 6 && window.importPanel()->importStatus().startsWith("FAILED")) {
            stopWith("P2-A initial parser returned failure"); return;
        }
        if (phase == 9 && window.importPanel()->importStatus().startsWith("FAILED")) {
            stopWith("A_034 different valid source failed to import"); return;
        }
        if (phase == 9 && window.importPanel()->importStatus().startsWith("PARTIAL")) {
            auto *panel = window.importPanel()->imported();
            auto *netSelect = window.findChild<QComboBox *>("importedNetSelect");
            auto *netOnly = window.findChild<QCheckBox *>("importedNetOnly");
            auto *scene = panel->findChild<QGraphicsScene *>();
            int oldContacts = 0;
            if (scene) for (auto *item : scene->items())
                if (item->data(3).toString() == "A032Contact") ++oldContacts;
            bool rhiContactReset=true;
#ifdef BOARDSI_RHI_ARTWORK
            if(auto *rhi=panel->rhiViewForTest())
                rhiContactReset=rhi->itemForTest()->visibleContactCountForTest()==0;
#endif
            if (!rhiContactReset || panel->segmentCount() != 0 || panel->arcCount() != 0 ||
                panel->padCount() != 10 || oldContacts != 0 || !scene ||
                !netSelect || netSelect->currentText() != "All nets" ||
                !netOnly || netOnly->isChecked() ||
                !panel->summaryText().contains("Component SMD pads: 10  Visible: 10") ||
                !window.displayedProperties().contains("pads_bottom_mirror_v94.asc") ||
                window.displayedProperties().contains("Selected net: NET_A")) {
                stopWith("A_034 successful replacement leaked prior traces, "
                         "local contacts, filters, source or layer visibility"); return;
            }
            if (!window.openCandidate(fixture)) {
                stopWith("A_034 route re-import after RF pad board did not start"); return;
            }
            phase = 10; return;
        }
        if (phase == 10 && window.importPanel()->importStatus().startsWith("FAILED")) {
            stopWith("A_034 re-import of original route failed"); return;
        }
        if (phase == 10 && window.importPanel()->importStatus().startsWith("PARTIAL")) {
            auto *panel = window.importPanel()->imported();
            auto *scene = panel->findChild<QGraphicsScene *>();
            auto *netSelect = window.findChild<QComboBox *>("importedNetSelect");
            int contactCount = 0;
            if (scene) for (auto *item : scene->items())
                if (item->data(3).toString() == "A032Contact") ++contactCount;
            bool rhiContactRestored=true;
#ifdef BOARDSI_RHI_ARTWORK
            if(auto *rhi=panel->rhiViewForTest())
                rhiContactRestored=rhi->itemForTest()->visibleContactCountForTest()==1;
#endif
            if (!scene || panel->segmentCount() != 3 || panel->padCount() != 0 ||
                contactCount != 1 || !rhiContactRestored || !netSelect ||
                netSelect->currentText() != "All nets" ||
                !window.displayedProperties().contains(QFileInfo(fixture).fileName()) ||
                window.displayedProperties().contains("pads_bottom_mirror_v94.asc")) {
                stopWith("A_034 re-import retained stale RF pads or lost route contact evidence");
                return;
            }
            crossFileReimportVerified = true;
            phase = 6; return; // Repeat existing geometry/selection/failure recovery gates.
        }
        if (phase == 8 && window.importPanel()->importStatus().startsWith("PARTIAL")) {
            stopWith("P2-A accepted invalid-header fixture as imported geometry"); return;
        }
        if (phase == 8 && window.importPanel()->importStatus().startsWith("FAILED")) {
            if (window.importPanel()->imported()->segmentCount() != 0 ||
                !window.displayedProperties().contains("NOTHING IMPORTED")) {
                stopWith("P2-A invalid header retained stale geometry"); return;
            }
            if (!window.openCandidate(fixture)) {
                stopWith("P2-A re-import after invalid header did not start"); return;
            }
            importFailureRecoveryVerified = true;
            phase = 7; return;
        }
        if (phase == 7 && window.importPanel()->importStatus().startsWith("PARTIAL")) {
            if (window.importPanel()->imported()->segmentCount() != 3 ||
                !window.displayedProperties().contains("Source: IMPORTED PARTIAL") ||
                !window.displayedProperties().contains(QFileInfo(fixture).fileName())) {
                stopWith("P2-A re-import after failure has incorrect geometry"); return;
            }
            window.runControl()->trigger(); phase = 1; return;
        }
        if (phase == 7 && window.importPanel()->importStatus().startsWith("FAILED")) {
            stopWith("P2-A re-import after failure returned FAILED"); return;
        }
        if (phase == 1 && engine->progressBar()->value() > 0 && window.stopControl()->isEnabled()) {
            window.stopControl()->trigger(); phase = 2; return;
        }
        if (phase == 2 && status.startsWith("Cancelled") && engine->runButton()->isEnabled() &&
            window.runControl()->isEnabled()) {
            window.runControl()->trigger(); phase = 3; return;
        }
        if (phase == 3 && status.startsWith("Synthetic calculation completed") &&
            engine->runButton()->isEnabled() && engine->progressBar()->value() == 100 &&
            engine->resultLabel()->text() == "Synthetic results: 100") {
            PreviewWindow failedWorker(QDir::tempPath() + "/boardsi-p0-missing-worker-" +
                                       QString::number(QCoreApplication::applicationPid()));
            failedWorker.workerControls()->runButton()->click();
            if (!failedWorker.workerControls()->errorLabel()->text().contains(
                    "Absolute executable Worker path required")) {
                stopWith("Unavailable Worker error path not displayed"); return;
            }
            window.modelIdentity()->runButton()->click();
            phase = 4; return;
        }
        if (phase == 4 && window.modelIdentity()->statusLabel()->text() ==
                              "Synthetic-only receipt accepted") {
            phase = 5; app.exit(0);
        }
    });
    tick->start();
    const int rc = app.exec();
    tick->stop();
    QJsonObject record{
        {"schema", "boardsi-preview-p0-smoke-v1"},
        {"pass", rc == 0 && phase == 5},
        {"stage", phase},
        {"failure", failure},
        {"mode", "SYNTHETIC / NOT PCB SI"},
        {"native_window_shown", true},
        {"native_backend", QGuiApplication::platformName()},
        {"host_os", QSysInfo::prettyProductName()},
        {"host_arch", QSysInfo::currentCpuArchitecture()},
        {"qt_version", qVersion()},
        {"worker_path", QFileInfo(worker).fileName()},
        {"source_sha", qEnvironmentVariable("BOARDSI_SOURCE_HEAD_SHA")},
        {"elapsed_ms", clock.elapsed()},
        {"asserted", "window raster; synthetic fixture/layers/net highlight/zoom; unsupported import; run; progress; cancel; restart; completion; error; Canonical A/B receipt"},
        {"p1_synthetic_artwork", phase >= 1},
        {"p2a_imported_artwork", testImport && rc == 0 && phase == 5},
        {"p2a_geometry_mm_width_y_net_verified", importedGeometryVerified},
        {"p2a_import_summary_counts_verified", importSummaryVerified},
        {"p2a_import_failure_recovery_verified", importFailureRecoveryVerified},
        {"a034_cross_file_reimport_verified", testImport && crossFileReimportVerified && rc == 0},
        {"a034_local_contact_cpu_rhi_filter_verified", testImport && localContactFilterVerified && rc == 0},
        {"a034_local_contact_rhi_pick_scope", !testImport ? "NOT_RUN_NO_IMPORT" :
            !localContactRhiTested ? "NOT_RUN_NO_ACTIVE_RHI" :
            (localContactRhiPicked && rc == 0 ? "PASS" : "FAIL")},
        {"a034_local_contact_rhi_frame_scope", !testImport ? "NOT_RUN_NO_IMPORT" :
            !localContactRhiTested ? "NOT_RUN_NO_ACTIVE_RHI" :
            (localContactRhiFrameVerified && rc == 0 ? "PASS" : "FAIL")},
        {"a034_cross_file_reimport_scope", crossFileSourceFixture ?
             (crossFileReimportVerified && rc == 0 ? "PASS" : "FAIL") :
             "NOT_RUN_SINGLE_FIXTURE"},
        {"p2a_properties_source_isolation_verified", testImport && importedGeometryVerified && rc == 0 && phase == 5},
        {"p1_scope", "synthetic illustrative geometry only; no PCB file imported"}
    };
    QFile evidence("qt-preview-p0-results.json");
    if (!evidence.open(QIODevice::WriteOnly) ||
        evidence.write(QJsonDocument(record).toJson(QJsonDocument::Indented)) < 1) return 2;
    qInfo().noquote() << QJsonDocument(record).toJson(QJsonDocument::Compact);
    return rc == 0 && phase == 5 ? 0 : 1;
}




static int runRendererSmoke(PreviewWindow &window) {
    QElapsedTimer clock;
    clock.start();
    QEventLoop loop;
    auto *canvas = window.artworkPanel()->canvas();
    const bool validCanvas = canvas != nullptr;
    QTimer monitor;
    QObject::connect(&monitor, &QTimer::timeout, &loop, [&] {
        if (!validCanvas) { loop.quit(); return; }
        const QString status = canvas->rendererStatus();
        if (status.startsWith("CPU_") || status == "GPU_OPENGL_ACTIVE")
            loop.quit();
    });
    // The GPU path is only verified after a real frameSwapped signal.
    // Allow the renderer's 3000 ms no-frame fallback before time-out.
    QTimer::singleShot(3900, &loop, &QEventLoop::quit);
    monitor.start(20);
    loop.exec();
    monitor.stop();
    const QString status = validCanvas ? canvas->rendererStatus() : "MISSING_CANVAS";
    const QString requested = qEnvironmentVariable("BOARDSI_ARTWORK_RENDERER")
                                 .trimmed().toLower();
    const bool forcedCpu = requested == "cpu";
    bool actualGlViewport = false;
#ifdef BOARDSI_OPENGL_VIEWPORT
    if (validCanvas)
        actualGlViewport = qobject_cast<QOpenGLWidget *>(canvas->viewport()) != nullptr;
#endif
    const bool policy = validCanvas && canvas->rendererPolicy() == "GPU_PREFERRED" &&
                        window.importPanel()->imported()->rendererPolicy() == "GPU_PREFERRED";
    const bool softwareClassifier =
        SyntheticArtworkCanvas::isSoftwareRendererLabel("Apple Software Renderer") &&
        SyntheticArtworkCanvas::isSoftwareRendererLabel("llvmpipe (LLVM 15)") &&
        SyntheticArtworkCanvas::isSoftwareRendererLabel("SwiftShader Device") &&
        SyntheticArtworkCanvas::isSoftwareRendererLabel("Microsoft Basic Render Driver") &&
        !SyntheticArtworkCanvas::isSoftwareRendererLabel("Apple M3") &&
        !SyntheticArtworkCanvas::isSoftwareRendererLabel("Mesa Intel(R) Graphics") &&
        !SyntheticArtworkCanvas::isSoftwareRendererLabel("NVIDIA GeForce RTX 4070") &&
        SyntheticArtworkCanvas::isSoftwareRendererLabel("OpenSWR") &&
        !SyntheticArtworkCanvas::isKnownHardwareRendererLabel("OpenSWR") &&
        !SyntheticArtworkCanvas::isKnownHardwareRendererLabel("Unknown adapter") &&
        !SyntheticArtworkCanvas::isKnownHardwareRendererLabel("Apple Software Renderer") &&
        SyntheticArtworkCanvas::isKnownHardwareRendererLabel("Apple M3") &&
        SyntheticArtworkCanvas::isKnownHardwareRendererLabel("NVIDIA GeForce RTX 4070") &&
        SyntheticArtworkCanvas::isKnownHardwareRendererLabel("Mesa Intel(R) Graphics");
    const bool mode = forcedCpu ? (status == "CPU_FORCED" && !actualGlViewport) :
        ((status.startsWith("CPU_FALLBACK_") && !actualGlViewport) ||
         (status == "GPU_OPENGL_ACTIVE" && actualGlViewport));
    // Force first display of the empty Imported tab; the renderer update
    // must not turn an empty view into a false "IMPORTED PARTIAL" state.
    auto *imported = window.importPanel()->imported();
    auto *tabs = window.importPanel()->artworkTabs();
    tabs->setCurrentWidget(imported);
    QEventLoop emptyLoop;
    QTimer::singleShot(120, &emptyLoop, &QEventLoop::quit);
    emptyLoop.exec();
    const bool emptyImportStatus = imported->summaryText().contains("No imported PCB") &&
        !imported->summaryText().contains("IMPORTED PARTIAL") &&
        imported->padCount() == 0 && imported->segmentCount() == 0 &&
        imported->viaCount() == 0;
    tabs->setCurrentIndex(0);
    // Pending contexts are NOT GPU results, regardless of GL availability.
    const bool completed = status == "GPU_OPENGL_ACTIVE" ||
                           status.startsWith("CPU_");
    const bool passed = policy && mode && completed && softwareClassifier && emptyImportStatus;
    QJsonObject record{
        {"schema", "boardsi-preview-renderer-policy-v1"},
        {"pass", passed},
        {"default_renderer_policy", "GPU_PREFERRED"},
        {"renderer_setting", requested.isEmpty() ? QString("auto") : requested},
        {"synthetic_renderer_status", status},
        {"imported_renderer_status", window.importPanel()->imported()->rendererStatus()},
        {"actual_gl_viewport", actualGlViewport},
        {"gpu_frame_confirmed", status == "GPU_OPENGL_ACTIVE"},
        {"software_driver_classification_verified", softwareClassifier},
        {"empty_imported_view_preserved", emptyImportStatus},
        {"gpu_adapter", validCanvas ? canvas->rendererName() : QString()},
        {"source_sha", qEnvironmentVariable("BOARDSI_SOURCE_HEAD_SHA")},
        {"native_backend", QGuiApplication::platformName()},
        {"host_arch", QSysInfo::currentCpuArchitecture()},
        {"elapsed_ms", clock.elapsed()},
        {"scope", "GPU-first Qt OpenGL viewport policy only, no GPU throughput or SI claims"}
    };
    QFile evidence("qt-preview-renderer-results.json");
    if (!evidence.open(QIODevice::WriteOnly) ||
        evidence.write(QJsonDocument(record).toJson(QJsonDocument::Indented)) < 1) return 2;
    qInfo().noquote() << QJsonDocument(record).toJson(QJsonDocument::Compact);
    return passed ? 0 : 1;
}


// A_016 native GUI end-to-end: real Rust V6 transport -> CPU + optional RHI.
// The outline/cutout is mechanical artwork, NEVER electrical connectivity.
static int runOutlineSmoke(PreviewWindow &window, const QString &fixture) {
    QElapsedTimer clock;
    clock.start();
    bool passed = false;
    QString failure;
    bool rhiChecked = false, rhiExact = false;
    QEventLoop loop;
    if (!window.openCandidate(fixture)) {
        failure = "A_016 fixture/importer unavailable";
    } else {
        QTimer tick;
        QObject::connect(&tick, &QTimer::timeout, &loop, [&] {
            const QString status = window.importPanel()->importStatus();
            if (status.startsWith("FAILED") || status.startsWith("CANCELLED")) {
                failure = "A_016 import failed: " + status;
                loop.quit();
                return;
            }
            if (!status.startsWith("PARTIAL")) return;
            auto *panel = window.importPanel()->imported();
            auto *scene = panel->findChild<QGraphicsScene *>();
            int boardEdges = 0, cutoutEdges = 0;
            bool outerExact = false, cutExact = false;
            const auto near = [](qreal a, qreal b) { return qAbs(a - b) < 0.000001; };
            if (scene) for (QGraphicsItem *item : scene->items()) {
                auto *line = qgraphicsitem_cast<QGraphicsLineItem *>(item);
                if (!line) continue;
                const QString kind = item->data(1).toString();
                const QLineF p = line->line();
                if (kind == "Board Outline (not copper)") {
                    ++boardEdges;
                    if (near(p.x1(), 2.54) && near(p.y1(), -5.08) &&
                        near(p.x2(), 12.70) && near(p.y2(), -5.08))
                        outerExact = true;
                }
                if (kind == "Board Cutout (not copper)") {
                    ++cutoutEdges;
                    if (near(p.x1(), 5.08) && near(p.y1(), -7.62) &&
                        near(p.x2(), 7.62) && near(p.y2(), -7.62))
                        cutExact = true;
                }
            }
            const bool counts = panel->outlineCount() == 8 &&
                panel->segmentCount() == 1 && boardEdges == 4 && cutoutEdges == 4 &&
                status.contains("8 outline edges") &&
                window.displayedProperties().contains("Board outline/cutout straight edges: 8");
            // Net/layer filtering must not turn mechanical boundaries into copper.
            const bool netSelected = panel->selectNet("NET_A");
            auto *toggle = window.findChild<QPushButton *>("importedLayerToggle");
            bool independent = netSelected && toggle;
            if (independent) {
                toggle->click();
                for (QGraphicsItem *item : scene->items()) {
                    if (item->data(1).toString().startsWith("Board "))
                        independent &= item->isVisible();
                }
                toggle->click();
            }
#ifdef BOARDSI_RHI_ARTWORK
            if (auto *rhi = panel->rhiViewForTest();
                rhi && panel->rhiCanvasActiveForTest()) {
                rhiChecked = true;
                auto *item = rhi->itemForTest();
                rhiExact = item->outlineCountForTest() == 8 &&
                    item->dispatchOutlinePickForTest(0) &&
                    window.displayedProperties().contains("Board Outline") &&
                    item->containsExactOutlineForTest(false,
                        2540000, 5080000, 12700000, 5080000) &&
                    item->containsExactOutlineForTest(true,
                        5080000, 7620000, 7620000, 7620000) &&
                    item->outlineFitBoundsForTest();
            }
#endif
            passed = counts && outerExact && cutExact && independent &&
                (!rhiChecked || rhiExact);
            if (!passed) failure = "A_016 outline geometry/count/RHI or filter mismatch";
            loop.quit();
        });
        QTimer::singleShot(15000, &loop, &QEventLoop::quit);
        tick.start(20);
        loop.exec();
        tick.stop();
        if (!passed && failure.isEmpty()) failure = "A_016 outline smoke timeout";
    }
    const QJsonObject result{
        {"schema", "boardsi-preview-p2g-outline-smoke-v1"},
        {"pass", passed}, {"failure", failure}, {"elapsed_ms", clock.elapsed()},
        {"source_sha", qEnvironmentVariable("BOARDSI_SOURCE_HEAD_SHA")},
        {"native_backend", QGuiApplication::platformName()},
        {"host_arch", QSysInfo::currentCpuArchitecture()},
        {"rhi_source_checked", rhiChecked},
        {"rhi_exact_boundary_points", rhiExact},
        {"scope", "public synthetic closed straight BOARD/CUTOUT; source and SI NOT_VERIFIED"}
    };
    QFile receipt("qt-preview-p2g-outline-results.json");
    if (!receipt.open(QIODevice::WriteOnly) ||
        receipt.write(QJsonDocument(result).toJson(QJsonDocument::Indented)) < 1) return 2;
    qInfo().noquote() << QJsonDocument(result).toJson(QJsonDocument::Compact);
    return passed ? 0 : 1;
}


// A_032_1: exercise a real QProcess stderr stream rather than only
// decoding an in-memory test vector. The subprocess is a public temporary
// Python fixture; no proprietary board, network, or extra permissions.
static bool a032RejectsOverflowFromRealWorkerProcess() {
    QString python = QStandardPaths::findExecutable("python3");
    if (python.isEmpty()) python = QStandardPaths::findExecutable("python");
    if (python.isEmpty()) return false;
    QTemporaryFile mock(QDir::tempPath() + "/boardsi-a032-stderr-XXXXXX.py");
    if (!mock.open()) return false;
    const QByteArray program = R"py(
import sys
sys.stdout.write("BOARDSI_P2A_PARTIAL_V1|V9.4-MILS|1\nL|1|TOP\nT|1|NET_A|0|0|2540|0|254\nEND|1|0|CANONICAL_PARTIAL|SI_NOT_RUN\n")
sys.stderr.write("BOARDSI_CONTACT_AUDIT_V1|1|0|CONFLICT_DETAIL_NOT_EXPOSED|LOCAL_ENDPOINT_ONLY\n" + " " * 300)
sys.stdout.flush()
sys.stderr.flush()
)py";
    if (mock.write(program) != program.size() || !mock.flush()) return false;
    mock.close();
    PreviewImportPanel panel(python);
    QEventLoop loop;
    panel.setStatusCallback([&loop](const QString &status) {
        if (status.startsWith("FAILED") || status.startsWith("PARTIAL"))
            loop.quit();
    });
    if (!panel.openPath(mock.fileName())) return false;
    QTimer::singleShot(5000, &loop, &QEventLoop::quit);
    loop.exec();
    const bool rejected = panel.importStatus() ==
        "FAILED / INVALID_CONTACT_AUDIT / NOTHING IMPORTED" &&
        !panel.showingImported();
    panel.stop();
    return rejected;
}

// P2-H: independent native import -> V7 -> Qt CPU/RHI circle acceptance.
static int runCircleSmoke(PreviewWindow &window, const QString &fixture) {
    QElapsedTimer clock; clock.start();
    bool passed=false, rhiChecked=false, rhiExact=false;
    QString failure;
    // Real strict decoder must refuse truncated V7 trailers before indexing.
    const QByteArray transportPrefix=
        "BOARDSI_P2H_PARTIAL_V7|V9.4-MILS|1\n"
        "L|1|TOP\n"
        "C|OUTER|BOARD|0|0|2540\n";
    const bool malformedTransportRejected=
        PreviewImportPanel::validTransportForTest(
            transportPrefix+"END|0|0|0|0|1|0|1|CANONICAL_PARTIAL|SI_NOT_RUN\n") &&
        !PreviewImportPanel::validTransportForTest(
            transportPrefix+"END|0|0|0|0\n");
    // A_032: a separate bounded success-audit protocol must not accept
    // forged counts, extra fields or an unversioned message.
    const bool contactAuditTransport =
        PreviewImportPanel::validContactAuditForTest(
            "BOARDSI_CONTACT_AUDIT_V1|2|1|CONFLICT_DETAIL_NOT_EXPOSED|LOCAL_ENDPOINT_ONLY\n") &&
        !PreviewImportPanel::validContactAuditForTest(
            "BOARDSI_CONTACT_AUDIT_V1|X|1|CONFLICT_DETAIL_NOT_EXPOSED|LOCAL_ENDPOINT_ONLY\n") &&
        !PreviewImportPanel::validContactAuditForTest(
            "BOARDSI_CONTACT_AUDIT_V1|2|1|CONFLICT_DETAIL_NOT_EXPOSED|FULL_BOARD_VERIFIED\n");
    // Exercise the very same chunk collector used by the real QProcess
    // handler. Decoder-only tests cannot see truncated stderr.
    const QByteArray canonicalAudit =
        "BOARDSI_CONTACT_AUDIT_V1|2|1|CONFLICT_DETAIL_NOT_EXPOSED|LOCAL_ENDPOINT_ONLY\n";
    const QByteArray paddedAudit = canonicalAudit +
        QByteArray(256 - canonicalAudit.size(), ' ');
    const bool contactAuditChunkCollection =
        PreviewImportPanel::validContactAuditChunksForTest(
            {canonicalAudit.left(17), canonicalAudit.mid(17)}) &&
        PreviewImportPanel::validContactAuditChunksForTest(
            {paddedAudit.left(127), paddedAudit.mid(127)}) &&
        !PreviewImportPanel::validContactAuditChunksForTest(
            {paddedAudit.left(127), paddedAudit.mid(127), QByteArray(" ")}) &&
        !PreviewImportPanel::validContactAuditChunksForTest(
            {canonicalAudit, QByteArray(257, ' ')});
    const bool realProcessOverflowRejected = a032RejectsOverflowFromRealWorkerProcess();
    bool overflowCircleRejected=false;
    QEventLoop loop;
    if (!window.openCandidate(fixture)) {
        failure="A_017 fixture/importer unavailable";
    } else {
        QTimer tick;
        QObject::connect(&tick,&QTimer::timeout,&loop,[&] {
            const QString status=window.importPanel()->importStatus();
            if(status.startsWith("FAILED") || status.startsWith("CANCELLED")) {
                failure="A_017 import failed: "+status;loop.quit();return;
            }
            if(!status.startsWith("PARTIAL")) return;
            auto *panel=window.importPanel()->imported();
            auto *scene=panel->findChild<QGraphicsScene *>();
            int outer=0,cut=0; bool outerExact=false,cutExact=false;
            if(scene) for(QGraphicsItem *obj:scene->items()) {
                auto *ellipse=qgraphicsitem_cast<QGraphicsEllipseItem *>(obj);
                if(!ellipse) continue;
                const auto kind=obj->data(1).toString();
                const QRectF box=ellipse->rect();
                const auto nearPoint=[](qreal x,qreal y) {
                    return qAbs(x-y)<0.000001;
                };
                if(kind.contains("Board Outline MAIN_CIRCLE")) {
                    ++outer;
                    outerExact=nearPoint(box.x(),2.54) &&
                               nearPoint(box.y(),-10.16) &&
                               nearPoint(box.width(),10.16) &&
                               nearPoint(box.height(),10.16);
                }
                if(kind.contains("Board Cutout INNER_CIRCLE")) {
                    ++cut;
                    cutExact=nearPoint(box.x(),6.35) &&
                             nearPoint(box.y(),-6.35) &&
                             nearPoint(box.width(),2.54) &&
                             nearPoint(box.height(),2.54);
                }
            }
            ImportedCircle overflowCircle;
            overflowCircle.name="BAD_OVERFLOW"; overflowCircle.radius_nm=9223372036854775680LL;
            overflowCircle.cx_nm=9223372036854775680LL;
            overflowCircle.cy_nm=9223372036854775680LL;
            overflowCircleRejected=!panel->load(1,0,{}, {}, {}, {}, {},
                                                {overflowCircle}) &&
                                   panel->circleCount()==2;
            const bool counts=panel->circleCount()==2 && panel->outlineCount()==0 &&
                panel->segmentCount()==0 && outer==1 && cut==1 &&
                status.contains("2 circles") &&
                window.displayedProperties().contains("analytical circles: 2");
            // Mechanical artwork cannot disappear with no nets or hidden copper.
            auto *toggle=window.findChild<QPushButton *>("importedLayerToggle");
            bool independent=(toggle!=nullptr);
            if(independent) {
                toggle->click();
                for(auto *obj:scene->items())
                    if(obj->data(1).toString().startsWith("Board "))
                        independent &= obj->isVisible();
                toggle->click();
            }
#ifdef BOARDSI_RHI_ARTWORK
            if(auto *rhi=panel->rhiViewForTest();
               rhi && panel->rhiCanvasActiveForTest()) {
                rhiChecked=true;
                auto *item=rhi->itemForTest();
                rhiExact=item->circleCountForTest()==2 &&
                         item->circleFitBoundsForTest() &&
                         item->dispatchCirclePickForTest(0) &&
                         window.displayedProperties().contains("MAIN_CIRCLE");
            }
#endif
            passed=counts && outerExact && cutExact && independent &&
                   malformedTransportRejected && overflowCircleRejected &&
                   contactAuditTransport && contactAuditChunkCollection &&
                   realProcessOverflowRejected && (!rhiChecked || rhiExact);
            if(!passed) failure="A_017 circle geometry/count/RHI/pick mismatch";
            loop.quit();
        });
        QTimer::singleShot(15000,&loop,&QEventLoop::quit);
        tick.start(20);loop.exec();tick.stop();
        if(!passed && failure.isEmpty()) failure="A_017 circle smoke timeout";
    }
    const QJsonObject result{
        {"schema","boardsi-preview-p2h-circle-smoke-v1"},
        {"pass",passed},{"failure",failure},{"elapsed_ms",clock.elapsed()},
        {"source_sha",qEnvironmentVariable("BOARDSI_SOURCE_HEAD_SHA")},
        {"native_backend",QGuiApplication::platformName()},
        {"host_arch",QSysInfo::currentCpuArchitecture()},
        {"rhi_source_checked",rhiChecked},{"rhi_circle_fit_and_pick",rhiExact},
        {"v7_truncated_end_rejected",malformedTransportRejected},
        {"v7_overflow_circle_rejected",overflowCircleRejected},
        {"a032_bounded_contact_audit_decode",contactAuditTransport},
        {"a032_bounded_stderr_chunk_collector",contactAuditChunkCollection},
        {"a032_real_qprocess_stderr_overflow_rejected",realProcessOverflowRejected},
        {"scope","public synthetic V9.4 even-grid circular BOARD and BRDCIR; SI NOT_RUN"}
    };
    QFile receipt("qt-preview-p2h-circle-results.json");
    if(!receipt.open(QIODevice::WriteOnly) ||
       receipt.write(QJsonDocument(result).toJson(QJsonDocument::Indented))<1) return 2;
    qInfo().noquote()<<QJsonDocument(result).toJson(QJsonDocument::Compact);
    return passed?0:1;
}

// A_018 P2-I: actual V8 Import -> CPU/RHI analytical mechanical quarter-arcs.
static int runMixedOutlineSmoke(PreviewWindow &window, const QString &fixture) {
    QElapsedTimer clock; clock.start();
    const QByteArray malformed=
        "BOARDSI_P2I_PARTIAL_V8|V9.4-MILS|1\n"
        "L|1|TOP\n"
        "B|OUTER|TEST|0|L|0|0|2540|0\n"
        "B|OUTER|TEST|1|L|2540|0|2540|2540\n"
        "B|OUTER|TEST|2|L|2540|2540|0|0\n"
        "END|0|0|0|0\n";
    const bool truncatedV8Rejected=
        !PreviewImportPanel::validTransportForTest(malformed);
    bool passed=false,rhiChecked=false,rhiOk=false;
    bool pathOk=true, sourceCountOk=false, statusOk=false, propertiesOk=false,
         visibilityOk=false, scenePresent=false;
    int observedArcs=0,observedLines=0;
    QString failure;
    QEventLoop loop;
    if(!window.openCandidate(fixture)) {
        failure="A_018 public mixed-outline fixture unavailable";
    } else {
        QTimer tick;
        QObject::connect(&tick,&QTimer::timeout,&loop,[&] {
            const QString status=window.importPanel()->importStatus();
            if(status.startsWith("FAILED") || status.startsWith("CANCELLED")) {
                failure="A_018 import failed: "+status;loop.quit();return;
            }
            if(!status.startsWith("PARTIAL")) return;
            auto *panel=window.importPanel()->imported();
            auto *scene=panel->findChild<QGraphicsScene *>();
            int arcs=0,lines=0;
            bool coordinatesOk=true;
            if(scene) {
                for(QGraphicsItem *obj:scene->items()) {
                    auto *path=qgraphicsitem_cast<QGraphicsPathItem *>(obj);
                    if(!path || !(obj->data(1).toString().contains("MAIN_MIX") ||
                                obj->data(1).toString().contains("HOLE_MIX"))) continue;
                    const QString kind=obj->data(1).toString();
                    if(kind.contains("Arc")) {
                        ++arcs;
                        coordinatesOk &= path->path().elementCount()>2;
                    } else if(kind.contains("Line")) {
                        ++lines;
                        coordinatesOk &= path->path().elementCount()==2;
                    }
                }
            }
            observedArcs=arcs;observedLines=lines;pathOk=coordinatesOk;
            scenePresent=scene!=nullptr;
            sourceCountOk=panel->boundaryCount()==16;
            statusOk=status.contains("16 mixed boundary parts");
            propertiesOk=window.displayedProperties().contains("mixed segments: 16");
            const bool counts=scenePresent && sourceCountOk && arcs==8 &&
                lines==8 && pathOk && statusOk && propertiesOk;
            auto *toggle=window.findChild<QPushButton *>("importedLayerToggle");
            bool mechanicalVisible=toggle!=nullptr;
            if(toggle && scene) {
                toggle->click();
                for(auto *obj:scene->items()) {
                    if(obj->data(1).toString().contains("MAIN_MIX") ||
                       obj->data(1).toString().contains("HOLE_MIX"))
                        mechanicalVisible &= obj->isVisible();
                }
                toggle->click();
            }
            visibilityOk=mechanicalVisible;
#ifdef BOARDSI_RHI_ARTWORK
            if(auto *rhi=panel->rhiViewForTest();
               rhi && panel->rhiCanvasActiveForTest()) {
                rhiChecked=true;
                auto *item=rhi->itemForTest();
                rhiOk=item->boundaryCountForTest()==16 &&
                    item->boundaryFitBoundsForTest() &&
                    item->dispatchBoundaryPickForTest(1) &&
                    window.displayedProperties().contains("MAIN_MIX");
            }
#endif
            passed=counts && mechanicalVisible && truncatedV8Rejected &&
                   (!rhiChecked || rhiOk);
            if(!passed) failure="A_018 V8/CPU/RHI geometry, Fit or picking mismatch";
            loop.quit();
        });
        QTimer::singleShot(15000,&loop,&QEventLoop::quit);
        tick.start(20);loop.exec();tick.stop();
        if(!passed && failure.isEmpty()) failure="A_018 mixed outline smoke timeout";
    }
    const QJsonObject result{
        {"schema","boardsi-preview-p2i-mixed-outline-smoke-v1"},
        {"pass",passed},{"failure",failure},{"elapsed_ms",clock.elapsed()},
        {"source_sha",qEnvironmentVariable("BOARDSI_SOURCE_HEAD_SHA")},
        {"host_arch",QSysInfo::currentCpuArchitecture()},
        {"native_backend",QGuiApplication::platformName()},
        {"rhi_checked",rhiChecked},{"rhi_fit_pick",rhiOk},
        {"source_count_ok",sourceCountOk},{"status_ok",statusOk},
        {"properties_ok",propertiesOk},{"scene_present",scenePresent},
        {"cpu_path_ok",pathOk},{"mechanical_visible",visibilityOk},
        {"cpu_arc_count",observedArcs},{"cpu_line_count",observedLines},
        {"truncated_v8_rejected",truncatedV8Rejected},
        {"scope","PADS V9.4 mixed quarter-arc BOARD and BRDCLS cutout; SI NOT_RUN"}
    };
    QFile receipt("qt-preview-p2i-mixed-outline-results.json");
    if(!receipt.open(QIODevice::WriteOnly) ||
       receipt.write(QJsonDocument(result).toJson(QJsonDocument::Indented))<1) return 2;
    qInfo().noquote()<<QJsonDocument(result).toJson(QJsonDocument::Compact);
    return passed?0:1;
}

// A_015 end-to-end imported PADS V9.4 arcs: Worker -> V5 -> CPU scene.
static int runArcSmoke(PreviewWindow &window, const QString &fixture) {
    QElapsedTimer clock; clock.start();
    bool passed=false; QString failure;
    bool rhiChecked=false, rhiSweepOk=false, rhiPickOk=false;
    QEventLoop loop;
    if(!window.openCandidate(fixture)) failure="A_015 public arc fixture unavailable";
    else {
        QTimer tick;
        QObject::connect(&tick,&QTimer::timeout,&loop,[&] {
            const QString status=window.importPanel()->importStatus();
            if(status.startsWith("FAILED") || status.startsWith("CANCELLED")) {
                failure="A_015 import failed: "+status; loop.quit(); return;
            }
            if(!status.startsWith("PARTIAL"))return;
            const bool receiptHasArcs=status.contains("2 route arcs");
            auto *panel=window.importPanel()->imported();
            bool ccw=false,cw=false;
            auto *scene=panel->findChild<QGraphicsScene *>();
            if(scene) for(QGraphicsItem *item:scene->items()){
                auto *path=qgraphicsitem_cast<QGraphicsPathItem *>(item);
                if(!path)continue;
                const QString p=path->data(1).toString();
                if(p.contains("Arc trace") && p.contains("CCW") &&
                   p.contains("centre (2.540000, 2.540000)"))ccw=true;
                if(p.contains("Arc trace") && p.contains("CW") &&
                   !p.contains("CCW"))cw=true;
            }
            const bool selected=panel->selectArc(0);
            const bool props=window.displayedProperties().contains("Arc trace") &&
                             window.displayedProperties().contains("SI NOT_RUN");
#ifdef BOARDSI_RHI_ARTWORK
            if(auto *rhi=panel->rhiViewForTest();
               rhi && panel->rhiCanvasActiveForTest()) {
                rhiChecked=true;
                auto *item=rhi->itemForTest();
                rhiSweepOk=item->arcSweepForTest(0,false) &&
                            item->arcSweepForTest(1,true);
                // This dispatch exercises the RHI item's real event hit-test
                // and onPicked callback rather than selecting the hidden scene.
                rhiPickOk=item->dispatchArcPickForTest(0) &&
                          window.displayedProperties().contains("Arc trace");
            }
#endif
            passed=panel->arcCount()==2 && panel->segmentCount()==1 &&
                   receiptHasArcs && ccw && cw && selected && props &&
                   (!rhiChecked || (rhiSweepOk && rhiPickOk));
            if(!passed)failure="A_015 geometry/count/provenance/selection mismatch";
            loop.quit();
        });
        QTimer::singleShot(15000,&loop,&QEventLoop::quit);
        tick.start(20);loop.exec();tick.stop();
        if(!passed && failure.isEmpty())failure="A_015 arc smoke timed out";
    }
    QJsonObject report{{"schema","boardsi-preview-p2f-arc-smoke-v1"},
       {"pass",passed},{"failure",failure},{"elapsed_ms",clock.elapsed()},
       {"source_sha",qEnvironmentVariable("BOARDSI_SOURCE_HEAD_SHA")},
       {"native_backend",QGuiApplication::platformName()},
       {"host_arch",QSysInfo::currentCpuArchitecture()},
       {"rhi_arc_gate_checked",rhiChecked},
       {"rhi_arc_sweep_pass",rhiSweepOk},
       {"rhi_arc_pick_dispatch_pass",rhiPickOk},
       {"scope","public synthetic exact route arcs; connectivity NOT_VERIFIED; SI NOT_RUN"}};
    QFile receipt("qt-preview-p2f-arc-results.json");
    if(!receipt.open(QIODevice::WriteOnly) ||
       receipt.write(QJsonDocument(report).toJson(QJsonDocument::Indented))<1)return 2;
    qInfo().noquote()<<QJsonDocument(report).toJson(QJsonDocument::Compact);
    return passed?0:1;
}

static int runPadSmoke(PreviewWindow &window, const QString &fixture) {
    QElapsedTimer clock;
    clock.start();
    QString failure;
    bool passed = false;
    QEventLoop loop;
    if (!window.openCandidate(fixture)) {
        failure = "P2-C synthetic component pad fixture unavailable";
    } else {
        QTimer tick;
        QObject::connect(&tick, &QTimer::timeout, &loop, [&] {
            const QString status = window.importPanel()->importStatus();
            if (status.startsWith("FAILED") || status.startsWith("CANCELLED")) {
                failure = "P2-C import failed: " + status;
                loop.quit();
            } else if (status.startsWith("PARTIAL")) {
                auto *panel = window.importPanel()->imported();
                auto *scene = panel->findChild<QGraphicsScene *>();
                const auto near = [](qreal a, qreal b) {
                    return qAbs(a-b) < 0.000001;
                };
                bool roundOK = false, squareOK = false;
                if (scene) for (QGraphicsItem *item : scene->items()) {
                    const QString details = item->data(1).toString();
                    if (details.contains("Pad U1.1")) {
                        auto *circle = qgraphicsitem_cast<QGraphicsEllipseItem *>(item);
                        if (circle) {
                            const QRectF actual = circle->rect();
                            roundOK = near(actual.center().x(), 5.08) &&
                                      near(actual.center().y(), -7.62) &&
                                      near(actual.width(), 1.016) && near(actual.height(), 1.016);
                        }
                    } else if (details.contains("Pad U1.2")) {
                        auto *rect = qgraphicsitem_cast<QGraphicsRectItem *>(item);
                        if (rect) {
                            const QRectF actual = rect->rect();
                            squareOK = near(actual.center().x(), 5.08) &&
                                       near(actual.center().y(), -10.16) &&
                                       near(actual.width(), 0.762) && near(actual.height(), 0.762);
                        }
                    }
                }
                const bool selected = panel->selectPad(1);
                const bool props = window.displayedProperties().contains("Pad U1.2") &&
                                   window.displayedProperties().contains("net NOT_VERIFIED") &&
                                   window.displayedProperties().contains("Component SMD pads: 2");
                const bool count = panel->padCount() == 2 && panel->segmentCount() == 1;
                passed = count && roundOK && squareOK && selected && props;
                if (!passed) failure = "P2-C scene geometry/selection/provenance mismatch";
                loop.quit();
            }
        });
        QTimer::singleShot(15000, &loop, &QEventLoop::quit);
        tick.start(20);
        loop.exec();
        tick.stop();
        if (!passed && failure.isEmpty()) failure = "P2-C smoke timed out";
    }
    QJsonObject report{
        {"schema", "boardsi-preview-p2c-pad-smoke-v1"},
        {"pass", passed}, {"failure", failure}, {"elapsed_ms", clock.elapsed()},
        {"source_sha", qEnvironmentVariable("BOARDSI_SOURCE_HEAD_SHA")},
        {"native_backend", QGuiApplication::platformName()},
        {"host_arch", QSysInfo::currentCpuArchitecture()},
        {"scope", "public synthetic top-only SMD round/square; net NOT_VERIFIED; SI NOT_RUN"}
    };
    QFile receipt("qt-preview-p2c-pad-results.json");
    if (!receipt.open(QIODevice::WriteOnly) ||
        receipt.write(QJsonDocument(report).toJson(QJsonDocument::Indented)) < 1) return 2;
    qInfo().noquote() << QJsonDocument(report).toJson(QJsonDocument::Compact);
    return passed ? 0 : 1;
}


static int runRectSmoke(PreviewWindow &window, const QString &fixture) {
    QElapsedTimer clock;
    clock.start();
    bool passed = false;
    QString failure;
    QEventLoop loop;
    if (!window.openCandidate(fixture)) {
        failure = "P2-D RF synthetic fixture unavailable";
    } else {
        QTimer tick;
        QObject::connect(&tick, &QTimer::timeout, &loop, [&] {
            const QString status = window.importPanel()->importStatus();
            if (status.startsWith("FAILED") || status.startsWith("CANCELLED")) {
                failure = "RF import failed: " + status;
                loop.quit();
            } else if (status.startsWith("PARTIAL")) {
                auto *panel = window.importPanel()->imported();
                auto *scene = panel->findChild<QGraphicsScene *>();
                const auto near = [](qreal a, qreal b) { return qAbs(a - b) < 0.000001; };
                struct ExpectedPad { const char *label; qreal x, y, w, h; };
                // Independent axis-aligned expectations in mm (not from the importer).
                const ExpectedPad expected[] = {
                    {"Pad U0.1",  5.08, -7.62, 2.032, 0.762},
                    {"Pad U0.2",  7.62, -7.62, 0.762, 2.032},
                    {"Pad U1.1", 10.16, -7.62, 0.762, 2.032},
                    {"Pad U1.2", 10.16,-10.16, 2.032, 0.762},
                    {"Pad U2.1", 15.24, -7.62, 2.032, 0.762},
                    {"Pad U2.2", 12.70, -7.62, 0.762, 2.032},
                    {"Pad U3.1", 20.32, -7.62, 0.762, 2.032},
                    {"Pad U3.2", 20.32, -5.08, 2.032, 0.762}
                };
                bool geometry = scene && scene->items().size() == 8;
                if (geometry) for (const auto &want : expected) {
                    bool found = false;
                    for (QGraphicsItem *item : scene->items()) {
                        auto *rect = qgraphicsitem_cast<QGraphicsRectItem *>(item);
                        if (!rect || !item->data(1).toString().contains(want.label)) continue;
                        const QRectF actual = rect->rect();
                        if (near(actual.center().x(), want.x) &&
                            near(actual.center().y(), want.y) &&
                            near(actual.width(), want.w) &&
                            near(actual.height(), want.h) &&
                            item->data(1).toString().contains("net NOT_VERIFIED")) found = true;
                    }
                    if (!found) { geometry = false; break; }
                }
                const bool counts = panel->padCount() == 8 &&
                                    panel->segmentCount() == 0 && panel->viaCount() == 0;
                const bool selected = panel->selectPad(0) &&
                    window.displayedProperties().contains("Pad U0.1") &&
                    window.displayedProperties().contains("Component SMD pads: 8") &&
                    window.displayedProperties().contains("Source: IMPORTED PARTIAL") &&
                    !window.displayedProperties().contains("NOTHING IMPORTED");
                auto *toggle = window.findChild<QPushButton *>("importedLayerToggle");
                bool visibility = false;
                if (toggle && scene) {
                    toggle->click();
                    bool allHidden = true;
                    for (QGraphicsItem *item : scene->items()) allHidden &= !item->isVisible();
                    toggle->click();
                    bool allShown = true;
                    for (QGraphicsItem *item : scene->items()) allShown &= item->isVisible();
                    visibility = allHidden && allShown;
                }
                const bool legacyRotationUnknown = panel->selectPad(2) &&
                    window.displayedProperties().contains("rotation NOT_VERIFIED");
                passed = geometry && counts && selected && visibility && legacyRotationUnknown;
                if (!passed) failure = "RF geometry / pad-only Properties / layer visibility mismatch";
                loop.quit();
            }
        });
        QTimer::singleShot(15000, &loop, &QEventLoop::quit);
        tick.start(20);
        loop.exec();
        tick.stop();
        if (!passed && failure.isEmpty()) failure = "RF GUI smoke timed out";
    }
    QJsonObject report{
        {"schema", "boardsi-preview-p2d-rect-smoke-v1"},
        {"pass", passed}, {"failure", failure}, {"elapsed_ms", clock.elapsed()},
        {"source_sha", qEnvironmentVariable("BOARDSI_SOURCE_HEAD_SHA")},
        {"native_backend", QGuiApplication::platformName()},
        {"host_arch", QSysInfo::currentCpuArchitecture()},
        {"scope", "public RF pad-only orthogonal 0/90 and part 0/90/180/270; SI NOT_RUN"}
    };
    QFile receipt("qt-preview-p2d-rect-results.json");
    if (!receipt.open(QIODevice::WriteOnly) ||
        receipt.write(QJsonDocument(report).toJson(QJsonDocument::Indented)) < 1) return 2;
    qInfo().noquote() << QJsonDocument(report).toJson(QJsonDocument::Compact);
    return passed ? 0 : 1;
}


static int runBottomSmoke(PreviewWindow &window, const QString &fixture) {
    QElapsedTimer clock;
    clock.start();
    bool passed = false;
    QString failure;
    bool rhiViewChecked = false, rhiFrame = false, softwareCpuFallback = false;
    bool rhiCpuFallback = false;
    QEventLoop loop;
    if (!window.openCandidate(fixture)) {
        failure = "P2-E public bottom fixture unavailable";
    } else {
        QTimer tick;
        QObject::connect(&tick, &QTimer::timeout, &loop, [&] {
            const QString status = window.importPanel()->importStatus();
            if (status.startsWith("FAILED") || status.startsWith("CANCELLED")) {
                failure = "P2-E import failed: " + status;
                loop.quit();
            } else if (status.startsWith("PARTIAL")) {
                auto *panel = window.importPanel()->imported();
#ifdef BOARDSI_RHI_ARTWORK
                const bool softwareRequest = BoardSiRhiView::softwareRendererRequested();
                const bool cpuRequest =
                    qEnvironmentVariable("BOARDSI_ARTWORK_RENDERER").trimmed().toLower()=="cpu";
                const bool nativeRhiTest = !softwareRequest && !cpuRequest &&
                    QGuiApplication::platformName() != "offscreen" &&
                    QGuiApplication::platformName() != "minimal";
                auto *rhi = panel->rhiViewForTest();
                if (nativeRhiTest) {
                    if (!rhi) {
                        failure = "Qt Quick-enabled imported artwork lacks RHI view";
                        loop.quit(); return;
                    }
                    const QString renderState = rhi->status();
                    if (renderState.startsWith("RHI_PENDING_FRAME")) return;
                    if (renderState == "CPU_FALLBACK_RHI_SOFTWARE_D3D11_ADAPTER") {
                        // This is the ONLY acceptable native GPU test fallback:
                        // render-thread DXGI proved the actual D3D11 adapter
                        // was software (e.g. WARP). No-frame, device error and
                        // missing adapter proof are real integration failures.
                        rhiCpuFallback = !panel->rhiCanvasActiveForTest() &&
                            panel->rendererStatus().startsWith("CPU_");
                        if (!rhiCpuFallback) {
                            failure = "Confirmed WARP did not activate CPU artwork";
                            loop.quit(); return;
                        }
                    } else if (renderState.startsWith("CPU_FALLBACK_RHI_")) {
                        failure = "Uncertified RHI failure may not PASS: " + renderState;
                        loop.quit(); return;
                    } else if (renderState.startsWith("RHI_FRAME_") &&
                               panel->rhiCanvasActiveForTest()) {
                        rhiFrame = true;
                    } else {
                        failure = "Imported RHI has no valid frame: " + renderState;
                        loop.quit(); return;
                    }
                } else if (softwareRequest) {
                    softwareCpuFallback = !rhi && panel->rendererStatus().startsWith("CPU_");
                    if (!softwareCpuFallback) {
                        failure = "Qt software RHI request did not force CPU";
                        loop.quit(); return;
                    }
                }
#endif
                auto *scene = panel->findChild<QGraphicsScene *>();
                const auto near = [](qreal a, qreal b) { return qAbs(a - b) < 0.000001; };
                struct Expected { const char *label; qreal x,y,w,h; int layer,rotation; };
                // Independently expected PADS top-view geometry, in mm.
                const Expected expected[] = {
                    {"Pad U0.1", 5.08,-7.62,2.032,0.762,4,0},
                    {"Pad U0.2", 2.54,-7.62,0.762,2.032,4,0},
                    {"Pad U1.1",10.16,-7.62,0.762,2.032,4,90},
                    {"Pad U1.2",10.16,-10.16,2.032,0.762,4,90},
                    {"Pad U2.1",15.24,-7.62,2.032,0.762,4,180},
                    {"Pad U2.2",17.78,-7.62,0.762,2.032,4,180},
                    {"Pad U3.1",20.32,-7.62,0.762,2.032,4,270},
                    {"Pad U3.2",20.32,-5.08,2.032,0.762,4,270},
                    {"Pad U4.1",25.40,-7.62,2.032,0.762,1,0},
                    {"Pad U4.2",27.94,-7.62,0.762,2.032,1,0}
                };
                bool geometry = scene && scene->items().size() == 10;
                if (geometry) for (const auto &want : expected) {
                    bool found = false;
                    for (QGraphicsItem *item : scene->items()) {
                        auto *rect = qgraphicsitem_cast<QGraphicsRectItem *>(item);
                        if (!rect || !item->data(1).toString().contains(want.label)) continue;
                        const QRectF r = rect->rect();
                        const QString d = item->data(1).toString();
                        if (near(r.center().x(),want.x) && near(r.center().y(),want.y) &&
                            near(r.width(),want.w) && near(r.height(),want.h) &&
                            d.contains(QString("layer %1").arg(want.layer)) &&
                            d.contains(QString("rotation %1 deg").arg(want.rotation)) &&
                            d.contains(want.layer == 4 ? "side Bottom" : "side Top") &&
                            d.contains("net NOT_VERIFIED"))
                            found = true;
                    }
                    if (!found) { geometry = false; break; }
                }
                bool rhiGeometry = true, rhiPicking = true;
#ifdef BOARDSI_RHI_ARTWORK
                if (rhiFrame) {
                    auto *item = panel->rhiViewForTest()->itemForTest();
                    rhiViewChecked = item && item->primitiveCount()==10 &&
                                     item->visiblePadCount()==10;
                    rhiGeometry = rhiViewChecked;
                    if (rhiGeometry) for (const auto &want : expected) {
                        const QStringList id=QString::fromLatin1(want.label).mid(4).split('.');
                        if (id.size()!=2 || !item->containsExactPad(id.at(0),id.at(1),
                                want.layer,want.rotation,qRound64(want.x*1e6),
                                qRound64(-want.y*1e6),qRound64(want.w*1e6),
                                qRound64(want.h*1e6))) {
                            rhiGeometry=false; break;
                        }
                    }
                    if (rhiGeometry) {
                        const QPointF at=item->screenPointForTest(2540000,7620000);
                        // Seven-argument Qt 6 constructor: explicit local,
                        // scene and global positions, no deprecated overload.
                        QMouseEvent press(QEvent::MouseButtonPress,at,at,at,
                                         Qt::LeftButton,Qt::LeftButton,Qt::NoModifier);
                        QMouseEvent release(QEvent::MouseButtonRelease,at,at,at,
                                           Qt::LeftButton,Qt::NoButton,Qt::NoModifier);
                        QCoreApplication::sendEvent(item,&press);
                        QCoreApplication::sendEvent(item,&release);
                        rhiPicking=window.displayedProperties().contains("Pad U0.2") &&
                                   window.displayedProperties().contains("side Bottom");
                    }
                }
#endif
                const bool selected = panel->selectPad(1) &&
                    window.displayedProperties().contains("Pad U0.2") &&
                    window.displayedProperties().contains("side Bottom") &&
                    window.displayedProperties().contains("Top SMD: 2  Bottom SMD: 8");
                auto *layers = window.findChild<QComboBox *>("importedLayerSelect");
                auto *toggle = window.findChild<QPushButton *>("importedLayerToggle");
                bool visibility = false;
                if (layers && toggle && scene) {
                    const int index = layers->findData(4);
                    if (index >= 0) {
                        layers->setCurrentIndex(index);
                        toggle->click();
                        int count = 0;
                        for (auto *item : scene->items()) if (item->isVisible()) ++count;
                        const bool onlyTop = count == 2;
#ifdef BOARDSI_RHI_ARTWORK
                        if (rhiFrame) rhiGeometry = rhiGeometry &&
                            panel->rhiViewForTest()->itemForTest()->visiblePadCount()==2;
#endif
                        toggle->click();
                        count = 0;
                        for (auto *item : scene->items()) if (item->isVisible()) ++count;
                        visibility = onlyTop && count == 10;
#ifdef BOARDSI_RHI_ARTWORK
                        if (rhiFrame) rhiGeometry = rhiGeometry &&
                            panel->rhiViewForTest()->itemForTest()->visiblePadCount()==10;
#endif
                    }
                }
                passed = geometry && selected && visibility && rhiGeometry && rhiPicking &&
                         panel->padCount() == 10 && panel->segmentCount() == 0 &&
                         panel->viaCount() == 0;
                if (!passed) failure = "P2-E geometry/side/selection/visibility mismatch";
                loop.quit();
            }
        });
        QTimer::singleShot(15000, &loop, &QEventLoop::quit);
        tick.start(20);
        loop.exec();
        tick.stop();
        if (!passed && failure.isEmpty()) failure = "P2-E smoke timed out";
    }
    QJsonObject report{
        {"schema", "boardsi-preview-p2e-bottom-smoke-v1"},
        {"pass", passed}, {"failure", failure}, {"elapsed_ms", clock.elapsed()},
        {"rhi_view_checked", rhiViewChecked},
        {"rhi_first_frame_confirmed", rhiFrame},
        {"software_rhi_cpu_fallback", softwareCpuFallback},
        {"rhi_cpu_fallback", rhiCpuFallback},
        {"source_sha", qEnvironmentVariable("BOARDSI_SOURCE_HEAD_SHA")},
        {"native_backend", QGuiApplication::platformName()},
        {"host_arch", QSysInfo::currentCpuArchitecture()},
        {"scope", "PADS V9.4 synthetic top/bottom orthogonal SMD, SI NOT_RUN"}
    };
    QFile receipt("qt-preview-p2e-bottom-results.json");
    if (!receipt.open(QIODevice::WriteOnly) ||
        receipt.write(QJsonDocument(report).toJson(QJsonDocument::Indented)) < 1) return 2;
    qInfo().noquote() << QJsonDocument(report).toJson(QJsonDocument::Compact);
    return passed ? 0 : 1;
}

static int runViaSmoke(PreviewWindow &window, const QString &fixture) {
    QElapsedTimer clock;
    clock.start();
    QString failure;
    bool passed = false;
    QEventLoop loop;
    if (!window.openCandidate(fixture)) {
        failure = "P2-B synthetic via fixture could not be opened";
    } else {
        QTimer tick;
        QObject::connect(&tick, &QTimer::timeout, &loop, [&] {
            const QString status = window.importPanel()->importStatus();
            if (status.startsWith("FAILED") || status.startsWith("CANCELLED")) {
                failure = "P2-B import failed: " + status;
                loop.quit();
            } else if (status.startsWith("PARTIAL")) {
                auto *panel = window.importPanel()->imported();
                const bool count = panel->viaCount() == 1 && panel->segmentCount() == 2;
                const bool net = panel->selectNet("NET_A");
                const bool selected = panel->selectVia(0);
                const bool details = window.displayedProperties().contains(
                    "Explicit round through vias: 1") &&
                    window.displayedProperties().contains("Via SIMPLEVIA") &&
                    window.displayedProperties().contains("outer 0.889000 mm") &&
                    window.displayedProperties().contains("drill 0.381000 mm");
                passed = count && net && selected && details;
                if (!passed) failure = "Via/net/Properties scene mismatch";
                loop.quit();
            }
        });
        QTimer::singleShot(15000, &loop, &QEventLoop::quit);
        tick.start(20);
        loop.exec();
        tick.stop();
        if (!passed && failure.isEmpty()) failure = "Via smoke timed out";
    }
    QJsonObject report{
        {"schema", "boardsi-preview-p2b-via-smoke-v1"},
        {"pass", passed}, {"failure", failure},
        {"elapsed_ms", clock.elapsed()},
        {"source_sha", qEnvironmentVariable("BOARDSI_SOURCE_HEAD_SHA")},
        {"native_backend", QGuiApplication::platformName()},
        {"host_arch", QSysInfo::currentCpuArchitecture()},
        {"scope", "public synthetic explicit round through-via only; SI NOT_RUN"}
    };
    QFile receipt("qt-preview-p2b-via-results.json");
    if (!receipt.open(QIODevice::WriteOnly) ||
        receipt.write(QJsonDocument(report).toJson(QJsonDocument::Indented)) < 1)
        return 2;
    qInfo().noquote() << QJsonDocument(report).toJson(QJsonDocument::Compact);
    return passed ? 0 : 1;
}

// A_014 stand-alone native Qt Quick exercise. This runs no Rust Worker or
// physical SI. Hardware ownership is explicitly NOT certified by a RHI frame.
// A_019 P2-J bounded source-model scale probe. This intentionally does NOT
// measure GPU FPS, VRAM, actual frame latency, or shipped-board throughput.
// Heavy CI runners can validate 10k/100k/1M synthetic source primitives without
// needing a physical GPU, while the native RHI smoke remains a separate gate.
static int runRhiScaleSmoke() {
    QJsonArray samples;
    bool pass = true;
    QString failure;
#ifdef BOARDSI_RHI_ARTWORK
    constexpr qint64 base = 90000000000LL;
    BoardSiRhiItem item;
    item.setWidth(800);
    item.setHeight(500);
    for (const int count : {10000, 100000, 1000000}) {
        std::vector<ImportedTrack> tracks;
        tracks.reserve(static_cast<size_t>(count));
        for (int i=0;i<count;++i) {
            ImportedTrack t;
            t.layer=1;
            t.net="SYNTHETIC";
            t.x0_nm=base+static_cast<qint64>(i%1000)*100000;
            t.y0_nm=base+static_cast<qint64>(i/1000)*100000;
            t.x1_nm=t.x0_nm+25000;
            t.y1_nm=t.y0_nm;
            t.width_nm=10000;
            tracks.push_back(t);
        }
        QElapsedTimer clock;
        clock.start();
        item.load(4,tracks,{},{});
        const qint64 loadMs=clock.elapsed();
        const QPointF a=item.localPoint(base,base);
        const QPointF b=item.localPoint(base+25000,base+50000);
        const bool exact = std::abs((b.x()-a.x())-0.025)<1e-9 &&
                           std::abs((b.y()-a.y())+0.050)<1e-9;
        const qreal projected = item.projectedHalfWidthForTest(10000);
        const int vertices = item.lineVertexCountForTest(projected);
        const bool mesh = item.lineVertexCountForTest(0.25)==6 &&
                          item.lineVertexCountForTest(1.0)==78 &&
                          (projected<=0.5 ? vertices==6 : vertices==78);
        // Regression: physical display resolution, not logical Qt pixels,
        // determines whether an otherwise subpixel cap may be omitted.
        const bool highDpi = item.lineVertexCountForTest(0.25,2.0)==6 &&
                             item.lineVertexCountForTest(0.26,2.0)==78 &&
                             item.lineVertexCountForTest(0.5,2.0)==78;
        const bool casePass=item.primitiveCount()==count && exact && mesh && highDpi &&
                            std::isfinite(projected) && projected>0;
        if(!casePass) {
            pass=false;
            failure=QString("A_019 scale source/mesh check failed at %1 objects").arg(count);
        }
        samples.append(QJsonObject{
            {"objects",count}, {"source_model_load_ms",loadMs},
            {"exact_local_coordinate",exact},
            {"screen_half_width_px",projected},
            {"nondegenerate_line_vertices",vertices},
            {"baseline_line_vertices",78},
            {"high_dpi_physical_cap_gate",highDpi},
            {"pass",casePass}
        });
    }
#else
    pass=false;
    failure="Qt Quick module not available; scale probe NOT_RUN";
#endif
    QJsonObject result{
        {"schema","boardsi-a019-rhi-model-scale-v1"},
        {"pass",pass},{"samples",samples},
        {"scope","Offline synthetic RHI model ingestion and screen-space vertex policy ONLY"},
        {"rendered_frames","NOT_RUN"}, {"gpu_fps","NOT_MEASURED"},
        {"gpu_adapter","NOT_VERIFIED"}, {"peak_rss","NOT_MEASURED"},
        {"gpu_vram","NOT_MEASURED"}, {"pick_latency_p95","NOT_MEASURED"},
        {"failure",failure}, {"source_sha",qEnvironmentVariable("BOARDSI_SOURCE_HEAD_SHA")},
        {"host_arch",QSysInfo::currentCpuArchitecture()}
    };
    QFile output("qt-preview-a019-rhi-scale-results.json");
    if(!output.open(QIODevice::WriteOnly) ||
       output.write(QJsonDocument(result).toJson(QJsonDocument::Indented))<1) return 2;
    qInfo().noquote() << QJsonDocument(result).toJson(QJsonDocument::Compact);
    return pass?0:1;
}

static int runRhiGeometrySmoke() {
    QElapsedTimer clock;
    clock.start();
    bool sourceGeometry = false;
    int count = 0;
    QString backend = "NOT_BUILT";
    bool frame = false;
    bool postLoadFrameVerified = false;
    bool fallbackConfirmed = false;
    int adapterProof = 0;
    QString failure;
#ifdef BOARDSI_RHI_ARTWORK
    constexpr qint64 base = 90000000000LL;
    std::vector<ImportedTrack> tracks;
    tracks.reserve(10000);
    for (int i=0;i<10000;++i) {
        ImportedTrack t;
        t.layer=1; t.net="SYNTHETIC";
        t.x0_nm=base+static_cast<qint64>(i)*5000;
        t.x1_nm=t.x0_nm+25000;
        t.y0_nm=base+10000;
        t.y1_nm=base+10000;
        t.width_nm=10000;
        tracks.push_back(t);
    }
    std::vector<ImportedVia> vias;
    ImportedVia via;
    via.name="TEST";via.net="SYNTHETIC";via.firstLayer=1;via.lastLayer=4;
    via.x_nm=base+25000;via.y_nm=base+10000;
    via.diameter_nm=700000;via.drill_nm=300000;
    vias.push_back(via);
    std::vector<ImportedPad> pads;
    ImportedPad p;
    p.reference="U1";p.pin="1";p.shape="RF";p.side="B";p.layer=4;
    p.rotation=90;p.x_nm=base+50000;p.y_nm=base+40000;
    p.width_nm=160000;p.height_nm=80000;
    pads.push_back(p);
    auto *item = new BoardSiRhiItem();
    item->setWidth(800); item->setHeight(500);
    // A_015 exact quarter-circle in the same high-origin source domain.
    ImportedArc arc;
    arc.layer=1; arc.net="SYNTHETIC";
    arc.x0_nm=base+100000; arc.y0_nm=base+100000;
    arc.cx_nm=base+50000; arc.cy_nm=base+100000;
    arc.x1_nm=base+50000; arc.y1_nm=base+150000;
    arc.width_nm=10000; arc.clockwise=false; arc.sourceLine=1;
    const std::vector<ImportedArc> arcs{arc};
    item->load(4,tracks,vias,pads,arcs);
    const QPointF pointA=item->localPoint(base+25000,base+10000);
    const QPointF pointB=item->localPoint(base+50000,base+40000);
    sourceGeometry=item->primitiveCount()==10003 &&
                   std::abs((pointB.x()-pointA.x())-0.025)<1e-9 &&
                   std::abs((pointB.y()-pointA.y())+0.030)<1e-9;
    delete item;
    count=10003;
    // A visible native Qt Quick window is required to prove RHI frame delivery.
    // This does not establish a discrete or hardware GPU adapter.
    if (QGuiApplication::platformName() != "offscreen" &&
        QGuiApplication::platformName() != "minimal") {
        BoardSiRhiView view;
        view.load(4,tracks,vias,pads,arcs);
        view.resize(800,500);
        view.show();
        QEventLoop loop;
        QTimer poll;
        QObject::connect(&poll,&QTimer::timeout,&loop,[&] {
            if (view.status().startsWith("RHI_FRAME_") || view.failed()) loop.quit();
        });
        QTimer::singleShot(4800,&loop,&QEventLoop::quit);
        poll.start(20);loop.exec();poll.stop();
        backend=view.status();
        frame=backend.startsWith("RHI_FRAME_");
        // ONLY render-thread DXGI-proven WARP is an acceptable native
        // fallback. Frame timeout, scene graph error and missing adapter proof
        // must fail the 10,003-object geometry integration test as well.
        fallbackConfirmed=(backend=="CPU_FALLBACK_RHI_SOFTWARE_D3D11_ADAPTER");
        adapterProof=view.itemForTest()->d3dAdapterProof();
        if (!frame && !fallbackConfirmed)
            failure="No RHI frame or verified CPU fallback: "+backend;
        if (frame) {
            // A prior empty/success frame must NOT satisfy the next load.
            // Require a pending transition and a distinct post-load swap.
            view.load(4,tracks,vias,pads,arcs);
            const bool becamePending =
                view.status()=="RHI_PENDING_FRAME_HW_NOT_VERIFIED";
            QEventLoop reloaded;
            QTimer recheck;
            QObject::connect(&recheck,&QTimer::timeout,&reloaded,[&] {
                if (view.status().startsWith("RHI_FRAME_") || view.failed())
                    reloaded.quit();
            });
            QTimer::singleShot(4800,&reloaded,&QEventLoop::quit);
            recheck.start(20);reloaded.exec();recheck.stop();
            postLoadFrameVerified=becamePending && view.status().startsWith("RHI_FRAME_");
            if (!postLoadFrameVerified)
                failure="New artwork load did not produce a fresh verified frame: "+
                        view.status();
        }
    } else {
        backend="HEADLESS_NOT_RUN";
    }
#else
    failure="Qt Quick module not installed in SDK";
#endif
    // Geometry-only headless execution is NOT a native RHI frame PASS.
    const bool pass=sourceGeometry && (fallbackConfirmed ||
                                         (frame && postLoadFrameVerified));
    QJsonObject result{
        {"schema","boardsi-a014-rhi-smoke-v1"},
        {"pass",pass},{"source_geometry_check",sourceGeometry},
        {"source_objects",count},{"backend_status",backend},
        {"rhi_frame_observed",frame},
        {"post_load_frame_verified",postLoadFrameVerified},
        {"cpu_fallback_confirmed",fallbackConfirmed},
        {"d3d11_adapter_proof",(backend.contains("DIRECT3D11") || backend.contains("D3D11")) ? adapterProof : 0},
        {"metal_device_proof",backend.contains("METAL") ? adapterProof : 0},
        {"hardware_adapter",adapterProof==1 ?
            (backend.contains("METAL") ? "METAL_MTLDEVICE_CONFIRMED" :
             backend.contains("DIRECT3D11") ? "DXGI_NON_SOFTWARE_CONFIRMED" :
             "NOT_VERIFIED") : "NOT_VERIFIED"},
        {"render_fps","NOT_MEASURED"},{"failure",failure},
        {"native_backend",QGuiApplication::platformName()},
        {"host_arch",QSysInfo::currentCpuArchitecture()},
        {"elapsed_ms",clock.elapsed()},
        {"source_sha",qEnvironmentVariable("BOARDSI_SOURCE_HEAD_SHA")},
        {"scope","Synthetic 10003 objects including arc, integer nm local geometry and RHI frame; NOT PCB SI"}
    };
    QFile output("qt-preview-a014-rhi-results.json");
    if (!output.open(QIODevice::WriteOnly) ||
        output.write(QJsonDocument(result).toJson(QJsonDocument::Indented)) < 1) return 2;
    qInfo().noquote() << QJsonDocument(result).toJson(QJsonDocument::Compact);
    return pass?0:1;
}


// A_023 V11: real Rust combined COPPER/COPCUT -> Qt decoder ->
// CPU even-odd hollow path, RHI exact hollow pick, layers/cleanup.
static int runCutoutSmoke(PreviewWindow &window,const QString &fixture,bool orthogonal=false,bool diagonal=false,bool circular=false,bool hollowOuter=false,bool circlePolygons=false,bool mixedShape=false) {
    bool pass=false,loaded=false,hollow=false,properties=false,filtered=false;
    bool malformed=false,reset=false,rhiPick=false,rhiFrame=false;
    QString failure;
    const bool a028=circlePolygons||mixedShape;
    const QString copperName=mixedShape ? "COPPER COP_MIX" :
        circlePolygons ? "COPPER COP_POLY" :
        hollowOuter ? "COPPER COP_RING" : circular ? "COPPER COP_CIRC" :
        "COPPER COP_HOLE";
    if(!window.openCandidate(fixture))failure="A023 fixture unavailable";
    else {
        QEventLoop loop;QTimer tick;
        QObject::connect(&tick,&QTimer::timeout,&loop,[&]{
            const auto state=window.importPanel()->importStatus();
            if(state.startsWith("FAILED")||state.startsWith("CANCELLED")) {
                failure="A023 import failed: "+state;loop.quit();return;
            }
            if(!state.startsWith("PARTIAL"))return;
            auto *panel=window.importPanel()->imported();
#ifdef BOARDSI_RHI_ARTWORK
            // Qt Quick source frame must have been presented for THIS import;
            // a stale RHI instance can survive a CPU fallback.
            auto *nativeRhi=panel->rhiViewForTest();
            if(!nativeRhi || !panel->rhiCanvasActiveForTest() || nativeRhi->failed()) {
                failure="A023 RHI unavailable / CPU fallback / NOT_RUN";
                loop.quit();return;
            }
            if(!nativeRhi->status().startsWith("RHI_FRAME_"))return;
            rhiFrame=true;
#else
            failure="A023 CPU-only build / imported RHI frame NOT_RUN";
            loop.quit();return;
#endif
            loaded=panel->copperCount()==1 && state.contains("1 filled source copper areas");
            properties=panel->selectCopper(0) &&
                window.displayedProperties().contains(copperName) &&
                window.displayedProperties().contains(circular ? "cutouts 3" : "cutouts 2") &&
                window.displayedProperties().contains("connectivity NOT_VERIFIED") &&
                (!orthogonal || window.displayedProperties().contains("vertices 7")) &&
                (!diagonal || window.displayedProperties().contains("vertices 5"));
            auto *scene=panel->findChild<QGraphicsScene *>();
            QGraphicsPathItem *copper=nullptr;
            if(scene)for(QGraphicsItem *it:scene->items()) {
                if(it->data(2).toString().startsWith(copperName)) {
                    copper=qgraphicsitem_cast<QGraphicsPathItem *>(it);break;
                }
            }
            constexpr qreal mil=0.0254;
            if(copper) {
                const auto path=copper->path();
                hollow=a028 ?
                    (path.contains(QPointF(200*mil,-150*mil)) &&
                     !path.contains(QPointF(165*mil,-195*mil)) &&
                     !path.contains(QPointF((mixedShape ? 240 : 240)*mil,
                                          -(mixedShape ? 210 : 190)*mil)) &&
                     !path.contains(QPointF(310*mil,-200*mil))) :
                    hollowOuter ?
                    (path.contains(QPointF(200*mil,-260*mil)) &&
                     path.contains(QPointF(200*mil,-200*mil)) &&
                     !path.contains(QPointF(160*mil,-200*mil)) &&
                     !path.contains(QPointF(240*mil,-200*mil)) &&
                     !path.contains(QPointF(310*mil,-200*mil))) :
                    circular ?
                    (path.contains(QPointF(60*mil,-60*mil)) &&
                     path.contains(QPointF(160*mil,-160*mil)) &&
                     !path.contains(QPointF(90*mil,-80*mil)) &&
                     !path.contains(QPointF(130*mil,-120*mil)) &&
                     !path.contains(QPointF(75*mil,-140*mil)) &&
                     !path.contains(QPointF(180*mil,-160*mil))) :
                    diagonal ?
                    (path.contains(QPointF(50*mil,-50*mil)) &&
                     !path.contains(QPointF(80*mil,-70*mil)) &&
                     !path.contains(QPointF(120*mil,-100*mil)) &&
                     !path.contains(QPointF(155*mil,-125*mil)) &&
                     path.contains(QPointF(130*mil,-65*mil))) :
                    (path.contains(QPointF(50*mil,-50*mil)) &&
                     !path.contains(QPointF(70*mil,-70*mil)) &&
                     (orthogonal ?
                      (!path.contains(QPointF(110*mil,-110*mil)) &&
                       !path.contains(QPointF(145*mil,-110*mil)) &&
                       path.contains(QPointF(80*mil,-80*mil))) :
                      !path.contains(QPointF(110*mil,-90*mil))));
            }
            auto *hide=panel->findChild<QPushButton *>("importedHideAllLayers");
            auto *show=panel->findChild<QPushButton *>("importedShowAllLayers");
            if(hide&&show&&copper) {
                hide->click();const bool hidden=!copper->isVisible();
                show->click();const bool restored=copper->isVisible();
                filtered=hidden&&restored;
            }
            ImportedCopperArea bad;
            bad.name="BAD";bad.net="-";bad.layer=1;bad.sourceLine=1;
            bad.ring={{0,0},{25400,0},{25400,25400},{0,25400},{0,0}};
            bad.cutouts.push_back({{0,2540},{5080,2540},{5080,5080},{0,5080},{0,2540}});
            ImportedCopperArea badCirclePolygon;
            badCirclePolygon.name="A028_BAD"; badCirclePolygon.net="-";
            badCirclePolygon.layer=1; badCirclePolygon.sourceLine=1;
            badCirclePolygon.circle=true;
            badCirclePolygon.cx_nm=200*25400LL;
            badCirclePolygon.cy_nm=200*25400LL;
            badCirclePolygon.radius_nm=100*25400LL;
            badCirclePolygon.cutouts.push_back({
                {295*25400LL,190*25400LL},{305*25400LL,190*25400LL},
                {305*25400LL,200*25400LL},{295*25400LL,200*25400LL},
                {295*25400LL,190*25400LL}});
            // A_025 exact Codex P2 reproducer: two independent triangular
            // voids can bridge to the same outer vertex. Each duplicate
            // vertex has a distinct incident sector; never choose by distance
            // alone or reject a valid source-authored board on a no-ear path.
            bool sharedSector=true;
            if(diagonal) {
                constexpr qint64 t=254;
                ImportedCopperArea sector;
                sector.name="SHARED_SECTOR"; sector.net="-";
                sector.layer=1; sector.sourceLine=1;
                sector.ring={{0,0},{1000*t,0},{1000*t,1000*t},
                             {0,1000*t},{0,0}};
                sector.cutouts={
                    {{141*t,24*t},{161*t,24*t},{151*t,44*t},{141*t,24*t}},
                    {{305*t,127*t},{325*t,127*t},{315*t,147*t},{305*t,127*t}}
                };
                sharedSector=validateCopperArea(sector) &&
                    !sector.hollowTriangles.empty();
            }
            ImportedCopperArea roundBad=bad;
            roundBad.cutouts.clear();
            roundBad.roundCutouts.push_back({12700,12700,254}); // invalid radius
            ImportedCopperArea nearTangent;
            nearTangent.name="TANGENT_RING";nearTangent.net="-";
            nearTangent.layer=1;nearTangent.sourceLine=1;
            nearTangent.circle=true;
            nearTangent.cx_nm=200*25400LL;nearTangent.cy_nm=200*25400LL;
            nearTangent.radius_nm=100*25400LL;
            nearTangent.roundCutouts.push_back({285*25400LL,200*25400LL,15*25400LL});
            malformed=!validateCopperArea(bad) &&
                (!a028 || !validateCopperArea(badCirclePolygon)) &&
                (!hollowOuter || !validateCopperArea(nearTangent)) &&
                (!(circular || hollowOuter) || !validateCopperArea(roundBad)) &&
                !PreviewImportPanel::validTransportForTest(
                    "BOARDSI_P2N_PARTIAL_V11|V9.4-MILS|4\nL|1|Top\n") &&
                (!circular || !PreviewImportPanel::validTransportForTest(
                    "BOARDSI_P2Q_PARTIAL_V12|V9.4-MILS|4\nL|1|Top\n"));
#ifdef BOARDSI_RHI_ARTWORK
            if(auto *rhi=panel->rhiViewForTest()) {
                auto *item=rhi->itemForTest();
                rhiPick=item && item->copperCountForTest()==1 &&
                    item->dispatchCopperPickForTest(0) &&
                    (a028 ? item->rejectCopperHolePickForTest(0) &&
                        (mixedShape ? item->rejectCopperCircleHolePickForTest(0) :
                                      item->rejectCopperHolePickForTest(0,1)) &&
                        item->rejectCopperSourcePointForTest(310*25400LL,200*25400LL) :
                     hollowOuter ? item->rejectCopperCircleHolePickForTest(0) &&
                        item->rejectCopperCircleHolePickForTest(0,1) &&
                        item->rejectCopperSourcePointForTest(310*25400LL,200*25400LL) :
                        circular ? item->rejectCopperHolePickForTest(0) &&
                        item->rejectCopperCircleHolePickForTest(0) &&
                        item->rejectCopperCircleHolePickForTest(0,1) :
                        item->rejectCopperHolePickForTest(0) &&
                        item->rejectCopperHolePickForTest(0,1)) &&
                    (!orthogonal || item->rejectCopperSourcePointForTest(
                        145*25400LL,110*25400LL)) &&
                    (!diagonal || item->rejectCopperSourcePointForTest(
                        155*25400LL,125*25400LL));
            }else rhiPick=false; // No RHI object: never certify an unrun RHI test.
#else
            rhiPick=false; // CPU-only build cannot claim Qt Quick/RHI validation.
#endif
            panel->clearArtwork();
            reset=panel->copperCount()==0;
            pass=loaded&&hollow&&properties&&filtered&&malformed&&reset&&rhiFrame&&rhiPick&&sharedSector;
            if(!pass)failure="A023 hollow copper source, CPU/RHI, filter or decoder mismatch";
            loop.quit();
        });
        QTimer::singleShot(15000,&loop,&QEventLoop::quit);
        tick.start(20);loop.exec();tick.stop();
        if(!pass&&failure.isEmpty())failure="A023 native cutout smoke timed out";
    }
    const QJsonObject report{
        {"schema",mixedShape ? "boardsi-preview-a028-circle-mixed-v1" :
                  circlePolygons ? "boardsi-preview-a028-circle-polygon-v1" :
                  hollowOuter ? "boardsi-preview-a027-circle-ring-v1" :
                  circular ? "boardsi-preview-a026-circle-v1" :
                  diagonal ? "boardsi-preview-a025-diagonal-v1" :
                  orthogonal ? "boardsi-preview-a024-orthogonal-v1" :
                               "boardsi-preview-a023-cutout-v1"},
        {"pass",pass},{"fixture_import",loaded},{"cpu_hollow_fill",hollow},
        {"source_properties",properties},{"layer_filter",filtered},
        {"malformed_rejected",malformed},{"clear_resets",reset},
        {"orthogonal_source",orthogonal},{"diagonal_source",diagonal},
        {"circular_source",circular},
        {"hollow_circle_outer",hollowOuter},
        {"circular_polygon_source",a028},{"mixed_cutout_source",mixedShape},
        {"shared_bridge_sector",diagonal ? pass : true},
        {"rhi_hole_pick",rhiPick},{"rhi_circle_hole_pick",(circular || hollowOuter || mixedShape) && rhiPick},
        {"rhi_imported_frame_confirmed",rhiFrame},
        {"physical_copper","NOT_VERIFIED"},{"physical_si","NOT_RUN"},{"failure",failure}
    };
    QFile output(mixedShape ? "qt-preview-a028-circle-mixed-results.json" :
                 circlePolygons ? "qt-preview-a028-circle-polygon-results.json" :
                 hollowOuter ? "qt-preview-a027-circle-ring-results.json" :
                 circular ? "qt-preview-a026-circle-results.json" :
                 diagonal ? "qt-preview-a025-diagonal-results.json" :
                orthogonal ? "qt-preview-a024-orthogonal-results.json" :
                             "qt-preview-a023-cutout-results.json");
    if(!output.open(QIODevice::WriteOnly)||
       output.write(QJsonDocument(report).toJson(QJsonDocument::Indented))<1)return 2;
    qInfo().noquote()<<QJsonDocument(report).toJson(QJsonDocument::Compact);
    return pass?0:1;
}

// A_030 / P2-U: real Rust V14 source-owned curved COPCLS + convex COPCUT,
// Qt CPU filled/unfilled points and same imported current-frame RHI picking.
static int runCurvedHoleSmoke(PreviewWindow &window,const QString &fixture) {
    QElapsedTimer clock; clock.start();
    bool pass=false,loaded=false,properties=false,cpu=false,filtered=false;
    bool malformed=false,reset=false,rhiFrame=false,rhiPick=false;
    QString failure;
    if(!window.openCandidate(fixture))failure="A030 fixture unavailable";
    else {
        QEventLoop loop;QTimer tick;
        QObject::connect(&tick,&QTimer::timeout,&loop,[&] {
            const QString state=window.importPanel()->importStatus();
            if(state.startsWith("FAILED")||state.startsWith("CANCELLED")) {
                failure="A030 V14 import failed: "+state;loop.quit();return;
            }
            if(!state.startsWith("PARTIAL"))return;
            auto *panel=window.importPanel()->imported();
#ifdef BOARDSI_RHI_ARTWORK
            auto *rhi=panel->rhiViewForTest();
            if(!rhi||!panel->rhiCanvasActiveForTest()||rhi->failed()) {
                failure="A030 imported RHI view unavailable";loop.quit();return;
            }
            if(!rhi->status().startsWith("RHI_FRAME_"))return;
            rhiFrame=true;
#else
            failure="A030 native RHI not compiled";loop.quit();return;
#endif
            loaded=panel->copperCount()==1 &&
                state.contains("1 filled source copper areas");
            properties=panel->selectCopper(0) &&
                window.displayedProperties().contains("COPPER COP_ARC") &&
                window.displayedProperties().contains("COPCLS ARC") &&
                window.displayedProperties().contains("cutouts 1") &&
                window.displayedProperties().contains("connectivity NOT_VERIFIED");
            auto *scene=panel->findChild<QGraphicsScene *>();
            QGraphicsPathItem *item=nullptr;
            if(scene)for(QGraphicsItem *i:scene->items()) {
                if(i->data(2).toString().startsWith("COPPER COP_ARC")) {
                    item=qgraphicsitem_cast<QGraphicsPathItem *>(i);break;
                }
            }
            constexpr qreal mm=0.0254;
            if(item) {
                const auto p=item->path();
                cpu=!p.contains(QPointF(200*mm,-150*mm)) &&
                     p.contains(QPointF(200*mm,-40*mm)) &&
                     !p.contains(QPointF(430*mm,-110*mm));
            }
            auto *hide=panel->findChild<QPushButton *>("importedHideAllLayers");
            auto *show=panel->findChild<QPushButton *>("importedShowAllLayers");
            if(hide&&show&&item) {
                hide->click();const bool hidden=!item->isVisible();
                show->click();const bool restored=item->isVisible();
                filtered=hidden&&restored;
            }
            malformed=!PreviewImportPanel::validTransportForTest(
                "BOARDSI_P2U_PARTIAL_V14|V9.4-MILS|4\nL|1|Top\n");
#ifdef BOARDSI_RHI_ARTWORK
            if(auto *pickRhi=panel->rhiViewForTest()) {
                auto *node=pickRhi->itemForTest();
                rhiPick=node && node->copperCountForTest()==1 &&
                    node->dispatchCopperPickForTest(0) &&
                    node->rejectCopperSourcePointForTest(200*25400LL,150*25400LL) &&
                    node->rejectCopperSourcePointForTest(430*25400LL,110*25400LL);
            }
#endif
            panel->clearArtwork();reset=panel->copperCount()==0;
            pass=loaded&&properties&&cpu&&filtered&&malformed&&reset&&rhiFrame&&rhiPick;
            if(!pass)failure="A030 curved COPCUT CPU/RHI, topology or picking mismatch";
            loop.quit();
        });
        QTimer::singleShot(20000,&loop,&QEventLoop::quit);
        tick.start(20);loop.exec();tick.stop();
        if(!pass&&failure.isEmpty())failure="A030 native V14 import timeout";
    }
    const QJsonObject report{
        {"schema","boardsi-preview-a030-curved-hole-v1"},
        {"pass",pass},{"fixture_import",loaded},{"source_properties",properties},
        {"cpu_hole_unfilled",cpu},{"layer_filter",filtered},
        {"malformed_v14_rejected",malformed},{"clear_resets",reset},
        {"rhi_imported_frame_confirmed",rhiFrame},{"rhi_hole_pick",rhiPick},
        {"electrical_connectivity","NOT_VERIFIED"},{"physical_si","NOT_RUN"},
        {"vendor_export","NOT_VERIFIED"},{"gpu_hardware_benchmark","NOT_RUN"},
        {"source_sha",qEnvironmentVariable("BOARDSI_SOURCE_HEAD_SHA")},
        {"native_backend",QGuiApplication::platformName()},
        {"host_arch",QSysInfo::currentCpuArchitecture()},
        {"elapsed_ms",clock.elapsed()},{"failure",failure}
    };
    QFile receipt("qt-preview-a030-curved-hole-results.json");
    if(!receipt.open(QIODevice::WriteOnly) ||
       receipt.write(QJsonDocument(report).toJson(QJsonDocument::Indented))<1)return 2;
    qInfo().noquote()<<QJsonDocument(report).toJson(QJsonDocument::Compact);
    return pass?0:1;
}

// A_029: imported exact source cardinal arcs -> strict V13 -> shared CPU/RHI mesh.
static int runCurvedCopperSmoke(PreviewWindow &window,const QString &fixture,bool collinear=false) {
    QElapsedTimer clock; clock.start();
    bool pass=false,loaded=false,properties=false,proxy=false,filtered=false;
    bool malformed=false,reset=false,rhiFrame=false,rhiPick=false;
    QString failure;
    if(!window.openCandidate(fixture)) failure="A029 fixture unavailable";
    else {
        QEventLoop loop; QTimer tick;
        QObject::connect(&tick,&QTimer::timeout,&loop,[&]{
            const QString state=window.importPanel()->importStatus();
            if(state.startsWith("FAILED")||state.startsWith("CANCELLED")) {
                failure="A029 curved Copper import failed: "+state;
                loop.quit();return;
            }
            if(!state.startsWith("PARTIAL"))return;
            auto *panel=window.importPanel()->imported();
#ifdef BOARDSI_RHI_ARTWORK
            auto *nativeRhi=panel->rhiViewForTest();
            if(!nativeRhi||!panel->rhiCanvasActiveForTest()||nativeRhi->failed()) {
                failure="A029 real imported RHI frame NOT_RUN";loop.quit();return;
            }
            if(!nativeRhi->status().startsWith("RHI_FRAME_"))return;
            rhiFrame=true;
#else
            failure="A029 no compiled RHI backend";loop.quit();return;
#endif
            loaded=panel->copperCount()==1 &&
                   state.contains("1 filled source copper areas");
            properties=panel->selectCopper(0) &&
                window.displayedProperties().contains("COPPER COP_ARC") &&
                window.displayedProperties().contains("COPCLS ARC") &&
                window.displayedProperties().contains(collinear ? "vertices 38" : "vertices 37") &&
                window.displayedProperties().contains("connectivity NOT_VERIFIED");
            auto *scene=panel->findChild<QGraphicsScene *>();
            QGraphicsPathItem *item=nullptr;
            if(scene)for(QGraphicsItem *i:scene->items()) {
                if(i->data(2).toString().startsWith("COPPER COP_ARC")) {
                    item=qgraphicsitem_cast<QGraphicsPathItem *>(i);break;
                }
            }
            constexpr qreal mm=0.0254;
            if(item) {
                const auto p=item->path();
                proxy=p.contains(QPointF(200*mm,-150*mm)) &&
                      p.contains(QPointF(200*mm,-40*mm)) &&
                      !p.contains(QPointF(20*mm,-20*mm)) &&
                      !p.contains(QPointF(430*mm,-110*mm));
            }
            auto *hide=panel->findChild<QPushButton *>("importedHideAllLayers");
            auto *show=panel->findChild<QPushButton *>("importedShowAllLayers");
            if(hide && show && item) {
                hide->click();const bool hidden=!item->isVisible();
                show->click();const bool restored=item->isVisible();
                filtered=hidden&&restored;
            }
            ImportedCopperArea bad;
            bad.curved=true;bad.layer=2;bad.sourceLine=1;
            bad.name="BAD";bad.net="-";
            malformed=!validateCopperArea(bad) &&
                !PreviewImportPanel::validTransportForTest(
                    "BOARDSI_P2T_PARTIAL_V13|V9.4-MILS|4\nL|1|Top\n");
#ifdef BOARDSI_RHI_ARTWORK
            if(auto *rhi=panel->rhiViewForTest()) {
                auto *node=rhi->itemForTest();
                rhiPick=node && node->copperCountForTest()==1 &&
                        node->dispatchCopperPickForTest(0) &&
                        node->rejectCopperSourcePointForTest(430*25400LL,110*25400LL);
            }
#endif
            panel->clearArtwork();
            reset=panel->copperCount()==0;
            pass=loaded&&properties&&proxy&&filtered&&malformed&&reset&&rhiFrame&&rhiPick;
            if(!pass)failure="A029 curved COPCLS parser/mesh/properties/GPU mismatch";
            loop.quit();
        });
        QTimer::singleShot(20000,&loop,&QEventLoop::quit);
        tick.start(20);loop.exec();tick.stop();
        if(!pass && failure.isEmpty())failure="A029 native import timeout";
    }
    const QJsonObject report{
        {"schema",collinear ? "boardsi-preview-a029-curved-collinear-v1" : "boardsi-preview-a029-curved-copper-v1"},
        {"pass",pass},{"fixture_import",loaded},
        {"source_properties",properties},{"cpu_conservative_fill",proxy},
        {"layer_filter",filtered},{"malformed_rejected",malformed},
        {"clear_resets",reset},{"rhi_imported_frame_confirmed",rhiFrame},
        {"rhi_source_pick",rhiPick},
        {"physical_copper","NOT_VERIFIED"},{"physical_si","NOT_RUN"},
        {"gpu_hardware_benchmark","NOT_RUN"},
        {"source_sha",qEnvironmentVariable("BOARDSI_SOURCE_HEAD_SHA")},
        {"native_backend",QGuiApplication::platformName()},
        {"host_arch",QSysInfo::currentCpuArchitecture()},
        {"elapsed_ms",clock.elapsed()},{"failure",failure}
    };
    QFile receipt(collinear ? "qt-preview-a029-curved-collinear-results.json" :
                 "qt-preview-a029-curved-copper-results.json");
    if(!receipt.open(QIODevice::WriteOnly) ||
       receipt.write(QJsonDocument(report).toJson(QJsonDocument::Indented))<1)return 2;
    qInfo().noquote()<<QJsonDocument(report).toJson(QJsonDocument::Compact);
    return pass?0:1;
}

// A_022 V10: real Rust synthetic COPCLS/COPCIR -> strict Qt decoder ->
// CPU/RHI filled geometry, selection/filter parity and state clearing.
static int runCopperSmoke(PreviewWindow &window,const QString &fixture) {
    bool pass=false,imported=false,properties=false,filtered=false;
    bool malformed=false,reset=false,rhiSource=false,sourceInventory=false;
    QString failure;
    if(!window.openCandidate(fixture)) failure="A022 fixture unavailable";
    else {
        QEventLoop loop;
        QTimer tick;
        QObject::connect(&tick,&QTimer::timeout,&loop,[&] {
            const auto state=window.importPanel()->importStatus();
            if(state.startsWith("FAILED") || state.startsWith("CANCELLED")) {
                failure="A022 import failed: "+state;loop.quit();return;
            }
            if(!state.startsWith("PARTIAL")) return;
            auto *panel=window.importPanel()->imported();
            imported=panel->copperCount()==2 && panel->outlineCount()==4 &&
                     panel->segmentCount()==1 && state.contains("2 filled source copper areas");
            const QJsonArray copperSource = window.importPanel()->importedCopperEvidence();
            const QJsonArray declaredNets = window.importPanel()->importedNetLabels();
            sourceInventory = window.importPanel()->importedNetInventoryComplete() &&
                copperSource.size() == 2 &&
                copperSource[0].toArray().size() == 7 &&
                copperSource[1].toArray().size() == 7 &&
                copperSource[0].toArray()[2].toString() == "GND" &&
                copperSource[1].toArray()[2].toString().isEmpty() &&
                declaredNets.contains("GND") && !declaredNets.contains("-") &&
                window.findChild<QWidget *>("b001StackupEditor") != nullptr;
            properties=panel->selectCopper(0) &&
                window.displayedProperties().contains("COPPER COP_A") &&
                window.displayedProperties().contains("COPCLS") &&
                window.displayedProperties().contains("source line") &&
                window.displayedProperties().contains("connectivity NOT_VERIFIED");
            auto *hide=panel->findChild<QPushButton *>("importedHideAllLayers");
            auto *show=panel->findChild<QPushButton *>("importedShowAllLayers");
            auto *netOnly=panel->findChild<QCheckBox *>("importedNetOnly");
            auto *scene=panel->findChild<QGraphicsScene *>();
            auto countVisible=[&] {
                int count=0;
                if(scene) for(auto *item:scene->items())
                    if(item->isVisible() && item->data(2).toString().startsWith("COPPER "))
                        ++count;
                return count;
            };
            if(hide && show && netOnly) {
                const bool initial=countVisible()==2;
                hide->click(); const bool hidden=countVisible()==0;
                show->click(); const bool restored=countVisible()==2;
                const bool picked=panel->selectNet("GND");
                netOnly->setChecked(true);
                const bool one=countVisible()==1;
                netOnly->setChecked(false);
                filtered=initial && hidden && restored && picked && one &&
                         countVisible()==2;
            }
            const QByteArray bad="BOARDSI_P2M_PARTIAL_V10|V9.4-MILS|4\nL|1|Top\n";
            malformed=!PreviewImportPanel::validTransportForTest(bad);
            // Test the same production validation independent of the importer:
            // self-crossing polygon may never become Qt/RHI filled copper.
            ImportedCopperArea invalid;
            invalid.name="SELF_CROSS";invalid.net="-";invalid.layer=1;invalid.sourceLine=1;
            invalid.ring={{0,0},{25400,25400},{25400,0},{0,25400},{0,0}};
            malformed=malformed && !validateCopperArea(invalid);
#ifdef BOARDSI_RHI_ARTWORK
            if(auto *rhi=panel->rhiViewForTest()) {
                auto *item=rhi->itemForTest();
                rhiSource=item && item->copperCountForTest()==2 &&
                          item->dispatchCopperPickForTest(0);
            }else rhiSource=true;
#else
            rhiSource=true;
#endif
            panel->clearArtwork();
            reset=panel->copperCount()==0 && panel->segmentCount()==0;
            pass=imported && properties && filtered && malformed && reset && rhiSource && sourceInventory;
            if(!pass) failure="A022 source-filled import, properties, filters, decoder or RHI mismatch";
            loop.quit();
        });
        QTimer::singleShot(15000,&loop,&QEventLoop::quit);
        tick.start(20);loop.exec();tick.stop();
        if(!pass && failure.isEmpty()) failure="A022 native import timed out";
    }
    const QJsonObject report{
        {"schema","boardsi-preview-a022-copper-v1"},
        {"pass",pass},{"fixture_import",imported},
        {"source_properties",properties},
        {"source_copper_net_inventory",sourceInventory},{"filter_parity",filtered},
        {"malformed_rejected",malformed},{"clear_resets",reset},
        {"rhi_source_checked",rhiSource},
        {"fabricated_copper","NOT_VERIFIED"},
        {"electrical_connectivity","NOT_VERIFIED"},
        {"physical_si","NOT_RUN"},
        {"failure",failure}
    };
    QFile output("qt-preview-a022-copper-results.json");
    if(!output.open(QIODevice::WriteOnly) ||
       output.write(QJsonDocument(report).toJson(QJsonDocument::Indented))<1) return 2;
    qInfo().noquote()<<QJsonDocument(report).toJson(QJsonDocument::Compact);
    return pass?0:1;
}

// A_021: full public PADS fixture -> Rust importer -> Qt V9 decoder ->
// CPU model / RHI source geometry and exact Layer/Net/Properties regression.
static int runPourSmoke(PreviewWindow &window, const QString &fixture) {
    QElapsedTimer clock; clock.start();
    bool pass=false, imported=false, properties=false, filtered=false;
    bool malformedRejected=false, reset=false, rhiSource=false;
    QString failure;
    QEventLoop loop;
    if (!window.openCandidate(fixture)) {
        failure="A021 synthetic PADS fixture unavailable";
    } else {
        QTimer tick;
        QObject::connect(&tick,&QTimer::timeout,&loop,[&] {
            const auto state=window.importPanel()->importStatus();
            if(state.startsWith("FAILED") || state.startsWith("CANCELLED")) {
                failure="A021 source import failed: "+state;
                loop.quit(); return;
            }
            if(!state.startsWith("PARTIAL")) return;
            auto *panel=window.importPanel()->imported();
            imported=panel->pourEdgeCount()==4 && panel->segmentCount()==1 &&
                     panel->outlineCount()==4 &&
                     state.contains("4 POUROUT edges");
            properties=panel->selectPour(0) &&
                window.displayedProperties().contains("POUROUT GND_ZONE") &&
                window.displayedProperties().contains("source line") &&
                window.displayedProperties().contains("flood NOT_VERIFIED") &&
                window.displayedProperties().contains("SI NOT_RUN");
            auto *layers=panel->findChild<QComboBox *>("importedLayerSelect");
            auto *hide=panel->findChild<QPushButton *>("importedHideAllLayers");
            auto *show=panel->findChild<QPushButton *>("importedShowAllLayers");
            auto *netOnly=panel->findChild<QCheckBox *>("importedNetOnly");
            auto *scene=panel->findChild<QGraphicsScene *>();
            auto countVisible=[&]() {
                int n=0;
                if(scene) for(auto *item:scene->items())
                    if(item->isVisible() &&
                       item->data(2).toString().startsWith("POUROUT "))
                        ++n;
                return n;
            };
            if(layers && hide && show && netOnly) {
                const bool initial=countVisible()==4;
                hide->click();
                const bool hidden=countVisible()==0;
                show->click();
                const bool restored=countVisible()==4;
                const bool net=panel->selectNet("NET_A");
                netOnly->setChecked(true);
                const bool visibleExact=countVisible()==4;
                netOnly->setChecked(false);
                filtered=initial && hidden && restored && net && visibleExact;
            }
            // Production decoder: reject incomplete or malformed transport.
            QByteArray invalid="BOARDSI_P2L_PARTIAL_V9|V9.4-MILS|4\nL|1|Top\n";
            malformedRejected=!PreviewImportPanel::validTransportForTest(invalid);
#ifdef BOARDSI_RHI_ARTWORK
            if(auto *rhi=panel->rhiViewForTest()) {
                auto *item=rhi->itemForTest();
                rhiSource=item && item->primitiveCount()==9;
            } else {
                // Some headless software-only builds intentionally omit RHI.
                rhiSource=true;
            }
#else
            rhiSource=true;
#endif
            panel->clearArtwork();
            reset=panel->pourEdgeCount()==0 && panel->segmentCount()==0;
            pass=imported && properties && filtered && malformedRejected &&
                 reset && rhiSource;
            if(!pass) failure="A021 imported geometry, properties, filters, decoder, reset or RHI source mismatch";
            loop.quit();
        });
        QTimer::singleShot(15000,&loop,&QEventLoop::quit);
        tick.start(20);loop.exec();tick.stop();
        if(!pass && failure.isEmpty()) failure="A021 import timed out";
    }
    const QJsonObject report{
        {"schema","boardsi-preview-a021-pour-v1"},
        {"pass",pass},{"fixture_import",imported},
        {"source_properties",properties},
        {"layer_net_filter_restore",filtered},
        {"malformed_v9_rejected",malformedRejected},
        {"clear_resets_pour",reset},
        {"rhi_source_geometry_count",rhiSource},
        {"actual_flood","NOT_VERIFIED"},
        {"electrical_connectivity","NOT_VERIFIED"},
        {"physical_si","NOT_RUN"},
        {"gpu_fps","NOT_MEASURED"},
        {"source_sha",qEnvironmentVariable("BOARDSI_SOURCE_HEAD_SHA")},
        {"native_backend",QGuiApplication::platformName()},
        {"host_arch",QSysInfo::currentCpuArchitecture()},
        {"elapsed_ms",clock.elapsed()},{"failure",failure}
    };
    QFile receipt("qt-preview-a021-pour-results.json");
    if(!receipt.open(QIODevice::WriteOnly) ||
       receipt.write(QJsonDocument(report).toJson(QJsonDocument::Indented))<1)
        return 2;
    qInfo().noquote()<<QJsonDocument(report).toJson(QJsonDocument::Compact);
    return pass?0:1;
}

static int runB001StackupSelftest() {
    QTemporaryFile source;
    QTemporaryFile different;
    QTemporaryDir overlayDirectory;
    if (!source.open() || !different.open() || !overlayDirectory.isValid()) return 2;
    const QString overlayPath = QDir(overlayDirectory.path()).filePath("b001_overlay.json");
    if (source.write("B001 public synthetic source A\n") < 1 ||
        different.write("B001 different synthetic source B\n") < 1) return 2;
    source.flush(); source.close();
    different.flush(); different.close();

    B001StackupEditor editor;
    editor.resetForImport(source.fileName(), 4);
    const bool unknownBlocked = editor.validate().contains("RUN BLOCKED");
    auto set = [&editor](int row, int col, const QString &value) {
        editor.table()->item(row, col)->setText(value);
    };
    for (int r = 0; r < 4; ++r) {
        const bool copper = r % 2 == 0;
        set(r, 1, copper ? "Copper" : "Core");
        set(r, 2, copper ? "35" : "100");
        set(r, 3, "Synthetic assumption");
        set(r, 4, copper ? "" : "4.2");
        set(r, 5, copper ? "" : "0.02");
        set(r, 6, copper ? "58000000" : "");
        set(r, 7, r == 2 ? "Ground" : (copper ? "Signal" : "Unknown"));
        set(r, 9, "PUBLIC_SYNTHETIC_NOT_VERIFIED");
        set(r, 10, "synthetic-v1");
        set(r, 11, "generated-test-only");
        set(r, 12, "1000000000");
        set(r, 13, "25");
        set(r, 14, "1000000");
        set(r, 15, "2000000000");
    }
    set(0, 8, "3");
    editor.setAuditFrequency("1000000000");
    const bool rustCanonicalAssumed = editor.auditCanonical() &&
        editor.summary().contains("RETURN PATH UNSUPPORTED") &&
        editor.summary().contains("SI NOT_RUN");
    const bool firstAuditFresh = editor.currentAuditIsFresh();
    const QString originalScenario = editor.auditScenarioRevision();
    const bool originalScenarioIsScoped = originalScenario.size() == 64;
    set(1, 5, "0.03");
    const bool changedMaterialInvalidatesAudit = !editor.currentAuditIsFresh() &&
        editor.auditScenarioRevision().isEmpty() &&
        editor.summary().contains("RE-AUDIT REQUIRED");
    const bool changedMaterialGetsNewScenario = editor.auditCanonical() &&
        editor.currentAuditIsFresh() && editor.auditScenarioRevision() != originalScenario &&
        editor.auditScenarioRevision().size() == 64;
    set(1, 5, "0.02");
    const bool secondAuditRefreshes = editor.auditCanonical() && editor.currentAuditIsFresh() &&
        editor.auditScenarioRevision() == originalScenario;
    // Simulate a direct model mutation with notifications suppressed: the request
    // content itself (not just GUI change signals) must invalidate the receipt.
    editor.table()->blockSignals(true);
    set(1, 5, "0.03");
    editor.table()->blockSignals(false);
    const bool silentMaterialChangeInvalidates = !editor.currentAuditIsFresh();
    set(1, 5, "0.02");
    const bool silentChangeReauditRestores = editor.auditCanonical() &&
        editor.currentAuditIsFresh();
    // Explicit JSON field types: no implicit string-literal -> bool conversion.
    const auto sourceCopper = [](const QString &net, int holes) {
        QJsonArray row;
        row.append(3);
        row.append(QString("PUBLIC_PLANE"));
        row.append(net);
        row.append(123);
        row.append(holes);
        row.append(false);
        row.append(false);
        QJsonArray areas;
        areas.append(row);
        return areas;
    };
    QJsonArray declaredNets;
    declaredNets.append(QString("SIG"));
    declaredNets.append(QString("GND"));
    editor.setSourceCopperInventory(sourceCopper("GND", 0), declaredNets, true);
    const bool changedSourceInventoryInvalidates = !editor.currentAuditIsFresh();
    editor.selectReferenceNets("SIG", "GND");
    const bool sourceLabelsNotPhysicalReference = editor.auditCanonical() &&
        editor.summary().contains("OBSERVED_LABELS_NO_TOPOLOGY_PROOF") &&
        editor.summary().contains("RETURN PATH UNSUPPORTED");
    const QString sourceBoundRevision = editor.auditScenarioRevision();
    const bool sourceInventoryChangesScenario = sourceBoundRevision.size() == 64 &&
        sourceBoundRevision != originalScenario;
    const QString referenceInventoryProbe = editor.summary();
    editor.setSourceCopperInventory(sourceCopper("GND", 1), declaredNets, true);
    const bool cutoutBlocksReference = editor.auditCanonical() &&
        editor.summary().contains("CUTOUT_OR_SPLIT_UNSUPPORTED");
    const bool cutoutChangesScenario = editor.auditScenarioRevision().size() == 64 &&
        editor.auditScenarioRevision() != sourceBoundRevision;
    const QString cutoutInventoryProbe = editor.summary();
    editor.setSourceCopperInventory(sourceCopper(QString(), 0), declaredNets, true);
    const bool missingCopperNetIsNotGround = editor.auditCanonical() &&
        editor.summary().contains("UNKNOWN_OR_MISSING_SOURCE_NET");
    const QString missingNetProbe = editor.summary();
    editor.selectReferenceNets("SIG", "SIG");
    const bool sameNetIsRejected = !editor.auditCanonical();
    auto *auditButton = editor.findChild<QPushButton *>("b001CanonicalAudit");
    if (auditButton) auditButton->click();
    const bool buttonPreservesReason = auditButton &&
        editor.summary().contains("RUST REJECTED / SIGNAL_REFERENCE_SAME_NET");
    editor.selectReferenceNets("SIG", "GND");
    editor.setSourceCopperInventory(sourceCopper("GND", 0), declaredNets, false);
    const bool incompleteNetInventoryBlocks = editor.auditCanonical() &&
        editor.summary().contains("NO_SOURCE_REFERENCE_EVIDENCE");
    const QString incompleteInventoryProbe = editor.summary();
    editor.setSourceCopperInventory(QJsonArray{}, QJsonArray{}, false);
    editor.selectReferenceNets(QString(), QString());
    editor.setAuditFrequency("3000000000");
    const bool rustOutOfBandRejected = !editor.auditCanonical();
    editor.setAuditFrequency("1000000000");
    set(1, 7, "Signal");
    const bool nonCopperRoleRejected = editor.validate().contains("NON-COPPER ROLE UNSUPPORTED");
    set(1, 7, "Unknown");
    const bool inputAccepted = editor.validate().startsWith("INPUT FIELDS VALID") &&
        editor.validate().contains("PHYSICAL SI RUN BLOCKED");
    set(1, 5, "-0.1");
    const bool invalidBlocked = editor.validate().contains("INVALID DK/DF");
    set(1, 5, "0.02");
    const bool sourceOverwriteRejected = !editor.saveTo(source.fileName()) &&
        !editor.saveTo(QFileInfo(source.fileName()).absolutePath() +
                       "/./" + QFileInfo(source.fileName()).fileName());
    bool symlinkRejected = true;
#ifdef Q_OS_UNIX
    const QString linkPath = source.fileName() + ".b001-alias";
    if (QFile::link(source.fileName(), linkPath)) {
        symlinkRejected = !editor.saveTo(linkPath);
        QFile::remove(linkPath);
    }
#endif
    const bool saved = editor.saveTo(overlayPath);
    set(1, 9, QString(513, QChar('x')));
    const bool longFieldRejected = !editor.saveTo(overlayPath);
    set(1, 9, "PUBLIC_SYNTHETIC_NOT_VERIFIED");
    editor.resetForImport(source.fileName(), 64);
    for (int r = 0; r < 64; ++r) {
        set(r, 3, QString(400, QChar('m')));
        set(r, 4, QString(400, QChar('d')));
        set(r, 9, QString(400, QChar('s')));
    }
    const bool oversizedDocRejected = !editor.saveTo(overlayPath);
    editor.resetForImport(source.fileName(), 4);
    const bool reset = editor.table()->item(0, 1)->text() == "Unknown";
    const bool restored = editor.loadFrom(overlayPath) &&
        editor.validate().startsWith("INPUT FIELDS VALID");
    const bool restoredReaudited = restored && editor.auditCanonical() &&
        editor.currentAuditIsFresh();
    QFile changed(source.fileName());
    const bool changedWritten = changed.open(QIODevice::WriteOnly | QIODevice::Append) &&
        changed.write("MODIFIED AFTER IMPORT\n") > 0;
    changed.close();
    const bool mutationRejected = changedWritten &&
        !editor.currentAuditIsFresh() &&
        !editor.saveTo(overlayPath) && !editor.loadFrom(overlayPath) &&
        !editor.auditCanonical();
    editor.resetForImport(different.fileName(), 4);
    const bool foreignRejected = !editor.loadFrom(overlayPath) &&
        editor.validate().contains("RUN BLOCKED");
    const bool pass = unknownBlocked && rustCanonicalAssumed &&
                      firstAuditFresh && originalScenarioIsScoped &&
                      changedMaterialInvalidatesAudit && changedMaterialGetsNewScenario &&
                      secondAuditRefreshes && sourceInventoryChangesScenario &&
                      cutoutChangesScenario && silentMaterialChangeInvalidates &&
                      silentChangeReauditRestores && changedSourceInventoryInvalidates &&
                      sourceLabelsNotPhysicalReference && cutoutBlocksReference &&
                      missingCopperNetIsNotGround &&
                      sameNetIsRejected && buttonPreservesReason &&
                      incompleteNetInventoryBlocks &&
                      rustOutOfBandRejected &&
                      nonCopperRoleRejected && inputAccepted && invalidBlocked &&
                      sourceOverwriteRejected && symlinkRejected && saved && longFieldRejected &&
                      oversizedDocRejected && reset && restored && restoredReaudited &&
                      mutationRejected && foreignRejected;
    const QJsonDocument report(QJsonObject{
        {"schema", "b001-stackup-native-test-v1"},
        {"pass", pass}, {"missing_fields_blocked", unknownBlocked},
        {"user_input_validated", inputAccepted},
        {"canonical_assumed_and_reference_unsupported", rustCanonicalAssumed},
        {"fresh_audit_binds_session_revision", firstAuditFresh && secondAuditRefreshes},
        {"rust_audit_revision_is_scoped", originalScenarioIsScoped},
        {"edited_material_generates_new_audit_revision", changedMaterialGetsNewScenario},
        {"changed_copper_inventory_generates_new_revision", sourceInventoryChangesScenario},
        {"cutout_inventory_generates_new_revision", cutoutChangesScenario},
        {"changed_material_invalidates_audit", changedMaterialInvalidatesAudit},
        {"silent_change_invalidates_audit", silentMaterialChangeInvalidates},
        {"silent_change_reaudit_refreshes", silentChangeReauditRestores},
        {"changed_inventory_invalidates_audit", changedSourceInventoryInvalidates},
        {"canonical_out_of_band_blocked", rustOutOfBandRejected},
        {"source_net_labels_never_certify_return", sourceLabelsNotPhysicalReference},
        {"source_cutout_candidate_blocked", cutoutBlocksReference},
        {"same_net_reference_rejected", sameNetIsRejected},
        {"same_net_button_reason_preserved", buttonPreservesReason},
        {"missing_copper_net_preserved", missingCopperNetIsNotGround},
        {"incomplete_net_inventory_blocked", incompleteNetInventoryBlocks},
        {"reference_inventory_probe_synthetic", referenceInventoryProbe},
        {"cutout_inventory_probe_synthetic", cutoutInventoryProbe},
        {"missing_net_probe_synthetic", missingNetProbe},
        {"incomplete_inventory_probe_synthetic", incompleteInventoryProbe},
        {"noncopper_role_blocked", nonCopperRoleRejected},
        {"negative_df_blocked", invalidBlocked},
        {"overlay_saved", saved}, {"source_overwrite_blocked", sourceOverwriteRejected},
        {"source_symlink_blocked", symlinkRejected},
        {"oversized_field_blocked", longFieldRejected},
        {"oversized_document_blocked", oversizedDocRejected},
        {"reimport_reset", reset},
        {"same_source_roundtrip", restored}, {"restored_requires_fresh_audit", restoredReaudited},
        {"post_import_mutation_rejected", mutationRejected},
        {"different_source_rejected", foreignRejected},
        {"reference_electrical_contact", "NOT_VERIFIED"},
        {"material_physics", "NOT_VERIFIED"}, {"physical_si", "NOT_RUN"}
    });
    QFile receipt("qt-preview-b001-stackup-results.json");
    if (!receipt.open(QIODevice::WriteOnly) ||
        receipt.write(report.toJson(QJsonDocument::Indented)) < 1)
        return 2;
    receipt.close();
    qInfo().noquote() << report.toJson(QJsonDocument::Compact);
    return pass ? 0 : 1;
}

// C_005 native Qt+Rust end-to-end public synthetic Reference split smoke.
static int runC005RiskSelftest(const QString &importer) {
    QTemporaryFile source;
    if(!source.open())return 2;
    const QByteArray bytes(
        "!PADS-POWERPCB-V9.4-MILS! DESIGN DATABASE ASCII FILE 1.0\n"
        "*PCB*\nMAXLAYER 4\n"
        "*LINES*\nREF COPPER 100 200 2 1 0 NET_REF\n"
        "COPCLS 5 0.01 0 2\n0 0\n100 0\n100 100\n0 100\n0 0\n"
        "COPCUT 5 0.01 0 2\n20 20\n40 20\n40 40\n20 40\n20 20\n"
        "*ROUTE*\n*SIGNAL* NET_SIG\nU1.1 U2.2\n"
        "110 230 1 10 0\n170 230 1 10 0\n"
        "*SIGNAL* NET_REF\nR1.1 R2.2\n"
        "300 400 2 10 0\n350 400 2 10 0\n*END*\n");
    if(source.write(bytes)!=bytes.size() || !source.flush())return 2;
    PreviewImportPanel panel(importer);
    QEventLoop loadLoop;
    panel.setStatusCallback([&loadLoop](const QString &s) {
        if(s.startsWith("PARTIAL") || s.startsWith("FAILED"))loadLoop.quit();
    });
    if(!panel.openPath(source.fileName()))return 2;
    QTimer::singleShot(8000,&loadLoop,&QEventLoop::quit);
    loadLoop.exec();
    if(!panel.importStatus().startsWith("PARTIAL"))return 1;
    C005ReferenceRiskController controller(panel.imported(),importer);
    controller.resetSource(source.fileName(),panel.acceptedSourceSha256());
    auto *reference=controller.findChild<QLineEdit *>("c005ReferenceNet");
    auto *run=controller.findChild<QPushButton *>("c005RunAudit");
    if(!reference || !run)return 2;
    reference->setText("NET_REF");run->click();
    QEventLoop riskLoop;
    QTimer poll;
    QObject::connect(&poll,&QTimer::timeout,&riskLoop,[&] {
        if(!controller.auditRunningForTest())riskLoop.quit();
    });
    QTimer::singleShot(8000,&riskLoop,&QEventLoop::quit);
    poll.start(20);riskLoop.exec();poll.stop();
    QString pickedDetails;
    panel.imported()->setDetailsCallback([&pickedDetails](const QString &text) {
        pickedDetails=text;
    });
    const bool marked=controller.currentStatusForTest().contains("REFERENCE_SPLIT_RISK") &&
        panel.imported()->referenceRiskCountForTest()==1;
    auto *scene=panel.imported()->findChild<QGraphicsScene *>();
    bool sourceMarker=false;
    if(scene)for(auto *item:scene->items())
        if(item->data(3).toString()=="C005ReferenceRisk" &&
           item->data(2).toString().contains("P009 UNSUPPORTED")) {
            sourceMarker=true;
            item->setSelected(true);
        }
    const bool riskDetailWasPicked=pickedDetails.contains("C_005 REFERENCE") ||
        pickedDetails.contains("C_005 REFERENCE_SPLIT_RISK");
    // C_006: the supported synthetic cutout has exact t=1/6..1/2.
    const bool exactInterval= pickedDetails.contains("C_006 exact source-rational gap") &&
        pickedDetails.contains("1/6..1/2") &&
        pickedDetails.contains("P009 UNSUPPORTED");
    reference->setText("CHANGED_NET");
    const bool riskDetailCleared=!pickedDetails.contains("C_005 REFERENCE_SPLIT_RISK") &&
        !pickedDetails.contains("Witness ") &&
        !pickedDetails.contains("SOURCE_REFERENCE_GAP_OR_CUTOUT");
    const bool staleCleared=panel.imported()->referenceRiskCountForTest()==0 &&
        controller.currentStatusForTest().contains("NOT_AUDITED");
    // Recreate a visible risk and mutate the same accepted PCB file without
    // changing any Qt input: QFileSystemWatcher must clear it automatically.
    reference->setText("NET_REF");
    run->click();
    QEventLoop secondAudit;
    QTimer secondPoll;
    QObject::connect(&secondPoll,&QTimer::timeout,&secondAudit,[&] {
        if(!controller.auditRunningForTest())secondAudit.quit();
    });
    QTimer::singleShot(8000,&secondAudit,&QEventLoop::quit);
    secondPoll.start(20);secondAudit.exec();secondPoll.stop();
    const bool rebuilt=panel.imported()->referenceRiskCountForTest()==1;
    QFile changed(source.fileName());
    const bool wrote=changed.open(QIODevice::Append) &&
        changed.write("changed copper source\\n")>0;
    changed.close();
    QEventLoop sourceWatch;
    QTimer watchPoll;
    QObject::connect(&watchPoll,&QTimer::timeout,&sourceWatch,[&] {
        if(controller.currentStatusForTest().contains("SOURCE FILE CHANGED"))
            sourceWatch.quit();
    });
    QTimer::singleShot(2500,&sourceWatch,&QEventLoop::quit);
    watchPoll.start(30);sourceWatch.exec();watchPoll.stop();
    const bool sourceWatchClearsMarker=rebuilt && wrote &&
        controller.currentStatusForTest().contains("REIMPORT REQUIRED") &&
        panel.imported()->referenceRiskCountForTest()==0;
    run->click();
    const bool sourceMutationBlocked=sourceWatchClearsMarker &&
        controller.currentStatusForTest().contains("REIMPORT REQUIRED") &&
        panel.imported()->referenceRiskCountForTest()==0;
    controller.resetSource(QString(),QByteArray());
    const bool reimportCleared=panel.imported()->referenceRiskCountForTest()==0;
    const bool pass=marked && sourceMarker && riskDetailWasPicked && exactInterval &&
        riskDetailCleared && staleCleared && rebuilt && sourceWatchClearsMarker &&
        sourceMutationBlocked && reimportCleared;
    qInfo() << "C006_NATIVE_QT_GAP" << pass << marked << sourceMarker
            << riskDetailWasPicked << exactInterval << riskDetailCleared << staleCleared
            << rebuilt << sourceWatchClearsMarker << sourceMutationBlocked
            << reimportCleared << "SI_NOT_RUN";
    return pass?0:1;
}

// C_007 actual Rust importer -> Qt multi-route risk, picking and stale invalidation.
static int runC007RouteSelftest(const QString &importer) {
    QTemporaryFile source;
    if(!source.open())return 2;
    const QByteArray bytes(
        "!PADS-POWERPCB-V9.4-MILS! DESIGN DATABASE ASCII FILE 1.0\n"
        "*PCB*\nMAXLAYER 4\n"
        "*LINES*\nREF COPPER 100 200 2 1 0 NET_REF\n"
        "COPCLS 5 0.01 0 2\n0 0\n100 0\n100 100\n0 100\n0 0\n"
        "COPCUT 5 0.01 0 2\n20 20\n40 20\n40 40\n20 40\n20 20\n"
        "*ROUTE*\n*SIGNAL* NET_SIG\nU1.1 U2.2\n"
        "110 230 1 10 0\n170 230 1 10 0\n190 230 1 10 0\n"
        "*SIGNAL* NET_REF\nR1.1 R2.2\n"
        "300 400 2 10 0\n350 400 2 10 0\n*END*\n");
    if(source.write(bytes)!=bytes.size() || !source.flush())return 2;
    PreviewImportPanel panel(importer);
    QEventLoop load;
    panel.setStatusCallback([&load](const QString &s) {
        if(s.startsWith("PARTIAL") || s.startsWith("FAILED"))load.quit();
    });
    if(!panel.openPath(source.fileName()))return 2;
    QTimer::singleShot(8000,&load,&QEventLoop::quit);
    load.exec();
    if(!panel.importStatus().startsWith("PARTIAL"))return 1;
    C005ReferenceRiskController controller(panel.imported(),importer);
    controller.resetSource(source.fileName(),panel.acceptedSourceSha256());
    auto *net=controller.findChild<QLineEdit *>("c005ReferenceNet");
    auto *route=controller.findChild<QLineEdit *>("c007RouteIndices");
    auto *run=controller.findChild<QPushButton *>("c005RunAudit");
    if(!net || !route || !run)return 2;
    QString detail;
    panel.imported()->setDetailsCallback([&detail](const QString &d){detail=d;});
    net->setText("NET_REF");
    route->setText("0,1");
    run->click();
    QEventLoop audit;
    QTimer poll;
    QObject::connect(&poll,&QTimer::timeout,&audit,[&] {
        if(!controller.auditRunningForTest())audit.quit();
    });
    QTimer::singleShot(8000,&audit,&QEventLoop::quit);
    poll.start(20);audit.exec();poll.stop();
    const bool marked=controller.currentStatusForTest().contains("REFERENCE_SPLIT_RISK") &&
        panel.imported()->referenceRiskCountForTest()==1;
    auto *scene=panel.imported()->findChild<QGraphicsScene *>();
    bool picked=false;
    if(scene)for(auto *item:scene->items()) {
        if(item->data(3).toString()=="C005ReferenceRisk" &&
           item->data(2).toString().contains("1/6..1/2")) {
            item->setSelected(true);
            picked=true;
        }
    }
    const bool detailValid=picked && detail.contains("P009 UNSUPPORTED") &&
        detail.contains("display only");
    route->setText("1,0");
    const bool invalidated=panel.imported()->referenceRiskCountForTest()==0 &&
        controller.currentStatusForTest().contains("NOT_AUDITED");
    run->click();
    QEventLoop bad;
    QTimer badPoll;
    QObject::connect(&badPoll,&QTimer::timeout,&bad,[&] {
        if(!controller.auditRunningForTest())bad.quit();
    });
    QTimer::singleShot(8000,&bad,&QEventLoop::quit);
    badPoll.start(20);bad.exec();badPoll.stop();
    const bool refused=panel.imported()->referenceRiskCountForTest()==0 &&
        controller.currentStatusForTest().contains("UNSUPPORTED");
    controller.resetSource(QString(),QByteArray());
    const bool cleaned=panel.imported()->referenceRiskCountForTest()==0;
    const bool pass=marked && detailValid && invalidated && refused && cleaned;
    qInfo() << "C007_NATIVE_QT_ROUTE" << pass << marked << detailValid
            << invalidated << refused << cleaned << "SI_NOT_RUN";
    return pass?0:1;
}

// C_008: real PADS bytes -> Rust V4 -> Qt selection, risk and stale invalidation.
static int runC008ViaSelftest(const QString &importer) {
    QTemporaryFile source;
    if(!source.open())return 2;
    const QByteArray bytes(
        "!PADS-POWERPCB-V9.4-MILS! DESIGN DATABASE ASCII FILE 1.0\n"
        "*PCB*\nMAXLAYER 4\n"
        "*VIA*\nSIMPLEVIA 15 3\n-2 35 R\n-1 35 R\n0 35 R\n"
        "*LINES*\n"
        "RA COPPER 100 200 1 1 0 NET_REFA\n"
        "COPCLS 5 0.01 0 2\n0 0\n100 0\n100 100\n0 100\n0 0\n"
        "RB COPPER 100 200 1 1 0 NET_REFB\n"
        "COPCLS 5 0.01 0 3\n0 0\n100 0\n100 100\n0 100\n0 0\n"
        "*ROUTE*\n*SIGNAL* NET_SIG\nU1.1 U2.2\n"
        "130 250 1 10 0\n150 250 4 10 0 SIMPLEVIA\n170 250 4 10 0\n"
        "*SIGNAL* NET_REFA\nR1.1 R2.2\n300 400 2 10 0\n350 400 2 10 0\n"
        "*SIGNAL* NET_REFB\nR3.1 R4.2\n300 400 3 10 0\n350 400 3 10 0\n"
        "*END*\n");
    if(source.write(bytes)!=bytes.size() || !source.flush())return 2;
    PreviewImportPanel panel(importer);
    QEventLoop load;
    panel.setStatusCallback([&load](const QString &s) {
        if(s.startsWith("PARTIAL") || s.startsWith("FAILED"))load.quit();
    });
    if(!panel.openPath(source.fileName()))return 2;
    QTimer::singleShot(8000,&load,&QEventLoop::quit);
    load.exec();
    if(!panel.importStatus().startsWith("PARTIAL") ||
       panel.imported()->viaCount()!=1)return 1;
    C005ReferenceRiskController controller(panel.imported(),importer);
    controller.resetSource(source.fileName(),panel.acceptedSourceSha256());
    auto *net=controller.findChild<QLineEdit *>("c005ReferenceNet");
    auto *netB=controller.findChild<QLineEdit *>("c008ReferenceNetB");
    auto *route=controller.findChild<QLineEdit *>("c007RouteIndices");
    auto *mode=controller.findChild<QCheckBox *>("c008ViaMode");
    auto *refB=controller.findChild<QSpinBox *>("c005RefLayer");
    auto *run=controller.findChild<QPushButton *>("c005RunAudit");
    if(!net || !netB || !route || !mode || !refB || !run)return 2;
    // Ref layer B has a separate spinbox; don't accidentally re-use A.
    const auto spinBoxes=controller.findChildren<QSpinBox *>();
    QSpinBox *referenceB=nullptr;
    for(auto *box:spinBoxes)if(box!=refB && box->value()==2 &&
        box->objectName().isEmpty())referenceB=box;
    if(!referenceB)return 2;
    QString detail;
    panel.imported()->setDetailsCallback([&detail](const QString &d){detail=d;});
    net->setText("NET_REFA");
    netB->setText("NET_REFB");
    referenceB->setValue(3);
    route->setText("0,1");
    mode->setChecked(true);
    run->click();
    QEventLoop audit;
    QTimer poll;
    QObject::connect(&poll,&QTimer::timeout,&audit,[&] {
        if(!controller.auditRunningForTest())audit.quit();
    });
    QTimer::singleShot(8000,&audit,&QEventLoop::quit);
    poll.start(20);audit.exec();poll.stop();
    const bool marked=controller.currentStatusForTest().contains("REFERENCE_TRANSFER_UNVERIFIED") &&
        panel.imported()->referenceRiskCountForTest()==1;
    auto *scene=panel.imported()->findChild<QGraphicsScene *>();
    bool picked=false;
    if(scene)for(auto *item:scene->items()) {
        if(item->data(3).toString()=="C005ReferenceRisk" &&
           item->data(2).toString().contains("REFERENCE_TRANSFER_UNVERIFIED")) {
            item->setSelected(true);
            picked=true;
        }
    }
    const bool detailValid=picked && detail.contains("P009 UNSUPPORTED");
    route->setText("1,0");
    const bool invalidated=panel.imported()->referenceRiskCountForTest()==0;
    run->click();
    QEventLoop bad;
    QTimer badPoll;
    QObject::connect(&badPoll,&QTimer::timeout,&bad,[&] {
        if(!controller.auditRunningForTest())bad.quit();
    });
    QTimer::singleShot(8000,&bad,&QEventLoop::quit);
    badPoll.start(20);bad.exec();badPoll.stop();
    const bool refused=panel.imported()->referenceRiskCountForTest()==0 &&
        controller.currentStatusForTest().contains("UNSUPPORTED");
    controller.resetSource(QString(),QByteArray());
    const bool cleared=panel.imported()->referenceRiskCountForTest()==0;
    const bool pass=marked && detailValid && invalidated && refused && cleared;
    qInfo() << "C008_NATIVE_QT_VIA" << pass << marked << detailValid
            << invalidated << refused << cleared << "SI_NOT_RUN";
    return pass?0:1;
}

// C_009: real Source Reference via -> Rust V5 -> Qt CPU/RHI candidate and stale.
static int runC009StitchSelftest(const QString &importer) {
    QTemporaryFile source;
    if(!source.open())return 2;
    const QByteArray bytes(
        "!PADS-POWERPCB-V9.4-MILS! DESIGN DATABASE ASCII FILE 1.0\n"
        "*PCB*\nMAXLAYER 4\n"
        "*VIA*\nSIMPLEVIA 15 3\n-2 35 R\n-1 35 R\n0 35 R\n"
        "*LINES*\n"
        "RA COPPER 100 200 1 1 0 NET_REFA\n"
        "COPCLS 5 0.01 0 2\n0 0\n100 0\n100 100\n0 100\n0 0\n"
        "RB COPPER 100 200 1 1 0 NET_REFA\n"
        "COPCLS 5 0.01 0 3\n0 0\n100 0\n100 100\n0 100\n0 0\n"
        "*ROUTE*\n*SIGNAL* NET_SIG\nU1.1 U2.2\n"
        "130 250 1 10 0\n150 250 4 10 0 SIMPLEVIA\n170 250 4 10 0\n"
        "*SIGNAL* NET_REFA\nR1.1 R2.2\n300 400 2 10 0\n350 400 2 10 0\n"
        "*SIGNAL* NET_REFA\nR3.1 R4.2\n300 400 3 10 0\n350 400 3 10 0\n"
        "*SIGNAL* NET_REFA\nS1.1 S2.2\n"
        "140 280 2 10 0\n180 280 3 10 0 SIMPLEVIA\n190 280 3 10 0\n"
        "*END*\n");
    if(source.write(bytes)!=bytes.size() || !source.flush())return 2;
    PreviewImportPanel panel(importer);
    QEventLoop load;
    panel.setStatusCallback([&load](const QString &s) {
        if(s.startsWith("PARTIAL") || s.startsWith("FAILED"))load.quit();
    });
    if(!panel.openPath(source.fileName()))return 2;
    QTimer::singleShot(8000,&load,&QEventLoop::quit);
    load.exec();
    if(!panel.importStatus().startsWith("PARTIAL") ||
       panel.imported()->viaCount()!=2)return 1;
    C005ReferenceRiskController controller(panel.imported(),importer);
    controller.resetSource(source.fileName(),panel.acceptedSourceSha256());
    auto *net=controller.findChild<QLineEdit *>("c005ReferenceNet");
    auto *netB=controller.findChild<QLineEdit *>("c008ReferenceNetB");
    auto *route=controller.findChild<QLineEdit *>("c007RouteIndices");
    auto *mode=controller.findChild<QCheckBox *>("c008ViaMode");
    auto *stitch=controller.findChild<QCheckBox *>("c009StitchMode");
    auto *stitchVia=controller.findChild<QSpinBox *>("c009StitchViaIndex");
    auto *refB=controller.findChild<QSpinBox *>("c005RefLayer");
    auto *run=controller.findChild<QPushButton *>("c005RunAudit");
    if(!net || !netB || !route || !mode || !stitch || !stitchVia || !refB || !run)return 2;
    // Ref layer B has a separate spinbox; don't accidentally re-use A.
    const auto spinBoxes=controller.findChildren<QSpinBox *>();
    QSpinBox *referenceB=nullptr;
    for(auto *box:spinBoxes)if(box!=refB && box->value()==2 &&
        box->objectName().isEmpty())referenceB=box;
    if(!referenceB)return 2;
    QString detail;
    panel.imported()->setDetailsCallback([&detail](const QString &d){detail=d;});
    net->setText("NET_REFA");
    netB->setText("NET_REFA");
    referenceB->setValue(3);
    route->setText("0,1");
    mode->setChecked(true);
    stitchVia->setValue(1);
    stitch->setChecked(true);
    run->click();
    QEventLoop audit;
    QTimer poll;
    QObject::connect(&poll,&QTimer::timeout,&audit,[&] {
        if(!controller.auditRunningForTest())audit.quit();
    });
    QTimer::singleShot(8000,&audit,&QEventLoop::quit);
    poll.start(20);audit.exec();poll.stop();
    const bool marked=controller.currentStatusForTest().contains("VERIFIED_SOURCE_STITCH_CANDIDATE") &&
        panel.imported()->referenceRiskCountForTest()==2;
    auto *scene=panel.imported()->findChild<QGraphicsScene *>();
    bool picked=false;
    if(scene)for(auto *item:scene->items()) {
        if(item->data(3).toString()=="C005ReferenceRisk" &&
           item->data(2).toString().contains("STITCH_CANDIDATE_RISK")) {
            item->setSelected(true);
            picked=true;
        }
    }
    const bool detailValid=picked && detail.contains("P009 UNSUPPORTED") &&
        detail.contains("display only");
    route->setText("1,0");
    const bool invalidated=panel.imported()->referenceRiskCountForTest()==0;
    run->click();
    QEventLoop bad;
    QTimer badPoll;
    QObject::connect(&badPoll,&QTimer::timeout,&bad,[&] {
        if(!controller.auditRunningForTest())bad.quit();
    });
    QTimer::singleShot(8000,&bad,&QEventLoop::quit);
    badPoll.start(20);bad.exec();badPoll.stop();
    const bool refused=panel.imported()->referenceRiskCountForTest()==0 &&
        controller.currentStatusForTest().contains("UNSUPPORTED");
    controller.resetSource(QString(),QByteArray());
    const bool cleared=panel.imported()->referenceRiskCountForTest()==0;
    const bool pass=marked && detailValid && invalidated && refused && cleared;
    qInfo() << "C009_NATIVE_QT_STITCH" << pass << marked << detailValid
            << invalidated << refused << cleared << "SI_NOT_RUN";
    return pass?0:1;
}

// C_010: real Source Copper Corridor -> Rust V6 -> Qt CPU/RHI risk and stale.
static int runC010CorridorSelftest(const QString &importer) {
    QTemporaryFile source;
    if(!source.open())return 2;
    const QByteArray bytes(
        "!PADS-POWERPCB-V9.4-MILS! DESIGN DATABASE ASCII FILE 1.0\n"
        "*PCB*\nMAXLAYER 4\n"
        "*VIA*\nSIMPLEVIA 15 3\n-2 35 R\n-1 35 R\n0 35 R\n"
        "*LINES*\n"
        "RA COPPER 100 200 1 1 0 NET_REFA\n"
        "COPCLS 5 0.01 0 2\n0 0\n100 0\n100 100\n0 100\n0 0\n"
        "RB COPPER 100 200 1 1 0 NET_REFA\n"
        "COPCLS 5 0.01 0 3\n0 0\n100 0\n100 100\n0 100\n0 0\n"
        "*ROUTE*\n*SIGNAL* NET_SIG\nU1.1 U2.2\n"
        "130 250 1 10 0\n150 250 4 10 0 SIMPLEVIA\n170 250 4 10 0\n"
        "*SIGNAL* NET_REFA\nR1.1 R2.2\n300 400 2 10 0\n350 400 2 10 0\n"
        "*SIGNAL* NET_REFA\nR3.1 R4.2\n300 400 3 10 0\n350 400 3 10 0\n"
        "*SIGNAL* NET_REFA\nS1.1 S2.2\n"
        "140 280 2 10 0\n180 280 3 10 0 SIMPLEVIA\n190 280 3 10 0\n"
        "*END*\n");
    if(source.write(bytes)!=bytes.size() || !source.flush())return 2;
    PreviewImportPanel panel(importer);
    QEventLoop load;
    panel.setStatusCallback([&load](const QString &s) {
        if(s.startsWith("PARTIAL") || s.startsWith("FAILED"))load.quit();
    });
    if(!panel.openPath(source.fileName()))return 2;
    QTimer::singleShot(8000,&load,&QEventLoop::quit);
    load.exec();
    if(!panel.importStatus().startsWith("PARTIAL") ||
       panel.imported()->viaCount()!=2)return 1;
    C005ReferenceRiskController controller(panel.imported(),importer);
    controller.resetSource(source.fileName(),panel.acceptedSourceSha256());
    auto *net=controller.findChild<QLineEdit *>("c005ReferenceNet");
    auto *netB=controller.findChild<QLineEdit *>("c008ReferenceNetB");
    auto *route=controller.findChild<QLineEdit *>("c007RouteIndices");
    auto *mode=controller.findChild<QCheckBox *>("c008ViaMode");
    auto *stitch=controller.findChild<QCheckBox *>("c009StitchMode");
    auto *stitchVia=controller.findChild<QSpinBox *>("c009StitchViaIndex");
    auto *refB=controller.findChild<QSpinBox *>("c005RefLayer");
    auto *run=controller.findChild<QPushButton *>("c005RunAudit");
    if(!net || !netB || !route || !mode || !stitch || !stitchVia || !refB || !run)return 2;
    // Ref layer B has a separate spinbox; don't accidentally re-use A.
    const auto spinBoxes=controller.findChildren<QSpinBox *>();
    QSpinBox *referenceB=nullptr;
    for(auto *box:spinBoxes)if(box!=refB && box->value()==2 &&
        box->objectName().isEmpty())referenceB=box;
    if(!referenceB)return 2;
    QString detail;
    panel.imported()->setDetailsCallback([&detail](const QString &d){detail=d;});
    net->setText("NET_REFA");
    netB->setText("NET_REFA");
    referenceB->setValue(3);
    route->setText("0,1");
    mode->setChecked(true);
    stitchVia->setValue(1);
    stitch->setChecked(true);
    auto *corridor=controller.findChild<QCheckBox *>("c010CorridorMode");
    if(!corridor)return 2;
    corridor->setChecked(true);
    run->click();
    QEventLoop audit;
    QTimer poll;
    QObject::connect(&poll,&QTimer::timeout,&audit,[&] {
        if(!controller.auditRunningForTest())audit.quit();
    });
    QTimer::singleShot(8000,&audit,&QEventLoop::quit);
    poll.start(20);audit.exec();poll.stop();
    const bool marked=controller.currentStatusForTest().contains("SAME_SOURCE_AREA_CORRIDOR_CANDIDATE") &&
        panel.imported()->referenceRiskCountForTest()==3;
    auto *scene=panel.imported()->findChild<QGraphicsScene *>();
    bool picked=false;
    if(scene)for(auto *item:scene->items()) {
        if(item->data(3).toString()=="C005ReferenceRisk" &&
           item->data(2).toString().contains("CORRIDOR_CANDIDATE_RISK")) {
            item->setSelected(true);
            picked=true;
        }
    }
    const bool detailValid=picked && detail.contains("P009 UNSUPPORTED") &&
        detail.contains("SOURCE GEOMETRY ONLY");
    route->setText("1,0");
    const bool invalidated=panel.imported()->referenceRiskCountForTest()==0;
    run->click();
    QEventLoop bad;
    QTimer badPoll;
    QObject::connect(&badPoll,&QTimer::timeout,&bad,[&] {
        if(!controller.auditRunningForTest())bad.quit();
    });
    QTimer::singleShot(8000,&bad,&QEventLoop::quit);
    badPoll.start(20);bad.exec();badPoll.stop();
    const bool refused=panel.imported()->referenceRiskCountForTest()==0 &&
        controller.currentStatusForTest().contains("UNSUPPORTED");
    controller.resetSource(QString(),QByteArray());
    const bool cleared=panel.imported()->referenceRiskCountForTest()==0;
    const bool pass=marked && detailValid && invalidated && refused && cleared;
    qInfo() << "C010_NATIVE_QT_CORRIDOR" << pass << marked << detailValid
            << invalidated << refused << cleared << "SI_NOT_RUN";
    return pass?0:1;
}

// C_013: two Source Via Pads -> Rust V9 -> Qt CPU/RHI original-size rims and stale.
static int runC014MultiCutoutSelftest(const QString &importer) {
    QTemporaryFile source;
    if(!source.open())return 2;
    const QByteArray bytes(
        "!PADS-POWERPCB-V9.4-MILS! DESIGN DATABASE ASCII FILE 1.0\n"
        "*PCB*\nMAXLAYER 4\n"
        "*VIA*\nSIMPLEVIA 15 3\n-2 35 R\n-1 35 R\n0 35 R\n"
        "*LINES*\n"
        "RA COPPER 100 200 3 1 0 NET_REFA\n"
        "COPCLS 5 0.01 0 2\n0 0\n100 0\n100 100\n0 100\n0 0\n"
        "COPCUT 5 0.01 0 2\n30 30\n70 30\n70 70\n30 70\n30 30\n"
        "COPCUT 5 0.01 0 2\n5 5\n12 5\n12 12\n5 12\n5 5\n"
        "RB COPPER 100 200 4 1 0 NET_REFA\n"
        "COPCLS 5 0.01 0 3\n0 0\n100 0\n100 100\n0 100\n0 0\n"
        "COPCUT 5 0.01 0 3\n30 30\n70 30\n70 70\n30 70\n30 30\n"
        "COPCUT 5 0.01 0 3\n5 5\n12 5\n12 12\n5 12\n5 5\n"
        "COPCUT 5 0.01 0 3\n80 5\n90 5\n90 12\n80 12\n80 5\n"
        "*ROUTE*\n*SIGNAL* NET_SIG\nU1.1 U2.2\n"
        "130 250 1 10 0\n150 250 4 10 0 SIMPLEVIA\n170 250 4 10 0\n"
        "*SIGNAL* NET_REFA\nR1.1 R2.2\n300 400 2 10 0\n350 400 2 10 0\n"
        "*SIGNAL* NET_REFA\nR3.1 R4.2\n300 400 3 10 0\n350 400 3 10 0\n"
        "*SIGNAL* NET_REFA\nS1.1 S2.2\n"
        "140 280 2 10 0\n180 280 3 10 0 SIMPLEVIA\n190 280 3 10 0\n"
        "*END*\n");
    if(source.write(bytes)!=bytes.size() || !source.flush())return 2;
    PreviewImportPanel panel(importer);
    QEventLoop load;
    panel.setStatusCallback([&load](const QString &s) {
        if(s.startsWith("PARTIAL") || s.startsWith("FAILED"))load.quit();
    });
    if(!panel.openPath(source.fileName()))return 2;
    QTimer::singleShot(8000,&load,&QEventLoop::quit);
    load.exec();
    if(!panel.importStatus().startsWith("PARTIAL") ||
       panel.imported()->viaCount()!=2)return 1;
    C005ReferenceRiskController controller(panel.imported(),importer);
    controller.resetSource(source.fileName(),panel.acceptedSourceSha256());
    auto *net=controller.findChild<QLineEdit *>("c005ReferenceNet");
    auto *netB=controller.findChild<QLineEdit *>("c008ReferenceNetB");
    auto *route=controller.findChild<QLineEdit *>("c007RouteIndices");
    auto *mode=controller.findChild<QCheckBox *>("c008ViaMode");
    auto *stitch=controller.findChild<QCheckBox *>("c009StitchMode");
    auto *stitchVia=controller.findChild<QSpinBox *>("c009StitchViaIndex");
    auto *refB=controller.findChild<QSpinBox *>("c005RefLayer");
    auto *run=controller.findChild<QPushButton *>("c005RunAudit");
    if(!net || !netB || !route || !mode || !stitch || !stitchVia || !refB || !run)return 2;
    // Ref layer B has a separate spinbox; don't accidentally re-use A.
    const auto spinBoxes=controller.findChildren<QSpinBox *>();
    QSpinBox *referenceB=nullptr;
    for(auto *box:spinBoxes)if(box!=refB && box->value()==2 &&
        box->objectName().isEmpty())referenceB=box;
    if(!referenceB)return 2;
    QString detail;
    panel.imported()->setDetailsCallback([&detail](const QString &d){detail=d;});
    net->setText("NET_REFA");
    netB->setText("NET_REFA");
    referenceB->setValue(3);
    route->setText("0,1");
    mode->setChecked(true);
    stitchVia->setValue(1);
    stitch->setChecked(true);
    auto *corridor=controller.findChild<QCheckBox *>("c010CorridorMode");
    if(!corridor)return 2;
    corridor->setChecked(true);
    auto *padMode=controller.findChild<QCheckBox *>("c011PadMode");
    if(!padMode)return 2;
    padMode->setChecked(true);
    auto *clearance=controller.findChild<QCheckBox *>("c012ClearanceMode");
    if(!clearance)return 2;
    clearance->setChecked(true);
    auto *cutout=controller.findChild<QCheckBox *>("c014MultiCutoutMode");
    if(!cutout)return 2;
    cutout->setChecked(true);
    QProcess wireProbe;
    wireProbe.start(importer,QStringList{source.fileName(),"--reference-route-v10",
                    "0,1","1","NET_REFA","2","NET_REFA","3","1"});
    if(!wireProbe.waitForFinished(5000))return 2;
    qInfo() << "C014_SOURCE_DIAGNOSTIC" << wireProbe.exitCode()
            << wireProbe.readAllStandardError()
            << wireProbe.readAllStandardOutput().left(160);
    run->click();
    QEventLoop audit;
    QTimer poll;
    QObject::connect(&poll,&QTimer::timeout,&audit,[&] {
        if(!controller.auditRunningForTest())audit.quit();
    });
    QTimer::singleShot(8000,&audit,&QEventLoop::quit);
    poll.start(20);audit.exec();poll.stop();
    qInfo() << "C014_QT_DIAGNOSTIC" << controller.currentStatusForTest()
            << panel.imported()->referenceRiskCountForTest();
    const bool marked=controller.currentStatusForTest().contains("SOURCE_CUTOUT_GAP_OBSERVED") &&
        panel.imported()->referenceRiskCountForTest()==11;
    auto *scene=panel.imported()->findChild<QGraphicsScene *>();
    bool picked=false;
    bool fullRim=false;
    if(scene)for(auto *item:scene->items()) {
        if(item->data(3).toString()=="C005ReferenceRisk" &&
           item->data(2).toString().contains("SIGNAL_MULTI_CUTOUT_CLEARANCE_RISK")) {
            item->setSelected(true);
            picked=true;
            auto *rim=qgraphicsitem_cast<QGraphicsEllipseItem *>(item);
            // Source 35 mil Pad = 0.889 mm; CPU outline must be true size.
            fullRim=rim && std::abs(rim->rect().width()-0.889)<0.000001;
        }
    }
    const bool detailValid=picked && fullRim &&
        detail.contains("P009 UNSUPPORTED") &&
        detail.contains("SOURCE GEOMETRY ONLY") && detail.contains("C_014");
    route->setText("1,0");
    const bool invalidated=panel.imported()->referenceRiskCountForTest()==0;
    run->click();
    QEventLoop bad;
    QTimer badPoll;
    QObject::connect(&badPoll,&QTimer::timeout,&bad,[&] {
        if(!controller.auditRunningForTest())bad.quit();
    });
    QTimer::singleShot(8000,&bad,&QEventLoop::quit);
    badPoll.start(20);bad.exec();badPoll.stop();
    const bool refused=panel.imported()->referenceRiskCountForTest()==0 &&
        controller.currentStatusForTest().contains("UNSUPPORTED");
    controller.resetSource(QString(),QByteArray());
    const bool cleared=panel.imported()->referenceRiskCountForTest()==0;
    const bool pass=marked && detailValid && invalidated && refused && cleared;
    qInfo() << "C014_NATIVE_QT_MULTI_CUTOUT" << pass << marked << detailValid
            << invalidated << refused << cleared << "SI_NOT_RUN";
    return pass?0:1;
}
// C_012: two Source Via Pads -> Rust V8 -> Qt CPU/RHI original-size rims and stale.
static int runC015MixedCutoutSelftest(const QString &importer) {
    QTemporaryFile source;
    if(!source.open())return 2;
    const QByteArray bytes(
        "!PADS-POWERPCB-V9.4-MILS! DESIGN DATABASE ASCII FILE 1.0\n"
        "*PCB*\nMAXLAYER 4\n"
        "*VIA*\nSIMPLEVIA 15 3\n-2 35 R\n-1 35 R\n0 35 R\n"
        "*LINES*\n"
        "RA COPPER 100 200 3 1 0 NET_REFA\n"
        "COPCLS 5 0.01 0 2\n0 0\n100 0\n100 100\n0 100\n0 0\n"
        "COPCCO 2 0.01 0 2\n30 50\n70 50\n"
        "COPCUT 5 0.01 0 2\n5 5\n12 5\n12 12\n5 12\n5 5\n"
        "RB COPPER 100 200 4 1 0 NET_REFA\n"
        "COPCLS 5 0.01 0 3\n0 0\n100 0\n100 100\n0 100\n0 0\n"
        "COPCCO 2 0.01 0 3\n30 50\n70 50\n"
        "COPCUT 5 0.01 0 3\n5 5\n12 5\n12 12\n5 12\n5 5\n"
        "COPCUT 5 0.01 0 3\n80 5\n90 5\n90 12\n80 12\n80 5\n"
        "*ROUTE*\n*SIGNAL* NET_SIG\nU1.1 U2.2\n"
        "130 250 1 10 0\n150 250 4 10 0 SIMPLEVIA\n170 250 4 10 0\n"
        "*SIGNAL* NET_REFA\nR1.1 R2.2\n300 400 2 10 0\n350 400 2 10 0\n"
        "*SIGNAL* NET_REFA\nR3.1 R4.2\n300 400 3 10 0\n350 400 3 10 0\n"
        "*SIGNAL* NET_REFA\nS1.1 S2.2\n"
        "140 280 2 10 0\n180 280 3 10 0 SIMPLEVIA\n190 280 3 10 0\n"
        "*END*\n");
    if(source.write(bytes)!=bytes.size() || !source.flush())return 2;
    PreviewImportPanel panel(importer);
    QEventLoop load;
    panel.setStatusCallback([&load](const QString &s) {
        if(s.startsWith("PARTIAL") || s.startsWith("FAILED"))load.quit();
    });
    if(!panel.openPath(source.fileName()))return 2;
    QTimer::singleShot(8000,&load,&QEventLoop::quit);
    load.exec();
    if(!panel.importStatus().startsWith("PARTIAL") ||
       panel.imported()->viaCount()!=2)return 1;
    C005ReferenceRiskController controller(panel.imported(),importer);
    controller.resetSource(source.fileName(),panel.acceptedSourceSha256());
    auto *net=controller.findChild<QLineEdit *>("c005ReferenceNet");
    auto *netB=controller.findChild<QLineEdit *>("c008ReferenceNetB");
    auto *route=controller.findChild<QLineEdit *>("c007RouteIndices");
    auto *mode=controller.findChild<QCheckBox *>("c008ViaMode");
    auto *stitch=controller.findChild<QCheckBox *>("c009StitchMode");
    auto *stitchVia=controller.findChild<QSpinBox *>("c009StitchViaIndex");
    auto *refB=controller.findChild<QSpinBox *>("c005RefLayer");
    auto *run=controller.findChild<QPushButton *>("c005RunAudit");
    if(!net || !netB || !route || !mode || !stitch || !stitchVia || !refB || !run)return 2;
    // Ref layer B has a separate spinbox; don't accidentally re-use A.
    const auto spinBoxes=controller.findChildren<QSpinBox *>();
    QSpinBox *referenceB=nullptr;
    for(auto *box:spinBoxes)if(box!=refB && box->value()==2 &&
        box->objectName().isEmpty())referenceB=box;
    if(!referenceB)return 2;
    QString detail;
    panel.imported()->setDetailsCallback([&detail](const QString &d){detail=d;});
    net->setText("NET_REFA");
    netB->setText("NET_REFA");
    referenceB->setValue(3);
    route->setText("0,1");
    mode->setChecked(true);
    stitchVia->setValue(1);
    stitch->setChecked(true);
    auto *corridor=controller.findChild<QCheckBox *>("c010CorridorMode");
    if(!corridor)return 2;
    corridor->setChecked(true);
    auto *padMode=controller.findChild<QCheckBox *>("c011PadMode");
    if(!padMode)return 2;
    padMode->setChecked(true);
    auto *clearance=controller.findChild<QCheckBox *>("c012ClearanceMode");
    if(!clearance)return 2;
    clearance->setChecked(true);
    auto *cutout=controller.findChild<QCheckBox *>("c015MixedCutoutMode");
    if(!cutout)return 2;
    cutout->setChecked(true);
    QProcess wireProbe;
    wireProbe.start(importer,QStringList{source.fileName(),"--reference-route-v11",
                    "0,1","1","NET_REFA","2","NET_REFA","3","1"});
    if(!wireProbe.waitForFinished(5000))return 2;
    qInfo() << "C015_SOURCE_DIAGNOSTIC" << wireProbe.exitCode()
            << wireProbe.readAllStandardError()
            << wireProbe.readAllStandardOutput().left(160);
    run->click();
    QEventLoop audit;
    QTimer poll;
    QObject::connect(&poll,&QTimer::timeout,&audit,[&] {
        if(!controller.auditRunningForTest())audit.quit();
    });
    QTimer::singleShot(8000,&audit,&QEventLoop::quit);
    poll.start(20);audit.exec();poll.stop();
    qInfo() << "C015_QT_DIAGNOSTIC" << controller.currentStatusForTest()
            << panel.imported()->referenceRiskCountForTest();
    const bool marked=controller.currentStatusForTest().contains("SOURCE_CUTOUT_GAP_OBSERVED") &&
        panel.imported()->referenceRiskCountForTest()>=3;
    auto *scene=panel.imported()->findChild<QGraphicsScene *>();
    bool picked=false;
    bool fullRim=false;
    if(scene)for(auto *item:scene->items()) {
        if(item->data(3).toString()=="C005ReferenceRisk" &&
           item->data(2).toString().contains("SIGNAL_MULTI_CUTOUT_CLEARANCE_RISK")) {
            item->setSelected(true);
            picked=true;
            auto *rim=qgraphicsitem_cast<QGraphicsEllipseItem *>(item);
            // Source 35 mil Pad = 0.889 mm; CPU outline must be true size.
            fullRim=rim && std::abs(rim->rect().width()-0.889)<0.000001;
        }
    }
    const bool detailValid=picked && fullRim &&
        detail.contains("P009 UNSUPPORTED") &&
        detail.contains("SOURCE GEOMETRY ONLY") && detail.contains("C_015");
    route->setText("1,0");
    const bool invalidated=panel.imported()->referenceRiskCountForTest()==0;
    run->click();
    QEventLoop bad;
    QTimer badPoll;
    QObject::connect(&badPoll,&QTimer::timeout,&bad,[&] {
        if(!controller.auditRunningForTest())bad.quit();
    });
    QTimer::singleShot(8000,&bad,&QEventLoop::quit);
    badPoll.start(20);bad.exec();badPoll.stop();
    const bool refused=panel.imported()->referenceRiskCountForTest()==0 &&
        controller.currentStatusForTest().contains("UNSUPPORTED");
    controller.resetSource(QString(),QByteArray());
    const bool cleared=panel.imported()->referenceRiskCountForTest()==0;
    const bool pass=marked && detailValid && invalidated && refused && cleared;
    qInfo() << "C015_NATIVE_QT_MULTI_CUTOUT" << pass << marked << detailValid
            << invalidated << refused << cleared << "SI_NOT_RUN";
    return pass?0:1;
}
// C_012: two Source Via Pads -> Rust V8 -> Qt CPU/RHI original-size rims and stale.
static int runC013CutoutClearanceSelftest(const QString &importer) {
    QTemporaryFile source;
    if(!source.open())return 2;
    const QByteArray bytes(
        "!PADS-POWERPCB-V9.4-MILS! DESIGN DATABASE ASCII FILE 1.0\n"
        "*PCB*\nMAXLAYER 4\n"
        "*VIA*\nSIMPLEVIA 15 3\n-2 35 R\n-1 35 R\n0 35 R\n"
        "*LINES*\n"
        "RA COPPER 100 200 2 1 0 NET_REFA\n"
        "COPCLS 5 0.01 0 2\n0 0\n100 0\n100 100\n0 100\n0 0\n"
        "COPCUT 5 0.01 0 2\n30 30\n70 30\n70 70\n30 70\n30 30\n"
        "RB COPPER 100 200 2 1 0 NET_REFA\n"
        "COPCLS 5 0.01 0 3\n0 0\n100 0\n100 100\n0 100\n0 0\n"
        "COPCUT 5 0.01 0 3\n30 30\n70 30\n70 70\n30 70\n30 30\n"
        "*ROUTE*\n*SIGNAL* NET_SIG\nU1.1 U2.2\n"
        "130 250 1 10 0\n150 250 4 10 0 SIMPLEVIA\n170 250 4 10 0\n"
        "*SIGNAL* NET_REFA\nR1.1 R2.2\n300 400 2 10 0\n350 400 2 10 0\n"
        "*SIGNAL* NET_REFA\nR3.1 R4.2\n300 400 3 10 0\n350 400 3 10 0\n"
        "*SIGNAL* NET_REFA\nS1.1 S2.2\n"
        "140 280 2 10 0\n180 280 3 10 0 SIMPLEVIA\n190 280 3 10 0\n"
        "*END*\n");
    if(source.write(bytes)!=bytes.size() || !source.flush())return 2;
    PreviewImportPanel panel(importer);
    QEventLoop load;
    panel.setStatusCallback([&load](const QString &s) {
        if(s.startsWith("PARTIAL") || s.startsWith("FAILED"))load.quit();
    });
    if(!panel.openPath(source.fileName()))return 2;
    QTimer::singleShot(8000,&load,&QEventLoop::quit);
    load.exec();
    if(!panel.importStatus().startsWith("PARTIAL") ||
       panel.imported()->viaCount()!=2)return 1;
    C005ReferenceRiskController controller(panel.imported(),importer);
    controller.resetSource(source.fileName(),panel.acceptedSourceSha256());
    auto *net=controller.findChild<QLineEdit *>("c005ReferenceNet");
    auto *netB=controller.findChild<QLineEdit *>("c008ReferenceNetB");
    auto *route=controller.findChild<QLineEdit *>("c007RouteIndices");
    auto *mode=controller.findChild<QCheckBox *>("c008ViaMode");
    auto *stitch=controller.findChild<QCheckBox *>("c009StitchMode");
    auto *stitchVia=controller.findChild<QSpinBox *>("c009StitchViaIndex");
    auto *refB=controller.findChild<QSpinBox *>("c005RefLayer");
    auto *run=controller.findChild<QPushButton *>("c005RunAudit");
    if(!net || !netB || !route || !mode || !stitch || !stitchVia || !refB || !run)return 2;
    // Ref layer B has a separate spinbox; don't accidentally re-use A.
    const auto spinBoxes=controller.findChildren<QSpinBox *>();
    QSpinBox *referenceB=nullptr;
    for(auto *box:spinBoxes)if(box!=refB && box->value()==2 &&
        box->objectName().isEmpty())referenceB=box;
    if(!referenceB)return 2;
    QString detail;
    panel.imported()->setDetailsCallback([&detail](const QString &d){detail=d;});
    net->setText("NET_REFA");
    netB->setText("NET_REFA");
    referenceB->setValue(3);
    route->setText("0,1");
    mode->setChecked(true);
    stitchVia->setValue(1);
    stitch->setChecked(true);
    auto *corridor=controller.findChild<QCheckBox *>("c010CorridorMode");
    if(!corridor)return 2;
    corridor->setChecked(true);
    auto *padMode=controller.findChild<QCheckBox *>("c011PadMode");
    if(!padMode)return 2;
    padMode->setChecked(true);
    auto *clearance=controller.findChild<QCheckBox *>("c012ClearanceMode");
    if(!clearance)return 2;
    clearance->setChecked(true);
    auto *cutout=controller.findChild<QCheckBox *>("c013CutoutMode");
    if(!cutout)return 2;
    cutout->setChecked(true);
    run->click();
    QEventLoop audit;
    QTimer poll;
    QObject::connect(&poll,&QTimer::timeout,&audit,[&] {
        if(!controller.auditRunningForTest())audit.quit();
    });
    QTimer::singleShot(8000,&audit,&QEventLoop::quit);
    poll.start(20);audit.exec();poll.stop();
    const bool marked=controller.currentStatusForTest().contains("SOURCE_CUTOUT_GAP_OBSERVED") &&
        panel.imported()->referenceRiskCountForTest()==11;
    auto *scene=panel.imported()->findChild<QGraphicsScene *>();
    bool picked=false;
    bool fullRim=false;
    if(scene)for(auto *item:scene->items()) {
        if(item->data(3).toString()=="C005ReferenceRisk" &&
           item->data(2).toString().contains("SIGNAL_CUTOUT_CLEARANCE_RISK")) {
            item->setSelected(true);
            picked=true;
            auto *rim=qgraphicsitem_cast<QGraphicsEllipseItem *>(item);
            // Source 35 mil Pad = 0.889 mm; CPU outline must be true size.
            fullRim=rim && std::abs(rim->rect().width()-0.889)<0.000001;
        }
    }
    const bool detailValid=picked && fullRim &&
        detail.contains("P009 UNSUPPORTED") &&
        detail.contains("SOURCE GEOMETRY ONLY") && detail.contains("C_013");
    route->setText("1,0");
    const bool invalidated=panel.imported()->referenceRiskCountForTest()==0;
    run->click();
    QEventLoop bad;
    QTimer badPoll;
    QObject::connect(&badPoll,&QTimer::timeout,&bad,[&] {
        if(!controller.auditRunningForTest())bad.quit();
    });
    QTimer::singleShot(8000,&bad,&QEventLoop::quit);
    badPoll.start(20);bad.exec();badPoll.stop();
    const bool refused=panel.imported()->referenceRiskCountForTest()==0 &&
        controller.currentStatusForTest().contains("UNSUPPORTED");
    controller.resetSource(QString(),QByteArray());
    const bool cleared=panel.imported()->referenceRiskCountForTest()==0;
    const bool pass=marked && detailValid && invalidated && refused && cleared;
    qInfo() << "C013_NATIVE_QT_VIA_PAD_CLEARANCE" << pass << marked << detailValid
            << invalidated << refused << cleared << "SI_NOT_RUN";
    return pass?0:1;
}
// C_012: two Source Via Pads -> Rust V8 -> Qt CPU/RHI original-size rims and stale.
static int runC012PadClearanceSelftest(const QString &importer) {
    QTemporaryFile source;
    if(!source.open())return 2;
    const QByteArray bytes(
        "!PADS-POWERPCB-V9.4-MILS! DESIGN DATABASE ASCII FILE 1.0\n"
        "*PCB*\nMAXLAYER 4\n"
        "*VIA*\nSIMPLEVIA 15 3\n-2 35 R\n-1 35 R\n0 35 R\n"
        "*LINES*\n"
        "RA COPPER 100 200 1 1 0 NET_REFA\n"
        "COPCLS 5 0.01 0 2\n0 0\n100 0\n100 100\n0 100\n0 0\n"
        "RB COPPER 100 200 1 1 0 NET_REFA\n"
        "COPCLS 5 0.01 0 3\n0 0\n100 0\n100 100\n0 100\n0 0\n"
        "*ROUTE*\n*SIGNAL* NET_SIG\nU1.1 U2.2\n"
        "130 250 1 10 0\n150 250 4 10 0 SIMPLEVIA\n170 250 4 10 0\n"
        "*SIGNAL* NET_REFA\nR1.1 R2.2\n300 400 2 10 0\n350 400 2 10 0\n"
        "*SIGNAL* NET_REFA\nR3.1 R4.2\n300 400 3 10 0\n350 400 3 10 0\n"
        "*SIGNAL* NET_REFA\nS1.1 S2.2\n"
        "140 280 2 10 0\n180 280 3 10 0 SIMPLEVIA\n190 280 3 10 0\n"
        "*END*\n");
    if(source.write(bytes)!=bytes.size() || !source.flush())return 2;
    PreviewImportPanel panel(importer);
    QEventLoop load;
    panel.setStatusCallback([&load](const QString &s) {
        if(s.startsWith("PARTIAL") || s.startsWith("FAILED"))load.quit();
    });
    if(!panel.openPath(source.fileName()))return 2;
    QTimer::singleShot(8000,&load,&QEventLoop::quit);
    load.exec();
    if(!panel.importStatus().startsWith("PARTIAL") ||
       panel.imported()->viaCount()!=2)return 1;
    C005ReferenceRiskController controller(panel.imported(),importer);
    controller.resetSource(source.fileName(),panel.acceptedSourceSha256());
    auto *net=controller.findChild<QLineEdit *>("c005ReferenceNet");
    auto *netB=controller.findChild<QLineEdit *>("c008ReferenceNetB");
    auto *route=controller.findChild<QLineEdit *>("c007RouteIndices");
    auto *mode=controller.findChild<QCheckBox *>("c008ViaMode");
    auto *stitch=controller.findChild<QCheckBox *>("c009StitchMode");
    auto *stitchVia=controller.findChild<QSpinBox *>("c009StitchViaIndex");
    auto *refB=controller.findChild<QSpinBox *>("c005RefLayer");
    auto *run=controller.findChild<QPushButton *>("c005RunAudit");
    if(!net || !netB || !route || !mode || !stitch || !stitchVia || !refB || !run)return 2;
    // Ref layer B has a separate spinbox; don't accidentally re-use A.
    const auto spinBoxes=controller.findChildren<QSpinBox *>();
    QSpinBox *referenceB=nullptr;
    for(auto *box:spinBoxes)if(box!=refB && box->value()==2 &&
        box->objectName().isEmpty())referenceB=box;
    if(!referenceB)return 2;
    QString detail;
    panel.imported()->setDetailsCallback([&detail](const QString &d){detail=d;});
    net->setText("NET_REFA");
    netB->setText("NET_REFA");
    referenceB->setValue(3);
    route->setText("0,1");
    mode->setChecked(true);
    stitchVia->setValue(1);
    stitch->setChecked(true);
    auto *corridor=controller.findChild<QCheckBox *>("c010CorridorMode");
    if(!corridor)return 2;
    corridor->setChecked(true);
    auto *padMode=controller.findChild<QCheckBox *>("c011PadMode");
    if(!padMode)return 2;
    padMode->setChecked(true);
    auto *clearance=controller.findChild<QCheckBox *>("c012ClearanceMode");
    if(!clearance)return 2;
    clearance->setChecked(true);
    run->click();
    QEventLoop audit;
    QTimer poll;
    QObject::connect(&poll,&QTimer::timeout,&audit,[&] {
        if(!controller.auditRunningForTest())audit.quit();
    });
    QTimer::singleShot(8000,&audit,&QEventLoop::quit);
    poll.start(20);audit.exec();poll.stop();
    const bool marked=controller.currentStatusForTest().contains("SOURCE_PAD_SEPARATE_OBSERVED") &&
        panel.imported()->referenceRiskCountForTest()==9;
    auto *scene=panel.imported()->findChild<QGraphicsScene *>();
    bool picked=false;
    bool fullRim=false;
    if(scene)for(auto *item:scene->items()) {
        if(item->data(3).toString()=="C005ReferenceRisk" &&
           item->data(2).toString().contains("VIA_PAD_CLEARANCE_RISK")) {
            item->setSelected(true);
            picked=true;
            auto *rim=qgraphicsitem_cast<QGraphicsEllipseItem *>(item);
            // Source 35 mil Pad = 0.889 mm; CPU outline must be true size.
            fullRim=rim && std::abs(rim->rect().width()-0.889)<0.000001;
        }
    }
    const bool detailValid=picked && fullRim &&
        detail.contains("P009 UNSUPPORTED") &&
        detail.contains("SOURCE GEOMETRY ONLY") && detail.contains("C_012");
    route->setText("1,0");
    const bool invalidated=panel.imported()->referenceRiskCountForTest()==0;
    run->click();
    QEventLoop bad;
    QTimer badPoll;
    QObject::connect(&badPoll,&QTimer::timeout,&bad,[&] {
        if(!controller.auditRunningForTest())bad.quit();
    });
    QTimer::singleShot(8000,&bad,&QEventLoop::quit);
    badPoll.start(20);bad.exec();badPoll.stop();
    const bool refused=panel.imported()->referenceRiskCountForTest()==0 &&
        controller.currentStatusForTest().contains("UNSUPPORTED");
    controller.resetSource(QString(),QByteArray());
    const bool cleared=panel.imported()->referenceRiskCountForTest()==0;
    const bool pass=marked && detailValid && invalidated && refused && cleared;
    qInfo() << "C012_NATIVE_QT_VIA_PAD_CLEARANCE" << pass << marked << detailValid
            << invalidated << refused << cleared << "SI_NOT_RUN";
    return pass?0:1;
}
// C_011: real Source Copper Corridor -> Rust V6 -> Qt CPU/RHI risk and stale.
static int runC011PadFootprintSelftest(const QString &importer) {
    QTemporaryFile source;
    if(!source.open())return 2;
    const QByteArray bytes(
        "!PADS-POWERPCB-V9.4-MILS! DESIGN DATABASE ASCII FILE 1.0\n"
        "*PCB*\nMAXLAYER 4\n"
        "*VIA*\nSIMPLEVIA 15 3\n-2 35 R\n-1 35 R\n0 35 R\n"
        "*LINES*\n"
        "RA COPPER 100 200 1 1 0 NET_REFA\n"
        "COPCLS 5 0.01 0 2\n0 0\n100 0\n100 100\n0 100\n0 0\n"
        "RB COPPER 100 200 1 1 0 NET_REFA\n"
        "COPCLS 5 0.01 0 3\n0 0\n100 0\n100 100\n0 100\n0 0\n"
        "*ROUTE*\n*SIGNAL* NET_SIG\nU1.1 U2.2\n"
        "130 250 1 10 0\n150 250 4 10 0 SIMPLEVIA\n170 250 4 10 0\n"
        "*SIGNAL* NET_REFA\nR1.1 R2.2\n300 400 2 10 0\n350 400 2 10 0\n"
        "*SIGNAL* NET_REFA\nR3.1 R4.2\n300 400 3 10 0\n350 400 3 10 0\n"
        "*SIGNAL* NET_REFA\nS1.1 S2.2\n"
        "140 280 2 10 0\n180 280 3 10 0 SIMPLEVIA\n190 280 3 10 0\n"
        "*END*\n");
    if(source.write(bytes)!=bytes.size() || !source.flush())return 2;
    PreviewImportPanel panel(importer);
    QEventLoop load;
    panel.setStatusCallback([&load](const QString &s) {
        if(s.startsWith("PARTIAL") || s.startsWith("FAILED"))load.quit();
    });
    if(!panel.openPath(source.fileName()))return 2;
    QTimer::singleShot(8000,&load,&QEventLoop::quit);
    load.exec();
    if(!panel.importStatus().startsWith("PARTIAL") ||
       panel.imported()->viaCount()!=2)return 1;
    C005ReferenceRiskController controller(panel.imported(),importer);
    controller.resetSource(source.fileName(),panel.acceptedSourceSha256());
    auto *net=controller.findChild<QLineEdit *>("c005ReferenceNet");
    auto *netB=controller.findChild<QLineEdit *>("c008ReferenceNetB");
    auto *route=controller.findChild<QLineEdit *>("c007RouteIndices");
    auto *mode=controller.findChild<QCheckBox *>("c008ViaMode");
    auto *stitch=controller.findChild<QCheckBox *>("c009StitchMode");
    auto *stitchVia=controller.findChild<QSpinBox *>("c009StitchViaIndex");
    auto *refB=controller.findChild<QSpinBox *>("c005RefLayer");
    auto *run=controller.findChild<QPushButton *>("c005RunAudit");
    if(!net || !netB || !route || !mode || !stitch || !stitchVia || !refB || !run)return 2;
    // Ref layer B has a separate spinbox; don't accidentally re-use A.
    const auto spinBoxes=controller.findChildren<QSpinBox *>();
    QSpinBox *referenceB=nullptr;
    for(auto *box:spinBoxes)if(box!=refB && box->value()==2 &&
        box->objectName().isEmpty())referenceB=box;
    if(!referenceB)return 2;
    QString detail;
    panel.imported()->setDetailsCallback([&detail](const QString &d){detail=d;});
    net->setText("NET_REFA");
    netB->setText("NET_REFA");
    referenceB->setValue(3);
    route->setText("0,1");
    mode->setChecked(true);
    stitchVia->setValue(1);
    stitch->setChecked(true);
    auto *corridor=controller.findChild<QCheckBox *>("c010CorridorMode");
    if(!corridor)return 2;
    corridor->setChecked(true);
    auto *padMode=controller.findChild<QCheckBox *>("c011PadMode");
    if(!padMode)return 2;
    padMode->setChecked(true);
    run->click();
    QEventLoop audit;
    QTimer poll;
    QObject::connect(&poll,&QTimer::timeout,&audit,[&] {
        if(!controller.auditRunningForTest())audit.quit();
    });
    QTimer::singleShot(8000,&audit,&QEventLoop::quit);
    poll.start(20);audit.exec();poll.stop();
    const bool marked=controller.currentStatusForTest().contains("PAD_FOOTPRINT_CONTAINED_CANDIDATE") &&
        panel.imported()->referenceRiskCountForTest()==5;
    auto *scene=panel.imported()->findChild<QGraphicsScene *>();
    bool picked=false;
    bool fullRim=false;
    if(scene)for(auto *item:scene->items()) {
        if(item->data(3).toString()=="C005ReferenceRisk" &&
           item->data(2).toString().contains("STITCH_PAD_FOOTPRINT_RISK")) {
            item->setSelected(true);
            picked=true;
            auto *rim=qgraphicsitem_cast<QGraphicsEllipseItem *>(item);
            // Source 35 mil Pad = 0.889 mm; CPU outline must be true size.
            fullRim=rim && std::abs(rim->rect().width()-0.889)<0.000001;
        }
    }
    const bool detailValid=picked && fullRim &&
        detail.contains("P009 UNSUPPORTED") &&
        detail.contains("SOURCE GEOMETRY ONLY");
    route->setText("1,0");
    const bool invalidated=panel.imported()->referenceRiskCountForTest()==0;
    run->click();
    QEventLoop bad;
    QTimer badPoll;
    QObject::connect(&badPoll,&QTimer::timeout,&bad,[&] {
        if(!controller.auditRunningForTest())bad.quit();
    });
    QTimer::singleShot(8000,&bad,&QEventLoop::quit);
    badPoll.start(20);bad.exec();badPoll.stop();
    const bool refused=panel.imported()->referenceRiskCountForTest()==0 &&
        controller.currentStatusForTest().contains("UNSUPPORTED");
    controller.resetSource(QString(),QByteArray());
    const bool cleared=panel.imported()->referenceRiskCountForTest()==0;
    const bool pass=marked && detailValid && invalidated && refused && cleared;
    qInfo() << "C011_NATIVE_QT_PAD_FOOTPRINT" << pass << marked << detailValid
            << invalidated << refused << cleared << "SI_NOT_RUN";
    return pass?0:1;
}

static int runC016MixedCutoutSelftest(const QString &importer) {
    QTemporaryFile source;
    if(!source.open())return 2;
    const QByteArray bytes(
        "!PADS-POWERPCB-V9.4-MILS! DESIGN DATABASE ASCII FILE 1.0\n"
        "*PCB*\nMAXLAYER 4\n"
        "*VIA*\nSIMPLEVIA 15 3\n-2 35 R\n-1 35 R\n0 35 R\n"
        "*LINES*\n"
        "RA COPPER 100 200 3 1 0 NET_REFA\n"
        "COPCLS 5 0.01 0 2\n0 0\n100 0\n100 100\n0 100\n0 0\n"
        "COPCCO 2 0.01 0 2\n30 50\n70 50\n"
        "COPCUT 5 0.01 0 2\n5 5\n12 5\n12 12\n5 12\n5 5\n"
        "RB COPPER 100 200 4 1 0 NET_REFA\n"
        "COPCLS 5 0.01 0 3\n0 0\n100 0\n100 100\n0 100\n0 0\n"
        "COPCCO 2 0.01 0 3\n30 50\n70 50\n"
        "COPCUT 5 0.01 0 3\n5 5\n12 5\n12 12\n5 12\n5 5\n"
        "COPCUT 5 0.01 0 3\n80 5\n90 5\n90 12\n80 12\n80 5\n"
        "*ROUTE*\n*SIGNAL* NET_SIG\nU1.1 U2.2\n"
        "130 250 1 10 0\n150 250 4 10 0 SIMPLEVIA\n170 250 4 10 0\n"
        "*SIGNAL* NET_REFA\nR1.1 R2.2\n300 400 2 10 0\n350 400 2 10 0\n"
        "*SIGNAL* NET_REFA\nR3.1 R4.2\n300 400 3 10 0\n350 400 3 10 0\n"
        "*SIGNAL* NET_REFA\nS1.1 S2.2\n"
        "140 280 2 10 0\n180 280 3 10 0 SIMPLEVIA\n190 280 3 10 0\n"
        "*END*\n");
    if(source.write(bytes)!=bytes.size() || !source.flush())return 2;
    PreviewImportPanel panel(importer);
    QEventLoop load;
    panel.setStatusCallback([&load](const QString &s) {
        if(s.startsWith("PARTIAL") || s.startsWith("FAILED"))load.quit();
    });
    if(!panel.openPath(source.fileName()))return 2;
    QTimer::singleShot(8000,&load,&QEventLoop::quit);
    load.exec();
    if(!panel.importStatus().startsWith("PARTIAL") ||
       panel.imported()->viaCount()!=2)return 1;
    C005ReferenceRiskController controller(panel.imported(),importer);
    controller.resetSource(source.fileName(),panel.acceptedSourceSha256());
    auto *net=controller.findChild<QLineEdit *>("c005ReferenceNet");
    auto *netB=controller.findChild<QLineEdit *>("c008ReferenceNetB");
    auto *route=controller.findChild<QLineEdit *>("c007RouteIndices");
    auto *mode=controller.findChild<QCheckBox *>("c008ViaMode");
    auto *stitch=controller.findChild<QCheckBox *>("c009StitchMode");
    auto *stitchVia=controller.findChild<QSpinBox *>("c009StitchViaIndex");
    auto *refB=controller.findChild<QSpinBox *>("c005RefLayer");
    auto *run=controller.findChild<QPushButton *>("c005RunAudit");
    if(!net || !netB || !route || !mode || !stitch || !stitchVia || !refB || !run)return 2;
    // Ref layer B has a separate spinbox; don't accidentally re-use A.
    const auto spinBoxes=controller.findChildren<QSpinBox *>();
    QSpinBox *referenceB=nullptr;
    for(auto *box:spinBoxes)if(box!=refB && box->value()==2 &&
        box->objectName().isEmpty())referenceB=box;
    if(!referenceB)return 2;
    QString detail;
    panel.imported()->setDetailsCallback([&detail](const QString &d){detail=d;});
    net->setText("NET_REFA");
    netB->setText("NET_REFA");
    referenceB->setValue(3);
    route->setText("0,1");
    mode->setChecked(true);
    stitchVia->setValue(1);
    stitch->setChecked(true);
    auto *corridor=controller.findChild<QCheckBox *>("c010CorridorMode");
    if(!corridor)return 2;
    corridor->setChecked(true);
    auto *padMode=controller.findChild<QCheckBox *>("c011PadMode");
    if(!padMode)return 2;
    padMode->setChecked(true);
    auto *clearance=controller.findChild<QCheckBox *>("c012ClearanceMode");
    if(!clearance)return 2;
    clearance->setChecked(true);
    auto *cutout=controller.findChild<QCheckBox *>("c015MixedCutoutMode");
    if(!cutout)return 2;
    cutout->setChecked(true);
    auto *padVoid=controller.findChild<QCheckBox *>("c016StitchPadCutoutMode");
    if(!padVoid)return 2;
    padVoid->setChecked(true);
    QProcess wireProbe;
    wireProbe.start(importer,QStringList{source.fileName(),"--reference-route-v12",
                    "0,1","1","NET_REFA","2","NET_REFA","3","1"});
    if(!wireProbe.waitForFinished(5000))return 2;
    qInfo() << "C016_SOURCE_DIAGNOSTIC" << wireProbe.exitCode()
            << wireProbe.readAllStandardError()
            << wireProbe.readAllStandardOutput().left(160);
    run->click();
    QEventLoop audit;
    QTimer poll;
    QObject::connect(&poll,&QTimer::timeout,&audit,[&] {
        if(!controller.auditRunningForTest())audit.quit();
    });
    QTimer::singleShot(8000,&audit,&QEventLoop::quit);
    poll.start(20);audit.exec();poll.stop();
    qInfo() << "C016_QT_DIAGNOSTIC" << controller.currentStatusForTest()
            << panel.imported()->referenceRiskCountForTest();
    const bool marked=controller.currentStatusForTest().contains("STITCH_PAD_FULL_COPPER_FOOTPRINT_CANDIDATE") &&
        panel.imported()->referenceRiskCountForTest()>=3;
    auto *scene=panel.imported()->findChild<QGraphicsScene *>();
    bool picked=false;
    bool fullRim=false;
    if(scene)for(auto *item:scene->items()) {
        if(item->data(3).toString()=="C005ReferenceRisk" &&
           item->data(2).toString().contains("STITCH_PAD_FOOTPRINT_RISK") &&
           item->data(2).toString().contains("C_016")) {
            scene->clearSelection();
            item->setSelected(true);
            picked=true;
            auto *rim=qgraphicsitem_cast<QGraphicsEllipseItem *>(item);
            // Source 35 mil Pad = 0.889 mm; CPU outline must be true size.
            fullRim=rim && std::abs(rim->rect().width()-0.889)<0.000001;
            break; // keep the selected C_016 property text, not C_011's marker
        }
    }
    qInfo() << "C016_QT_DETAIL_CHECK" << picked << fullRim << detail;
    const bool detailValid=picked && fullRim &&
        detail.contains("P009 UNSUPPORTED") &&
        detail.contains("STITCH PAD GEOMETRY ONLY") && detail.contains("C_016");
    route->setText("1,0");
    const bool invalidated=panel.imported()->referenceRiskCountForTest()==0;
    run->click();
    QEventLoop bad;
    QTimer badPoll;
    QObject::connect(&badPoll,&QTimer::timeout,&bad,[&] {
        if(!controller.auditRunningForTest())bad.quit();
    });
    QTimer::singleShot(8000,&bad,&QEventLoop::quit);
    badPoll.start(20);bad.exec();badPoll.stop();
    const bool refused=panel.imported()->referenceRiskCountForTest()==0 &&
        controller.currentStatusForTest().contains("UNSUPPORTED");
    controller.resetSource(QString(),QByteArray());
    const bool cleared=panel.imported()->referenceRiskCountForTest()==0;
    const bool pass=marked && detailValid && invalidated && refused && cleared;
    qInfo() << "C016_NATIVE_QT_MULTI_CUTOUT" << pass << marked << detailValid
            << invalidated << refused << cleared << "SI_NOT_RUN";
    return pass?0:1;
}
// C_012: two Source Via Pads -> Rust V8 -> Qt CPU/RHI original-size rims and stale.
// C_021: independent real Rust importer -> Qt two source-COPCLS area audit.
static int runC021ReferenceAreaSelftest(const QString &importer) {
    QTemporaryFile source;
    if(!source.open())return 2;
    const QByteArray bytes(
        "!PADS-POWERPCB-V9.4-MILS! DESIGN DATABASE ASCII FILE 1.0\n"
        "*PCB*\nMAXLAYER 4\n"
        "*LINES*\n"
        "RA COPPER 0 0 1 1 0 NET_REF\n"
        "COPCLS 5 0.01 0 2\n100 100\n250 100\n250 200\n100 200\n100 100\n"
        "RB COPPER 0 0 1 1 0 NET_REF\n"
        "COPCLS 5 0.01 0 2\n200 100\n400 100\n400 200\n200 200\n200 100\n"
        "*ROUTE*\n*SIGNAL* NET_SIG\nU1.1 U2.2\n"
        "150 150 1 10 0\n350 150 1 10 0\n"
        "*SIGNAL* NET_REF\nR1.1 R2.2\n"
        "120 180 2 10 0\n180 180 2 10 0\n"
        "*END*\n");
    if(source.write(bytes)!=bytes.size() || !source.flush())return 2;
    PreviewImportPanel panel(importer);
    QEventLoop load;
    panel.setStatusCallback([&load](const QString &s) {
        if(s.startsWith("PARTIAL") || s.startsWith("FAILED"))load.quit();
    });
    if(!panel.openPath(source.fileName()))return 2;
    QTimer::singleShot(8000,&load,&QEventLoop::quit);
    load.exec();
    if(!panel.importStatus().startsWith("PARTIAL") ||
       panel.imported()->copperCount()!=2)return 1;
    C005ReferenceRiskController controller(panel.imported(),importer);
    controller.resetSource(source.fileName(),panel.acceptedSourceSha256());
    auto *net=controller.findChild<QLineEdit *>("c005ReferenceNet");
    auto *areaA=controller.findChild<QLineEdit *>("c021AreaNameA");
    auto *areaB=controller.findChild<QLineEdit *>("c021AreaNameB");
    auto *mode=controller.findChild<QCheckBox *>("c021AreaMode");
    auto *run=controller.findChild<QPushButton *>("c005RunAudit");
    if(!net || !areaA || !areaB || !mode || !run)return 2;
    QString detail;
    panel.imported()->setDetailsCallback([&detail](const QString &s){detail=s;});
    net->setText("NET_REF");
    areaA->setText("RA");
    areaB->setText("RB");
    mode->setChecked(true);
    run->click();
    QEventLoop audit;
    QTimer poll;
    QObject::connect(&poll,&QTimer::timeout,&audit,[&] {
        if(!controller.auditRunningForTest())audit.quit();
    });
    QTimer::singleShot(8000,&audit,&QEventLoop::quit);
    poll.start(20);audit.exec();poll.stop();
    const bool marked=controller.currentStatusForTest().contains("POSITIVE_AREA_OVERLAP_CANDIDATE")
        && panel.imported()->referenceRiskCountForTest()==1;
    auto *scene=panel.imported()->findChild<QGraphicsScene *>();
    bool picked=false;
    if(scene)for(auto *item:scene->items()) {
        if(item->data(3).toString()=="C005ReferenceRisk" &&
           item->data(2).toString().contains("CORRIDOR_CANDIDATE_RISK")) {
            item->setSelected(true);picked=true;
        }
    }
    const bool details=picked && detail.contains("C_021") &&
        detail.contains("P009 UNSUPPORTED") && detail.contains("SI NOT_RUN");
    areaB->setText("UNKNOWN");
    const bool stale=panel.imported()->referenceRiskCountForTest()==0;
    run->click();
    QEventLoop rejected;
    QTimer rejectedPoll;
    QObject::connect(&rejectedPoll,&QTimer::timeout,&rejected,[&] {
        if(!controller.auditRunningForTest())rejected.quit();
    });
    QTimer::singleShot(8000,&rejected,&QEventLoop::quit);
    rejectedPoll.start(20);rejected.exec();rejectedPoll.stop();
    const bool invalid=panel.imported()->referenceRiskCountForTest()==0 &&
        (controller.currentStatusForTest().contains("C_021 REQUIRES TWO") ||
         controller.currentStatusForTest().contains("UNSUPPORTED"));
    controller.resetSource(QString(),QByteArray());
    const bool cleared=panel.imported()->referenceRiskCountForTest()==0;
    const bool pass=marked && details && stale && invalid && cleared;
    qInfo() << "C021_NATIVE_QT_SOURCE_RECTANGLE" << pass << marked << details
            << stale << invalid << cleared << "SI_NOT_RUN";
    return pass?0:1;
}

static int runC022MultiAreaSelftest(const QString &importer) {
    QTemporaryFile source;
    if(!source.open())return 2;
    const QByteArray bytes(
        "!PADS-POWERPCB-V9.4-MILS! DESIGN DATABASE ASCII FILE 1.0\n"
        "*PCB*\nMAXLAYER 4\n"
        "*LINES*\n"
        "RA COPPER 0 0 1 1 0 NET_REF\n"
        "COPCLS 5 0.01 0 2\n100 100\n250 100\n250 200\n100 200\n100 100\n"
        "RB COPPER 0 0 1 1 0 NET_REF\n"
        "COPCLS 5 0.01 0 2\n200 100\n350 100\n350 200\n200 200\n200 100\n"
        "RC COPPER 0 0 1 1 0 NET_REF\n"
        "COPCLS 5 0.01 0 2\n500 100\n650 100\n650 200\n500 200\n500 100\n"
        "*ROUTE*\n*SIGNAL* NET_SIG\nU1.1 U2.2\n"
        "150 150 1 10 0\n350 150 1 10 0\n"
        "*SIGNAL* NET_REF\nR1.1 R2.2\n"
        "120 180 2 10 0\n180 180 2 10 0\n"
        "*END*\n");
    if(source.write(bytes)!=bytes.size() || !source.flush())return 2;
    PreviewImportPanel panel(importer);
    QEventLoop load;
    panel.setStatusCallback([&load](const QString &s) {
        if(s.startsWith("PARTIAL") || s.startsWith("FAILED"))load.quit();
    });
    if(!panel.openPath(source.fileName()))return 2;
    QTimer::singleShot(8000,&load,&QEventLoop::quit);
    load.exec();
    if(!panel.importStatus().startsWith("PARTIAL") ||
       panel.imported()->copperCount()!=3)return 1;
    C005ReferenceRiskController controller(panel.imported(),importer);
    controller.resetSource(source.fileName(),panel.acceptedSourceSha256());
    auto *net=controller.findChild<QLineEdit *>("c005ReferenceNet");
    auto *names=controller.findChild<QLineEdit *>("c022AreaNames");
    auto *mode=controller.findChild<QCheckBox *>("c022AreaMode");
    auto *run=controller.findChild<QPushButton *>("c005RunAudit");
    if(!net || !names || !mode || !run)return 2;
    QString detail;
    panel.imported()->setDetailsCallback([&detail](const QString &s){detail=s;});
    net->setText("NET_REF");
    names->setText("RA,RB,RC");
    mode->setChecked(true);
    run->click();
    QEventLoop audit;
    QTimer poll;
    QObject::connect(&poll,&QTimer::timeout,&audit,[&] {
        if(!controller.auditRunningForTest())audit.quit();
    });
    QTimer::singleShot(8000,&audit,&QEventLoop::quit);
    poll.start(20);audit.exec();poll.stop();
    const bool marked=controller.currentStatusForTest().contains("DISCONNECTED_ISLAND_RISK") &&
                      panel.imported()->referenceRiskCountForTest()==3;
    auto *scene=panel.imported()->findChild<QGraphicsScene *>();
    bool picked=false;
    if(scene)for(auto *item:scene->items()) {
        if(item->data(3).toString()=="C005ReferenceRisk" &&
           item->data(2).toString().contains("CORRIDOR_CANDIDATE_RISK")) {
            item->setSelected(true);picked=true;break;
        }
    }
    const bool details=picked && detail.contains("C_022") &&
        detail.contains("P009 UNSUPPORTED") && detail.contains("SI NOT_RUN");
    names->setText("RA,RB,WRONG");
    const bool stale=panel.imported()->referenceRiskCountForTest()==0;
    run->click();
    QEventLoop rejected;
    QTimer rejectedPoll;
    QObject::connect(&rejectedPoll,&QTimer::timeout,&rejected,[&] {
        if(!controller.auditRunningForTest())rejected.quit();
    });
    QTimer::singleShot(8000,&rejected,&QEventLoop::quit);
    rejectedPoll.start(20);rejected.exec();rejectedPoll.stop();
    const bool invalid=panel.imported()->referenceRiskCountForTest()==0 &&
        (controller.currentStatusForTest().contains("UNSUPPORTED") ||
         controller.currentStatusForTest().contains("SOURCE AREAS"));
    controller.resetSource(QString(),QByteArray());
    const bool cleared=panel.imported()->referenceRiskCountForTest()==0;
    const bool pass=marked && details && stale && invalid && cleared;
    qInfo()<<"C022_NATIVE_QT_MULTI_AREA"<<pass<<marked<<details<<stale<<invalid<<cleared<<"SI_NOT_RUN";
    return pass?0:1;
}

static int runC023CorridorSelftest(const QString &importer) {
    QTemporaryFile source;
    if(!source.open())return 2;
    const QByteArray bytes(
        "!PADS-POWERPCB-V9.4-MILS! DESIGN DATABASE ASCII FILE 1.0\n"
        "*PCB*\nMAXLAYER 4\n"
        "*LINES*\n"
        "RA COPPER 0 0 1 1 0 NET_REF\n"
        "COPCLS 5 0.01 0 2\n100 100\n250 100\n250 200\n100 200\n100 100\n"
        "RB COPPER 0 0 1 1 0 NET_REF\n"
        "COPCLS 5 0.01 0 2\n200 100\n350 100\n350 200\n200 200\n200 100\n"
        "RC COPPER 0 0 1 1 0 NET_REF\n"
        "COPCLS 5 0.01 0 2\n500 100\n650 100\n650 200\n500 200\n500 100\n"
        "*ROUTE*\n*SIGNAL* NET_SIG\nU1.1 U2.2\n"
        "150 150 1 10 0\n550 150 1 10 0\n"
        "*SIGNAL* NET_REF\nR1.1 R2.2\n"
        "120 180 2 10 0\n180 180 2 10 0\n"
        "*END*\n");
    if(source.write(bytes)!=bytes.size() || !source.flush())return 2;
    PreviewImportPanel panel(importer);
    QEventLoop load;
    panel.setStatusCallback([&load](const QString &s) {
        if(s.startsWith("PARTIAL") || s.startsWith("FAILED"))load.quit();
    });
    if(!panel.openPath(source.fileName()))return 2;
    QTimer::singleShot(8000,&load,&QEventLoop::quit);
    load.exec();
    if(!panel.importStatus().startsWith("PARTIAL") ||
       panel.imported()->copperCount()!=3)return 1;
    C005ReferenceRiskController controller(panel.imported(),importer);
    controller.resetSource(source.fileName(),panel.acceptedSourceSha256());
    auto *net=controller.findChild<QLineEdit *>("c005ReferenceNet");
    auto *names=controller.findChild<QLineEdit *>("c022AreaNames");
    auto *mode=controller.findChild<QCheckBox *>("c023CorridorMode");
    auto *run=controller.findChild<QPushButton *>("c005RunAudit");
    if(!net || !names || !mode || !run)return 2;
    QString detail;
    panel.imported()->setDetailsCallback([&detail](const QString &s){detail=s;});
    net->setText("NET_REF");
    names->setText("RA,RB,RC");
    mode->setChecked(true);
    run->click();
    QEventLoop audit;
    QTimer poll;
    QObject::connect(&poll,&QTimer::timeout,&audit,[&] {
        if(!controller.auditRunningForTest())audit.quit();
    });
    QTimer::singleShot(8000,&audit,&QEventLoop::quit);
    poll.start(20);audit.exec();poll.stop();
    const bool marked=controller.currentStatusForTest().contains("REFERENCE_GAP_RISK") &&
                      panel.imported()->referenceRiskCountForTest()==4;
    auto *scene=panel.imported()->findChild<QGraphicsScene *>();
    bool picked=false;
    if(scene)for(auto *item:scene->items()) {
        if(item->data(3).toString()=="C005ReferenceRisk" &&
           item->data(2).toString().contains("C_023")) {
            item->setSelected(true);picked=true;break;
        }
    }
    const bool details=picked && detail.contains("C_023") &&
        detail.contains("P009 UNSUPPORTED") && detail.contains("SI NOT_RUN");
    names->setText("RA,RB,WRONG");
    const bool stale=panel.imported()->referenceRiskCountForTest()==0;
    run->click();
    QEventLoop rejected;
    QTimer rejectedPoll;
    QObject::connect(&rejectedPoll,&QTimer::timeout,&rejected,[&] {
        if(!controller.auditRunningForTest())rejected.quit();
    });
    QTimer::singleShot(8000,&rejected,&QEventLoop::quit);
    rejectedPoll.start(20);rejected.exec();rejectedPoll.stop();
    const bool invalid=panel.imported()->referenceRiskCountForTest()==0 &&
        (controller.currentStatusForTest().contains("UNSUPPORTED") ||
         controller.currentStatusForTest().contains("C_023 REQUIRES"));
    controller.resetSource(QString(),QByteArray());
    const bool cleared=panel.imported()->referenceRiskCountForTest()==0;
    const bool pass=marked && details && stale && invalid && cleared;
    qInfo()<<"C023_NATIVE_QT_CORRIDOR"<<pass<<marked<<details<<stale<<invalid<<cleared<<"SI_NOT_RUN";
    return pass?0:1;
}


// D_056_05 actual native RHI scene-model and source-shape picking acceptance.
// A headless CI model test does not certify a physical GPU adapter or pixels.
static int runD05605RhiModelSmoke() {
#ifdef BOARDSI_RHI_ARTWORK
    auto key=[](QByteArray bytes) {
        bytes.append('\0');
        return QString::fromLatin1(bytes.toHex());
    };
    const QString sha(64,QLatin1Char('a'));
    const QString frame=key("frame"),stack=key("stack"),drill=key("drill");
    d056ipc::Source src;src.sha=sha;
    src.frames.push_back(d056ipc::Frame{frame,"PADS tick",
        "127:500000000","0:1","0:1",0,false,false});
    for(int i=1;i<=4;++i) {
        src.layerIds.push_back(key("layer-"+QByteArray::number(i)));
        src.layerOrders.push_back(i-1);
    }
    d056ipc::Stack pads;pads.id=stack;
    pads.pads.push_back(d056ipc::Pad{1,"CONDUCTIVE","ANNULUS",
        "127:85000","127:170000"});
    pads.pads.push_back(d056ipc::Pad{2,"ANTIPAD","CIRCLE",
        "127:50000","0:1"});
    pads.pads.push_back(d056ipc::Pad{4,"CONDUCTIVE","RECT",
        "127:100000","127:125000"});
    src.stacks.push_back(pads);
    src.drills.push_back(d056ipc::Drill{drill,"127:500000",1,4,true});
    src.vias.push_back(d056ipc::Via{key("via"),stack,drill,"-",frame,
        "THROUGH",1000,2000,1,4});
    d05605::Model model;
    if(!d05605::make(src,sha,model) || model.glyphs.size()!=3)
        return 1;
    BoardSiRhiItem item;
    item.setWidth(800); item.setHeight(600);
    item.loadCanonical(model);
    if(item.primitiveCount()!=3 || item.sourceGeneration()==0)
        return 1;
    const QPointF centre(0.254,-0.508);
    const QPointF hole=item.canonicalScreenForTest(centre);
    const QPointF ring=item.canonicalScreenForTest(centre+QPointF(0.5,0.0));
    if(item.canonicalHitForTest(hole)!=-1 ||
       item.canonicalHitForTest(ring)!=2)
        return 1; // Topmost visible conductive Rect, never an Antipad.
    QVector<bool> layerMask(5,false);
    layerMask[1]=true;
    item.filter(layerMask,"All nets");
    if(item.canonicalHitForTest(hole)!=-1 ||
       item.canonicalHitForTest(ring)!=0)
        return 1; // L1 annulus only; physical L2 AntiPad remains nonselectable.
    layerMask.fill(false);
    layerMask[2]=true;
    item.filter(layerMask,"All nets");
    if(item.canonicalHitForTest(ring)!=-1)return 1;
    item.load(0,{}, {}, {});
    if(item.primitiveCount()!=0)return 1; // Legacy scene reset discards stale Canonical.
    qInfo("D05605_RHI_SOURCE_LAYER_MODEL_PASS; PHYSICAL_GPU_NOT_VERIFIED");
#endif
    return 0;
}

// D_056_05: actual top-level Properties panel must acknowledge a Canonical
// source import, never report NOTHING IMPORTED after a verified source load.
static int runD05605PropertiesSmoke(const QString &binary,const QString &source) {
    PreviewWindow window{QString()};
    auto *panel=window.importPanel();
    panel->setCanonicalImporterBinaryForTest(binary);
    if(!panel->openCanonicalPath(source))return 1;
    QEventLoop loop;
    QTimer poll,deadline;
    deadline.setSingleShot(true);
    bool timedOut=false;
    QObject::connect(&deadline,&QTimer::timeout,&loop,[&] {
        timedOut=true;loop.quit();
    });
    QObject::connect(&poll,&QTimer::timeout,&loop,[&] {
        if(!panel->busy() && !panel->importStatus().startsWith("RUNNING"))loop.quit();
    });
    poll.start(25);deadline.start(45000);loop.exec();
    if(timedOut ||
       !panel->importStatus().startsWith("CANONICAL SOURCE GEOMETRY") ||
       !panel->imported()->canonicalMode() ||
       !panel->imported()->canonicalGlyphCount())
        return 1;
    panel->artworkTabs()->setCurrentWidget(panel->imported());
    if(!panel->imported()->selectCanonicalGlyph(0))return 1;
    QCoreApplication::processEvents(QEventLoop::AllEvents,20);
    const QString properties=window.displayedProperties();
    const bool ok=properties.contains("CANONICAL PADSTACK") &&
        properties.contains("Canonical Via") &&
        properties.contains("SOURCE SHA256") &&
        properties.contains("Drill") &&
        !properties.contains("NOTHING IMPORTED");
    qInfo()<<"D05605_MAIN_PROPERTIES"<<(ok?"PASS":"FAIL")<<properties.left(220);
    return ok?0:1;
}

#include "e011_stackup_main_test.h"

// E_021 cross-format regression on the ACTUAL PreviewWindow, not the panel
// alone: a rejected/cancelled ODB candidate cannot relabel accepted PADS.
static int runE021CrossFormatRetentionSelftest(
    const QString &padsBinary,const QString &padsFixture,const QString &odbBinary) {
    PreviewWindow window(QString(),QString(),QString(),padsBinary);
    auto *panel=window.importPanel();
    panel->setOdbImporterBinaryForTest(odbBinary);
    const auto drain=[panel]() {
        QEventLoop loop;
        QTimer poll,timeout;
        timeout.setSingleShot(true);
        QObject::connect(&timeout,&QTimer::timeout,&loop,&QEventLoop::quit);
        QObject::connect(&poll,&QTimer::timeout,&loop,[&]{
            if(!panel->busy())loop.quit();
        });
        timeout.start(30000);poll.start(10);loop.exec();
        return !panel->busy();
    };
    if(!window.openCandidate(padsFixture) || !drain() ||
       !panel->importStatus().startsWith("PARTIAL") ||
       panel->acceptedSourceSha256().size()!=64)return 1;
    const QByteArray acceptedSha=panel->acceptedSourceSha256();
    const QString acceptedName=QFileInfo(padsFixture).fileName();
    if(!window.displayedProperties().contains(acceptedName) ||
       !window.displayedProperties().contains("PADS V9.4") ||
       !window.displayedResultSummary().contains("Imported PCB: PARTIAL"))return 1;
    QTemporaryDir temp;
    if(!temp.isValid())return 1;
    QDir dir(temp.path());
    const QString rejected=dir.filePath("rejected-odb-candidate");
    if(window.openOdbCandidate(rejected,"pcb") ||
       !panel->importStatus().contains("PREVIOUS ARTWORK RETAINED") ||
       panel->acceptedSourceSha256()!=acceptedSha ||
       !window.displayedProperties().contains(acceptedName) ||
       window.displayedProperties().contains("rejected-odb-candidate") ||
       !window.displayedResultSummary().contains("Imported PCB: PARTIAL"))return 1;
    if(!dir.mkpath("matrix") || !dir.mkpath("steps/pcb/layers/sig1") ||
       !dir.mkpath("steps/pcb/layers/sig2"))return 1;
    const auto write=[&](const QString &p,const QByteArray &data) {
        QFile file(dir.filePath(p));
        return file.open(QIODevice::WriteOnly|QIODevice::Truncate) &&
               file.write(data)==data.size() && file.flush();
    };
    const QByteArray matrix=
        "STEP {\nCOL=1\nNAME=pcb\n}\n"
        "LAYER {\nROW=1\nCONTEXT=BOARD\nTYPE=SIGNAL\nNAME=sig1\nPOLARITY=POSITIVE\n}\n"
        "LAYER {\nROW=2\nCONTEXT=BOARD\nTYPE=SIGNAL\nNAME=sig2\nPOLARITY=POSITIVE\n}\n";
    const QByteArray features="UNITS=MM\nF 2\n$0 r100\n$1 rect200x100 M\n"
                              "L 0 0 1.5 0 0 P 0\nP 1.5 0 1 P 0 0\n";
    if(!write("matrix/matrix",matrix) ||
       !write("steps/pcb/layers/sig1/features",features) ||
       !write("steps/pcb/layers/sig2/features",features))return 1;
    if(!window.openOdbCandidate(temp.path(),"pcb"))return 1;
    auto *cancel=panel->findChild<QPushButton*>("importCancelButton");
    if(!cancel || !cancel->isEnabled())return 1;
    cancel->click();
    if(!drain() || !panel->importStatus().contains("PREVIOUS ARTWORK RETAINED") ||
       panel->acceptedSourceSha256()!=acceptedSha ||
       !window.displayedProperties().contains(acceptedName) ||
       window.displayedProperties().contains(QFileInfo(temp.path()).fileName()) ||
       !window.displayedProperties().contains("PADS V9.4") ||
       !window.displayedResultSummary().contains("Imported PCB: PARTIAL"))return 1;
    return 0;
}



// F_003_1 actual MAIN Preview + QProcess native file smoke. No mock worker.
// Qt's repeating timer is serviced between source import, save, reload and
// malformed-file rejection; all operations use the production menu handlers.
static int runF0031NativeSelftest(const QString &nativeBinary,
                                  const QString &canonicalBinary,
                                  const QString &source) {
    QTemporaryDir directory;
    if(!directory.isValid()) return 2;
    const QString original=directory.path()+"/roundtrip.bsi";
    const QString copy=directory.path()+"/copy.bsi";
    const QString bad=directory.path()+"/corrupt.bsi";
    QFile damaged(bad);
    if(!damaged.open(QIODevice::WriteOnly) ||
       damaged.write("not a SQLite native design")<=0) return 2;
    damaged.close();
    // F_009: source disappears after Native Save; subsequent Open must be
    // exclusively driven by .bsi Reader, never by the original CAD file.
    const QString localSource=directory.path()+"/import-source.asc";
    if(!QFile::copy(source,localSource))return 2;
    const int expectedItems=3;
    const int expectedFilterItems=5;
    PreviewWindow window(QString(),QString(),QString(),canonicalBinary,nativeBinary);
    window.show();
    if(!window.openCanonicalCandidate(localSource)) return 2;
    QEventLoop loop;
    QTimer tick;
    tick.setInterval(30);
    QElapsedTimer elapsed;
    elapsed.start();
    int phase=0, eventTicks=0;
    bool success=false;
    QString failure;
    QObject::connect(&tick,&QTimer::timeout,&loop,[&] {
        ++eventTicks;
        if(elapsed.elapsed()>85000) {
            failure="timeout at phase "+QString::number(phase);
            loop.quit();return;
        }
        const QString st=window.nativePanel()->status();
        if(phase==0) {
            const QString import=window.importPanel()->importStatus();
            if(import.startsWith("FAILED") || import.startsWith("CANCELLED")) {
                failure="Canonical import failed: "+import;loop.quit();return;
            }
            if(!import.startsWith("CANONICAL SOURCE GEOMETRY")) return;
            if(!window.saveNativeCandidate(original)) {
                failure="main Native Save Project handler rejected accepted Canonical";
                loop.quit();return;
            }
            phase=1;return;
        }
        if(st.startsWith("FAILED")) {
            if(phase==4 && window.nativePanel()->loadedPath()==copy) {
                // Deliberately corrupt file must not destroy accepted .bsi.
                if(!window.openNativeCandidate(copy)) {
                    failure="cannot reopen previous valid native after rejected candidate";
                    loop.quit();return;
                }
                phase=5;return;
            }
            failure="native operation failed: "+st;loop.quit();return;
        }
        if(!st.startsWith("COMPLETED")) return;
        if(phase==1) {
            if(!QFileInfo(original).isFile() || !QFile::remove(localSource) ||
               !window.openNativeCandidate(original)) {
                failure="native file missing or source-independent Open rejected";
                loop.quit();return;
            }
            phase=2;return;
        }
        if(phase==2) {
            auto *scene=window.nativePanel()->findChild<QGraphicsView *>("f006KiCadArtwork");
            auto *layers=window.nativePanel()->findChild<QComboBox *>("f006KiCadLayerFilter");
            bool selectionAndFilter=false;
            bool sourceOrientation=false;
            if(scene && scene->scene() && layers &&
               scene->scene()->items().size()==expectedItems) {
                for(auto *item:scene->scene()->items()) {
                    if(item->type()==QGraphicsLineItem::Type) {
                        const QLineF line=static_cast<QGraphicsLineItem *>(item)->line();
                        if(std::abs(line.y1()+5.08)<1.0e-9 &&
                           std::abs(line.y2()+5.08)<1.0e-9)
                            sourceOrientation=true;
                    }
                }
                auto *pick=scene->scene()->items().first();
                pick->setSelected(true);
                const bool selected=pick->isSelected();
                layers->setCurrentIndex(1);
                int visible=0;
                for(auto *item:scene->scene()->items())
                    if(item->isVisible()) ++visible;
                QGraphicsItem *via=nullptr;
                for(auto *item:scene->scene()->items())
                    if(item->data(0).toString()=="*")via=item;
                bool inventoryCorrect=via &&
                    via->data(1).toStringList().contains("Top") &&
                    via->data(1).toStringList().contains("Bottom") &&
                    !via->data(1).toStringList().contains("Inner 2");
                if(inventoryCorrect) {
                    layers->setCurrentIndex(2);
                    inventoryCorrect=!via->isVisible();
                    layers->setCurrentIndex(4);
                    inventoryCorrect=inventoryCorrect && via->isVisible();
                }
                layers->setCurrentIndex(0);
                selectionAndFilter=selected && visible==2 && inventoryCorrect;
            }
            if(window.nativePanel()->loadedPath()!=original ||
               !window.nativePanel()->status().contains("open") ||
               !selectionAndFilter || !sourceOrientation ||
               !scene || !scene->scene() || scene->scene()->items().size()!=expectedItems ||
               !layers || layers->count()!=expectedFilterItems ||
               !window.nativePanel()->findChild<QPlainTextEdit *>("f0031NativeSummary")
                      ->toPlainText().contains("SOURCE artwork") ||
               !window.copyNativeCandidate(copy)) {
                failure="PADS native artwork/Layer/Save As rejected";
                loop.quit();return;
            }
            phase=3;return;
        }
        if(phase==3) {
            if(!QFileInfo(copy).isFile() || !window.openNativeCandidate(bad)) {
                failure="Native Save As failed or malformed Open not started";
                loop.quit();return;
            }
            phase=4;return;
        }
        if(phase==5) {
            auto *view=window.nativePanel()->findChild<QGraphicsView *>("f006KiCadArtwork");
            success=window.nativePanel()->loadedPath()==copy &&
                    window.nativePanel()->status().contains("open") &&
                    window.nativePanel()->findChild<QPlainTextEdit *>("f0031NativeSummary")
                        ->toPlainText().contains("STRUCTURALLY LOADED") &&
                    view && view->scene() &&
                    view->scene()->items().size()==expectedItems &&
                    eventTicks>4;
            if(!success)failure="native receipt/event-loop/reload mismatch";
            loop.quit();
        }
    });
    tick.start();loop.exec();tick.stop();
    qInfo().noquote() << QJsonDocument(QJsonObject{
        {"schema","boardsi-f0031-main-native-v1"},
        {"pass",success},{"phase",phase},{"event_loop_ticks",eventTicks},
        {"error",failure},{"physical_si","NOT_RUN"}
    }).toJson(QJsonDocument::Compact);
    return success ? 0 : 1;
}

// F_003_1 independent lifecycle proof using the actual MAIN Qt controller and
// an OS process (not a simulated receipt). Rust pause injection requires the
// explicit f0031-qualification feature; normal production worker lacks it.
static int runF0031LifecycleSelftest(const QString &nativeBinary,
                                      const QString &padsSource) {
    QTemporaryDir directory;
    if (!directory.isValid()) return 2;
    const QString accepted = directory.path()+"/accepted.bsi";
    const QString rejected = directory.path()+"/old-request.bsi";
    const QString markerCancel = directory.path()+"/pause-cancel.signal";
    const QString markerTimeout = directory.path()+"/pause-timeout.signal";
    QFile fixture(padsSource);
    if(!fixture.open(QIODevice::ReadOnly)) return 2;
    const QByteArray digest=QCryptographicHash::hash(fixture.readAll(),
                                    QCryptographicHash::Sha256).toHex();
    fixture.close();
    QProcess seed;
    seed.start(nativeBinary,{"save-pads",padsSource,accepted,QString::fromLatin1(digest)});
    if(!seed.waitForStarted(15000) || !seed.waitForFinished(30000) ||
       seed.exitStatus()!=QProcess::NormalExit || seed.exitCode()!=0 ||
       !QFile::copy(accepted,rejected)) {
        qCritical().noquote() << "F0031 lifecycle fixture preparation failed:"
                              << seed.readAllStandardError();
        return 2;
    }
    PreviewWindow window(QString(),QString(),QString(),QString(),nativeBinary);
    window.show();
    auto *panel=window.nativePanel();
    int ticks=0;
    auto until=[&ticks](const std::function<bool()> &condition,int deadlineMs=12000) {
        if(condition()) return true;
        QEventLoop loop;
        QTimer poll;
        QElapsedTimer watch;
        bool passed=false;
        watch.start();
        poll.setInterval(20);
        QObject::connect(&poll,&QTimer::timeout,&loop,[&]{
            ++ticks;
            if(condition()) {passed=true;loop.quit();}
            else if(watch.elapsed()>=deadlineMs) loop.quit();
        });
        poll.start();
        loop.exec();
        return passed;
    };
    QString error;
    bool cancelOk=false,timeoutOk=false,staleOk=false;
    const auto clearFault=[]{
        qunsetenv("BOARDSI_F0031_QUAL_MODE");
        qunsetenv("BOARDSI_F0031_QUAL_MARKER");
    };
    clearFault();
    if(!window.openNativeCandidate(accepted) ||
       !until([&] {return !panel->busy() && panel->status().startsWith("COMPLETED");})) {
        error="baseline Native Open failed";
    } else {
        const QString baseline=panel->findChild<QPlainTextEdit *>("f0031NativeSummary")
                                    ->toPlainText();
        qputenv("BOARDSI_F0031_QUAL_MODE","pause-before-open");
        qputenv("BOARDSI_F0031_QUAL_MARKER",QFile::encodeName(markerCancel));
        if(!window.openNativeCandidate(rejected) ||
           !until([&] {return QFileInfo::exists(markerCancel);}) ||
           !panel->busy() ||
           window.openNativeCandidate(rejected)) {
            error="actual cancellation worker did not pause or busy request was accepted";
        } else {
            const int before=ticks;
            // Keep Qt's event loop alive with a genuinely paused child process.
            const bool responsive=until([&]{return ticks>=before+6;},4000);
            panel->cancel();
            cancelOk=responsive &&
                until([&]{return !panel->busy() &&
                                  panel->status().startsWith("CANCELLED");}) &&
                panel->loadedPath()==accepted &&
                panel->findChild<QPlainTextEdit *>("f0031NativeSummary")
                    ->toPlainText()==baseline;
            if(!cancelOk) error="cancel lost last-good or blocked Qt event loop";
        }
        clearFault();
        if(error.isEmpty()) {
            // The cancelled old-request path must never become the accepted
            // document even after starting a new successful real child.
            staleOk=window.openNativeCandidate(accepted) &&
                until([&]{return !panel->busy() &&
                                    panel->status().startsWith("COMPLETED");}) &&
                panel->loadedPath()==accepted;
            if(!staleOk) error="cancelled old request overwrote later Open";
        }
        if(error.isEmpty()) {
            panel->setTimeoutForTest(500);
            qputenv("BOARDSI_F0031_QUAL_MODE","pause-before-open");
            qputenv("BOARDSI_F0031_QUAL_MARKER",QFile::encodeName(markerTimeout));
            if(!window.openNativeCandidate(rejected) ||
               !until([&]{return QFileInfo::exists(markerTimeout);},4000)) {
                error="timeout worker never started";
            } else {
                timeoutOk=until([&]{return !panel->busy() &&
                        panel->status().contains("BSI_WORKER_TIMEOUT");},6500) &&
                    panel->loadedPath()==accepted &&
                    panel->findChild<QPlainTextEdit *>("f0031NativeSummary")
                        ->toPlainText()==baseline;
                if(!timeoutOk) error="timeout failed to terminate child or retain last-good";
            }
            clearFault();
            panel->setTimeoutForTest(60000);
            if(error.isEmpty()) {
                // Timeout must not leave a stale QProcess completion that could
                // be consumed as an acknowledgement of this new successful Open.
                staleOk=staleOk && window.openNativeCandidate(accepted) &&
                    until([&]{return !panel->busy() &&
                                    panel->status().startsWith("COMPLETED");}) &&
                    panel->loadedPath()==accepted &&
                    panel->findChild<QPlainTextEdit *>("f0031NativeSummary")
                        ->toPlainText()==baseline;
                if(!staleOk) error="timed-out worker result contaminated new Open";
            }
        }
    }
    clearFault();
    if(panel->busy()) panel->cancel();
    const bool passed=error.isEmpty() && cancelOk && timeoutOk && staleOk && ticks>12;
    qInfo().noquote() << QJsonDocument(QJsonObject{
        {"schema","boardsi-f0031-native-lifecycle-v1"},
        {"pass",passed},{"cancel_ok",cancelOk},{"timeout_ok",timeoutOk},
        {"stale_response_ok",staleOk},{"event_loop_ticks",ticks},
        {"error",error},{"physical_si","NOT_RUN"}
    }).toJson(QJsonDocument::Compact);
    return passed ? 0 : 1;
}

// F_005: real MAIN Qt ODB import -> source-bound native Save -> Open,
// then stale-source Save rejection. Uses the E_021 bounded synthetic subset.
static int runF005NativeOdbSelftest(const QString &odbBinary,const QString &nativeBinary) {
    QTemporaryDir temp;
    if(!temp.isValid()) return 2;
    const QString root=temp.path()+"/odb";
    if(!QDir().mkpath(root+"/matrix") ||
       !QDir().mkpath(root+"/steps/pcb/layers/sig1") ||
       !QDir().mkpath(root+"/steps/pcb/layers/sig2")) return 2;
    const QByteArray matrix=
        "STEP {\nCOL=1\nNAME=pcb\n}\n"
        "LAYER {\nROW=1\nCONTEXT=BOARD\nTYPE=SIGNAL\nNAME=sig1\nPOLARITY=POSITIVE\n}\n"
        "LAYER {\nROW=2\nCONTEXT=BOARD\nTYPE=SIGNAL\nNAME=sig2\nPOLARITY=POSITIVE\n}\n";
    // Deliberately asymmetric Y: compare Native replay against the
    // existing ODB source-to-Qt convention (positive board Y => negative Qt Y).
    const QByteArray feature="UNITS=MM\nF 2\n$0 r100\n$1 rect200x100 M\n"
                             "L 0 0 1.5 0.75 0 P 0\nP 1.5 0.75 1 P 0 0\n";
    const auto writeFile=[](const QString &path,const QByteArray &bytes) {
        QFile f(path);
        return f.open(QIODevice::WriteOnly|QIODevice::Truncate) &&
               f.write(bytes)==bytes.size() && f.flush();
    };
    const QString first=root+"/steps/pcb/layers/sig1/features";
    if(!writeFile(root+"/matrix/matrix",matrix) ||
       !writeFile(first,feature) ||
       !writeFile(root+"/steps/pcb/layers/sig2/features",feature)) return 2;
    const QString target=temp.path()+"/roundtrip.bsi";
    const QString stale=temp.path()+"/must-not-create.bsi";
    const QString hiddenSource=temp.path()+"/odb-source-unavailable";
    PreviewWindow window(QString(),QString(),QString(),odbBinary,nativeBinary);
    window.importPanel()->setOdbImporterBinaryForTest(odbBinary);
    window.show();
    if(!window.openOdbCandidate(root,"pcb")) return 2;
    QEventLoop loop;
    QTimer tick;
    QElapsedTimer elapsed;
    int phase=0, eventTicks=0;
    bool pass=false;
    QString failure;
    elapsed.start();
    tick.setInterval(25);
    QObject::connect(&tick,&QTimer::timeout,&loop,[&] {
        ++eventTicks;
        if(elapsed.elapsed()>85000) {
            failure="timeout at phase "+QString::number(phase);loop.quit();return;
        }
        const QString status=window.nativePanel()->status();
        if(phase==0) {
            const QString source=window.importPanel()->importStatus();
            if(source.startsWith("FAILED") || source.startsWith("CANCELLED")) {
                failure="source import failed: "+source;loop.quit();return;
            }
            if(!source.startsWith("CANONICAL SOURCE GEOMETRY")) return;
            if(!window.importPanel()->imported()->odbMode() ||
               window.importPanel()->acceptedSourceSha256().size()!=64 ||
               !window.saveNativeCandidate(target)) {
                failure="main Qt Save rejected accepted ODB";loop.quit();return;
            }
            phase=1;return;
        }
        if(phase==1) {
            if(status.startsWith("FAILED")) {
                failure="ODB Native save failed: "+status;loop.quit();return;
            }
            if(!status.contains("COMPLETED / Native save-odb")) return;
            if(!QFileInfo(target).isFile() ||
               !QDir().rename(root,hiddenSource) ||
               !window.openNativeCandidate(target)) {
                failure="source-free native ODB Open rejected";loop.quit();return;
            }
            phase=2;return;
        }
        if(phase==2) {
            if(status.startsWith("FAILED")) {
                failure="native ODB Open failed: "+status;loop.quit();return;
            }
            if(!status.contains("COMPLETED / Native open")) return;
            auto *view=window.nativePanel()->findChild<QGraphicsView *>("f006KiCadArtwork");
            auto *layers=window.nativePanel()->findChild<QComboBox *>("f006KiCadLayerFilter");
            int rectangles=0;
            bool selectionAndFilter=false;
            bool sourceOrientation=false;
            if(view && view->scene() && layers && !view->scene()->items().isEmpty()) {
                for(auto *item:view->scene()->items()) {
                    if(item->type()==QGraphicsRectItem::Type) ++rectangles;
                    if(item->type()==QGraphicsLineItem::Type) {
                        const QLineF line=static_cast<QGraphicsLineItem *>(item)->line();
                        if(std::abs(line.p1().x())<1.0e-9 &&
                           std::abs(line.p1().y())<1.0e-9 &&
                           std::abs(line.p2().x()-1.5)<1.0e-9 &&
                           std::abs(line.p2().y()+0.75)<1.0e-9)
                            sourceOrientation=true;
                    }
                }
                auto *pick=view->scene()->items().first();
                pick->setSelected(true);
                const bool selected=pick->isSelected();
                layers->setCurrentIndex(1);
                int visible=0;
                for(auto *item:view->scene()->items())
                    if(item->isVisible()) ++visible;
                layers->setCurrentIndex(0);
                selectionAndFilter=selected && visible==2;
            }
            if(!window.nativePanel()->findChild<QPlainTextEdit *>("f0031NativeSummary")
                    ->toPlainText().contains("STRUCTURALLY LOADED") ||
               !view || !view->scene() || view->scene()->items().size()!=4 ||
               rectangles!=2 || !selectionAndFilter || !sourceOrientation ||
               !layers || layers->count()!=3 ||
               !QDir().rename(hiddenSource,root) ||
               !writeFile(first,QByteArray(feature).replace("1.5 0","1.8 0"))) {
                failure="native ODB Artwork/Layer or source restore failed";loop.quit();return;
            }
            window.nativePanel()->forget();
            if(!window.saveNativeCandidate(stale)) {
                failure="cannot start stale-source test";loop.quit();return;
            }
            phase=3;return;
        }
        if(phase==3) {
            if(status.startsWith("COMPLETED")) {
                failure="stale source wrongly accepted";loop.quit();return;
            }
            if(!status.startsWith("FAILED")) return;
            pass=status.contains("BSI_SOURCE_CHANGED") &&
                 !QFileInfo(stale).exists() && QFileInfo(target).isFile();
            if(!pass) failure="stale-source fail-closed or event-loop mismatch: "+status;
            loop.quit();
        }
    });
    tick.start();loop.exec();tick.stop();
    qInfo().noquote()<<QJsonDocument(QJsonObject{
        {"schema","boardsi-f005-main-odb-native-v1"},{"pass",pass},
        {"phase",phase},{"event_loop_ticks",eventTicks},
        {"error",failure},{"physical_si","NOT_RUN"}
    }).toJson(QJsonDocument::Compact);
    return pass?0:1;
}

// F_006: actual MAIN Qt GUI path drives the production native worker.
// This tests nonblocking file/receipt lifecycle; no native artwork viewport
// or actual physical electrical contact is claimed.
static int runF006NativeKiCadSelftest(const QString &nativeBinary) {
    QTemporaryDir temp;
    if(!temp.isValid()) return 2;
    const QString source=temp.path()+"/trace-via.kicad_pcb";
    const QString target=temp.path()+"/qualified.bsi";
    const QString stale=temp.path()+"/stale-rejected.bsi";
    const QByteArray contents=R"((kicad_pcb (version 20241229) (generator "F006")
      (layers (0 "F.Cu" signal) (2 "B.Cu" signal))
      (net 0 "") (net 1 "CLK")
      (segment (start 0 0) (end 1.5 2.0) (width 0.2)
               (layer "F.Cu") (net 1)
               (uuid "223e4567-e89b-12d3-a456-426614174000"))
      (via (at 1.5 2.0) (size 0.6) (drill 0.3)
           (layers "F.Cu" "B.Cu") (net 1)
           (uuid "123e4567-e89b-12d3-a456-426614174000"))))";
    const auto writeFile=[](const QString &path,const QByteArray &bytes) {
        QFile file(path);
        return file.open(QIODevice::WriteOnly|QIODevice::Truncate) &&
               file.write(bytes)==bytes.size() && file.flush();
    };
    if(!writeFile(source,contents)) return 2;
    const QByteArray sha=QCryptographicHash::hash(contents,QCryptographicHash::Sha256).toHex();
    PreviewWindow window(QString(),QString(),QString(),QString(),nativeBinary);
    window.show();
    if(!window.importKiCadCandidate(source,target)) return 2;
    QEventLoop loop;
    QTimer tick;
    QElapsedTimer elapsed;
    int phase=0,eventTicks=0;
    bool pass=false;
    QString failure;
    elapsed.start();tick.setInterval(25);
    QObject::connect(&tick,&QTimer::timeout,&loop,[&] {
        ++eventTicks;
        if(elapsed.elapsed()>90000) {
            failure="timeout phase "+QString::number(phase);loop.quit();return;
        }
        const QString status=window.nativePanel()->status();
        if(status.startsWith("FAILED") && phase<2) {
            failure="KiCad native worker: "+status;loop.quit();return;
        }
        if(phase==0) {
            if(!status.contains("COMPLETED / Native save-kicad")) return;
            if(!QFileInfo(target).isFile() || !QFile::remove(source) ||
               !window.openNativeCandidate(target)) {
                failure="worker output missing, source removal or native Open rejected";loop.quit();return;
            }
            phase=1;return;
        }
        if(phase==1) {
            if(!status.contains("COMPLETED / Native open")) return;
            const QString summary=window.nativePanel()
                ->findChild<QPlainTextEdit *>("f0031NativeSummary")->toPlainText();
            auto *view=window.nativePanel()->findChild<QGraphicsView *>("f006KiCadArtwork");
            auto *layerFilter=window.nativePanel()->findChild<QComboBox *>("f006KiCadLayerFilter");
            if(!view || !layerFilter || !view->isVisible() ||
               view->scene()->items().size()!=2 || layerFilter->count()!=3) {
                failure="KiCad source artwork or layer filter missing";
                loop.quit();return;
            }
            QGraphicsLineItem *traceItem=nullptr;
            QGraphicsPathItem *viaItem=nullptr;
            for(auto *item:view->scene()->items()) {
                if(auto *line=dynamic_cast<QGraphicsLineItem *>(item)) traceItem=line;
                if(auto *ring=dynamic_cast<QGraphicsPathItem *>(item)) viaItem=ring;
            }
            if(!traceItem || !viaItem ||
               traceItem->line().p2().y()!=2.0 ||
               traceItem->pen().capStyle()!=Qt::RoundCap ||
               viaItem->path().contains(QPointF(1.5,2.0)) ||
               !viaItem->path().contains(QPointF(1.75,2.0))) {
                failure="KiCad Y orientation, round track cap or annular via drill mismatch";
                loop.quit();return;
            }
            view->scene()->items().first()->setSelected(true);
            if(view->scene()->selectedItems().size()!=1) {
                failure="KiCad artwork picking not enabled";
                loop.quit();return;
            }
            layerFilter->setCurrentIndex(1);
            const auto allItems=view->scene()->items();
            const auto visible=std::count_if(allItems.begin(),allItems.end(),
                [](const auto *item) {return item->isVisible();});
            if(visible==0) {
                failure="KiCad layer filtering blanked all geometry";
                loop.quit();return;
            }
            if(!summary.contains("STRUCTURALLY LOADED") ||
               !summary.contains("traces: 1") || !summary.contains("vias: 1")) {
                failure="native reader receipt mismatch";loop.quit();return;
            }
            window.nativePanel()->forget();
            if(!writeFile(source,QByteArray(contents).replace("(net 1 \"CLK\")","(net 1 \"NEW\")")) ||
               !window.nativePanel()->saveKiCad(source,stale,sha)) {
                failure="stale source test could not start";loop.quit();return;
            }
            phase=2;return;
        }
        if(phase==2) {
            if(status.startsWith("COMPLETED")) {
                failure="stale source accepted";loop.quit();return;
            }
            if(!status.startsWith("FAILED"))return;
            pass=status.contains("BSI_SOURCE_CHANGED") &&
                 !QFileInfo(stale).exists() && QFileInfo(target).isFile();
            if(!pass) failure="fail-closed or event-loop mismatch: "+status;
            loop.quit();
        }
    });
    tick.start();loop.exec();tick.stop();
    qInfo().noquote()<<QJsonDocument(QJsonObject{
        {"schema","boardsi-f006-main-kicad-native-v1"},{"pass",pass},
        {"phase",phase},{"event_loop_ticks",eventTicks},
        {"error",failure},{"physical_si","NOT_RUN"}
    }).toJson(QJsonDocument::Compact);
    return pass?0:1;
}


// F_007: exercise the actual MAIN Qt widget, not a mock IPC renderer or stub.
// Only bounded source copper traces; physical connectivity and SI stay NOT_RUN.
static int runF007NativeIpcSelftest(const QString &nativeBinary) {
    QTemporaryDir temp;
    if(!temp.isValid()) return 2;
    const QString source=temp.path()+"/board.xml";
    const QString target=temp.path()+"/board.bsi";
    const QString stale=temp.path()+"/stale.bsi";
    const QByteArray content=R"(<?xml version="1.0"?>
<IPC-2581 revision="C" xmlns="http://webstds.ipc.org/2581">
<Content><LayerRef name="TOP"/><LayerRef name="BOTTOM"/></Content>
<LogisticHeader/><HistoryRecord/>
<Ecad><CadHeader units="MILLIMETER"/><CadData>
<Layer name="TOP" layerFunction="SIGNAL" side="TOP" polarity="POSITIVE"/>
<Layer name="BOTTOM" layerFunction="SIGNAL" side="BOTTOM" polarity="POSITIVE"/>
<Step name="BOARD"><Datum x="0" y="0"/><LogicalNet name="CLK"><PinRef componentRef="U1" pin="1"/></LogicalNet>
<LayerFeature layerRef="TOP"><Set net="CLK">
<Features><Line startX="1.123456" startY="-2" endX="3" endY="5">
<LineDesc lineEnd="ROUND" lineWidth="0.15"/></Line></Features>
<Features><Polyline><PolyBegin x="3" y="5"/>
<PolyStepSegment x="4" y="6"/><PolyStepSegment x="5" y="6"/>
<LineDesc lineEnd="ROUND" lineWidth="0.2"/></Polyline></Features>
</Set></LayerFeature></Step></CadData></Ecad></IPC-2581>)";
    const auto writeFile=[](const QString &path,const QByteArray &bytes) {
        QFile f(path);
        return f.open(QIODevice::WriteOnly|QIODevice::Truncate) &&
               f.write(bytes)==bytes.size() && f.flush();
    };
    if(!writeFile(source,content)) return 2;
    const QByteArray sha=QCryptographicHash::hash(content,QCryptographicHash::Sha256).toHex();
    PreviewWindow window(QString(),QString(),QString(),QString(),nativeBinary);
    window.show();
    if(!window.importIpc2581Candidate(source,target)) return 2;
    QEventLoop loop;
    QTimer timer;
    QElapsedTimer elapsed;
    int phase=0,ticks=0;
    QString error;
    bool pass=false;
    elapsed.start();
    timer.setInterval(25);
    QObject::connect(&timer,&QTimer::timeout,&loop,[&] {
        ++ticks;
        if(elapsed.elapsed()>90000) {
            error="F007 timeout phase "+QString::number(phase);
            loop.quit();
            return;
        }
        const QString state=window.nativePanel()->status();
        if(phase<2 && state.startsWith("FAILED")) {
            error="F007 native worker "+state;
            loop.quit();
            return;
        }
        if(phase==0) {
            if(!state.contains("COMPLETED / Native save-ipc2581")) return;
            if(!QFileInfo(target).isFile() || !QFile::remove(source) ||
               !window.openNativeCandidate(target)) {
                error="F007 saved file not present, source removal or Open rejected";
                loop.quit();
                return;
            }
            phase=1;
        } else if(phase==1) {
            if(!state.contains("COMPLETED / Native open")) return;
            auto *view=window.nativePanel()->findChild<QGraphicsView *>("f006KiCadArtwork");
            auto *filter=window.nativePanel()->findChild<QComboBox *>("f006KiCadLayerFilter");
            auto *summary=window.nativePanel()->findChild<QPlainTextEdit *>("f0031NativeSummary");
            if(!view || !view->isVisible() || !filter || !summary ||
               filter->count()!=3 || view->scene()->items().size()!=3 ||
               !summary->toPlainText().contains("traces: 2")) {
                error="F007 Qt source scene or Reader receipt invalid";
                loop.quit();
                return;
            }
            view->scene()->items().first()->setSelected(true);
            if(view->scene()->selectedItems().size()!=1) {
                error="F007 picking unavailable";
                loop.quit();
                return;
            }
            filter->setCurrentIndex(1);
            const auto items=view->scene()->items();
            if(std::count_if(items.begin(),items.end(),
                [](const auto *item){return item->isVisible();})!=3) {
                error="F007 layer filtering lost geometry";
                loop.quit();
                return;
            }
            window.nativePanel()->forget();
            if(!writeFile(source,QByteArray(content).replace("CLK","CHANGED")) ||
               !window.nativePanel()->saveIpc2581(source,stale,sha)) {
                error="F007 stale-source guard failed to start";
                loop.quit();
                return;
            }
            phase=2;
        } else if(phase==2) {
            if(state.startsWith("COMPLETED")) {
                error="F007 stale source incorrectly accepted";
                loop.quit();
                return;
            }
            if(!state.startsWith("FAILED")) return;
            pass=state.contains("BSI_SOURCE_CHANGED") &&
                 !QFileInfo(stale).exists() && QFileInfo(target).isFile();
            if(!pass) error="F007 fail-closed receipt invalid: "+state;
            loop.quit();
        }
    });
    timer.start();
    loop.exec();
    timer.stop();
    qInfo().noquote()<<QJsonDocument(QJsonObject{
        {"schema","boardsi-f007-main-ipc-native-v1"},
        {"pass",pass},{"phase",phase},{"event_loop_ticks",ticks},
        {"error",error},{"physical_si","NOT_RUN"}
    }).toJson(QJsonDocument::Compact);
    return pass?0:1;
}


// F_008: real Main Qt Worker + source-only copper/drill scene, no SI proof.
static int runF008NativeGerberDrillSelftest(const QString &nativeBinary) {
    QTemporaryDir dir;
    if(!dir.isValid())return 2;
    const QString gerber=dir.path()+"/top.gbr";
    const QString drill=dir.path()+"/holes.drl";
    const QString target=dir.path()+"/roundtrip.bsi";
    const QString stale=dir.path()+"/stale.bsi";
    const QByteArray G="%FSLAX36Y36*%\n%MOMM*%\n%TF.FileFunction,Copper,L1,Top*%\n%ADD10C,0.600*%\n%LPD*%\nD10*\nX012345678Y002000000D03*\nM02*\n";
    const QByteArray D="M48\nMETRIC\nT2147483648C0.300\n%\nT2147483648\nX12.345678Y2.000000\nM30\n";
    auto write=[](const QString &path,const QByteArray &data) {
        QFile file(path);
        return file.open(QIODevice::WriteOnly|QIODevice::Truncate) &&
            file.write(data)==data.size() && file.flush();
    };
    if(!write(gerber,G) || !write(drill,D))return 2;
    const QByteArray gsha=QCryptographicHash::hash(G,QCryptographicHash::Sha256).toHex();
    const QByteArray dsha=QCryptographicHash::hash(D,QCryptographicHash::Sha256).toHex();
    PreviewWindow window(QString(),QString(),QString(),QString(),nativeBinary);
    window.show();
    if(!window.importGerberDrillCandidate(gerber,drill,target))return 2;
    int phase=0,ticks=0;
    bool pass=false;
    QString error;
    QElapsedTimer elapsed;elapsed.start();
    QEventLoop loop;QTimer timer;timer.setInterval(25);
    QObject::connect(&timer,&QTimer::timeout,&loop,[&] {
        ++ticks;
        if(elapsed.elapsed()>90000) {
            error="F008 timeout";loop.quit();return;
        }
        const QString status=window.nativePanel()->status();
        if(phase!=2 && status.startsWith("FAILED")) {
            error=status;loop.quit();return;
        }
        if(phase==0) {
            if(!status.contains("COMPLETED / Native save-gerber-drill"))return;
            auto *view=window.nativePanel()->findChild<QGraphicsView *>("f006KiCadArtwork");
            auto *filter=window.nativePanel()->findChild<QComboBox *>("f006KiCadLayerFilter");
            if(!view || !filter || !view->scene() || view->scene()->items().size()!=2 ||
               filter->count()!=2 || !view->isVisible()) {
                error="F008 artwork or layer filter not shown";loop.quit();return;
            }
            for(auto *item:view->scene()->items()) {
                if(!(item->flags() & QGraphicsItem::ItemIsSelectable) ||
                   !item->toolTip().contains("NOT_VERIFIED")) {
                    error="F008 scene picking/source status missing";loop.quit();return;
                }
            }
            filter->setCurrentIndex(1);
            if(view->scene()->items().size()!=2 ||
               !view->scene()->items().at(0)->isVisible() ||
               !view->scene()->items().at(1)->isVisible()) {
                error="F008 layer filter lost source-only drill";loop.quit();return;
            }
            if(!QFile::remove(gerber) || !QFile::remove(drill) ||
               !window.openNativeCandidate(target)){
                error="F008 source removal or native reopen failed";loop.quit();return;
            }
            phase=1;
        }else if(phase==1){
            if(!status.contains("COMPLETED / Native open"))return;
            QByteArray changedDrill=D;
            changedDrill.replace("0.300","0.400");
            if(!write(gerber,G) || !write(drill,changedDrill) ||
               !window.nativePanel()->saveGerberDrill(gerber,drill,stale,gsha,dsha)){
                error="F008 stale-source check unavailable";loop.quit();return;
            }
            phase=2;
        }else{
            if(status.startsWith("COMPLETED")){
                error="F008 stale source accepted";loop.quit();return;
            }
            if(!status.startsWith("FAILED"))return;
            pass=status.contains("BSI_SOURCE_CHANGED") &&
                QFileInfo(target).isFile() && !QFileInfo(stale).exists() &&
                ticks>=3;
            if(!pass)error="F008 stale check failed: "+status;
            loop.quit();
        }
    });
    timer.start();loop.exec();timer.stop();
    qInfo().noquote()<<QJsonDocument(QJsonObject{
        {"schema","boardsi-f008-main-gerber-drill-native-v1"},
        {"pass",pass},{"phase",phase},{"event_loop_ticks",ticks},
        {"error",error},{"physical_si","NOT_RUN"}
    }).toJson(QJsonDocument::Compact);
    return pass?0:1;
}


// F_010: seed with real workers, remove every source, and reopen in a fresh
// production PreviewWindow. Native geometry is not an electrical SI claim.
static int runF010CrossFormatSelftest(const QString &nativeBinary,const QString &padsFixture,bool inspectNative=false) {
    QTemporaryDir dir;
    if(!dir.isValid())return 2;
    const QString root=dir.path();
    const auto sha=[](const QByteArray &bytes) {
        return QString::fromLatin1(QCryptographicHash::hash(bytes,QCryptographicHash::Sha256).toHex());
    };
    const auto write=[](const QString &path,const QByteArray &bytes) {
        QFile f(path);
        return f.open(QIODevice::WriteOnly|QIODevice::Truncate) &&
            f.write(bytes)==bytes.size() && f.flush();
    };
    const auto seed=[&](const QStringList &args,const QString &status) {
        QProcess worker;
        worker.start(nativeBinary,args);
        if(!worker.waitForStarted(15000) || !worker.waitForFinished(30000) ||
           worker.exitStatus()!=QProcess::NormalExit || worker.exitCode()!=0) {
            qWarning().noquote()<<"F010 fixture seed failed"<<args.first()<<worker.readAllStandardError();
            return false;
        }
        const auto receipt=QJsonDocument::fromJson(worker.readAllStandardOutput()).object();
        return receipt.value("artwork_status").toString()==status;
    };
    const QString pads=root+"/source.asc",odb=root+"/odb",ki=root+"/source.kicad_pcb",
        ipc=root+"/source.xml",gerber=root+"/top.gbr",drill=root+"/holes.drl",
        p=root+"/pads.bsi",o=root+"/odb.bsi",k=root+"/kicad.bsi",
        i=root+"/ipc.bsi",g=root+"/gerber.bsi",limited=root+"/limited.bsi",
        bad=root+"/bad.bsi";
    QFile padFile(padsFixture);
    if(!padFile.open(QIODevice::ReadOnly))return 2;
    const QByteArray padsBytes=padFile.readAll();
    padFile.close();
    const QByteArray matrix="STEP {\nCOL=1\nNAME=pcb\n}\n"
        "LAYER {\nROW=1\nCONTEXT=BOARD\nTYPE=SIGNAL\nNAME=sig1\nPOLARITY=POSITIVE\n}\n"
        "LAYER {\nROW=2\nCONTEXT=BOARD\nTYPE=SIGNAL\nNAME=sig2\nPOLARITY=POSITIVE\n}\n";
    const QByteArray feature="UNITS=MM\nF 2\n$0 r100\n$1 rect200x100 M\n"
        "L 0 0 1.5 0.75 0 P 0\nP 1.5 0.75 1 P 0 0\n";
    const QStringList paths={"matrix/matrix","steps/pcb/layers/sig1/features",
        "steps/pcb/layers/sig2/features"};
    QByteArray manifest;
    for(int n=0;n<paths.size();++n) {
        const QString path=odb+"/"+paths.at(n);
        const QByteArray bytes=n==0?matrix:feature;
        if(!QDir().mkpath(QFileInfo(path).absolutePath()) || !write(path,bytes))return 2;
        manifest+=paths.at(n).toUtf8().toHex()+"|"+sha(bytes).toLatin1()+"\n";
    }
    const QByteArray K=R"((kicad_pcb (version 20241229) (generator "F006")
      (layers (0 "F.Cu" signal) (2 "B.Cu" signal))
      (net 0 "") (net 1 "CLK")
      (segment (start 0 0) (end 1.5 2.0) (width 0.2)
               (layer "F.Cu") (net 1)
               (uuid "223e4567-e89b-12d3-a456-426614174000"))
      (via (at 1.5 2.0) (size 0.6) (drill 0.3)
           (layers "F.Cu" "B.Cu") (net 1)
           (uuid "123e4567-e89b-12d3-a456-426614174000"))))";
    const QByteArray I=R"(<?xml version="1.0"?>
<IPC-2581 revision="C" xmlns="http://webstds.ipc.org/2581">
<Content><LayerRef name="TOP"/><LayerRef name="BOTTOM"/></Content>
<LogisticHeader/><HistoryRecord/>
<Ecad><CadHeader units="MILLIMETER"/><CadData>
<Layer name="TOP" layerFunction="SIGNAL" side="TOP" polarity="POSITIVE"/>
<Layer name="BOTTOM" layerFunction="SIGNAL" side="BOTTOM" polarity="POSITIVE"/>
<Step name="BOARD"><Datum x="0" y="0"/><LogicalNet name="CLK"><PinRef componentRef="U1" pin="1"/></LogicalNet>
<LayerFeature layerRef="TOP"><Set net="CLK">
<Features><Line startX="1.123456" startY="-2" endX="3" endY="5">
<LineDesc lineEnd="ROUND" lineWidth="0.15"/></Line></Features>
<Features><Polyline><PolyBegin x="3" y="5"/>
<PolyStepSegment x="4" y="6"/><PolyStepSegment x="5" y="6"/>
<LineDesc lineEnd="ROUND" lineWidth="0.2"/></Polyline></Features>
</Set></LayerFeature></Step></CadData></Ecad></IPC-2581>)";
    const QByteArray G="%FSLAX36Y36*%\n%MOMM*%\n%TF.FileFunction,Copper,L1,Top*%\n%ADD10C,0.600*%\n%LPD*%\nD10*\nX012345678Y002000000D03*\nM02*\n";
    const QByteArray D="M48\nMETRIC\nT2147483648C0.300\n%\nT2147483648\nX12.345678Y2.000000\nM30\n";
    // Valid source name collides only with the Qt layer-selector label.
    const QByteArray L=QByteArray(I).replace("name=\"TOP\"","name=\"All copper layers\"")
        .replace("layerRef=\"TOP\"","layerRef=\"All copper layers\"");
    if(!write(pads,padsBytes) || !write(ki,K) || !write(ipc,I) ||
       !write(gerber,G) || !write(drill,D) || !write(bad,"not SQLite"))return 2;
    if(!seed({"save-pads",pads,p,sha(padsBytes)},"RENDERABLE") ||
       !seed({"save-odb",odb,"pcb",o,sha(manifest)},"RENDERABLE") ||
       !seed({"save-kicad",ki,k,sha(K)},"RENDERABLE") ||
       !seed({"save-ipc2581",ipc,i,sha(I)},"RENDERABLE") ||
       !seed({"save-gerber-drill",gerber,drill,g,sha(G),sha(D)},"RENDERABLE") ||
       !write(ipc,L) || !seed({"save-ipc2581",ipc,limited,sha(L)},"NOT_RENDERED"))return 2;
    if(!QDir(odb).removeRecursively())return 2;
    for(const auto &path:{pads,ki,ipc,gerber,drill})if(!QFile::remove(path))return 2;

    PreviewWindow window(QString(),QString(),QString(),QString(),nativeBinary);
    window.show();
    auto *panel=window.nativePanel();
    auto *view=panel->findChild<QGraphicsView *>("f006KiCadArtwork");
    auto *filter=panel->findChild<QComboBox *>("f006KiCadLayerFilter");
    auto *summary=panel->findChild<QPlainTextEdit *>("f0031NativeSummary");
    if(!view || !filter || !summary)return 2;
    int ticks=0;
    auto finish=[&](bool expectSuccess) {
        QEventLoop loop;
        QTimer timer;
        QElapsedTimer elapsed;elapsed.start();timer.setInterval(20);
        QObject::connect(&timer,&QTimer::timeout,&loop,[&] {
            ++ticks;
            if(!panel->busy() || elapsed.elapsed()>15000)loop.quit();
        });
        if(panel->busy()) {timer.start();loop.exec();timer.stop();}
        return !panel->busy() &&
            panel->status().startsWith(expectSuccess?"COMPLETED":"FAILED");
    };
    const QList<int> layerCounts={5,3,3,3,2};
    auto *toggle=panel->findChild<QPushButton *>("f012InspectorToggle");
    auto *category=panel->findChild<QComboBox *>("f012InspectionCategory");
    auto *query=panel->findChild<QPushButton *>("f012InspectionQuery");
    auto *status=panel->findChild<QLabel *>("f012InspectionStatus");
    auto *details=panel->findChild<QPlainTextEdit *>("f012InspectionDetails");
    auto *fields=panel->findChild<QTreeWidget *>("f012InspectionFields");
    if(inspectNative && (!toggle || !category || !query || !status || !details || !fields))return 2;
    auto waitInspection=[&](bool expectPage) {
        QEventLoop loop;
        QTimer timer;
        QElapsedTimer elapsed;elapsed.start();timer.setInterval(10);
        QObject::connect(&timer,&QTimer::timeout,&loop,[&]{
            if(query->isEnabled() || elapsed.elapsed()>20000)loop.quit();
        });
        if(!query->isEnabled()) {timer.start();loop.exec();timer.stop();}
        return query->isEnabled() && (!expectPage ||
            (status->text().startsWith("Native snapshot /") &&
             fields->topLevelItemCount()>0));
    };
    auto rows=[&]{return QJsonDocument::fromJson(details->toPlainText().toUtf8()).array();};
    auto inspectPage=[&](const QString &name) {
        view->scene()->clearSelection();
        if(!waitInspection(false))return false;
        category->setCurrentIndex(category->findData(name));
        query->click();
        return waitInspection(true);
    };
    auto inspectPicked=[&](QGraphicsItem *item) {
        const auto ref=item->data(2).value<QJsonObject>();
        if(ref.isEmpty())return false;
        view->scene()->clearSelection();
        item->setSelected(true);
        if(!waitInspection(true))return false;
        const auto page=rows();
        if(page.size()!=1)return false;
        const auto row=page.first().toObject();
        if(ref.value("category")=="drill-observations")
            return row.value("source_offset")==ref.value("source_offset") &&
                row.value("tool_id")==ref.value("tool_id");
        return row.value("meta").toObject().value("id")==ref.value("id");
    };
    auto qualifyInspection=[&](int n,const QString &path) {
        if(!inspectNative)return true;
        QFile file(path);
        if(!file.open(QIODevice::ReadOnly))return false;
        const auto before=sha(file.readAll());file.close();
        if(!toggle->isChecked())toggle->click();
        if(!inspectPage("board"))return false;
        const auto board=rows().first().toObject();
        if(board.value("schema").toInt()!=1 || board.value("sources").toInt()<1 ||
           board.value("layers").toInt()!=layerCounts.at(n)-1)return false;
        if(!inspectPage("sources"))return false;
        const auto sourceRows=rows();
        QStringList hashes;
        for(const auto &source:sourceRows) {
            if(source.toObject().value("source_reopened")!=false)return false;
            for(const auto &entry:source.toObject().value("files").toArray())
                hashes<<entry.toObject().value("stored_sha256").toString();
        }
        const QStringList expected=n==0?QStringList{sha(padsBytes)}:
            n==1?QStringList{sha(matrix),sha(feature)}:
            n==2?QStringList{sha(K)}:n==3?QStringList{sha(I)}:QStringList{sha(G),sha(D)};
        for(const auto &digest:expected)if(!hashes.contains(digest))return false;
        // Independent source values from fixtures above, not the renderer's
        // receipt. Distinguish absent physical evidence from a stored value.
        auto exactDimension=[](const QJsonValue &value,qint64 numerator,qint64 denominator) {
            const auto object=value.toObject();
            return object.value("numerator").toString()==QString::number(numerator) &&
                   object.value("denominator").toString()==QString::number(denominator);
        };
        if(n!=4) {
            if(!inspectPage("traces"))return false;
            const auto traces=rows();
            const QList<QPair<qint64,qint64>> widths=n==0?QList<QPair<qint64,qint64>>{{127,500000}}:
                n==1?QList<QPair<qint64,qint64>>{{1,10000}}:
                n==2?QList<QPair<qint64,qint64>>{{1,5000}}:
                      QList<QPair<qint64,qint64>>{{3,20000},{1,5000}};
            for(const auto &width:widths) {
                bool found=false;
                for(const auto &trace:traces)
                    if(exactDimension(trace.toObject().value("width_m"),width.first,width.second))found=true;
                if(!found)return false;
            }
        }
        if(n==0 || n==2) {
            if(!inspectPage("drills"))return false;
            const auto holes=rows();
            bool found=false;
            for(const auto &hole:holes)
                if(exactDimension(hole.toObject().value("diameter_m"),n==0?381:3,n==0?1000000:10000))found=true;
            if(!found)return false;
        }
        if(n==4) {
            if(!inspectPage("drill-observations"))return false;
            const auto hole=rows().first().toObject();
            if(hole.value("diameter_nm")!="300000" ||
               hole.value("centre_nm").toArray()!=QJsonArray{"12345678","2000000"} ||
               hole.value("plating")!="UNKNOWN")return false;
        }
        const auto items=view->scene()->items();
        for(auto *item:items)if(!inspectPicked(item))return false;
        // Two picks in the same event-loop turn: only the last may publish.
        if(items.size()>1) {
            view->scene()->clearSelection();
            items.first()->setSelected(true);
            view->scene()->clearSelection();
            items.last()->setSelected(true);
            if(!waitInspection(true))return false;
            const auto ref=items.last()->data(2).value<QJsonObject>();
            const auto row=rows().first().toObject();
            if(ref.value("category")=="drill-observations") {
                if(row.value("source_offset")!=ref.value("source_offset"))return false;
            } else if(row.value("meta").toObject().value("id")!=ref.value("id"))return false;
        }
        // Native open failure with old scene retained: suspended inspection
        // must follow the selection made while the failed open is in flight.
        if(items.size()>1) {
            if(!window.openNativeCandidate(bad))return false;
            view->scene()->clearSelection();
            items.first()->setSelected(true);
            if(!finish(false) || panel->loadedPath()!=path || !waitInspection(true))return false;
            const auto ref=items.first()->data(2).value<QJsonObject>();
            const auto row=rows().first().toObject();
            if(ref.value("category")=="drill-observations") {
                if(row.value("source_offset")!=ref.value("source_offset"))return false;
            } else if(row.value("meta").toObject().value("id")!=ref.value("id"))return false;
            view->scene()->clearSelection();
            if(!waitInspection(false) || !details->toPlainText().isEmpty() ||
               fields->topLevelItemCount()!=0)return false;
        }
        if(!file.open(QIODevice::ReadOnly) || sha(file.readAll())!=before)return false;
        toggle->click();
        return true;
    };
    const QStringList natives={p,o,k,i,g};
    const QStringList sourceNames={"PADS/ODB Native","PADS/ODB Native","KiCad9","IPC-2581C","Gerber/Excellon"};
    const QList<int> counts={3,4,2,3,2};
    const auto check=[&](int n,const QString &path) {
        if(panel->loadedPath()!=path || !view->isVisible() ||
           !filter->isVisible() || filter->count()!=layerCounts.at(n) ||
           view->scene()->items().size()!=counts.at(n) ||
           !summary->toPlainText().contains("STRUCTURALLY LOADED"))return false;
        for(auto *item:view->scene()->items())
            if(!item->toolTip().startsWith(sourceNames.at(n)+" SOURCE ") ||
               !item->isVisible() || !(item->flags() & QGraphicsItem::ItemIsSelectable))return false;
        view->scene()->items().first()->setSelected(true);
        if(view->scene()->selectedItems().size()!=1)return false;
        filter->setCurrentIndex(1);
        const auto items=view->scene()->items();
        if(std::none_of(items.begin(),items.end(),[](const auto *item){return item->isVisible();}))
            return false;
        filter->setCurrentIndex(0);
        return true;
    };
    for(int n=0;n<natives.size();++n) {
        const QString copy=root+QString("/copy-%1.bsi").arg(n);
        if(!window.openNativeCandidate(natives.at(n)) || !finish(true) ||
           !check(n,natives.at(n)) || !qualifyInspection(n,natives.at(n)) ||
           !window.copyNativeCandidate(copy) ||
           !finish(true) || !window.openNativeCandidate(copy) ||
           !finish(true) || !check(n,copy) || !qualifyInspection(n,copy)) {
            qWarning().noquote()<<"F010 switch or Save As failure"<<n<<panel->status();
            return 1;
        }
    }
    const QString last=panel->loadedPath();
    const QString lastSummary=summary->toPlainText();
    if(!window.openNativeCandidate(bad) || !finish(false) ||
       panel->loadedPath()!=last || summary->toPlainText()!=lastSummary ||
       view->scene()->items().size()!=2)return 1;
    if(!window.openNativeCandidate(limited) || !finish(true) ||
       panel->loadedPath()!=limited || view->isVisible() || filter->isVisible() ||
       !view->scene()->items().isEmpty() ||
       !summary->toPlainText().contains("ARTWORK NOT_RENDERED"))return 1;
    if(inspectNative) {
        toggle->click();
        if(!inspectPage("board") || rows().first().toObject().value("traces").toInt()<1)return 1;
        if(!inspectPage("layers"))return 1;
        toggle->click();
    }
    const QString limitedCopy=root+"/limited-copy.bsi";
    if(!window.copyNativeCandidate(limitedCopy) || !finish(true) ||
       !window.openNativeCandidate(limitedCopy) || !finish(true) ||
       !summary->toPlainText().contains("ARTWORK NOT_RENDERED") ||
       !view->scene()->items().isEmpty() ||
       !window.openNativeCandidate(p) || !finish(true) || !check(0,p))return 1;
    qInfo().noquote()<<QJsonDocument(QJsonObject{
        {"schema",inspectNative?"boardsi-f012-cross-format-main-inspection-v1":
                               "boardsi-f010-cross-format-main-native-v1"},
        {"inspection_tested",inspectNative},
        {"pass",true},{"formats",5},{"event_loop_ticks",ticks},
        {"source_absent",true},{"not_rendered_open",true},{"physical_si","NOT_RUN"}
    }).toJson(QJsonDocument::Compact);
    return 0;
}

#include "f011_selftest.h"

int main(int argc, char **argv) {
#if defined(Q_OS_WIN) && defined(Q_PROCESSOR_X86_64)
    // Use the subclass only in the explicitly requested F011 diagnostic.
    const bool f035 = argc==3 && std::strcmp(argv[1],"--f011-large-artwork-selftest")==0
                      && F035Dispatch::enabled();
    std::unique_ptr<QApplication> instance(f035
        ? static_cast<QApplication *>(new F035Dispatch::Application(argc,argv))
        : new QApplication(argc,argv));
    QApplication &app=*instance;
#else
    QApplication app(argc, argv);
#endif
    const QStringList args = app.arguments();
    if(args.size()==7 && args.at(1)=="--f019-cold-open-diagnostic")
        return runF019ColdOpen(args.at(2),args.at(3),args.at(4),args.at(5),args.at(6));
    if(args.size()==3 && args.at(1)=="--f011-large-artwork-selftest")
        return runF011LargeArtworkSelftest(args.at(2));
    if(args.size()==4 && args.at(1)=="--f012-cross-format-selftest")
        return runF010CrossFormatSelftest(args.at(2),args.at(3),true);
    if(args.size()==4 && args.at(1)=="--f010-cross-format-selftest")
        return runF010CrossFormatSelftest(args.at(2),args.at(3));
    if(args.size()==3 && args.at(1)=="--f008-native-gerber-drill-selftest")
        return runF008NativeGerberDrillSelftest(args.at(2));
    if(args.size()==3 && args.at(1)=="--f007-native-ipc-selftest")
        return runF007NativeIpcSelftest(args.at(2));
    if(args.size()==3 && args.at(1)=="--f006-native-kicad-selftest")
        return runF006NativeKiCadSelftest(args.at(2));
    if(args.size()==4 && args.at(1)=="--f005-native-odb-selftest")
        return runF005NativeOdbSelftest(args.at(2),args.at(3));
    if(args.size()==5 && args.at(1)=="--f0031-native-selftest")
        return runF0031NativeSelftest(args.at(2),args.at(3),args.at(4));
    if(args.size()==4 && args.at(1)=="--f0031-lifecycle-selftest")
        return runF0031LifecycleSelftest(args.at(2),args.at(3));
    if(args.size()==5 && args.at(1)=="--e021-crossformat-selftest")
        return runE021CrossFormatRetentionSelftest(args.at(2),args.at(3),args.at(4));
    if(args.size()==4 && args.at(1)=="--e011-stackup-selftest")
        return runE011MainStackupSelftest(args.at(2), args.at(3));
    if(args.size()==3 && args.at(1)=="--d013-legacy-barrel-provenance-selftest")
        return d013::selftest(args.at(2));
    // The existing native Qt workflow invokes D_012; keep its checks intact
    // and independently exercise the additive D_013 Source witness on each OS.
    if(args.size()==3 && args.at(1)=="--d012-via-span-provenance-selftest") {
        const int result=d012::selftest(args.at(2));
        return result==0 ? d013::selftest(args.at(2)) : result;
    }
    if(args.size()==3 && args.at(1)=="--d011-source-contact-graph-selftest")
        return d011::selftest(args.at(2));
    if(args.size()==3 && args.at(1)=="--d010-dual-layer-two-trace-selftest")
        return d010::selftest(args.at(2));
    if(args.size()==3 && args.at(1)=="--d009-dual-layer-via-trace-selftest")
        return d009::selftest(args.at(2));
    if(args.size()==3 && args.at(1)=="--d008-dual-layer-via-area-selftest")
        return d008::selftest(args.at(2));
    if(args.size()==3 && args.at(1)=="--d007-via-trace-three-area-selftest")
        return d007::selftest(args.at(2));
    if(args.size()==3 && args.at(1)=="--d006-via-three-area-selftest")
        return d006::selftest(args.at(2));
    if(args.size()==3 && args.at(1)=="--d005-pad-trace-area-selftest")
        return d005::selftest(args.at(2));
    if(args.size()==3 && args.at(1)=="--d004-endpoint-attachment-selftest")
        return d004::selftest(args.at(2));
    if(args.size()==3 && args.at(1)=="--d003-three-area-selftest")
        return d003::selftest(args.at(2));
    if(args.size()==3 && args.at(1)=="--d002-copcut-selftest")
        return d002::selftest(args.at(2));
    if(args.size()==3 && args.at(1)=="--d001-pad-endpoint-selftest")
        return d001::selftest(args.at(2));
    if(args.size()==3 && args.at(1)=="--c023-corridor-selftest")
        return runC023CorridorSelftest(args.at(2));
    if(args.size()==3 && args.at(1)=="--c022-area-selftest")
        return runC022MultiAreaSelftest(args.at(2));
    if(args.size()==3 && args.at(1)=="--c021-area-selftest")
        return runC021ReferenceAreaSelftest(args.at(2));
    if(args.size()==3 && args.at(1)=="--c016-stitch-pad-selftest")
        return runC016MixedCutoutSelftest(args.at(2));
    if(args.size()==3 && args.at(1)=="--c015-mixed-cutout-selftest")
        return runC015MixedCutoutSelftest(args.at(2));
    if(args.size()==3 && args.at(1)=="--c014-multi-cutout-selftest")
        return runC014MultiCutoutSelftest(args.at(2));
    if(args.size()==3 && args.at(1)=="--c013-cutout-selftest")
        return runC013CutoutClearanceSelftest(args.at(2));
    if(args.size()==3 && args.at(1)=="--c012-clearance-selftest")
        return runC012PadClearanceSelftest(args.at(2));
    if(args.size()==3 && args.at(1)=="--c011-pad-selftest")
        return runC011PadFootprintSelftest(args.at(2));
    if(args.size()==3 && args.at(1)=="--c010-corridor-selftest")
        return runC010CorridorSelftest(args.at(2));
    if(args.size()==3 && args.at(1)=="--c009-stitch-selftest")
        return runC009StitchSelftest(args.at(2));
    if(args.size()==3 && args.at(1)=="--c008-via-selftest")
        return runC008ViaSelftest(args.at(2));
    if(args.size()==3 && args.at(1)=="--c007-route-selftest")
        return runC007RouteSelftest(args.at(2));
    if(args.size()==3 && (args.at(1)=="--c005-risk-selftest" ||
                         args.at(1)=="--c006-gap-selftest"))
        return runC005RiskSelftest(args.at(2));
    if (args.size() == 2 && args.at(1) == "--b001-stackup-selftest")
        return runB001StackupSelftest();
    if (args.size() == 2 && args.at(1) == "--explorer-selftest")
        return runA020ExplorerSmoke();
    if (args.size() == 4 && args.at(1) == "--d05605-properties-selftest")
        return runD05605PropertiesSmoke(args.at(2),args.at(3));
    if (args.size() == 2 && args.at(1) == "--d05605-rhi-model-selftest")
        return runD05605RhiModelSmoke();
    if (args.size() == 2 && args.at(1) == "--rhi-geometry-selftest")
        return runRhiGeometrySmoke();
    if (args.size() == 2 && args.at(1) == "--rhi-scale-selftest")
        return runRhiScaleSmoke();
    if (args.size() == 2 && args.at(1) == "--rhi-native-benchmark")
        return runA019NativeRhiBenchmark();
    if (args.size() == 2 && args.at(1) == "--rhi-interaction-selftest")
        return runA019NativeInteractionValidation();
    const bool rendererTesting = args.size() == 5 && args.at(1) == "--renderer-selftest";
    const bool viaTesting = args.size() == 7 && args.at(1) == "--via-selftest";
    const bool padTesting = args.size() == 7 && args.at(1) == "--pad-selftest";
    const bool rectTesting = args.size() == 7 && args.at(1) == "--rect-selftest";
    const bool bottomTesting = args.size() == 7 && args.at(1) == "--bottom-selftest";
    const bool arcTesting = args.size() == 7 && args.at(1) == "--arc-selftest";
    const bool outlineTesting = args.size() == 7 && args.at(1) == "--outline-selftest";
    const bool circleTesting = args.size() == 7 && args.at(1) == "--circle-selftest";
    const bool mixedTesting = args.size() == 7 && args.at(1) == "--mixed-outline-selftest";
    const bool pourTesting = args.size() == 7 && args.at(1) == "--pour-selftest";
    const bool copperTesting = args.size() == 7 && args.at(1) == "--copper-selftest";
    const bool cutoutTesting = args.size() == 7 && args.at(1) == "--cutout-selftest";
    const bool orthogonalTesting = args.size() == 7 && args.at(1) == "--orthogonal-selftest";
    const bool diagonalTesting = args.size() == 7 && args.at(1) == "--diagonal-selftest";
    const bool circularCopperTesting = args.size()==7 && args.at(1)=="--circular-copper-selftest";
    const bool hollowCircleTesting = args.size()==7 && args.at(1)=="--hollow-circle-selftest";
    const bool circlePolygonTesting = args.size()==7 && args.at(1)=="--circle-polygon-selftest";
    const bool circleMixedTesting = args.size()==7 && args.at(1)=="--circle-mixed-selftest";
    const bool curvedHoleTesting = args.size()==7 && args.at(1)=="--curved-hole-selftest";
    const bool curvedCopperTesting = args.size()==7 && args.at(1)=="--curved-copper-selftest";
    const bool curvedCollinearTesting = args.size()==7 && args.at(1)=="--curved-collinear-selftest";
    const bool testing = ((args.size() == 5 || args.size() == 7) && args.at(1) == "--selftest") ||
                         rendererTesting || viaTesting || padTesting || rectTesting || bottomTesting ||
                         arcTesting || outlineTesting || circleTesting || mixedTesting || pourTesting || copperTesting || cutoutTesting || orthogonalTesting || diagonalTesting || circularCopperTesting || hollowCircleTesting ||
                         circlePolygonTesting || circleMixedTesting || curvedCopperTesting ||
                         curvedCollinearTesting || curvedHoleTesting;
    QString worker, first, second, importer, fixture;
    if (testing) {
        worker = args.at(2); first = args.at(3); second = args.at(4);
        if (args.size() == 7) { importer = args.at(5); fixture = args.at(6); }
    } else if (args.size() == 4 || args.size() == 5) {
        worker = args.at(1); first = args.at(2); second = args.at(3);
        if (args.size() == 5) importer = args.at(4);
    } else if (args.size() == 1) {
        const QString dir = QCoreApplication::applicationDirPath();
#ifdef Q_OS_WIN
        worker = dir + "/boardsi-worker.exe";
#else
        worker = dir + "/boardsi-worker";
#endif
        first = dir + "/qt-model-a.frame";
        second = dir + "/qt-model-b.frame";
    } else {
        qCritical("Usage: boardsi-preview-p0 [--selftest] WORKER FRAME_A FRAME_B [IMPORTER [FIXTURE]]");
        return 2;
    }
    PreviewWindow window(worker, first, second, importer);
    window.show();
    return curvedHoleTesting ? runCurvedHoleSmoke(window,fixture) :
           curvedCollinearTesting ? runCurvedCopperSmoke(window,fixture,true) :
           curvedCopperTesting ? runCurvedCopperSmoke(window,fixture) :
           circleMixedTesting ? runCutoutSmoke(window,fixture,false,false,false,false,false,true) :
           circlePolygonTesting ? runCutoutSmoke(window,fixture,false,false,false,false,true) :
           hollowCircleTesting ? runCutoutSmoke(window,fixture,false,false,false,true) :
           circularCopperTesting ? runCutoutSmoke(window,fixture,false,false,true) :
           diagonalTesting ? runCutoutSmoke(window,fixture,false,true) :
           orthogonalTesting ? runCutoutSmoke(window,fixture,true) :
           cutoutTesting ? runCutoutSmoke(window, fixture) :
           copperTesting ? runCopperSmoke(window, fixture) :
           pourTesting ? runPourSmoke(window, fixture) :
           mixedTesting ? runMixedOutlineSmoke(window, fixture) :
           circleTesting ? runCircleSmoke(window, fixture) :
           outlineTesting ? runOutlineSmoke(window, fixture) :
           arcTesting ? runArcSmoke(window, fixture) :
           rendererTesting ? runRendererSmoke(window) :
           bottomTesting ? runBottomSmoke(window, fixture) :
           rectTesting ? runRectSmoke(window, fixture) :
           padTesting ? runPadSmoke(window, fixture) :
           viaTesting ? runViaSmoke(window, fixture) :
           testing ? runPreviewSmoke(app, window, worker, fixture) : app.exec();
}

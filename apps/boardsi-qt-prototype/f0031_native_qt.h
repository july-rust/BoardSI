// F_003_1: real native .bsi file QProcess controller, not an artwork decoder.
// The backend owns the exact Canonical model; no Qt drawing is serialized as .bsi.
#pragma once
#include <QBrush>
#include <QDialog>
#include <QDialogButtonBox>
#include <QFileDialog>
#include <QFormLayout>
#include <QLineEdit>
#include <QTableWidget>
#include <QHeaderView>
#include <QMessageBox>
#include <QComboBox>
#include <QGraphicsItem>
#include <QHash>
#include <QSet>
#include <QGraphicsScene>
#include <QGraphicsView>
#include <QImage>
#include <QStyleOptionGraphicsItem>
#include <memory>
#include <optional>
#include <utility>
#include <QElapsedTimer>
#include <QMouseEvent>
#include <QPushButton>
#include <QScrollBar>
#include <QSignalBlocker>
#include <QScopedValueRollback>
#include <QWheelEvent>
#include <QJsonArray>
#include <QPainter>
#include <QPainterPath>
#include <QPen>
#include <cmath>
#include <QCoreApplication>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLabel>
#include <QPlainTextEdit>
#include <QProcess>
#include <QEventLoop>
#include <QProcessEnvironment>
#include <QPointer>
#include <QUuid>
#include "f011_artwork_stream.h"
#include "f019_trace.h"
#include "f012_inspector.h"
#include "f055_preflight_qt.h"
#include "f058_connectivity_qt.h"
#include "f061_physical_port_qt.h"
#include "f065_readiness_qt.h"
#include "h007_touchstone_qt.h"
#include "i006_lossy_qt.h"
#include <QRegularExpression>
#include <QTimer>
#include <QVBoxLayout>
#include <QWidget>
#include <QVariant>
#include <functional>

// Dense overview is a display-only raster of the validated scene. Exact
// QGraphicsItems remain the picking/selection oracle; normal scene rendering
// (including non-view painters) and detail zoom always retain vector geometry.
struct F011OverviewState {
    bool active=false;
    QWidget *viewport=nullptr;
};
template<class Base> class F011OverviewItem final : public Base {
    std::shared_ptr<F011OverviewState> overview_;
public:
    template<class... Args> explicit F011OverviewItem(
            const std::shared_ptr<F011OverviewState> &overview,Args&&... args)
        : Base(std::forward<Args>(args)...),overview_(overview) {}
    void paint(QPainter *painter,const QStyleOptionGraphicsItem *option,QWidget *widget=nullptr) override {
        if(overview_ && overview_->active && widget==overview_->viewport && !this->isSelected())return;
        Base::paint(painter,option,widget);
    }
};

// Keep the existing QGraphicsView selection semantics. Wheel zoom and middle
// drag pan operate only on the display transform, never native coordinates.
class F011NativeArtworkView final : public QGraphicsView {
    bool panning_=false;
    QPoint last_;
    struct ViewCheckpoint {
        QTransform transform;
        QPointF center;
    };
    std::optional<ViewCheckpoint> beforeNetFit_;
    qint64 maxPaintMs_=0;
    int paintCount_=0;
    bool denseArtwork_=false, allLayers_=true;
    QImage overviewImage_;
    QList<QGraphicsItem *> netHighlight_;
    bool netHighlightPainted_=false, paintingHighlight_=false;
    QRectF overviewBounds_;
    double overviewPixelsPerMm_=0;
    std::shared_ptr<F011OverviewState> overviewState_;
    void refreshPaintQuality() {
        if(overviewState_) {
            const bool active=allLayers_ && !overviewImage_.isNull() &&
                transform().m11()*devicePixelRatioF()<=overviewPixelsPerMm_;
            if(active!=overviewState_->active) {
                overviewState_->active=active;
                viewport()->update();
            }
        }
        // At dense overview scale, avoid per-item antialiasing of subpixel
        // edges. Geometry and picking are unchanged; detail zoom restores AA.
        const bool aa=!denseArtwork_ || transform().m11()>=20.0;
        if(renderHints().testFlag(QPainter::Antialiasing)!=aa)
            setRenderHint(QPainter::Antialiasing,aa);
    }
    void applyNetViewport(const QTransform &matrix,const QPointF &center) {
        const auto anchor=transformationAnchor();
        setTransformationAnchor(QGraphicsView::NoAnchor);
        setTransform(matrix);
        centerOn(center);
        setTransformationAnchor(anchor);
        refreshPaintQuality();
    }
protected:
    void drawBackground(QPainter *painter,const QRectF &rect) override {
        QGraphicsView::drawBackground(painter,rect);
        if(overviewState_ && overviewState_->active) {
            painter->save();
            painter->setRenderHint(QPainter::SmoothPixmapTransform,false);
            painter->drawImage(overviewBounds_,overviewImage_);
            painter->restore();
        }
    }
    void drawForeground(QPainter *painter,const QRectF &rect) override {
        QGraphicsView::drawForeground(painter,rect);
        if(netHighlight_.isEmpty())return;
        painter->save();
        painter->setPen(Qt::NoPen);
        painter->setBrush(QColor(255,210,30,190));
        // This display-only overlay never changes QGraphicsItem selection,
        // picking, visibility, z-order, native geometry or the overview cache.
        for(auto *item:netHighlight_) {
            if(!item->isVisible() || !item->sceneBoundingRect().intersects(rect))continue;
            painter->drawPath(item->mapToScene(item->shape()));
            paintingHighlight_=true;
        }
        painter->restore();
    }
    void paintEvent(QPaintEvent *event) override {
        BOARDSI_F019_SCOPE("paint");
        QElapsedTimer clock;clock.start();
        paintingHighlight_=false;
        QGraphicsView::paintEvent(event);
        if(paintingHighlight_)netHighlightPainted_=true;
        maxPaintMs_=qMax(maxPaintMs_,clock.elapsed());
        ++paintCount_;
    }
    void wheelEvent(QWheelEvent *event) override {
        if(!isInteractive()) {event->ignore();return;}
        const int delta=event->angleDelta().y();
        if(delta==0) {QGraphicsView::wheelEvent(event);return;}
        const double factor=std::pow(1.2,double(delta)/120.0);
        const double next=transform().m11()*factor;
        if(std::isfinite(next) && next>=1e-6 && next<=1e6) {
            scale(factor,factor);refreshPaintQuality();
        }
        event->accept();
    }
    void mousePressEvent(QMouseEvent *event) override {
        if(!isInteractive()) {event->ignore();return;}
        if(event->button()!=Qt::MiddleButton) {
            QGraphicsView::mousePressEvent(event);return;
        }
        panning_=true;last_=event->position().toPoint();
        viewport()->setCursor(Qt::ClosedHandCursor);
        event->accept();
    }
    void mouseMoveEvent(QMouseEvent *event) override {
        if(!panning_) {QGraphicsView::mouseMoveEvent(event);return;}
        const QPoint now=event->position().toPoint();
        const QPoint delta=now-last_;last_=now;
        horizontalScrollBar()->setValue(horizontalScrollBar()->value()-delta.x());
        verticalScrollBar()->setValue(verticalScrollBar()->value()-delta.y());
        event->accept();
    }
    void mouseReleaseEvent(QMouseEvent *event) override {
        if(panning_ && event->button()==Qt::MiddleButton) {
            panning_=false;viewport()->unsetCursor();event->accept();return;
        }
        QGraphicsView::mouseReleaseEvent(event);
    }
public:
    explicit F011NativeArtworkView(QGraphicsScene *scene,QWidget *parent)
        : QGraphicsView(scene,parent) {
        setTransformationAnchor(QGraphicsView::AnchorUnderMouse);
        // Static artwork: avoid expensive fine-grained dirty-region merging.
        setViewportUpdateMode(QGraphicsView::BoundingRectViewportUpdate);
    }
    bool canRestoreBeforeNetFit() const {return beforeNetFit_.has_value();}
    void discardBeforeNetFit() {beforeNetFit_.reset();}
    void fitNetViewport(double scale,const QPointF &center) {
        if(!beforeNetFit_) {
            const auto previousCenter=mapToScene(viewport()->rect().center());
            if(std::isfinite(previousCenter.x()) && std::isfinite(previousCenter.y()))
                beforeNetFit_=ViewCheckpoint{transform(),previousCenter};
        }
        applyNetViewport(QTransform::fromScale(scale,scale),center);
    }
    void restoreBeforeNetFit() {
        if(!beforeNetFit_)return;
        const auto checkpoint=*beforeNetFit_;
        discardBeforeNetFit();
        applyNetViewport(checkpoint.transform,checkpoint.center);
    }
    void setNetHighlight(const QList<QGraphicsItem *> &items) {
        if(netHighlight_.isEmpty() && items.isEmpty())return;
        netHighlight_=items;netHighlightPainted_=false;viewport()->update();
    }
#ifdef BOARDSI_RUNTIME_TEST
    const QList<QGraphicsItem *> &netHighlightForTest() const {return netHighlight_;}
    bool netHighlightPaintedForTest() const {return netHighlightPainted_;}
#endif
    void resetPaintTiming() {maxPaintMs_=0;paintCount_=0;}
    qint64 maxPaintMs() const {return maxPaintMs_;}
    int paintCount() const {return paintCount_;}
    void setDenseArtwork(bool dense) {denseArtwork_=dense;refreshPaintQuality();}
    void setOverview(const std::shared_ptr<F011OverviewState> &state,
                     const QImage &image,const QRectF &bounds,double pixelsPerMm) {
        if(overviewState_)overviewState_->active=false;
        overviewState_=state;overviewImage_=image;overviewBounds_=bounds;
        overviewPixelsPerMm_=pixelsPerMm;allLayers_=true;
        if(overviewState_)overviewState_->viewport=viewport();
        refreshPaintQuality();
    }
    void setAllLayers(bool all) {allLayers_=all;refreshPaintQuality();}
    bool overviewActive() const {return overviewState_ && overviewState_->active;}
    bool hasOverview() const {return !overviewImage_.isNull();}
#ifdef BOARDSI_RUNTIME_TEST
    QColor overviewPixel(const QPointF &scenePoint) const {
        const auto delta=scenePoint-overviewBounds_.topLeft();
        const QPoint pixel(int(std::floor(delta.x()*overviewPixelsPerMm_)),
                           int(std::floor(delta.y()*overviewPixelsPerMm_)));
        return overviewImage_.rect().contains(pixel)?overviewImage_.pixelColor(pixel):QColor();
    }
#endif
    void fitQuality() {refreshPaintQuality();}
    void suspendArtwork(bool suspended) {
        if(suspended) {
            panning_=false;viewport()->unsetCursor();
            setInteractive(false);
            viewport()->setUpdatesEnabled(false);
        } else {
            setInteractive(true);
            viewport()->setUpdatesEnabled(true);
            viewport()->update();
        }
    }
};

class F0031NativePanel final : public QWidget {
    QProcess *child_=nullptr;
    QList<QPointer<QProcess>> retiredChildren_;
    bool persistentOpen_=false, openReadyAccepted_=false, launchPending_=false;
    quint64 launchGeneration_=0;
    QByteArray openFrame_;
    QJsonObject openReady_;
    QString openDocument_,openSession_,openGeneration_;
    QTimer timeout_, renderTimer_, openDrainTimer_, artworkRetireTimer_;
    qint64 maxOpenDrainMs_=0,maxRenderSliceMs_=0,maxPublishMs_=0,maxRetireMs_=0;
    struct RetiredArtwork { QGraphicsScene *scene; QList<QGraphicsItem *> items; };
    QList<RetiredArtwork> retiredArtwork_;
    QRectF stagedBounds_, artworkBounds_;
    std::shared_ptr<F011OverviewState> stagedOverviewState_;
    QList<QGraphicsItem *> stagedOverviewItems_;
    QImage stagedOverviewImage_;
    QRectF stagedOverviewBounds_;
    double stagedOverviewPixelsPerMm_=0;
    qsizetype stagedOverviewIndex_=0;
    F011ArtworkStream stream_;
    QGraphicsScene *stagedScene_=nullptr;
    QJsonObject pendingReceipt_;
    QJsonArray pendingItems_;
    qsizetype renderIndex_=0;
    QStringList pendingLayers_;
    bool transportFailed_=false;
#ifdef BOARDSI_RUNTIME_TEST
    bool holdRenderForTest_=false;
#endif
    QLabel *state_;
    QPlainTextEdit *summary_;
    QGraphicsScene *artworkScene_;
    struct HighlightEntry { QJsonObject reference; QList<QGraphicsItem *> items; };
    QHash<quint64,HighlightEntry> highlightArtworkIndex_, stagedHighlightArtworkIndex_;
    QSet<quint64> highlightMatchedRefs_;
    QList<QGraphicsItem *> highlightStaged_, highlightAccepted_;
    int highlightStoredTotal_=-1;
    static quint64 highlightKey(const QJsonObject &ref) {
        const auto category=ref.value("category").toString();
        const int index=ref.value("index").toInt(-1);
        const int kind=category=="traces"?1:category=="arcs"?2:category=="areas"?3:
                       category=="pads"?4:category=="vias"?5:category=="pins"?6:0;
        return kind>0 && index>=0 ? (quint64(kind)<<32)|quint64(index) : 0;
    }
    void clearNetArtwork() {
        highlightMatchedRefs_.clear();
        highlightStaged_.clear();highlightAccepted_.clear();highlightStoredTotal_=-1;
        artworkView_->discardBeforeNetFit();
        artworkView_->setNetHighlight({});
    }
    bool beginNetArtwork() {
        clearNetArtwork();
        if(running_ || loaded_.isEmpty() || artworkBounds_.isEmpty() ||
           !artworkView_->isVisible())return false;
        return !highlightArtworkIndex_.isEmpty();
    }
    bool appendNetArtwork(const QJsonArray &rows) {
        if(running_ || loaded_.isEmpty())return false;
        for(const auto &v:rows) {
            const auto row=v.toObject();
            const auto ref=row.value("reference").toObject();
            const auto id=ref.value("id").toObject();
            const auto kind=id.value("kind").toString();
            const auto category=ref.value("category").toString();
            if(row.value("basis")!="stored_net" || row.value("physical_contact")!="NOT_VERIFIED" ||
               ref.value("index").toInt(-1)<0 || id.value("source_index").toInt(-1)<0 ||
               !id.value("source_object").isString() || !id.value("part").isString() ||
               !((kind=="Trace" && category=="traces") ||
                 (kind=="Arc" && category=="arcs") ||
                 (kind=="Area" && category=="areas") ||
                 (kind=="Pad" && category=="pads") ||
                 (kind=="Via" && category=="vias") ||
                 (kind=="Pin" && category=="pins")))return false;
            const auto key=highlightKey(ref);
            const auto found=highlightArtworkIndex_.constFind(key);
            if(found==highlightArtworkIndex_.constEnd())continue;
            // The integer index accelerates lookup only. Full reference equality
            // remains mandatory; a conflicting ObjectId is never a missing item.
            if(found.value().reference!=ref || highlightMatchedRefs_.contains(key))return false;
            highlightMatchedRefs_.insert(key);
            highlightStaged_.append(found.value().items);
            if(highlightStaged_.size()>10000)return false;
        }
        return true;
    }
    QString netArtworkSummary() const {
        int visible=0,primitives=0;
        for(const auto &ref:highlightMatchedRefs_) {
            const auto found=highlightArtworkIndex_.constFind(ref);
            if(found==highlightArtworkIndex_.constEnd())continue;
            bool shown=false;
            for(auto *item:found.value().items) {
                if(item->isVisible()) {shown=true;++primitives;}
            }
            if(shown)++visible;
        }
        return QString("Stored members %1 / rendered objects %2 / visible objects %3 / highlighted primitives %4 / stored membership only")
            .arg(highlightStoredTotal_).arg(highlightMatchedRefs_.size())
            .arg(visible).arg(primitives);
    }
    // One row per accepted Artwork layer, plus a disjoint shared bucket.
    // The '*' primitive is a single scene item, not one item per pad layer.
    QList<QStringList> netArtworkLayerSummary(QStringList *identities=nullptr) const {
        if(identities)identities->clear();
        const QList<QStringList> invalid{{"ERROR / invalid Artwork layer reference"}};
        if(highlightStoredTotal_<0)return {{"No Highlight"}};
        const int layers=artworkLayer_->count()-1;
        if(layers<1 || layers>32 || highlightAccepted_.size()>10000)return invalid;
        QHash<QString,int> index;
        for(int i=0;i<layers;++i) {
            const auto name=artworkLayer_->itemText(i+1);
            if(name.isEmpty() || name=="*" || index.contains(name))return invalid;
            index.insert(name,i);
        }
        QVector<QPair<int,int>> counts(layers+1);
        int visible=0;
        for(auto *item:highlightAccepted_) {
            if(!item || item->scene()!=artworkScene_)return invalid;
            const auto layer=item->data(0).toString();
            const int i=layer=="*" ? layers : index.value(layer,-1);
            if(i<0)return invalid;
            if(layer=="*") {
                const auto pads=item->data(1).toStringList();
                QSet<QString> seen;
                for(const auto &pad:pads) {
                    if(!index.contains(pad) || seen.contains(pad))return invalid;
                    seen.insert(pad);
                }
                if(item->data(2).value<QJsonObject>().value("category")=="vias" &&
                   pads.isEmpty())return invalid;
            }
            ++counts[i].first;
            if(item->isVisible()) {++counts[i].second;++visible;}
        }
        QList<QStringList> rows;
        for(int i=0;i<=layers;++i) {
            const auto count=counts.at(i);
            rows.append({i==layers ? QString("Shared / multi-layer (*)")
                                  : "Layer: "+artworkLayer_->itemText(i+1),
                         QString::number(count.first),QString::number(count.second),
                         QString::number(count.first-count.second)});
        }
        const int total=int(highlightAccepted_.size());
        rows.append({"Total",QString::number(total),QString::number(visible),
                     QString::number(total-visible)});
        if(total>0 && visible==0)rows.append({"All matched Artwork hidden"});
        if(identities)for(int i=0;i<layers;++i)identities->append(artworkLayer_->itemText(i+1));
        return rows;
    }
    void publishNetLayerSummary() {
        QStringList identities;
        const auto rows=netArtworkLayerSummary(&identities);
        const QString active=artworkLayer_->currentIndex()>0 ? artworkLayer_->currentText() : QString();
        inspector_->setLayerSummary(rows,identities,active);
    }
    bool navigateNetLayer(const QString &identity) {
        if(running_ || artworkSuspended_ || loaded_.isEmpty() ||
           !artworkLayer_->isEnabled() || highlightStoredTotal_<0)return false;
        QStringList identities;
        netArtworkLayerSummary(&identities);
        if(identities.isEmpty())return false;
        const int target=identity.isEmpty()?0:identities.indexOf(identity)+1;
        if(!identity.isEmpty() && target==0)return false;
        // A layer action may hide a selected scene item. Do not let that
        // synchronous picking signal supersede the committed Net search.
        const QScopedValueRollback<bool> guard(navigatingNetLayer_,true);
        artworkLayer_->setCurrentIndex(target);
        return true;
    }
    QString commitNetArtwork(int total) {
        highlightStoredTotal_=total;highlightAccepted_=std::move(highlightStaged_);
        artworkView_->setNetHighlight(highlightAccepted_);
        publishNetLayerSummary();
        return netArtworkSummary();
    }
    bool fitNetArtwork() {
        QRectF bounds;bool found=false;
        for(auto *item:highlightAccepted_) {
            if(!item->isVisible())continue;
            const auto rect=item->sceneBoundingRect();
            if(!rect.isValid() || !std::isfinite(rect.left()) || !std::isfinite(rect.top()) ||
               !std::isfinite(rect.right()) || !std::isfinite(rect.bottom()))return false;
            bounds=found?bounds.united(rect):rect;found=true;
        }
        if(!found || !bounds.isValid() || !std::isfinite(bounds.width()) ||
           !std::isfinite(bounds.height()))return false;
        const double margin=qMax(0.01,0.05*qMax(bounds.width(),bounds.height()));
        const auto target=bounds.adjusted(-margin,-margin,margin,margin).intersected(artworkScene_->sceneRect());
        if(!target.isValid() || !target.contains(bounds))return false;
        const auto viewport=artworkView_->viewport()->size();
        if(viewport.width()<=12 || viewport.height()<=12)return false;
        const double scale=qMin(double(viewport.width()-12)/target.width(),
                                double(viewport.height()-12)/target.height());
        if(!std::isfinite(scale) || scale<1e-6 || scale>1e6)return false;
        artworkView_->fitNetViewport(scale,target.center());
        return true;
    }
    F011NativeArtworkView *artworkView_;
    QComboBox *artworkLayer_;
    QPushButton *artworkFit_;
    F012Inspector *inspector_=nullptr;
    QPushButton *inspectToggle_=nullptr;
    QPushButton *materialEdit_=nullptr, *thicknessEdit_=nullptr, *reflowEdit_=nullptr;
    QPushButton *referenceEdit_=nullptr;
    QString expectedReferenceOperation_;
    QPushButton *signalCapture_=nullptr,*signalEdit_=nullptr,*signalClear_=nullptr;
    QPushButton *portEdit_=nullptr,*portRemove_=nullptr;
    QString expectedPortOperation_,expectedPortId_;
    QPushButton *frequencyEdit_=nullptr,*frequencyPreview_=nullptr;
    QPushButton *snapshotPortButton_=nullptr,*snapshotCapture_=nullptr;
    QPushButton *preflightButton_=nullptr,*connectivityButton_=nullptr,*physicalPortButton_=nullptr,*readinessButton_=nullptr;
    QPlainTextEdit *preflightReport_=nullptr;
    QPushButton *analyze_=nullptr;
    QComboBox *structure_=nullptr;
    QString requestedStructure_;
    QPushButton *sweepButton_=nullptr;
    QTableWidget *sweepTable_=nullptr;
    QPushButton *lossyButton_=nullptr;
    QByteArray lossyBytes_;
    i006::Request loss_;
    QString sweepRequest_;
    QJsonObject sweepCapture_,sweepReceipt_;
    QPushButton *exportButton_=nullptr;
    bool exportSweep(const QString &path,const QString &request) const {
        if(running_ || snapshotCapturing_ || snapshotStale_ || !snapshotAccepted_ ||
           !snapshotSourceCurrent() || !inspectToggle_->isChecked() ||
           inspector_->frequencySelectionToken()!=snapshotSelectionToken_ ||
           structure_->currentData().toString()!=requestedStructure_ ||
           request!=sweepRequest_)return false;
        // Revalidate the original Worker data after the modal file dialog.
        const bool lossy=!loss_.mode.isEmpty();
        const auto rows=lossy ?
            i006::validate(sweepReceipt_,sweepCapture_,request,snapshotPort_,snapshotProfile_,
                           readOnly_,requestedStructure_,loss_) :
            h006::validate(sweepReceipt_,sweepCapture_,request,snapshotPort_,snapshotProfile_,
                           readOnly_,requestedStructure_);
        if(rows.isEmpty())return false;
        const auto sweep=sweepReceipt_.value(lossy?"lossy":"s_parameters").toObject();
        return h007::save(path,h007::encode(sweep),
                          [](QSaveFile &out,const QByteArray &bytes){return out.write(bytes);});
    }
    void clearPreflight() {
        if(exportButton_)exportButton_->setEnabled(false);
        loss_={};
        lossyBytes_.clear();
        sweepRequest_.clear();
        sweepCapture_=sweepReceipt_=QJsonObject{};
        if(sweepTable_) {
            sweepTable_->hide();
            sweepTable_->setRowCount(0);
            sweepTable_->setColumnCount(9);
        }
        if(state_ && state_->text()=="COMPLETED / Lossy analysis")
            state_->setText("IDLE / Lossy analysis invalidated");
        if(state_ && state_->text()=="COMPLETED / S-parameters")
            state_->setText("IDLE / S-parameters invalidated");
#ifdef BOARDSI_RUNTIME_TEST
        analysisReceipt_=QJsonObject{};
#endif
        if(state_ && state_->text()=="COMPLETED / Lossless coupon")
            state_->setText("IDLE / Analysis invalidated");
        if(preflightReport_) {preflightReport_->clear();preflightReport_->hide();}
        if(state_ && (state_->text()=="COMPLETED / Solver Input Preflight (NOT_RUN)" ||
                      state_->text()=="COMPLETED / Solver Readiness (NOT_RUN)" ||
                      state_->text()=="COMPLETED / Physical Port Preflight (NOT_RUN)" ||
                      state_->text()=="COMPLETED / Connectivity Preflight (NOT_RUN)"))
            state_->setText("IDLE / Preflight invalidated");
    }
    QLabel *snapshotStatus_=nullptr;
    QJsonObject snapshotPort_,snapshotProfile_;
    QString snapshotPath_,snapshotSource_,snapshotSelectionToken_;
    quint64 snapshotWatch_=0;
    bool snapshotCapturing_=false,snapshotStale_=false,snapshotAccepted_=false;
    QString expectedFrequencyOperation_,expectedFrequencyId_,expectedFrequencyMode_;
    QString expectedFrequencyRevision_;
    quint64 expectedFrequencySourceWatchGeneration_=0;
    QJsonObject expectedFrequencyPreviewRow_;
    int expectedFrequencyPointCount_=-1;
    QLabel *signalCaptureStatus_=nullptr;
    QJsonObject signalCapturedNet_,signalCapturedDefinition_;
    QString signalStageToken_,expectedSignalOperation_,expectedSignalId_;

#ifdef BOARDSI_RUNTIME_TEST
    QJsonObject analysisReceipt_;
    QString materialTargetForTest_, thicknessTargetForTest_, reflowTargetForTest_, referenceTargetForTest_, signalTargetForTest_, portTargetForTest_, frequencyTargetForTest_;
#endif
    QMetaObject::Connection inspectorPicking_;
    bool navigatingNetLayer_=false;
    bool inspectorSuspended_=false, artworkSuspended_=false;
    QElapsedTimer phaseClock_;
    qint64 workerMs_=0, sceneMs_=0;
    qsizetype streamBytes_=0;
    int streamBatches_=0;
    QByteArray errors_;
    QString binary_, operation_, target_, loaded_, acceptedDigest_, expectedSourceManifest_, expectedDrillSha_;
    bool running_=false, cancelled_=false, readOnly_=true;
    int timeoutMs_=60000;
    std::function<void()> onChanged_;
    bool snapshotSourceCurrent() const {
        return inspector_ && inspector_->sourceWatchValid() &&
            inspector_->sourceWatchGeneration()==snapshotWatch_ &&
            loaded_==snapshotPath_ && acceptedDigest_==snapshotSource_ && !snapshotPath_.isEmpty();
    }
    void resetSnapshotContext() {
        clearPreflight();
        snapshotPort_=QJsonObject();snapshotProfile_=QJsonObject();
        snapshotPath_.clear();snapshotSource_.clear();snapshotSelectionToken_.clear();
        snapshotAccepted_=false;snapshotStale_=false;
        if(state_ && state_->text()=="COMPLETED / Run Snapshot Capture (NOT_RUN)")
            state_->setText("IDLE / Run Snapshot invalidated");
        if(snapshotStatus_)snapshotStatus_->setText("Not Captured / Select a Port Configuration");
    }
    void refreshSnapshotContext() {
        if(!snapshotStatus_ || !inspector_)return;
        if(analyze_)analyze_->setEnabled(false);
        if(sweepButton_)sweepButton_->setEnabled(false);
        if(lossyButton_)lossyButton_->setEnabled(false);
        if(structure_)structure_->setEnabled(!running_ && !snapshotCapturing_);
        if(snapshotCapturing_) {
            // The internal suspension intentionally clears the Inspector page.
            // External category changes (including ABA) latch stale.
            if(!snapshotSourceCurrent() || inspector_->snapshotCategory()!="frequency-sweep" ||
               !inspectToggle_->isChecked())snapshotStale_=true;
            snapshotPortButton_->setEnabled(false);snapshotCapture_->setEnabled(false);preflightButton_->setEnabled(false);
            connectivityButton_->setEnabled(false);physicalPortButton_->setEnabled(false);readinessButton_->setEnabled(false);
            return;
        }
        if(!snapshotPort_.isEmpty() && !snapshotSourceCurrent())resetSnapshotContext();
        const auto port=inspector_->selectedPortConfigurationRow();
        const auto profile=inspector_->selectedFrequencySweepRow();
        if(!port.isEmpty() && !snapshotPort_.isEmpty() && port!=snapshotPort_)resetSnapshotContext();
        if(snapshotAccepted_ && (inspector_->frequencySelectionToken()!=snapshotSelectionToken_ ||
                                  !inspectToggle_->isChecked())) {
            clearPreflight();
            snapshotAccepted_=false;snapshotStatus_->setText("Not Captured / Selection changed");
            if(state_->text()=="COMPLETED / Run Snapshot Capture (NOT_RUN)")
                state_->setText("IDLE / Run Snapshot invalidated");
        }
        const bool available=!running_ && !loaded_.isEmpty() && inspector_->sourceWatchValid() &&
            inspectToggle_->isChecked();
        snapshotPortButton_->setEnabled(available && f051::id(port.value("configuration_id")) &&
                                        f051::id(port.value("signal_definition_id")));
        snapshotCapture_->setEnabled(available && !snapshotPort_.isEmpty() &&
                                      snapshotSourceCurrent() && f051::profileValid(profile));
        preflightButton_->setEnabled(snapshotCapture_->isEnabled());
        connectivityButton_->setEnabled(snapshotCapture_->isEnabled());
        physicalPortButton_->setEnabled(snapshotCapture_->isEnabled());
        readinessButton_->setEnabled(snapshotCapture_->isEnabled());
        if(analyze_)analyze_->setEnabled(snapshotCapture_->isEnabled());
        if(sweepButton_)sweepButton_->setEnabled(snapshotCapture_->isEnabled());
        if(lossyButton_)lossyButton_->setEnabled(snapshotCapture_->isEnabled());
    }
    void stageSnapshotPort() {
        if(running_ || !inspector_ || !inspectToggle_->isChecked() ||
           !inspector_->sourceWatchValid() || !f051::digest(QJsonValue(acceptedDigest_)))return;
        const auto port=inspector_->selectedPortConfigurationRow();
        if(!f051::id(port.value("configuration_id")) || !f051::id(port.value("signal_definition_id")))return;
        resetSnapshotContext();
        snapshotPort_=port;snapshotPath_=loaded_;snapshotSource_=acceptedDigest_;
        snapshotWatch_=inspector_->sourceWatchGeneration();
        snapshotStatus_->setText("Not Captured / Port "+port.value("configuration_id").toString()+
                                 " selected; inspect and select Frequency Sweep");
        refreshSnapshotContext();
    }
    enum class SnapshotAction { Capture, Input, Connectivity, PhysicalPort, Readiness, Solve, Sweep };
    void captureRunSnapshot(SnapshotAction mode=SnapshotAction::Capture,i006::Request loss={}) {
        if(running_ || !snapshotSourceCurrent() || snapshotPort_.isEmpty() ||
           !inspectToggle_->isChecked())return;
        const auto profile=inspector_->selectedFrequencySweepRow();
        if(!f051::profileValid(profile))return;
        snapshotProfile_=profile;snapshotAccepted_=false;snapshotStale_=false;
        snapshotCapturing_=true;
        clearPreflight();
        if(mode==SnapshotAction::Sweep) {
            loss_=std::move(loss);
            requestedStructure_=structure_->currentData().toString();
            sweepRequest_=QUuid::createUuid().toString(QUuid::Id128);
        }
        if(mode==SnapshotAction::Solve) {
            requestedStructure_=structure_->currentData().toString();
            snapshotStatus_->setText("Solving lossless coupon / Physical SI NOT_RUN");
            begin("execute-solver",snapshotPath_,
                  {"execute-solver",snapshotPath_,snapshotSource_,
                   snapshotPort_.value("configuration_id").toString(),
                   profile.value("profile_id").toString(),profile.value("revision").toString(),
                   requestedStructure_});
            return;
        }
        const bool readiness=mode==SnapshotAction::Readiness;
        const bool physical=mode==SnapshotAction::PhysicalPort;
        const bool connectivity=mode==SnapshotAction::Connectivity;
        const bool input=mode==SnapshotAction::Input;
        const QString progress=readiness?"Assessing solver readiness":physical?"Checking physical port":
                               connectivity?"Checking connectivity":input?"Checking input":"Capturing";
        snapshotStatus_->setText(progress+" / Solver NOT_RUN; Physical SI NOT_RUN");
        const QString action=readiness?"assess-solver-readiness":physical?"preflight-physical-port":
                             connectivity?"preflight-connectivity":
                             input?"preflight-solver-input":"capture-run-snapshot";
        begin(action,snapshotPath_,
              {action,snapshotPath_,snapshotSource_,
               snapshotPort_.value("configuration_id").toString(),
               profile.value("profile_id").toString(),profile.value("revision").toString()});
    }
    void state(const QString &value) {
        if(persistentOpen_ && !running_ &&
           (value.startsWith("FAILED") || value.startsWith("CANCELLED"))) {
            persistentOpen_=false;openReadyAccepted_=false;openFrame_.clear();
            openReady_=QJsonObject();
            retireChild();
        }
        // The accepted old scene is retained but not repeatedly repainted
        // or manipulated while a replacement is being validated. Resume
        // immediately on success or failure; other GUI controls stay live.
        if(running_ && !artworkSuspended_) {
            artworkSuspended_=true;
            artworkView_->suspendArtwork(true);
            artworkLayer_->setEnabled(false);artworkFit_->setEnabled(false);
        }
        state_->setText(value);
        if(materialEdit_)materialEdit_->setEnabled(!running_ && !readOnly_ && !loaded_.isEmpty());
        if(thicknessEdit_)thicknessEdit_->setEnabled(!running_ && !readOnly_ && !loaded_.isEmpty());
        if(reflowEdit_)reflowEdit_->setEnabled(!running_ && !readOnly_ && !loaded_.isEmpty());
        if(referenceEdit_)referenceEdit_->setEnabled(!running_ && !readOnly_ && !loaded_.isEmpty());
        for(auto *button:{signalCapture_,signalEdit_,signalClear_})
            if(button)button->setEnabled(!running_ && !readOnly_ && !loaded_.isEmpty());
        if(portEdit_)portEdit_->setEnabled(!running_ && !readOnly_ && !loaded_.isEmpty());
        if(portRemove_)portRemove_->setEnabled(!running_ && !readOnly_ && !loaded_.isEmpty());
        if(frequencyEdit_)frequencyEdit_->setEnabled(!running_ && !readOnly_ && !loaded_.isEmpty());
        if(frequencyPreview_)frequencyPreview_->setEnabled(!running_ && !loaded_.isEmpty());
        if(inspector_) {
            const bool resumed=inspectorSuspended_ && !running_;
            inspectorSuspended_=running_;
            inspector_->suspend(running_);
            if(resumed)syncInspectorPicking();
        }
        if(snapshotCapturing_ && !running_ &&
           (value.startsWith("FAILED") || value.startsWith("CANCELLED"))) {
            clearPreflight();
            snapshotCapturing_=false;snapshotAccepted_=false;refreshSnapshotContext();
            snapshotStatus_->setText(value.startsWith("CANCELLED")?
                "Cancelled / Snapshot not accepted":"Failed / Snapshot not accepted: "+value);
        } else refreshSnapshotContext();
        if (onChanged_) onChanged_();
        if(!running_ && artworkSuspended_) {
            artworkSuspended_=false;
            artworkLayer_->setEnabled(true);artworkFit_->setEnabled(true);
            artworkView_->suspendArtwork(false);
        }
    }
    // All native artwork items are independent top-level items. Retire a
    // detached scene in bounded GUI-thread slices, not one deferred clear
    // of 10,000 complex items. No old scene stays attached to the view.
    void retireArtwork(QGraphicsScene *scene) {
        BOARDSI_F019_SCOPE("retire");
        QElapsedTimer clock;clock.start();
        auto items=scene->items(Qt::AscendingOrder);
        if(items.isEmpty())delete scene;
        else {
            retiredArtwork_.append(RetiredArtwork{scene,std::move(items)});
            if(!artworkRetireTimer_.isActive())artworkRetireTimer_.start(1);
        }
        maxRetireMs_=qMax(maxRetireMs_,clock.elapsed());
    }
    void retireArtworkSlice() {
        BOARDSI_F019_SCOPE("retire_slice");
        if(retiredArtwork_.isEmpty())return;
        QElapsedTimer clock;clock.start();
        auto &entry=retiredArtwork_.front();
        for(int n=0;n<64 && !entry.items.isEmpty();++n)delete entry.items.takeLast();
        if(entry.items.isEmpty()) {
            delete entry.scene;
            retiredArtwork_.removeFirst();
        }
        maxRetireMs_=qMax(maxRetireMs_,clock.elapsed());
        if(!retiredArtwork_.isEmpty())artworkRetireTimer_.start(1);
    }
    void replaceWithEmptyArtwork() {
        clearNetArtwork();highlightArtworkIndex_.clear();
        QObject::disconnect(inspectorPicking_);
        auto *old=artworkScene_;
        artworkScene_=new QGraphicsScene(this);
        artworkBounds_=QRectF();
        artworkView_->setOverview({},QImage(),QRectF(),0);
        artworkView_->setDenseArtwork(false);
        artworkView_->setScene(artworkScene_);
        connectInspectorPicking();
        retireArtwork(old);
    }
    void discardRender() {
        renderTimer_.stop();
        if(stagedScene_) {
            retireArtwork(stagedScene_);
            stagedScene_=nullptr;
        }
        pendingReceipt_=QJsonObject();pendingItems_=QJsonArray();
        pendingLayers_.clear();renderIndex_=0;stagedBounds_=QRectF();
        stagedHighlightArtworkIndex_.clear();
        stagedOverviewState_.reset();stagedOverviewItems_.clear();stagedOverviewImage_=QImage();
        stagedOverviewBounds_=QRectF();stagedOverviewPixelsPerMm_=0;stagedOverviewIndex_=0;
    }
    void stopWithError(const QString &value) {
        if (!running_) return;
        errors_=value.toUtf8().left(256);
        transportFailed_=true;
        if(stagedScene_) {
            discardRender();timeout_.stop();running_=false;
            state("FAILED / "+value);
        } else if(launchPending_) {
            launchPending_=false;++launchGeneration_;
            timeout_.stop();running_=false;
            state("FAILED / "+value);
        } else {
            child_->kill();
        }
    }
    void collect(bool error) {
        BOARDSI_F019_SCOPE("worker_drain");
        if(persistentOpen_ && cancelled_)return;
        // A fast worker may queue the entire 3 MB artwork in one readiness
        // notification. Bound parsing/hashing to one transport slice per turn.
        QElapsedTimer drainClock;drainClock.start();
        const QByteArray chunk=error ? child_->readAllStandardError()
            : persistentOpen_ ? child_->read(60000) : child_->readAllStandardOutput();
        if(transportFailed_)return;
        if(error) {
            if(chunk.size()>512-errors_.size()) {
                stopWithError("BSI_WORKER_OUTPUT_LIMIT");
                return;
            }
            errors_+=chunk;
        } else if(persistentOpen_) {
            if(openReadyAccepted_) {
                if(!chunk.isEmpty())stopWithError("BSI_F013_UNEXPECTED_FRAME");
                return;
            }
            qsizetype offset=0;
            while(offset<chunk.size()) {
                const auto newline=chunk.indexOf('\n',offset);
                const auto size=(newline<0?chunk.size():newline+1)-offset;
                if(size>=60000-openFrame_.size()) {
                    stopWithError("BSI_F013_FRAME_LIMIT");return;
                }
                openFrame_.append(chunk.constData()+offset,size);offset+=size;
                if(newline<0)break;
                if(!stream_.complete()) {
                    if(!stream_.feed(openFrame_)) {
                        stopWithError("BSI_F011_STREAM_INVALID");return;
                    }
                } else {
                    QJsonParseError parse;
                    const auto doc=QJsonDocument::fromJson(openFrame_,&parse);
                    openReady_=doc.object();
                    if(parse.error!=QJsonParseError::NoError || !doc.isObject() ||
                       openReady_.value("protocol")!="BSI_NATIVE_SESSION_V1" ||
                       openReady_.value("action")!="ready" ||
                       openReady_.value("document")!=openDocument_ ||
                       openReady_.value("session")!=openSession_ ||
                       openReady_.value("generation")!=openGeneration_ ||
                       openReady_.value("native_loads").toInt(-1)!=1 ||
                       offset!=chunk.size() || child_->bytesAvailable()!=0) {
                        stopWithError("BSI_F013_OPEN_SESSION_RECEIPT");return;
                    }
                    openReadyAccepted_=true;
                }
                openFrame_.clear();
            }
            maxOpenDrainMs_=qMax(maxOpenDrainMs_,drainClock.elapsed());
            if(openReadyAccepted_) {
                openDrainTimer_.stop();
                timeout_.stop();running_=false;
                acceptReceipt();
            } else if(child_->bytesAvailable()>0) {
                openDrainTimer_.start(1);
            }
        } else if(operation_=="execute-lossy") {
            if(chunk.size()>=59000-lossyBytes_.size())stopWithError("BSI_I005_OUTPUT_LIMIT");
            else lossyBytes_+=chunk;
        } else if(!stream_.feed(chunk)) {
            stopWithError("BSI_F011_STREAM_INVALID");
        }
    }
    bool begin(const QString &operation, const QString &target,
               const QStringList &arguments) {
        if(running_ || child_->state()!=QProcess::NotRunning || !QFileInfo(binary_).isExecutable()) {
            state("FAILED / native file worker unavailable or busy");
            return false;
        }
        if(operation!="capture-run-snapshot" && operation!="preflight-solver-input" &&
           operation!="preflight-connectivity" && operation!="preflight-physical-port" &&
           operation!="assess-solver-readiness" && operation!="execute-solver" &&
           operation!="execute-s-parameters" && operation!="execute-lossy")resetSnapshotContext();
        running_=true; cancelled_=false; transportFailed_=false; errors_.clear();
        QString token=QUuid::createUuid().toString(QUuid::Id128);
        stream_.reset(token);
        auto environment=QProcessEnvironment::systemEnvironment();
        if(operation=="execute-lossy")environment.remove("BOARDSI_ARTWORK_REQUEST");
        else environment.insert("BOARDSI_ARTWORK_REQUEST",token);
        child_->setProcessEnvironment(environment);
        operation_=operation; target_=target;
        persistentOpen_=operation=="open";openReadyAccepted_=false;
        openDrainTimer_.stop();
        maxOpenDrainMs_=maxRenderSliceMs_=maxPublishMs_=maxRetireMs_=0;
        artworkView_->resetPaintTiming();
        openFrame_.clear();openReady_=QJsonObject();
        openDocument_=QUuid::createUuid().toString(QUuid::Id128);
        openSession_=QUuid::createUuid().toString(QUuid::Id128);
        openGeneration_=QUuid::createUuid().toString(QUuid::Id128);
        workerMs_=0;sceneMs_=0;streamBytes_=0;streamBatches_=0;
        phaseClock_.start();
        timeout_.start(timeoutMs_);
        state("RUNNING / Native "+operation);
        launchPending_=true;
        launchWhenReady(arguments,++launchGeneration_);
        return true;
    }
    void launchWhenReady(const QStringList &arguments,quint64 generation) {
        if(!running_ || !launchPending_ || generation!=launchGeneration_)return;
        bool retiring=false;
        for(auto it=retiredChildren_.begin();it!=retiredChildren_.end();) {
            if(it->isNull() || (*it)->state()==QProcess::NotRunning)it=retiredChildren_.erase(it);
            else {retiring=true;++it;}
        }
        // Drain detached scenes before allocating another staged scene.
        // This bounds retained artwork across rapid reopen/cancel sequences.
        if(inspector_->workerStopping() || retiring || !retiredArtwork_.isEmpty()) {
            QTimer::singleShot(5,this,[this,arguments,generation]{
                launchWhenReady(arguments,generation);
            });
            return;
        }
        launchPending_=false;
        if(persistentOpen_)
            child_->start(binary_,{"open-session",target_,openDocument_,openSession_,openGeneration_});
        else child_->start(binary_,arguments);
    }
    // Bounded and strictly checked Source-only graphical overview.
    // A view item is never an electrically connected model or Solver claim.
    bool appendArtwork(const QJsonObject &body,QGraphicsScene *scene,QStringList &acceptedLayers) {
        const QString schema=body.value("schema").toString();
        if((schema!="BSI_KICAD_SOURCE_PREVIEW_V1" &&
            schema!="BSI_IPC2581_SOURCE_PREVIEW_V1" &&
            schema!="BSI_GERBER_DRILL_SOURCE_PREVIEW_V1" &&
            schema!="BSI_F009_NATIVE_CAD_PREVIEW_V1") ||
           body.value("units").toString()!="integer-nm" ||
           body.value("solver_ready").toBool(true) ||
           !body.value("items").isArray() || !body.value("layers").isArray())
            return false;
        const QJsonArray items=body.value("items").toArray();
        const QJsonArray layers=body.value("layers").toArray();
        if(items.isEmpty() || items.size()>128 ||
           layers.size()<(schema=="BSI_GERBER_DRILL_SOURCE_PREVIEW_V1" ? 1 : 2) ||
           layers.size()>32)
            return false;
        QStringList layerNames;
        for(const auto &value:layers) {
            const QString name=value.toObject().value("name").toString();
            if(name.isEmpty() || name=="*" || name=="All copper layers" ||
               layerNames.contains(name))return false;
            layerNames<<name;
        }
        auto number=[](const QJsonValue &value,double &mm)->bool {
            if(!value.isDouble())return false;
            const double nm=value.toDouble();
            if(!std::isfinite(nm) || std::floor(nm)!=nm || std::abs(nm)>1.0e12)
                return false;
            mm=nm/1.0e6;
            return true;
        };
        auto point=[&](const QJsonValue &value,QPointF &p)->bool {
            if(!value.isArray())return false;
            const auto coords=value.toArray();
            if(coords.size()!=2)return false;
            double x=0,y=0;
            if(!number(coords.at(0),x) || !number(coords.at(1),y))
                return false;
            // The Native model stores board-space Y positive upward.
            // The existing PADS/ODB source artwork maps it to Qt screen Y
            // negative upward. Preserve the same handedness on Native Open.
            p=QPointF(x,schema=="BSI_F009_NATIVE_CAD_PREVIEW_V1" ? -y : y);
            return true;
        };
        // Build off-scene first, so a malformed item cannot publish a partial
        // artwork. The QGraphicsScene takes item ownership only on success.
        QList<QGraphicsItem *> staged;
        auto cleanup=[&] {qDeleteAll(staged);staged.clear();};
        for(const auto &value:items) {
            const auto row=value.toObject();
            const QString kind=row.value("kind").toString();
            const QString layer=row.value("layer").toString();
            const QString id=row.value("id").toString();
            if(id.isEmpty() || (layer!="*" && !layerNames.contains(layer))) {
                cleanup();return false;
            }
            QGraphicsItem *item=nullptr;
            if(kind=="trace") {
                QPointF a,b;double width=0;
                if(layer=="*" || !point(row.value("a"),a) ||
                   !point(row.value("b"),b) || a==b ||
                   !number(row.value("width_nm"),width) ||
                   width<=0 || width>1000.0) {
                    cleanup();return false;
                }
                item=new F011OverviewItem<QGraphicsLineItem>(stagedOverviewState_,QLineF(a,b));
                QPen pen(Qt::darkCyan,width);
                pen.setCapStyle(Qt::RoundCap);
                static_cast<QGraphicsLineItem *>(item)->setPen(pen);
            } else if(kind=="via") {
                QPointF p;double diameter=0,drill=0;
                if(layer!="*" || !point(row.value("at"),p) ||
                   !number(row.value("diameter_nm"),diameter) ||
                   !number(row.value("drill_nm"),drill) ||
                   drill<=0 || drill>=diameter ||
                   diameter<=0 || diameter>1000.0 ||
                   !layerNames.contains(row.value("span_first").toString()) ||
                   !layerNames.contains(row.value("span_last").toString())) {
                    cleanup();return false;
                }
                QPainterPath ring;
                ring.setFillRule(Qt::OddEvenFill);
                ring.addEllipse(p,diameter/2,diameter/2);
                ring.addEllipse(p,drill/2,drill/2);
                auto *viaRing=new F011OverviewItem<QGraphicsPathItem>(stagedOverviewState_,ring);
                viaRing->setPen(QPen(Qt::darkYellow,0));
                viaRing->setBrush(QBrush(Qt::yellow));
                item=viaRing;
            } else if(kind=="rectangle") {
                QPointF p;double width=0,height=0;
                if(layer=="*" || !point(row.value("at"),p) ||
                   !number(row.value("width_nm"),width) ||
                   !number(row.value("height_nm"),height) ||
                   width<=0 || height<=0 || width>1000.0 || height>1000.0) {
                    cleanup();return false;
                }
                auto *rect=new F011OverviewItem<QGraphicsRectItem>(stagedOverviewState_,
                    p.x()-width/2,p.y()-height/2,width,height);
                rect->setPen(QPen(Qt::darkCyan,0));
                rect->setBrush(QBrush(Qt::cyan));
                item=rect;
            } else if(kind=="flash" || kind=="drill-source") {
                QPointF p;double diameter=0;
                if(!point(row.value("at"),p) ||
                   !number(row.value("diameter_nm"),diameter) ||
                   diameter<=0 || diameter>1000.0 ||
                   (kind=="flash" && layer=="*") ||
                   (kind=="drill-source" &&
                     (layer!="*" ||
                      row.value("plating").toString()!="UNKNOWN" ||
                      row.value("layer_span").toString()!="UNKNOWN" ||
                      row.value("alignment").toString()!="NOT_VERIFIED" ||
                      (!row.value("tool_id").isDouble() ||
                       !std::isfinite(row.value("tool_id").toDouble()) ||
                       std::floor(row.value("tool_id").toDouble())!=
                           row.value("tool_id").toDouble() ||
                       row.value("tool_id").toDouble()<1.0 ||
                       row.value("tool_id").toDouble()>4294967295.0)))) {
                    cleanup();return false;
                }
                auto *circle=new F011OverviewItem<QGraphicsEllipseItem>(stagedOverviewState_,
                    p.x()-diameter/2,p.y()-diameter/2,diameter,diameter);
                circle->setPen(QPen(kind=="flash" ? Qt::darkCyan : Qt::darkGray,0));
                circle->setBrush(kind=="flash" ? QBrush(Qt::cyan) : QBrush(Qt::NoBrush));
                item=circle;
            } else {
                cleanup();return false;
            }
            item->setData(0,layer);
            if(row.value("inspection_ref").isObject())
                item->setData(2,QVariant(row.value("inspection_ref").toObject()));
            if(kind=="via") {
                // Via annulus exists ONLY on explicit native Padstack copper
                // layers. Source-layer spans or logical net names are not proof
                // of a pad on every inner layer.
                if(!row.value("pad_layers").isArray()) {
                    delete item;cleanup();return false;
                }
                QStringList pads;
                for(const auto &v:row.value("pad_layers").toArray()) {
                    const QString entry=v.toString();
                    if(entry.isEmpty() || !layerNames.contains(entry) ||
                       pads.contains(entry)) {
                        delete item;cleanup();return false;
                    }
                    pads<<entry;
                }
                if(pads.isEmpty()) {
                    delete item;cleanup();return false;
                }
                item->setData(1,pads);
            }
            const QString sourceName=schema=="BSI_IPC2581_SOURCE_PREVIEW_V1"
                ? QStringLiteral("IPC-2581C") :
                schema=="BSI_GERBER_DRILL_SOURCE_PREVIEW_V1"
                ? QStringLiteral("Gerber/Excellon") :
                schema=="BSI_F009_NATIVE_CAD_PREVIEW_V1"
                ? QStringLiteral("PADS/ODB Native") : QStringLiteral("KiCad9");
            item->setToolTip(sourceName+" SOURCE "+kind+" / "+id+
              " / Layer "+layer+" / Net "+row.value("net").toString("UNKNOWN")+
              " / Physical contact NOT_VERIFIED / SI NOT_RUN");
            item->setFlag(QGraphicsItem::ItemIsSelectable,true);
            staged.append(item);
        }
        if(!acceptedLayers.isEmpty() && acceptedLayers!=layerNames) {
            cleanup();return false;
        }
        acceptedLayers=layerNames;
        for(auto *item:staged) {
            scene->addItem(item);
            const auto ref=item->data(2).value<QJsonObject>();
            const auto key=highlightKey(ref);
            if(key!=0 && ref.value("id").isObject()) {
                auto &entry=stagedHighlightArtworkIndex_[key];
                if(entry.items.isEmpty())entry.reference=ref;
                else if(entry.reference!=ref)entry.reference=QJsonObject();
                entry.items.append(item);
            }
            stagedBounds_=stagedBounds_.united(item->sceneBoundingRect());
            if(stagedOverviewState_)stagedOverviewItems_.append(item);
        }
        return true;
    }
    // Build a bounded, transparent raster at up to 2048 pixels per side,
    // using the original vector item paint methods and original insertion
    // order. This runs before publication, at most 64 items per GUI turn.
    // A failed allocation falls back to ordinary vector display.
    bool overviewSlice() {
        if(!stagedOverviewState_ || stagedOverviewItems_.isEmpty())return true;
        if(stagedOverviewImage_.isNull()) {
            stagedOverviewBounds_=stagedBounds_.adjusted(-0.4,-0.4,0.4,0.4);
            const auto largest=qMax(stagedOverviewBounds_.width(),stagedOverviewBounds_.height());
            if(!std::isfinite(largest) || largest<=0) return true;
            stagedOverviewPixelsPerMm_=2046.0/largest;
            const int w=qBound(1,int(std::ceil(stagedOverviewBounds_.width()*stagedOverviewPixelsPerMm_)),2048);
            const int h=qBound(1,int(std::ceil(stagedOverviewBounds_.height()*stagedOverviewPixelsPerMm_)),2048);
            // Match the actual image pixel mapping exactly.
            stagedOverviewBounds_.setWidth(w/stagedOverviewPixelsPerMm_);
            stagedOverviewBounds_.setHeight(h/stagedOverviewPixelsPerMm_);
            stagedOverviewImage_=QImage(w,h,QImage::Format_ARGB32_Premultiplied);
            if(stagedOverviewImage_.isNull())return true;
            stagedOverviewImage_.fill(Qt::transparent);
        }
        QPainter painter(&stagedOverviewImage_);
        if(!painter.isActive()) {
            stagedOverviewImage_=QImage();return true;
        }
        painter.scale(stagedOverviewPixelsPerMm_,stagedOverviewPixelsPerMm_);
        painter.translate(-stagedOverviewBounds_.left(),-stagedOverviewBounds_.top());
        painter.setRenderHint(QPainter::Antialiasing,false);
        QStyleOptionGraphicsItem option;
        const auto end=qMin(stagedOverviewIndex_+qsizetype(64),stagedOverviewItems_.size());
        while(stagedOverviewIndex_<end) {
            auto *item=stagedOverviewItems_.at(stagedOverviewIndex_++);
            painter.save();item->paint(&painter,&option,nullptr);painter.restore();
        }
        return stagedOverviewIndex_==stagedOverviewItems_.size();
    }
    void renderNext() {
        BOARDSI_F019_SCOPE("render_turn");
        if(!running_ || !stagedScene_)return;
        // One bounded batch of scene work per Qt event-loop turn. The old
        // document is untouched until every geometry item has been accepted.
        QElapsedTimer sliceClock;sliceClock.start();
        if(renderIndex_<pendingItems_.size()) {
            auto artwork=pendingReceipt_.value("artwork").toObject();
            QJsonArray batch;
            const auto end=qMin(renderIndex_+qsizetype(64),pendingItems_.size());
            while(renderIndex_<end)batch.append(pendingItems_.at(renderIndex_++));
            artwork.insert("items",batch);
            if(!appendArtwork(artwork,stagedScene_,pendingLayers_)) {
                stopWithError("BSI_F011_ARTWORK_INVALID");return;
            }
        }
        maxRenderSliceMs_=qMax(maxRenderSliceMs_,sliceClock.elapsed());
        if(renderIndex_<pendingItems_.size()) {
#ifdef BOARDSI_RUNTIME_TEST
            if(holdRenderForTest_)return;
#endif
            renderTimer_.start(1);
            return;
        }
        if(!overviewSlice()) {
            maxRenderSliceMs_=qMax(maxRenderSliceMs_,sliceClock.elapsed());
            renderTimer_.start(1);return;
        }
        maxRenderSliceMs_=qMax(maxRenderSliceMs_,sliceClock.elapsed());
        timeout_.stop();
        if(persistentOpen_ && child_->state()!=QProcess::Running) {
            discardRender();running_=false;
            state("FAILED / Native session lost before Artwork publication");return;
        }
        QObject::disconnect(inspectorPicking_);
        clearNetArtwork();
        auto *old=artworkScene_;
        artworkScene_=stagedScene_;stagedScene_=nullptr;
        highlightArtworkIndex_=std::move(stagedHighlightArtworkIndex_);
        artworkBounds_=stagedBounds_;
        artworkView_->setOverview(stagedOverviewState_,stagedOverviewImage_,
            stagedOverviewBounds_,stagedOverviewPixelsPerMm_);
        artworkView_->setDenseArtwork(pendingItems_.size()>2048);
        artworkScene_->setSceneRect(artworkBounds_.adjusted(-0.4,-0.4,0.4,0.4));
        artworkView_->setScene(artworkScene_);
        connectInspectorPicking();
        retireArtwork(old);
        // Fresh scene items are already visible. Rebuilding the combo emits
        // intermediate indices which otherwise traverse/sort every item
        // multiple times on the GUI thread, even though no filter is selected.
        {
            const QSignalBlocker block(artworkLayer_);
            artworkLayer_->clear();
            artworkLayer_->addItem("All copper layers");
            artworkLayer_->addItems(pendingLayers_);
            artworkLayer_->setCurrentIndex(0);
        }
        artworkView_->setVisible(true);
        artworkLayer_->setVisible(true);
        artworkFit_->setVisible(true);
        fitArtwork();
        sceneMs_=phaseClock_.elapsed();
        const auto receipt=pendingReceipt_;
        discardRender();
        running_=false;
        publishReceipt(receipt,true);
        maxPublishMs_=qMax(maxPublishMs_,sliceClock.elapsed());
    }
    void completed(int exitCode, QProcess::ExitStatus exitStatus) {
        if(!running_) return;
        timeout_.stop();
        if(persistentOpen_) {
            openDrainTimer_.stop();
            // A retained open worker must not exit before scene publication.
            errors_+=child_->readAllStandardError().left(256);
            child_->readAllStandardOutput();
            discardRender();stream_.reset(QString());running_=false;
            state(cancelled_?"CANCELLED / Native open":
                  "FAILED / Native session stopped before publication: "+QString::fromUtf8(errors_).left(256));
            return;
        }
        collect(false); collect(true);
        running_=false;
        if(cancelled_) {
            stream_.reset(QString());
            state("CANCELLED / outcome unconfirmed; re-open target to verify");
            return;
        }
        if(transportFailed_ || exitStatus!=QProcess::NormalExit || exitCode!=0) {
            stream_.reset(QString());
            state("FAILED / "+QString::fromUtf8(errors_).trimmed().left(256));
            return;
        }
        acceptReceipt();
    }
    void acceptReceipt() {
        BOARDSI_F019_SCOPE("accept_receipt");
        QJsonObject receipt;
        const bool lossy=operation_=="execute-lossy";
        if(lossy)receipt=i006::decode(lossyBytes_);
        const bool streamValid=lossy?!receipt.isEmpty():stream_.finish(receipt);
        workerMs_=phaseClock_.elapsed();
        streamBytes_=stream_.bytesReceived();streamBatches_=stream_.batchesReceived();
        stream_.reset(QString());
        if(lossy) {
            streamBytes_=lossyBytes_.size();
            lossyBytes_.clear();
        }
        if(lossy || operation_=="execute-s-parameters") {
            if(!streamValid || !snapshotCapturing_ || snapshotStale_ || !snapshotSourceCurrent() ||
               target_!=snapshotPath_ || structure_->currentData().toString()!=requestedStructure_) {
                state("FAILED / Stale S-parameters");return;
            }
            const auto rows=lossy ?
                i006::validate(receipt,sweepCapture_,sweepRequest_,snapshotPort_,
                               snapshotProfile_,readOnly_,requestedStructure_,loss_) :
                h006::validate(receipt,sweepCapture_,sweepRequest_,snapshotPort_,
                                           snapshotProfile_,readOnly_,requestedStructure_);
            if(rows.isEmpty()) {state("FAILED / Invalid S-parameters");return;}
            snapshotCapturing_=false;
            state(lossy?"COMPLETED / Lossy analysis":"COMPLETED / S-parameters");
            snapshotSelectionToken_=inspector_->frequencySelectionToken();
            snapshotAccepted_=true;
            sweepReceipt_=receipt;
            const auto sweep=receipt.value(lossy?"lossy":"s_parameters").toObject();
            if(lossy) {
                const auto band=sweep.value("band_hz").toArray();
                snapshotStatus_->setText(QString("%1 / %2 / %3 / %4 / Zref = %5 Ω / %6 points\n"
                    "Band %7–%8 Hz / No skin effect or dispersion / DC uses series R only\n"
                    "Linear magnitude, phase in degrees / Physical SI NOT_RUN")
                    .arg(requestedStructure_,receipt.value("section_model").toString(),
                         sweep.value("model").toString(),loss_.mode)
                    .arg(sweep.value("reference_ohm").toDouble(),0,'g',15).arg(rows.size())
                    .arg(band.at(0).toDouble(),0,'g',15).arg(band.at(1).toDouble(),0,'g',15));
                sweepTable_->setColumnCount(13);
                int column=9;
                for(auto title:{"R′ (Ω/m)","L′ (H/m)","G′ (S/m)","C′ (F/m)"})
                    sweepTable_->setHorizontalHeaderItem(column++,new QTableWidgetItem(title));
            } else snapshotStatus_->setText(QString("%1 / Lossless / Zref = %2 Ω / %3 points\n"
                "Linear magnitude, phase in degrees / Physical SI NOT_RUN")
                .arg(requestedStructure_).arg(sweep.value("reference_ohm").toDouble(),0,'g',15)
                .arg(rows.size()));
            sweepTable_->setRowCount(int(rows.size()));
            for(int i=0;i<sweepTable_->rowCount();++i)
                for(int j=0;j<sweepTable_->columnCount();++j) {
                    auto *item=new QTableWidgetItem(rows.at(i).at(j));
                    item->setTextAlignment(Qt::AlignRight|Qt::AlignVCenter);
                    sweepTable_->setItem(i,j,item);
                }
            sweepTable_->show();
            exportButton_->setEnabled(true);
            refreshSnapshotContext();return;
        }
        if(operation_=="execute-solver") {
            const auto text=g007::report(receipt,snapshotSource_,snapshotPort_,snapshotProfile_,
                                         readOnly_,requestedStructure_);
            if(!streamValid || !snapshotCapturing_ || snapshotStale_ || text.isEmpty() ||
               !snapshotSourceCurrent() || target_!=snapshotPath_ ||
               structure_->currentData().toString()!=requestedStructure_) {
                state("FAILED / Invalid or stale analysis result");return;
            }
            snapshotCapturing_=false;
            state("COMPLETED / Lossless coupon");
            snapshotSelectionToken_=inspector_->frequencySelectionToken();
            snapshotAccepted_=true;
#ifdef BOARDSI_RUNTIME_TEST
            analysisReceipt_=receipt;
#endif
            snapshotStatus_->setText("Lossless coupon / Physical SI NOT_RUN");
            preflightReport_->setPlainText(text);
            preflightReport_->show();
            refreshSnapshotContext();return;
        }
        if(operation_=="preflight-solver-input" || operation_=="preflight-connectivity" ||
           operation_=="preflight-physical-port" || operation_=="assess-solver-readiness") {
            const bool readiness=operation_=="assess-solver-readiness";
            const bool physical=operation_=="preflight-physical-port";
            const bool connectivity=operation_=="preflight-connectivity";
            const auto render=readiness?f065::report:physical?f061::report:connectivity?f058::report:f055::report;
            const auto text=render(receipt,snapshotSource_,snapshotPort_,snapshotProfile_,readOnly_);
            if(!streamValid || !snapshotCapturing_ || snapshotStale_ || text.isEmpty() ||
               !snapshotSourceCurrent() || target_!=snapshotPath_) {
                state("FAILED / Preflight receipt or source/selection mismatch");return;
            }
            snapshotCapturing_=false;
            state(readiness?"COMPLETED / Solver Readiness (NOT_RUN)":
                  physical?"COMPLETED / Physical Port Preflight (NOT_RUN)":
                  connectivity?"COMPLETED / Connectivity Preflight (NOT_RUN)":
                               "COMPLETED / Solver Input Preflight (NOT_RUN)");
            snapshotSelectionToken_=inspector_->frequencySelectionToken();
            snapshotAccepted_=true;
            const QString prefix=readiness?"Assessment / ":physical?"Physical port / ":connectivity?"Connectivity / ":"Input check / ";
            snapshotStatus_->setText(prefix+receipt.value(readiness?"assessment_status":physical?"physical_port_status":
                                     connectivity?"connectivity_status":"preflight_status").toString()+
                                     " / Solver NOT_RUN; Physical SI NOT_RUN");
            preflightReport_->setPlainText(text);
            preflightReport_->show();
            refreshSnapshotContext();return;
        }
        if(operation_=="capture-run-snapshot") {
            if(!streamValid || !snapshotCapturing_ || snapshotStale_ ||
               !snapshotSourceCurrent() || target_!=snapshotPath_ ||
               !f051::validReceipt(receipt,snapshotSource_,snapshotPort_,snapshotProfile_,readOnly_)) {
                state("FAILED / Snapshot receipt or source/selection mismatch");return;
            }
            if(!sweepRequest_.isEmpty()) {
                sweepCapture_=receipt;
                snapshotStatus_->setText("Computing S-parameters / Physical SI NOT_RUN");
                const QString action=loss_.mode.isEmpty()?"execute-s-parameters":"execute-lossy";
                QStringList args{action,snapshotPath_,snapshotSource_,
                       snapshotPort_.value("configuration_id").toString(),
                       snapshotProfile_.value("profile_id").toString(),
                       snapshotProfile_.value("revision").toString(),requestedStructure_,
                       receipt.value("run_configuration_snapshot_sha256").toString(),sweepRequest_};
                if(!loss_.mode.isEmpty())args.append(loss_.arguments());
                begin(action,snapshotPath_,args);
                return;
            }
            snapshotCapturing_=false;
            state("COMPLETED / Run Snapshot Capture (NOT_RUN)");
            snapshotSelectionToken_=inspector_->frequencySelectionToken();
            snapshotAccepted_=true;
            snapshotStatus_->setText(
                "Captured / RUN_CONFIGURATION_SNAPSHOT_CAPTURED_NOT_RUN\nPort: "+
                receipt.value("port_configuration_id").toString()+"\nProfile: "+
                receipt.value("frequency_profile_id").toString()+" / "+
                receipt.value("frequency_profile_revision").toString()+
                QString("\nFrequency Grid points: %1 / DC: %2\n")
                    .arg(receipt.value("frequency_grid_point_count").toInt())
                    .arg(receipt.value("include_dc").toBool()?"YES":"NO")+
                "Snapshot SHA-256: "+receipt.value("run_configuration_snapshot_sha256").toString()+
                "\nSolver NOT_RUN; Physical SI NOT_RUN");
            refreshSnapshotContext();return;
        }
        if(operation_=="preview-frequency-grid") {
            const bool sourceWatchCurrent=inspector_ && inspector_->sourceWatchValid() &&
                inspector_->sourceWatchGeneration()==expectedFrequencySourceWatchGeneration_;
            if(!sourceWatchCurrent) {
                state("FAILED / Frequency Grid preview rejected: source watch invalidated");
                return;
            }
            const auto samples=receipt.value("samples").toArray();
            const int total=expectedFrequencyPointCount_ +
                ((expectedFrequencyMode_=="Logarithmic" &&
                  expectedFrequencyPreviewRow_.value("include_dc").toBool())?1:0);
            bool valid=streamValid && !persistentOpen_ &&
                receipt.value("protocol").toString()=="BSI_NATIVE_FILE_V1" &&
                receipt.value("action").toString()=="preview-frequency-grid" &&
                receipt.value("source_sha256").toString()==acceptedDigest_ &&
                receipt.value("profile_id").toString()==expectedFrequencyId_ &&
                receipt.value("profile_revision").toString()==expectedFrequencyRevision_ &&
                receipt.value("mode").toString()==expectedFrequencyMode_ &&
                receipt.value("rf_point_count").toInt(-1)==expectedFrequencyPointCount_ &&
                receipt.value("total_point_count").toInt(-1)==total &&
                receipt.value("includes_dc").isBool() &&
                receipt.value("includes_dc").toBool()==expectedFrequencyPreviewRow_.value("include_dc").toBool() &&
                receipt.value("configuration_version").toInt(-1)==1 &&
                receipt.value("algorithm_version").toInt(-1)==1 &&
                receipt.value("snapshot_schema_version").toInt(-1)==1 &&
                receipt.value("grid_status").toString()=="GRID_MATERIALIZED_NOT_RUN" &&
                receipt.value("solver_readiness").toString()=="NOT_RUN" &&
                receipt.value("physical_si").toString()=="NOT_RUN" &&
                QRegularExpression("^[0-9a-f]{64}$").match(
                    receipt.value("snapshot_sha256").toString()).hasMatch() &&
                !samples.isEmpty() && samples.size()<=3 &&
                samples.first().toObject().value("index").toInt(-1)==0 &&
                samples.last().toObject().value("index").toInt(-1)==total-1 &&
                loaded_==target_ && acceptedDigest_==receipt.value("source_sha256").toString() &&
                !expectedFrequencyPreviewRow_.isEmpty();
            for(const auto &entry:samples) {
                const auto row=entry.toObject();
                const double hz=row.value("frequency_hz").toDouble(-1.0);
                if(!row.value("canonical").isString() || row.value("canonical").toString().isEmpty() ||
                   !row.value("frequency_hz").isDouble() || !std::isfinite(hz) || hz<0.0)
                    valid=false;
            }
            if(!valid) {
                state("FAILED / Frequency Grid preview receipt or selection mismatch");
                return;
            }
            QStringList sampleText;
            for(const auto &entry:samples) {
                const auto row=entry.toObject();
                sampleText << QString("%1: %2 (%3 Hz)")
                    .arg(row.value("index").toInt())
                    .arg(row.value("canonical").toString())
                    .arg(row.value("frequency_hz").toDouble(),0,'g',15);
            }
            summary_->setPlainText(
                "FREQUENCY GRID / IMMUTABLE SNAPSHOT\n"
                "Profile: "+expectedFrequencyId_+" / "+expectedFrequencyRevision_+"\n"+
                "Mode: "+expectedFrequencyMode_+"\n"+
                QString("RF points: %1 / total points: %2\n")
                    .arg(expectedFrequencyPointCount_).arg(total)+
                QString("DC included: %1\n")
                    .arg(expectedFrequencyPreviewRow_.value("include_dc").toBool()?"YES":"NO")+
                QString("Algorithm: ")+(expectedFrequencyMode_=="Linear"?"Exact Rational":"Q32.32 deterministic")+
                " materialization v1\n"+
                "Snapshot SHA-256: "+receipt.value("snapshot_sha256").toString()+"\n"+
                "Representative samples:\n"+sampleText.join("\n")+"\n\n"+
                "Grid materialized; Solver NOT_RUN; physical SI NOT_RUN.");
            state("COMPLETED / Frequency Grid Preview (NOT_RUN)");
            return;
        }
        if(!streamValid ||
           (persistentOpen_ && (!openReadyAccepted_ ||
             openReady_.value("sha256")!=receipt.value("sha256") ||
             child_->state()!=QProcess::Running)) ||
           receipt.value("protocol").toString()!="BSI_NATIVE_FILE_V1" ||
           receipt.value("action").toString()!=operation_ ||
           receipt.value("path").toString()!=target_ ||
           receipt.value("physical_si").toString()!="NOT_RUN" ||
           !receipt.value("geometry_only").toBool(false) ||
           !receipt.value("read_only").isBool() ||
           !QRegularExpression("^[0-9a-f]{64}$")
                .match(receipt.value("sha256").toString()).hasMatch()) {
            state("FAILED / invalid native worker receipt");
            return;
        }
        for(const auto &name:{"traces","arcs","areas","pads","vias","drills","layers","nets","sources"}) {
            if(!receipt.value(QString::fromLatin1(name)).isDouble() ||
               receipt.value(QString::fromLatin1(name)).toDouble()<0) {
                state("FAILED / invalid native object counts");
                return;
            }
        }
        if(operation_=="save-signal-definition" &&
           (receipt.value("signal_operation")!=expectedSignalOperation_ ||
            receipt.value("signal_definition_id")!=expectedSignalId_ ||
            (receipt.value("port_configuration")!="NOT_CONFIGURED" && receipt.value("port_configuration")!="CONFIGURED_UNVALIDATED") ||
            !receipt.value("signal_definition_count").isDouble() ||
            receipt.value("signal_definition_count").toInt(-1)<0 ||
            receipt.value("signal_definition_count").toInt(-1)>4096 ||
            receipt.value("signal_definition_count").toDouble()!=receipt.value("signal_definition_count").toInt(-1))) {
            state("FAILED / Signal Definition save receipt mismatch");return;
        }
        if(operation_=="save-frequency-sweep" &&
           (receipt.value("frequency_sweep_operation")!=expectedFrequencyOperation_ ||
            receipt.value("frequency_sweep_profile_id")!=expectedFrequencyId_ ||
            receipt.value("frequency_sweep_status")!="CONFIGURED_NOT_RUN" ||
            receipt.value("frequency_sweep_mode")!=expectedFrequencyMode_ ||
            receipt.value("frequency_sweep_point_count").toInt(-1)!=expectedFrequencyPointCount_ ||
            receipt.value("frequency_sweep_count").toInt(-1)!=1 ||
            receipt.value("physical_si")!="NOT_RUN")) {
            state("FAILED / Frequency Sweep save receipt mismatch");return;
        }
        if(operation_=="save-port-configuration" &&
           (receipt.value("port_configuration_operation")!=expectedPortOperation_ ||
            receipt.value("port_configuration_id")!=expectedPortId_ ||
            receipt.value("port_configuration_status")!=(expectedPortOperation_=="remove"?"REMOVED":"CONFIGURED_UNVALIDATED") ||
            receipt.value("physical_si")!="NOT_RUN" ||
            !receipt.value("port_configuration_count").isDouble() ||
            receipt.value("port_configuration_count").toInt(-1)<0 ||
            receipt.value("port_configuration_count").toInt(-1)>4096 ||
            receipt.value("port_configuration_count").toDouble()!=receipt.value("port_configuration_count").toInt(-1))) {
            state("FAILED / Port Configuration save receipt mismatch");return;
        }
        if(operation_=="save-reference-net" &&
           (receipt.value("reference_operation")!=expectedReferenceOperation_ ||
            !receipt.value("reference_changed").isBool() || !receipt.value("reference_changed").toBool() ||
            receipt.value("reference_physical_validation")!="NOT_RUN" ||
            !receipt.value("reference_net_count").isDouble() ||
            receipt.value("reference_net_count").toInt(-1)<0 ||
            receipt.value("reference_net_count").toInt(-1)>4096 ||
            receipt.value("reference_net_count").toDouble()!=receipt.value("reference_net_count").toInt(-1))) {
            state("FAILED / Reference Net save receipt mismatch");return;
        }
        if(operation_=="save-odb" &&
           (receipt.value("source_format").toString()!="ODB_SOURCE_SUBSET" ||
            receipt.value("source_manifest_sha256").toString()!=expectedSourceManifest_)) {
            state("FAILED / ODB++ source manifest receipt mismatch");
            return;
        }
        if(operation_=="save-kicad" &&
           (receipt.value("source_format").toString()!="KICAD9_SOURCE_SUBSET" ||
            receipt.value("source_sha256").toString()!=expectedSourceManifest_)) {
            state("FAILED / KiCad9 source SHA receipt mismatch");
            return;
        }
        if(operation_=="save-ipc2581" &&
           (receipt.value("source_format").toString()!="IPC2581C_SOURCE_SUBSET" ||
            receipt.value("source_sha256").toString()!=expectedSourceManifest_)) {
            state("FAILED / IPC-2581C source SHA receipt mismatch");
            return;
        }
        if(operation_=="save-gerber-drill" &&
           (receipt.value("source_format").toString()!="GERBER_X2_EXCELLON_SOURCE_SUBSET" ||
            receipt.value("source_sha256").toString()!=expectedSourceManifest_ ||
            receipt.value("drill_sha256").toString()!=expectedDrillSha_)) {
            state("FAILED / Gerber/Excellon source SHA receipt mismatch");
            return;
        }
        const QString sourceFormat=receipt.value("source_format").toString();
        const bool f009Native=sourceFormat=="PADS_V94_SOURCE_SUBSET" ||
                              sourceFormat=="ODB_SOURCE_SUBSET";
        const QString expectedSchema=f009Native ? "BSI_F009_NATIVE_CAD_PREVIEW_V1" :
            sourceFormat=="KICAD9_SOURCE_SUBSET" ? "BSI_KICAD_SOURCE_PREVIEW_V1" :
            sourceFormat=="IPC2581C_SOURCE_SUBSET" ? "BSI_IPC2581_SOURCE_PREVIEW_V1" :
            sourceFormat=="GERBER_X2_EXCELLON_SOURCE_SUBSET" ? "BSI_GERBER_DRILL_SOURCE_PREVIEW_V1" :
            QString();
        const bool knownArtwork=!expectedSchema.isEmpty();
        const QString artworkStatus=receipt.value("artwork_status").toString();
        const QString artworkReason=receipt.value("artwork_reason").toString();
        if((knownArtwork &&
            ((artworkStatus!="RENDERABLE" && artworkStatus!="NOT_RENDERED") ||
             (artworkStatus=="NOT_RENDERED" &&
              (!artworkReason.startsWith("BSI_") || receipt.contains("artwork"))) ||
             (artworkStatus=="RENDERABLE" &&
              (!receipt.value("artwork").isObject() ||
               receipt.value("artwork").toObject().value("schema").toString()!=expectedSchema ||
               receipt.contains("artwork_reason"))))) ||
           (!knownArtwork && (receipt.contains("artwork") ||
                             receipt.contains("artwork_status") ||
                             receipt.contains("artwork_reason")))) {
            state("FAILED / invalid native CAD artwork receipt");
            return;
        }
        const bool sourcePreview=knownArtwork && artworkStatus=="RENDERABLE";
        if(sourcePreview) {
            auto artwork=receipt.value("artwork").toObject();
            pendingItems_=artwork.take("items").toArray();
            if(pendingItems_.isEmpty() || pendingItems_.size()>10000) {
                pendingItems_=QJsonArray();
                state("FAILED / invalid native artwork size");
                return;
            }
            receipt.insert("artwork",artwork);
            pendingReceipt_=receipt;
            renderIndex_=0;pendingLayers_.clear();
            stagedScene_=new QGraphicsScene(this);
            // Static, strictly bounded (10k) preview: avoid a deferred BSP
            // rebuild of every item during the first visible scene update.
            // Selection/shape tests still use the actual QGraphicsItems.
            stagedScene_->setItemIndexMethod(QGraphicsScene::NoIndex);
            if(pendingItems_.size()>2048)stagedOverviewState_=std::make_shared<F011OverviewState>();
            stagedBounds_=QRectF();
            stream_.reset(QString());
            running_=true;
            phaseClock_.restart();
            timeout_.start(timeoutMs_);
            renderTimer_.start(0);
            return;
        }
        stream_.reset(QString());
        replaceWithEmptyArtwork();
        artworkLayer_->setVisible(false);
        artworkView_->setVisible(false);
        artworkFit_->setVisible(false);
        publishReceipt(receipt,false);
    }
    // F020: probe and execute the same bounded, exact-reference lookup.
    // A shared or ambiguous reference never authorizes a Layer change.
    QString revealNativeMember(const QJsonObject &reference,bool execute) {
        if(running_ || artworkSuspended_ || loaded_.isEmpty() || acceptedDigest_.isEmpty() ||
           !artworkLayer_->isEnabled() || reference.value("id").toObject().isEmpty())
            return "Navigation unavailable / no accepted Native object";
        if(!artworkView_->isVisible() || artworkLayer_->count()<2)
            return "NOT_RENDERED / no accepted Artwork";
        QGraphicsItem *target=nullptr;
        QString layer;
        bool found=false;
        for(auto *item:artworkScene_->items()) {
            if(item->data(2).value<QJsonObject>()!=reference)continue;
            found=true;
            const auto identity=item->data(0).toString();
            if(identity.isEmpty() || identity=="*" || !item->data(1).toStringList().isEmpty() ||
               (!layer.isEmpty() && layer!=identity))
                return "Navigation unavailable / shared or ambiguous Layer";
            layer=identity;
            if(item->isEnabled() && item->flags().testFlag(QGraphicsItem::ItemIsSelectable)) {
                if(item->isVisible())return "Navigation available / use existing Object Navigation";
                // Reject multiple selectable primitives rather than guess.
                if(target)return "Navigation unavailable / ambiguous Artwork primitive";
                target=item;
            }
        }
        if(!target)return found ? "Navigation unavailable / unselectable object" :
            "NOT_RENDERED / no matching Artwork primitive";
        int index=-1;
        for(int i=1;i<artworkLayer_->count();++i) {
            if(artworkLayer_->itemText(i)!=layer)continue;
            if(index>=0)return "Navigation unavailable / ambiguous Layer identity";
            index=i;
        }
        if(index<1 || index==artworkLayer_->currentIndex())
            return "Navigation unavailable / invalid Artwork Layer";
        if(!execute)return {};
        // All checks above precede mutation. Suppress picking during the
        // synchronous filter and selection transition to retain the member page.
        const int previous=artworkLayer_->currentIndex();
        const auto previousSelection=artworkScene_->selectedItems();
        const QScopedValueRollback<bool> guard(navigatingNetLayer_,true);
        const QSignalBlocker block(artworkScene_);
        artworkLayer_->setCurrentIndex(index);
        if(artworkLayer_->currentIndex()!=index || !target->isVisible() ||
           target->data(2).value<QJsonObject>()!=reference ||
           !target->isEnabled() || !target->flags().testFlag(QGraphicsItem::ItemIsSelectable)) {
            artworkLayer_->setCurrentIndex(previous);
            artworkScene_->clearSelection();
            for(auto *item:previousSelection)if(item->isVisible())item->setSelected(true);
            return "Navigation unavailable / Layer transition rejected";
        }
        artworkScene_->clearSelection();
        target->setSelected(true);
        if(!target->isSelected()) {
            artworkLayer_->setCurrentIndex(previous);
            for(auto *item:previousSelection)if(item->isVisible())item->setSelected(true);
            return "Navigation unavailable / selection rejected";
        }
        artworkView_->centerOn(target->sceneBoundingRect().center());
        artworkView_->viewport()->update();
        return "Selected stored object / revealed Artwork Layer (not electrical connectivity)";
    }
    QString navigateNativeObject(const QJsonObject &reference) {
        if(running_ || loaded_.isEmpty() || reference.value("id").toObject().isEmpty())
            return "Navigation unavailable / no accepted Native object";
        // The accepted Native Artwork scene is bounded by F_011 (10k).
        // A logical object may have multiple primitives; choose a visible
        // selectable representative with the full, exact snapshot reference.
        QGraphicsItem *target=nullptr;
        bool found=false;
        for(auto *item:artworkScene_->items()) {
            if(item->data(2).value<QJsonObject>()!=reference)continue;
            found=true;
            if(item->isVisible() && item->flags().testFlag(QGraphicsItem::ItemIsSelectable)) {
                target=item;break;
            }
        }
        const QSignalBlocker block(artworkScene_);
        artworkScene_->clearSelection();
        if(!target)
            return found ? "Navigation unavailable / hidden or unselectable layer object" :
                           "NOT_RENDERED / no matching Artwork primitive";
        target->setSelected(true);
        artworkView_->centerOn(target->sceneBoundingRect().center());
        artworkView_->viewport()->update();
        return "Selected stored object / Artwork location (not electrical connectivity)";
    }
    void syncInspectorPicking() {
        if(navigatingNetLayer_)return;
        if(running_ || !inspector_ || !inspectToggle_ || !inspectToggle_->isChecked() || loaded_.isEmpty())return;
        const auto selected=artworkScene_->selectedItems();
        const auto ref=selected.size()==1 && selected.front()->isVisible()
            ?selected.front()->data(2).value<QJsonObject>():QJsonObject();
        inspector_->inspectSelection(ref);
    }
    void connectInspectorPicking() {
        auto *scene=artworkScene_;
        inspectorPicking_=connect(scene,&QGraphicsScene::selectionChanged,this,[this,scene] {
            if(scene==artworkScene_)syncInspectorPicking();
        });
    }
    void fitArtwork() {
        if(artworkBounds_.isEmpty())return;
        artworkView_->fitInView(artworkBounds_.adjusted(-0.4,-0.4,0.4,0.4),
                                Qt::KeepAspectRatio);
        artworkView_->fitQuality();
    }
    void publishReceipt(const QJsonObject &receipt,bool sourcePreview) {
        BOARDSI_F019_SCOPE("publish_receipt");
        const bool knownArtwork=receipt.contains("artwork_status");
        const auto artworkReason=receipt.value("artwork_reason").toString();
        loaded_=target_;
        acceptedDigest_=receipt.value("sha256").toString();
        if(persistentOpen_) {
            auto *session=child_;
            QObject::disconnect(session,nullptr,this,nullptr);
            child_=new QProcess(this);
            connectChild();
            persistentOpen_=false;openReadyAccepted_=false;
            inspector_->adoptSession(session,loaded_,acceptedDigest_,
                                     openDocument_,openSession_,openGeneration_);
        } else inspector_->setDocument(loaded_,acceptedDigest_);
        readOnly_=receipt.value("read_only").toBool();
        clearSignalCapture();
        QStringList counts;
        for(const auto &name:{"layers","nets","sources","traces","arcs","areas","pads","vias","drills"})
            counts << QString("%1: %2").arg(QString::fromLatin1(name))
                                       .arg(receipt.value(QString::fromLatin1(name)).toInt());
        summary_->setPlainText(
            "NATIVE .bsi / SQLite v1 / STRUCTURALLY LOADED\n"
            "Source: "+loaded_+"\n"+
            counts.join("\n")+"\n"+
            QString("Reference Nets: %1 (user selections, physical suitability NOT_VERIFIED)\n\n")
                .arg(receipt.value("reference_net_count").toInt(-1)<0?QString("unavailable"):
                     QString::number(receipt.value("reference_net_count").toInt()))+
            (readOnly_ ? "READ ONLY (unpreservable optional extension or evidence)\n" :
                         "Editable native snapshot; Save As requires revalidation\n")+
            "Canonical data is stored exactly in Rust.\n"+
            (sourcePreview ? "SOURCE artwork: bounded display/picking only; no electrical contact proof.\n" :
               knownArtwork ? "ARTWORK NOT_RENDERED / "+artworkReason+"\n" :
                            "Native geometry is NOT rendered on this preview tab.\n")+
            "Physical connectivity, manufacturing and SI: NOT_VERIFIED / NOT_RUN");
        state("COMPLETED / Native "+operation_);
    }
    void retireChild() {
        openDrainTimer_.stop();
        auto *old=child_;
        QObject::disconnect(old,nullptr,this,nullptr);
        if(old->state()!=QProcess::NotRunning) {
            retiredChildren_.append(QPointer<QProcess>(old));
            connect(old,QOverload<int,QProcess::ExitStatus>::of(&QProcess::finished),
                    old,&QObject::deleteLater);
            old->kill();
        } else old->deleteLater();
        child_=new QProcess(this);
        connectChild();
    }
    void connectChild() {
        child_->setReadChannel(QProcess::StandardOutput);
        connect(child_,&QProcess::readyReadStandardOutput,this,[this] {
            if(!openDrainTimer_.isActive())collect(false);
        });
        connect(child_,&QProcess::readyReadStandardError,this,[this] {collect(true);});
        connect(child_,QOverload<int,QProcess::ExitStatus>::of(&QProcess::finished),
                this,[this](int code,QProcess::ExitStatus why){completed(code,why);});
        connect(child_,&QProcess::errorOccurred,this,[this](QProcess::ProcessError e) {
            if(running_ && e==QProcess::FailedToStart) {
                timeout_.stop();running_=false;
                state("FAILED / native worker could not start");
            }
        });
    }
public:
    explicit F0031NativePanel(const QString &importBinary,
                              const QString &explicitWorker=QString(),
                              QWidget *parent=nullptr) : QWidget(parent) {
        if(!explicitWorker.isEmpty()) binary_=explicitWorker;
        else {
            QString dir=importBinary.isEmpty()?QCoreApplication::applicationDirPath()
                                             :QFileInfo(importBinary).absolutePath();
#ifdef Q_OS_WIN
            binary_=dir+"/boardsi-native-file.exe";
#else
            binary_=dir+"/boardsi-native-file";
#endif
        }
        auto *layout=new QVBoxLayout(this);
        state_=new QLabel("IDLE / Native file not loaded",this);
        state_->setObjectName("f0031NativeState");
        summary_=new QPlainTextEdit(this);
        summary_->setObjectName("f0031NativeSummary");
        summary_->setReadOnly(true);
        summary_->setPlainText("Native .bsi file not loaded. Only structurally verified models are accepted.\n"
                               "Supported Native geometry has bounded Artwork rendering; SI NOT_RUN.");
        layout->addWidget(state_); layout->addWidget(summary_,1);
        artworkLayer_=new QComboBox(this);
        artworkLayer_->setObjectName("f006KiCadLayerFilter");
        artworkScene_=new QGraphicsScene(this);
        artworkView_=new F011NativeArtworkView(artworkScene_,this);
        artworkView_->setObjectName("f006KiCadArtwork");
        artworkView_->setDragMode(QGraphicsView::RubberBandDrag);
        artworkView_->setRenderHint(QPainter::Antialiasing,true);
        artworkLayer_->setVisible(false);
        artworkView_->setVisible(false);
        artworkFit_=new QPushButton("Fit to View",this);
        artworkFit_->setObjectName("f011NativeFit");
        artworkFit_->setVisible(false);
        connect(artworkFit_,&QPushButton::clicked,this,[this]{fitArtwork();});
        layout->addWidget(artworkLayer_);
        layout->addWidget(artworkFit_);
        layout->addWidget(artworkView_,3);
        inspectToggle_=new QPushButton("Native Board Inspector",this);
        inspectToggle_->setCheckable(true);
        inspectToggle_->setObjectName("f012InspectorToggle");
        inspector_=new F012Inspector(binary_,this);
        inspector_->setObjectNavigation([this](const QJsonObject &reference) {
            return navigateNativeObject(reference);
        });
        inspector_->setMemberLayerNavigation([this](const QJsonObject &reference,bool execute) {
            return revealNativeMember(reference,execute);
        });
        inspector_->setNetHighlightCallbacks([this]{return beginNetArtwork();},
            [this](const QJsonArray &rows){return appendNetArtwork(rows);},
            [this](int total){return commitNetArtwork(total);},
            [this]{clearNetArtwork();},[this]{return fitNetArtwork();},
            [this]{return artworkView_->canRestoreBeforeNetFit();},
            [this]{artworkView_->restoreBeforeNetFit();});
        inspector_->setLayerNavigation([this](const QString &identity){return navigateNetLayer(identity);});
        inspector_->setVisible(false);
        layout->addWidget(inspectToggle_);
        layout->addWidget(inspector_,2);
        materialEdit_=new QPushButton("Edit selected dielectric Material / Save As",this);
        materialEdit_->setObjectName("f036MaterialEdit");
        materialEdit_->setEnabled(false);
        materialEdit_->setToolTip("Inspect Materials and select a top-level row. Only a single-layer dielectric with Missing/Assumed Dk and Df is supported.");
        layout->addWidget(materialEdit_);
        connect(materialEdit_,&QPushButton::clicked,this,[this]{editMaterial();});
        thicknessEdit_=new QPushButton("Edit selected dielectric Layer Thickness / Save As",this);
        thicknessEdit_->setObjectName("f037ThicknessEdit");
        thicknessEdit_->setEnabled(false);
        thicknessEdit_->setToolTip("Select a dielectric Layer in a complete Layers page. Downstream Z must be Missing.");
        layout->addWidget(thicknessEdit_);
        connect(thicknessEdit_,&QPushButton::clicked,this,[this]{editThickness();});
        reflowEdit_=new QPushButton("Edit Layer Thickness + Reflow Stackup / Save As",this);
        reflowEdit_->setObjectName("f038StackupReflow");
        reflowEdit_->setEnabled(false);
        reflowEdit_->setToolTip("Select a copper or dielectric Layer in a complete Layers page. Exact downstream Z reflow is previewed and saved to a new .bsi file.");
        layout->addWidget(reflowEdit_);
        connect(reflowEdit_,&QPushButton::clicked,this,[this]{editThicknessReflow();});
        referenceEdit_=new QPushButton("Assign / Remove Reference Net (Save As)",this);
        referenceEdit_->setObjectName("f041ReferenceEdit");
        referenceEdit_->setEnabled(false);
        referenceEdit_->setToolTip("Select a current Net Search row or reference-nets inspector row. Physical reference suitability is unverified.");
        layout->addWidget(referenceEdit_);
        connect(referenceEdit_,&QPushButton::clicked,this,[this]{editReferenceNet();});
        auto *signalBar=new QHBoxLayout;
        signalCapture_=new QPushButton("Capture P / Definition",this);
        signalCapture_->setObjectName("f042SignalCapture");
        signalEdit_=new QPushButton("Signal Definition (Save As)",this);
        signalEdit_->setObjectName("f042SignalEdit");
        signalClear_=new QPushButton("Clear Capture",this);
        signalClear_->setObjectName("f042SignalClear");
        for(auto *button:{signalCapture_,signalEdit_,signalClear_}) {
            button->setEnabled(false);signalBar->addWidget(button);
        }
        layout->addLayout(signalBar);
        signalCaptureStatus_=new QLabel("Signal capture: empty",this);
        signalCaptureStatus_->setTextFormat(Qt::PlainText);
        signalCaptureStatus_->setWordWrap(true);layout->addWidget(signalCaptureStatus_);
        connect(signalCapture_,&QPushButton::clicked,this,[this]{captureSignalSelection();});
        connect(signalEdit_,&QPushButton::clicked,this,[this]{editSignalDefinition();});
        connect(signalClear_,&QPushButton::clicked,this,[this]{clearSignalCapture();});
        auto *portBar=new QHBoxLayout;
        portEdit_=new QPushButton("Manual Port Configuration (Save As)",this);
        portEdit_->setObjectName("f043PortEdit");
        portRemove_=new QPushButton("Remove Port Configuration (Save As)",this);
        portRemove_->setObjectName("f043PortRemove");
        portEdit_->setEnabled(false);portRemove_->setEnabled(false);
        portBar->addWidget(portEdit_);portBar->addWidget(portRemove_);
        layout->addLayout(portBar);
        connect(portEdit_,&QPushButton::clicked,this,[this]{editPortConfiguration();});
        connect(portRemove_,&QPushButton::clicked,this,[this]{removePortConfiguration();});
        frequencyEdit_=new QPushButton("Frequency Sweep (Save As)",this);
        frequencyEdit_->setObjectName("f044FrequencyEdit");
        frequencyEdit_->setEnabled(false);
        frequencyEdit_->setToolTip("Configure fixed Linear or Logarithmic frequency points. This saves settings only; no SI solver is run.");
        layout->addWidget(frequencyEdit_);
        connect(frequencyEdit_,&QPushButton::clicked,this,[this]{editFrequencySweep();});
        frequencyPreview_=new QPushButton("Preview Frequency Grid",this);
        frequencyPreview_->setObjectName("f045FrequencyPreview");
        frequencyPreview_->setEnabled(false);
        frequencyPreview_->setToolTip("Materialize the selected fixed sweep and capture its immutable digest. No Solver is run.");
        layout->addWidget(frequencyPreview_);
        connect(frequencyPreview_,&QPushButton::clicked,this,[this]{previewFrequencyGrid();});
        auto *snapshotBar=new QHBoxLayout;
        snapshotPortButton_=new QPushButton("Use Port for Snapshot",this);
        snapshotPortButton_->setObjectName("f051SnapshotPort");
        snapshotPortButton_->setToolTip("Select a current Port Configuration in the Inspector first.");
        snapshotCapture_=new QPushButton("Capture Run Snapshot",this);
        snapshotCapture_->setObjectName("f051SnapshotCapture");
        snapshotCapture_->setToolTip("Use a Port, then select its saved Frequency Sweep. No Solver is run.");
        preflightButton_=new QPushButton("Check Solver Input",this);
        preflightButton_->setObjectName("f055CheckInput");
        preflightButton_->setToolTip("Use a Port, then select a saved Frequency Sweep. Checks inputs only.");
        connectivityButton_=new QPushButton("Check Connectivity",this);
        connectivityButton_->setObjectName("f058CheckConnectivity");
        connectivityButton_->setToolTip("Check explicit paths for the selected Port and Frequency Sweep.");
        snapshotPortButton_->setEnabled(false);snapshotCapture_->setEnabled(false);
        readinessButton_=new QPushButton("Assess Solver Readiness",this);
        readinessButton_->setObjectName("f065AssessReadiness");
        readinessButton_->setToolTip("Check input, connectivity and physical ports without running the solver.");
        physicalPortButton_=new QPushButton("Check Physical Port",this);
        physicalPortButton_->setObjectName("f061CheckPhysicalPort");
        physicalPortButton_->setToolTip("Check stored contact locations and differential terminal planes.");
        preflightButton_->setEnabled(false);connectivityButton_->setEnabled(false);
        physicalPortButton_->setEnabled(false);readinessButton_->setEnabled(false);
        snapshotBar->addWidget(snapshotPortButton_);snapshotBar->addWidget(snapshotCapture_);
        layout->addLayout(snapshotBar);
        snapshotStatus_=new QLabel("Not Captured / Select a Port Configuration",this);
        snapshotStatus_->setObjectName("f051SnapshotStatus");
        snapshotStatus_->setTextFormat(Qt::PlainText);snapshotStatus_->setWordWrap(true);
        snapshotStatus_->setTextInteractionFlags(Qt::TextSelectableByMouse);
        layout->addWidget(snapshotStatus_);
        auto *checks=new QHBoxLayout;
        checks->addWidget(preflightButton_);checks->addWidget(connectivityButton_);
        layout->addLayout(checks);
        auto *assessmentBar=new QHBoxLayout;
        assessmentBar->addWidget(physicalPortButton_);
        assessmentBar->addWidget(readinessButton_);
        layout->addLayout(assessmentBar);
        auto *analysisBar=new QHBoxLayout;
        structure_=new QComboBox(this);
        structure_->setObjectName("g007Structure");
        structure_->addItem("Stripline","stripline");
        structure_->addItem("Microstrip (top, air)","microstrip-top");
        structure_->addItem("Microstrip (bottom, air)","microstrip-bottom");
        analyze_=new QPushButton("Run Analysis",this);
        analyze_->setObjectName("g007Analyze");
        analyze_->setEnabled(false);
        analyze_->setToolTip("Single-ended lossless coupon only. Select a snapshot port and saved sweep.");
        analysisBar->addWidget(structure_);
        analysisBar->addWidget(analyze_);
        sweepButton_=new QPushButton("Run S-Parameters",this);
        sweepButton_->setObjectName("h006Run");
        sweepButton_->setEnabled(false);
        analysisBar->addWidget(sweepButton_);
        lossyButton_=new QPushButton("Run Lossy…",this);
        lossyButton_->setObjectName("i006Run");
        lossyButton_->setEnabled(false);
        analysisBar->addWidget(lossyButton_);
        connect(lossyButton_,&QPushButton::clicked,this,[this]{
            const auto token=inspector_->frequencySelectionToken();
            const auto source=snapshotSource_;
            const auto port=snapshotPort_;
            const auto structure=structure_->currentData();
            const bool dc=inspector_->selectedFrequencySweepRow().value("include_dc").toBool();
            clearPreflight();
            snapshotAccepted_=false;
            snapshotStatus_->setText("Not captured / Lossy analysis");
            const auto loss=i006::prompt(this,structure.toString()=="stripline",dc);
            if(loss.mode.isEmpty() || token!=inspector_->frequencySelectionToken() ||
               source!=snapshotSource_ || port!=snapshotPort_ || structure!=structure_->currentData())return;
            captureRunSnapshot(SnapshotAction::Sweep,loss);
        });
        exportButton_=new QPushButton("Export .s2p",this);
        exportButton_->setObjectName("h007Export");
        exportButton_->setEnabled(false);
        analysisBar->addWidget(exportButton_);
        connect(exportButton_,&QPushButton::clicked,this,[this] {
            const auto request=sweepRequest_;
            QFileDialog dialog(this,"Export Touchstone",QString(),"Touchstone (*.s2p)");
            dialog.setAcceptMode(QFileDialog::AcceptSave);
            dialog.setDefaultSuffix("s2p");
            if(dialog.exec()!=QDialog::Accepted)return;
            const auto path=dialog.selectedFiles().value(0);
            if(!exportSweep(path,request))
                QMessageBox::warning(this,"Export failed",
                    "Check the current sweep and choose a writable .s2p file.");
        });
        layout->addLayout(analysisBar);
        sweepTable_=h006::makeTable(this);
        layout->addWidget(sweepTable_);
        connect(sweepButton_,&QPushButton::clicked,this,[this]{captureRunSnapshot(SnapshotAction::Sweep);});
        connect(analyze_,&QPushButton::clicked,this,[this]{captureRunSnapshot(SnapshotAction::Solve);});
        connect(structure_,&QComboBox::currentIndexChanged,this,[this]{
            if(snapshotCapturing_ && (operation_=="execute-solver" || !sweepRequest_.isEmpty()))snapshotStale_=true;
            if(snapshotAccepted_ && (operation_=="execute-solver" || !sweepRequest_.isEmpty())) {
                clearPreflight();
                snapshotAccepted_=false;
                snapshotStatus_->setText("Structure changed / Run analysis again");
            }
        });
        preflightReport_=new QPlainTextEdit(this);
        preflightReport_->setObjectName("f055InputReport");
        preflightReport_->setReadOnly(true);
        preflightReport_->setMaximumHeight(150);
        preflightReport_->hide();
        layout->addWidget(preflightReport_);
        connect(preflightButton_,&QPushButton::clicked,this,[this]{captureRunSnapshot(SnapshotAction::Input);});
        connect(readinessButton_,&QPushButton::clicked,this,[this]{captureRunSnapshot(SnapshotAction::Readiness);});
        connect(physicalPortButton_,&QPushButton::clicked,this,[this]{captureRunSnapshot(SnapshotAction::PhysicalPort);});
        connect(connectivityButton_,&QPushButton::clicked,this,[this]{captureRunSnapshot(SnapshotAction::Connectivity);});
        connect(snapshotPortButton_,&QPushButton::clicked,this,[this]{stageSnapshotPort();});
        connect(snapshotCapture_,&QPushButton::clicked,this,[this]{captureRunSnapshot();});
        inspector_->setSnapshotContextChanged([this]{refreshSnapshotContext();});
        connect(inspectToggle_,&QPushButton::toggled,inspector_,&QWidget::setVisible);
        connect(inspectToggle_,&QPushButton::toggled,this,[this](bool visible){
            if(!visible)inspector_->cancelSelection();
            else syncInspectorPicking();
            refreshSnapshotContext();
        });
        connect(artworkLayer_,QOverload<int>::of(&QComboBox::currentIndexChanged),
                this,[this](int index) {
            const QString selected=index<=0 ? QString() : artworkLayer_->itemText(index);
            artworkView_->setAllLayers(selected.isEmpty());
            for(auto *item:artworkScene_->items()) {
                const QString layer=item->data(0).toString();
                const QStringList padLayers=item->data(1).toStringList();
                item->setVisible(selected.isEmpty() || layer==selected ||
                    (layer=="*" &&
                     (padLayers.isEmpty() || padLayers.contains(selected))));
            }
            if(highlightStoredTotal_>=0) {
                inspector_->refreshHighlightStatus(netArtworkSummary());
                publishNetLayerSummary();
            }
            artworkView_->viewport()->update();
            if(!artworkScene_->selectedItems().isEmpty())syncInspectorPicking();
            inspector_->refreshMemberLayerNavigation();
        });
        artworkRetireTimer_.setSingleShot(true);
        artworkRetireTimer_.setTimerType(Qt::PreciseTimer);
        connect(&artworkRetireTimer_,&QTimer::timeout,this,[this] {retireArtworkSlice();});
        openDrainTimer_.setSingleShot(true);
        openDrainTimer_.setTimerType(Qt::PreciseTimer);
        connect(&openDrainTimer_,&QTimer::timeout,this,[this] {
            if(running_ && persistentOpen_ && !cancelled_)collect(false);
        });
        renderTimer_.setSingleShot(true);
        renderTimer_.setTimerType(Qt::PreciseTimer);
        connect(&renderTimer_,&QTimer::timeout,this,[this]{renderNext();});
        timeout_.setSingleShot(true);
        connect(&timeout_,&QTimer::timeout,this,[this] {
            if(running_) stopWithError("BSI_WORKER_TIMEOUT");
        });
        child_=new QProcess(this);
        connectChild();
    }
    ~F0031NativePanel() override {
        inspector_->setSnapshotContextChanged({});
        QObject::disconnect(inspectorPicking_);
        QObject::disconnect(child_,nullptr,this,nullptr);
        if(child_->state()!=QProcess::NotRunning) child_->kill();
    }
#ifdef BOARDSI_RUNTIME_TEST
    void setMaterialTargetForTest(const QString &path) {materialTargetForTest_=path;}
    void setThicknessTargetForTest(const QString &path) {thicknessTargetForTest_=path;}
    void setReflowTargetForTest(const QString &path) {reflowTargetForTest_=path;}
    void setReferenceTargetForTest(const QString &path) {referenceTargetForTest_=path;}
    void setSignalTargetForTest(const QString &path) {signalTargetForTest_=path;}
    void setPortTargetForTest(const QString &path) {portTargetForTest_=path;}
    void setFrequencyTargetForTest(const QString &path) {frequencyTargetForTest_=path;}
    void holdRenderForTest(bool hold) {if(!running_)holdRenderForTest_=hold;}
    qsizetype stagedCountForTest() const {return stagedScene_?renderIndex_:0;}
    qsizetype highlightStagedCountForTest() const {return highlightStaged_.size();}
    qsizetype highlightAcceptedCountForTest() const {return highlightAccepted_.size();}
    qsizetype highlightMatchedCountForTest() const {return highlightMatchedRefs_.size();}
    qint64 workerPidForTest() const {return child_->processId();}
    qint64 workerMsForTest() const {return workerMs_;}
    QJsonObject openSessionReceiptForTest() const {return openReady_;}
    qint64 sceneMsForTest() const {return sceneMs_;}
    bool artworkOverviewActiveForTest() const {return artworkView_->overviewActive();}
    bool artworkHasOverviewForTest() const {return artworkView_->hasOverview();}
    QColor artworkOverviewPixelForTest(const QPointF &point) const {return artworkView_->overviewPixel(point);}
    bool artworkPaintPendingForTest() const {
        return artworkView_->isVisible() && artworkView_->paintCount()==0;
    }
    QJsonObject openSlicesForTest() const {
        return {{"max_drain_ms",maxOpenDrainMs_},{"max_render_slice_ms",maxRenderSliceMs_},
                {"max_publish_ms",maxPublishMs_},{"max_paint_ms",artworkView_->maxPaintMs()},
                {"max_retire_ms",maxRetireMs_},{"paint_count",artworkView_->paintCount()}};
    }
    bool exportForTest(const QString &path,const QString &request) const {
        return exportSweep(path,request);
    }
    QJsonObject sweepReceiptForTest() const {return sweepReceipt_;}
    QJsonObject analysisReceiptForTest() const {return analysisReceipt_;}
    qsizetype streamBytesForTest() const {return streamBytes_;}
    int streamBatchesForTest() const {return streamBatches_;}
    // CI only: drive the *real* QProcess timeout state machine faster.
    void setTimeoutForTest(int milliseconds) {
        if(!running_ && milliseconds>=20 && milliseconds<=60000)
            timeoutMs_=milliseconds;
    }
#endif
    void setChanged(std::function<void()> cb) {onChanged_=std::move(cb);}
    bool busy() const {return running_;}
    bool hasLoaded() const {return !loaded_.isEmpty();}
    bool isReadOnly() const {return readOnly_;}
    QString loadedPath() const {return loaded_;}
    QString status() const {return state_->text();}
    void forget() {
        if(!running_) {
            resetSnapshotContext();
            loaded_.clear();acceptedDigest_.clear();readOnly_=true;
            clearSignalCapture();
            inspector_->setDocument(QString(),QString());
            replaceWithEmptyArtwork();
            artworkLayer_->setVisible(false);
            artworkView_->setVisible(false);
            artworkFit_->setVisible(false);
            summary_->setPlainText("Native .bsi file not loaded.");
            state("IDLE / source import selected");
        }
    }
    bool open(const QString &file) {
        if(running_) return false;
        return begin("open",file,{"open",file});
    }
    bool savePads(const QString &source,const QString &target,const QByteArray &sha) {
        if(running_ || sha.size()!=64) return false;
        return begin("save-pads",target,{"save-pads",source,target,QString::fromLatin1(sha)});
    }
    bool saveOdb(const QString &root,const QString &step,const QString &target,
                 const QByteArray &manifestSha) {
        if(running_ || step.isEmpty() || manifestSha.size()!=64) return false;
        const bool started=begin("save-odb",target,
            {"save-odb",root,step,target,QString::fromLatin1(manifestSha)});
        if(started) expectedSourceManifest_=QString::fromLatin1(manifestSha);
        return started;
    }
    bool saveKiCad(const QString &source,const QString &target,
                   const QByteArray &sourceSha) {
        if(running_ || sourceSha.size()!=64) return false;
        const bool started=begin("save-kicad",target,
            {"save-kicad",source,target,QString::fromLatin1(sourceSha)});
        if(started) expectedSourceManifest_=QString::fromLatin1(sourceSha);
        return started;
    }
    bool saveIpc2581(const QString &source,const QString &target,
                     const QByteArray &sourceSha) {
        if(running_ || sourceSha.size()!=64) return false;
        const bool started=begin("save-ipc2581",target,
            {"save-ipc2581",source,target,QString::fromLatin1(sourceSha)});
        if(started) expectedSourceManifest_=QString::fromLatin1(sourceSha);
        return started;
    }
    bool saveGerberDrill(const QString &gerber,const QString &drill,
                         const QString &target,const QByteArray &gerberSha,
                         const QByteArray &drillSha) {
        if(running_ || gerberSha.size()!=64 || drillSha.size()!=64) return false;
        const bool started=begin("save-gerber-drill",target,
            {"save-gerber-drill",gerber,drill,target,QString::fromLatin1(gerberSha),
             QString::fromLatin1(drillSha)});
        if(started) {
            expectedSourceManifest_=QString::fromLatin1(gerberSha);
            expectedDrillSha_=QString::fromLatin1(drillSha);
        }
        return started;
    }
    void clearSignalCapture() {
        signalCapturedNet_=QJsonObject();signalCapturedDefinition_=QJsonObject();
        signalStageToken_.clear();
        if(signalCaptureStatus_)signalCaptureStatus_->setText("Signal capture: empty");
    }
    void checkSignalCaptureContext() {
        if(signalStageToken_!=inspector_->materialSelectionToken())clearSignalCapture();
    }
    void captureSignalSelection() {
        if(running_ || readOnly_ || loaded_.isEmpty())return;
        checkSignalCaptureContext();
        const auto net=inspector_->selectedReferenceRow();
        const auto definition=inspector_->selectedSignalDefinitionRow();
        if(!net.isEmpty() && !net.value("reference_assigned").toBool()) {
            signalCapturedNet_=net;
        } else if(!definition.isEmpty()) {
            signalCapturedDefinition_=definition;
        } else {
            state("Select a current unassigned Net Search row or Signal Definition row");return;
        }
        signalStageToken_=inspector_->materialSelectionToken();
        signalCaptureStatus_->setText("Captured P: "+
            (signalCapturedNet_.isEmpty()?QString("none"):
             signalCapturedNet_.value("name").toString()+" / "+
             QString::fromUtf8(QJsonDocument(signalCapturedNet_.value("reference").toObject()).toJson(QJsonDocument::Compact)))+
            " | Edit definition: "+(signalCapturedDefinition_.isEmpty()?QString("none"):
             signalCapturedDefinition_.value("definition_id").toString()));
    }
    void editSignalDefinition() {
        if(running_ || readOnly_ || loaded_.isEmpty())return;
        checkSignalCaptureContext();
        const auto net=inspector_->selectedReferenceRow();
        const auto definition=inspector_->selectedSignalDefinitionRow();
        const auto capturedNet=signalCapturedNet_, capturedDefinition=signalCapturedDefinition_;
        const auto path=loaded_,digest=acceptedDigest_;
        const auto token=inspector_->referenceSelectionToken();
        const auto stillCurrent=[&] {
            return !running_ && !readOnly_ && loaded_==path && acceptedDigest_==digest &&
                inspector_->referenceSelectionToken()==token &&
                inspector_->selectedReferenceRow()==net &&
                inspector_->selectedSignalDefinitionRow()==definition &&
                signalCapturedNet_==capturedNet && signalCapturedDefinition_==capturedDefinition;
        };
        QDialog dialog(this);
        dialog.setObjectName("f042SignalDialog");
        dialog.setWindowTitle("Signal Definition / Save As");
        auto *form=new QFormLayout(&dialog);
        auto *mode=new QComboBox(&dialog);mode->setObjectName("f042SignalMode");
        const bool currentNet=!net.isEmpty() && !net.value("reference_assigned").toBool();
        const bool pair=currentNet && !capturedNet.isEmpty() &&
            capturedNet.value("reference")!=net.value("reference");
        if(currentNet) {
            mode->addItem("Add Single-Ended","add-single");
            if(pair)mode->addItem("Add Differential (captured P, current N)","add-pair");
            if(!capturedDefinition.isEmpty()) {
                mode->addItem("Edit captured definition as Single-Ended","edit-single");
                if(pair)mode->addItem("Edit captured definition as Differential","edit-pair");
            }
        } else if(!definition.isEmpty()) {
            if(definition.value("type")=="Differential")mode->addItem("Swap P/N","swap");
            mode->addItem("Remove definition","remove");
        }
        if(mode->count()==0) {
            state("Select a current Net Search or Signal Definition row");return;
        }
        form->addRow("Operation",mode);
        auto *id=new QLineEdit(&dialog);id->setObjectName("f042SignalId");id->setMaxLength(20);
        form->addRow("New definition ID",id);
        auto *selection=new QLabel(&dialog);selection->setTextFormat(Qt::PlainText);
        selection->setWordWrap(true);selection->setMaximumWidth(480);
        selection->setText("Current: "+QString::fromUtf8(QJsonDocument(
            currentNet?net.value("reference").toObject():definition).toJson(QJsonDocument::Compact))+
            "\nCaptured P: "+QString::fromUtf8(QJsonDocument(
            capturedNet.value("reference").toObject()).toJson(QJsonDocument::Compact))+
            "\nCaptured edit ID: "+capturedDefinition.value("definition_id").toString());
        form->addRow(selection);
        auto *note=new QLabel("Explicit definition only. Ports NOT_CONFIGURED; physical SI NOT_RUN. Original file retained.",&dialog);
        note->setWordWrap(true);form->addRow(note);
        auto *buttons=new QDialogButtonBox(QDialogButtonBox::Ok|QDialogButtonBox::Cancel,&dialog);
        connect(buttons,&QDialogButtonBox::accepted,&dialog,&QDialog::accept);
        connect(buttons,&QDialogButtonBox::rejected,&dialog,&QDialog::reject);
        form->addRow(buttons);
        const auto refresh=[&] {
            const auto action=mode->currentData().toString();
            const bool adding=action.startsWith("add-");
            id->setEnabled(adding);
            if(!adding)id->setText(action.startsWith("edit-")?
                capturedDefinition.value("definition_id").toString():definition.value("definition_id").toString());
            else id->clear();
        };
        connect(mode,QOverload<int>::of(&QComboBox::currentIndexChanged),&dialog,[&](int){refresh();});
        refresh();
        if(dialog.exec()!=QDialog::Accepted || !stillCurrent())return;
        bool idOk=false;const auto number=id->text().toULongLong(&idOk);
        if(!idOk || number==0 || QString::number(number)!=id->text()) {
            state("Invalid Signal Definition ID");return;
        }
        const auto choice=mode->currentData().toString();
        const QString action=choice.section('-',0,0);
        QJsonObject request{{"operation",action},{"definition_id",id->text()}};
        if(action=="add" || action=="edit") {
            const bool differential=choice.endsWith("-pair");
            request["type"]=differential?"Differential":"Single";
            request["positive"]=(differential?capturedNet:net).value("reference");
            if(differential)request["negative"]=net.value("reference");
        }
        QString target;
#ifdef BOARDSI_RUNTIME_TEST
        if(!signalTargetForTest_.isEmpty()) {
            target=signalTargetForTest_;signalTargetForTest_.clear();
        } else
#endif
        target=QFileDialog::getSaveFileName(this,"Save Signal Definition as new Native file",QString(),"BoardSI (*.bsi)");
        if(target.isEmpty() || !stillCurrent())return;
        if(!target.endsWith(".bsi"))target+=".bsi";
        if(QFileInfo::exists(target)) {
            state("FAILED / F042 destination must be a new .bsi file");return;
        }
        expectedSignalOperation_=action;expectedSignalId_=id->text();
        begin("save-signal-definition",target,{"save-signal-definition",loaded_,target,acceptedDigest_,
            QString::fromUtf8(QJsonDocument(request).toJson(QJsonDocument::Compact))});
    }
    void previewFrequencyGrid() {
        if(running_ || loaded_.isEmpty())return;
        if(!inspector_ || !inspector_->sourceWatchValid()) {
            state("FAILED / Frequency Grid preview unavailable: source watch invalid");
            return;
        }
        const auto profile=inspector_->selectedFrequencySweepRow();
        if(profile.isEmpty()) {
            state("Select the Frequency Sweep profile in Inspector before previewing");
            return;
        }
        const QString id=profile.value("profile_id").toString();
        const QString revision=profile.value("revision").toString();
        const QString mode=profile.value("mode").toString();
        const int count=profile.value("point_count").toInt(-1);
        if(id.isEmpty() || revision.isEmpty() || count<2 || count>100000 ||
           (mode!="Linear" && mode!="Logarithmic")) {
            state("FAILED / invalid selected Frequency Sweep profile");
            return;
        }
        expectedFrequencyId_=id;
        expectedFrequencyRevision_=revision;
        expectedFrequencySourceWatchGeneration_=inspector_->sourceWatchGeneration();
        expectedFrequencyMode_=mode;
        expectedFrequencyPointCount_=count;
        expectedFrequencyPreviewRow_=profile;
        begin("preview-frequency-grid",loaded_,
            {"preview-frequency-grid",loaded_,acceptedDigest_,id,revision});
    }
    void editFrequencySweep() {
        if(running_ || readOnly_ || loaded_.isEmpty())return;
        const int profileCount=inspector_->frequencySweepProfileCount();
        if(profileCount<0) {state("Inspect Frequency Sweep before configuring it");return;}
        const auto existing=inspector_->selectedFrequencySweepRow();
        if(profileCount>0 && existing.isEmpty()) {
            state("Select the existing Frequency Sweep profile before editing it");return;
        }
        const QString path=loaded_,digest=acceptedDigest_;
        const QString token=inspector_->frequencySelectionToken();
        const auto stillCurrent=[&] {
            return !running_ && !readOnly_ && loaded_==path && acceptedDigest_==digest &&
                inspector_->frequencySelectionToken()==token &&
                inspector_->selectedFrequencySweepRow()==existing;
        };
        QDialog dialog(this);
        dialog.setObjectName("f044FrequencyDialog");
        dialog.setWindowTitle(existing.isEmpty()?"Configure Frequency Sweep / Save As":"Edit Frequency Sweep / Save As");
        auto *form=new QFormLayout(&dialog);
        auto *profileId=new QLineEdit(existing.value("profile_id").toString("1"),&dialog);
        profileId->setObjectName("f044ProfileId");profileId->setReadOnly(true);
        form->addRow("Profile ID",profileId);
        auto *revision=new QLineEdit(existing.value("revision").toString("A"),&dialog);
        revision->setObjectName("f044Revision");revision->setMaxLength(512);
        form->addRow("Revision",revision);
        auto *mode=new QComboBox(&dialog);mode->setObjectName("f044Mode");
        mode->addItem("Linear","Linear");mode->addItem("Logarithmic","Logarithmic");
        const int oldMode=mode->findData(existing.value("mode").toString("Linear"));
        mode->setCurrentIndex(oldMode<0?0:oldMode);form->addRow("Sweep Mode",mode);
        auto *start=new QLineEdit(&dialog);start->setObjectName("f044Start");
        auto *startUnit=new QComboBox(&dialog);startUnit->setObjectName("f044StartUnit");
        auto *stop=new QLineEdit(&dialog);stop->setObjectName("f044Stop");
        auto *stopUnit=new QComboBox(&dialog);stopUnit->setObjectName("f044StopUnit");
        for(auto *unit:{startUnit,stopUnit})unit->addItems({"Hz","kHz","MHz","GHz"});
        auto rationalText=[](const QJsonObject &value) {
            const QString numerator=value.value("numerator").toString();
            const QString denominator=value.value("denominator").toString();
            return denominator=="1"?numerator:numerator+"/"+denominator;
        };
        if(existing.isEmpty()) {
            start->setText("0");startUnit->setCurrentIndex(0);
            stop->setText("30");stopUnit->setCurrentIndex(3);
        } else {
            start->setText(rationalText(existing.value("start_hz").toObject()));
            stop->setText(rationalText(existing.value("stop_hz").toObject()));
            startUnit->setCurrentIndex(0);stopUnit->setCurrentIndex(0);
        }
        auto *startRow=new QWidget(&dialog);auto *startLayout=new QHBoxLayout(startRow);
        startLayout->setContentsMargins(0,0,0,0);startLayout->addWidget(start);startLayout->addWidget(startUnit);
        form->addRow("Start Frequency",startRow);
        auto *stopRow=new QWidget(&dialog);auto *stopLayout=new QHBoxLayout(stopRow);
        stopLayout->setContentsMargins(0,0,0,0);stopLayout->addWidget(stop);stopLayout->addWidget(stopUnit);
        form->addRow("Stop Frequency",stopRow);
        auto *points=new QSpinBox(&dialog);points->setObjectName("f044PointCount");
        points->setRange(2,100000);points->setValue(existing.value("point_count").toInt(31));
        form->addRow("Point Count",points);
        auto *dc=new QComboBox(&dialog);dc->setObjectName("f044IncludeDc");
        dc->addItem("Include DC",true);dc->addItem("Exclude DC",false);
        const int dcIndex=dc->findData(existing.value("include_dc").toBool(true));
        dc->setCurrentIndex(dcIndex<0?0:dcIndex);form->addRow("DC Point",dc);
        auto *note=new QLabel("Linear: endpoint-inclusive uniform spacing; DC is the first point when Start = 0. Logarithmic: positive endpoints; optional DC is a separate point. This profile is saved only; no solver is run.",&dialog);
        note->setWordWrap(true);form->addRow(note);
        auto *buttons=new QDialogButtonBox(QDialogButtonBox::Ok|QDialogButtonBox::Cancel,&dialog);
        connect(buttons,&QDialogButtonBox::accepted,&dialog,&QDialog::accept);
        connect(buttons,&QDialogButtonBox::rejected,&dialog,&QDialog::reject);
        form->addRow(buttons);
        if(dialog.exec()!=QDialog::Accepted || !stillCurrent())return;
        bool profileIdOk=false;
        const auto parsedProfileId=profileId->text().toULongLong(&profileIdOk);
        if(!profileIdOk || parsedProfileId==0 || QString::number(parsedProfileId)!=profileId->text() ||
           revision->text().trimmed().isEmpty() || start->text().trimmed().isEmpty() || stop->text().trimmed().isEmpty()) {
            state("FAILED / invalid Frequency Sweep input");return;
        }
        const QString sweepMode=mode->currentData().toString();
        QJsonObject request{{"operation","set"},{"profile_id",profileId->text()},
            {"revision",revision->text()},{"mode",sweepMode},
            {"start_value",start->text().trimmed()},{"start_unit",startUnit->currentText()},
            {"stop_value",stop->text().trimmed()},{"stop_unit",stopUnit->currentText()},
            {"point_count",points->value()},{"include_dc",dc->currentData().toBool()}};
        QString target;
#ifdef BOARDSI_RUNTIME_TEST
        if(!frequencyTargetForTest_.isEmpty()) {
            target=frequencyTargetForTest_;frequencyTargetForTest_.clear();
        } else
#endif
        target=QFileDialog::getSaveFileName(this,"Save Frequency Sweep as new Native file",QString(),"BoardSI (*.bsi)");
        if(target.isEmpty() || !stillCurrent())return;
        if(!target.endsWith(".bsi"))target+=".bsi";
        if(QFileInfo::exists(target)) {state("FAILED / F044 destination must be a new .bsi file");return;}
        expectedFrequencyOperation_="set";expectedFrequencyId_=profileId->text();
        expectedFrequencyMode_=sweepMode;expectedFrequencyPointCount_=points->value();
        begin("save-frequency-sweep",target,{"save-frequency-sweep",loaded_,target,acceptedDigest_,
            QString::fromUtf8(QJsonDocument(request).toJson(QJsonDocument::Compact))});
    }
    void editPortConfiguration() {
        if(running_ || readOnly_ || loaded_.isEmpty())return;
        const auto existing=inspector_->selectedPortConfigurationRow();
        const auto signal=inspector_->selectedSignalDefinitionRow();
        const bool editing=!existing.isEmpty();
        if(!editing && signal.isEmpty()) {
            state("Select a current Signal Definition row, or an existing Port Configuration row");
            return;
        }
        const QString path=loaded_,digest=acceptedDigest_;
        const QString token=inspector_->portSelectionToken();
        const auto stillCurrent=[&] {
            return !running_ && !readOnly_ && loaded_==path && acceptedDigest_==digest &&
                inspector_->portSelectionToken()==token &&
                inspector_->selectedPortConfigurationRow()==existing &&
                inspector_->selectedSignalDefinitionRow()==signal;
        };
        const QString signalId=editing?existing.value("signal_definition_id").toString():
            signal.value("definition_id").toString();
        const QString type=editing?existing.value("type").toString():
            (signal.value("type").toString()=="Single"?"SingleEnded":"Differential");
        if(signalId.isEmpty() || (type!="SingleEnded" && type!="Differential")) {
            state("FAILED / invalid Signal Definition selection");return;
        }
        const int count=type=="SingleEnded"?2:4;
        QDialog dialog(this);
        dialog.setObjectName("f043PortDialog");
        dialog.setWindowTitle(editing?"Edit Manual Port Configuration / Save As":
                                       "Create Manual Port Configuration / Save As");
        dialog.setMinimumWidth(860);
        auto *form=new QFormLayout(&dialog);
        auto *id=new QLineEdit(&dialog);id->setObjectName("f043PortId");id->setMaxLength(20);
        if(editing)id->setText(existing.value("configuration_id").toString());
        id->setReadOnly(editing);
        form->addRow("Configuration ID",id);
        auto *definition=new QLabel(signalId,&dialog);
        definition->setObjectName("f043SignalDefinitionId");
        form->addRow("Signal Definition ID",definition);
        auto *kind=new QLabel(type,&dialog);
        form->addRow("Port type",kind);
        auto *document=new QLineEdit(&dialog);document->setObjectName("f043PortDocument");
        auto *revision=new QLineEdit(&dialog);revision->setObjectName("f043PortRevision");
        if(editing) {
            document->setText(existing.value("document").toString());
            revision->setText(existing.value("revision").toString());
        }
        form->addRow("Document / provenance",document);
        form->addRow("Revision",revision);
        auto *table=new QTableWidget(count,8,&dialog);
        table->setObjectName("f043PortTable");
        table->setHorizontalHeaderLabels({"Port","Signal Node Index","Reference Node Index",
                                          "Zref (ohm)","Normal X","Normal Y","Direction","Termination"});
        table->verticalHeader()->setVisible(false);
        table->horizontalHeader()->setSectionResizeMode(QHeaderView::ResizeToContents);
        table->horizontalHeader()->setStretchLastSection(true);
        const auto existingPorts=editing?existing.value("ports").toArray():QJsonArray{};
        auto rationalText=[](const QJsonObject &value) {
            const QString numerator=value.value("numerator").toString();
            const QString denominator=value.value("denominator").toString();
            return denominator=="1"?numerator:numerator+"/"+denominator;
        };
        for(int i=0;i<count;++i) {
            auto *number=new QTableWidgetItem(QString::number(i+1));
            number->setFlags(Qt::ItemIsEnabled|Qt::ItemIsSelectable);
            table->setItem(i,0,number);
            const auto old=i<existingPorts.size()?existingPorts.at(i).toObject():QJsonObject{};
            const auto signalRef=old.value("signal_contact").toObject();
            const auto referenceRef=old.value("reference_contact").toObject();
            const auto plane=old.value("terminal_plane_normal").toArray();
            auto addEdit=[&](int column,const QString &objectName,const QString &value) {
                auto *edit=new QLineEdit(&dialog);edit->setObjectName(objectName);edit->setText(value);
                table->setCellWidget(i,column,edit);
            };
            addEdit(1,QString("f043SignalContact_%1").arg(i+1),
                    signalRef.isEmpty()?QString():QString::number(signalRef.value("index").toInt(-1)));
            addEdit(2,QString("f043ReferenceContact_%1").arg(i+1),
                    referenceRef.isEmpty()?QString():QString::number(referenceRef.value("index").toInt(-1)));
            addEdit(3,QString("f043Zref_%1").arg(i+1),
                    rationalText(old.value("zref_ohms").toObject()));
            addEdit(4,QString("f043NormalX_%1").arg(i+1),
                    plane.size()==2?plane.at(0).toString():QString());
            addEdit(5,QString("f043NormalY_%1").arg(i+1),
                    plane.size()==2?plane.at(1).toString():QString());
            auto *direction=new QComboBox(&dialog);direction->setObjectName(QString("f043Direction_%1").arg(i+1));
            direction->addItem("Select...", "");
            direction->addItem("Source", "Source");direction->addItem("Load", "Load");
            const int directionIndex=direction->findData(old.value("direction").toString());
            if(directionIndex>=0)direction->setCurrentIndex(directionIndex);
            table->setCellWidget(i,6,direction);
            auto *termination=new QComboBox(&dialog);termination->setObjectName(QString("f043Termination_%1").arg(i+1));
            termination->addItem("Unspecified", "Unspecified");
            termination->addItem("Open", "Open");termination->addItem("Matched", "Matched");
            const int terminationIndex=termination->findData(old.value("termination").toString());
            if(terminationIndex>=0)termination->setCurrentIndex(terminationIndex);
            table->setCellWidget(i,7,termination);
            table->setRowHeight(i,32);
        }
        table->setMinimumHeight(count*34+34);
        form->addRow(table);
        auto *note=new QLabel(
            "Contact indexes are read from Native Inspector → connectivity-nodes. "
            "Each Reference Contact must belong to an F041-assigned Reference Net. "
            "Normal X/Y define the exact vertical terminal-plane normal in board XY. "
            "Zref is entered explicitly. Saved state remains CONFIGURED_UNVALIDATED; physical SI is NOT_RUN.",
            &dialog);
        note->setWordWrap(true);form->addRow(note);
        auto *buttons=new QDialogButtonBox(QDialogButtonBox::Ok|QDialogButtonBox::Cancel,&dialog);
        connect(buttons,&QDialogButtonBox::accepted,&dialog,&QDialog::accept);
        connect(buttons,&QDialogButtonBox::rejected,&dialog,&QDialog::reject);
        form->addRow(buttons);
        dialog.resize(1000,440);
        if(dialog.exec()!=QDialog::Accepted || !stillCurrent())return;
        if(editing && id->text().trimmed()!=existing.value("configuration_id").toString()) {
            state("FAILED / Configuration ID is immutable during edit");return;
        }
        bool idOk=false;const auto configNumber=id->text().toULongLong(&idOk);
        if(!idOk || configNumber==0 || QString::number(configNumber)!=id->text()) {
            state("FAILED / invalid Port Configuration ID");return;
        }
        if(document->text().trimmed().isEmpty() || revision->text().trimmed().isEmpty()) {
            state("FAILED / document and revision provenance are required");return;
        }
        QJsonArray ports;
        for(int i=0;i<count;++i) {
            auto *signalIndex=qobject_cast<QLineEdit *>(table->cellWidget(i,1));
            auto *referenceIndex=qobject_cast<QLineEdit *>(table->cellWidget(i,2));
            auto *zref=qobject_cast<QLineEdit *>(table->cellWidget(i,3));
            auto *normalX=qobject_cast<QLineEdit *>(table->cellWidget(i,4));
            auto *normalY=qobject_cast<QLineEdit *>(table->cellWidget(i,5));
            auto *direction=qobject_cast<QComboBox *>(table->cellWidget(i,6));
            auto *termination=qobject_cast<QComboBox *>(table->cellWidget(i,7));
            bool signalOk=false,referenceOk=false,xOk=false,yOk=false;
            const auto signalValue=signalIndex?signalIndex->text().toUInt(&signalOk):0;
            const auto referenceValue=referenceIndex?referenceIndex->text().toUInt(&referenceOk):0;
            const auto x=normalX?normalX->text().toLongLong(&xOk):0;
            const auto y=normalY?normalY->text().toLongLong(&yOk):0;
            if(!signalOk || !referenceOk || !xOk || !yOk ||
               QString::number(signalValue)!=signalIndex->text() ||
               QString::number(referenceValue)!=referenceIndex->text() ||
               QString::number(x)!=normalX->text() || QString::number(y)!=normalY->text() ||
               !zref || zref->text().trimmed().isEmpty() ||
               !direction || direction->currentData().toString().isEmpty() || !termination) {
                state(QString("FAILED / incomplete Port %1 fields").arg(i+1));return;
            }
            ports.append(QJsonObject{
                {"number",i+1},{"signal_contact_index",static_cast<qint64>(signalValue)},
                {"reference_contact_index",static_cast<qint64>(referenceValue)},
                {"zref_ohms",zref->text().trimmed()},
                {"normal_x",QString::number(x)},{"normal_y",QString::number(y)},
                {"direction",direction->currentData().toString()},
                {"termination",termination->currentData().toString()}
            });
        }
        const QString operation=editing?"edit":"add";
        const QJsonObject request{
            {"operation",operation},{"configuration_id",id->text()},
            {"signal_definition_id",signalId},{"type",type},
            {"document",document->text().trimmed()},{"revision",revision->text().trimmed()},
            {"ports",ports}
        };
        QString target;
#ifdef BOARDSI_RUNTIME_TEST
        if(!portTargetForTest_.isEmpty()) {
            target=portTargetForTest_;portTargetForTest_.clear();
        } else
#endif
        target=QFileDialog::getSaveFileName(this,"Save Port Configuration as new Native file",QString(),"BoardSI (*.bsi)");
        if(target.isEmpty() || !stillCurrent())return;
        if(!target.endsWith(".bsi"))target+=".bsi";
        if(QFileInfo::exists(target)) {
            state("FAILED / F043 destination must be a new .bsi file");return;
        }
        expectedPortOperation_=operation;expectedPortId_=id->text();
        begin("save-port-configuration",target,{"save-port-configuration",loaded_,target,acceptedDigest_,
            QString::fromUtf8(QJsonDocument(request).toJson(QJsonDocument::Compact))});
    }
    void removePortConfiguration() {
        if(running_ || readOnly_ || loaded_.isEmpty())return;
        const auto row=inspector_->selectedPortConfigurationRow();
        if(row.isEmpty()) {
            state("Select a current Port Configuration row in the Native Inspector");return;
        }
        const QString path=loaded_,digest=acceptedDigest_;
        const QString token=inspector_->portSelectionToken();
        const QString id=row.value("configuration_id").toString();
        const auto stillCurrent=[&] {
            return !running_ && !readOnly_ && loaded_==path && acceptedDigest_==digest &&
                inspector_->portSelectionToken()==token &&
                inspector_->selectedPortConfigurationRow()==row;
        };
        if(QMessageBox::question(this,"Remove Port Configuration",
             "Remove Port Configuration #"+id+" and save a new Native file?")!=QMessageBox::Yes ||
           !stillCurrent())return;
        QString target;
#ifdef BOARDSI_RUNTIME_TEST
        if(!portTargetForTest_.isEmpty()) {
            target=portTargetForTest_;portTargetForTest_.clear();
        } else
#endif
        target=QFileDialog::getSaveFileName(this,"Save Port Configuration removal as new Native file",QString(),"BoardSI (*.bsi)");
        if(target.isEmpty() || !stillCurrent())return;
        if(!target.endsWith(".bsi"))target+=".bsi";
        if(QFileInfo::exists(target)) {
            state("FAILED / F043 destination must be a new .bsi file");return;
        }
        const QJsonObject request{{"operation","remove"},{"configuration_id",id}};
        expectedPortOperation_="remove";expectedPortId_=id;
        begin("save-port-configuration",target,{"save-port-configuration",loaded_,target,acceptedDigest_,
            QString::fromUtf8(QJsonDocument(request).toJson(QJsonDocument::Compact))});
    }
    void editReferenceNet() {
        if(running_ || readOnly_ || loaded_.isEmpty())return;
        const auto row=inspector_->selectedReferenceRow();
        if(row.isEmpty()) {
            state("Select a current Net Search or reference-nets row in the Native Inspector");
            return;
        }
        const auto path=loaded_, digest=acceptedDigest_;
        const auto token=inspector_->referenceSelectionToken();
        const bool remove=row.value("reference_assigned").toBool();
        const QString mode=remove?"remove":"assign";
        const auto stillCurrent=[&] {
            return !running_ && !readOnly_ && loaded_==path && acceptedDigest_==digest &&
                inspector_->referenceSelectionToken()==token && inspector_->selectedReferenceRow()==row;
        };
        QDialog dialog(this);
        dialog.setObjectName("f041ReferenceDialog");
        dialog.setWindowTitle(remove?"Remove Reference Net / Save As":"Assign Reference Net / Save As");
        auto *form=new QFormLayout(&dialog);
        auto *name=new QLabel(row.value("name").toString(),&dialog);
        name->setTextFormat(Qt::PlainText);name->setWordWrap(true);
        form->addRow("Net",name);
        const auto id=row.value("reference").toObject().value("id").toObject();
        auto *identity=new QLabel(QString::fromUtf8(QJsonDocument(id).toJson(QJsonDocument::Compact)),&dialog);
        identity->setTextFormat(Qt::PlainText);identity->setWordWrap(true);
        identity->setMaximumWidth(450);
        form->addRow("Exact Net identity",identity);
        auto *document=new QLineEdit(&dialog), *revision=new QLineEdit(&dialog);
        document->setObjectName("f041ReferenceDocument");revision->setObjectName("f041ReferenceRevision");
        document->setMaxLength(512);revision->setMaxLength(512);
        if(!remove) {
            form->addRow("Assignment document",document);
            form->addRow("Assignment revision",revision);
        } else {document->hide();revision->hide();}
        auto *note=new QLabel("User selection only. Physical reference suitability is NOT_VERIFIED. The original file is retained.",&dialog);
        note->setWordWrap(true);form->addRow(note);
        auto *buttons=new QDialogButtonBox(QDialogButtonBox::Ok|QDialogButtonBox::Cancel,&dialog);
        connect(buttons,&QDialogButtonBox::accepted,&dialog,&QDialog::accept);
        connect(buttons,&QDialogButtonBox::rejected,&dialog,&QDialog::reject);
        form->addRow(buttons);
        if(dialog.exec()!=QDialog::Accepted || !stillCurrent())return;
        QString target;
#ifdef BOARDSI_RUNTIME_TEST
        if(!referenceTargetForTest_.isEmpty()) {
            target=referenceTargetForTest_;referenceTargetForTest_.clear();
        } else
#endif
        target=QFileDialog::getSaveFileName(this,"Save Reference Net change as new Native file",QString(),"BoardSI (*.bsi)");
        if(target.isEmpty() || !stillCurrent())return;
        if(!target.endsWith(".bsi"))target+=".bsi";
        saveSelectedReferenceAs(target,mode,document->text().trimmed(),revision->text().trimmed());
    }
    bool saveSelectedReferenceAs(const QString &target,const QString &mode,
                                 const QString &document,const QString &revision) {
        if(running_ || readOnly_ || loaded_.isEmpty() || target.isEmpty() ||
           (mode!="assign" && mode!="remove"))return false;
        const auto row=inspector_->selectedReferenceRow();
        if(row.isEmpty() || (mode=="assign")==row.value("reference_assigned").toBool())return false;
        if(QFileInfo::exists(target)) {
            state("FAILED / F041 destination must be a new .bsi file");return false;
        }
        if((mode=="assign" && (document.trimmed().isEmpty() || revision.trimmed().isEmpty() ||
                               document.toUtf8().size()>512 || revision.toUtf8().size()>512)) ||
           (mode=="remove" && (!document.isEmpty() || !revision.isEmpty()))) {
            state("Invalid Reference Net assignment provenance");return false;
        }
        expectedReferenceOperation_=mode;
        return begin("save-reference-net",target,{"save-reference-net",loaded_,target,acceptedDigest_,
            QString::fromUtf8(QJsonDocument(row.value("reference").toObject()).toJson(QJsonDocument::Compact)),
            mode,document,revision});
    }
    void editMaterial() {
        if(running_ || readOnly_ || loaded_.isEmpty())return;
        const auto row=inspector_->selectedMaterial();
        if(row.isEmpty()) {
            state("Select a current editable Material row in the Native Inspector");
            return;
        }
        const auto path=loaded_, digest=acceptedDigest_;
        const auto selectionToken=inspector_->materialSelectionToken();
        QDialog dialog(this);
        dialog.setObjectName("f036MaterialDialog");
        dialog.setWindowTitle("Dielectric Material / Save As");
        auto *form=new QFormLayout(&dialog);
        auto *name=new QLabel(row.value("name").toString(),&dialog);
        name->setTextFormat(Qt::PlainText);
        form->addRow("Material",name);
        auto *dk=new QLineEdit(&dialog), *df=new QLineEdit(&dialog);
        auto *document=new QLineEdit(&dialog), *revision=new QLineEdit(&dialog);
        dk->setObjectName("f036Dk");df->setObjectName("f036Df");
        document->setObjectName("f036Document");revision->setObjectName("f036Revision");
        for(auto *edit:{dk,df,document,revision})edit->setMaxLength(512);
        const auto prefill=[](QLineEdit *edit,const QJsonObject &property){
            if(property.value("state")=="ASSUMED" && property.value("value").isDouble())
                edit->setText(QString::number(property.value("value").toDouble(),'g',17));
        };
        prefill(dk,row.value("dk").toObject());prefill(df,row.value("df").toObject());
        form->addRow("Dk (> 0)",dk);form->addRow("Df (>= 0)",df);
        form->addRow("Source document",document);form->addRow("Source revision",revision);
        auto *note=new QLabel("User assumption only; not measured or solver-qualified. Save to a new .bsi file.",&dialog);
        note->setWordWrap(true);form->addRow(note);
        auto *buttons=new QDialogButtonBox(QDialogButtonBox::Ok|QDialogButtonBox::Cancel,&dialog);
        connect(buttons,&QDialogButtonBox::accepted,&dialog,&QDialog::accept);
        connect(buttons,&QDialogButtonBox::rejected,&dialog,&QDialog::reject);
        form->addRow(buttons);
        if(dialog.exec()!=QDialog::Accepted)return;
        if(running_ || loaded_!=path || acceptedDigest_!=digest ||
           inspector_->materialSelectionToken()!=selectionToken || inspector_->selectedMaterial()!=row)return;
        QString target;
#ifdef BOARDSI_RUNTIME_TEST
        if(!materialTargetForTest_.isEmpty()) {
            target=materialTargetForTest_;materialTargetForTest_.clear();
        } else
#endif
        target=QFileDialog::getSaveFileName(this,"Save edited Material as new Native file",QString(),"BoardSI (*.bsi)");
        if(target.isEmpty())return;
        if(!target.endsWith(".bsi"))target+=".bsi";
        if(running_ || loaded_!=path || acceptedDigest_!=digest ||
           inspector_->materialSelectionToken()!=selectionToken || inspector_->selectedMaterial()!=row)return;
        saveSelectedMaterialAs(target,dk->text().trimmed(),df->text().trimmed(),
                               document->text().trimmed(),revision->text().trimmed());
    }
    bool saveSelectedMaterialAs(const QString &target,const QString &dk,const QString &df,
                                const QString &document,const QString &revision) {
        if(running_ || readOnly_ || loaded_.isEmpty() || target.isEmpty())return false;
        const auto row=inspector_->selectedMaterial();
        if(row.isEmpty())return false;
        if(QFileInfo::exists(target)) {
            state("FAILED / F036 destination must be a new .bsi file");return false;
        }
        const auto id=row.value("meta").toObject().value("id").toObject();
        return begin("save-material",target,{"save-material",loaded_,target,acceptedDigest_,
            QString::fromUtf8(QJsonDocument(id).toJson(QJsonDocument::Compact)),
            dk,df,document,revision});
    }
    void editThickness() {
        if(running_ || readOnly_ || loaded_.isEmpty())return;
        const auto row=inspector_->selectedDielectricLayer();
        if(row.isEmpty()) {
            state("Select an editable copper or dielectric Layer in a complete Layers page; downstream Z must be Missing");
            return;
        }
        const auto path=loaded_, digest=acceptedDigest_;
        const auto selectionToken=inspector_->materialSelectionToken();
        const auto stillCurrent=[&]{
            return !running_ && !readOnly_ && loaded_==path && acceptedDigest_==digest &&
                inspector_->materialSelectionToken()==selectionToken &&
                inspector_->selectedDielectricLayer()==row;
        };
        QDialog dialog(this);
        dialog.setObjectName("f037ThicknessDialog");
        dialog.setWindowTitle("Dielectric Layer Thickness / Save As");
        auto *form=new QFormLayout(&dialog);
        const auto addLabel=[&](const QString &label,const QString &value){
            auto *display=new QLabel(value,&dialog);
            display->setTextFormat(Qt::PlainText);
            form->addRow(label,display);
        };
        const auto describe=[](const QJsonObject &property){
            const auto value=property.value("value").toObject();
            const auto status=property.value("state").toString();
            return status=="MISSING"?status:status+" / "+value.value("numerator").toString()+
                "/"+value.value("denominator").toString()+" m";
        };
        addLabel("Layer",row.value("name").toString());
        addLabel("Layer order",QString::number(row.value("order").toDouble(),'f',0));
        addLabel("Kind",row.value("kind").toString());
        addLabel("Current thickness",describe(row.value("thickness_m").toObject()));
        addLabel("Upper-face Z",describe(row.value("z_m").toObject()));
        auto *thickness=new QLineEdit(&dialog);
        auto *document=new QLineEdit(&dialog);
        auto *revision=new QLineEdit(&dialog);
        thickness->setObjectName("f037ThicknessMm");
        document->setObjectName("f037Document");revision->setObjectName("f037Revision");
        form->addRow("New thickness (mm)",thickness);
        form->addRow("Source document",document);form->addRow("Source revision",revision);
        auto *note=new QLabel("ASSUMED only. No downstream Z reflow or SI qualification. Save to a new .bsi file.",&dialog);
        note->setWordWrap(true);form->addRow(note);
        auto *buttons=new QDialogButtonBox(QDialogButtonBox::Ok|QDialogButtonBox::Cancel,&dialog);
        const auto valid=[&]{
            const auto input=thickness->text();
            return input.size()<=30 &&
                QRegularExpression("^[0-9]+(\\.[0-9]+)?$").match(input).hasMatch() &&
                QRegularExpression("[1-9]").match(input).hasMatch() &&
                !document->text().trimmed().isEmpty() && !revision->text().trimmed().isEmpty() &&
                document->text().trimmed().toUtf8().size()<=512 &&
                revision->text().trimmed().toUtf8().size()<=512;
        };
        const auto refresh=[&]{buttons->button(QDialogButtonBox::Ok)->setEnabled(valid());};
        for(auto *field:{thickness,document,revision})
            connect(field,&QLineEdit::textChanged,&dialog,refresh);
        refresh();
        connect(buttons,&QDialogButtonBox::accepted,&dialog,[&]{if(valid())dialog.accept();});
        connect(buttons,&QDialogButtonBox::rejected,&dialog,&QDialog::reject);
        form->addRow(buttons);
        if(dialog.exec()!=QDialog::Accepted || !valid() || !stillCurrent())return;
        QString target;
#ifdef BOARDSI_RUNTIME_TEST
        if(!thicknessTargetForTest_.isEmpty()) {
            target=thicknessTargetForTest_;thicknessTargetForTest_.clear();
        } else
#endif
        target=QFileDialog::getSaveFileName(this,"Save edited thickness as new Native file",QString(),"BoardSI (*.bsi)");
        if(target.isEmpty())return;
        if(!target.endsWith(".bsi",Qt::CaseInsensitive))target+=".bsi";
        if(!stillCurrent())return;
        if(QFileInfo::exists(target) || QFileInfo(target).isSymLink()) {
            state("FAILED / F037 destination must be a new .bsi file");return;
        }
        const auto id=row.value("meta").toObject().value("id").toObject();
        begin("save-layer-thickness",target,{"save-layer-thickness",path,target,digest,
            QString::fromUtf8(QJsonDocument(id).toJson(QJsonDocument::Compact)),
            thickness->text(),document->text().trimmed(),revision->text().trimmed()});
    }
    void editThicknessReflow() {
        if(running_ || readOnly_ || loaded_.isEmpty())return;
        const auto copperRow=inspector_->selectedCopperLayerForReflow();
        const bool copper=!copperRow.isEmpty();
        const auto row=copper?copperRow:inspector_->selectedDielectricLayerForReflow();
        if(row.isEmpty()) {
            state("Select an editable copper or dielectric Layer in a complete Layers page; its Z must be known and downstream thicknesses complete");
            return;
        }
        const auto path=loaded_, digest=acceptedDigest_;
        const auto selectionToken=inspector_->materialSelectionToken();
        const auto stillCurrent=[&]{
            return !running_ && !readOnly_ && loaded_==path && acceptedDigest_==digest &&
                inspector_->materialSelectionToken()==selectionToken &&
                (copper?inspector_->selectedCopperLayerForReflow():inspector_->selectedDielectricLayerForReflow())==row;
        };
        QDialog dialog(this);
        dialog.setObjectName("f038StackupReflowDialog");
        dialog.setWindowTitle(copper?"Copper Thickness + Exact Stackup Z Reflow / Save As":"Dielectric Thickness + Exact Stackup Z Reflow / Save As");
        auto *form=new QFormLayout(&dialog);
        const auto describe=[](const QJsonObject &property){
            const auto value=property.value("value").toObject();
            const auto status=property.value("state").toString();
            return status=="MISSING"?status:status+" / "+
                value.value("numerator").toString()+"/"+
                value.value("denominator").toString()+" m";
        };
        auto *layerName=new QLabel(row.value("name").toString(),&dialog);
        layerName->setTextFormat(Qt::PlainText);
        form->addRow("Selected Layer",layerName);
        form->addRow("Layer order",new QLabel(QString::number(row.value("order").toDouble(),'f',0),&dialog));
        form->addRow("Current upper-face Z",new QLabel(describe(row.value("z_m").toObject()),&dialog));
        form->addRow("Current thickness",new QLabel(describe(row.value("thickness_m").toObject()),&dialog));
        auto *thickness=new QLineEdit(&dialog);
        auto *document=new QLineEdit(&dialog);
        auto *revision=new QLineEdit(&dialog);
        thickness->setObjectName("f038ThicknessMm");
        document->setObjectName("f038Document");
        revision->setObjectName("f038Revision");
        thickness->setMaxLength(30);
        document->setMaxLength(512);
        revision->setMaxLength(512);
        form->addRow("New thickness (mm)",thickness);
        form->addRow("Source document",document);
        form->addRow("Source revision",revision);
        auto *note=new QLabel("Preview uses exact Rational arithmetic. Missing/Assumed downstream Z is reconstructed; Confirmed downstream Z is retained only when exactly equal, otherwise the operation is rejected. Save As never overwrites the source.",&dialog);
        note->setWordWrap(true);
        form->addRow(note);
        auto *previewButton=new QPushButton("Preview exact Z reflow",&dialog);
        previewButton->setObjectName("f038Preview");
        form->addRow(previewButton);
        auto *previewText=new QPlainTextEdit(&dialog);
        previewText->setObjectName("f038PreviewResult");
        previewText->setReadOnly(true);
        previewText->setMinimumHeight(130);
        previewText->setPlaceholderText("Enter the new thickness and source, then select Preview.");
        form->addRow("Stackup preview",previewText);
        auto *buttons=new QDialogButtonBox(QDialogButtonBox::Ok|QDialogButtonBox::Cancel,&dialog);
        buttons->button(QDialogButtonBox::Ok)->setEnabled(false);
        connect(buttons,&QDialogButtonBox::rejected,&dialog,&QDialog::reject);
        form->addRow(buttons);
        const auto valid=[&]{
            const auto input=thickness->text();
            return input.size()<=30 &&
                QRegularExpression("^[0-9]+(\\.[0-9]+)?$").match(input).hasMatch() &&
                QRegularExpression("[1-9]").match(input).hasMatch() &&
                !document->text().trimmed().isEmpty() && !revision->text().trimmed().isEmpty() &&
                document->text().trimmed().toUtf8().size()<=512 &&
                revision->text().trimmed().toUtf8().size()<=512;
        };
        bool previewValid=false;
        quint64 previewRevisionToken=0;
        const auto invalidatePreview=[&]{
            ++previewRevisionToken;
            previewValid=false;
            previewText->clear();
            buttons->button(QDialogButtonBox::Ok)->setEnabled(false);
        };
        for(auto *field:{thickness,document,revision})
            connect(field,&QLineEdit::textChanged,&dialog,invalidatePreview);
        const auto runPreview=[&]()->bool {
            if(!valid() || !stillCurrent())return false;
            const auto id=row.value("meta").toObject().value("id").toObject();
            const QString identity=QString::fromUtf8(QJsonDocument(id).toJson(QJsonDocument::Compact));
            const QString previewThickness=thickness->text();
            const QString previewDocument=document->text().trimmed();
            const QString previewRevision=revision->text().trimmed();
            const auto requestToken=previewRevisionToken;
            QProcess previewProcess;
            previewProcess.setProcessChannelMode(QProcess::SeparateChannels);
            auto previewEnvironment=QProcessEnvironment::systemEnvironment();
            previewEnvironment.remove("BOARDSI_ARTWORK_REQUEST");
            previewProcess.setProcessEnvironment(previewEnvironment);
            previewProcess.start(binary_,QStringList{
                copper?"preview-copper-thickness-reflow":"preview-layer-thickness-reflow",path,digest,identity,
                previewThickness,previewDocument,previewRevision});
            if(!previewProcess.waitForStarted(5000)) {
                previewText->setPlainText("Preview failed to start: "+previewProcess.errorString());
                return false;
            }
            QEventLoop loop;
            QTimer timer;
            timer.setSingleShot(true);
            connect(&previewProcess,QOverload<int,QProcess::ExitStatus>::of(&QProcess::finished),
                    &loop,&QEventLoop::quit);
            connect(&previewProcess,&QProcess::errorOccurred,&loop,[&](QProcess::ProcessError error){
                if(error==QProcess::FailedToStart)loop.quit();
            });
            connect(&timer,&QTimer::timeout,&loop,&QEventLoop::quit);
            timer.start(30000);
            if(previewProcess.state()!=QProcess::NotRunning)loop.exec();
            timer.stop();
            if(previewProcess.state()!=QProcess::NotRunning) {
                previewProcess.kill();
                previewProcess.waitForFinished(3000);
                previewText->setPlainText("Preview failed: Worker timeout.");
                return false;
            }
            const auto stdoutBytes=previewProcess.readAllStandardOutput();
            const auto stderrText=QString::fromUtf8(previewProcess.readAllStandardError());
            if(previewProcess.exitStatus()!=QProcess::NormalExit || previewProcess.exitCode()!=0) {
                previewText->setPlainText("Preview rejected: "+stderrText.trimmed());
                return false;
            }
            QJsonParseError parseError;
            const auto parsed=QJsonDocument::fromJson(stdoutBytes,&parseError);
            if(parseError.error!=QJsonParseError::NoError || !parsed.isObject()) {
                previewText->setPlainText("Preview rejected: invalid Worker receipt.");
                return false;
            }
            const auto result=parsed.object();
            const auto layers=result.value("layers").toArray();
            if(requestToken!=previewRevisionToken || thickness->text()!=previewThickness ||
               document->text().trimmed()!=previewDocument ||
               revision->text().trimmed()!=previewRevision) {
                previewText->setPlainText("Preview rejected: inputs changed while the Worker was running.");
                return false;
            }
            const QString expectedSchema=copper?"BSI_F039_COPPER_REFLOW_PREVIEW_V1":"BSI_F038_STACKUP_REFLOW_PREVIEW_V1";
            if(result.value("schema")!=expectedSchema ||
               result.value("source_sha256").toString()!=digest ||
               layers.size()!=inspector_->completeLayerCountForReflow() ||
               !result.value("total_thickness").isObject() || !stillCurrent()) {
                previewText->setPlainText("Preview rejected: stale or incomplete Stackup receipt.");
                return false;
            }
            QStringList lines;
            lines<<"Layer | Order | Upper-face Z before -> after | Action";
            for(const auto &entry:layers) {
                const auto item=entry.toObject();
                lines<<QString("%1 | %2 | %3 -> %4 | %5")
                    .arg(item.value("name").toString())
                    .arg(item.value("order").toInt())
                    .arg(describe(item.value("old_z").toObject()))
                    .arg(describe(item.value("new_z").toObject()))
                    .arg(item.value("action").toString());
                lines<<QString("  %1 | Thickness %2 -> %3")
                    .arg(item.value("kind").toString())
                    .arg(describe(item.value("old_thickness").toObject()))
                    .arg(describe(item.value("new_thickness").toObject()));
            }
            const auto total=result.value("total_thickness").toObject();
            lines<<QString("Total Stackup thickness: %1/%2 m")
                .arg(total.value("numerator").toString())
                .arg(total.value("denominator").toString());
            {
                const auto summary=result.value(copper?"copper_edit":"dielectric_edit").toObject();
                if(summary.value("selected_id").toObject()!=id ||
                   !summary.contains("old_total_thickness") || !summary.contains("thickness_delta")) {
                    previewText->setPlainText("Preview rejected: wrong or incomplete Layer receipt.");
                    return false;
                }
                const auto exact=[](const QJsonValue &v,const QString &state){
                    if(v.isNull())return state;
                    const auto r=v.toObject();
                    return r.value("numerator").toString()+"/"+r.value("denominator").toString()+" m";
                };
                lines<<("Previous total: "+exact(summary.value("old_total_thickness"),summary.value("old_total_state").toString()));
                lines<<("Thickness delta: "+exact(summary.value("thickness_delta"),summary.value("thickness_delta_state").toString()));
            }
            previewText->setPlainText(lines.join("\n"));
            previewValid=true;
            buttons->button(QDialogButtonBox::Ok)->setEnabled(true);
            return true;
        };
        connect(previewButton,&QPushButton::clicked,&dialog,[&]{
            previewButton->setEnabled(false);
            invalidatePreview();
            runPreview();
            previewButton->setEnabled(true);
        });
        connect(buttons,&QDialogButtonBox::accepted,&dialog,[&]{
            if(valid() && previewValid && stillCurrent())dialog.accept();
        });
        if(dialog.exec()!=QDialog::Accepted || !valid() || !previewValid || !stillCurrent())return;
        QString target;
#ifdef BOARDSI_RUNTIME_TEST
        if(!reflowTargetForTest_.isEmpty()) {
            target=reflowTargetForTest_;reflowTargetForTest_.clear();
        } else
#endif
        target=QFileDialog::getSaveFileName(this,"Save reflowed Stackup as new Native file",QString(),"BoardSI (*.bsi)");
        if(target.isEmpty())return;
        if(!target.endsWith(".bsi",Qt::CaseInsensitive))target+=".bsi";
        if(!stillCurrent())return;
        if(QFileInfo::exists(target) || QFileInfo(target).isSymLink()) {
            state("FAILED / F038 destination must be a new .bsi file");return;
        }
        const auto id=row.value("meta").toObject().value("id").toObject();
        const QString operation=copper?"save-copper-thickness-reflow":"save-layer-thickness-reflow";
        begin(operation,target,{operation,path,target,digest,
            QString::fromUtf8(QJsonDocument(id).toJson(QJsonDocument::Compact)),
            thickness->text(),document->text().trimmed(),revision->text().trimmed()});
    }
    bool saveNative(const QString &target) {
        if(running_ || loaded_.isEmpty() || readOnly_) return false;
        return begin("save-loaded",target,{"save-loaded",loaded_,target,acceptedDigest_});
    }
    void cancel() {
        if(!running_) return;
        cancelled_=true;
        openDrainTimer_.stop();
        timeout_.stop();
        if(launchPending_) {
            launchPending_=false;++launchGeneration_;running_=false;
            state("CANCELLED / Native worker launch");
        } else if(stagedScene_) {
            discardRender();running_=false;
            state("CANCELLED / artwork not published; re-open target to verify");
        } else {
            child_->kill();
        }
    }
};

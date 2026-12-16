// F_013 persistent read-only inspector; no source CAD access or electrical claims.
#pragma once
#include <QComboBox>
#include <QElapsedTimer>
#include "f019_trace.h"
#include <QTextCursor>
#include <QFileSystemWatcher>
#include <QHBoxLayout>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLabel>
#include <QList>
#include <QSizePolicy>
#include <QFontMetrics>
#include <limits>
#include <cmath>
#include <QSet>
#include <QLineEdit>
#include <functional>
#include <utility>
#include <QPlainTextEdit>
#include <QProcess>
#include <QProcessEnvironment>
#include <QPushButton>
#include <QTimer>
#include <QTabWidget>
#include <QSpinBox>
#include <QSignalBlocker>
#include <QTreeWidget>
#include <QUuid>
#include <QVariant>
#include <QVBoxLayout>
#include <QWidget>
#if defined(BOARDSI_RUNTIME_TEST) && defined(Q_OS_WIN) && defined(Q_PROCESSOR_X86_64)
#include <QtCore/qt_windows.h>
#include <QCoreApplication>
#include <QCryptographicHash>
#endif

class F012Inspector final : public QWidget {
    QProcess *worker_=nullptr;
    QFileSystemWatcher watcher_;
    bool changed_=false;
    quint64 sourceWatchGeneration_=0;
    QTimer timeout_, publicationTimer_;
    bool publishing_=false;
    QJsonArray publicationRows_;
    QString publicationText_,publicationStatus_;
    qsizetype publicationRow_=0,publicationChar_=0;
    qint64 maxPublicationSliceMs_=0, publicationPrepareMs_=0;
    int publicationSlices_=0;
#ifdef BOARDSI_RUNTIME_TEST
    // F032: opt-in, bounded, request-local trace; absent in product builds.
    bool f032Active_=false, f032Overflow_=false;
    QElapsedTimer f032Clock_;
    QJsonArray f032Events_;
    QJsonObject f032Identity_;
#if defined(Q_OS_WIN) && defined(Q_PROCESSOR_X86_64)
    // Fixed first-observation boundaries, only armed by the F032 target ask.
    qint64 f034Ticks_[6]={};
    qint64 f034Frequency_=0;
    QString f034ResponseDigest_;
    void f034Mark(int index) {
        if(!f032Active_ || f034Ticks_[index]!=0)return;
        LARGE_INTEGER value{};
        f034Ticks_[index]=QueryPerformanceCounter(&value)?value.QuadPart:0;
    }
#endif
    void f032Mark(const char *name) {
        if(!f032Active_)return;
        if(f032Events_.size()>=4096){f032Overflow_=true;return;}
        f032Events_.append(QJsonObject{{"event",QString::fromLatin1(name)},{"ms",f032Clock_.elapsed()}});
    }
    bool holdPublicationForTest_=false;
    std::function<void()> afterHighlightBatchForTest_;
    int cancelledHighlightFaultForTest_=0;
    int highlightFramesForTest_=0, highlightCommitsForTest_=0;
#endif
    QString binary_, path_, digest_, request_, category_, session_, document_, generation_;
    bool ready_=false, stopping_=false, restartForFault_=false;
    qsizetype lastBytes_=0;
    QByteArray output_;
    QJsonObject selection_, pendingSelection_;
    bool completing_=false;
    QComboBox *categoryBox_;
    QLineEdit *netSearchText_;
    QComboBox *netSearchMode_;
    QPushButton *netSearch_, *netClear_;
    QLabel *navigationStatus_;
    QString activeSearchText_, activeSearchMode_, pendingSearchText_, pendingSearchMode_;
    // Sticky per-request invalidation: equality after ABA cannot revive a page.
    bool searchRequestEdited_=false;
    std::function<QString(const QJsonObject &)> navigateObject_;
    std::function<QString(const QJsonObject &,bool)> revealMember_;
    QPushButton *showMemberLayer_;
    QJsonArray publishedMemberRefs_;
    QPushButton *backToSearch_;
    struct SearchReturn {
        QString path, digest, document, session, generation, text, mode;
        int offset=-1;
        QJsonObject reference;
        QList<int> trail;
        int total=-1;
    } searchReturn_;
    QJsonObject returningNet_;
    QPushButton *backToMembers_;
    struct MemberReturn {
        QString path, digest, document, session, generation, category;
        int parent=-1, offset=-1, total=-1;
        QJsonObject reference;
        SearchReturn search;
    } memberReturn_;
    bool returningMember_=false, memberDetailAccepted_=false;
#ifdef BOARDSI_RUNTIME_TEST
    int memberReturnFault_=0;
    int memberPageFault_=0;
    int searchPageFault_=0;
    bool cancelledMemberTotalFaultForTest_=false;
    int memberReceiptsForTest_=0, memberPublicationsForTest_=0, searchDispatchesForTest_=0;
    QJsonObject cancelledMemberReceiptForTest_;
    bool cancelledSearchTotalFaultForTest_=false;
    int searchReceiptsForTest_=0, searchPublicationsForTest_=0;
    QJsonObject cancelledSearchReceiptForTest_;
#endif
    QString publishedCategory_;
    quint64 referenceSelectionRevision_=0;
    void clearMemberReturn() {
        memberReturn_=MemberReturn{};
        returningMember_=false;memberDetailAccepted_=false;
#ifdef BOARDSI_RUNTIME_TEST
        memberReturnFault_=0;
#endif
    }
    void clearSearchReturn() {
        searchReturn_=SearchReturn{};
        returningNet_=QJsonObject();
        clearMemberReturn();
    }
    bool memberSessionMatches() const {
        return memberReturn_.parent>=0 && memberReturn_.offset>=0 &&
            !memberReturn_.reference.isEmpty() && ready_ && !changed_ && !suspended_ &&
            !stopping_ && worker_ && worker_->state()==QProcess::Running &&
            path_==memberReturn_.path && digest_==memberReturn_.digest &&
            document_==memberReturn_.document && session_==memberReturn_.session &&
            generation_==memberReturn_.generation;
    }
    bool canReturnToMembers() const {
        return memberSessionMatches() && memberDetailAccepted_ && !returningMember_ &&
            !completing_ && !publishing_ && pendingSelection_.isEmpty() &&
            pendingSearchText_.isEmpty() && category_==publishedCategory_ &&
            categoryBox_->currentData()==memberReturn_.reference.value("category").toString() &&
            category_==memberReturn_.reference.value("category").toString() &&
            selection_==memberReturn_.reference && fields_->topLevelItemCount()==1;
    }
    void returnToMembers() {
        if(!canReturnToMembers()) {controls();return;}
        returningMember_=true;memberDetailAccepted_=false;
        expectedMemberTotal_=memberReturn_.total;
        const QSignalBlocker categoryBlock(categoryBox_), parentBlock(parentIndex_), offsetBlock(startIndex_);
        categoryBox_->setCurrentIndex(categoryBox_->findData("net-members:"));
        parentIndex_->setValue(memberReturn_.parent);
        startIndex_->setValue(memberReturn_.offset);
        startPage(memberReturn_.offset);
    }
    void inspectMember(QTreeWidgetItem *item) {
        if(!item || !ready_ || changed_ || suspended_ || stopping_ || completing_ || publishing_ ||
           !worker_ || worker_->state()!=QProcess::Running || !pendingSelection_.isEmpty() ||
           !pendingSearchText_.isEmpty() || categoryBox_->currentData()!="net-members:" ||
           category_!=publishedCategory_ || category_!="net-members:"+QString::number(parentIndex_->value()))return;
        const int row=fields_->indexOfTopLevelItem(item);
        const auto ref=item->data(0,Qt::UserRole).value<QJsonObject>();
        const QStringList categories={"traces","arcs","areas","pads","vias","pins"};
        const QStringList kinds={"Trace","Arc","Area","Pad","Via","Pin"};
        const int kind=categories.indexOf(ref.value("category").toString());
        const int index=ref.value("index").toInt(-1);
        const auto id=ref.value("id").toObject();
        if(row<0 || row>=publishedMemberRefs_.size() || ref!=publishedMemberRefs_.at(row).toObject() ||
           kind<0 || index<0 || id.isEmpty() || id.value("kind")!=kinds.at(kind))return;
        const int box=categoryBox_->findData(categories.at(kind));
        if(box<0)return;
        const auto search=canReturnToSearch()?searchReturn_:SearchReturn{};
        const MemberReturn context{path_,digest_,document_,session_,generation_,category_,
                                   parentIndex_->value(),offset_,memberPageTotal_,ref,search};
        clearSearchReturn();
        const auto message=navigateObject_?navigateObject_(ref):QString("NOT_RENDERED / no Artwork navigation");
        memberReturn_=context;
        if(!memberSessionMatches()) {clearMemberReturn();controls();return;}
        const QSignalBlocker categoryBlock(categoryBox_), offsetBlock(startIndex_);
        categoryBox_->setCurrentIndex(box);
        startIndex_->setValue(0);
        startPage(index,ref);
        navigationStatus_->setText(message);
    }
    bool canReturnToSearch() const {
        return searchReturn_.offset>=0 && !searchReturn_.reference.isEmpty() &&
            ready_ && !changed_ && !suspended_ && !stopping_ && !completing_ && !publishing_ &&
            worker_ && worker_->state()==QProcess::Running &&
            pendingSelection_.isEmpty() && pendingSearchText_.isEmpty() &&
            !path_.isEmpty() && path_==searchReturn_.path && digest_==searchReturn_.digest &&
            document_==searchReturn_.document && session_==searchReturn_.session &&
            generation_==searchReturn_.generation &&
            categoryBox_->currentData()=="net-members:" &&
            category_=="net-members:"+QString::number(parentIndex_->value()) &&
            category_==publishedCategory_ &&
            parentIndex_->value()==searchReturn_.reference.value("index").toInt(-1);
    }
    void returnToSearch() {
        if(!canReturnToSearch()) {controls();return;}
        const auto context=searchReturn_;
        resetSearchPagination();resetMemberPagination();
        clearSearchReturn();
        returningNet_=context.reference;
        activeSearchText_=context.text;activeSearchMode_=context.mode;
        searchPageTrail_=context.trail;expectedSearchTotal_=context.total;
        const QSignalBlocker categoryBlock(categoryBox_), offsetBlock(startIndex_);
        netSearchText_->setText(context.text);
        netSearchMode_->setCurrentIndex(netSearchMode_->findData(context.mode));
        categoryBox_->setCurrentIndex(categoryBox_->findData("net-search"));
        startIndex_->setMaximum(std::numeric_limits<int>::max());
        startIndex_->setValue(context.offset);
        startPage(context.offset);
    }
    QJsonObject selectedMemberReference() const {
        if(!ready_ || changed_ || suspended_ || stopping_ || completing_ || publishing_ ||
           path_.isEmpty() || !worker_ || worker_->state()!=QProcess::Running ||
           !pendingSelection_.isEmpty() || !pendingSearchText_.isEmpty() ||
           categoryBox_->currentData()!="net-members:" ||
           category_!="net-members:"+QString::number(parentIndex_->value()))return {};
        auto *item=fields_->currentItem();
        if(!item)return {};
        const int row=fields_->indexOfTopLevelItem(item);
        if(row<0 || row>=publishedMemberRefs_.size())return {};
        const auto ref=item->data(0,Qt::UserRole).value<QJsonObject>();
        return ref==publishedMemberRefs_.at(row).toObject() &&
            ref.value("id").isObject() && ref.value("index").toInt(-1)>=0 ? ref : QJsonObject();
    }
    void refreshMemberNavigation() {
        const auto ref=selectedMemberReference();
        const auto reason=ref.isEmpty() || !revealMember_
            ? QString("Select a current stored Net Member")
            : revealMember_(ref,false);
        showMemberLayer_->setEnabled(reason.isEmpty());
        showMemberLayer_->setToolTip(reason.isEmpty()
            ? QString("Show the exact hidden single-layer member and center its Artwork") : reason);
    }
    QPushButton *highlight_, *fitNet_, *restoreNetView_, *clearHighlight_;
    QLabel *highlightStatus_;
    QTreeWidget *layerSummary_;
    QPushButton *showLayer_, *showAllLayers_;
    bool layerSummaryValid_=false;
    std::function<bool(const QString &)> applyLayer_;
    bool layerNavigationReady() const {
        return layerSummaryValid_ && applyLayer_ && highlightCommitted_ &&
            !committedHighlight_.isEmpty() && selectedNet()==committedHighlight_ &&
            !path_.isEmpty() && !changed_ && !suspended_ && !stopping_ &&
            !completing_ && !publishing_ && ready_ && worker_ &&
            worker_->state()==QProcess::Running &&
            pendingSelection_.isEmpty() && pendingSearchText_.isEmpty();
    }
    QString selectedLayerIdentity() const {
        const auto *item=layerSummary_->currentItem();
        return item ? item->data(0,Qt::UserRole).toString() : QString();
    }
    void refreshLayerNavigation() {
        const bool ready=layerNavigationReady();
        showLayer_->setEnabled(ready && !selectedLayerIdentity().isEmpty());
        showAllLayers_->setEnabled(ready);
    }
    void navigateLayer(bool all) {
        if(!layerNavigationReady())return;
        const QString identity=all ? QString() : selectedLayerIdentity();
        if(!all && identity.isEmpty())return;
        if(!applyLayer_(identity))setLayerSummary({{"ERROR / invalid Artwork layer reference"}});
        controls();
    }
    QJsonObject pendingHighlight_, highlightRequest_, committedHighlight_;
    QString highlightName_, pendingHighlightName_;
    int highlightTotal_=-1, savedSearchOffset_=0, savedSearchNext_=-1;
    int highlightLastCategory_=-1, highlightLastIndex_=-1;
    qsizetype highlightMaxBytes_=0;
    bool highlightCommitted_=false;
    // Sticky for the entire unfinished Highlight, not reset by later batches.
    bool highlightRequestEdited_=false;
    std::function<bool()> beginHighlight_;
    std::function<bool(const QJsonArray &)> appendHighlight_;
    std::function<QString(int)> commitHighlight_;
    std::function<void()> clearHighlightArtwork_;
    std::function<bool()> fitHighlight_, canRestoreNetView_;
    std::function<void()> restoreNetViewAction_;
    std::function<void()> snapshotContextChanged_;
    void clearNetHighlight() {
        pendingHighlight_=QJsonObject();pendingHighlightName_.clear();
        if(!highlightRequest_.isEmpty() && completing_)valid_=false;
        highlightCommitted_=false;committedHighlight_=QJsonObject();
        // Artwork cancellation is independent of the outstanding receipt. Keep
        // the preceding batch total/order until the frame has drained.
        if(highlightRequest_.isEmpty())highlightTotal_=-1;
        if(clearHighlightArtwork_)clearHighlightArtwork_();
        highlightStatus_->clear();
        setLayerSummary({{"No Highlight"}});
    }
    void restoreSearchPage() {
        if(highlightRequest_.isEmpty())return;
        highlightRequest_=QJsonObject();
        highlightTotal_=-1;highlightLastCategory_=-1;highlightLastIndex_=-1;
#ifdef BOARDSI_RUNTIME_TEST
        cancelledHighlightFaultForTest_=0;
#endif
        category_="net-search";offset_=savedSearchOffset_;
        nextOffset_=fields_->topLevelItemCount()>0?savedSearchNext_:-1;
    }
    bool searchInputMatches() const {
        return !activeSearchText_.isEmpty() && activeSearchText_==netSearchText_->text() &&
            activeSearchMode_==netSearchMode_->currentData().toString();
    }
    QJsonObject selectedNet() const {
        if(categoryBox_->currentData()!="net-search" || publishing_ || !searchInputMatches() ||
           !ready_ || changed_ || suspended_ || stopping_ || !worker_ ||
           worker_->state()!=QProcess::Running || !pendingSearchText_.isEmpty() ||
           !pendingSelection_.isEmpty() || publishedCategory_!="net-search" || searchPageTotal_<0 ||
           (category_!="net-search" && highlightRequest_.isEmpty()))return {};
        auto *item=fields_->currentItem();
        if(!item)return {};
        const auto ref=item->data(0,Qt::UserRole).value<QJsonObject>();
        const int row=fields_->indexOfTopLevelItem(item);
        return row>=0 && row<publishedMemberRefs_.size() &&
            ref==publishedMemberRefs_.at(row).toObject() &&
            ref.value("category")=="nets" && ref.value("id").toObject().value("kind")=="Net"
            && ref.value("index").toInt(-1)>=0 ? ref : QJsonObject();
    }
    void startHighlight() {
        if(completing_ || stopping_ || pendingHighlight_.isEmpty() ||
           path_.isEmpty() || changed_ || suspended_)return;
        const auto ref=pendingHighlight_;
        if(ref!=selectedNet()) {clearNetHighlight();controls();return;}
        const auto id=ref.value("id").toObject();
        highlightName_=pendingHighlightName_+QString(" [Net #%1 / source %2 / %3 / %4]")
            .arg(ref.value("index").toInt()).arg(id.value("source_index").toInt(-1))
            .arg(id.value("source_object").toString(),id.value("part").toString());
        pendingHighlight_=QJsonObject();pendingHighlightName_.clear();
        highlightTotal_=-1;highlightCommitted_=false;
        highlightLastCategory_=-1;highlightLastIndex_=-1;highlightMaxBytes_=0;
        if(!beginHighlight_ || !beginHighlight_()) {
            highlightStatus_->setText("NOT_RENDERED / no accepted Artwork; use stored membership inspection");
            setLayerSummary({{"NOT_RENDERED"}});
            controls();return;
        }
        savedSearchOffset_=offset_;savedSearchNext_=nextOffset_;
        highlightRequest_=ref;highlightRequestEdited_=false;
        selection_=QJsonObject();offset_=0;nextOffset_=-1;
        category_="net-members:"+QString::number(ref.value("index").toInt());
        request_=QUuid::createUuid().toString(QUuid::Id128);
        valid_=true;completing_=true;output_.clear();
        highlightStatus_->setText("RUNNING / stored Net membership");
        setLayerSummary({{"RUNNING / stored Net membership"}});
        timeout_.start(timeoutMs_);
#ifdef BOARDSI_RUNTIME_TEST
        if(ready_ && qEnvironmentVariable("BOARDSI_F012_QUAL_MODE")=="pause-before-inspect") {
            restartForFault_=true;stopping_=true;ready_=false;worker_->kill();
        } else
#endif
        if(ready_ && worker_->state()==QProcess::Running)sendPage();
        else launchSession();
        controls();
    }
    void queueHighlight() {
        const auto ref=selectedNet();
        if(ref.isEmpty())return;
        const auto name=fields_->currentItem()->text(1);
        clearNetHighlight();
        pendingHighlight_=ref;pendingHighlightName_=name;
        setLayerSummary({{"RUNNING / stored Net membership"}});
        if(!completing_)startHighlight();
        controls();
    }
    QPlainTextEdit *details_;
    QTreeWidget *fields_;
    QSpinBox *parentIndex_, *childIndex_, *startIndex_;
    QPushButton *query_, *next_, *cancel_, *previous_;
    QLabel *status_, *memberPageStatus_;
    static constexpr int pageLimit_=128;
    static constexpr int maxMemberPageTrail_=8192;
    QList<int> memberPageTrail_;
    int memberPageTotal_=-1, expectedMemberTotal_=-1;
    // Preserve the validation contract of the dispatched page across UI resets.
    int inFlightMemberTotal_=-1;
    void resetMemberPagination() {
        memberPageTrail_.clear();memberPageTotal_=-1;expectedMemberTotal_=-1;
#ifdef BOARDSI_RUNTIME_TEST
        memberPageFault_=0;
#endif
    }
    bool memberPageReady() const {
        return ready_ && !changed_ && !suspended_ && !stopping_ && !completing_ && !publishing_ &&
            worker_ && worker_->state()==QProcess::Running && pendingSelection_.isEmpty() &&
            pendingSearchText_.isEmpty() && highlightRequest_.isEmpty() && selection_.isEmpty() &&
            categoryBox_->currentData()=="net-members:" &&
            category_=="net-members:"+QString::number(parentIndex_->value()) && category_==publishedCategory_ &&
            memberPageTotal_>=0 && offset_>=0 && offset_<=memberPageTotal_;
    }
    void moveMemberPage(bool forward) {
        if(!memberPageReady() || (forward?nextOffset_<0:offset_<=0)) {controls();return;}
        int target=0;
        if(forward) {
            target=nextOffset_;
            if(memberPageTrail_.size()>=maxMemberPageTrail_)memberPageTrail_.removeFirst();
            memberPageTrail_.append(offset_);
        } else if(!memberPageTrail_.isEmpty()) {
            target=memberPageTrail_.takeLast();
        } else target=qMax(0,offset_-pageLimit_);
        expectedMemberTotal_=memberPageTotal_;
        clearMemberReturn();
        const QSignalBlocker block(startIndex_);
        if(target<=startIndex_->maximum())startIndex_->setValue(target);
        startPage(target);
    }
    QList<int> searchPageTrail_;
    int searchPageTotal_=-1, expectedSearchTotal_=-1;
    // UI resets may discard the pagination trail, but not the validation
    // contract of a page already dispatched (or awaiting session ready).
    int inFlightSearchTotal_=-1;
    void resetSearchPagination() {
        searchPageTrail_.clear();searchPageTotal_=-1;expectedSearchTotal_=-1;
#ifdef BOARDSI_RUNTIME_TEST
        searchPageFault_=0;
#endif
    }
    bool searchPageReady() const {
        return ready_ && !changed_ && !suspended_ && !stopping_ && !completing_ && !publishing_ &&
            worker_ && worker_->state()==QProcess::Running && pendingSelection_.isEmpty() &&
            pendingSearchText_.isEmpty() && pendingHighlight_.isEmpty() && highlightRequest_.isEmpty() &&
            selection_.isEmpty() && categoryBox_->currentData()=="net-search" &&
            searchInputMatches() && category_=="net-search" && publishedCategory_==category_ &&
            searchPageTotal_>=0 && offset_>=0 && offset_<=searchPageTotal_;
    }
    static void recordSearchOffset(QList<int> &trail,int value) {
        if(trail.size()>=maxMemberPageTrail_)trail.removeFirst();
        trail.append(value);
    }
    void moveSearchPage(bool forward) {
        if(!searchPageReady() || (forward?nextOffset_<0:offset_<=0)) {controls();return;}
        int target=0;
        if(forward) {
            target=nextOffset_;
            recordSearchOffset(searchPageTrail_,offset_);
        } else if(!searchPageTrail_.isEmpty())target=searchPageTrail_.takeLast();
        else target=qMax(0,offset_-pageLimit_);
        expectedSearchTotal_=searchPageTotal_;
        clearSearchReturn();
        startPage(target);
    }
    int offset_=0, nextOffset_=-1;
    int timeoutMs_=60000;
    bool valid_=false, suspended_=false;
    void abortPublication() {
        if(!publishing_)return;
        publicationTimer_.stop();
        publishing_=false;completing_=false;valid_=false;nextOffset_=-1;
        timeout_.stop();
        publicationRows_=QJsonArray();publicationText_.clear();
        publicationStatus_.clear();publicationRow_=publicationChar_=0;
        publishedMemberRefs_=QJsonArray();publishedCategory_.clear();
        resetSearchPagination();resetMemberPagination();
        clearSearchReturn();
        // Never expose partially published stale results.
        details_->clear();fields_->clear();
        details_->setEnabled(true);fields_->setEnabled(true);
        details_->setUpdatesEnabled(true);fields_->setUpdatesEnabled(true);
    }
    void clearDetails() {
        ++referenceSelectionRevision_;
        memberPageTotal_=-1;searchPageTotal_=-1;
        publishedMemberRefs_=QJsonArray();publishedCategory_.clear();
        navigationStatus_->clear();
        if(publishing_) {abortPublication();return;}
        details_->clear();fields_->clear();
    }
    // Retain the exact bounded JSON value on a collapsed node. Materialize
    // its immediate children only when expanded, not thousands of hidden
    // QTreeWidgetItems on every page publication/clear.
    static void deferChildren(QTreeWidgetItem *item,const QJsonValue &value) {
        if((value.isObject() && !value.toObject().isEmpty()) ||
           (value.isArray() && !value.toArray().isEmpty())) {
            item->setData(0,Qt::UserRole+1,QVariant::fromValue(value));
            item->setChildIndicatorPolicy(QTreeWidgetItem::ShowIndicator);
        }
    }
    static void appendField(QTreeWidgetItem *parent,const QString &name,const QJsonValue &value) {
        auto *item=new QTreeWidgetItem(parent);
        item->setText(0,name);
        if(value.isObject()) {
            const auto obj=value.toObject();
            if(obj.contains("numerator") && obj.contains("denominator") &&
               obj.value("numerator").isString() && obj.value("denominator").isString())
                item->setText(1,obj.value("numerator").toString()+" / "+obj.value("denominator").toString());
            else if(obj.contains("state"))item->setText(1,obj.value("state").toString());
            deferChildren(item,value);
        } else if(value.isArray()) {
            const auto array=value.toArray();
            item->setText(1,QString("%1 entries").arg(array.size()));
            deferChildren(item,value);
        } else {
            const auto text=value.isString()?value.toString():
                value.isNull()?QString("NOT AVAILABLE"):
                value.isBool()?(value.toBool()?QString("true"):QString("false")):
                QString::number(value.toDouble(),'g',17);
            item->setText(1,text);
            item->setToolTip(1,text);
        }
    }
    static void expandFields(QTreeWidgetItem *item) {
        const auto stored=item->data(0,Qt::UserRole+1);
        if(!stored.isValid())return;
        const auto value=stored.value<QJsonValue>();
        item->setData(0,Qt::UserRole+1,QVariant());
        item->setChildIndicatorPolicy(QTreeWidgetItem::DontShowIndicatorWhenChildless);
        if(value.isObject()) {
            const auto obj=value.toObject();
            for(auto it=obj.constBegin();it!=obj.constEnd();++it)appendField(item,it.key(),it.value());
        } else if(value.isArray()) {
            const auto array=value.toArray();
            for(qsizetype i=0;i<array.size();++i)appendField(item,QString::number(i),array.at(i));
        }
    }
    void publishDetails(const QJsonArray &rows,const QString &finalStatus) {
        BOARDSI_F019_SCOPE("inspector_prepare");
#ifdef BOARDSI_RUNTIME_TEST
        f032Mark("prepare_begin");
#endif
        // The receipt is already fully validated. Keep controls busy until
        // the entire exact page and its tree are installed. Neither a partial
        // page nor a superseded generation may become a completed result.
        QElapsedTimer clock;clock.start();
        publishedMemberRefs_=QJsonArray();
        publicationRows_=rows;
        publicationText_=QString::fromUtf8(QJsonDocument(rows).toJson(QJsonDocument::Indented));
        publicationStatus_=finalStatus;
        publicationRow_=publicationChar_=0;
        maxPublicationSliceMs_=0;publicationSlices_=0;
        publishing_=true;completing_=true;
        fields_->setUpdatesEnabled(false);details_->setUpdatesEnabled(false);
        fields_->setEnabled(false);details_->setEnabled(false);
        publicationPrepareMs_=clock.elapsed();
        publicationTimer_.start(1);
#ifdef BOARDSI_RUNTIME_TEST
        f032Mark("prepare_end");
#endif
    }
    void publishSlice() {
        BOARDSI_F019_SCOPE("inspector_publish");
        if(!publishing_)return;
        if(category_=="net-search" && (searchRequestEdited_ || !searchInputMatches())) {
            abortPublication();
            status_->setText("Search input changed / submit Net Search");
            controls();return;
        }
#ifdef BOARDSI_RUNTIME_TEST
        f032Mark("slice_begin");
#endif
        QElapsedTimer clock;clock.start();
        const auto end=qMin(publicationRow_+qsizetype(16),publicationRows_.size());
        while(publicationRow_<end) {
            const auto i=publicationRow_++;
            auto *item=new QTreeWidgetItem(fields_);
            const auto row=publicationRows_.at(i).toObject();
            item->setText(0,QString("%1 #%2").arg(category_).arg(offset_+i));
            item->setText(1,row.value("name").toString());
            if(category_.startsWith("net-members:")) {
                const auto ref=row.value("reference").toObject();
                publishedMemberRefs_.append(ref);
                item->setText(0,ref.value("category").toString()+" #"+
                                QString::number(ref.value("index").toInt(-1)));
                item->setText(1,ref.value("id").toObject().value("source_object").toString());
            }
            if(category_=="net-search" || category_=="reference-nets") {
                publishedMemberRefs_.append(row.value("reference").toObject());
                item->setData(0,Qt::UserRole+2,QVariant::fromValue(row));
                if(row.value("reference_assigned").toBool())
                    item->setText(1,row.value("name").toString()+" / Assigned");
            }
            if(category_=="signal-definitions") {
                publishedMemberRefs_.append(row);
                item->setData(0,Qt::UserRole+2,QVariant::fromValue(row));
                item->setText(0,QString("Signal #%1").arg(row.value("definition_id").toString()));
                QStringList names;
                for(const auto &entry:row.value("nets").toArray())
                    names.append(entry.toObject().value("name").toString());
                item->setText(1,row.value("type").toString()+" / "+names.join(" / "));
            }
            if(category_=="connectivity-nodes") {
                publishedMemberRefs_.append(row.value("reference").toObject());
                item->setData(0,Qt::UserRole+2,QVariant::fromValue(row));
                item->setText(0,QString("Contact #%1").arg(row.value("reference").toObject().value("index").toInt(-1)));
                item->setText(1,row.value("conductor").toObject().value("source_object").toString()
                    +" / "+row.value("site").toString());
            }
            if(category_=="port-configurations") {
                publishedMemberRefs_.append(row);
                item->setData(0,Qt::UserRole+2,QVariant::fromValue(row));
                item->setText(0,QString("Port Configuration #%1").arg(row.value("configuration_id").toString()));
                item->setText(1,row.value("type").toString()+" / "+row.value("status").toString());
            }
            if(category_=="frequency-sweep") {
                publishedMemberRefs_.append(row);
                item->setData(0,Qt::UserRole+2,QVariant::fromValue(row));
                item->setText(0,QString("Frequency Sweep #%1").arg(row.value("profile_id").toString()));
                item->setText(1,row.value("mode").toString()+" / "+row.value("status").toString());
            }
            if(row.value("reference").isObject())
                item->setData(0,Qt::UserRole,QVariant::fromValue(row.value("reference").toObject()));
            if(category_=="materials" || category_=="layers")
                item->setData(0,Qt::UserRole+2,QVariant::fromValue(row));
            deferChildren(item,QJsonValue(row));
            if(publicationRows_.size()==1) {expandFields(item);item->setExpanded(true);}
        }
        if(publicationChar_<publicationText_.size()) {
            auto n=qMin(qsizetype(8192),publicationText_.size()-publicationChar_);
            // Do not split a UTF-16 surrogate pair.
            if(publicationChar_+n<publicationText_.size() &&
               publicationText_.at(publicationChar_+n-1).isHighSurrogate())--n;
            QTextCursor cursor(details_->document());cursor.movePosition(QTextCursor::End);
            cursor.insertText(publicationText_.mid(publicationChar_,n));
            publicationChar_+=n;
        }
        ++publicationSlices_;
        if(publicationRow_<publicationRows_.size() || publicationChar_<publicationText_.size()) {
            maxPublicationSliceMs_=qMax(maxPublicationSliceMs_,clock.elapsed());
            #ifdef BOARDSI_RUNTIME_TEST
            if(holdPublicationForTest_)return;
            #endif
            publicationTimer_.start(1);
#ifdef BOARDSI_RUNTIME_TEST
        f032Mark("slice_end");
#endif
            return;
        }
#ifdef BOARDSI_RUNTIME_TEST
        // Permit deterministic timeout/cancel on a real return publication, even a one-row page.
        if(returningMember_ && holdPublicationForTest_)return;
#endif
        if(!returningNet_.isEmpty()) {
            // Receipt was checked before publication; select only the exact row.
            const QSignalBlocker block(fields_);
            for(int i=0;i<fields_->topLevelItemCount();++i) {
                auto *item=fields_->topLevelItem(i);
                if(item->data(0,Qt::UserRole).value<QJsonObject>()==returningNet_) {
                    fields_->setCurrentItem(item);fields_->scrollToItem(item);break;
                }
            }
            returningNet_=QJsonObject();
        }
        if(returningMember_) {
            const QSignalBlocker block(fields_);
            for(int i=0;i<fields_->topLevelItemCount();++i) {
                auto *item=fields_->topLevelItem(i);
                if(item->data(0,Qt::UserRole).value<QJsonObject>()==memberReturn_.reference) {
                    fields_->setCurrentItem(item);fields_->scrollToItem(item);break;
                }
            }
            searchReturn_=memberReturn_.search;
            clearMemberReturn();
        }
        publishedCategory_=category_;
#ifdef BOARDSI_RUNTIME_TEST
        if(category_=="net-search")++searchPublicationsForTest_;
        if(category_.startsWith("net-members:") && selection_.isEmpty() && highlightRequest_.isEmpty())
            ++memberPublicationsForTest_;
#endif
        publicationRows_=QJsonArray();publicationText_.clear();
        publishing_=false;completing_=false;timeout_.stop();
        fields_->setEnabled(true);details_->setEnabled(true);
        fields_->setUpdatesEnabled(true);details_->setUpdatesEnabled(true);
        status_->setText(publicationStatus_);publicationStatus_.clear();
        controls();
        maxPublicationSliceMs_=qMax(maxPublicationSliceMs_,clock.elapsed());
#ifdef BOARDSI_RUNTIME_TEST
        f032Mark("slice_end");
#endif
#ifdef BOARDSI_RUNTIME_TEST
        f032Mark("publication_complete");
#endif
    }
    void searchInputsChanged() {
        ++referenceSelectionRevision_;
        // A draft edit never clears a completed visual checkpoint. An unfinished
        // publication, however, must not install rows for an obsolete draft.
        // Signals report actual value changes. Keep the invalidation sticky
        // until a new page starts; a completed page uses F025 value equality.
        if(completing_ && category_=="net-search")
            searchRequestEdited_=true;
        if(completing_ && !highlightRequest_.isEmpty())
            highlightRequestEdited_=true;
        // A queued Highlight has not begun. Discard it on any actual draft edit.
        if(!pendingHighlight_.isEmpty())clearNetHighlight();
        if(!pendingSearchText_.isEmpty()) {
            // A queued submission has not started yet. It is just as obsolete
            // after a draft edit, even if the original text is later restored.
            pendingSearchText_.clear();pendingSearchMode_.clear();
            status_->setText("Search input changed / submit Net Search");
        }
        if(publishing_ && category_=="net-search" && searchRequestEdited_) {
            abortPublication();
            status_->setText("Search input changed / submit Net Search");
        }
        controls();
    }
    void controls() {
        const bool busy=stopping_ || completing_ || !pendingSelection_.isEmpty() || !pendingSearchText_.isEmpty();
        const bool available=!path_.isEmpty() && !changed_ && !suspended_ && !busy;
        categoryBox_->setEnabled(available);
        const bool nested=categoryBox_->currentData().toString().endsWith(":");
        parentIndex_->setEnabled(available && nested);
        childIndex_->setEnabled(available && categoryBox_->currentData().toString().endsWith("::"));
        startIndex_->setEnabled(available);
        query_->setEnabled(available);
        const bool memberCategory=categoryBox_->currentData()=="net-members:";
        const bool searchCategory=categoryBox_->currentData()=="net-search";
        {const QSignalBlocker block(startIndex_);startIndex_->setMaximum(searchCategory?std::numeric_limits<int>::max():memberCategory?2000000:1000000);}
        const bool memberReady=memberPageReady(), searchReady=searchPageReady();
        const bool pageReady=memberReady || searchReady;
        const int pageTotal=searchReady?searchPageTotal_:memberPageTotal_;
        previous_->setVisible(memberCategory || searchCategory);
        previous_->setEnabled(pageReady && offset_>0);
        memberPageStatus_->setVisible(memberCategory || searchCategory);
        const bool stale=searchCategory && publishedCategory_=="net-search" &&
            searchPageTotal_>=0 && ready_ && !changed_ && !suspended_ && !stopping_ &&
            !searchInputMatches();
        if(!publishing_)fields_->setEnabled(!stale);
        memberPageStatus_->setText(stale?QString("Previous results / submit Net Search"):
            !pageReady?QString():publishedMemberRefs_.isEmpty()?
            QString("0 / %1").arg(pageTotal):QString("%1–%2 / %3").arg(offset_+1)
                .arg(offset_+publishedMemberRefs_.size()).arg(pageTotal));
        next_->setEnabled(available && nextOffset_>=0 && (!(memberCategory || searchCategory) || pageReady));
        // A mismatched draft can only start a fresh search, not inspect an
        // offset of the previous query (including direct/manual origins).
        query_->setText(searchCategory && startIndex_->value()>0 && searchInputMatches()?
            "Inspect offset":"Inspect / First page");
        cancel_->setEnabled(busy);
        const bool searchable=!path_.isEmpty() && !changed_ && !suspended_ && !stopping_;
        netSearchText_->setEnabled(searchable);
        netSearchMode_->setEnabled(searchable);
        netSearch_->setEnabled(searchable);
        netClear_->setEnabled(searchable);
        highlight_->setEnabled(searchable && (!busy || !highlightRequest_.isEmpty()) && !selectedNet().isEmpty());
        const bool sameHighlight=searchable && highlightCommitted_ && !committedHighlight_.isEmpty() &&
                                 selectedNet()==committedHighlight_;
        refreshLayerNavigation();
        refreshMemberNavigation();
        backToSearch_->setEnabled(canReturnToSearch());
        backToMembers_->setEnabled(canReturnToMembers());
        fitNet_->setEnabled(sameHighlight);
        restoreNetView_->setEnabled(sameHighlight && restoreNetViewAction_ && canRestoreNetView_ && canRestoreNetView_());
        clearHighlight_->setEnabled(searchable && (highlightCommitted_ || !highlightRequest_.isEmpty() || !pendingHighlight_.isEmpty()));
        if(snapshotContextChanged_)snapshotContextChanged_();
    }
    void invalidate() {
        ++referenceSelectionRevision_;
        inFlightSearchTotal_=-1;inFlightMemberTotal_=-1;
#ifdef BOARDSI_RUNTIME_TEST
        cancelledSearchTotalFaultForTest_=false;cancelledMemberTotalFaultForTest_=false;
#endif
        resetSearchPagination();resetMemberPagination();
        clearSearchReturn();
        clearNetHighlight();restoreSearchPage();
        pendingSearchText_.clear();pendingSearchMode_.clear();
        abortPublication();
        valid_=false;ready_=false;restartForFault_=false;
        timeout_.stop();output_.clear();
        if(worker_->state()!=QProcess::NotRunning) {
            stopping_=true;worker_->kill();
        } else {stopping_=false;completing_=false;}
    }
    void failSession(const QString &reason) {
        pendingSelection_=QJsonObject();nextOffset_=-1;clearDetails();
        status_->setText(reason);invalidate();
        setLayerSummary({{"SESSION INVALIDATED"}});controls();
    }
    void launchSession() {
        resetSearchPagination();clearSearchReturn();
        ready_=false;session_=QUuid::createUuid().toString(QUuid::Id128);
        generation_=QUuid::createUuid().toString(QUuid::Id128);
        output_.clear();
        auto env=QProcessEnvironment::systemEnvironment();
        env.remove("BOARDSI_ARTWORK_REQUEST");
        worker_->setProcessEnvironment(env);
        worker_->start(binary_,{"inspect-session",path_,digest_,document_,session_,generation_});
    }
    void sendPage() {
#ifdef BOARDSI_RUNTIME_TEST
        if(f032Active_) {
            f032Identity_=QJsonObject{{"request",request_},{"category",category_},
                {"offset",offset_},{"worker_pid",QString::number(worker_->processId())},
                {"sha256",digest_}};
#if defined(Q_OS_WIN) && defined(Q_PROCESSOR_X86_64)
            f034Mark(0);
#endif
            f032Mark("send_begin");
        }
#endif
        QJsonObject frame{{"protocol","BSI_NATIVE_SESSION_V1"},{"session",session_},
                          {"document",document_},{"generation",generation_},{"sha256",digest_},{"request",request_},{"action","query"},
                          {"category",category_},{"offset",offset_},
                          {"limit",selection_.isEmpty()?pageLimit_:1}};
        if(!highlightRequest_.isEmpty()) {
            frame.insert("net_reference",highlightRequest_);
            frame.insert("highlight_batch",true);
#ifdef BOARDSI_RUNTIME_TEST
            ++highlightFramesForTest_;
#endif
        }
        if(category_=="net-search") {
            frame.insert("search_text",activeSearchText_);
            frame.insert("search_mode",activeSearchMode_);
        }
        if(!selection_.isEmpty()) {
            frame.insert("selection",selection_);
            if(selection_.value("id").isObject()) {
                frame.insert("action","lookup");
                frame.insert("id",selection_.value("id"));
            }
        }
        auto bytes=QJsonDocument(frame).toJson(QJsonDocument::Compact);
        bytes.append('\n');
        if(bytes.size()>20000 || worker_->write(bytes)!=bytes.size()) {
            failSession("FAILED / inspection request limit or write");return;
        }
#ifdef BOARDSI_RUNTIME_TEST
#if defined(Q_OS_WIN) && defined(Q_PROCESSOR_X86_64)
        f034Mark(1);
#endif
        f032Mark("send_end");
        if(category_=="net-search")++searchDispatchesForTest_;
#endif
    }
    void collect() {
        BOARDSI_F019_SCOPE("inspector_collect");
#ifdef BOARDSI_RUNTIME_TEST
#if defined(Q_OS_WIN) && defined(Q_PROCESSOR_X86_64)
        f034Mark(3);
#endif
        f032Mark("collect_begin");
#endif
        const auto chunk=worker_->readAllStandardOutput();
        if(stopping_)return;
        if(chunk.size()>=60000-output_.size()) {
            failSession("FAILED / inspection response limit");return;
        }
        output_+=chunk;
        const auto newline=output_.indexOf('\n');
        if(newline<0) {
#ifdef BOARDSI_RUNTIME_TEST
        f032Mark("collect_end");
#endif
            return;
        }
        if(newline!=output_.size()-1 || !completing_ || publishing_) {
            failSession("FAILED / unexpected inspection frame");return;
        }
#ifdef BOARDSI_RUNTIME_TEST
        f032Mark("collect_end");
#endif
#ifdef BOARDSI_RUNTIME_TEST
        f032Mark("parse_begin");
#endif
#if defined(BOARDSI_RUNTIME_TEST) && defined(Q_OS_WIN) && defined(Q_PROCESSOR_X86_64)
        if(f032Active_) {
            f034Mark(4);
            f034ResponseDigest_=QString::fromLatin1(QCryptographicHash::hash(output_,QCryptographicHash::Sha256).toHex());
        }
#endif
        lastBytes_=output_.size();
        QJsonParseError error;
        const auto doc=QJsonDocument::fromJson(output_,&error);
        output_.clear();
        if(error.error!=QJsonParseError::NoError || !doc.isObject()) {
            failSession("FAILED / inspection JSON");return;
        }
        const auto obj=doc.object();
#ifdef BOARDSI_RUNTIME_TEST
        f032Mark("parse_end");
#endif
        if(!ready_) {
            if(obj.value("protocol")!="BSI_NATIVE_SESSION_V1" ||
               obj.value("action")!="ready" || obj.value("session")!=session_ ||
               obj.value("document")!=document_ || obj.value("generation")!=generation_ ||
               obj.value("sha256")!=digest_ || obj.value("native_loads").toInt(-1)!=1) {
                failSession("FAILED / inspection session receipt rejected");return;
            }
            ready_=true;
            sendPage();
        } else {
#ifdef BOARDSI_RUNTIME_TEST
            // A discarded real member page retains its request-owned Total contract.
            if(cancelledMemberTotalFaultForTest_ && !valid_ && category_.startsWith("net-members:") &&
               selection_.isEmpty() && highlightRequest_.isEmpty()) {
                cancelledMemberTotalFaultForTest_=false;
                auto altered=obj;altered["total"]=obj.value("total").toInt()+1;
                finishPage(altered);return;
            }
            // Corrupt a copy of an actual member response before the production validation path.
            if(memberPageFault_ && category_.startsWith("net-members:") && highlightRequest_.isEmpty()) {
                auto altered=obj;
                if(memberPageFault_==1)altered["offset"]=offset_+1;
                else if(memberPageFault_==2)altered["total"]=obj.value("total").toInt()+1;
                else if(memberPageFault_==3) {
                    auto rows=altered.value("rows").toArray();
                    if(!rows.isEmpty()) {
                        auto row=rows.at(0).toObject(),ref=row.value("reference").toObject(),id=ref.value("id").toObject();
                        id["kind"]="Net";ref["id"]=id;row["reference"]=ref;rows.replace(0,row);altered["rows"]=rows;
                    }
                }
                memberPageFault_=0;finishPage(altered);return;
            }
#endif
#ifdef BOARDSI_RUNTIME_TEST
            // Alter only a real, discarded Net Search page. For the 257-Net
            // fixture the next offset remains valid when total is increased.
            if(cancelledSearchTotalFaultForTest_ && !valid_ && category_=="net-search") {
                cancelledSearchTotalFaultForTest_=false;
                auto altered=obj;
                altered["total"]=obj.value("total").toInt()+1;
                finishPage(altered);return;
            }
            if(searchPageFault_ && category_=="net-search") {
                auto altered=obj;
                if(searchPageFault_==1)altered["offset"]=offset_+1;
                else if(searchPageFault_==2)altered["total"]=obj.value("total").toInt()+1;
                else if(searchPageFault_==3) {
                    auto rows=altered.value("rows").toArray();
                    if(rows.size()>1) {rows.replace(1,rows.at(0));altered["rows"]=rows;}
                } else if(searchPageFault_==4)altered["search_text"]="F024-invalid";
                else if(searchPageFault_==5)altered["search_mode"]="F025-invalid";
                else if(searchPageFault_==6)altered["request"]="F025-obsolete";
                searchPageFault_=0;finishPage(altered);return;
            }
#endif
#ifdef BOARDSI_RUNTIME_TEST
            // Mutate an actual cancelled Worker reply, leaving the common
            // identity envelope intact. Production validation must reject it.
            if(cancelledHighlightFaultForTest_ && !valid_ && !highlightRequest_.isEmpty()) {
                const int fault=cancelledHighlightFaultForTest_;cancelledHighlightFaultForTest_=0;
                auto altered=obj;
                auto rows=altered.value("rows").toArray();
                auto following=altered.value("following").toArray();
                if(fault==1 && !rows.isEmpty()) {
                    auto tuple=rows.at(0).toArray();tuple.removeLast();rows.replace(0,tuple);
                    altered["rows"]=rows;
                } else if(fault==2 && !following.isEmpty()) {
                    auto page=following.at(0).toObject();page["offset"]=page.value("offset").toInt()+1;
                    following.replace(0,page);altered["following"]=following;
                } else if(fault==3 && highlightTotal_>=0 && !following.isEmpty()) {
                    // Keep the frame internally consistent; only the total
                    // established by the preceding frame should reject this.
                    altered["total"]=altered.value("total").toInt()+1;
                    for(int i=0;i<following.size();++i) {
                        auto page=following.at(i).toObject();page["total"]=page.value("total").toInt()+1;
                        following.replace(i,page);
                    }
                    altered["following"]=following;
                } else if(fault==4 && highlightLastCategory_>=0 && !rows.isEmpty()) {
                    const QStringList categories={"traces","arcs","areas","pads","vias","pins"};
                    auto tuple=rows.at(0).toArray();tuple.replace(0,categories.at(highlightLastCategory_));
                    tuple.replace(1,highlightLastIndex_);rows.replace(0,tuple);altered["rows"]=rows;
                }
                finishPage(altered);return;
            }
#endif
            finishPage(obj);
        }
    }
    void startPage(int offset,const QJsonObject &selection=QJsonObject()) {
        ++referenceSelectionRevision_;
        if(path_.isEmpty() || changed_ || suspended_ || completing_ || stopping_)return;
#ifdef BOARDSI_RUNTIME_TEST
        f032Mark("request_begin");
#endif
        output_.clear();
        offset_=offset;
        selection_=selection;
        nextOffset_=-1;
        category_=categoryBox_->currentData().toString();
        if(category_.endsWith("::")) {
            category_.chop(1);
            category_+=QString::number(parentIndex_->value())+":"+QString::number(childIndex_->value());
        } else if(category_.endsWith(":"))category_+=QString::number(parentIndex_->value());
        if((category_.startsWith("net-members:") || category_=="net-search") && selection_.isEmpty()) {
            const QSignalBlocker block(startIndex_);
            startIndex_->setMaximum(category_=="net-search"?std::numeric_limits<int>::max():2000000);
            startIndex_->setValue(offset_);
        }
        inFlightSearchTotal_=-1;inFlightMemberTotal_=-1;
        if(category_=="net-search" &&
           (activeSearchText_.isEmpty() || activeSearchText_.toUtf8().size()>512)) {
            expectedSearchTotal_=-1;expectedMemberTotal_=-1;
            clearDetails();status_->setText("Enter a Net name (1–512 UTF-8 bytes)");
            controls();return;
        }
        inFlightSearchTotal_=category_=="net-search" && selection_.isEmpty()?expectedSearchTotal_:-1;
        expectedSearchTotal_=-1;
        inFlightMemberTotal_=category_.startsWith("net-members:") && selection_.isEmpty() &&
            highlightRequest_.isEmpty()?expectedMemberTotal_:-1;
        expectedMemberTotal_=-1;
        request_=QUuid::createUuid().toString(QUuid::Id128);
        searchRequestEdited_=false;
        valid_=true;completing_=true;
        clearDetails();
        status_->setText("RUNNING / validating native snapshot");
        timeout_.start(timeoutMs_);
#ifdef BOARDSI_RUNTIME_TEST
        // Fault injection starts a fresh instance of the actual session Worker.
        if(returningNet_.isEmpty() && memberReturn_.reference.isEmpty() && ready_ && qEnvironmentVariable("BOARDSI_F012_QUAL_MODE")=="pause-before-inspect") {
            restartForFault_=true;stopping_=true;ready_=false;worker_->kill();
        } else
#endif
        if(ready_ && worker_->state()==QProcess::Running)sendPage();
        else if(!returningNet_.isEmpty() || !memberReturn_.reference.isEmpty())failSession("FAILED / return session unavailable");
        else launchSession();
        controls();
    }
    void finishPage(const QJsonObject &result) {
#ifdef BOARDSI_RUNTIME_TEST
        f032Mark("validate_begin");
#endif
        completing_=false;
        const bool accepted=valid_;
        valid_=false;
        // Consume the request-owned contract before any subsequent dispatch.
        const int receiptSearchTotal=inFlightSearchTotal_;
        const int receiptMemberTotal=inFlightMemberTotal_;
        inFlightSearchTotal_=-1;inFlightMemberTotal_=-1;
        const auto rows=result.value("rows");
        const auto total=result.value("total").toInt(-1);
        const auto next=result.value("next");
        const int size=int(rows.toArray().size());
#ifdef BOARDSI_RUNTIME_TEST
        if(category_.startsWith("net-members:") && highlightRequest_.isEmpty() && selection_.isEmpty()) {
            ++memberReceiptsForTest_;
            if(!accepted)cancelledMemberReceiptForTest_=QJsonObject{
                {"offset",result.value("offset")},{"expected_total",receiptMemberTotal},
                {"received_total",total},{"row_count",size},{"next",next}};
        }
        if(category_=="net-search" && highlightRequest_.isEmpty() && selection_.isEmpty()) {
            ++searchReceiptsForTest_;
            if(!accepted)cancelledSearchReceiptForTest_=QJsonObject{
                {"offset",result.value("offset")},{"expected_total",receiptSearchTotal},
                {"received_total",total},{"row_count",size},{"next",next}};
        }
#endif
        if(offset_<0 || offset_>std::numeric_limits<int>::max()-size) {
            failSession("FAILED / inspection page range overflow");return;
        }
        const int end=offset_+size;
        if(result.value("protocol")!="BSI_NATIVE_INSPECT_V1" ||
           result.value("session")!=session_ ||
           result.value("document")!=document_ || result.value("generation")!=generation_ ||
           result.value("request")!=request_ || result.value("sha256")!=digest_ ||
           result.value("category")!=category_ || result.value("offset").toInt(-1)!=offset_ ||
           (!highlightRequest_.isEmpty() && result.value("net_reference").toObject()!=highlightRequest_) ||
           (highlightRequest_.isEmpty() ? (result.contains("following") || result.contains("encoding")) :
                result.value("encoding")!="BSI_F015_COMPACT_V1") ||
           (category_=="net-search" &&
             (result.value("search_text")!=activeSearchText_ ||
              result.value("search_mode")!=activeSearchMode_)) ||
           result.value("physical_si")!="NOT_RUN" || result.value("physical_contact")!="NOT_VERIFIED" ||
           (selection_.isEmpty() ? !result.value("selection").isNull() :
              result.value("selection").toObject()!=selection_) ||
           !rows.isArray() || size>(selection_.isEmpty()?pageLimit_:1) || total<end ||
           (end<total && (size==0 || next.toInt(-1)!=end)) ||
           (end==total && !next.isNull())) {
            failSession("FAILED / native inspection receipt rejected");return;
        }
        const bool memberPage=highlightRequest_.isEmpty() && selection_.isEmpty() && category_.startsWith("net-members:");
        if(memberPage) {
            if(total>2000000 || (receiptMemberTotal>=0 && total!=receiptMemberTotal)) {
                failSession("FAILED / inconsistent Net Member total");return;
            }
            const QStringList categories={"traces","arcs","areas","pads","vias","pins"};
            const QStringList kinds={"Trace","Arc","Area","Pad","Via","Pin"};
            int lastCategory=-1,lastIndex=-1;
            for(const auto &value:rows.toArray()) {
                const auto row=value.toObject(),ref=row.value("reference").toObject(),id=ref.value("id").toObject();
                const int kind=categories.indexOf(ref.value("category").toString());
                const int index=ref.value("index").toInt(-1);
                if(!value.isObject() || kind<0 || index<0 || id.value("kind")!=kinds.at(kind) ||
                   id.value("source_index").toInt(-1)<0 || !id.value("source_object").isString() ||
                   !id.value("part").isString() || row.value("basis")!="stored_net" ||
                   row.value("physical_contact")!="NOT_VERIFIED" || kind<lastCategory ||
                   (kind==lastCategory && index<=lastIndex)) {
                    failSession("FAILED / invalid Net Member page reference");return;
                }
                lastCategory=kind;lastIndex=index;
            }
        }
        const bool searchPage=category_=="net-search" && highlightRequest_.isEmpty() && selection_.isEmpty();
        if(searchPage) {
            if(receiptSearchTotal>=0 && total!=receiptSearchTotal) {
                failSession("FAILED / inconsistent Net Search total");return;
            }
            QList<int> indices;
            QList<QJsonObject> ids;
            QByteArray lastName;
            int lastIndex=-1;
            for(const auto &value:rows.toArray()) {
                const auto row=value.toObject(),ref=row.value("reference").toObject(),id=ref.value("id").toObject();
                const auto name=row.value("name").toString();
                const auto nameBytes=name.toUtf8();
                const int index=ref.value("index").toInt(-1);
                const bool match=activeSearchMode_=="exact"?name==activeSearchText_:
                    activeSearchMode_=="partial" && name.contains(activeSearchText_,Qt::CaseSensitive);
                if(!value.isObject() || !row.value("name").isString() || !match ||
                   ref.value("category")!="nets" || index<0 || id.value("kind")!="Net" ||
                   id.value("source_index").toInt(-1)<0 || !id.value("source_object").isString() ||
                   !id.value("part").isString() || row.value("basis")!="stored_net_name" ||
                   row.value("physical_contact")!="NOT_VERIFIED" || indices.contains(index) || ids.contains(id) ||
                   (lastIndex>=0 && (nameBytes<lastName || (nameBytes==lastName && index<=lastIndex)))) {
                    failSession("FAILED / invalid Net Search page reference");return;
                }
                indices.append(index);ids.append(id);lastName=nameBytes;lastIndex=index;
            }
        }
        if(category_=="signal-definitions") {
            qulonglong previous=0;
            QList<QJsonObject> identities;
            for(const auto &value:rows.toArray()) {
                const auto row=value.toObject();
                const auto raw=row.value("definition_id").toString();
                bool ok=false;const auto id=raw.toULongLong(&ok);
                const auto nets=row.value("nets").toArray();
                const auto type=row.value("type").toString();
                if(!value.isObject() || !ok || id<=previous || QString::number(id)!=raw ||
                   (type!="Single" && type!="Differential") ||
                   nets.size()!=(type=="Single"?1:2) ||
                   row.value("definition_status")!="VALID" ||
                   (row.value("port_configuration")!="NOT_CONFIGURED" && row.value("port_configuration")!="CONFIGURED_UNVALIDATED") ||
                   row.value("physical_si")!="NOT_RUN") {
                    failSession("FAILED / invalid Signal Definition page");return;
                }
                previous=id;
                for(const auto &entry:nets) {
                    const auto net=entry.toObject(),ref=net.value("reference").toObject(),
                        identity=ref.value("id").toObject();
                    const int index=ref.value("index").toInt(-1);
                    if(!entry.isObject() || !net.value("name").isString() ||
                       ref.value("category")!="nets" || index<0 ||
                       ref.value("index").toDouble()!=index ||
                       identity.value("kind")!="Net" || identity.value("source_index").toInt(-1)<0 ||
                       !identity.value("source_object").isString() ||
                       identity.value("source_object").toString().isEmpty() ||
                       !identity.value("part").isString() || identities.contains(identity)) {
                        failSession("FAILED / invalid Signal Definition Net");return;
                    }
                    identities.append(identity);
                }
            }
        }
        if(category_=="frequency-sweep") {
            if(offset_!=0 || total>1 || size>1) {
                failSession("FAILED / invalid Frequency Sweep page bounds");return;
            }
            const QRegularExpression digits("^[0-9]+$");
            for(const auto &value:rows.toArray()) {
                const auto row=value.toObject();
                const auto start=row.value("start_hz").toObject();
                const auto stop=row.value("stop_hz").toObject();
                const auto validRational=[&](const QJsonObject &r) {
                    const auto n=r.value("numerator").toString();
                    const auto d=r.value("denominator").toString();
                    return digits.match(n).hasMatch() && digits.match(d).hasMatch() && d!="0";
                };
                bool idOk=false;const auto id=row.value("profile_id").toString().toULongLong(&idOk);
                const auto mode=row.value("mode").toString();
                const int count=row.value("point_count").toInt(-1);
                const bool dc=row.value("include_dc").toBool(false);
                if(!value.isObject() || !idOk || id==0 || QString::number(id)!=row.value("profile_id").toString() ||
                   row.value("revision").toString().trimmed().isEmpty() ||
                   (mode!="Linear" && mode!="Logarithmic") || !validRational(start) || !validRational(stop) ||
                   count<2 || count>100000 || row.value("point_count").toDouble()!=count ||
                   !row.value("include_dc").isBool() || row.value("grid_algorithm_version").toInt(-1)!=1 ||
                   row.value("status")!="CONFIGURED_NOT_RUN" || row.value("physical_si")!="NOT_RUN" ||
                   (mode=="Linear" && dc!=(start.value("numerator").toString()=="0")) ||
                   (mode=="Logarithmic" && start.value("numerator").toString()=="0")) {
                    failSession("FAILED / invalid Frequency Sweep profile");return;
                }
            }
        }
        if(category_=="connectivity-nodes") {
            QList<QJsonObject> identities;
            QList<int> indices;
            int rowIndex=0;
            for(const auto &value:rows.toArray()) {
                const auto row=value.toObject(),meta=row.value("meta").toObject(),
                    nodeId=meta.value("id").toObject(),ref=row.value("reference").toObject(),
                    conductorId=row.value("conductor").toObject(),
                    layerId=row.value("layer").toObject(),
                    net=row.value("net").toObject(),netRef=net.value("reference").toObject(),
                    netId=netRef.value("id").toObject();
                const bool assignedNet=netRef.value("category")=="nets" && netId.value("kind")=="Net";
                const bool unassignedNet=net.value("name")=="UNASSIGNED" && net.value("reference").isNull();
                const int index=ref.value("index").toInt(-1);
                if(!value.isObject() || !meta.value("id").isObject() || nodeId.value("kind")!="Node" ||
                   ref.value("category")!="connectivity-nodes" || index!=offset_+rowIndex ||
                   ref.value("id")!=nodeId ||
                   (conductorId.value("kind")!="Trace" && conductorId.value("kind")!="Arc" &&
                    conductorId.value("kind")!="Area" && conductorId.value("kind")!="Pad" &&
                    conductorId.value("kind")!="Via") ||
                   layerId.value("kind")!="Layer" || row.value("site").toString().isEmpty() ||
                   !net.value("name").isString() || (!assignedNet && !unassignedNet) ||
                   row.value("physical_contact")!="NOT_VERIFIED" ||
                   nodeId.value("source_index").toInt(-1)<0 ||
                   nodeId.value("source_object").toString().isEmpty() ||
                   identities.contains(nodeId) || indices.contains(index)) {
                    failSession("FAILED / invalid Connectivity Node page");return;
                }
                identities.append(nodeId);indices.append(index);++rowIndex;
            }
        }
        if(category_=="port-configurations") {
            const auto positiveI128=[](const QString &raw) {
                static const QString maximum=QStringLiteral("170141183460469231731687303715884105727");
                if(raw.isEmpty() || raw=="0" ||
                   (raw.size()>1 && raw.at(0)==QLatin1Char('0')))return false;
                for(const QChar digit:raw) {
                    if(digit.unicode()<'0' || digit.unicode()>'9')return false;
                }
                return raw.size()<maximum.size() ||
                    (raw.size()==maximum.size() && raw<=maximum);
            };
            qulonglong previous=0;
            for(const auto &value:rows.toArray()) {
                const auto row=value.toObject();
                bool idOk=false,signalOk=false;
                const auto raw=row.value("configuration_id").toString();
                const auto rawSignal=row.value("signal_definition_id").toString();
                const auto id=raw.toULongLong(&idOk),signalId=rawSignal.toULongLong(&signalOk);
                const auto type=row.value("type").toString();
                const auto ports=row.value("ports").toArray();
                const int expected=type=="SingleEnded"?2:type=="Differential"?4:0;
                if(!value.isObject() || !idOk || id==0 || id<=previous ||
                   QString::number(id)!=raw || !signalOk || signalId==0 ||
                   QString::number(signalId)!=rawSignal || expected==0 || ports.size()!=expected ||
                   row.value("status")!="CONFIGURED_UNVALIDATED" ||
                   row.value("document").toString().trimmed().isEmpty() ||
                   row.value("revision").toString().trimmed().isEmpty() ||
                   row.value("physical_si")!="NOT_RUN") {
                    failSession("FAILED / invalid Port Configuration page");return;
                }
                previous=id;
                QList<QJsonObject> signalContacts;
                for(int i=0;i<ports.size();++i) {
                    const auto port=ports.at(i).toObject();
                    const auto signalNet=port.value("signal_net").toObject(),
                        referenceNet=port.value("reference_net").toObject(),
                        signalRef=signalNet.value("reference").toObject(),
                        referenceRef=referenceNet.value("reference").toObject(),
                        signalContact=port.value("signal_contact").toObject(),
                        referenceContact=port.value("reference_contact").toObject();
                    const auto signalIdObject=signalRef.value("id").toObject(),
                        referenceIdObject=referenceRef.value("id").toObject();
                    const auto plane=port.value("terminal_plane_normal").toArray();
                    const auto zref=port.value("zref_ohms").toObject();
                    const QString endpoint=(type=="SingleEnded"?(i==0?"Near":"Far"):(i<2?"Near":"Far"));
                    const QString role=(type=="SingleEnded"?"Single":(i%2==0?"Positive":"Negative"));
                    const QString numerator=zref.value("numerator").toString();
                    const QString denominator=zref.value("denominator").toString();
                    bool normalXOk=false,normalYOk=false;
                    const auto normalX=plane.size()==2?plane.at(0).toString().toLongLong(&normalXOk):0;
                    const auto normalY=plane.size()==2?plane.at(1).toString().toLongLong(&normalYOk):0;
                    if(!port.value("number").isDouble() || port.value("number").toInt(-1)!=i+1 ||
                       port.value("endpoint")!=endpoint || port.value("signal_role")!=role ||
                       (port.value("direction")!="Source" && port.value("direction")!="Load") ||
                       (port.value("termination")!="Unspecified" && port.value("termination")!="Open" &&
                        port.value("termination")!="Matched") ||
                       signalRef.value("category")!="nets" || referenceRef.value("category")!="nets" ||
                       signalIdObject.value("kind")!="Net" || referenceIdObject.value("kind")!="Net" ||
                       signalIdObject==referenceIdObject ||
                       signalContact.value("category")!="connectivity-nodes" ||
                       referenceContact.value("category")!="connectivity-nodes" ||
                       signalContact.value("id").toObject().value("kind")!="Node" ||
                       referenceContact.value("id").toObject().value("kind")!="Node" ||
                       signalContact==referenceContact || signalContacts.contains(signalContact) ||
                       !positiveI128(numerator) || !positiveI128(denominator) ||
                       plane.size()!=2 || !normalXOk || !normalYOk ||
                       QString::number(normalX)!=plane.at(0).toString() ||
                       QString::number(normalY)!=plane.at(1).toString() ||
                       (normalX==0 && normalY==0)) {
                        failSession("FAILED / invalid physical Port row");return;
                    }
                    signalContacts.append(signalContact);
                }
                if(type=="Differential") {
                    const auto p=ports.at(0).toObject(),n=ports.at(1).toObject(),
                        farP=ports.at(2).toObject(),farN=ports.at(3).toObject();
                    if(p.value("direction")!=n.value("direction") ||
                       farP.value("direction")!=farN.value("direction") ||
                       p.value("terminal_plane_normal")!=n.value("terminal_plane_normal") ||
                       farP.value("terminal_plane_normal")!=farN.value("terminal_plane_normal")) {
                        failSession("FAILED / invalid Differential Port ordering");return;
                    }
                }
            }
        }
        if(category_=="reference-nets") {
            QList<QJsonObject> identities;
            QList<int> indices;
            for(const auto &value:rows.toArray()) {
                const auto row=value.toObject(),ref=row.value("reference").toObject(),id=ref.value("id").toObject();
                const int index=ref.value("index").toInt(-1);
                if(!value.isObject() || !row.value("name").isString() ||
                   !row.value("reference_assigned").isBool() || !row.value("reference_assigned").toBool() ||
                   !row.value("document").isString() || row.value("document").toString().trimmed().isEmpty() ||
                   !row.value("revision").isString() || row.value("revision").toString().trimmed().isEmpty() ||
                   row.value("physical_contact")!="NOT_VERIFIED" || ref.value("category")!="nets" ||
                   index<0 || id.value("kind")!="Net" || id.value("source_index").toInt(-1)<0 ||
                   !id.value("source_object").isString() || !id.value("part").isString() ||
                   identities.contains(id) || indices.contains(index)) {
                    failSession("FAILED / invalid Reference Net page");return;
                }
                identities.append(id);indices.append(index);
            }
        }
        if(highlightRequest_.isEmpty())for(const auto &row:rows.toArray()) {
            const auto object=row.toObject();
            const auto reference=object.value("reference").toObject();
            if(!row.isObject() ||
               (category_=="net-search" &&
                (!object.value("name").isString() || reference.value("category")!="nets" ||
                 reference.value("index").toInt(-1)<0 ||
                 !reference.value("id").isObject() ||
                 reference.value("id").toObject().value("kind")!="Net"))) {
                failSession("FAILED / invalid inspection row");return;
            }
        }
        if(!highlightRequest_.isEmpty()) {
            QJsonArray memberRows;
            int memberEnd=offset_;
            const QStringList categories={"traces","arcs","areas","pads","vias","pins"};
            const QStringList kinds={"Trace","Arc","Area","Pad","Via","Pin"};
            const auto decode=[&](const QJsonArray &compact) {
                for(const auto &value:compact) {
                    const auto tuple=value.toArray();
                    if(!value.isArray() || tuple.size()!=5 ||
                       !tuple.at(0).isString() || !tuple.at(1).isDouble() ||
                       !tuple.at(2).isDouble() || !tuple.at(3).isString() ||
                       !tuple.at(4).isString())return false;
                    const int category=categories.indexOf(tuple.at(0).toString());
                    const int index=tuple.at(1).toInt(-1),sourceIndex=tuple.at(2).toInt(-1);
                    if(category<0 || index<0 || sourceIndex<0 ||
                       category<highlightLastCategory_ ||
                       (category==highlightLastCategory_ && index<=highlightLastIndex_))return false;
                    highlightLastCategory_=category;highlightLastIndex_=index;
                    const QJsonObject id{{"source_index",sourceIndex},{"kind",kinds.at(category)},
                        {"source_object",tuple.at(3)},{"part",tuple.at(4)}};
                    memberRows.append(QJsonObject{{"reference",QJsonObject{
                        {"category",tuple.at(0)},{"index",index},{"id",id}}},
                        {"basis","stored_net"},{"physical_contact","NOT_VERIFIED"}});
                    ++memberEnd;
                }
                return true;
            };
            const auto following=result.value("following");
            if(total>2000000 || !following.isArray() || following.toArray().size()>7 ||
               !decode(rows.toArray())) {
                failSession("FAILED / Net highlight compact receipt");return;
            }
            for(const auto &page:following.toArray()) {
                const auto obj=page.toObject();
                const auto extra=obj.value("rows");
                const auto extraNext=obj.value("next");
                const int extraSize=int(extra.toArray().size());
                if(!page.isObject() || memberEnd>=total ||
                   obj.value("offset").toInt(-1)!=memberEnd ||
                   obj.value("total").toInt(-1)!=total || !extra.isArray() ||
                   extraSize<1 || extraSize>128 || extraSize>total-memberEnd ||
                   (memberEnd+extraSize<total && extraNext.toInt(-1)!=memberEnd+extraSize) ||
                   (memberEnd+extraSize==total && !extraNext.isNull()) ||
                   !decode(extra.toArray())) {
                    failSession("FAILED / Net highlight grouped receipt");return;
                }
            }
            highlightMaxBytes_=qMax(highlightMaxBytes_,lastBytes_);
            if(total>2000000 || (highlightTotal_>=0 && total!=highlightTotal_)) {
                failSession("FAILED / Net highlight membership receipt");return;
            }
            // Cancellation/supersession suppresses use, not validation. A
            // well-formed discarded frame may hand off to the latest request.
            if(!accepted) {
                restoreSearchPage();timeout_.stop();
                if(fields_->topLevelItemCount()==0)nextOffset_=-1;
                startPendingSelection();controls();return;
            }
            // Validate the outstanding compact frame before discarding a stale
            // Highlight. Never append its rows or dispatch another batch.
            if(highlightRequestEdited_ || !searchInputMatches()) {
                clearNetHighlight();restoreSearchPage();timeout_.stop();
                highlightStatus_->setText("Search input changed / submit Highlight Net");
                controls();return;
            }
            if(!appendHighlight_ || !commitHighlight_ || !appendHighlight_(memberRows)) {
                failSession("FAILED / Net highlight membership receipt");return;
            }
            highlightTotal_=total;
            if(memberEnd<total) {
                offset_=memberEnd;request_=QUuid::createUuid().toString(QUuid::Id128);
                completing_=true;valid_=true;sendPage();controls();
#ifdef BOARDSI_RUNTIME_TEST
                if(afterHighlightBatchForTest_) {
                    auto hook=std::move(afterHighlightBatchForTest_);
                    afterHighlightBatchForTest_={};hook();
                }
#endif
                return;
            }
            if(selectedNet()!=highlightRequest_) {
                clearNetHighlight();restoreSearchPage();timeout_.stop();controls();return;
            }
            timeout_.stop();committedHighlight_=highlightRequest_;restoreSearchPage();
            highlightCommitted_=true;
#ifdef BOARDSI_RUNTIME_TEST
            ++highlightCommitsForTest_;
#endif
            highlightStatus_->setText(highlightName_+" / "+commitHighlight_(total));
            controls();return;
        }
        if(!accepted) {timeout_.stop();startPendingSelection();controls();return;}
        if(category_=="net-search" && (searchRequestEdited_ || !searchInputMatches())) {
            resetSearchPagination();clearSearchReturn();nextOffset_=-1;clearDetails();
            timeout_.stop();status_->setText("Search input changed / submit Net Search");
            startPendingSelection();controls();return;
        }
        if(!returningNet_.isEmpty()) {
            int matches=0;
            for(const auto &row:rows.toArray())
                if(row.toObject().value("reference").toObject()==returningNet_)++matches;
            if(category_!="net-search" || matches!=1) {
                resetSearchPagination();clearSearchReturn();clearDetails();timeout_.stop();
                status_->setText("FAILED / exact Net Search return reference unavailable");
                controls();return;
            }
        }
        if(!memberReturn_.reference.isEmpty()) {
            bool exact=false;
            if(returningMember_) {
                auto candidates=rows.toArray();
#ifdef BOARDSI_RUNTIME_TEST
                // Explicit negative tests alter the candidate inventory from an actual Worker reply.
                if(memberReturnFault_==1) {
                    for(int i=candidates.size()-1;i>=0;--i)
                        if(candidates.at(i).toObject().value("reference").toObject()==memberReturn_.reference)
                            candidates.removeAt(i);
                } else if(memberReturnFault_==2) {
                    for(const auto &row:rows.toArray())
                        if(row.toObject().value("reference").toObject()==memberReturn_.reference) {
                            candidates.append(row);break;
                        }
                }
                memberReturnFault_=0;
#endif
                int matches=0;
                for(const auto &row:candidates)
                    if(row.toObject().value("reference").toObject()==memberReturn_.reference)++matches;
                exact=memberSessionMatches() && category_==memberReturn_.category &&
                    offset_==memberReturn_.offset && selection_.isEmpty() && matches==1;
            } else {
                exact=memberSessionMatches() && category_==memberReturn_.reference.value("category").toString() &&
                    selection_==memberReturn_.reference && size==1 &&
                    rows.toArray().at(0).toObject().value("meta").toObject().value("id")==memberReturn_.reference.value("id");
                memberDetailAccepted_=exact;
            }
            if(!exact) {
                clearSearchReturn();clearDetails();timeout_.stop();
                status_->setText("FAILED / exact Net Member return reference unavailable");
                controls();return;
            }
        }
        expectedMemberTotal_=-1;
        expectedSearchTotal_=-1;searchPageTotal_=searchPage?total:-1;
        memberPageTotal_=memberPage?total:-1;
        nextOffset_=selection_.isEmpty() && end<total?end:-1;
        const QString label=category_=="net-search" ?
            QString("Net Search / %1–%2 of %3 stored names / physical SI NOT_RUN") :
            QString("Native snapshot / %1–%2 of %3 / physical SI NOT_RUN");
#ifdef BOARDSI_RUNTIME_TEST
        if(f032Active_) {
            f032Identity_["response_request"]=result.value("request");
            f032Identity_["response_category"]=result.value("category");
            f032Identity_["response_offset"]=result.value("offset");
            f032Identity_["response_sha256"]=result.value("sha256");
            f032Identity_["rows"]=size;
            f032Identity_["response_bytes"]=lastBytes_;
#if defined(Q_OS_WIN) && defined(Q_PROCESSOR_X86_64)
            f034Mark(5);
#endif
            f032Mark("validate_end");
        }
#endif
        publishDetails(rows.toArray(),label.arg(size?offset_+1:offset_).arg(end).arg(total));
        controls();
    }
    void queueNetSearch() {
        resetSearchPagination();resetMemberPagination();
        clearSearchReturn();
        if(path_.isEmpty() || changed_ || suspended_ || stopping_)return;
        clearNetHighlight();
        const auto text=netSearchText_->text();
        pendingSearchText_.clear();pendingSearchMode_.clear();
        pendingSelection_=QJsonObject();nextOffset_=-1;clearDetails();
        if(completing_)valid_=false;
        if(text.isEmpty() || text.toUtf8().size()>512) {
            status_->setText("Enter a Net name (1–512 UTF-8 bytes)");
            controls();return;
        }
        pendingSearchText_=text;pendingSearchMode_=netSearchMode_->currentData().toString();
        status_->setText("RUNNING / latest Net Search");
        startPendingSelection();controls();
    }
    void startPendingSelection() {
        if(completing_ || stopping_ || changed_ || suspended_ || path_.isEmpty())return;
        if(!pendingSearchText_.isEmpty()) {
            activeSearchText_=pendingSearchText_;activeSearchMode_=pendingSearchMode_;
            pendingSearchText_.clear();pendingSearchMode_.clear();
            categoryBox_->setCurrentIndex(categoryBox_->findData("net-search"));
            startPage(0);return;
        }
        if(!pendingHighlight_.isEmpty()) {startHighlight();return;}
        if(pendingSelection_.isEmpty())return;
        const auto ref=pendingSelection_;
        pendingSelection_=QJsonObject();
        const int boxIndex=categoryBox_->findData(ref.value("category").toString());
        const int index=ref.value("index").toInt(-1);
        if(boxIndex<0 || index<0)return;
        categoryBox_->setCurrentIndex(boxIndex);
        startPage(index,ref);
    }
    void connectWorker() {
        connect(worker_,&QProcess::readyReadStandardOutput,this,[this]{
#if defined(BOARDSI_RUNTIME_TEST) && defined(Q_OS_WIN) && defined(Q_PROCESSOR_X86_64)
            f034Mark(2);
#endif
            collect();
        });
        connect(worker_,&QProcess::readyReadStandardError,this,[this]{
            // Drain but never display untrusted worker stderr as metadata.
            worker_->readAllStandardError();
        });
        connect(worker_,QOverload<int,QProcess::ExitStatus>::of(&QProcess::finished),
                this,[this](int,QProcess::ExitStatus){
            resetSearchPagination();resetMemberPagination();
            clearSearchReturn();
            const bool expected=stopping_;
            stopping_=false;ready_=false;output_.clear();
            if(restartForFault_ && valid_) {
                restartForFault_=false;launchSession();controls();return;
            }
            inFlightSearchTotal_=-1;inFlightMemberTotal_=-1;
#ifdef BOARDSI_RUNTIME_TEST
            cancelledSearchTotalFaultForTest_=false;cancelledMemberTotalFaultForTest_=false;
#endif
            abortPublication();
            restartForFault_=false;completing_=false;valid_=false;timeout_.stop();
            if(!expected) {
                clearNetHighlight();restoreSearchPage();
                clearDetails();nextOffset_=-1;
                status_->setText("FAILED / inspection session stopped");
                setLayerSummary({{"SESSION INVALIDATED"}});
            }
            startPendingSelection();controls();
        });
        connect(worker_,&QProcess::stateChanged,this,[this](QProcess::ProcessState){controls();});
        connect(worker_,&QProcess::errorOccurred,this,[this](QProcess::ProcessError why){
            if(why==QProcess::FailedToStart) {
                completing_=false;stopping_=false;
                failSession("FAILED / inspection worker unavailable");
            }
        });
    }
    void replaceWorker(QProcess *incoming) {
        auto *old=worker_;
        if(old) {
            QObject::disconnect(old,nullptr,this,nullptr);
            if(old->state()!=QProcess::NotRunning) {
                connect(old,QOverload<int,QProcess::ExitStatus>::of(&QProcess::finished),
                        old,&QObject::deleteLater);
                old->kill();
            } else old->deleteLater();
        }
        worker_=incoming;worker_->setParent(this);
        connectWorker();
    }
    void watchAcceptedPath(const QString &path,const QString &digest) {
        if(!watcher_.files().isEmpty())watcher_.removePaths(watcher_.files());
        ++sourceWatchGeneration_;
        resetSearchPagination();resetMemberPagination();
        inFlightSearchTotal_=-1;inFlightMemberTotal_=-1;
#ifdef BOARDSI_RUNTIME_TEST
        cancelledSearchTotalFaultForTest_=false;cancelledMemberTotalFaultForTest_=false;
#endif
        path_=path;digest_=digest;nextOffset_=-1;lastBytes_=0;
        activeSearchText_.clear();activeSearchMode_.clear();
        pendingSearchText_.clear();pendingSearchMode_.clear();
        netSearchText_->clear();
        changed_=!path_.isEmpty() && !watcher_.addPath(path_);
        clearDetails();
        status_->setText(path.isEmpty()?"No accepted Native document":
                         changed_?"FAILED / Native file watch unavailable; reopen to revalidate":
                         "Select Inspect to query the accepted snapshot");
    }
public:
    explicit F012Inspector(const QString &binary,QWidget *parent=nullptr)
        : QWidget(parent),binary_(binary) {
        setObjectName("f012Inspector");
        auto *layout=new QVBoxLayout(this);
        auto *bar=new QHBoxLayout;
        categoryBox_=new QComboBox(this);
        categoryBox_->setObjectName("f012InspectionCategory");
        const QStringList categories={"board","sources","layers","materials","nets","frames",
                                      "traces","arcs","pads","vias","drills","areas",
                                      "components","pins","drill-observations","padstacks",
                                      "source-files:","source-conditions:","trace-points:","padstack-entries:",
                                      "trace-history:","via-history:","pad-history:","layer-history:","material-history:",
                                      "outlines","arc-history:","area-history:","net-history:","frame-history:",
                                      "drill-history:","padstack-history:","component-history:","pin-history:","outline-history:",
                                      "area-segments:","outline-segments:","area-cutouts:","outline-cutouts:",
                                      "area-cutout-segments::","outline-cutout-segments::","custom-pad-segments::",
                                      "net-members:","layer-members:","net-search","reference-nets","signal-definitions","connectivity-nodes","port-configurations","frequency-sweep"};
        for(const auto &category:categories)categoryBox_->addItem(category,category);
        query_=new QPushButton("Inspect / First page",this);
        query_->setObjectName("f012InspectionQuery");
        next_=new QPushButton("Next page",this);
        next_->setObjectName("f012InspectionNext");
        previous_=new QPushButton("Previous page",this);
        previous_->setObjectName("f023PreviousMemberPage");
        previous_->setToolTip("Return to a visited page start; otherwise move back up to 128 stored results");
        memberPageStatus_=new QLabel(this);
        memberPageStatus_->setObjectName("f023MemberPageStatus");
        memberPageStatus_->setTextFormat(Qt::PlainText);
        memberPageStatus_->setMinimumHeight(memberPageStatus_->fontMetrics().height());
        auto previousPolicy=previous_->sizePolicy();previousPolicy.setRetainSizeWhenHidden(true);previous_->setSizePolicy(previousPolicy);
        auto rangePolicy=memberPageStatus_->sizePolicy();rangePolicy.setRetainSizeWhenHidden(true);memberPageStatus_->setSizePolicy(rangePolicy);
        parentIndex_=new QSpinBox(this);
        parentIndex_->setObjectName("f012InspectionParent");
        parentIndex_->setRange(0,1000000);
        childIndex_=new QSpinBox(this);
        childIndex_->setObjectName("f012InspectionChild");
        childIndex_->setRange(0,1000000);
        startIndex_=new QSpinBox(this);
        startIndex_->setObjectName("f012InspectionOffset");
        startIndex_->setRange(0,1000000);
        cancel_=new QPushButton("Cancel inspection",this);
        cancel_->setObjectName("f012InspectionCancel");
        status_=new QLabel("No accepted Native document",this);
        status_->setObjectName("f012InspectionStatus");
        details_=new QPlainTextEdit(this);
        details_->setObjectName("f012InspectionDetails");
        details_->setReadOnly(true);
        details_->setUndoRedoEnabled(false);
        details_->setLineWrapMode(QPlainTextEdit::NoWrap);
        fields_=new QTreeWidget(this);
        fields_->setObjectName("f012InspectionFields");
        fields_->setColumnCount(2);
        fields_->setHeaderLabels({"Field / exact unit","Stored value / evidence"});
        fields_->setUniformRowHeights(true);
        fields_->setColumnWidth(0,250);
        auto *searchBar=new QHBoxLayout;
        netSearchText_=new QLineEdit(this);
        netSearchText_->setObjectName("f014NetSearchText");
        netSearchText_->setPlaceholderText("Net name (case-sensitive)");
        netSearchMode_=new QComboBox(this);
        netSearchMode_->setObjectName("f014NetSearchMode");
        netSearchMode_->addItem("Partial","partial");
        netSearchMode_->addItem("Exact","exact");
        netSearch_=new QPushButton("Net Search",this);
        netSearch_->setObjectName("f014NetSearch");
        netClear_=new QPushButton("Clear",this);
        netClear_->setObjectName("f014NetClear");
        navigationStatus_=new QLabel(this);
        navigationStatus_->setObjectName("f014NavigationStatus");
        navigationStatus_->setWordWrap(true);
        showMemberLayer_=new QPushButton("Show Member Layer",this);
        showMemberLayer_->setObjectName("f020ShowMemberLayer");
        showMemberLayer_->setEnabled(false);
        backToSearch_=new QPushButton("Back to Net Search",this);
        backToSearch_->setObjectName("f021BackToNetSearch");
        backToSearch_->setToolTip("Return to the original stored Net Search page and exact Net");
        backToSearch_->setEnabled(false);
        backToMembers_=new QPushButton("Back to Net Members",this);
        backToMembers_->setObjectName("f022BackToNetMembers");
        backToMembers_->setToolTip("Return to the original stored Net Members page and exact member");
        backToMembers_->setEnabled(false);
        highlight_=new QPushButton("Highlight Net",this);
        highlight_->setObjectName("f015HighlightNet");
        fitNet_=new QPushButton("Fit Selected Net",this);
        fitNet_->setObjectName("f015FitNet");
        restoreNetView_=new QPushButton("Restore Pre-Fit View",this);
        restoreNetView_->setObjectName("f016RestoreNetView");
        restoreNetView_->setToolTip("Restore the zoom and center from before the first successful Fit for this highlight.");
        clearHighlight_=new QPushButton("Clear Highlight",this);
        clearHighlight_->setObjectName("f015ClearHighlight");
        highlightStatus_=new QLabel(this);
        highlightStatus_->setObjectName("f015HighlightStatus");
        highlightStatus_->setWordWrap(true);
        highlightStatus_->setTextFormat(Qt::PlainText);
        auto *highlightBar=new QHBoxLayout;
        highlightBar->addWidget(highlight_);highlightBar->addWidget(fitNet_);
        highlightBar->addWidget(restoreNetView_);highlightBar->addWidget(clearHighlight_);
        searchBar->addWidget(netSearchText_,1);searchBar->addWidget(netSearchMode_);
        searchBar->addWidget(netSearch_);searchBar->addWidget(netClear_);
        auto *tabs=new QTabWidget(this);
        tabs->addTab(fields_,"Details");
        tabs->addTab(details_,"Exact JSON");
        layerSummary_=new QTreeWidget(this);
        layerSummary_->setObjectName("f017NetArtworkLayerSummary");
        layerSummary_->setColumnCount(4);
        layerSummary_->setHeaderLabels({"Artwork layer","Matched","Visible","Hidden"});
        layerSummary_->setRootIsDecorated(false);
        layerSummary_->setSelectionMode(QAbstractItemView::SingleSelection);
        layerSummary_->setToolTip("Stored Net Artwork primitives only. Shared items are counted once. Visible means scene/filter visibility, not viewport or GPU rendering.");
        layerSummary_->setColumnWidth(0,220);
        auto *layerTab=new QWidget(tabs);
        auto *layerLayout=new QVBoxLayout(layerTab);
        layerLayout->setContentsMargins(0,0,0,0);
        layerLayout->addWidget(layerSummary_);
        auto *layerBar=new QHBoxLayout;
        showLayer_=new QPushButton("Show Selected Layer",layerTab);
        showLayer_->setObjectName("f018ShowSelectedLayer");
        showAllLayers_=new QPushButton("Show All Layers",layerTab);
        showAllLayers_->setObjectName("f018ShowAllLayers");
        layerBar->addWidget(showLayer_);layerBar->addWidget(showAllLayers_);
        layerLayout->addLayout(layerBar);
        connect(layerSummary_,&QTreeWidget::currentItemChanged,this,[this]{refreshLayerNavigation();});
        connect(showLayer_,&QPushButton::clicked,this,[this]{navigateLayer(false);});
        connect(showAllLayers_,&QPushButton::clicked,this,[this]{navigateLayer(true);});
        tabs->addTab(layerTab,"Net Artwork Layer Summary");
        setLayerSummary({{"No Highlight"}});
        bar->addWidget(categoryBox_);bar->addWidget(query_);
        bar->addWidget(previous_);bar->addWidget(next_);bar->addWidget(cancel_);
        auto *indices=new QHBoxLayout;
        indices->addWidget(new QLabel("Parent",this));indices->addWidget(parentIndex_);
        indices->addWidget(new QLabel("Child",this));indices->addWidget(childIndex_);
        indices->addWidget(new QLabel("Start index",this));indices->addWidget(startIndex_);
        indices->addStretch();
        layout->addLayout(searchBar);
        layout->addLayout(highlightBar);layout->addWidget(highlightStatus_);
        connect(fields_,&QTreeWidget::currentItemChanged,this,[this]{
            ++referenceSelectionRevision_;
            const auto ref=selectedNet();
            // A different search row invalidates the old visual target. Object
            // picking outside the search category remains independent.
            if((!pendingHighlight_.isEmpty() && ref!=pendingHighlight_) ||
               (!highlightRequest_.isEmpty() && ref!=highlightRequest_) ||
               (!ref.isEmpty() && !committedHighlight_.isEmpty() && ref!=committedHighlight_))
                clearNetHighlight();
            controls();
        });
        connect(highlight_,&QPushButton::clicked,this,[this]{queueHighlight();});
        connect(clearHighlight_,&QPushButton::clicked,this,[this]{clearNetHighlight();controls();});
        connect(fitNet_,&QPushButton::clicked,this,[this]{
            if(highlightCommitted_ && selectedNet()==committedHighlight_ && fitHighlight_ && !fitHighlight_())
                highlightStatus_->setText(highlightName_+" / No visible stored Net Artwork to fit");
            controls();
        });
        connect(restoreNetView_,&QPushButton::clicked,this,[this]{
            if(!changed_ && !suspended_ && !stopping_ && highlightCommitted_ &&
               selectedNet()==committedHighlight_ && canRestoreNetView_ && canRestoreNetView_() &&
               restoreNetViewAction_)restoreNetViewAction_();
            controls();
        });
        layout->addLayout(bar);layout->addLayout(indices);layout->addWidget(status_);
        layout->addWidget(memberPageStatus_);
        auto *memberBar=new QHBoxLayout;
        memberBar->addWidget(showMemberLayer_);memberBar->addWidget(backToMembers_);memberBar->addWidget(backToSearch_);
        layout->addLayout(memberBar);
        connect(backToSearch_,&QPushButton::clicked,this,[this]{returnToSearch();});
        connect(backToMembers_,&QPushButton::clicked,this,[this]{returnToMembers();});
        layout->addWidget(navigationStatus_);layout->addWidget(tabs);
        connect(showMemberLayer_,&QPushButton::clicked,this,[this]{
            const auto ref=selectedMemberReference();
            if(ref.isEmpty() || !revealMember_)navigationStatus_->setText("Navigation unavailable / stale Net Member");
            else navigationStatus_->setText(revealMember_(ref,true));
            controls();
        });
        connect(netSearchText_,&QLineEdit::textChanged,this,[this]{searchInputsChanged();});
        connect(netSearchMode_,QOverload<int>::of(&QComboBox::currentIndexChanged),
                this,[this](int){searchInputsChanged();});
        connect(netSearch_,&QPushButton::clicked,this,[this]{queueNetSearch();});
        connect(netSearchText_,&QLineEdit::returnPressed,this,[this]{queueNetSearch();});
        connect(netClear_,&QPushButton::clicked,this,[this]{
            // Keep the active request snapshot until any in-flight reply drains.
            netSearchText_->clear();
            cancelSelection();
        });
        connect(categoryBox_,QOverload<int>::of(&QComboBox::currentIndexChanged),this,[this](int) {
            resetSearchPagination();resetMemberPagination();
            if(completing_)valid_=false;
            clearSearchReturn();
            startIndex_->setValue(0);
            nextOffset_=-1;clearDetails();
            status_->setText("Select Inspect to query the accepted snapshot");controls();
        });
        const auto resetPage=[this](int) {
            resetSearchPagination();resetMemberPagination();
            if(completing_)valid_=false;
            clearMemberReturn();
            nextOffset_=-1;clearDetails();
            if(categoryBox_->currentData()=="net-members:")status_->setText("Select Inspect to query the accepted snapshot");
            controls();
        };
        connect(parentIndex_,QOverload<int>::of(&QSpinBox::valueChanged),this,[this,resetPage](int index){
            if(index!=searchReturn_.reference.value("index").toInt(-1))clearSearchReturn();
            resetPage(index);
        });
        connect(childIndex_,QOverload<int>::of(&QSpinBox::valueChanged),this,resetPage);
        connect(startIndex_,QOverload<int>::of(&QSpinBox::valueChanged),this,resetPage);
        connect(fields_,&QTreeWidget::itemExpanded,this,[](QTreeWidgetItem *item){expandFields(item);});
        connect(fields_,&QTreeWidget::itemDoubleClicked,this,[this](QTreeWidgetItem *item,int){
            const auto ref=item->data(0,Qt::UserRole).value<QJsonObject>();
            if(ref.isEmpty() || completing_ || stopping_ || changed_ || suspended_)return;
            if(category_=="net-search" && ref.value("category")=="nets" &&
               ref.value("id").isObject()) {
                const auto index=ref.value("index").toInt(-1);
                if(index<0 || index>parentIndex_->maximum())return;
                const int row=fields_->indexOfTopLevelItem(item);
                if(!searchPageReady() ||
                   row<0 || row>=publishedMemberRefs_.size() ||
                   ref!=publishedMemberRefs_.at(row).toObject() ||
                   ref.value("id").toObject().value("kind")!="Net")return;
                const SearchReturn context{path_,digest_,document_,session_,generation_,
                    activeSearchText_,activeSearchMode_,offset_,ref,searchPageTrail_,searchPageTotal_};
                categoryBox_->setCurrentIndex(categoryBox_->findData("net-members:"));
                parentIndex_->setValue(index);
                searchReturn_=context;
                startPage(0);return;
            }
            if(category_.startsWith("net-members:"))inspectMember(item);
            else inspectSelection(ref);
        });
        connect(query_,&QPushButton::clicked,this,[this]{
            if(categoryBox_->currentData()=="net-search") {
                if(startIndex_->value()>0 && activeSearchText_==netSearchText_->text() &&
                   activeSearchMode_==netSearchMode_->currentData().toString() && !activeSearchText_.isEmpty()) {
                    resetSearchPagination();clearSearchReturn();startPage(startIndex_->value());
                } else queueNetSearch();
            } else {resetSearchPagination();resetMemberPagination();clearMemberReturn();startPage(startIndex_->value());}
        });
        connect(previous_,&QPushButton::clicked,this,[this]{
            if(categoryBox_->currentData()=="net-search")moveSearchPage(false);else moveMemberPage(false);
        });
        connect(next_,&QPushButton::clicked,this,[this]{
            if(categoryBox_->currentData()=="net-search")moveSearchPage(true);
            else if(categoryBox_->currentData()=="net-members:")moveMemberPage(true);
            else if(nextOffset_>=0){clearMemberReturn();startPage(nextOffset_);}
        });
        connect(cancel_,&QPushButton::clicked,this,[this]{
            pendingSelection_=QJsonObject();
            status_->setText("CANCELLED / inspection");invalidate();controls();
        });
        worker_=new QProcess(this);
        connectWorker();
        connect(&watcher_,&QFileSystemWatcher::fileChanged,this,[this](const QString &path){
            if(path!=path_)return;
            changed_=true;
            ++sourceWatchGeneration_;
            failSession("FAILED / Native file changed; reopen to revalidate");
        });
        publicationTimer_.setSingleShot(true);
        publicationTimer_.setTimerType(Qt::PreciseTimer);
        connect(&publicationTimer_,&QTimer::timeout,this,[this]{publishSlice();});
        timeout_.setSingleShot(true);
        connect(&timeout_,&QTimer::timeout,this,[this]{
            pendingSelection_=QJsonObject();
            status_->setText("FAILED / inspection timeout");invalidate();
            setLayerSummary({{"SESSION INVALIDATED"}});controls();
        });
        controls();
    }
    ~F012Inspector() override {
        QObject::disconnect(worker_,nullptr,this,nullptr);
        clearHighlightArtwork_={};revealMember_={};
        invalidate();
    }
    bool workerStopping() const {return stopping_ && worker_->state()!=QProcess::NotRunning;}
    qint64 inspectionWorkerPidForTest() const {return worker_->processId();}
    qsizetype inspectionBytesForTest() const {return lastBytes_;}
#ifdef BOARDSI_RUNTIME_TEST
    void beginF032ForTest(const QElapsedTimer &clock) {
        f032Clock_=clock;f032Active_=true;f032Overflow_=false;
        f032Events_=QJsonArray();f032Identity_=QJsonObject();
#if defined(Q_OS_WIN) && defined(Q_PROCESSOR_X86_64)
        for(auto &tick:f034Ticks_)tick=0;
        f034ResponseDigest_.clear();
        LARGE_INTEGER frequency{};
        f034Frequency_=QueryPerformanceFrequency(&frequency)?frequency.QuadPart:0;
#endif
    }
    QJsonObject endF032ForTest() {
        f032Active_=false;
        QJsonObject result{{"identity",f032Identity_},{"events",f032Events_},{"overflow",f032Overflow_},
                {"publication",publicationTimingForTest()}};
#if defined(Q_OS_WIN) && defined(Q_PROCESSOR_X86_64)
        const char *names[]={"send_begin","write_return","ready_read","first_collect","complete_collect","validate_end"};
        QJsonArray ticks;
        for(int i=0;i<6;++i)ticks.append(QJsonObject{{"event",QString::fromLatin1(names[i])},{"tick",QString::number(f034Ticks_[i])}});
        result["f034"]=QJsonObject{{"schema","boardsi-f034-gui-qpc-v1"},{"clock","windows-qpc"},
            {"frequency",QString::number(f034Frequency_)},{"marks",ticks},{"response_digest",f034ResponseDigest_},
            {"gui_pid",QString::number(QCoreApplication::applicationPid())},
            {"run",qEnvironmentVariable("GITHUB_RUN_ID")},{"attempt",qEnvironmentVariable("GITHUB_RUN_ATTEMPT")},
            {"job",qEnvironmentVariable("GITHUB_JOB")},{"runner",qEnvironmentVariable("RUNNER_NAME")}};
#endif
        return result;
    }
    QJsonObject publicationTimingForTest() const {
        return {{"prepare_ms",publicationPrepareMs_},{"max_slice_ms",maxPublicationSliceMs_},
                {"slices",publicationSlices_}};
    }
    bool publishingForTest() const {return publishing_;}
    void setMemberReturnFaultForTest(int fault) {memberReturnFault_=fault;}
    void setMemberPageFaultForTest(int fault) {memberPageFault_=fault;}
    void setSearchPageFaultForTest(int fault) {searchPageFault_=fault;}
    void setCancelledMemberTotalFaultForTest() {cancelledMemberTotalFaultForTest_=true;}
    int memberReceiptsForTest() const {return memberReceiptsForTest_;}
    int memberPublicationsForTest() const {return memberPublicationsForTest_;}
    int searchDispatchesForTest() const {return searchDispatchesForTest_;}
    QJsonObject cancelledMemberReceiptForTest() const {return cancelledMemberReceiptForTest_;}
    void setCancelledSearchTotalFaultForTest() {cancelledSearchTotalFaultForTest_=true;}
    int searchReceiptsForTest() const {return searchReceiptsForTest_;}
    int searchPublicationsForTest() const {return searchPublicationsForTest_;}
    QJsonObject cancelledSearchReceiptForTest() const {return cancelledSearchReceiptForTest_;}
    bool searchPendingForTest() const {return !pendingSearchText_.isEmpty() || !pendingSelection_.isEmpty() || !pendingHighlight_.isEmpty();}
    static bool searchTrailBoundForTest() {
        QList<int> trail;
        for(int i=0;i<=maxMemberPageTrail_;++i)recordSearchOffset(trail,i);
        if(trail.size()!=maxMemberPageTrail_ || trail.front()!=1 || trail.back()!=maxMemberPageTrail_)return false;
        for(int i=maxMemberPageTrail_;i>0;--i)if(trail.takeLast()!=i)return false;
        return trail.isEmpty();
    }
    void holdPublicationForTest(bool hold) {holdPublicationForTest_=hold;}
    void setInspectionTimeoutForTest(int ms) {if(!completing_ && ms>=20 && ms<=60000)timeoutMs_=ms;}
    void killInspectionWorkerForTest() {if(worker_->state()!=QProcess::NotRunning)worker_->kill();}
    bool inspectionIdleForTest() const {return !completing_ && worker_->state()==QProcess::NotRunning;}
    bool inspectionSessionReadyForTest() const {return ready_ && !changed_ && worker_->state()==QProcess::Running;}
    qsizetype highlightMaxBytesForTest() const {return highlightMaxBytes_;}
    bool highlightInFlightForTest() const {return completing_ && !highlightRequest_.isEmpty();}
    bool highlightPendingForTest() const {return !pendingHighlight_.isEmpty();}
    void afterHighlightBatchForTest(std::function<void()> hook) {afterHighlightBatchForTest_=std::move(hook);}
    void setCancelledHighlightFaultForTest(int fault) {cancelledHighlightFaultForTest_=fault;}
    int highlightFramesForTest() const {return highlightFramesForTest_;}
    int highlightCommitsForTest() const {return highlightCommitsForTest_;}
#endif
    void setNetHighlightCallbacks(std::function<bool()> begin,
                                  std::function<bool(const QJsonArray &)> append,
                                  std::function<QString(int)> commit,
                                  std::function<void()> clear,
                                  std::function<bool()> fit,
                                  std::function<bool()> canRestore,
                                  std::function<void()> restore) {
        beginHighlight_=std::move(begin);appendHighlight_=std::move(append);
        commitHighlight_=std::move(commit);clearHighlightArtwork_=std::move(clear);
        fitHighlight_=std::move(fit);
        canRestoreNetView_=std::move(canRestore);restoreNetViewAction_=std::move(restore);
        controls();
    }
    void setLayerNavigation(std::function<bool(const QString &)> apply) {
        applyLayer_=std::move(apply);refreshLayerNavigation();
    }
    void setLayerSummary(const QList<QStringList> &rows,const QStringList &identities={},
                         const QString &activeLayer={}) {
        const QSignalBlocker block(layerSummary_);
        layerSummary_->clear();
        layerSummaryValid_=!identities.isEmpty() && rows.size()>=identities.size()+2;
        QTreeWidgetItem *active=nullptr;
        for(qsizetype i=0;i<rows.size();++i) {
            auto *item=new QTreeWidgetItem(layerSummary_,rows.at(i));
            if(layerSummaryValid_ && i<identities.size()) {
                item->setData(0,Qt::UserRole,identities.at(i));
                if(identities.at(i)==activeLayer)active=item;
            } else item->setFlags(item->flags() & ~Qt::ItemIsSelectable);
        }
        layerSummary_->setCurrentItem(active);
        refreshLayerNavigation();
    }
    void refreshHighlightStatus(const QString &message) {
        if(highlightCommitted_)highlightStatus_->setText(highlightName_+" / "+message);
    }
    void setMemberLayerNavigation(std::function<QString(const QJsonObject &,bool)> reveal) {
        revealMember_=std::move(reveal);refreshMemberNavigation();
    }
    void refreshMemberLayerNavigation() {refreshMemberNavigation();}
    // Only a current published search/assignment row can authorize a reference edit.
    QString referenceSelectionToken() const {
        return document_+":"+session_+":"+generation_+":"+QString::number(referenceSelectionRevision_);
    }
    QJsonObject selectedReferenceRow() const {
        if(!ready_ || changed_ || suspended_ || stopping_ || completing_ || publishing_ ||
           path_.isEmpty() || !worker_ || worker_->state()!=QProcess::Running ||
           !pendingSelection_.isEmpty() || !pendingSearchText_.isEmpty() ||
           !selection_.isEmpty() || publishedCategory_!=category_)return {};
        if(category_=="net-search") {
            if(!searchPageReady() || selectedNet().isEmpty())return {};
        } else if(category_!="reference-nets" || categoryBox_->currentData()!="reference-nets")return {};
        auto *item=fields_->currentItem();
        if(!item)return {};
        const int index=fields_->indexOfTopLevelItem(item);
        if(index<0 || index>=publishedMemberRefs_.size())return {};
        const auto row=item->data(0,Qt::UserRole+2).value<QJsonObject>();
        const auto ref=row.value("reference").toObject();
        if(ref!=publishedMemberRefs_.at(index).toObject() ||
           ref!=item->data(0,Qt::UserRole).value<QJsonObject>() ||
           ref.value("category")!="nets" || ref.value("id").toObject().value("kind")!="Net" ||
           !row.value("reference_assigned").isBool())return {};
        return row;
    }
    QJsonObject selectedSignalDefinitionRow() const {
        if(!ready_ || changed_ || suspended_ || stopping_ || completing_ || publishing_ ||
           path_.isEmpty() || !worker_ || worker_->state()!=QProcess::Running ||
           !pendingSelection_.isEmpty() || !pendingSearchText_.isEmpty() ||
           !selection_.isEmpty() || category_!="signal-definitions" ||
           publishedCategory_!=category_ || categoryBox_->currentData()!=category_)return {};
        auto *item=fields_->currentItem();
        if(!item)return {};
        const int index=fields_->indexOfTopLevelItem(item);
        if(index<0 || index>=publishedMemberRefs_.size())return {};
        const auto row=item->data(0,Qt::UserRole+2).value<QJsonObject>();
        return row==publishedMemberRefs_.at(index).toObject()?row:QJsonObject();
    }
    QJsonObject selectedConnectivityNodeRow() const {
        if(!ready_ || changed_ || suspended_ || stopping_ || completing_ || publishing_ ||
           path_.isEmpty() || !worker_ || worker_->state()!=QProcess::Running ||
           !pendingSelection_.isEmpty() || !pendingSearchText_.isEmpty() ||
           !selection_.isEmpty() || category_!="connectivity-nodes" ||
           publishedCategory_!=category_ || categoryBox_->currentData()!=category_)return {};
        auto *item=fields_->currentItem();
        if(!item)return {};
        const int index=fields_->indexOfTopLevelItem(item);
        if(index<0 || index>=publishedMemberRefs_.size())return {};
        const auto row=item->data(0,Qt::UserRole+2).value<QJsonObject>();
        const auto ref=row.value("reference").toObject();
        return ref==publishedMemberRefs_.at(index).toObject() &&
            ref==item->data(0,Qt::UserRole).value<QJsonObject>() &&
            ref.value("category")=="connectivity-nodes" &&
            ref.value("id").toObject().value("kind")=="Node" ? row : QJsonObject();
    }
    QJsonObject selectedPortConfigurationRow() const {
        if(!ready_ || changed_ || suspended_ || stopping_ || completing_ || publishing_ ||
           path_.isEmpty() || !worker_ || worker_->state()!=QProcess::Running ||
           !pendingSelection_.isEmpty() || !pendingSearchText_.isEmpty() ||
           !selection_.isEmpty() || category_!="port-configurations" ||
           publishedCategory_!=category_ || categoryBox_->currentData()!=category_)return {};
        auto *item=fields_->currentItem();
        if(!item)return {};
        const int index=fields_->indexOfTopLevelItem(item);
        if(index<0 || index>=publishedMemberRefs_.size())return {};
        const auto row=item->data(0,Qt::UserRole+2).value<QJsonObject>();
        return row==publishedMemberRefs_.at(index).toObject()?row:QJsonObject();
    }
    QString portSelectionToken() const {
        return document_+":"+session_+":"+generation_+":"+QString::number(referenceSelectionRevision_);
    }
    QJsonObject selectedFrequencySweepRow() const {
        if(!ready_ || changed_ || suspended_ || stopping_ || completing_ || publishing_ ||
           path_.isEmpty() || !worker_ || worker_->state()!=QProcess::Running ||
           !pendingSelection_.isEmpty() || !pendingSearchText_.isEmpty() ||
           !selection_.isEmpty() || category_!="frequency-sweep" ||
           publishedCategory_!=category_ || categoryBox_->currentData()!=category_)return {};
        auto *item=fields_->currentItem();
        if(!item)return {};
        const int index=fields_->indexOfTopLevelItem(item);
        if(index<0 || index>=publishedMemberRefs_.size())return {};
        const auto row=item->data(0,Qt::UserRole+2).value<QJsonObject>();
        return row==publishedMemberRefs_.at(index).toObject()?row:QJsonObject();
    }
    int frequencySweepProfileCount() const {
        if(!ready_ || changed_ || suspended_ || stopping_ || completing_ || publishing_ ||
           path_.isEmpty() || !worker_ || worker_->state()!=QProcess::Running ||
           !pendingSelection_.isEmpty() || !pendingSearchText_.isEmpty() || !selection_.isEmpty() ||
           category_!="frequency-sweep" || publishedCategory_!=category_ ||
           categoryBox_->currentData()!=category_ ||
           publishedMemberRefs_.size()!=fields_->topLevelItemCount())return -1;
        return publishedMemberRefs_.size();
    }
    QString frequencySelectionToken() const {
        return document_+":"+session_+":"+generation_+":"+category_+":"+QString::number(referenceSelectionRevision_);
    }
    void setSnapshotContextChanged(std::function<void()> cb) {snapshotContextChanged_=std::move(cb);}
    QString snapshotCategory() const {return categoryBox_->currentData().toString();}
    quint64 sourceWatchGeneration() const {
        return sourceWatchGeneration_;
    }
    bool sourceWatchValid() const {
        return !path_.isEmpty() && !changed_;
    }
#ifdef BOARDSI_RUNTIME_TEST
    void invalidateSourceWatchForTest() {
        changed_=true;
        ++sourceWatchGeneration_;
        failSession("FAILED / Native file changed; reopen to revalidate");
    }
#endif

    // Only an accepted, current Material page can authorize an edit.
    QString materialSelectionToken() const {
        return document_+":"+session_+":"+generation_;
    }
    QJsonObject selectedMaterial() const {
        if(!ready_ || changed_ || suspended_ || stopping_ || completing_ || publishing_ ||
           path_.isEmpty() || !worker_ || worker_->state()!=QProcess::Running ||
           !pendingSelection_.isEmpty() || !pendingSearchText_.isEmpty() ||
           categoryBox_->currentData()!="materials" || category_!="materials" ||
           publishedCategory_!="materials" || !selection_.isEmpty())return {};
        auto *item=fields_->currentItem();
        if(!item || fields_->indexOfTopLevelItem(item)<0)return {};
        const auto row=item->data(0,Qt::UserRole+2).value<QJsonObject>();
        const auto id=row.value("meta").toObject().value("id").toObject();
        if(id.value("kind")!="Material" || !id.value("source_index").isDouble() ||
           row.value("dk").toObject().value("state")=="CONFIRMED" ||
           row.value("df").toObject().value("state")=="CONFIRMED")return {};
        return row;
    }
    // F037: a complete accepted Layers page is required to check every
    // downstream Z. Incomplete pages cannot authorize a thickness edit.
    QJsonObject selectedDielectricLayer() const {
        if(!ready_ || changed_ || suspended_ || stopping_ || completing_ || publishing_ ||
           path_.isEmpty() || !worker_ || worker_->state()!=QProcess::Running ||
           !pendingSelection_.isEmpty() || !pendingSearchText_.isEmpty() ||
           categoryBox_->currentData()!="layers" || category_!="layers" ||
           publishedCategory_!="layers" || !selection_.isEmpty() ||
           offset_!=0 || nextOffset_>=0)return {};
        auto *item=fields_->currentItem();
        if(!item || fields_->indexOfTopLevelItem(item)<0)return {};
        const auto row=item->data(0,Qt::UserRole+2).value<QJsonObject>();
        const auto id=row.value("meta").toObject().value("id").toObject();
        const auto kind=row.value("kind").toString();
        const auto thicknessState=row.value("thickness_m").toObject().value("state").toString();
        if(id.value("kind")!="Layer" || !id.value("source_index").isDouble() ||
           (kind!="Dielectric(Core)" && kind!="Dielectric(Prepreg)" && kind!="Dielectric(Other)") ||
           (thicknessState!="MISSING" && thicknessState!="ASSUMED") ||
           !row.value("order").isDouble())return {};
        const auto order=row.value("order").toDouble();
        for(int i=0;i<fields_->topLevelItemCount();++i) {
            const auto other=fields_->topLevelItem(i)->data(0,Qt::UserRole+2).value<QJsonObject>();
            if(!other.value("order").isDouble())return {};
            if(other.value("order").toDouble()>order &&
               other.value("z_m").toObject().value("state")!="MISSING")return {};
        }
        return row;
    }
    // F038: a complete accepted Layers page authorizes exact Worker-side
    // downstream Z reconstruction. Confirmed Z conflicts are decided by the
    // Canonical Worker, never inferred from the displayed page.
    QJsonObject selectedLayerForReflow(bool copper) const {
        if(!ready_ || changed_ || suspended_ || stopping_ || completing_ || publishing_ ||
           path_.isEmpty() || !worker_ || worker_->state()!=QProcess::Running ||
           !pendingSelection_.isEmpty() || !pendingSearchText_.isEmpty() ||
           categoryBox_->currentData()!="layers" || category_!="layers" ||
           publishedCategory_!="layers" || !selection_.isEmpty() ||
           offset_!=0 || nextOffset_>=0 || fields_->topLevelItemCount()<1 ||
           fields_->topLevelItemCount()>128)return {};
        QSet<qint64> orders;
        for(int i=0;i<fields_->topLevelItemCount();++i) {
            const auto other=fields_->topLevelItem(i)->data(0,Qt::UserRole+2).value<QJsonObject>();
            const auto id=other.value("meta").toObject().value("id").toObject();
            const double rawOrder=other.value("order").toDouble(-1);
            if(id.value("kind")!="Layer" || !id.value("source_index").isDouble() ||
               !std::isfinite(rawOrder) || rawOrder<0 || std::floor(rawOrder)!=rawOrder ||
               rawOrder>4294967295.0 || orders.contains(qint64(rawOrder)))return {};
            orders.insert(qint64(rawOrder));
        }
        auto *item=fields_->currentItem();
        if(!item || fields_->indexOfTopLevelItem(item)<0)return {};
        const auto row=item->data(0,Qt::UserRole+2).value<QJsonObject>();
        const auto id=row.value("meta").toObject().value("id").toObject();
        const auto kind=row.value("kind").toString();
        const auto thicknessState=row.value("thickness_m").toObject().value("state").toString();
        const auto zState=row.value("z_m").toObject().value("state").toString();
        if(id.value("kind")!="Layer" || !id.value("source_index").isDouble() ||
           (copper ? kind!="Copper" : (kind!="Dielectric(Core)" && kind!="Dielectric(Prepreg)" && kind!="Dielectric(Other)")) ||
           (thicknessState!="MISSING" && thicknessState!="ASSUMED") ||
           zState=="MISSING" || !row.value("order").isDouble())return {};
        return row;
    }
    QJsonObject selectedDielectricLayerForReflow() const {return selectedLayerForReflow(false);}
    QJsonObject selectedCopperLayerForReflow() const {return selectedLayerForReflow(true);}
    int completeLayerCountForReflow() const {
        if(!ready_ || changed_ || suspended_ || stopping_ || completing_ || publishing_ ||
           path_.isEmpty() || !worker_ || worker_->state()!=QProcess::Running ||
           !pendingSelection_.isEmpty() || !pendingSearchText_.isEmpty() ||
           categoryBox_->currentData()!="layers" || category_!="layers" ||
           publishedCategory_!="layers" || !selection_.isEmpty() ||
           offset_!=0 || nextOffset_>=0)return 0;
        return fields_->topLevelItemCount();
    }
    void setObjectNavigation(std::function<QString(const QJsonObject &)> navigate) {
        navigateObject_=std::move(navigate);
    }
    void inspectSelection(const QJsonObject &selection) {
        resetSearchPagination();resetMemberPagination();
        clearSearchReturn();
        if(path_.isEmpty() || changed_ || suspended_)return;
        if(!highlightRequest_.isEmpty())clearNetHighlight();
        pendingSearchText_.clear();pendingSearchMode_.clear();
        // Every selection transition invalidates any superseded selection result,
        // including an empty or multi-selection. Keep at most the newest request.
        pendingSelection_=QJsonObject();
        nextOffset_=-1;clearDetails();
        const auto category=selection.value("category").toString();
        const int index=selection.value("index").toInt(-1);
        if(index>=0 && categoryBox_->findData(category)>=0)
            pendingSelection_=selection;
        status_->setText(pendingSelection_.isEmpty()?"No single supported object selected":
                         "RUNNING / latest artwork selection");
        // Drain the sole in-flight result without publishing it. A superseded
        // selection never triggers another full Native load in a healthy session.
        if(completing_)valid_=false;
        startPendingSelection();
        controls();
    }
    void cancelSelection() {
        resetSearchPagination();resetMemberPagination();
        clearSearchReturn();
        clearNetHighlight();
        pendingSearchText_.clear();pendingSearchMode_.clear();
        pendingSelection_=QJsonObject();
        nextOffset_=-1;clearDetails();
        if(completing_)valid_=false;
        status_->setText("Inspection selection cleared");controls();
    }
    void setDocument(const QString &path,const QString &digest) {
        pendingSelection_=QJsonObject();
        invalidate();
        document_=QUuid::createUuid().toString(QUuid::Id128);
        watchAcceptedPath(path,digest);
        controls();
    }
    void adoptSession(QProcess *incoming,const QString &path,const QString &digest,
                      const QString &document,const QString &session,const QString &generation) {
        clearSearchReturn();
        clearNetHighlight();restoreSearchPage();
        abortPublication();
        pendingSelection_=QJsonObject();timeout_.stop();
        valid_=false;completing_=false;stopping_=false;restartForFault_=false;
        output_.clear();document_=document;session_=session;generation_=generation;
        replaceWorker(incoming);
        ready_=worker_->state()==QProcess::Running;
        watchAcceptedPath(path,digest);
        if(changed_)invalidate();
        controls();
    }
    void suspend(bool suspended) {
        if(suspended_==suspended)return;
        suspended_=suspended;
        if(suspended) {
            // Even a completed page is invalid as a selection display once
            // a Native operation starts; its old scene may stay interactive.
            pendingSelection_=QJsonObject();
            invalidate();nextOffset_=-1;clearDetails();
            status_->setText("Inspection suspended during Native operation");
        } else {
            status_->setText(path_.isEmpty()?"No accepted Native document":
                             changed_?"FAILED / Native file changed; reopen to revalidate":
                             "Select Inspect to query the accepted snapshot");
        }
        controls();
    }
};

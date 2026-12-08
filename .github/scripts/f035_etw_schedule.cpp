// F035 independent, read-only ETL extraction. Retain only the target GUI
// thread's scheduling events and lifetime, never unrelated payloads.
// Classic Thread_V2 schema: Microsoft Learn CSwitch / ReadyThread / TypeGroup1.
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <evntrace.h>
#include <evntcons.h>
#include <tdh.h>
#include <cstdio>
#include <cstdlib>
#include <cstdint>
#include <cstring>
#include <limits>
#include <climits>
#include <cwchar>
#include <vector>
#include <algorithm>
#include <map>
#include <tuple>
#pragma comment(lib,"advapi32.lib")
#pragma comment(lib,"tdh.lib")

static const GUID threadGuid={0x3d6fa8d1,0xfe05,0x11d0,{0x9d,0xda,0,0xc0,0x4f,0xd7,0xba,0x7c}};
struct Record {
    long long qpc;
    unsigned opcode,version,tid,pid,oldState,flags;
};
struct Context {
    unsigned tid;
    long long lo,hi;
    unsigned long long switches=0,readies=0,unsupported=0,decodeErrors=0;
    bool overflow=false;
    long long first=LLONG_MAX,last=0;
    std::vector<Record> records;
    std::map<std::tuple<unsigned,unsigned,unsigned>,unsigned long long> schemas;
};
static uint32_t u32(const BYTE *p) { uint32_t v; std::memcpy(&v,p,4); return v; }
static bool property(PEVENT_RECORD event,const wchar_t *name,void *out,ULONG bytes) {
    PROPERTY_DATA_DESCRIPTOR d{};
    d.PropertyName=reinterpret_cast<ULONGLONG>(name);
    d.ArrayIndex=ULONG_MAX;
    ULONG size=0;
    if(TdhGetPropertySize(event,0,nullptr,1,&d,&size)!=ERROR_SUCCESS || size!=bytes)return false;
    return TdhGetProperty(event,0,nullptr,1,&d,bytes,static_cast<PBYTE>(out))==ERROR_SUCCESS;
}
static void WINAPI observe(PEVENT_RECORD event) {
    auto *c=static_cast<Context *>(event->UserContext);
    if(!IsEqualGUID(event->EventHeader.ProviderId,threadGuid))return;
    const auto op=event->EventHeader.EventDescriptor.Opcode;
    const auto version=event->EventHeader.EventDescriptor.Version;
    const auto t=event->EventHeader.TimeStamp.QuadPart;
    if(t<=0)return;
    c->first=(std::min)(c->first,t); c->last=(std::max)(c->last,t);
    const auto *p=static_cast<const BYTE *>(event->UserData);
    const auto len=event->UserDataLength;
    Record r{t,op,version,c->tid,0,0,0};
    if((op==36 || op==50) && t>=c->lo && t<=c->hi)
        ++c->schemas[{op,version,len}];
    if(op==36) {
        ++c->switches;
        if(t<c->lo || t>c->hi)return;
        // Decode by the actual event's registered schema, including newer
        // versions; every event in the interval must have verifiable IDs.
        // Never discard an unknown schema before excluding the target TID.
        uint32_t next=0,old=0;
        if(!p || len<8 || !property(event,L"NewThreadId",&next,4) ||
           !property(event,L"OldThreadId",&old,4)){
            ++c->unsupported;return;
        }
        if(next!=u32(p) || old!=u32(p+4)){++c->decodeErrors;return;}
        if(next!=c->tid && old!=c->tid)return;
        BYTE state=0;
        if(!property(event,L"OldThreadState",&state,1) ||
           len<15 || state!=p[14] || next==old){
            ++c->decodeErrors;return;
        }
        r.opcode=next==c->tid?136:236; r.oldState=state;
    } else if(op==50) {
        ++c->readies;
        if(t<c->lo || t>c->hi)return;
        if(version!=2 || !p || len!=8){++c->unsupported;return;}
        if(u32(p)!=c->tid)return;
        uint32_t id=0; BYTE flags=0;
        if(!property(event,L"TThreadId",&id,4) || !property(event,L"Flag",&flags,1) ||
           id!=c->tid || flags!=p[6]){++c->decodeErrors;return;}
        r.flags=flags;
    } else if(op==1 || op==2 || op==3 || op==4) {
        // Lifecycle data is decoded by field name, not header PID/TID.
        uint32_t id=0,pid=0;
        if(!property(event,L"TThreadId",&id,4) || !property(event,L"ProcessId",&pid,4)){
            ++c->decodeErrors;return;
        }
        if(id!=c->tid)return;
        r.pid=pid;
    } else return;
    if(c->records.size()>=8192){c->overflow=true;return;}
    c->records.push_back(r);
}
int wmain(int argc,wchar_t **argv) {
    if(argc!=5)return 2;
    wchar_t *tail=nullptr;
    const auto id=wcstoul(argv[2],&tail,10);
    if(!id || *tail)return 2;
    const auto lo=wcstoll(argv[3],&tail,10);
    if(lo<=0 || *tail)return 2;
    const auto hi=wcstoll(argv[4],&tail,10);
    if(hi<=lo || *tail)return 2;
    Context c{}; c.tid=id;c.lo=lo;c.hi=hi;
    EVENT_TRACE_LOGFILEW log{};
    log.LogFileName=argv[1];
    log.ProcessTraceMode=PROCESS_TRACE_MODE_EVENT_RECORD|PROCESS_TRACE_MODE_RAW_TIMESTAMP;
    log.EventRecordCallback=observe;
    log.Context=&c;
    TRACEHANDLE handle=OpenTraceW(&log);
    if(handle==INVALID_PROCESSTRACE_HANDLE){
        std::fprintf(stderr,"OpenTraceW error %lu\n",GetLastError());return 3;
    }
    const auto status=ProcessTrace(&handle,1,nullptr,nullptr);
    CloseTrace(handle);
    const auto &h=log.LogfileHeader;
    std::printf("{\"kind\":\"header\",\"clock\":%lu,\"frequency\":%lld,\"events_lost\":%lu,\"buffers_lost\":%lu,\"mode\":%lu,\"process_status\":%lu,\"tid\":%u,\"first_qpc\":%lld,\"last_qpc\":%lld,\"switches\":%llu,\"readies\":%llu,\"unsupported\":%llu,\"decode_errors\":%llu,\"overflow\":%s}\n",
        h.ReservedFlags,h.PerfFreq.QuadPart,h.EventsLost,h.BuffersLost,h.LogFileMode,status,c.tid,c.first,c.last,c.switches,c.readies,c.unsupported,c.decodeErrors,c.overflow?"true":"false");
    std::stable_sort(c.records.begin(),c.records.end(),[](const Record &a,const Record &b){return a.qpc<b.qpc;});
    for(const auto &r:c.records) {
        std::printf("{\"kind\":\"event\",\"qpc\":%lld,\"opcode\":%u,\"version\":%u,\"tid\":%u,\"pid\":%u,\"old_state\":%u,\"flags\":%u}\n",
            r.qpc,r.opcode,r.version,r.tid,r.pid,r.oldState,r.flags);
    }
    // Preserve only aggregate schema identity/counts, not unrelated payloads.
    for(const auto &entry:c.schemas)
        std::fprintf(stderr,"schema opcode=%u version=%u bytes=%u count=%llu\n",
            std::get<0>(entry.first),std::get<1>(entry.first),std::get<2>(entry.first),entry.second);
    return status==ERROR_SUCCESS?0:4;
}

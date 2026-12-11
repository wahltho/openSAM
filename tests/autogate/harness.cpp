// Offline XPLM harness. No simulator, files in X-Plane, rendering or network.
#include <algorithm>
#include <cmath>
#include <cstring>
#include <cstdlib>
#include <iomanip>
#include <iostream>
#include <map>
#include <memory>
#include <stdexcept>
#include <string>
#include <vector>
#include "XPLMPlugin.h"
#include "XPLMDataAccess.h"
#include "XPLMProcessing.h"
#include "XPLMUtilities.h"
#include "XPLMDisplay.h"
#include "compat.h"

static bool host_operational=true;
static bool audio_moving;
static XPLMFlightLoop_f current_callback;
extern "C" {
int XPluginStart(char*, char*, char*);
void XPluginStop();
int XPluginEnable();
void XPluginDisable();
void XPluginReceiveMessage(XPLMPluginID, int, void*);
// Upstream sound.c's NO_OPENAL branch, without bringing any audio runtime in.
XPLMDataRef ref_audio, ref_paused, ref_view_external;
float initsoundcallback(float,float,int,void*) { return 0; }
float alertcallback(float,float,int,void*) { return 0; }
void closesound() {}
void playalert() {}
void stopalert() {}
void ag_audio_update(float,float,float,int moving) { audio_moving=moving; }
void ag_audio_stop() { audio_moving=false; }
int ag_host_operational() { return host_operational; }
}

struct Ref {
    std::string name, bytes;
    double value{};
    XPLMGetDataf_f f{};
    XPLMGetDatai_f i{};
    XPLMGetDatavi_f a{};
    void *context{};
    bool active{true}, custom{};
    int owner{99};
};
struct Loop { XPLMFlightLoop_f fn; void *context; bool active; bool registered; };
struct Plugin { int id; std::string name, signature; };
static std::map<std::string,Ref*> refs;
static std::vector<std::unique_ptr<Ref>> storage;
static std::vector<Loop> loops;
static std::vector<Plugin> plugins;
static int registrations, registration_failure=-1, position_writes, next_id=2;
static int checks;
static std::string log_text;

static Ref* make(const std::string& name, bool custom=false) {
    storage.push_back(std::make_unique<Ref>());
    Ref *r=storage.back().get(); r->name=name; r->custom=custom;
    refs[name]=r; return r;
}
static void require(bool ok, const std::string& why) {
    ++checks;
    if (!ok) throw std::runtime_error(why);
}
static XPLMDataRef dr(const std::string& name) { return XPLMFindDataRef(name.c_str()); }
static void set(const std::string& name,double v) { refs.at(name)->value=v; }
static int live_refs() {
    return std::count_if(storage.begin(),storage.end(),[](auto& r){ return r->custom && r->active; });
}
static int live_loops() {
    return std::count_if(loops.begin(),loops.end(),[](auto& l){ return l.active; });
}
static int registered_loops() {
    return std::count_if(loops.begin(),loops.end(),[](auto& l){ return l.registered; });
}
static void pump() {
    for (auto& l:loops) if(l.active) {
        current_callback=l.fn;
        float interval=l.fn(0.1f,0.1f,1,l.context);
        current_callback=nullptr;
        if(interval==0) l.active=false; // SDK: zero suspends, does not unregister
    }
}
extern "C" {
XPLMDataRef XPLMFindDataRef(const char* name) {
    auto it=refs.find(name); return it==refs.end() ? nullptr : (XPLMDataRef)it->second;
}
int XPLMIsDataRefGood(XPLMDataRef data) { return data && ((Ref*)data)->active; }
void XPLMGetDataRefInfo(XPLMDataRef data,XPLMDataRefInfo_t* info) {
    auto*r=(Ref*)data; if(info) { info->owner=r->owner; info->name=r->name.c_str(); }
}
float XPLMGetDataf(XPLMDataRef data) {
    auto*r=(Ref*)data; if(!r || !r->active) return 0;
    return r->f ? r->f(r->context) : (float)r->value;
}
double XPLMGetDatad(XPLMDataRef data) { auto*r=(Ref*)data; return r && r->active ? r->value : 0; }
int XPLMGetDatai(XPLMDataRef data) {
    auto*r=(Ref*)data; if(!r || !r->active) return 0;
    return r->i ? r->i(r->context) : (int)r->value;
}
int XPLMGetDatab(XPLMDataRef data,void* out,int offset,int size) {
    auto*r=(Ref*)data; if(!r || offset<0) return 0;
    if(!out) return (int)r->bytes.size();
    int n=std::max(0,std::min(size,(int)r->bytes.size()-offset));
    std::memcpy(out,r->bytes.data()+std::min(offset,(int)r->bytes.size()),n); return n;
}
int XPLMGetDatavi(XPLMDataRef data,int* out,int offset,int size) {
    auto*r=(Ref*)data; return r && r->active && r->a ? r->a(r->context,out,offset,size) : 0;
}
void XPLMSetDataf(XPLMDataRef data,float v) { ++position_writes; ((Ref*)data)->value=v; }
void XPLMDebugString(const char* text) { log_text+=text; }
void XPLMEnableFeature(const char*,int) {}
void XPLMDestroyWindow(XPLMWindowID) {}
XPLMPluginID XPLMGetMyID() { return 1; }
int XPLMCountPlugins() { return (int)plugins.size(); }
XPLMPluginID XPLMGetNthPlugin(int n) { return plugins.at(n).id; }
void XPLMGetPluginInfo(XPLMPluginID id,char* name,char* path,char* signature,char* description) {
    auto p=std::find_if(plugins.begin(),plugins.end(),[&](auto& p){return p.id==id;});
    if(name) std::strcpy(name,p->name.c_str());
    if(signature) std::strcpy(signature,p->signature.c_str());
    if(description) std::strcpy(description,"test");
    if(path) std::strcpy(path,"/X-Plane/Resources/plugins/AutoGate/64/mac.xpl");
}
void XPLMRegisterFlightLoopCallback(XPLMFlightLoop_f fn,float,void* context) {
    require(std::none_of(loops.begin(),loops.end(),[&](auto& l){ return l.registered && l.fn==fn && l.context==context; }),"SDK: no duplicate flight loop registration");
    loops.push_back({fn,context,true,true});
}
void XPLMUnregisterFlightLoopCallback(XPLMFlightLoop_f fn,void* context) {
    require(fn!=current_callback,"SDK: flight loop must not unregister itself");
    for(auto& l:loops) if(l.fn==fn && l.context==context) l.active=l.registered=false;
}
void XPLMSetFlightLoopCallbackInterval(XPLMFlightLoop_f,float,int,void*) {}
XPLMDataRef XPLMRegisterDataAccessor(const char* name,XPLMDataTypeID,int,
    XPLMGetDatai_f i,XPLMSetDatai_f,XPLMGetDataf_f f,XPLMSetDataf_f,
    XPLMGetDatad_f,XPLMSetDatad_f,XPLMGetDatavi_f a,XPLMSetDatavi_f,
    XPLMGetDatavf_f,XPLMSetDatavf_f,XPLMGetDatab_f,XPLMSetDatab_f,void* read,void*) {
    if(registrations++==registration_failure) return nullptr;
    // Re-registering an orphan reuses the SDK handle.
    Ref*r=refs.count(name) ? refs.at(name) : make(name,true);
    r->active=true; r->custom=true; r->owner=1;
    r->i=i; r->f=f; r->a=a; r->context=read; return (XPLMDataRef)r;
}
void XPLMUnregisterDataAccessor(XPLMDataRef data) {
    Ref*r=(Ref*)data; r->active=false;
    // XPLM retains the name/handle as an orphan until it is re-registered.
}
}
static const std::string gate="marginal.org.uk/autogate/", dgs_prefix="marginal.org.uk/dgs/";
static float gf(const std::string& name) { return XPLMGetDataf(dr(gate+name)); }
static float df(const std::string& name) { return XPLMGetDataf(dr(dgs_prefix+name)); }
static int di(const std::string& name) { return XPLMGetDatai(dr(dgs_prefix+name)); }
static void object(float x=1000,float y=0,float z=1000,float h=0) {
    set("sim/graphics/animation/draw_object_x",x); set("sim/graphics/animation/draw_object_y",y);
    set("sim/graphics/animation/draw_object_z",z); set("sim/graphics/animation/draw_object_psi",h);
}
static void plane(float local_z,float local_x=0) {
    set("sim/flightmodel/position/local_x",1000+local_x);
    set("sim/flightmodel/position/local_y",5.8);
    set("sim/flightmodel/position/local_z",1010+local_z);
}
static void time_at(float t) { set("sim/time/total_running_time_sec",t); }
static void defaults() {
    refs.clear(); storage.clear(); loops.clear(); plugins={{1,"openSAM","openSAM.hotbso"}};
    registrations=position_writes=0; registration_failure=-1; log_text.clear();
    host_operational=true; audio_moving=false; current_callback=nullptr;
    for (auto n:{"sim/flightmodel/position/local_x","sim/flightmodel/position/local_y","sim/flightmodel/position/local_z",
        "sim/flightmodel/position/psi","sim/cockpit2/switches/beacon_on","sim/graphics/animation/draw_object_x",
        "sim/graphics/animation/draw_object_y","sim/graphics/animation/draw_object_z","sim/graphics/animation/draw_object_psi",
        "sim/aircraft/view/acf_descrip","sim/aircraft/view/acf_ICAO","sim/aircraft/weight/acf_cgY_original",
        "sim/aircraft/weight/acf_cgZ_original","sim/aircraft/view/acf_door_x","sim/aircraft/view/acf_door_y",
        "sim/aircraft/view/acf_door_z","sim/time/total_running_time_sec","sim/operation/sound/sound_on",
        "sim/time/paused","sim/graphics/view/view_is_external","sim/flightmodel/position/lat_ref","sim/flightmodel/position/lon_ref"}) make(n);
    refs.at("sim/aircraft/view/acf_ICAO")->bytes="B738";
    refs.at("sim/aircraft/view/acf_descrip")->bytes="Boeing 737-800";
    set("sim/aircraft/view/acf_door_x",-1.8); set("sim/aircraft/view/acf_door_y",0); set("sim/aircraft/view/acf_door_z",-10);
    set("sim/cockpit2/switches/beacon_on",1); time_at(100); plane(60); object();
}
static void enable() {
#ifdef AG_ORACLE
    char n[256],s[256],d[256]; require(XPluginStart(n,s,d)==1,"oracle start"); XPluginEnable();
#else
    ag_compat_enable(); pump();
#endif
}
static void disable() {
#ifdef AG_ORACLE
    XPluginDisable(); XPluginStop();
#else
    ag_compat_stop();
#endif
}
static void reset(long msg=XPLM_MSG_AIRPORT_LOADED,void* param=nullptr) {
#ifdef AG_ORACLE
    XPluginReceiveMessage(0,(int)msg,param);
#else
    ag_compat_message(msg,param);
#endif
}
static void trace(float t,float z,float x,int beacon) {
    time_at(t); plane(z,x); set("sim/cockpit2/switches/beacon_on",beacon); object();
    std::cout << std::setprecision(9) << t << ' ' << gf("lat") << ' ' << gf("vert") << ' ' << gf("moving");
    object(1000,0,980);
    for(auto n:{"status","id1","id2","id3","id4","lr","track"}) std::cout << ' ' << di(n);
    for(auto n:{"azimuth","distance","distance2"}) std::cout << ' ' << df(n);
    int id[4]; XPLMGetDatavi(dr(dgs_prefix+"icao"),id,0,4);
    for(int c:id) std::cout << ' ' << c;
    std::cout << '\n';
}
static void traces(const std::string& scenario) {
    defaults();
    if(scenario=="fallback") set("sim/aircraft/view/acf_door_x",0);
    if(scenario=="unknown") { set("sim/aircraft/view/acf_door_x",0); refs.at("sim/aircraft/view/acf_descrip")->bytes="Unknown"; refs.at("sim/aircraft/view/acf_ICAO")->bytes="ZZZZ"; }
    enable();
    if(scenario=="fallback") {
        // Upstream fallback is feet relative to the original CG.
        set("sim/flightmodel/position/local_z",1000+60-17.4*0.3048);
    }
    if(scenario=="approach" || scenario=="unknown") {
        for(int z:{60,49,20,12,6,1,0,-1,-5,2}) trace(100+(60-z)/10.0f,(float)z,0,1);
        trace(110,20,-2,1); trace(111,20,2,1); trace(112,60,8,1);
    } else if(scenario=="fallback") {
        for(int i=0;i<5;++i) trace(100+i,60-i*5,0,1);
    } else {
        trace(100,60,0,1); trace(101,0,0,1); trace(102,0,0,1); trace(103,0,0,0);
        trace(107,0,0,0); trace(108,0,0,0); trace(110,0,0,0);
        if(scenario=="reverse") {
            trace(112,0,0,1); trace(116,0,0,1); trace(120,0,0,1); trace(130,0,0,1);
        } else {
            trace(120,0,0,0); trace(125,0,0,0); trace(126,0,0,0);
            trace(127,0,0,1); trace(131,0,0,1); trace(135,0,0,1); trace(147,0,0,1); trace(148,60,0,1);
        }
    }
    disable();
}

static void contract_trace(const std::string& order) {
    std::vector<std::string> names;
    size_t from=0, end;
    do {
        end=order.find(',',from);
        names.push_back(order.substr(from,end==std::string::npos ? end : end-from));
        from=end+1;
    } while(end!=std::string::npos);
    defaults(); enable();
    bool is_dgs=names.front().find("/dgs/")!=std::string::npos;
    for (auto sample:std::vector<std::pair<float,float>>{{100,60},{101,20},{102,0},{103,0},{107,0},{110,0},{125,0},{126,0},{130,0},{135,0},{150,0}}) {
        time_at(sample.first); plane(sample.second);
        set("sim/cockpit2/switches/beacon_on",sample.first<103 || sample.first>=130);
        object();
        if(is_dgs) { gf("lat"); object(1000,0,980); }
        std::cout << std::setprecision(9) << sample.first;
        for(auto name:names) {
            if(name.find("/icao[")!=std::string::npos) {
                int value=0, index=std::stoi(name.substr(name.find('[')+1));
                XPLMGetDatavi(dr(dgs_prefix+"icao"),&value,index,1); std::cout << ' ' << value;
            } else if(name.find("/dgs/")!=std::string::npos &&
                (name.find("/status")!=std::string::npos || name.find("/id")!=std::string::npos || name.find("/lr")!=std::string::npos || name.find("/track")!=std::string::npos)) {
                std::cout << ' ' << XPLMGetDatai(dr(name));
            } else {
                std::cout << ' ' << XPLMGetDataf(dr(name));
            }
        }
        std::cout << '\n';
    }
    disable();
}
#ifndef AG_ORACLE
static void begin_docking() {
    // At t=110 the original one-second wait has elapsed and ENGAGE is moving.
    for (float t:{100,101,102,103,107,108,110}) {
        time_at(t); plane(t==100 ? 60 : 0);
        set("sim/cockpit2/switches/beacon_on",t<103);
        object(); gf("lat");
    }
    require(gf("moving")==1,"docking fixture has begun moving");
}
static void regressions() {
    defaults();
    // Both known signatures, renamed forks, disabled plugins, foreign refs.
    for (auto signature:{"Marginal.AutoGate","Marginal.AutoGate-hotbso","custom.AutoGate.fork"}) {
        plugins.push_back({next_id++,"Renamed",signature}); ag_compat_enable();
        require(live_loops()==0 && registrations==0,"conflict before callback registration"); plugins.pop_back();
    }
    make(dgs_prefix+"id4",true); ag_compat_enable();
    require(live_loops()==0 && registrations==0,"any foreign namespace ref blocks all registration");
    refs.erase(dgs_prefix+"id4"); storage.back()->active=false;
    ag_compat_enable();
    require(live_refs()==14 && live_loops()==1,"animation refs exist before first flight loop");
    object(); require(gf("lat")==0,"aircraft reads are deferred until startup completes");
    plugins.push_back({next_id++,"AutoGate v1.80","other.signature"}); pump();
    require(live_loops()==0 && live_refs()==0,"reverse startup order conflict"); plugins.pop_back();
    registrations=0;
    enable(); require(live_refs()==14 && live_loops()==1,"all 14 refs and one service");
    ag_compat_enable(); require(live_loops()==1 && registrations==14,"idempotent enable");
    auto cached=dr(gate+"lat");
    object(); gf("lat");
    object(1000,0,980); require(di("status")==1,"matched DGS active");
    int id[4]={-1,-1,-1,-1};
    require(XPLMGetDatavi(dr(dgs_prefix+"icao"),nullptr,0,0)==4,"ICAO length query");
    require(XPLMGetDatavi(dr(dgs_prefix+"icao"),id,-1,4)==0,"ICAO rejects negative offset");
    require(XPLMGetDatavi(dr(dgs_prefix+"icao"),id,3,2147483647)==1 && id[0]=='8',"ICAO clamps without overflow");
    object(1100,0,980); XPLMGetDatavi(dr(dgs_prefix+"icao"),id,0,4);
    require(std::all_of(id,id+4,[](int c){return c==0;}),"foreign DGS ICAO is blank");
    require(di("status")==0,"foreign DGS status blank");
    object(1000,0,980,180); require(di("status")==0,"co-located rotated DGS rejected");
    object(1000,0,980); require(di("status")==1,"correct DGS retained");
    object(1000,0,1000,180); require(gf("lat")==0,"co-located rotated gate rejected");
    object(1000,10,1000); require(gf("lat")==0,"height separates gate identity");
    object(); plane(0); time_at(101); gf("lat"); gf("vert");
    require(position_writes==0,"never move aircraft even at initial spawn");
    // Coordinates change at the same timestamp: invalidate before first getter.
    set("sim/flightmodel/position/lat_ref",1); object(1000,0,980);
    require(di("status")==0,"origin shift invalidates active DGS immediately");
    object(); gf("vert");
    reset(XPLM_MSG_PLANE_LOADED,(void*)1); object(1000,0,980);
    require(di("status")!=0,"AI aircraft load does not reset user gate");
    reset(XPLM_MSG_PLANE_LOADED); require(di("status")==0,"user aircraft load invalidates DGS");
    object(); gf("lat"); reset(XPLM_MSG_SCENERY_LOADED); object(1000,0,980);
    require(di("status")!=0,"ordinary scenery streaming preserves active association");
    object(); gf("lat"); time_at(50); object(1000,0,980);
    require(di("status")==0,"clock rewind clears cache");
    object(); plane(20); time_at(51); gf("lat");
    plane(3000); time_at(52); object(1000,0,980);
    require(di("status")==0,"teleport expires even with only DGS draws");
    // Foreign dataref arriving after initial activation must make us yield.
    make(dgs_prefix+"track",true); time_at(54); pump();
    require(live_loops()==0 && live_refs()==1,"late namespace conflict cleans only own refs");
    require(XPLMGetDataf(cached)==0,"cached accessor after disable is inert");
    ag_compat_stop(); refs[dgs_prefix+"track"]->active=false; refs.erase(dgs_prefix+"track");
    auto* cached_ref=(Ref*)cached;
    require(cached_ref->f(cached_ref->context)==0,"disabled core rejects direct cached callback");
    // Failed publication is transactional, no retained callbacks or handles.
    registration_failure=registrations+6; enable();
    require(live_refs()==0 && live_loops()==0,"partial registration rollback");
    registration_failure=-1; enable();
    require(live_refs()==14,"re-enable after failure");
    auto* taken_over=(Ref*)dr(dgs_prefix+"track"); taken_over->owner=99;
    time_at(56); pump();
    require(taken_over->active && live_refs()==1 && live_loops()==0,"changed owner on same handle is preserved while yielding");
    taken_over->active=false;
    enable(); require(live_refs()==14,"orphaned handles can be reclaimed");
    ag_compat_disable(); require(live_refs()==0 && live_loops()==0 && registered_loops()==0,"disable cleanup includes suspended registration");
    ag_compat_stop(); require(live_refs()==0 && live_loops()==0,"stop idempotent");
    // Origin (0,0,0) is a valid placement, heading wrap is continuous.
    enable(); time_at(200); plane(20); object(1000,0,1000,359);
    set("sim/flightmodel/position/psi",359); gf("lat"); object(1000,0,980,1);
    require(di("status")==1,"359/1 degree DGS heading wrap");
    ag_compat_message(XPLM_MSG_AIRPORT_LOADED,nullptr); time_at(201);
    set("sim/flightmodel/position/local_x",0); set("sim/flightmodel/position/local_z",30); set("sim/flightmodel/position/psi",0);
    object(0,0,0); gf("lat"); object(0,0,-20);
    require(di("status")==1,"zero-coordinate gate identity");
    // Interleaving distant objects must neither leak values nor grow the cache.
    auto allocation_count=storage.size();
    for(int i=0;i<10000;++i) {
        object((float)(10000+i),0,10000);
        require(gf("moving")==0,"distant object remains at rest");
    }
    require(storage.size()==allocation_count && live_refs()==14 && live_loops()==1,"bounded cache after 10000 object reads");
    ag_compat_stop();
    // A changed aircraft refreshes door geometry, rather than retaining the
    // previous aircraft's animation offsets or ICAO characters.
    defaults(); enable(); object(); gf("lat");
    refs.at("sim/aircraft/view/acf_ICAO")->bytes="A320";
    set("sim/aircraft/view/acf_door_x",-2.2);
    reset(XPLM_MSG_PLANE_LOADED); object(); gf("lat"); object(1000,0,980);
    XPLMGetDatavi(dr(dgs_prefix+"icao"),id,0,4);
    require(id[0]=='A' && id[1]=='3' && id[2]=='2' && id[3]=='0',"aircraft switch refreshes ICAO");
    ag_compat_stop();
    defaults(); enable(); begin_docking();
    float before_stream=gf("lat");
    reset(XPLM_MSG_SCENERY_LOADED);
    require(gf("lat")==before_stream && gf("moving")==1,"streaming preserves in-progress animation");
    time_at(1000); pump(); time_at(1000.2f); pump();
    float sx,sy,sz;
    require(!ag_compat_motion(&sx,&sy,&sz) && !audio_moving,"offscreen docking settles and stops alert");
    object(); require(std::abs(gf("lat")-5.7f)<1e-5f,"offscreen docking reaches final offset");
    reset(XPLM_MSG_SCENERY_LOADED);
    require(std::abs(gf("lat")-5.7f)<1e-5f,"streaming preserves fully docked bridge");
    // No object reads during beacon debounce, retraction, or its completion.
    set("sim/cockpit2/switches/beacon_on",1);
    time_at(1001); pump(); time_at(1005); pump(); time_at(1007); pump();
    require(ag_compat_motion(&sx,&sy,&sz) && audio_moving,"offscreen beacon change starts retraction");
    time_at(1022); pump(); time_at(1022.2f); pump();
    require(!ag_compat_motion(&sx,&sy,&sz) && !audio_moving,"offscreen retraction stops alert");
    object(); require(gf("lat")==0 && gf("vert")==0,"offscreen retraction reaches rest");
    ag_compat_stop();
    defaults(); enable(); begin_docking();
    auto* fatal_cached=(Ref*)dr(gate+"moving"); host_operational=false;
    require(fatal_cached->f(fatal_cached->context)==0,"fatal host error silences cached getter immediately");
    pump(); require(live_refs()==0 && live_loops()==0 && !audio_moving,"fatal host error suspends service and releases accessors/audio");
    reset(XPLM_MSG_PLANE_LOADED); ag_compat_enable(); pump();
    require(live_refs()==0 && live_loops()==0,"fatal host error cannot restart stale aircraft context");
    ag_compat_stop(); require(registered_loops()==0,"fatal host cleanup retires suspended callback");
    defaults(); refs.erase("sim/graphics/animation/draw_object_x"); enable();
    require(live_refs()==0 && live_loops()==0,"missing mandatory input is fail-closed");
    ag_compat_stop();
    std::cout << checks << " assertions passed\n";
}
#endif
#ifndef AG_NO_MAIN
int main(int argc,char**argv) {
    try {
        std::string scenario=argc>1?argv[1]:"dock";
        if(scenario=="contract") { contract_trace(argv[2]); return 0; }
#ifndef AG_ORACLE
        if(scenario=="regressions") { regressions(); return 0; }
#endif
        traces(scenario); return 0;
    } catch (const std::exception& e) { std::cerr << "FAIL: " << e.what() << '\n'; return 1; }
}
#endif

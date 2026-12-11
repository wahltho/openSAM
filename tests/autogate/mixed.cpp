// Exercise the real Airport::StateMachine and AutoGate policy together. The
// renderer, terrain, aircraft integrations and DGS instances are SDK doubles.
#define AG_NO_MAIN
#include "harness.cpp"
#include "autogate/guidance.h"
#include "dgs/plane.h"
#include "simbrief.h"
#include <tuple>

float now;
unsigned int ref_gen=1;
XPLMDataRef plane_x_dr,plane_y_dr,plane_z_dr,is_helicopter_dr,plane_elevation_dr,plane_true_psi_dr,parkbrake_dr,sin_wave_dr;
XPLMProbeRef probe_ref;
void CheckRefFrameShift() {}
void LogMsgImpl(const std::string&) noexcept {}
Ofp Ofp::ofp;
bool Ofp::LoadIfNewer() { return false; }
static int chocks,connections;
namespace dgs {
int ObjInstance::active_instances_=0;
DGS::~DGS()=default;
std::shared_ptr<Plane> plane;
bool Plane::BeaconOn() { return XPLMGetDatai(dr("sim/cockpit2/switches/beacon_on")); }
bool Plane::EnginesOn() { return false; }
int Plane::PaxNo() { return -1; }
bool Plane::SetChocks() { ++chocks; return true; }
}
extern "C" {
void XPLMWorldToLocal(double lat,double lon,double alt,double*x,double*y,double*z) { *x=lon; *y=alt; *z=lat; }
void XPLMLocalToWorld(double x,double y,double z,double*lat,double*lon,double*alt) { *lat=z; *lon=x; *alt=y; }
XPLMProbeResult XPLMProbeTerrainXYZ(XPLMProbeRef,float x,float y,float z,XPLMProbeInfo_t* p) {
    p->locationX=x; p->locationY=y; p->locationZ=z; p->is_wet=0; return xplm_ProbeHitTerrain;
}
}
struct TestPlane: dgs::Plane {
    dgs::EqStatusVal GetPbbEqStatus() override { return dgs::kEqOff; }
};
struct Display: dgs::DGS {
    dgs::Mode mode=dgs::kUndefined;
    int guidance=0;
    void SetMode(dgs::Mode m) override { mode=m; }
    void SetPos(const XPLMDrawInfoDouble_t&,float) override {}
    void SetPos(const XPLMDrawInfoDouble_t&) override {}
    void SetGuidanceParams(const dgs::GuidanceParams&) override { ++guidance; }
    bool HasEqStatus() const noexcept override { return true; }
    bool isVdgs() const noexcept override { return true; }
    void UpdateInstance() override {}
};
struct TestStand: dgs::Stand {
    Display* display;
    TestStand(const dgs::AptStand& s,const std::string& icao): dgs::Stand(s,icao,0) {
        auto d=std::make_unique<Display>(); display=d.get(); dgs_=std::move(d);
        SetDgsPosition(s.lat,s.lon,0,s.lon,0,s.lat,s.hdgt);
    }
    bool has_jw() const override { return true; }
};
struct Airport: dgs::Airport {
    bool generated;
    Airport(const dgs::AptAirport& a,bool g=true): dgs::Airport(a),generated(g) {
        for(auto& s:a.stands_) stands_.push_back(std::make_unique<TestStand>(s,a.icao_));
    }
    bool UsesExternalGuidance(dgs::Stand& s) override {
        return generated && autogate::OwnsGuidance(s,dgs::plane->nw_z_);
    }
    bool auto_post_parkbrake() const override { return true; }
    void ConnectJetway() override { ++connections; }
    TestStand& slot(int i) { return static_cast<TestStand&>(*stands_[i]); }
    void select(int i,State s=kTrack) { active_stand_=selected_stand_=i; state_=s; state_change_ts_=0; }
};
static void mixed_regressions() {
    defaults(); enable(); now=100; chocks=connections=0;
    plane_x_dr=dr("sim/flightmodel/position/local_x"); plane_z_dr=dr("sim/flightmodel/position/local_z");
    plane_true_psi_dr=dr("sim/flightmodel/position/psi"); parkbrake_dr=make("parkbrake");
    dgs::plane=std::make_shared<TestPlane>(); dgs::plane->nw_z_=8; dgs::plane->mw_z_=-5;
    dgs::AptAirport apt("offline");
    apt.stands_={{"AG",1000,1002,0,true},{"neighbor",1012,1002,0,true}};
    Airport generated(apt),original_sam(apt,false);
    object(); gf("lat");
    require(!autogate::OwnsGuidance(generated.slot(0),8),"bridge alone leaves generated guidance available");
    generated.select(0); generated.StateMachine();
    require(generated.slot(0).display->guidance==1,"generated guidance works before original DGS is identified");
    object(1000,0,980); di("status");
    require(autogate::OwnsGuidance(generated.slot(0),8),"door stop converts to matching nosewheel stand");
    require(!autogate::OwnsGuidance(generated.slot(1),8),"neighbor stand has no AutoGate claim");
    generated.StateMachine();
    require(generated.slot(0).display->mode==dgs::kIdle && generated.slot(0).display->guidance==1,"original DGS stops generated guidance at current stand");
    require(generated.active_stand()==0 && generated.selected_stand()==0,"claim preserves stand selection");
    // At a late parking state, no native toggle/chocks action may slip through.
    set("sim/cockpit2/switches/beacon_on",0); now=120;
    generated.select(0,dgs::Airport::kBeaconOff); generated.StateMachine();
    require(connections==0 && chocks==0 && generated.state()==dgs::Airport::kEngaged,"claim stops contradictory native docking and chocks");
    set("sim/cockpit2/switches/beacon_on",1);
    generated.select(1); generated.StateMachine();
    require(generated.slot(1).display->guidance==1,"neighbor stand keeps generated guidance");
    original_sam.select(0); original_sam.StateMachine();
    require(original_sam.slot(0).display->guidance==1,"default original SAM policy keeps its guidance");
    // Check both sides of the documented geometric limits with real transforms.
    for (auto c:std::vector<std::tuple<double,double,float,bool>>{
        {1002,1007,0,true},{1000,1002,5,true},{1002.01,1002,0,false},{1000,1007.01,0,false},
        {1000,1002,5.01f,false},{1000,1002,359,true}}) {
        dgs::AptStand s{"boundary",std::get<0>(c),std::get<1>(c),std::get<2>(c)};
        TestStand boundary(s,apt.icao_);
        require(autogate::OwnsGuidance(boundary,8)==std::get<3>(c),"stand matching boundary/heading wrap");
    }
    reset(XPLM_MSG_SCENERY_LOADED);
    require(autogate::OwnsGuidance(generated.slot(0),8),"streaming preserves original DGS claim");
    generated.select(0); generated.StateMachine();
    require(generated.state()==dgs::Airport::kEngaged,"claim leaves arrival ready to restart");
    reset(XPLM_MSG_AIRPORT_LOADED);
    require(!autogate::OwnsGuidance(generated.slot(0),8),"airport change retires claim");
    int previous=generated.slot(0).display->guidance;
    generated.StateMachine();
    require(generated.state()==dgs::Airport::kTrack,"released claim resumes actual engaged state");
    generated.StateMachine();
    require(generated.slot(0).display->guidance==previous+1,"claim retirement restores generated arrival");
    object(); gf("lat"); object(1000,0,980); di("status");
    set("sim/flightmodel/position/lat_ref",1);
    require(!autogate::OwnsGuidance(generated.slot(0),8),"origin shift immediately retires local-coordinate claim");
    object(); gf("lat"); object(1000,0,980); di("status");
    set("sim/cockpit2/switches/beacon_on",0);
    generated.select(0); generated.StateMachine();
    reset(XPLM_MSG_AIRPORT_LOADED); generated.StateMachine();
    require(generated.state()==dgs::Airport::kDone && connections==0 && chocks==0,"released claim with beacon off does not dock native bridge later");
    // At 90 degrees the nosewheel stop is two metres west of the door line.
    reset(XPLM_MSG_AIRPORT_LOADED); set("sim/cockpit2/switches/beacon_on",1);
    set("sim/flightmodel/position/psi",90); set("sim/flightmodel/position/local_x",940);
    set("sim/flightmodel/position/local_z",1000);
    object(1000,0,1000,90); gf("lat"); object(1020,0,1000,90); di("status");
    dgs::AptStand rotated{"rotated",998,1000,90}; TestStand rotated_stand(rotated,apt.icao_);
    require(autogate::OwnsGuidance(rotated_stand,8),"90 degree door-to-nosewheel stop and original DGS association");
    host_operational=false;
    require(!autogate::OwnsGuidance(rotated_stand,8),"host failure immediately retires claim");
    ag_compat_stop(); dgs::plane.reset();
    std::cout << checks << " mixed integration assertions passed\n";
}
int main() {
    try { mixed_regressions(); return 0; }
    catch(const std::exception& e) { std::cerr << "FAIL: " << e.what() << '\n'; return 1; }
}

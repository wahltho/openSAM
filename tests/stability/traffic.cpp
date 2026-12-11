#include "check.h"
#include "mpadapter_vat.cpp"
void LogMsgImpl(const std::string&) noexcept {}
float now = 10;
XPLMProbeRef probe_ref;
XPLMProbeInfo_t probeinfo;
int OsPlane::id_base_;
const char* const OsPlane::state_str_[] = {"disabled", "idle", "parked", "select", "can dock", "docking", "docked", "undocking", "can't dock"};
OsPlane::~OsPlane() = default;
MpAdapter::~MpAdapter() = default;
void MpAdapter::LoadDoorInfo(OsPlane& plane) { plane.door_info_.push_back({-2, 3, 4}); }
JwCtrl::~JwCtrl() = default;
static std::string payload;
extern "C" {
XPLMDataRef XPLMFindDataRef(const char*) { return nullptr; }
void XPLMSetDataf(XPLMDataRef, float) {}
int XPLMGetDatab(XPLMDataRef, void* dst, int offset, int len) {
    if (!dst) return static_cast<int>(payload.size());
    int count = std::min(len, static_cast<int>(payload.size()) - offset);
    std::memcpy(dst, payload.data() + offset, count); return count;
}
XPLMProbeResult XPLMProbeTerrainXYZ(XPLMProbeRef, float x, float y, float z, XPLMProbeInfo_t* p) {
    p->locationX = x; p->locationY = y; p->locationZ = z; return xplm_ProbeHitTerrain;
}
}
struct Adapter : MpAdapter_vat { using MpAdapter::mp_planes_; };
static json aircraft(int id, bool beacon = false) {
    return {{"rendered", true}, {"state", "Parked"}, {"planeID", id}, {"spawnedAircraftICAO", "B738"},
            {"beaconLightsOn", beacon}, {"localX", 1}, {"localY", 0}, {"localZ", 1}, {"headingDeg", 0}, {"flightNumber", "TEST"}};
}
int main() {
    Adapter adapter;
    payload = json{{"planes", json::array({aircraft(999), aircraft(998)})}}.dump();
    adapter.update();
    auto* existing = adapter.mp_planes_.at("ID00999").get();
    json planes = json::array();
    for (int i = 1; i <= 12; ++i) planes.push_back(aircraft(i));
    planes.push_back(aircraft(999, true));
    payload = json{{"planes", planes}}.dump();
    adapter.update();
    check(adapter.mp_planes_.size() == 11, "spawn limit applies only to ten new planes");
    check(adapter.mp_planes_.at("ID00999").get() == existing, "existing plane after spawn limit retains identity");
    check(existing->beacon_on(), "existing plane after limit is still updated");
    check(!adapter.mp_planes_.contains("ID00998"), "genuinely removed plane is deleted");
    adapter.update();
    check(adapter.mp_planes_.size() == 13, "deferred new planes are added on next snapshot");
    check(adapter.mp_planes_.at("ID00999").get() == existing, "existing identity remains stable");
}

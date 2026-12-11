// Include private parser/accessor entry points, not copied implementations.
#include "check.h"
#include "os_anim.cpp"
#include "scenery.cpp"
void LogMsgImpl(const std::string&) noexcept {}
unsigned long long stat_auto_drf_called{}, stat_anim_acc_called{};
XPLMDataRef total_running_time_sec_dr, draw_object_x_dr, draw_object_y_dr, draw_object_z_dr, draw_object_psi_dr;
float now;
unsigned int ref_gen = 1;
void CheckRefFrameShift() {}
static float time_value;
extern "C" float XPLMGetDataf(XPLMDataRef) { return time_value; }
extern "C" void XPLMWorldToLocal(double, double, double, double* x, double* y, double* z) { *x = *y = *z = 0; }
int main() {
    pugi::xml_document doc;
    check(doc.load_string(R"(<scenery><datarefs>
      <dataref name="empty" autoplay="true"/>
      <dataref name="empty-manual"/>
      <dataref name="zero" autoplay="true"><animation t="0" v="1"/></dataref>
      <dataref name="reverse" autoplay="true"><animation t="2" v="1"/><animation t="1" v="2"/></dataref>
      <dataref name="negative"><animation t="-1" v="1"/></dataref>
      <dataref name="nonfinite"><animation t="0" v="nan"/></dataref>
      <dataref name="good" autoplay="true"><animation t="0" v="0"/><animation t="1" v="10"/></dataref>
      <dataref name="constant"><animation t="0" v="7"/></dataref>
    </datarefs></scenery>)"), "fixture parses as XML");
    ParseDatarefs(doc.child("scenery"));
    check(SamDrf::sam_drfs.size() == 2, "malformed curves rejected before dataref registration");
    check(SamDrf::sam_drfs[0].name == "good" && SamDrf::sam_drfs[1].name == "constant", "valid curves retained");
    time_value = 0.25f;
    check(AutoDrfAcc(nullptr) == 2.5f, "valid interpolation retained");
    time_value = 1.5f;
    check(AutoDrfAcc(nullptr) == 5.0f, "valid autoplay wraps its period");
    SamDrf::sam_drfs.clear();
    SamDrf::sam_drfs.emplace_back();
    check(AutoDrfAcc(nullptr) == 0, "empty accessor state cannot index before vector");
    auto& curve = SamDrf::sam_drfs[0];
    curve.n_tv = 1; curve.t = {0}; curve.v = {1}; curve.s = {0};
    check(AutoDrfAcc(nullptr) == 0, "zero autoplay period is inert");
}

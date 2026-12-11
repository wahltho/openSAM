#include "check.h"
#include <numbers>
#include "quadtree.inl"
#include "jetway.h"
#include "door_info.h"
#include "jwctrl.h"
void LogMsgImpl(const std::string&) noexcept {}
void Jetway::AlertOff() {}
void Jetway::Unlock() noexcept {}
struct Item {
    double x, y;
    double lon() const { return x; }
    double lat() const { return y; }
    quadtree::Box<double> bounds() const { return {x, y, 50.0}; }
    bool deleted() const { return false; }
    std::string repr() const { return "fixture"; }
};
struct Bridge : Jetway {
    Bridge(float h, float x, float z) : Jetway(kOsJw) {
        height_ = h; x_ = x; y_ = 0; z_ = z; psi_ = 0;
    }
    void Animate() override {}
};
int main() {
    Item center{0, 10};
    std::array<Item, 10> others;
    quadtree::LLQuadTree<double, Item, 10> tree(40);
    tree.Insert(&center);
    for (int i = 0; i < 10; ++i) {
        others[i] = {i % 2 ? 40.0 + i : -40.0 - i, 30.0 + i};
        tree.Insert(&others[i]);
    }
    std::array<Item*, 10> found{};
    for (double lon : {-0.00001, 0.0, 0.00001})
        check(tree.Find(lon, 10.0, found, nullptr) == 1 && found[0] == &center, "split boundary retains item");
    check(tree.Find(0.0, 10.0, found, [](const Item*) { return false; }) == 0, "filter still applies");
    for (double lon : {179.999, -179.999}) {
        quadtree::Box<double> box(lon, 0, 500);
        check(box.Contains(179.998, 0) && box.Contains(-179.998, 0), "box crosses antimeridian");
        check(!box.Contains(0, 0), "wrapped box excludes Greenwich");
        check(box.Intersects({179.998, 0.0, 50.0}) && box.Intersects({-179.998, 0.0, 50.0}), "wrapped intersections");
        check(!box.Intersects({0.0, 0.0, 50.0}), "wrapped intersection excludes far item");
    }
    Item edge{179.999, 10};
    quadtree::LLQuadTree<double, Item, 2> edge_tree(40);
    edge_tree.Insert(&edge);
    std::array<Item*, 2> edge_found{};
    check(edge_tree.Find(180.0, 10, edge_found, nullptr) == 0, "test item has a narrow footprint");
    Item at_edge{180, 10};
    quadtree::LLQuadTree<double, Item, 10> seam_tree(40);
    seam_tree.Insert(&at_edge);
    check(seam_tree.Find(-180.0, 10, found, nullptr) == 1, "-180 and 180 are the same meridian");
    Bridge a(4, -10, 2), b(4.75f, -10, 1), c(5.5f, -10, 0);
    a.longitude_ = 179.999999; a.latitude_ = 0; a.ComputeBbox();
    check(a.bounds().Contains(-179.999999, 0), "real jetway bounding box crosses seam");
    std::vector<DoorInfo> doors;
    JwCtrlPlaneInfo plane{1, 0, 0, 0, 0, doors};
    std::vector<JwCtrl> candidates;
    candidates.emplace_back(&a, plane); candidates.emplace_back(&b, plane); candidates.emplace_back(&c, plane);
    candidates.emplace_back(&a, plane);
    for (const auto& x : candidates) {
        check(!(x < x), "jetway comparison is irreflexive");
        for (const auto& y : candidates) {
            check(!(x < y && y < x), "jetway comparison is asymmetric");
            for (const auto& z : candidates)
                check(!(x < y && y < z) || x < z, "jetway comparison is transitive");
        }
    }
    std::sort(candidates.begin(), candidates.end());
    check(std::is_sorted(candidates.begin(), candidates.end()), "real candidate sort completes consistently");
}

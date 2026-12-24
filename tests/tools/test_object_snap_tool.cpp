// -OSNAP: the points to snap to typed as a list.

#include "fake_host.hpp"

#include <microcad/core/text/Language.hpp>

using namespace microcad::test;
namespace core = microcad::core;
namespace text = core::text;

namespace {

struct SnapHost final : FakeHost {
    core::snap::SnapSettings snap{};
    [[nodiscard]] core::snap::SnapSettings snapSettings() const override { return snap; }
    void setSnapSettings(const core::snap::SnapSettings& settings) override { snap = settings; }
};

struct InLanguage {
    explicit InLanguage(text::Language wanted) : before{text::language()} { text::setLanguage(wanted); }
    ~InLanguage() { text::setLanguage(before); }
    InLanguage(const InLanguage&) = delete;
    InLanguage& operator=(const InLanguage&) = delete;
    text::Language before;
};

core::snap::SnapSettings only(std::initializer_list<bool core::snap::SnapSettings::*> flags) {
    core::snap::SnapSettings out{};
    out.endpoint = out.midpoint = out.center = out.intersection = out.node = out.extension = false;
    for (const auto flag : flags) {
        out.*flag = true;
    }
    return out;
}

} // namespace

TEST_CASE("Points to snap to are typed as a list", "[tools][snap]") {
    using S = core::snap::SnapSettings;
    SnapHost host;
    SECTION("English") {
        const InLanguage english{text::Language::English};
        const auto tool = started(ToolKind::ObjectSnap, host);
        CHECK(tool->wantsText());
        tool->onText(host, "end, Midpoint,app,GCE");
        CHECK(tool->isFinished());
        CHECK(host.snap == only({&S::endpoint, &S::midpoint, &S::apparentIntersection, &S::geomCenter}));
    }
    SECTION("Polish, also with English names") {
        const InLanguage polish{text::Language::Polish};
        const auto tool = started(ToolKind::ObjectSnap, host);
        tool->onText(host, "kon,row,PRZ,przedłużenie,_tan");
        CHECK(tool->isFinished());
        CHECK(host.snap == only({&S::endpoint, &S::parallel, &S::intersection, &S::extension, &S::tangent}));
    }
}

TEST_CASE("A wrong name of a point changes nothing", "[tools][snap]") {
    const InLanguage english{text::Language::English};
    SnapHost host;
    const auto tool = started(ToolKind::ObjectSnap, host);
    tool->onText(host, "END,XYZ");
    CHECK_FALSE(tool->isFinished());
    CHECK(host.snap == core::snap::SnapSettings{});
    tool->onText(host, "");
    CHECK(tool->isFinished());
    CHECK(host.snap == core::snap::SnapSettings{});
}

TEST_CASE("None turns snapping off and keeps the points for later", "[tools][snap]") {
    const InLanguage english{text::Language::English};
    SnapHost host;
    started(ToolKind::ObjectSnap, host)->onText(host, "none");
    CHECK_FALSE(host.snap.osnapEnabled);
    CHECK(host.snap.endpoint);
    started(ToolKind::ObjectSnap, host)->onText(host, "MID");
    CHECK(host.snap.osnapEnabled);
    CHECK_FALSE(host.snap.endpoint);
}

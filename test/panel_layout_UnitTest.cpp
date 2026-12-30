#include "panel_layout.h"

#include <gtest/gtest.h>

#include <set>
#include <string>
#include <vector>

namespace viewport_test {

TEST(PanelLayout, PressRaisesOnlyTheTopVisiblePanelAndMovesItInsideTheArea) {
    viewport::PanelLayout layout{{0, 0, 1000, 800}};
    layout.place("a", 1.0, 0, 0, 200);
    layout.place("b", 1.0, 100, 0, 200);

    layout.press(50, 50, {"a", "b"});
    EXPECT_EQ(layout.backToFront({"a", "b"}), (std::vector<std::string>{"b", "a"}));
    layout.drag(2000, -500);
    EXPECT_DOUBLE_EQ(layout.bounds("a").x, 800);
    EXPECT_DOUBLE_EQ(layout.bounds("a").y, 0);
    layout.release();

    layout.press(150, 50, {"a"});
    EXPECT_EQ(layout.activeAction(), viewport::PanelAction::None);
}

TEST(PanelLayout, ResizeKeepsAspectAndTopLeftWithinLimits) {
    viewport::PanelLayout layout{{0, 0, 1000, 426}};
    layout.place("a", 2.0, 100, 100, 200);

    layout.press(295, 221, {"a"});
    ASSERT_EQ(layout.activeAction(), viewport::PanelAction::Resize);
    layout.drag(5000, 5000);
    EXPECT_DOUBLE_EQ(layout.bounds("a").x, 100);
    EXPECT_DOUBLE_EQ(layout.bounds("a").y, 100);
    EXPECT_DOUBLE_EQ(layout.bounds("a").width, 600);
    EXPECT_DOUBLE_EQ(layout.bounds("a").height, 326);
    layout.drag(0, 0);
    EXPECT_DOUBLE_EQ(layout.bounds("a").width, viewport::PanelLayout::minimumWidth);
}

TEST(PanelLayout, HiddenTitleBarsAndSmallerAreaResizePanels) {
    viewport::PanelLayout layout{{0, 0, 1000, 800}};
    layout.setTitleHeight(0);
    layout.place("a", 2.0, 700, 600, 300);
    EXPECT_DOUBLE_EQ(layout.bounds("a").height, 150);

    layout.setArea({0, 0, 500, 400});
    layout.place("a", 2.0, 0, 0, 300);
    EXPECT_DOUBLE_EQ(layout.bounds("a").x, 200);
    EXPECT_DOUBLE_EQ(layout.bounds("a").y, 250);
}

}  // namespace viewport_test

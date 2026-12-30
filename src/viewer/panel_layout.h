#pragma once

#include <set>
#include <string>
#include <vector>

namespace viewport {

struct PanelBounds {
    double x = 0;
    double y = 0;
    double width = 0;
    double height = 0;

    bool contains(double pointX, double pointY) const;
};

enum class PanelAction { None, Move, Resize };

struct PanelPlacement {
    std::string key;
    double x = 0;
    double y = 0;
    double width = 0;
    double aspect = 1;

    bool operator==(const PanelPlacement&) const = default;
};

class PanelLayout {
public:
    static constexpr double defaultTitleHeight = 26;
    static constexpr double handleSize = 22;
    static constexpr double minimumWidth = 160;

    explicit PanelLayout(const PanelBounds& area);

    // Panels are moved inside a new area the next time they are placed.
    void setArea(const PanelBounds& area);
    void setTitleHeight(double height);

    // Adds the panel in front if it is new, then keeps it inside the area with the given image aspect ratio.
    void place(const std::string& key, double aspect, double defaultX, double defaultY, double defaultWidth);
    std::vector<std::string> backToFront(const std::set<std::string>& visibleKeys) const;
    PanelBounds bounds(const std::string& key) const;
    PanelAction actionAt(double pointX, double pointY, const std::set<std::string>& visibleKeys) const;
    void press(double pointX, double pointY, const std::set<std::string>& visibleKeys);
    void drag(double pointX, double pointY);
    void release();
    PanelAction activeAction() const;
    void reset();
    // Panels in back-to-front order, for saving and restoring the arrangement.
    const std::vector<PanelPlacement>& placements() const;
    void restore(std::vector<PanelPlacement> placements);
    double aspectOr(const std::string& key, double fallback) const;

private:
    PanelBounds boundsOf(const PanelPlacement& panel) const;
    const PanelPlacement* find(const std::string& key) const;
    PanelPlacement* find(const std::string& key);
    const PanelPlacement* topAt(double pointX, double pointY, const std::set<std::string>& visibleKeys) const;
    void keepInside(PanelPlacement& panel) const;

    PanelBounds area_;
    double titleHeight_ = defaultTitleHeight;
    std::vector<PanelPlacement> panels_;
    std::string activeKey_;
    PanelAction action_ = PanelAction::None;
    double grabX_ = 0;
    double grabY_ = 0;
};

}  // namespace viewport

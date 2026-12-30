#include "panel_layout.h"

#include <algorithm>

namespace viewport {

bool PanelBounds::contains(double pointX, double pointY) const {
    return pointX >= x && pointX < x + width && pointY >= y && pointY < y + height;
}

PanelLayout::PanelLayout(const PanelBounds& area) : area_(area) {}

void PanelLayout::setArea(const PanelBounds& area) { area_ = area; }

void PanelLayout::setTitleHeight(double height) { titleHeight_ = height; }

void PanelLayout::place(
        const std::string& key, double aspect, double defaultX, double defaultY, double defaultWidth) {
    PanelPlacement* panel = find(key);
    if (!panel) {
        panels_.push_back({key, defaultX, defaultY, defaultWidth, aspect});
        panel = &panels_.back();
    }
    panel->aspect = aspect;
    keepInside(*panel);
}

std::vector<std::string> PanelLayout::backToFront(const std::set<std::string>& visibleKeys) const {
    std::vector<std::string> keys;
    for (const PanelPlacement& panel : panels_) {
        if (visibleKeys.contains(panel.key)) keys.push_back(panel.key);
    }
    return keys;
}

PanelBounds PanelLayout::bounds(const std::string& key) const {
    const PanelPlacement* panel = find(key);
    return panel ? boundsOf(*panel) : PanelBounds{};
}

PanelAction PanelLayout::actionAt(double pointX, double pointY, const std::set<std::string>& visibleKeys) const {
    const PanelPlacement* panel = topAt(pointX, pointY, visibleKeys);
    if (!panel) return PanelAction::None;
    const PanelBounds panelBounds = boundsOf(*panel);
    const bool onHandle = pointX >= panelBounds.x + panelBounds.width - handleSize &&
                          pointY >= panelBounds.y + panelBounds.height - handleSize;
    return onHandle ? PanelAction::Resize : PanelAction::Move;
}

void PanelLayout::press(double pointX, double pointY, const std::set<std::string>& visibleKeys) {
    release();
    const PanelPlacement* panel = topAt(pointX, pointY, visibleKeys);
    if (!panel) return;

    action_ = actionAt(pointX, pointY, visibleKeys);
    activeKey_ = panel->key;
    const PanelBounds panelBounds = boundsOf(*panel);
    if (action_ == PanelAction::Resize) {
        grabX_ = panelBounds.x + panelBounds.width - pointX;
    } else {
        grabX_ = pointX - panelBounds.x;
        grabY_ = pointY - panelBounds.y;
    }

    const auto index = panel - panels_.data();
    std::rotate(panels_.begin() + index, panels_.begin() + index + 1, panels_.end());
}

void PanelLayout::drag(double pointX, double pointY) {
    PanelPlacement* panel = find(activeKey_);
    if (action_ == PanelAction::None || !panel) return;

    if (action_ == PanelAction::Move) {
        panel->x = pointX - grabX_;
        panel->y = pointY - grabY_;
    } else {
        // Limit the size by the remaining space so the top-left corner stays in place.
        const double widthLimit = std::min(
                area_.x + area_.width - panel->x,
                (area_.y + area_.height - panel->y - titleHeight_) * panel->aspect);
        panel->width = std::min(std::max(pointX + grabX_ - panel->x, minimumWidth), widthLimit);
    }
    keepInside(*panel);
}

void PanelLayout::release() {
    action_ = PanelAction::None;
    activeKey_.clear();
}

PanelAction PanelLayout::activeAction() const { return action_; }

void PanelLayout::reset() {
    release();
    panels_.clear();
}

PanelBounds PanelLayout::boundsOf(const PanelPlacement& panel) const {
    return {panel.x, panel.y, panel.width, titleHeight_ + panel.width / panel.aspect};
}

const std::vector<PanelPlacement>& PanelLayout::placements() const { return panels_; }

void PanelLayout::restore(std::vector<PanelPlacement> placements) {
    reset();
    std::erase_if(placements, [](const PanelPlacement& panel) { return panel.aspect <= 0; });
    panels_ = std::move(placements);
}

double PanelLayout::aspectOr(const std::string& key, double fallback) const {
    const PanelPlacement* panel = find(key);
    return panel ? panel->aspect : fallback;
}

const PanelPlacement* PanelLayout::find(const std::string& key) const {
    const auto found = std::find_if(
            panels_.begin(), panels_.end(), [&](const PanelPlacement& panel) { return panel.key == key; });
    return found == panels_.end() ? nullptr : &*found;
}

PanelPlacement* PanelLayout::find(const std::string& key) {
    const auto found = std::find_if(
            panels_.begin(), panels_.end(), [&](const PanelPlacement& panel) { return panel.key == key; });
    return found == panels_.end() ? nullptr : &*found;
}

const PanelPlacement* PanelLayout::topAt(
        double pointX, double pointY, const std::set<std::string>& visibleKeys) const {
    for (auto panel = panels_.rbegin(); panel != panels_.rend(); ++panel) {
        if (visibleKeys.contains(panel->key) && boundsOf(*panel).contains(pointX, pointY)) return &*panel;
    }
    return nullptr;
}

void PanelLayout::keepInside(PanelPlacement& panel) const {
    panel.width = std::min({std::max(panel.width, minimumWidth), area_.width,
                            (area_.height - titleHeight_) * panel.aspect});
    const double height = titleHeight_ + panel.width / panel.aspect;
    panel.x = std::max(area_.x, std::min(panel.x, area_.x + area_.width - panel.width));
    panel.y = std::max(area_.y, std::min(panel.y, area_.y + area_.height - height));
}

}  // namespace viewport

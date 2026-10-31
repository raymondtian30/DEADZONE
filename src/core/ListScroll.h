#pragma once
#include <algorithm>

// Platform-independent maths for a horizontally scrolling strip of equal-width items
// (the map cards on the start screen): offsets, keeping a selection in view, and a scrollbar.
namespace listscroll {

inline double contentWidth(int count, double itemW, double gap) {
    return count <= 0 ? 0.0 : count * itemW + (count - 1) * gap;
}

inline double maxOffset(int count, double itemW, double gap, double viewW) {
    return std::max(0.0, contentWidth(count, itemW, gap) - viewW);
}

inline double clampOffset(double offset, int count, double itemW, double gap, double viewW) {
    return std::clamp(offset, 0.0, maxOffset(count, itemW, gap, viewW));
}

// Smallest scroll that brings item `index` fully into view.
inline double ensureVisible(double offset, int index, int count, double itemW, double gap, double viewW) {
    const double left = index * (itemW + gap);
    if (left < offset) {
        offset = left;
    } else if (left + itemW > offset + viewW) {
        offset = left + itemW - viewW;
    }
    return clampOffset(offset, count, itemW, gap, viewW);
}

// Index of the item under view-space x (0 = left edge of the viewport), or -1 on a gap / outside.
inline int itemAt(double viewX, double offset, int count, double itemW, double gap, double viewW) {
    if (viewX < 0 || viewX >= viewW) {
        return -1;
    }
    const double c = viewX + offset;
    const int i = static_cast<int>(c / (itemW + gap));
    if (i < 0 || i >= count || c - i * (itemW + gap) >= itemW) {
        return -1;
    }
    return i;
}

// Scrollbar thumb for a track of trackW pixels: start and length.
struct Thumb { double x, w; };
inline Thumb thumb(double offset, int count, double itemW, double gap, double viewW, double trackW) {
    const double total = contentWidth(count, itemW, gap);
    if (total <= viewW || total <= 0) {
        return {0.0, trackW};
    }
    const double w = std::max(24.0, trackW * viewW / total);
    const double mo = maxOffset(count, itemW, gap, viewW);
    return {(trackW - w) * (mo > 0 ? offset / mo : 0.0), w};
}

// Offset for a thumb whose left edge is at thumbX within the track (used when dragging).
inline double offsetFromThumb(double thumbX, int count, double itemW, double gap, double viewW, double trackW) {
    const Thumb t = thumb(0, count, itemW, gap, viewW, trackW);
    const double span = trackW - t.w;
    if (span <= 0) {
        return 0.0;
    }
    return clampOffset(thumbX / span * maxOffset(count, itemW, gap, viewW), count, itemW, gap, viewW);
}

} // namespace listscroll

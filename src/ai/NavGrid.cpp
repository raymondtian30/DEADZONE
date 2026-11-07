#include "ai/NavGrid.h"

#include <algorithm>
#include <cmath>
#include <queue>
#include <utility>

namespace {

constexpr int kDX[8] = {1, -1, 0, 0, 1, 1, -1, -1};
constexpr int kDY[8] = {0, 0, 1, -1, 1, -1, 1, -1};
constexpr float kDiag = 1.41421356f;

using QItem = std::pair<float, int>;
using MinQueue = std::priority_queue<QItem, std::vector<QItem>, std::greater<QItem>>;

} // namespace

void NavGrid::build(int mapW, int mapH, const std::function<bool(const IRect&)>& blocked,
                    const std::vector<IRect>& doorRects) {
    w_ = mapW / CELL;
    h_ = mapH / CELL;
    const int n = w_ * h_;
    walk_.assign(n, 0);
    door_.assign(n, -1);
    for (int cy = 0; cy < h_; cy++) {
        for (int cx = 0; cx < w_; cx++) {
            IRect r{cx * CELL, cy * CELL, CELL, CELL};
            walk_[index(cx, cy)] = blocked(r) ? 0 : 1;
        }
    }
    for (size_t d = 0; d < doorRects.size(); d++) {
        const IRect& r = doorRects[d];
        for (int cy = cellY(r.y); cy <= cellY(r.y + r.height - 1); cy++) {
            for (int cx = cellX(r.x); cx <= cellX(r.x + r.width - 1); cx++) {
                IRect c{cx * CELL, cy * CELL, CELL, CELL};
                if (inBounds(cx, cy) && c.intersects(r)) {
                    door_[index(cx, cy)] = static_cast<int>(d);
                }
            }
        }
    }

    // Connected components (doors count as passable).
    comp_.assign(n, -1);
    std::vector<int> sizes;
    std::vector<int> stack;
    for (int i = 0; i < n; i++) {
        if (!walk_[i] || comp_[i] >= 0) {
            continue;
        }
        int id = static_cast<int>(sizes.size());
        int size = 0;
        stack.push_back(i);
        comp_[i] = id;
        while (!stack.empty()) {
            int k = stack.back();
            stack.pop_back();
            size++;
            int kx = k % w_;
            int ky = k / w_;
            for (int d = 0; d < 4; d++) {
                int nx = kx + kDX[d];
                int ny = ky + kDY[d];
                if (walkable(nx, ny) && comp_[index(nx, ny)] < 0) {
                    comp_[index(nx, ny)] = id;
                    stack.push_back(index(nx, ny));
                }
            }
        }
        sizes.push_back(size);
    }
    largest_ = sizes.empty() ? -1
            : static_cast<int>(std::max_element(sizes.begin(), sizes.end()) - sizes.begin());

    cover_.clear();
    for (int cy = 0; cy < h_; cy++) {
        for (int cx = 0; cx < w_; cx++) {
            if (walkable(cx, cy) && door_[index(cx, cy)] < 0 && blockedNeighbours(cx, cy) > 0
                    && comp_[index(cx, cy)] == largest_) {
                cover_.push_back(index(cx, cy));
            }
        }
    }

    g_.assign(n, INF);
    parent_.assign(n, -1);
    stamp_.assign(n, 0);
    closed_.assign(n, 0);
    search_ = 0;
}

int NavGrid::cellX(double x) const {
    int c = static_cast<int>(std::floor(x / CELL));
    return std::max(0, std::min(w_ - 1, c));
}

int NavGrid::cellY(double y) const {
    int c = static_cast<int>(std::floor(y / CELL));
    return std::max(0, std::min(h_ - 1, c));
}

Vec2 NavGrid::center(int cx, int cy) const {
    return {cx * CELL + CELL * 0.5, cy * CELL + CELL * 0.5};
}

int NavGrid::blockedNeighbours(int cx, int cy) const {
    int count = 0;
    for (int d = 0; d < 8; d++) {
        if (!walkable(cx + kDX[d], cy + kDY[d])) {
            count++;
        }
    }
    return count;
}

bool NavGrid::nearestWalkable(double x, double y, int maxRing, int& outX, int& outY) const {
    const int cx = cellX(x);
    const int cy = cellY(y);
    if (walkable(cx, cy)) {
        outX = cx;
        outY = cy;
        return true;
    }
    for (int ring = 1; ring <= maxRing; ring++) {
        double best = 1e18;
        bool found = false;
        for (int dy = -ring; dy <= ring; dy++) {
            for (int dx = -ring; dx <= ring; dx++) {
                if (std::max(std::abs(dx), std::abs(dy)) != ring || !walkable(cx + dx, cy + dy)) {
                    continue;
                }
                Vec2 c = center(cx + dx, cy + dy);
                double d = (c.x - x) * (c.x - x) + (c.y - y) * (c.y - y);
                if (d < best) {
                    best = d;
                    outX = cx + dx;
                    outY = cy + dy;
                    found = true;
                }
            }
        }
        if (found) {
            return true;
        }
    }
    return false;
}

bool NavGrid::findPath(Vec2 from, Vec2 to, std::vector<Vec2>& out,
                       const std::function<double(int, int)>& extraCost, int maxExpand) const {
    out.clear();
    int sx, sy, gx, gy;
    if (!nearestWalkable(from.x, from.y, 2, sx, sy) || !nearestWalkable(to.x, to.y, 10, gx, gy)) {
        return false;
    }
    if (comp_[index(sx, sy)] != comp_[index(gx, gy)]) {
        return false;
    }
    const int start = index(sx, sy);
    const int goal = index(gx, gy);
    if (start == goal) {
        out.push_back(center(gx, gy));
        return true;
    }

    if (++search_ == 0) {
        std::fill(stamp_.begin(), stamp_.end(), 0);
        search_ = 1;
    }
    auto heuristic = [&](int cx, int cy) {
        int dx = std::abs(cx - gx);
        int dy = std::abs(cy - gy);
        return static_cast<float>(CELL) * (std::max(dx, dy) + (kDiag - 1) * std::min(dx, dy));
    };
    auto touch = [&](int i) {
        if (stamp_[i] != search_) {
            stamp_[i] = search_;
            g_[i] = INF;
            parent_[i] = -1;
            closed_[i] = 0;
        }
    };

    MinQueue open;
    touch(start);
    g_[start] = 0;
    open.push({heuristic(sx, sy), start});
    int expanded = 0;

    while (!open.empty()) {
        int cur = open.top().second;
        open.pop();
        if (closed_[cur]) {
            continue;
        }
        closed_[cur] = 1;
        if (cur == goal) {
            break;
        }
        if (++expanded > maxExpand) {
            return false;
        }
        int cx = cur % w_;
        int cy = cur / w_;
        for (int d = 0; d < 8; d++) {
            int nx = cx + kDX[d];
            int ny = cy + kDY[d];
            if (!walkable(nx, ny)) {
                continue;
            }
            if (d >= 4 && (!walkable(cx + kDX[d], cy) || !walkable(cx, cy + kDY[d]))) {
                continue;
            }
            int ni = index(nx, ny);
            touch(ni);
            if (closed_[ni]) {
                continue;
            }
            float step = d >= 4 ? CELL * kDiag : static_cast<float>(CELL);
            if (extraCost) {
                step += static_cast<float>(extraCost(nx, ny));
            }
            float ng = g_[cur] + step;
            if (ng < g_[ni]) {
                g_[ni] = ng;
                parent_[ni] = cur;
                open.push({ng + heuristic(nx, ny), ni});
            }
        }
    }

    if (stamp_[goal] != search_ || parent_[goal] < 0) {
        return false;
    }
    for (int k = goal; k != start; k = parent_[k]) {
        out.push_back(centerOf(k));
    }
    std::reverse(out.begin(), out.end());
    return true;
}

void NavGrid::flood(Vec2 from, double maxDist, const std::function<bool(int)>& doorClosed,
                    double doorExtra, std::vector<float>& out) const {
    out.assign(static_cast<size_t>(cells()), INF);
    int sx, sy;
    if (!nearestWalkable(from.x, from.y, 2, sx, sy)) {
        return;
    }
    const float limit = static_cast<float>(maxDist);
    MinQueue open;
    int start = index(sx, sy);
    out[start] = 0;
    open.push({0.0f, start});
    while (!open.empty()) {
        auto [dist, cur] = open.top();
        open.pop();
        if (dist > out[cur]) {
            continue;
        }
        int cx = cur % w_;
        int cy = cur / w_;
        for (int d = 0; d < 8; d++) {
            int nx = cx + kDX[d];
            int ny = cy + kDY[d];
            if (!walkable(nx, ny)) {
                continue;
            }
            if (d >= 4 && (!walkable(cx + kDX[d], cy) || !walkable(cx, cy + kDY[d]))) {
                continue;
            }
            int ni = index(nx, ny);
            float nd = dist + (d >= 4 ? CELL * kDiag : static_cast<float>(CELL));
            int door = door_[ni];
            if (door >= 0 && door_[cur] != door && doorClosed && doorClosed(door)) {
                nd += static_cast<float>(doorExtra);
            }
            if (nd < out[ni] && nd <= limit) {
                out[ni] = nd;
                open.push({nd, ni});
            }
        }
    }
}

float NavGrid::fieldAt(const std::vector<float>& field, double x, double y) const {
    int cx = cellX(x);
    int cy = cellY(y);
    float best = INF;
    for (int dy = -1; dy <= 1; dy++) {
        for (int dx = -1; dx <= 1; dx++) {
            if (walkable(cx + dx, cy + dy)) {
                float v = field[index(cx + dx, cy + dy)];
                if (dx != 0 || dy != 0) {
                    v += CELL;
                }
                best = std::min(best, v);
            }
        }
    }
    return best;
}

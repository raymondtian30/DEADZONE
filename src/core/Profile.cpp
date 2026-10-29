#include "core/Profile.h"

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <sstream>

bool Profile::buyOrEquipHelmet(int i) {
    if (i < 0 || i >= cosmetics::kHelmetCount) {
        return false;
    }
    if (!ownsHelmet(i)) {
        int price = cosmetics::helmet(i).price;
        if (money < price) {
            return false;
        }
        money -= price;
        helmetsOwned |= 1u << i;
    }
    helmet = i;
    return true;
}

bool Profile::buyOrEquipNvg(int i) {
    if (i < 0 || i >= cosmetics::kNvgCount) {
        return false;
    }
    if (!ownsNvg(i)) {
        int price = cosmetics::nvg(i).price;
        if (money < price) {
            return false;
        }
        money -= price;
        nvgOwned |= 1u << i;
    }
    nvg = i;
    return true;
}

bool Profile::load(const std::string& path) {
    if (path.empty()) {
        return false;
    }
    std::ifstream in(path);
    if (!in) {
        return false;
    }
    std::string line;
    while (std::getline(in, line)) {
        std::istringstream ls(line);
        std::string key;
        long long value = 0;
        if (!(ls >> key >> value)) {
            continue;
        }
        if (key == "money") {
            money = static_cast<int>(std::max(0LL, std::min(value, 99999999LL)));
        } else if (key == "uniform") {
            uniform = static_cast<int>(std::max(0LL, std::min<long long>(value, cosmetics::kUniformCount - 1)));
        } else if (key == "helmet") {
            helmet = static_cast<int>(std::max(0LL, std::min<long long>(value, cosmetics::kHelmetCount - 1)));
        } else if (key == "nvg") {
            nvg = static_cast<int>(std::max(0LL, std::min<long long>(value, cosmetics::kNvgCount - 1)));
        } else if (key == "helmets_owned") {
            helmetsOwned = static_cast<unsigned>(value) | 1u;
        } else if (key == "nvg_owned") {
            nvgOwned = static_cast<unsigned>(value) | 1u;
        }
    }
    // Never wear something that is not owned.
    if (!ownsHelmet(helmet)) {
        helmet = 0;
    }
    if (!ownsNvg(nvg)) {
        nvg = 0;
    }
    return true;
}

bool Profile::save(const std::string& path) const {
    if (path.empty()) {
        return false;
    }
    std::ofstream out(path, std::ios::trunc);
    if (!out) {
        return false;
    }
    out << "money " << money << "\n"
        << "uniform " << uniform << "\n"
        << "helmet " << helmet << "\n"
        << "nvg " << nvg << "\n"
        << "helmets_owned " << helmetsOwned << "\n"
        << "nvg_owned " << nvgOwned << "\n";
    return static_cast<bool>(out);
}

std::string defaultProfilePath() {
    const char* home = std::getenv("HOME");
    return std::string(home ? home : ".") + "/.fpsgame_profile.txt";
}

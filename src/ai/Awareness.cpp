#include "ai/Awareness.h"

#include <algorithm>

#include "core/Balance.h"

const char* awareName(AwareState s) {
    switch (s) {
        case AwareState::Unaware: return "UNAWARE";
        case AwareState::Suspicious: return "SUSPICIOUS";
        case AwareState::Alert: return "ALERT";
        case AwareState::Combat: return "COMBAT";
    }
    return "";
}

bool Awareness::raise(AwareState s) {
    if (s <= state) {
        return false;
    }
    state = s;
    if (s >= AwareState::Alert) {
        edge = 1;
    }
    return true;
}

bool Awareness::hear(double marginDb, bool alarming, bool suspicionOnly) {
    if (marginDb <= 0) {
        return false;
    }
    sinceStimulus = 0;
    if (suspicionOnly) {
        suspicion = std::max(suspicion, std::min(bal::SUSPICIOUS_AT, suspicion + marginDb * bal::SUSPICION_PER_DB));
        return suspicion >= bal::SUSPICIOUS_AT && raise(AwareState::Suspicious);
    }
    if (alarming && marginDb >= bal::ALARM_MARGIN_DB) {
        suspicion = 100;
        return raise(AwareState::Alert);
    }
    suspicion = std::min(100.0, suspicion + marginDb * bal::SUSPICION_PER_DB);
    if (suspicion >= bal::ALERT_AT) {
        return raise(AwareState::Alert);
    }
    if (suspicion >= bal::SUSPICIOUS_AT) {
        return raise(AwareState::Suspicious);
    }
    return false;
}

bool Awareness::see(double rate, double dt) {
    sinceSeen = 0;
    sinceStimulus = 0;
    sight = std::min(1.0, sight + rate * dt);
    if (sight >= 1.0) {
        suspicion = 100;
        return raise(AwareState::Combat);
    }
    if (sight >= bal::GLIMPSE_AT) {
        suspicion = std::max(suspicion, bal::SUSPICIOUS_AT + 5);
        return raise(AwareState::Suspicious);
    }
    return false;
}

void Awareness::notSeeing(double dt) {
    sinceSeen += dt;
    if (state != AwareState::Combat) {
        sight = std::max(0.0, sight - bal::SIGHT_DECAY * dt);
    }
}

bool Awareness::alarm() {
    sinceStimulus = 0;
    suspicion = 100;
    return raise(AwareState::Alert);
}

void Awareness::update(double dt) {
    sinceStimulus += dt;
    edge = std::max(0.0, edge - bal::EDGE_DECAY * dt);

    if (state == AwareState::Combat) {
        fought = true;
    }
    switch (state) {
        case AwareState::Combat:
            if (sinceSeen > bal::COMBAT_LOSE_SIGHT) {
                state = AwareState::Alert;
                sight = 0.6;  // they know what they are looking for
                sinceStimulus = 0;
            }
            break;
        case AwareState::Alert:
            if (sinceStimulus > (fought ? bal::ALERT_HOLD_AFTER_FIGHT : bal::ALERT_HOLD) && floor < AwareState::Alert) {
                state = AwareState::Suspicious;
                suspicion = bal::SUSPICIOUS_AT + 15;
                sinceStimulus = 0;
            }
            break;
        case AwareState::Suspicious:
            suspicion = std::max(0.0, suspicion - bal::SUSPICION_DECAY_SUSPICIOUS * dt);
            // (#858) After a fight it takes longer, but he does go back to his post in the end.
            if (sinceStimulus > (fought ? bal::SUSPICIOUS_HOLD_AFTER_FIGHT : bal::SUSPICIOUS_HOLD)
                    && suspicion < bal::SUSPICIOUS_AT && floor < AwareState::Suspicious) {
                state = AwareState::Unaware;
            }
            break;
        case AwareState::Unaware:
            suspicion = std::max(0.0, suspicion - bal::SUSPICION_DECAY_UNAWARE * dt);
            break;
    }
}

#include "AnalogInputDiscovery.h"

namespace {

int absoluteDifference(int first, int second) {
    return first >= second ? first - second : second - first;
}

int minimum(int first, int second) {
    return first < second ? first : second;
}

bool inRange(int value, int maximum) {
    return value >= 0 && value <= maximum;
}

bool centerBetweenEndpoints(int first, int center, int last) {
    return first < last
        ? first < center && center < last
        : last < center && center < first;
}

}  // namespace

bool AnalogInputDiscovery_isElectricallyStable(
    const AnalogInputDiscoveryCandidate &candidate,
    int adcMaximum
) {
    if (candidate.gpio < 0 || adcMaximum <= 0 ||
        !inRange(candidate.baseline, adcMaximum) ||
        !inRange(candidate.pulledUp, adcMaximum) ||
        !inRange(candidate.pulledDown, adcMaximum) ||
        !inRange(candidate.restored, adcMaximum)) return false;

    const int pullSpan = absoluteDifference(
        candidate.pulledUp,
        candidate.pulledDown
    );
    const int restoreDrift = absoluteDifference(
        candidate.baseline,
        candidate.restored
    );
    return pullSpan < adcMaximum / 2 &&
        restoreDrift <= adcMaximum / 8;
}

AnalogInputDiscoveryOutcome AnalogInputDiscovery_select(
    const AnalogInputDiscoveryCandidate *candidates,
    size_t candidateCount,
    int adcMaximum
) {
    AnalogInputDiscoveryOutcome outcome;
    if (candidates == nullptr || candidateCount == 0 || adcMaximum <= 0) {
        return outcome;
    }

    const int minimumEndpointTravel = adcMaximum / 4;
    const int minimumSideTravel = adcMaximum / 8;
    const int maximumCenterDrift = adcMaximum / 8;
    const int dominanceMargin = adcMaximum / 16;
    int bestScore = -1;
    int secondScore = -1;
    const AnalogInputDiscoveryCandidate *best = nullptr;

    for (size_t index = 0; index < candidateCount; index++) {
        const AnalogInputDiscoveryCandidate &candidate = candidates[index];
        if (!AnalogInputDiscovery_isElectricallyStable(
                candidate,
                adcMaximum
            )) continue;

        const int first = candidate.positions[0];
        const int center = candidate.positions[1];
        const int last = candidate.positions[2];
        if (!inRange(first, adcMaximum) ||
            !inRange(center, adcMaximum) ||
            !inRange(last, adcMaximum)) continue;

        const int endpointTravel = absoluteDifference(first, last);
        const int firstSideTravel = absoluteDifference(first, center);
        const int lastSideTravel = absoluteDifference(last, center);
        const int centerDrift = absoluteDifference(
            center,
            candidate.restored
        );
        if (endpointTravel < minimumEndpointTravel ||
            firstSideTravel < minimumSideTravel ||
            lastSideTravel < minimumSideTravel ||
            centerDrift > maximumCenterDrift ||
            !centerBetweenEndpoints(first, center, last)) continue;

        // A large complete travel is useful, but the weaker half and the
        // repeatable center keep one noisy endpoint from winning by itself.
        const int score = endpointTravel +
            minimum(firstSideTravel, lastSideTravel) - centerDrift;
        if (score > bestScore) {
            secondScore = bestScore;
            bestScore = score;
            best = &candidate;
        } else if (score > secondScore) {
            secondScore = score;
        }
    }

    if (best == nullptr) return outcome;
    if (secondScore >= 0 && bestScore - secondScore < dominanceMargin) {
        outcome.code = ANALOG_INPUT_DISCOVERY_AMBIGUOUS;
        return outcome;
    }

    outcome.code = ANALOG_INPUT_DISCOVERY_FOUND;
    outcome.gpio = best->gpio;
    for (uint8_t position = 0;
         position < ANALOG_INPUT_DISCOVERY_POSITION_COUNT;
         position++) {
        outcome.captures[position] = best->positions[position];
    }
    return outcome;
}

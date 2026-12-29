#include "Reading.h"

#include <algorithm>
#include <cmath>

#include "Words.h"

namespace rp {

using words::percent;
using words::say;

namespace {

const size_t kNameShown = 40, kNameEnd = 14;                             // of a file's name, in letters

bool usable(int n) { return n >= 2 && n <= 4; }                          // the odds start at Ring 2

// "Ring 2", "Rings 2 and 3", "Rings 2, 3 and 4"
std::string ringsText(const std::vector<int>& numbers) {
    if (numbers.size() == 1) return say("Ring %1", numbers[0]);
    std::string first;
    for (size_t i = 0; i + 1 < numbers.size(); ++i) first += (i ? ", " : "") + std::to_string(numbers[i]);
    return say("Rings %1 and %2", first, numbers.back());
}

// What to call a picture in a sentence. A long file name loses its middle: it could not be broken over two lines.
std::string called(const std::string& name) {
    if (name.empty()) return "the picture";
    std::vector<size_t> letters;                                         // where each one starts
    for (size_t i = 0; i < name.size(); ++i) if ((static_cast<unsigned char>(name[i]) & 0xC0) != 0x80) letters.push_back(i);
    if (letters.size() <= kNameShown) return name;
    return name.substr(0, letters[kNameShown - kNameEnd - 1]) + "…" + name.substr(letters[letters.size() - kNameEnd]);
}

std::string nameOf(const DataSet& data, int map) {
    return map >= 0 && map < int(data.maps.size()) ? Session::mapInWords(data.maps[size_t(map)].name) : std::string();
}

} // namespace

Confidence mapConfidence(double strength) { return strength >= .40 ? Confidence::High : strength >= .25 ? Confidence::Medium : Confidence::Low; }
Confidence ringConfidence(double score) { return score >= 2.2 ? Confidence::High : score >= 1.4 ? Confidence::Medium : Confidence::Low; }
std::string confidenceWord(Confidence confidence) { return confidence == Confidence::High ? "high" : confidence == Confidence::Medium ? "medium" : "low"; }
std::string matchText(double strength) { return say("Match %1 (%2)", percent(std::clamp(strength, 0.0, 1.0)), confidenceWord(mapConfidence(strength))); }

// ---- The rings

int Reading::newestRing() const {
    int newest = 0;
    for (const DetectedRing& ring : rings) if (usable(ring.n + shift)) newest = std::max(newest, ring.n + shift);
    return newest;
}

bool Reading::onlyRing1() const {
    return !newestRing() && std::any_of(rings.begin(), rings.end(), [this](const DetectedRing& ring) { return ring.n + shift == 1; });
}

std::vector<Session::Ring> Reading::placed(const DataSet& data) const {
    std::vector<Session::Ring> out;
    if (!found() || mapIndex >= int(data.maps.size())) return out;
    const double size = data.maps[size_t(mapIndex)].sizeMeters;
    for (const DetectedRing& ring : rings) if (usable(ring.n + shift)) out.push_back({ring.n + shift, ring.u * size, ring.v * size, false});
    return out;
}

// ---- The card

std::string Reading::title() const {
    return source == Source::Screen ? "Read off your screen" : source == Source::Camera ? "Read off your photo" : say("Read from %1", called(name));
}

std::string Reading::mapNote(const DataSet& data) const { return found() ? matchText(strength) : say("No match with %1", nameOf(data, askedMap)); }

std::optional<Confidence> Reading::ringSure() const {
    const int newest = newestRing();
    if (!newest) return std::nullopt;
    double score = 0;
    for (const DetectedRing& ring : rings) if (ring.n + shift == newest) score = ring.score;
    const Confidence sure = ringConfidence(score);
    return partHidden() && sure == Confidence::High ? Confidence::Medium : sure;  // a part of a circle fits more than one ring
}

std::string Reading::ringNote() const {
    const std::optional<Confidence> sure = ringSure();
    return sure ? "Confidence: " + confidenceWord(*sure) : onlyRing1() ? "Ring 1 only" : "No ring found";
}

// ---- The status line

std::string Reading::started() const {
    return source == Source::Screen ? "Reading the map off your screen..." : source == Source::Camera ? "Reading your photo..." : say("Reading %1...", called(name));
}

std::string Reading::notOpened() const {
    return source == Source::Screen   ? "The screen could not be captured. Try again."
           : source == Source::Camera ? "The camera gave no picture. Try again."
                                      : say("%1 did not open as a picture. Try a PNG or JPG screenshot.", called(name));
}

std::string Reading::noMap() const {
    return source == Source::File ? say("No map detected in %1 — use a screenshot of the in-game map and try again.", called(name))
                                  : "No map detected — open the map and try again.";
}

std::string Reading::summary(const DataSet& data) const {
    const std::string map = nameOf(data, mapIndex);
    std::vector<int> numbers;
    for (const DetectedRing& ring : rings) if (usable(ring.n + shift)) numbers.push_back(ring.n + shift);
    if (!numbers.empty()) {
        const std::string from = source == Source::Screen ? "off your screen" : source == Source::Camera ? "off your photo" : say("from %1", called(name));
        const std::string check = !partHidden()            ? (numbers.size() > 1 ? "Check them, then confirm." : "Check it, then confirm.")
                                  : source == Source::Screen ? "Ring Predictor's window hid part of the map: check the ring, then confirm."
                                                             : "Light on the screen hides part of the map: check the ring, then confirm.";
        return say("%1, %2 read %3. %4", map, ringsText(numbers), from, check);
    }
    // Ring 1 by itself is only ever read when all of it shows, and Ring 2 would lie inside it: nothing is in the way then
    if (onlyRing1()) return say("%1, Ring 1 only. The odds start at Ring 2: read the map again once Ring 2 shows.", map);
    if (!partHidden()) return say("%1, but no ring found. Tap the map to place your newest ring.", map);
    return say(source == Source::Screen ? "%1, but no ring found. Move Ring Predictor's window off the map and read it again."
                                        : "%1, but no ring found. Light on the screen hides part of the map. Tilt the phone a little and take it again.", map);
}

std::string readingAgainAs(const DataSet& data, int map) { return say("Reading it again as %1...", nameOf(data, map)); }

std::string Reading::readAgain(const DataSet& data) const {
    return found() ? say("Read again as %1. Check it, then confirm.", nameOf(data, mapIndex))
                   : say("The picture does not match %1. Pick another map, or tap the map to place your ring.", nameOf(data, askedMap));
}

std::string Reading::renumbered() const { return say("Taken as Ring %1. Check it, then confirm.", newestRing()); }

std::string Reading::confirmed(const DataSet& data) const {
    const int n = newestRing();
    const std::string on = nameOf(data, map());
    return n ? say("Confirmed: Ring %1 on %2.", n, on) : say("Confirmed: %1.", on);
}

} // namespace rp

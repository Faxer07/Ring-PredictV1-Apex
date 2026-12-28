// A picture that has been read: which map it shows, which rings, how far to trust that, and how to say it. Standard C++
// only: the Windows program fills it from a screenshot (CaptureFlow.h), the phone version from a photo (web/).
#pragma once

#include <optional>
#include <string>
#include <vector>

#include "DataModels.h"
#include "Session.h"

namespace rp {

enum class RingKind {
    Closed,                            // the storm stands at this circle
    Next,                              // the pale disc: where the storm goes next
    Revealed                           // the green disc: known ahead of time from a scan
};

struct DetectedRing {
    RingKind kind = RingKind::Next;
    int n = 0;                         // ring number, 1 to 4
    double u = 0, v = 0, r = 0;        // its middle and radius on the map, where the whole map is 1 wide and 1 high
    double score = 0;                  // how evenly the paint steps across the circle: 1 is the least that is accepted
};

enum class Confidence { Low, Medium, High };
// How far to trust a map match of this strength. Low is anything accepted at all (MapDetector::kAccept), Medium from
// 0.25, High from 0.40. Screenshots of the game score 0.4 to 0.85.
Confidence mapConfidence(double strength);
// How far to trust a ring with this score. High from 2.2, Medium from 1.4. Rings on screenshots of the game score 1.4
// to 4.6; what is no ring stays under 0.6.
Confidence ringConfidence(double score);
std::string confidenceWord(Confidence confidence);                       // high, medium, low
// "Match 86% (high)": how well the picture agrees with the map, and what to make of that
std::string matchText(double strength);

struct Reading {
    enum class Source {
        Screen,                        // what the screen showed when the capture was asked for
        File,                          // a picture the user picked or pasted
        Camera                         // a photo taken just now
    };
    Source source = Source::File;
    std::string name;                  // of the file; may be empty
    int mapIndex = -1;                 // -1: no match
    int askedMap = -1;                 // the map the user named, when the picture was read again as that one
    double strength = 0;               // how well the map matches, 0 to 1
    double hidden = 0;                 // share of the map that nothing is known of: behind a window, or burnt out by light
    std::vector<DetectedRing> rings;   // smallest number first
    int shift = 0;                     // added to every ring number, after the user corrected the ring

    bool found() const { return mapIndex >= 0; }
    int map() const { return found() ? mapIndex : askedMap; }            // the one to show
    int newestRing() const;            // the largest number a ring can be placed as, 2 to 4; 0 when there is none
    // The user says the newest ring is this one: all of them move along
    void renumber(int newest) { if (newestRing()) shift += newest - newestRing(); }
    std::vector<Session::Ring> placed(const DataSet& data) const;        // Rings 2 to 4, in meters on the map
    std::optional<Confidence> ringSure() const;                          // how far to trust the newest ring; nothing without one

    // On the card that asks whether this is right
    std::string title() const;                                           // "Read off your screen"
    std::string mapNote(const DataSet& data) const;                      // "Match 86% (high)"
    std::string ringNote() const;                                        // "Confidence: high"

    // In the status line
    std::string started() const;                                         // "Reading the map off your screen..."
    std::string notOpened() const;                                       // it is no picture
    std::string noMap() const;
    std::string summary(const DataSet& data) const;                      // "Storm Point, Ring 2 read off your screen. Check it, then confirm."
    std::string readAgain(const DataSet& data) const;                    // after another map was named
    std::string renumbered() const;                                      // after another ring was named
    std::string confirmed(const DataSet& data) const;

    // Enough of the map is hidden to be worth a word
    bool partHidden() const { return hidden >= .1; }
    bool onlyRing1() const;            // Ring 1 shows and nothing the odds could start from
};

// "Reading it again as Olympus...": what is said while a picture is compared with the map the user named
std::string readingAgainAs(const DataSet& data, int map);

inline constexpr const char* kDiscarded = "Discarded. Your rings are as they were.";

} // namespace rp

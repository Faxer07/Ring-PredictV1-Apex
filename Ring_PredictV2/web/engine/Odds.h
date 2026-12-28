// The rings, the odds and the words for the page in the browser. The page asks in JSON and is answered in JSON;
// site/js/odds.js is the other side. Standard C++ only, so the tests run it without a browser (tests/tst_web.cpp).
//
// A request names what to do, and an answer brings the view that follows from it:
//
//   {"do": "data", "texts": [maps, zoneStats, recordedGames]}     the data files' text   -> "info": the maps themselves
//   {"do": "view"}                                                nothing but the view
//   {"do": "map", "index": 3}    {"do": "stage", "ring": 3}       another map, another ring to place
//   {"do": "tap", "x": 900, "y": 1200}                            the ring to be placed goes here (meters)
//   {"do": "drag", "ring": 2, "x": .., "y": .., "first": true}    "first" with the first step of a drag: one step for Undo
//   {"do": "undo"}    {"do": "newGame"}
//   {"do": "reading", "source": "camera", "name": ""}             a picture is about to be read
//   {"do": "read", "source": .., "name": .., "opened": true, ...} what came of it: the fields of Reader's answer, and "asked":
//                                                                 the map it was compared with alone, if there was one
//   {"do": "ring", "ring": 3}    {"do": "confirm"}    {"do": "discard"}      the answers to "is this right?"
//   {"do": "page", "map": 0, "poi": 4}                            a location's page      -> "page"
//   {"do": "import", "files": [{name, text}], "inUse": [..3]}     files the user picked  -> "texts", "isNew"
//   {"do": "save"}    {"do": "restore", "saved": ..}              the rings, to keep while the page is closed -> "saved"
//
// An answer may also carry "status", a line to show with its kind (busy, good, info, warn, bad), and "readAs": the page then
// has the picture read again, compared with that map alone. What cannot be done is answered with "error".
#pragma once

#include <array>
#include <memory>
#include <string>

namespace rp::web {

class Odds {
public:
    Odds();
    ~Odds();
    Odds(const Odds&) = delete;
    Odds& operator=(const Odds&) = delete;

    std::string answer(const std::string& request);      // never throws

private:
    struct Impl;
    std::unique_ptr<Impl> d_;
};

} // namespace rp::web

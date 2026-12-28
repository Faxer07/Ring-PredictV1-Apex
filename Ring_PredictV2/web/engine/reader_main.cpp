// What reader.wasm offers to site/js/reader-worker.js. Text that is handed out stays valid until the next call.
#include <exception>
#include <string>

#include <emscripten/emscripten.h>
#include <nlohmann/json.hpp>

#include "Reader.h"

namespace {

rp::web::Reader reader;
std::string said;

// Nothing may be thrown into JavaScript: a failure is an answer too
template <class Work> const char* answer(const Work& work) {
    try {
        said = work();
    } catch (const std::exception& e) {
        said = nlohmann::json{{"error", e.what()}}.dump(-1, ' ', false, nlohmann::json::error_handler_t::replace);
    }
    return said.c_str();
}

} // namespace

extern "C" {

EMSCRIPTEN_KEEPALIVE const char* rp_maps(const char* mapsJson) {
    return answer([&] { return reader.setMaps(mapsJson); });
}
EMSCRIPTEN_KEEPALIVE unsigned char* rp_room(int width, int height) { return reader.room(width, height); }
EMSCRIPTEN_KEEPALIVE void rp_keep(const char* file) { reader.keepAs(file); }
EMSCRIPTEN_KEEPALIVE const char* rp_learn() {
    return answer([] { reader.learn(); return std::string("true"); });
}
EMSCRIPTEN_KEEPALIVE const char* rp_read(int look, int onlyMap) {
    return answer([&] { return reader.read(static_cast<rp::web::Reader::Look>(look), onlyMap); });
}
EMSCRIPTEN_KEEPALIVE const unsigned char* rp_flat() { return reader.flat().data; }

} // extern "C"

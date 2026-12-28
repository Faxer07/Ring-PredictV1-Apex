// What odds.wasm offers to site/js/odds-worker.js: one function, JSON in and JSON out. The answer stays valid until the next
// call.
#include <string>

#include <emscripten/emscripten.h>

#include "Odds.h"

extern "C" EMSCRIPTEN_KEEPALIVE const char* rp_answer(const char* request) {
    static rp::web::Odds odds;
    static std::string said;
    said = odds.answer(request);
    return said.c_str();
}

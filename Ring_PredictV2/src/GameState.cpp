#include "GameState.h"

#include <algorithm>
#include <cmath>

#include <QLocale>

#include "PoiStats.h"

namespace rp {

namespace {

// A ring may poke this far out of a bigger one before it counts as an overlap: taps are not that exact,
// and rings that touch the edge of the one before are common
const double kClashTolerance = 25.0;
const int kUndoSteps = 40;
const int kHistogramBars = 6;

QString sideOf(double fromX, double fromY, double toX, double toY) { return QString::fromStdString(compassSide(fromX, fromY, toX, toY)); }
QString upper(const std::string& s) { return QString::fromStdString(s).toUpper(); }

// A point in words, for use inside a sentence: "at Bean", "beside Bean" or "between Bean and The Pylon"
QString whereabouts(const MapInfo& map, double x, double y) {
    const QString place = QString::fromStdString(placeName(map, x, y));
    if (place.isEmpty()) return {};
    return place.startsWith("Beside ") || place.startsWith("Between ") ? QString(place).replace(0, 1, QLatin1Char('b')) : "at " + place;
}

} // namespace

GameState::GameState(std::shared_ptr<const DataSet> data, QObject* parent) : QObject(parent) {
    data_ = std::move(data);
    engine_ = std::make_unique<PredictionEngine>(data_);
    map_ = data_->maps.empty() ? -1 : 0;
    solve();
}

void GameState::setData(std::shared_ptr<const DataSet> data) {
    const std::string selected = map() ? map()->name : std::string();
    data_ = std::move(data);
    engine_ = std::make_unique<PredictionEngine>(data_);
    map_ = data_->mapIndex(selected);
    if (map_ < 0) {                                              // the selected map is gone: show the first one
        map_ = data_->maps.empty() ? -1 : 0;
        stage_ = 2;
        for (int n : {4, 3, 2}) if (at(n)) { stage_ = n; break; }
    }
    // rings on a map that has shrunk stay inside it
    if (const MapInfo* m = map()) for (auto& [n, p] : mine()) { p.x = std::clamp(p.x, 0.0, m->sizeMeters); p.y = std::clamp(p.y, 0.0, m->sizeMeters); }
    update();
}

const MapInfo* GameState::map() const { return map_ >= 0 && map_ < int(data_->maps.size()) ? &data_->maps[size_t(map_)] : nullptr; }
QString GameState::mapName() const { return map() ? QString::fromStdString(map()->name) : QString(); }

void GameState::setMap(int index) {
    if (index < 0 || index >= int(data_->maps.size()) || index == map_) return;
    map_ = index;
    stage_ = 2;                                                  // on another map, carry on from its newest ring
    for (int n : {4, 3, 2}) if (at(n)) { stage_ = n; break; }
    update();
}
bool GameState::setMapByName(const QString& name) {
    const int index = data_->mapIndex(name.toStdString());
    if (index < 0) return false;
    setMap(index);
    return true;
}
void GameState::setStage(int ring) {
    if (ring < 2 || ring > 4 || ring == stage_) return;
    stage_ = ring;
    update();
}

// ---- The player's rings

std::map<int, Point>& GameState::mine() { return rings_[map()->name]; }
const std::map<int, Point>* GameState::mineOrNull() const {
    if (!map()) return nullptr;
    const auto it = rings_.find(map()->name);
    return it == rings_.end() ? nullptr : &it->second;
}
std::optional<Point> GameState::ring(int n) const {
    const auto* placed = mineOrNull();
    if (!placed) return std::nullopt;
    const auto it = placed->find(n);
    return it == placed->end() ? std::nullopt : std::optional<Point>(it->second);
}
std::optional<GameState::Ring> GameState::at(int n) const {
    const auto p = ring(n);
    return p ? std::optional<Ring>(Ring{n, p->x, p->y, false}) : std::nullopt;
}
bool GameState::hasPlacedRings() const {
    const auto* placed = mineOrNull();
    return placed && !placed->empty();
}
// The ring the odds come from: the one being placed, else the nearest ring that is placed, else an example Ring 2
GameState::Ring GameState::focus() const {
    for (int n : {stage_, stage_ - 1, stage_ - 2, stage_ + 1, stage_ + 2}) if (const auto p = at(n)) return *p;
    const MapInfo* m = map();
    return m ? Ring{2, m->exampleRing.x, m->exampleRing.y, true} : Ring{2, 0, 0, true};
}
std::optional<GameState::Ring> GameState::parent() const {
    for (int n = stage_ - 1; n >= 2; n--) if (const auto p = at(n)) return p;
    return std::nullopt;
}
std::optional<GameState::Ring> GameState::adjustable() const {
    if (const auto p = at(stage_)) return p;
    if (stage_ == 2 && map() && isExample()) return focus();
    return std::nullopt;
}

void GameState::put(int n, double x, double y) {
    const MapInfo* m = map();
    mine()[n] = {std::clamp(x, 0.0, m->sizeMeters), std::clamp(y, 0.0, m->sizeMeters)};
}
void GameState::keep() {
    std::vector<Past>& list = past_[map()->name];
    list.push_back({stage_, mine()});
    if (int(list.size()) > kUndoSteps) list.erase(list.begin());
}

void GameState::placeRing(int n, double x, double y) {
    if (!map() || n < 2 || n > 4 || !std::isfinite(x) || !std::isfinite(y)) return;
    keep();
    put(n, x, y);
    update();
}
void GameState::beginDrag() { if (map()) keep(); }
void GameState::dragRing(int n, double x, double y) {
    if (!map() || n < 2 || n > 4 || !std::isfinite(x) || !std::isfinite(y)) return;
    put(n, x, y);
    update();
}
void GameState::newGame() {
    if (!map()) return;
    keep();
    mine().clear();
    stage_ = 2;
    update();
    emit cleared();
}
bool GameState::canUndo() const {
    if (!map()) return false;
    const auto it = past_.find(map()->name);
    return it != past_.end() && !it->second.empty();
}
void GameState::undo() {
    if (!canUndo()) return;
    std::vector<Past>& list = past_[map()->name];
    stage_ = list.back().stage;
    mine() = list.back().rings;
    list.pop_back();
    update();
}

void GameState::applyDetectedRings(int mapIndex, const std::vector<Ring>& rings) {
    if (mapIndex < 0 || mapIndex >= int(data_->maps.size())) return;
    std::vector<Ring> use;
    for (const Ring& r : rings) if (r.n >= 2 && r.n <= 4 && std::isfinite(r.x) && std::isfinite(r.y)) use.push_back(r);
    if (mapIndex != map_) { map_ = mapIndex; stage_ = 2; for (int n : {4, 3, 2}) if (at(n)) { stage_ = n; break; } }
    if (!use.empty()) {
        const MapInfo& m = *map();
        keep();
        const Ring& first = *std::min_element(use.begin(), use.end(), [](const Ring& a, const Ring& b) { return a.n < b.n; });
        // rings from an earlier game go: those the screenshot replaces, and bigger ones the detected ring does not fit in
        for (int n = 2; n <= 4; n++) {
            const auto p = at(n);
            if (p && (n >= first.n || std::hypot(p->x - first.x, p->y - first.y) > m.ringRadii[size_t(n) - 1] - m.ringRadii[size_t(first.n) - 1] + kClashTolerance)) mine().erase(n);
        }
        stage_ = first.n;
        for (const Ring& r : use) { put(r.n, r.x, r.y); stage_ = std::max(stage_, r.n); }
    }
    update();
}

GameState::Snapshot GameState::snapshot() const { return {map() ? map()->name : std::string(), stage_, rings_}; }
void GameState::restore(const Snapshot& s) {
    rings_ = s.rings;
    const int index = data_->mapIndex(s.map);
    if (index >= 0) map_ = index;
    stage_ = std::clamp(s.stage, 2, 4);
    update();
}

// ---- Words

QString GameState::percentText(double share) { return QString::number(int(std::lround(share * 100))) + "%"; }
QString GameState::numberText(int value) { return QLocale(QLocale::English, QLocale::UnitedStates).toString(value); }

QString GameState::mapInWords(const QString& name) {
    if (name != name.toUpper()) return name;                     // somebody has written it as a name already
    QString words = name.toLower();
    for (int i = 0; i < words.size(); i++)
        if (i == 0 || words[i - 1].isSpace() || words[i - 1] == QLatin1Char('-')) words[i] = words[i].toUpper();
    return words;
}

QString GameState::offsetText(int ring, double ringX, double ringY, double spotX, double spotY) {
    const double d = std::hypot(spotX - ringX, spotY - ringY);
    if (d < stageTuning(ring).spot * .35) return QStringLiteral("RIGHT IN THE MIDDLE OF RING %1").arg(ring);
    const int by = ring == 4 ? 5 : 10;
    return QStringLiteral("%1 M %2 OF CENTER").arg(int(std::lround(d / by)) * by).arg(sideOf(ringX, ringY, spotX, spotY));
}

// A ring that pokes out of a bigger ring the player placed
QString GameState::clashText() const {
    const MapInfo* m = map();
    if (!m) return {};
    for (int a = 2; a < 4; a++) for (int b = a + 1; b <= 4; b++) {
        const auto p = at(a), q = at(b);
        if (!p || !q) continue;
        const double over = std::hypot(p->x - q->x, p->y - q->y) - (m->ringRadii[size_t(a) - 1] - m->ringRadii[size_t(b) - 1]);
        if (over > kClashTolerance)
            return QStringLiteral("RING %1 STICKS OUT OF YOUR RING %2 BY ABOUT %3 M, WHICH THE GAME NEVER ALLOWS. ONE OF THE TWO CIRCLES IS OFF.")
                .arg(b).arg(a).arg(int(std::lround(over / 5)) * 5);
    }
    return {};
}

QString GameState::instruction(bool zoomedIn) const {
    if (!map()) return QStringLiteral("NO MAPS IN MAPS.JSON. ADD ONE, OR RESET THE DATA IN SETTINGS.");
    if (adjustable()) {
        return zoomedIn ? QStringLiteral("DRAG UNTIL THE CIRCLE MATCHES YOUR RING %1.").arg(stage_)
                        : QStringLiteral("TAP TO MOVE RING %1, OR ZOOM IN TO ADJUST.").arg(stage_);
    }
    if (const auto up = parent()) return QStringLiteral("TAP INSIDE RING %1 TO PLACE RING %2.").arg(up->n).arg(stage_);
    return QStringLiteral("TAP THE MAP TO PLACE RING %1.").arg(stage_);
}

QString GameState::ringCaption(int n) const {
    const MapInfo* m = map();
    if (!m) return {};
    if (const auto p = at(n)) return "Placed " + whereabouts(*m, p->x, p->y);
    if (const RingAccuracy* a = m->accuracyFor(n))
        return QStringLiteral("Right %1 of the time").arg(percentText(a->top1));
    return QStringLiteral("Accuracy: N/A (PLACEHOLDER)");
}

// ---- The odds, and what is said about them

void GameState::solve() {
    prediction_ = Prediction{};
    results_ = Results{};
    const MapInfo* m = map();
    if (!m) return;
    const Ring f = focus();
    const QString name = mapName(), nameInWords = mapInWords(name);
    Results& r = results_;
    r.ring = f.n;
    r.mapName = name;

    r.accuracyHeading = QStringLiteral("HOW OFTEN IT'S RIGHT FROM RING %1 ON %2").arg(f.n).arg(name);
    const RingAccuracy* tested = m->accuracyFor(f.n);
    if (tested) {
        r.accuracy = {
            {tested->top1, percentText(tested->top1), QStringLiteral("Spot 1")},
            {tested->top3, percentText(tested->top3), QStringLiteral("Any of the three spots")},
            {tested->ringCenter, percentText(tested->ringCenter), QStringLiteral("Just guessing the middle of Ring %1").arg(f.n)},
        };
        r.accuracyNote = QStringLiteral("Tested on %1 recorded games, predicting each one from the others. Right means the last ring was centered within %2 m of the spot.")
            .arg(numberText(tested->gamesTested)).arg(int(stageTuning(f.n).spot));
        if (!m->note.empty()) r.accuracyNote += " " + QString::fromStdString(m->note);
    } else {
        r.accuracyPlaceholder = true;
        r.accuracyNote = QStringLiteral("N/A (PLACEHOLDER): nothing has been measured for Ring %1 on %2 yet. Add an \"accuracy\" entry to maps.json.").arg(f.n).arg(nameInWords);
    }

    prediction_ = engine_->predict(map_, f.n, f.x, f.y);
    Prediction& p = prediction_;
    // recorded rings all but never have this little behind them
    if (tested && p.weight < tested->rareEvidence / 10) { p.heat.clear(); p.spots.clear(); }
    std::erase_if(p.spots, [](const Spot& s) { return s.p < .01; });

    const QString clash = clashText();
    if (!clash.isEmpty()) {                                      // no prediction until the rings fit inside each other
        p.heat.clear(); p.spots.clear();
        r.warning = clash;
        return;
    }
    const double far = std::hypot(f.x - m->pullCenter.x, f.y - m->pullCenter.y);
    const int d = int(std::lround(far / 10)) * 10;
    if (p.spots.empty()) {
        p.heat.clear();
        r.warning = p.gamesOnMap == 0
            ? QStringLiteral("NO ODDS FOR %1 YET: ITS ZONE STATISTICS ARE PLACEHOLDERS (0.00) AND IT HAS NO RECORDED GAMES. PUT REAL VALUES IN ZONESTATS.JSON.").arg(name)
            : QStringLiteral("NONE OF THE %1 RECORDED GAMES ON %2 HAD A RING %3 LIKE THIS, SO THERE ARE NO ODDS TO SHOW. CHECK THE MAP AND THE CIRCLE.").arg(numberText(p.gamesOnMap)).arg(name).arg(f.n);
        if (far > m->pullInner)
            r.explanation = QStringLiteral("By the pull rule alone, lean %1, away from the pull center.").arg(sideOf(m->pullCenter.x, m->pullCenter.y, f.x, f.y).toLower());
        return;
    }

    r.hasPrediction = true;
    if (tested && p.weight < tested->rareEvidence)
        r.warning = QStringLiteral("RING %1 HARDLY EVER LANDS HERE. CHECK THE MAP AND THE CIRCLE BEFORE YOU TRUST THESE ODDS.").arg(f.n);
    for (const Spot& s : p.spots) {
        SpotLine line;
        line.p = s.p; line.x = s.x; line.y = s.y;
        line.percent = percentText(s.p);
        line.location = upper(placeName(*m, s.x, s.y));
        line.offset = offsetText(f.n, f.x, f.y, s.x, s.y);
        line.line = line.percent + QStringLiteral(" — ") + line.location;
        r.spots.push_back(line);
    }
    const QString out = percentText(p.out);
    const QString lead = QStringLiteral("The middle of Ring %1 is %2%3 m from the pull center (the cross)").arg(f.n);
    if (f.n > 2) r.explanation = lead.arg("", numberText(d)) + QStringLiteral(". These odds lean on what past games did after a Ring %1 like this one.").arg(f.n);
    else if (p.out >= .7) r.explanation = lead.arg("", numberText(d)) + QStringLiteral(", so expect the far side: %1 of the odds are on the half facing away from it.").arg(out);
    else if (p.out >= .55) r.explanation = lead.arg("", numberText(d)) + QStringLiteral(". The far side is a little likelier, with %1 of the odds on the half facing away from it.").arg(out);
    else if (far < 450) r.explanation = lead.arg("only ", numberText(d)) + QStringLiteral(". This close, the pull doesn't favor the far side.");
    else r.explanation = lead.arg("", numberText(d)) + QStringLiteral(". Rings this far out usually end on the far side, but few past games did here: it holds %1 of the odds.").arg(out);

    r.basis = QStringLiteral("BASED ON THE %1 RECORDED GAMES THAT ENDED WHERE THIS RING CAN STILL CLOSE, OUT OF %2 ON %3")
        .arg(numberText(p.games)).arg(numberText(p.gamesOnMap)).arg(name);

    double shown = 0;
    for (const LocationShare& s : engine_->histogram(map_, p)) {
        if (r.histogram.size() >= kHistogramBars || s.share < .005) break;       // a bar that would read 0% says nothing
        r.histogram.push_back({s.share, percentText(s.share), QString::fromStdString(s.name)});
        shown += s.share;
    }
    if (1 - shown > .005) r.histogram.push_back({1 - shown, percentText(1 - shown), QStringLiteral("Elsewhere")});
}

} // namespace rp

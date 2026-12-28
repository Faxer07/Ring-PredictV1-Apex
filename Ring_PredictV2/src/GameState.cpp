#include "GameState.h"

#include "Words.h"

namespace rp {

namespace {

QString text(const std::string& s) { return QString::fromStdString(s); }
QList<Bar> bars(const std::vector<Session::Bar>& from) {
    QList<Bar> out;
    for (const Session::Bar& b : from) out.push_back({b.share, text(b.percent), text(b.label)});
    return out;
}

} // namespace

GameState::GameState(std::shared_ptr<const DataSet> data, QObject* parent) : QObject(parent), session_(std::move(data)) { solved(); }

void GameState::solved() {
    const Session::Results& r = session_.results();
    results_ = Results{r.hasPrediction, r.ring, text(r.mapName), text(r.warning), {}, text(r.explanation), text(r.basis), bars(r.histogram),
                       text(r.accuracyHeading), bars(r.accuracy), text(r.accuracyNote), r.accuracyPlaceholder};
    for (const Session::SpotLine& s : r.spots) results_.spots.push_back({s.p, s.x, s.y, text(s.percent), text(s.location), text(s.offset), text(s.line)});
    emit changed();
}

void GameState::setData(std::shared_ptr<const DataSet> data) {
    session_.setData(std::move(data));
    solved();
}

QString GameState::mapName() const { return text(session_.mapName()); }

void GameState::setMap(int index) { if (session_.setMap(index)) solved(); }
bool GameState::setMapByName(const QString& name) {
    const int index = session_.data()->mapIndex(name.toStdString());
    if (index < 0) return false;
    setMap(index);
    return true;
}
void GameState::setStage(int ring) { if (session_.setStage(ring)) solved(); }

void GameState::placeRing(int n, double x, double y) { if (session_.placeRing(n, x, y)) solved(); }
void GameState::beginDrag() { session_.beginDrag(); }
void GameState::dragRing(int n, double x, double y) { if (session_.dragRing(n, x, y)) solved(); }
void GameState::newGame() {
    if (!session_.newGame()) return;
    solved();
    emit cleared();
}
void GameState::undo() { if (session_.undo()) solved(); }
void GameState::applyDetectedRings(int mapIndex, const std::vector<Ring>& rings) { if (session_.applyDetectedRings(mapIndex, rings)) solved(); }
void GameState::restore(const Snapshot& snapshot) {
    session_.restore(snapshot);
    solved();
}

QString GameState::clashText() const { return text(session_.clashText()); }
QString GameState::instruction(bool zoomedIn) const { return text(session_.instruction(zoomedIn)); }
QString GameState::ringCaption(int n) const { return text(session_.ringCaption(n)); }

QString GameState::offsetText(int ring, double ringX, double ringY, double spotX, double spotY) { return text(Session::offsetText(ring, ringX, ringY, spotX, spotY)); }
QString GameState::percentText(double share) { return text(words::percent(share)); }
QString GameState::numberText(int value) { return text(words::number(value)); }
QString GameState::mapInWords(const QString& name) { return text(Session::mapInWords(name.toStdString())); }

} // namespace rp

#include "PoiCopy.h"

namespace rp {

namespace {

QString text(const std::string& s) { return QString::fromStdString(s); }
QList<Bar> bars(const std::vector<Session::Bar>& from) {
    QList<Bar> out;
    for (const Session::Bar& b : from) out.push_back({b.share, text(b.percent), text(b.label)});
    return out;
}
PoiCopy::Figure figure(const PoiPage::Figure& from) {
    PoiCopy::Figure out{text(from.figure), text(from.caption), {}, from.placeholder};
    for (const std::string& line : from.lines) out.lines << text(line);
    return out;
}

} // namespace

QString shareText(double share) { return text(shareInWords(share)); }
QString metersText(double meters) { return text(metersInWords(meters)); }

PoiCopy poiCopy(const DataSet& data, int mapIndex, int poiIndex) {
    const PoiPage page = poiPage(data, mapIndex, poiIndex);
    PoiCopy c;
    c.title = text(page.title);
    c.exists = page.exists;
    c.zonesLead = text(page.zonesLead);
    c.zonesMissing = text(page.zonesMissing);
    c.frequency = figure(page.frequency);
    c.frequencyBars = bars(page.frequencyBars);
    c.pull = figure(page.pull);
    for (const PoiPage::Step& s : page.steps) c.steps.push_back({text(s.heading), text(s.lead), bars(s.bars), text(s.note)});
    c.transitionsMissing = text(page.transitionsMissing);
    return c;
}

} // namespace rp

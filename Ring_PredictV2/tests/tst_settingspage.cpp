// The Settings page: hotkey fields that record a combination, the overlay options and the data buttons.
#include <QtTest>

#include <QAbstractButton>
#include <QApplication>
#include <QLabel>
#include <QShortcut>
#include <QTemporaryDir>

#include "Crowded.h"
#include "DataModels.h"
#include "HotkeyManager.h"
#include "SettingsManager.h"
#include "SettingsPage.h"
#include "Theme.h"
#include "Widgets.h"

using namespace rp;

namespace {

// Plays the operating system: remembers what is registered and can be told that another program owns a combination
class FakeSystem : public HotkeyBackend {
public:
    bool registerHotkey(int id, const Hotkey& key) override {
        if (taken.contains(key.toString())) return false;
        registered[id] = key.toString();
        return true;
    }
    void unregisterHotkey(int id) override { registered.remove(id); }
    bool isGlobal() const override { return global; }
    QMap<int, QString> registered;
    QStringList taken;
    bool global = true;
};

template <typename T> T* withText(QWidget* root, const QString& text) {
    for (T* w : root->findChildren<T*>()) if (w->text() == text) return w;
    return nullptr;
}
QStringList shownLabels(QWidget* root) {
    QStringList out;
    for (QLabel* l : root->findChildren<QLabel*>()) if (l->isVisible()) out << l->text();
    return out;
}
QString fileText(const QString& path) {
    QFile f(path);
    return f.open(QIODevice::ReadOnly) ? QString::fromUtf8(f.readAll()) : QString();
}
// Nested layouts settle over a few rounds of events
void settle() { for (int i = 0; i < 12; i++) QApplication::processEvents(); }
int yellow(const QImage& image) {
    int n = 0;
    for (int y = 0; y < image.height(); y++) for (int x = 0; x < image.width(); x++) n += Theme::isYellow(image.pixelColor(x, y));
    return n;
}

struct Rig {
    QTemporaryDir dir;
    FakeSystem* system = new FakeSystem;
    std::unique_ptr<SettingsManager> settings;
    std::unique_ptr<HotkeyManager> hotkeys;
    std::unique_ptr<DataStore> store;
    std::unique_ptr<SettingsPage> page;

    explicit Rig(const QStringList& taken = {}, bool global = true) {
        system->taken = taken;
        system->global = global;
        settings = std::make_unique<SettingsManager>(dir.filePath("config.json"));
        settings->load();
        hotkeys = std::make_unique<HotkeyManager>(std::unique_ptr<HotkeyBackend>(system));
        hotkeys->start(Hotkey::parse(settings->settings().captureHotkey), Hotkey::parse(settings->settings().overlayHotkey));
        store = std::make_unique<DataStore>(dir.filePath("data"));
        store->load();
        page = std::make_unique<SettingsPage>(settings.get(), hotkeys.get(), store.get());
        page->setMinimumSize(1, 1);                                  // in the app's window the page takes the size it is given
        page->resize(1100, 900);
        page->move(300, 200);
        page->show();
        [&] { QVERIFY(QTest::qWaitForWindowExposed(page.get())); }();
    }
    QRect at(const QWidget* w) const { return {w->mapTo(page.get(), QPoint()), w->size()}; }
    HotkeyField* capture() const { return page->field(HotkeyAction::Capture); }
    HotkeyField* overlay() const { return page->field(HotkeyAction::Overlay); }
    QString config() const { return fileText(dir.filePath("config.json")); }
    // Clicks a field and presses a combination
    void record(HotkeyField* field, Qt::Key key, Qt::KeyboardModifiers modifiers) {
        QTest::mouseClick(field, Qt::LeftButton);
        QTest::keyClick(field, key, modifiers);
    }
};

// How often a widget was painted
struct Paintings : QObject {
    explicit Paintings(QWidget* of) { of->installEventFilter(this); }
    bool eventFilter(QObject*, QEvent* e) override { count += e->type() == QEvent::Paint; return false; }
    int count = 0;
};

} // namespace

class TestSettingsPage : public QObject {
    Q_OBJECT

private slots:
    void initTestCase() { Theme::install(*qApp); }

    void everySpecifiedLabelIsThereLetterForLetter() {
        Rig r;
        for (const char* text : {"Capture Hotkey:", "Overlay Hotkey:", "Overlay Opacity"}) {
            QLabel* label = withText<QLabel>(r.page.get(), text);
            QVERIFY2(label && label->isVisible(), text);
        }
        for (const char* text : {"Reset to Defaults", "Enable Overlay", "Import Data...", "Export Data...", "Reset Data to Defaults"}) {
            QAbstractButton* button = withText<QAbstractButton>(r.page.get(), text);
            QVERIFY2(button && button->isVisible(), text);
        }
    }

    void theFieldsShowTheCurrentCombinations() {
        Rig r;
        QCOMPARE(r.capture()->text(), QString("ALT+Z"));
        QCOMPARE(r.overlay()->text(), QString("ALT+Y"));
        QVERIFY(!r.capture()->isRecording());
        // each field stands right of its label, on the same row
        QLabel* label = withText<QLabel>(r.page.get(), "Capture Hotkey:");
        const QRect field = r.at(r.capture());
        QVERIFY(field.x() > r.at(label).right());
        QVERIFY(field.top() < r.at(label).center().y() && r.at(label).center().y() < field.bottom());
    }

    void theSettingsStandInThreeCards() {
        Rig r;
        const auto cards = [&] {
            QMap<QString, QRect> out;
            for (Card* c : r.page->findChildren<Card*>()) if (c->isVisible()) out[c->heading()] = r.at(c);
            return out;
        };
        r.page->resize(1440, 860);
        settle();
        auto at = cards();
        QCOMPARE(at.keys(), (QStringList{"DATA", "HOTKEYS", "OVERLAY"}));
        QCOMPARE(at["HOTKEYS"].top(), at["OVERLAY"].top());              // two side by side, equally tall
        QCOMPARE(at["HOTKEYS"].height(), at["OVERLAY"].height());
        QVERIFY(at["OVERLAY"].left() > at["HOTKEYS"].right());
        QVERIFY(at["DATA"].top() > at["HOTKEYS"].bottom());              // and the third across under them
        QCOMPARE(at["DATA"].left(), at["HOTKEYS"].left());
        QCOMPARE(at["DATA"].right(), at["OVERLAY"].right());
        QVERIFY2(at["DATA"].bottom() < 860, qPrintable(QString::number(at["DATA"].bottom())));       // all of it without scrolling

        r.page->resize(800, 860);                                        // one under the other where there is no room
        settle();
        QCOMPARE(r.page->size(), QSize(800, 860));
        at = cards();
        QCOMPARE(at["OVERLAY"].left(), at["HOTKEYS"].left());
        QVERIFY(at["OVERLAY"].top() > at["HOTKEYS"].bottom());
        QVERIFY(at["DATA"].top() > at["OVERLAY"].bottom());
    }

    void theControlsStandUnderEachOtherAtTheRightEdge() {
        Rig r;
        r.page->resize(1440, 860);
        settle();
        QCOMPARE(r.at(r.capture()).right(), r.at(r.overlay()).right());
        QCOMPARE(r.at(withText<QAbstractButton>(r.page.get(), "Reset to Defaults")).right(), r.at(r.capture()).right());
        QCOMPARE(r.at(withText<QAbstractButton>(r.page.get(), "Move or Resize Overlay")).right(), r.at(withText<QLabel>(r.page.get(), "70%")).right());
    }

    void whatEachSettingDoesIsSaidUnderItsName() {
        Rig r;
        settle();
        const QList<QPair<QWidget*, QString>> said{
            {withText<QLabel>(r.page.get(), "Capture Hotkey:"), "Reads the map off your screen while you play."},
            {withText<QLabel>(r.page.get(), "Overlay Hotkey:"), "Shows or hides the overlay."},
            {withText<QAbstractButton>(r.page.get(), "Enable Overlay"), "Shows the odds on top of the game. Clicks and keys go straight through it to the game."},
            {withText<QLabel>(r.page.get(), "Position and size"), "Drag the overlay or its corner, then press Done on it."}};
        for (const auto& [name, words] : said) {
            QLabel* under = withText<QLabel>(r.page.get(), words);
            QVERIFY2(name && under && under->isVisible(), qPrintable(words));
            QCOMPARE(r.at(under).left(), r.at(name).left());
            QVERIFY2(r.at(under).top() >= r.at(name).bottom() && r.at(under).top() - r.at(name).bottom() <= 6, qPrintable(words));
        }
    }

    void aFieldIsGrayAtRestAndRedWhileItWaits() {
        Rig r;
        settle();
        const auto shot = [&](const HotkeyField* f) { return r.page->grab(r.at(f)).toImage(); };
        QTest::mouseMove(r.page.get(), QPoint(3, 3));
        QImage rest = shot(r.capture());
        const QPoint left(0, rest.height() / 2);
        QCOMPARE(rest.pixelColor(0, 0), colors().surface);               // round corners
        QCOMPARE(rest.pixelColor(left), colors().outline);
        QCOMPARE(rest.pixelColor(left + QPoint(3, 0)), colors().raised);
        for (int y = 0; y < rest.height(); y++) for (int x = 0; x < rest.width(); x++) {
            const QColor c = rest.pixelColor(x, y);
            QVERIFY2(std::abs(c.red() - c.green()) < 12 && std::abs(c.red() - c.blue()) < 12, qPrintable(QString("%1,%2 %3").arg(x).arg(y).arg(c.name())));
        }
        QTest::mouseClick(r.capture(), Qt::LeftButton);
        QCOMPARE(shot(r.capture()).pixelColor(left), colors().accent);
        QCOMPARE(shot(r.overlay()).pixelColor(left), colors().outline);  // only the one that waits
        QTest::keyClick(r.capture(), Qt::Key_Escape);
        QCOMPARE(shot(r.capture()).pixelColor(left), colors().outline);
    }

    void aFieldLightsUpWhileThePointerIsOverIt() {
        Rig r;
        settle();
        QCOMPARE(r.capture()->cursor().shape(), Qt::PointingHandCursor);
        Paintings paintings(r.capture());
        const auto fill = [&] { return r.page->grab(r.at(r.capture())).toImage().pixelColor(3, r.capture()->height() / 2); };
        for (const auto& [pointer, color] : {std::pair(r.at(r.capture()).center(), colors().raisedHover), std::pair(QPoint(3, 3), colors().raised)}) {
            paintings.count = 0;
            QTest::mouseMove(r.page.get(), pointer);
            QTRY_VERIFY(paintings.count > 0);                            // at once, and without anything else changing
            QCOMPARE(fill(), color);
        }
    }

    void nothingOnThePageIsCutOrCoveredAtAnySize() {
        Rig r({"ALT+Z", "ALT+Y"}, false);                                // two errors and the longest notes
        const auto look = [&](const char* what) {
            for (const QSize& size : {QSize(760, 504), QSize(900, 700), QSize(1060, 740), QSize(1280, 656), QSize(1440, 796), QSize(1920, 950), QSize(2560, 1300)}) {
                r.page->resize(size);
                settle();
                QVERIFY(r.page->size() == size);
                const QString found = crowded::trouble(r.page.get());
                QVERIFY2(found.isEmpty(), qPrintable(QString("%1, %2x%3: %4").arg(what).arg(size.width()).arg(size.height()).arg(found)));
            }
        };
        look("at the start");
        if (QTest::currentTestFailed()) return;
        r.settings->setOverlayOpacity(5);                                // hard to see
        QTest::mouseClick(withText<QAbstractButton>(r.page.get(), "Reset Data to Defaults"), Qt::LeftButton);
        QFile maps(r.store->dataDir() + "/maps.json");
        QVERIFY(maps.open(QIODevice::WriteOnly));
        maps.close();
        QVERIFY(!r.store->load());
        QVERIFY(QFile::remove(r.dir.filePath("config.json")));
        QVERIFY(QDir().mkpath(r.dir.filePath("config.json") + "/in the way"));
        QTest::mouseClick(withText<QAbstractButton>(r.page.get(), "Enable Overlay"), Qt::LeftButton);
        QVERIFY(r.page->saveNotice()->isVisible() && r.page->dataNotice()->isVisible() && r.page->hotkeyNotice()->isVisible());
        look("with every notice");
        if (QTest::currentTestFailed()) return;
        r.page->setOverlayAdjusting(true);
        QTest::mouseClick(r.capture(), Qt::LeftButton);
        look("waiting for a hotkey while the overlay is moved");
    }

    void clickingAFieldRecordsTheNextCombination() {
        Rig r;
        QCOMPARE(int(r.system->registered.size()), 2);
        QTest::mouseClick(r.capture(), Qt::LeftButton);
        QVERIFY(r.capture()->isRecording());
        QVERIFY(r.capture()->text().startsWith("Press"));
        QVERIFY(r.system->registered.isEmpty());                         // both hotkeys are let go, so the keys reach the field
        QTest::keyClick(r.capture(), Qt::Key_X, Qt::AltModifier);
        QVERIFY(!r.capture()->isRecording());
        QCOMPARE(r.capture()->text(), QString("ALT+X"));
        QCOMPARE(r.hotkeys->binding(HotkeyAction::Capture).toString(), QString("ALT+X"));
        QCOMPARE(r.system->registered.value(int(HotkeyAction::Capture)), QString("ALT+X"));
        QCOMPARE(r.system->registered.value(int(HotkeyAction::Overlay)), QString("ALT+Y"));
        QCOMPARE(r.settings->settings().captureHotkey, QString("ALT+X"));
        QVERIFY(r.config().contains("ALT+X"));                           // saved at once
        QVERIFY(!r.page->hotkeyNotice()->isVisible());
    }

    void aCombinationOfSeveralModifiersIsRecordedWhole() {
        Rig r;
        r.record(r.overlay(), Qt::Key_F9, Qt::ControlModifier | Qt::ShiftModifier);
        QCOMPARE(r.overlay()->text(), QString("CTRL+SHIFT+F9"));
        QCOMPARE(r.settings->settings().overlayHotkey, QString("CTRL+SHIFT+F9"));
    }

    void theOtherActionsCombinationIsRefusedWithAnError() {
        Rig r;
        r.record(r.capture(), Qt::Key_Y, Qt::AltModifier);
        QVERIFY(r.page->hotkeyNotice()->isVisible());
        QVERIFY(r.page->hotkeyNotice()->isProblem());
        QCOMPARE(r.page->hotkeyNotice()->text(), QString("ALT+Y is already the Overlay Hotkey. Choose a different combination."));
        QCOMPARE(r.capture()->text(), QString("ALT+Z"));                 // ignored: the old one stays
        QCOMPARE(r.system->registered.value(int(HotkeyAction::Capture)), QString("ALT+Z"));
        QCOMPARE(r.settings->settings().captureHotkey, QString("ALT+Z"));
        QVERIFY(!r.capture()->isRecording());
    }

    void aCommonWindowsShortcutIsRefused() {
        Rig r;
        r.record(r.overlay(), Qt::Key_F4, Qt::AltModifier);
        QCOMPARE(r.page->hotkeyNotice()->text(), QString("ALT+F4 is a Windows shortcut. Choose a different combination."));
        QCOMPARE(r.overlay()->text(), QString("ALT+Y"));
        r.record(r.overlay(), Qt::Key_C, Qt::ControlModifier);
        QVERIFY(r.page->hotkeyNotice()->text().startsWith("CTRL+C is a Windows shortcut"));
    }

    void aKeyWithoutCtrlOrAltIsRefused() {
        Rig r;
        r.record(r.capture(), Qt::Key_Q, Qt::NoModifier);
        QVERIFY(r.page->hotkeyNotice()->text().contains("would fire during normal typing"));
        QCOMPARE(r.capture()->text(), QString("ALT+Z"));
    }

    void aCombinationAnotherProgramHoldsIsRefusedAndTheOldOneKeepsWorking() {
        Rig r;
        r.system->taken << "ALT+X";
        r.record(r.capture(), Qt::Key_X, Qt::AltModifier);
        QVERIFY(r.page->hotkeyNotice()->text().startsWith("ALT+X could not be registered: another program is already using it."));
        QCOMPARE(r.capture()->text(), QString("ALT+Z"));
        QCOMPARE(r.system->registered.value(int(HotkeyAction::Capture)), QString("ALT+Z"));
        QCOMPARE(r.settings->settings().captureHotkey, QString("ALT+Z"));
    }

    void anAcceptedCombinationClearsTheLastError() {
        Rig r;
        r.record(r.capture(), Qt::Key_Y, Qt::AltModifier);
        QVERIFY(r.page->hotkeyNotice()->isVisible());
        r.record(r.capture(), Qt::Key_K, Qt::AltModifier);
        QVERIFY(!r.page->hotkeyNotice()->isVisible());
        QCOMPARE(r.capture()->text(), QString("ALT+K"));
    }

    void aNewAttemptTakesTheLastErrorAway() {
        Rig r;
        r.record(r.capture(), Qt::Key_C, Qt::ControlModifier);
        QVERIFY(r.page->hotkeyNotice()->isVisible());
        QTest::mouseClick(r.capture(), Qt::LeftButton);
        QVERIFY(r.capture()->isRecording());
        QVERIFY(!r.page->hotkeyNotice()->isVisible());
        QTest::keyClick(r.capture(), Qt::Key_Escape);                    // given up: still nothing is wrong
        QVERIFY(!r.page->hotkeyNotice()->isVisible());
    }

    void leavingThePageTakesTheLastErrorAway() {
        Rig r;
        r.record(r.capture(), Qt::Key_C, Qt::ControlModifier);
        QVERIFY(r.page->hotkeyNotice()->isVisible());
        QShowEvent back;                                                 // out of the taskbar again: nobody left the page
        QSpontaneKeyEvent::setSpontaneous(&back);
        qApp->notify(r.page.get(), &back);
        QVERIFY(r.page->hotkeyNotice()->isVisible());
        r.page->hide();
        r.page->show();
        QVERIFY(!r.page->hotkeyNotice()->isVisible());
    }

    void aHotkeyThatIsNotRegisteredStaysReportedThroughAnAttempt() {
        Rig r({"ALT+Z"});
        const QString message = r.page->hotkeyNotice()->text();
        QVERIFY(message.startsWith("ALT+Z could not be registered"));
        QTest::mouseClick(r.capture(), Qt::LeftButton);
        QCOMPARE(r.page->hotkeyNotice()->text(), message);
        QTest::keyClick(r.capture(), Qt::Key_Escape);
        QVERIFY(r.page->hotkeyNotice()->isVisible());
        QCOMPARE(r.page->hotkeyNotice()->text(), message);
    }

    void escapeKeepsTheOldCombination() {
        Rig r;
        QTest::mouseClick(r.capture(), Qt::LeftButton);
        QTest::keyClick(r.capture(), Qt::Key_Escape);
        QVERIFY(!r.capture()->isRecording());
        QCOMPARE(r.capture()->text(), QString("ALT+Z"));
        QCOMPARE(int(r.system->registered.size()), 2);
        QVERIFY(!r.page->hotkeyNotice()->isVisible());
    }

    void aSecondClickOnTheFieldStopsRecording() {
        Rig r;
        QTest::mouseClick(r.capture(), Qt::LeftButton);
        QTest::mouseClick(r.capture(), Qt::LeftButton);
        QVERIFY(!r.capture()->isRecording());
        QCOMPARE(r.capture()->text(), QString("ALT+Z"));
        QCOMPARE(int(r.system->registered.size()), 2);
    }

    // Enter starts it, and a finger stays on the key a little longer than that
    void aHeldKeyIsNotTakenForTheNewCombination() {
        Rig r;
        r.capture()->setFocus(Qt::TabFocusReason);
        QTest::keyPress(r.capture(), Qt::Key_Return);
        for (int i = 0; i < 3; i++) {
            QKeyEvent again(QEvent::KeyPress, Qt::Key_Return, Qt::NoModifier, QString(), true);
            QApplication::sendEvent(r.capture(), &again);
        }
        QTest::keyRelease(r.capture(), Qt::Key_Return);
        QVERIFY(r.capture()->isRecording());
        QVERIFY(!r.page->hotkeyNotice()->isVisible());
    }

    // Esc on its own gives up. With a modifier it is a combination like any other, and this one belongs to Windows.
    void escapeWithAModifierIsACombination() {
        Rig r;
        r.record(r.capture(), Qt::Key_Escape, Qt::ControlModifier);
        QCOMPARE(r.page->hotkeyNotice()->text(), QString("CTRL+ESC is a Windows shortcut. Choose a different combination."));
        QCOMPARE(r.capture()->text(), QString("ALT+Z"));
    }

    void whileAFieldWaitsTheKeysAreItsOwn() {
        Rig r;
        QShortcut taken(QKeySequence("Alt+X"), r.page.get());            // the same keys mean something on the page
        QSignalSpy used(&taken, &QShortcut::activated);
        r.page->activateWindow();
        QVERIFY(QTest::qWaitForWindowActive(r.page.get()));
        r.record(r.capture(), Qt::Key_X, Qt::AltModifier);
        QCOMPARE(r.capture()->text(), QString("ALT+X"));
        QCOMPARE(used.count(), 0);
        QTest::keyClick(r.capture(), Qt::Key_X, Qt::AltModifier);        // and once it has them, they are the page's again
        QCOMPARE(used.count(), 1);
    }

    void clickingElsewhereStopsRecording() {
        Rig r;
        QTest::mouseClick(r.capture(), Qt::LeftButton);
        QVERIFY(r.capture()->isRecording());
        QTest::mouseClick(r.overlay(), Qt::LeftButton);                  // the other field takes over
        QVERIFY(!r.capture()->isRecording());
        QVERIFY(r.overlay()->isRecording());
        QVERIFY(r.system->registered.isEmpty());
        r.overlay()->clearFocus();
        QVERIFY(!r.overlay()->isRecording());
        QCOMPARE(int(r.system->registered.size()), 2);
    }

    void aPageThatGoesWhileAFieldWaitsGivesTheHotkeysBack() {
        Rig r;
        QTest::mouseClick(r.capture(), Qt::LeftButton);
        QVERIFY(r.capture()->isRecording());
        QVERIFY(r.system->registered.isEmpty());
        // it hears about it while it is still whole: a page half taken apart has no notice to write into any more
        QString heardAs;
        connect(r.capture(), &HotkeyField::recordingEnded, qApp, [&heardAs, page = r.page.get()] { heardAs = page->metaObject()->className(); });
        r.page.reset();
        QCOMPARE(int(r.system->registered.size()), 2);
        QCOMPARE(heardAs, QString("rp::SettingsPage"));
    }

    void aModifierOnItsOwnKeepsWaiting() {
        Rig r;
        QTest::mouseClick(r.capture(), Qt::LeftButton);
        // the way the system reports a modifier: the key itself, with the modifiers that were held before it moved
        const auto key = [&](QEvent::Type type, Qt::Key k, Qt::KeyboardModifiers before) {
            QKeyEvent e(type, k, before);
            QApplication::sendEvent(r.capture(), &e);
        };
        key(QEvent::KeyPress, Qt::Key_Alt, Qt::NoModifier);
        QVERIFY(r.capture()->isRecording());
        QCOMPARE(r.capture()->text(), QString("ALT+..."));
        key(QEvent::KeyPress, Qt::Key_Shift, Qt::AltModifier);
        QCOMPARE(r.capture()->text(), QString("ALT+SHIFT+..."));
        key(QEvent::KeyRelease, Qt::Key_Shift, Qt::AltModifier | Qt::ShiftModifier);
        QCOMPARE(r.capture()->text(), QString("ALT+..."));
        key(QEvent::KeyRelease, Qt::Key_Alt, Qt::AltModifier);
        QVERIFY(r.capture()->isRecording());
        QVERIFY(r.capture()->text().startsWith("Press"));
        QTest::keyClick(r.capture(), Qt::Key_Escape);
    }

    void theKeyboardStartsRecordingToo() {
        Rig r;
        QVERIFY(r.capture()->focusPolicy() & Qt::TabFocus);
        r.capture()->setFocus(Qt::TabFocusReason);
        QTest::keyClick(r.capture(), Qt::Key_Return);
        QVERIFY(r.capture()->isRecording());
        QCOMPARE(r.capture()->accessibleDescription(), QString("Waiting for a key combination. Escape keeps ALT+Z."));
        QTest::keyClick(r.capture(), Qt::Key_J, Qt::ControlModifier | Qt::AltModifier);
        QCOMPARE(r.capture()->text(), QString("CTRL+ALT+J"));
        QVERIFY(r.capture()->accessibleName().contains("Capture Hotkey"));
        QCOMPARE(r.capture()->accessibleDescription(), QString("CTRL+ALT+J. Press Enter, then the new combination."));
    }

    void aFieldShowsWhereTheKeyboardIsUntilItIsClicked() {
        Rig r;
        r.page->activateWindow();
        QVERIFY(QTest::qWaitForWindowActive(r.page.get()));
        const auto edge = [&] { return r.page->grab(r.at(r.capture())).toImage().pixelColor(0, r.capture()->height() / 2); };
        QCOMPARE(edge(), colors().outline);
        int tabs = 0;
        do QTest::keyClick(r.page.get(), Qt::Key_Tab); while (!r.capture()->hasFocus() && ++tabs < 20);
        QVERIFY(r.capture()->hasFocus());
        QCOMPARE(edge(), colors().text);
        QTest::mouseClick(r.capture(), Qt::LeftButton);
        QCOMPARE(edge(), colors().accent);                               // it waits
        QTest::keyClick(r.capture(), Qt::Key_Escape);
        QVERIFY(r.capture()->hasFocus());
        QCOMPARE(edge(), colors().outline);
    }

    // A screen reader reads the label with the field, and ALT+letter shortcuts of a label go to it
    void everyControlBelongsToItsLabel() {
        Rig r;
        QCOMPARE(withText<QLabel>(r.page.get(), "Capture Hotkey:")->buddy(), r.capture());
        QCOMPARE(withText<QLabel>(r.page.get(), "Overlay Hotkey:")->buddy(), r.overlay());
        QCOMPARE(withText<QLabel>(r.page.get(), "Overlay Opacity")->buddy(), r.page->findChild<Slider*>());
    }

    void resetToDefaultsRestoresBothCombinations() {
        Rig r;
        r.record(r.capture(), Qt::Key_X, Qt::AltModifier);
        r.record(r.overlay(), Qt::Key_F9, Qt::ControlModifier);
        r.record(r.capture(), Qt::Key_F9, Qt::ControlModifier);          // leaves an error on screen
        QVERIFY(r.page->hotkeyNotice()->isVisible());
        QTest::mouseClick(withText<QAbstractButton>(r.page.get(), "Reset to Defaults"), Qt::LeftButton);
        QCOMPARE(r.capture()->text(), QString("ALT+Z"));
        QCOMPARE(r.overlay()->text(), QString("ALT+Y"));
        QCOMPARE(r.settings->settings().captureHotkey, QString("ALT+Z"));
        QCOMPARE(r.settings->settings().overlayHotkey, QString("ALT+Y"));
        QCOMPARE(r.system->registered.value(int(HotkeyAction::Capture)), QString("ALT+Z"));
        QVERIFY(!r.page->hotkeyNotice()->isVisible());
    }

    void aHotkeyWindowsRefusedAtStartIsReported() {
        Rig r({"ALT+Z"});
        QVERIFY(r.page->hotkeyNotice()->isVisible());
        QVERIFY(r.page->hotkeyNotice()->isProblem());
        QCOMPARE(r.page->hotkeyNotice()->text(), QString("ALT+Z could not be registered: another program is already using it. Choose a different combination."));
        r.record(r.capture(), Qt::Key_X, Qt::AltModifier);               // choosing another one clears it
        QVERIFY(!r.page->hotkeyNotice()->isVisible());

        Rig both({"ALT+Z", "ALT+Y"});
        const QString said = both.page->hotkeyNotice()->text();
        QVERIFY2(said.contains("ALT+Z could not be registered") && said.contains("ALT+Y could not be registered"), qPrintable(said));
    }

    void hotkeysThatOnlyWorkInsideTheAppAreExplained() {
        Rig global;
        QVERIFY(!shownLabels(global.page.get()).join(' ').contains("only work while"));
        Rig local({}, false);
        QVERIFY(shownLabels(local.page.get()).join(' ').contains("only work while Ring Predictor has the keyboard"));
    }

    void enableOverlayIsCheckedByDefaultAndSaved() {
        Rig r;
        QAbstractButton* box = withText<QAbstractButton>(r.page.get(), "Enable Overlay");
        QVERIFY(box->isCheckable() && box->isChecked());
        QTest::mouseClick(box, Qt::LeftButton);
        QVERIFY(!box->isChecked());
        QVERIFY(!r.settings->settings().overlayEnabled);
        SettingsManager again(r.dir.filePath("config.json"));
        again.load();
        QVERIFY(!again.settings().overlayEnabled);
        QTest::keyClick(box, Qt::Key_Space);
        QVERIFY(r.settings->settings().overlayEnabled);
    }

    void overlayOpacityRunsFrom0To100AndStartsAt70() {
        Rig r;
        Slider* slider = r.page->findChild<Slider*>();
        QVERIFY(slider && slider->isVisible());
        QCOMPARE(slider->minimum(), 0);
        QCOMPARE(slider->maximum(), 100);
        QCOMPARE(slider->value(), 70);
        QVERIFY(withText<QLabel>(r.page.get(), "70%"));
        slider->setValue(35);
        QCOMPARE(r.settings->settings().overlayOpacity, 35);
        QVERIFY(withText<QLabel>(r.page.get(), "35%"));
        QVERIFY(r.config().contains("35"));
        QTest::keyClick(slider, Qt::Key_Right);
        QCOMPARE(r.settings->settings().overlayOpacity, 36);
        QVERIFY(slider->accessibleName().contains("Overlay Opacity"));
        const auto warned = [&] { return shownLabels(r.page.get()).join(' ').contains("At 10% or less the overlay is hard to see. At 0% it cannot be seen at all."); };
        slider->setValue(11);
        QVERIFY(!warned());
        slider->setValue(10);
        QVERIFY(warned());
        slider->setValue(0);
        QVERIFY(warned());
    }

    // What the mouse is on must not move away under it
    void controlsStayInPlaceWhileTheirWordsChange() {
        Rig r;
        r.page->resize(1440, 860);
        Slider* slider = r.page->findChild<Slider*>();
        QAbstractButton* move = withText<QAbstractButton>(r.page.get(), "Move or Resize Overlay");
        settle();
        const QRect where = r.at(slider), button = r.at(move);
        for (int value : {100, 38, 11}) {
            slider->setValue(value);
            settle();
            QCOMPARE(r.at(slider), where);
        }
        r.page->setOverlayAdjusting(true);
        settle();
        QCOMPARE(move->text(), QString("Done Moving Overlay"));
        QCOMPARE(r.at(move), button);
    }

    void moveOrResizeOverlayAsksForTheAdjustMode() {
        Rig r;
        QSignalSpy asked(r.page.get(), &SettingsPage::adjustOverlayRequested);
        QAbstractButton* move = withText<QAbstractButton>(r.page.get(), "Move or Resize Overlay");
        QVERIFY(move && move->isEnabled());
        QTest::mouseClick(move, Qt::LeftButton);
        QCOMPARE(asked.count(), 1);
        QCOMPARE(asked[0][0].toBool(), true);
        r.page->setOverlayAdjusting(true);                               // the overlay says it is being moved
        QCOMPARE(move->text(), QString("Done Moving Overlay"));
        QTest::mouseClick(move, Qt::LeftButton);
        QCOMPARE(asked[1][0].toBool(), false);
        r.page->setOverlayAdjusting(false);
        QCOMPARE(move->text(), QString("Move or Resize Overlay"));
        QTest::mouseClick(withText<QAbstractButton>(r.page.get(), "Enable Overlay"), Qt::LeftButton);
        QVERIFY(!move->isEnabled());                                     // nothing to move while the overlay is off
    }

    void changesMadeElsewhereShowUp() {
        Rig r;
        r.settings->setOverlayOpacity(20);
        QCOMPARE(r.page->findChild<Slider*>()->value(), 20);
        r.settings->setOverlayEnabled(false);
        QVERIFY(!withText<QAbstractButton>(r.page.get(), "Enable Overlay")->isChecked());
        QVERIFY(r.hotkeys->rebind(HotkeyAction::Overlay, Hotkey::parse("ALT+O")).isEmpty());
        QCOMPARE(r.overlay()->text(), QString("ALT+O"));
    }

    // ---- Data

    void settingsThatCannotBeSavedAreReportedUntilTheyCan() {
        Rig r;
        QVERIFY(!r.page->saveNotice()->isVisible());
        const QString file = r.dir.filePath("config.json");
        QVERIFY(!QFile::exists(file));
        QVERIFY(QDir().mkpath(file + "/in the way"));              // a folder where the file should go
        QAbstractButton* enable = withText<QAbstractButton>(r.page.get(), "Enable Overlay");
        QTest::mouseClick(enable, Qt::LeftButton);
        QVERIFY(!r.settings->settings().overlayEnabled);           // it works for now
        QVERIFY(r.page->saveNotice()->isVisible());
        QVERIFY(r.page->saveNotice()->isProblem());
        const QString said = r.page->saveNotice()->text();
        QVERIFY2(said.contains("config.json") && said.contains("until you close Ring Predictor"), qPrintable(said));

        QVERIFY(QDir(file).removeRecursively());
        QTest::mouseClick(enable, Qt::LeftButton);
        QVERIFY(!r.page->saveNotice()->isVisible());
        QVERIFY(r.config().contains("\"overlayEnabled\": true"));
    }

    void importDataReadsTheChosenFilesAndSaysSo() {
        Rig r;
        const QString file = r.dir.filePath("my-maps.json");
        QString maps = fileText(r.store->dataDir() + "/maps.json");
        QVERIFY(maps.contains("\"Resort\""));
        maps.replace("\"Resort\"", "\"Grand Resort\"");
        QFile out(file);
        QVERIFY(out.open(QIODevice::WriteOnly));
        out.write(maps.toUtf8());
        out.close();
        QString zones = fileText(r.store->dataDir() + "/zoneStats.json");
        zones.replace("\"Resort\"", "\"Grand Resort\"");
        const QString zoneFile = r.dir.filePath("my-zones.json");
        QFile out2(zoneFile);
        QVERIFY(out2.open(QIODevice::WriteOnly));
        out2.write(zones.toUtf8());
        out2.close();
        r.page->chooseImportFiles = [&] { return QStringList{file, zoneFile}; };
        QSignalSpy changed(r.store.get(), &DataStore::dataChanged);
        QTest::mouseClick(withText<QAbstractButton>(r.page.get(), "Import Data..."), Qt::LeftButton);
        QCOMPARE(changed.count(), 1);
        QVERIFY(r.store->data()->maps[0].poiIndex("Grand Resort") >= 0);
        QVERIFY(r.page->dataNotice()->isVisible());
        QVERIFY(!r.page->dataNotice()->isProblem());
        QCOMPARE(r.page->dataNotice()->text(), QString("Imported my-maps.json and my-zones.json. The app is using the new data."));
    }

    void aFileThatCannotBeUsedIsRefusedWithTheReason() {
        Rig r;
        const QString file = r.dir.filePath("broken.json");
        QFile out(file);
        QVERIFY(out.open(QIODevice::WriteOnly));
        out.write("[ { \"name\": \"E-DISTRICT\", \"pois\": \"none\" } ]");          // "pois" must be a list
        out.close();
        r.page->chooseImportFiles = [&] { return QStringList{file}; };
        const auto before = r.store->data();
        QTest::mouseClick(withText<QAbstractButton>(r.page.get(), "Import Data..."), Qt::LeftButton);
        QVERIFY(r.page->dataNotice()->isProblem());
        QVERIFY(r.page->dataNotice()->text().startsWith("Nothing was imported. broken.json"));
        QVERIFY(*r.store->data() == *before);
    }

    void cancellingTheFileChooserChangesNothing() {
        Rig r;
        r.page->chooseImportFiles = [] { return QStringList(); };
        r.page->chooseExportFolder = [] { return QString(); };
        QTest::mouseClick(withText<QAbstractButton>(r.page.get(), "Import Data..."), Qt::LeftButton);
        QTest::mouseClick(withText<QAbstractButton>(r.page.get(), "Export Data..."), Qt::LeftButton);
        QVERIFY(!r.page->dataNotice()->isVisible());
    }

    void exportDataWritesTheThreeFiles() {
        Rig r;
        const QString folder = r.dir.filePath("backup");
        r.page->chooseExportFolder = [&] { return folder; };
        QTest::mouseClick(withText<QAbstractButton>(r.page.get(), "Export Data..."), Qt::LeftButton);
        for (const QString& name : DataStore::fileNames()) QVERIFY2(QFile::exists(folder + "/" + name), qPrintable(name));
        QVERIFY(r.page->dataNotice()->text().startsWith("Exported maps.json, zoneStats.json and recordedGames.json to "));
        QVERIFY(r.page->dataNotice()->text().contains("backup"));
        QVERIFY(!r.page->dataNotice()->isProblem());
        QVERIFY(r.store->load());                                        // reading the files again, all is well: what it says stays
        QVERIFY(r.page->dataNotice()->text().startsWith("Exported "));
    }

    void whatCouldNotBeWrittenIsSaid() {
        Rig r;
        const QString folder = r.dir.filePath("backup");
        QVERIFY(QDir().mkpath(folder + "/zoneStats.json/in the way"));   // a folder where a file should go
        r.page->chooseExportFolder = [&] { return folder; };
        QTest::mouseClick(withText<QAbstractButton>(r.page.get(), "Export Data..."), Qt::LeftButton);
        QVERIFY(r.page->dataNotice()->isProblem());
        QString said = r.page->dataNotice()->text();
        QVERIFY2(said.startsWith("Nothing was exported. zoneStats.json could not be written to ") && said.endsWith('.'), qPrintable(said));

        const QString maps = r.store->dataDir() + "/maps.json";
        QVERIFY(QFile::remove(maps));
        QVERIFY(QDir().mkpath(maps + "/in the way"));
        QTest::mouseClick(withText<QAbstractButton>(r.page.get(), "Reset Data to Defaults"), Qt::LeftButton);
        QTest::mouseClick(withText<QAbstractButton>(r.page.get(), "Yes, Reset"), Qt::LeftButton);
        QVERIFY(r.page->dataNotice()->isProblem());
        said = r.page->dataNotice()->text();
        QVERIFY2(said.startsWith("The data could not be reset. maps.json could not be written to ") && said.endsWith('.'), qPrintable(said));
    }

    // The question belongs to the button above it: whoever goes on to something else has answered it
    void doingSomethingElseTakesTheQuestionBack() {
        Rig r;
        r.page->chooseImportFiles = [] { return QStringList(); };
        r.page->chooseExportFolder = [] { return QString(); };
        QAbstractButton* yes = withText<QAbstractButton>(r.page.get(), "Yes, Reset");
        for (const char* other : {"Import Data...", "Export Data..."}) {
            QTest::mouseClick(withText<QAbstractButton>(r.page.get(), "Reset Data to Defaults"), Qt::LeftButton);
            QVERIFY(yes->isVisible());
            QTest::mouseClick(withText<QAbstractButton>(r.page.get(), other), Qt::LeftButton);
            QVERIFY2(!yes->isVisible(), other);
        }
    }

    void resetDataAsksFirstAndThenPutsTheBuiltInDataBack() {
        Rig r;
        // an edit by hand: one location renamed in both files
        for (const char* name : {"maps.json", "zoneStats.json"}) {
            const QString path = r.store->dataDir() + "/" + name;
            QString text = fileText(path);
            text.replace("\"Resort\"", "\"Grand Resort\"");
            QFile out(path);
            QVERIFY(out.open(QIODevice::WriteOnly | QIODevice::Truncate));
            out.write(text.toUtf8());
        }
        QVERIFY2(r.store->load(), qPrintable(r.store->lastError()));
        const auto edited = [&] { return r.store->data()->maps[0].poiIndex("Grand Resort") >= 0; };
        QVERIFY(edited());

        QAbstractButton* reset = withText<QAbstractButton>(r.page.get(), "Reset Data to Defaults");
        QVERIFY(!withText<QAbstractButton>(r.page.get(), "Yes, Reset")->isVisible());
        QTest::mouseClick(reset, Qt::LeftButton);
        QVERIFY(edited());                                               // nothing happens before the answer
        QAbstractButton* yes = withText<QAbstractButton>(r.page.get(), "Yes, Reset");
        QAbstractButton* no = withText<QAbstractButton>(r.page.get(), "Keep My Data");
        QVERIFY(yes->isVisible() && no->isVisible());
        QVERIFY(shownLabels(r.page.get()).join(' ').contains("your edits"));
        QTest::mouseClick(no, Qt::LeftButton);
        QVERIFY(!yes->isVisible());
        QVERIFY(edited());

        QTest::mouseClick(reset, Qt::LeftButton);
        QTest::mouseClick(yes, Qt::LeftButton);
        QVERIFY(!edited());
        QVERIFY(r.store->data()->maps[0].poiIndex("Resort") >= 0);
        QVERIFY(fileText(r.store->dataDir() + "/maps.json").contains("\"Resort\""));
        QVERIFY(!yes->isVisible());
        QCOMPARE(r.page->dataNotice()->text(), QString("The built-in data is back in use."));
    }

    void aDataFileBrokenByHandIsReportedUntilItIsFixed() {
        Rig r;
        QFile maps(r.store->dataDir() + "/maps.json");
        QVERIFY(maps.open(QIODevice::WriteOnly));
        maps.write("[ { \"name\": ");
        maps.close();
        QVERIFY(!r.store->load());
        QVERIFY(r.page->dataNotice()->isProblem());
        QVERIFY(r.page->dataNotice()->text().startsWith("maps.json"));
        QVERIFY(r.page->dataNotice()->text().endsWith("The last good data stays in use."));
        QVERIFY(r.store->resetToDefaults());
        QVERIFY(!r.page->dataNotice()->isProblem());
    }

    void thePageSaysWhereTheFilesAre() {
        Rig r;
        const QString all = shownLabels(r.page.get()).join(' ');
        QVERIFY(all.contains(QDir::toNativeSeparators(r.store->dataDir())));
        QVERIFY(all.contains(QDir::toNativeSeparators(r.settings->file())));
        for (QLabel* l : r.page->findChildren<QLabel*>()) if (l->text().contains(QDir::toNativeSeparators(r.settings->file())))
            QVERIFY(l->textInteractionFlags() & Qt::TextSelectableByMouse);      // to be copied
    }

    void theSettingsPageIsBlackAndRedWithNoYellow() {
        Rig r({"ALT+Z"});
        const QImage shot = r.page->grab().toImage();
        QCOMPARE(yellow(shot), 0);
        QCOMPARE(shot.pixelColor(3, 3), colors().background);
        int red = 0;
        for (int y = 0; y < shot.height(); y++) for (int x = 0; x < shot.width(); x++) { const QColor c = shot.pixelColor(x, y); red += c.red() > 200 && c.green() < 110 && c.blue() < 110; }
        QVERIFY(red > 400);
    }
};

QTEST_MAIN(TestSettingsPage)
#include "tst_settingspage.moc"

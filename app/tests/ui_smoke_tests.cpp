// Loads the real QML UI on the fake backend, clicks through it, checks that
// QML reports no warnings, and saves screenshots (to VOX_SCREENSHOT_DIR if
// set). Rendering is software, offscreen.

#include "app_test_support.hpp"
#include "virtual_mic_check.hpp"

#include <vox/testing/signals.hpp>

#include <catch2/catch_test_macros.hpp>

#include <QDir>
#include <QImage>
#include <QPointer>
#include <QQmlApplicationEngine>
#include <QQuickItem>
#include <QQuickWindow>
#include <QSet>
#include <QSignalSpy>
#include <QTest>

#include <algorithm>
#include <string_view>

using namespace vox::app;
using namespace vox::app::test;

namespace {

/// Collects Qt warnings while alive (QML errors, binding loops, etc.).
class WarningCollector {
public:
    WarningCollector()
        : previous_(install(this)) {}
    WarningCollector(const WarningCollector&) = delete;
    WarningCollector& operator=(const WarningCollector&) = delete;
    WarningCollector(WarningCollector&&) = delete;
    WarningCollector& operator=(WarningCollector&&) = delete;
    ~WarningCollector() {
        qInstallMessageHandler(previous_);
        active() = nullptr;
    }
    [[nodiscard]] const QStringList& warnings() const { return warnings_; }

private:
    static WarningCollector*& active() {
        static WarningCollector* current = nullptr;
        return current;
    }
    static QtMessageHandler install(WarningCollector* collector) {
        active() = collector;
        return qInstallMessageHandler(&WarningCollector::handler);
    }
    static void handler(QtMsgType type, const QMessageLogContext& /*context*/,
                        const QString& message) {
        if (active() != nullptr && type != QtDebugMsg && type != QtInfoMsg) {
            active()->warnings_.append(message);
        }
    }
    QtMessageHandler previous_;
    QStringList warnings_;
};

/// Distinct colors in a downscaled copy: a blank or broken render has few.
int distinctColors(const QImage& image) {
    const QImage small = image.scaled(200, 130).convertToFormat(QImage::Format_RGB32);
    QSet<QRgb> colors;
    for (int y = 0; y < small.height(); ++y) {
        for (int x = 0; x < small.width(); ++x) {
            colors.insert(small.pixel(x, y));
        }
    }
    return static_cast<int>(colors.size());
}

QImage grab(QQuickWindow* window, const QString& name) {
    QTest::qWait(250); // let meter and toggle animations settle
    QImage image = window->grabWindow();
    const QString dir = qEnvironmentVariable("VOX_SCREENSHOT_DIR");
    if (!dir.isEmpty()) {
        QDir().mkpath(dir);
        image.save(dir + QLatin1Char('/') + name + QStringLiteral(".png"));
    }
    return image;
}

/// Finds an item by objectName in the visual tree. View delegates are not
/// QObject children of the window, so QObject::findChild misses them.
QQuickItem* findItem(QQuickItem* root, const QString& name) {
    if (root == nullptr) {
        return nullptr;
    }
    if (root->objectName() == name) {
        return root;
    }
    for (QQuickItem* child : root->childItems()) {
        if (QQuickItem* found = findItem(child, name)) {
            return found;
        }
    }
    return nullptr;
}

QQuickItem* findItem(QQuickWindow* window, const QString& name) {
    return findItem(window->contentItem(), name);
}

/// Scrolls the nearest Flickable (a ScrollView's content) so `item` shows,
/// if it is outside the visible part.
void scrollIntoView(QQuickItem* item) {
    for (QQuickItem* p = item->parentItem(); p != nullptr; p = p->parentItem()) {
        if (!p->inherits("QQuickFlickable")) {
            continue;
        }
        auto* content = p->property("contentItem").value<QQuickItem*>();
        const double top = item->mapToItem(content, QPointF(0, 0)).y();
        const double shown = p->property("contentY").toDouble();
        if (top < shown || top + item->height() > shown + p->height()) {
            p->setProperty("contentY", std::max(0.0, top - 20.0));
            QTest::qWait(60);
        }
        return;
    }
}

void click(QQuickWindow* window, QQuickItem* item) {
    scrollIntoView(item);
    const QPointF center = item->mapToScene(QPointF(item->width() / 2, item->height() / 2));
    QTest::mouseClick(window, Qt::LeftButton, {}, center.toPoint());
    // Views create delegates, and layouts size new content, in the polish pass
    // before a frame. Render one now instead of relying on the platform's frame
    // timing: on the macOS runners the soundboard's tiles were still missing
    // after the wait below.
    static_cast<void>(window->grabWindow());
    QTest::qWait(60);
}

/// The first visible, enabled item whose objectName starts with `prefix`.
QQuickItem* findUsable(QQuickItem* root, const QString& prefix) {
    if (root->objectName().startsWith(prefix) && root->isVisible() && root->isEnabled()) {
        return root;
    }
    for (QQuickItem* child : root->childItems()) {
        if (QQuickItem* found = findUsable(child, prefix)) {
            return found;
        }
    }
    return nullptr;
}

/// The Slider in a LabeledSlider.
QQuickItem* sliderIn(QQuickItem* root) {
    if (root == nullptr || root->inherits("QQuickSlider")) {
        return root;
    }
    for (QQuickItem* child : root->childItems()) {
        if (QQuickItem* found = sliderIn(child)) {
            return found;
        }
    }
    return nullptr;
}

/// Presses on a slider's track at `from`, moves to `to` in small steps, and
/// releases, as a hand drags it. Positions are fractions of its width.
void drag(QQuickWindow* window, QQuickItem* slider, double from, double to) {
    scrollIntoView(slider);
    const double y = slider->height() / 2;
    const QPointF start = slider->mapToScene(QPointF(slider->width() * from, y));
    const QPointF end = slider->mapToScene(QPointF(slider->width() * to, y));
    QTest::mousePress(window, Qt::LeftButton, {}, start.toPoint());
    constexpr int kSteps = 12;
    for (int i = 1; i <= kSteps; ++i) {
        QTest::mouseMove(window, (start + (end - start) * i / kSteps).toPoint());
        QTest::qWait(10);
    }
    QTest::mouseRelease(window, Qt::LeftButton, {}, end.toPoint());
    QTest::qWait(30);
}

} // namespace

TEST_CASE("The UI loads, switches voices and pages, and renders", "[app][ui]") {
    const WarningCollector collector;
    TestApp t;
    t.pump(0.3, vox::testing::sine(220.0, 0.5, 48000.0, 0.3F));
    QQmlApplicationEngine qml;
    qml.setInitialProperties({{QStringLiteral("app"), QVariant::fromValue(&t.context())}});
    qml.loadFromModule(QStringLiteral("Voxwright"), QStringLiteral("Main"));
    REQUIRE(qml.rootObjects().size() == 1);
    auto* window = qobject_cast<QQuickWindow*>(qml.rootObjects().front());
    REQUIRE(window != nullptr);
    window->resize(1280, 820);
    window->show();
    REQUIRE(QTest::qWaitForWindowExposed(window));

    // Voices page.
    const QImage voices = grab(window, QStringLiteral("voices"));
    CHECK(voices.width() == 1280);
    CHECK(distinctColors(voices) > 40);

    // Narrow the grid with the search box, then click a tile.
    auto* search = findItem(window, QStringLiteral("voiceSearch"));
    REQUIRE(search != nullptr);
    search->setProperty("text", QStringLiteral("baritone"));
    QCoreApplication::processEvents();
    CHECK(t.context().voices()->voices()->count() >= 1);
    auto* tile = findItem(window, QStringLiteral("voiceTile_deep-baritone"));
    REQUIRE(tile != nullptr);
    click(window, tile);
    CHECK(t.context().voices()->currentVoiceId() == QStringLiteral("deep-baritone"));
    auto* name = findItem(window, QStringLiteral("currentVoiceName"));
    REQUIRE(name != nullptr);
    CHECK(name->property("text").toString() == QStringLiteral("Deep Baritone"));
    search->setProperty("text", QString{});
    t.pump(0.3, vox::testing::sine(220.0, 0.5, 48000.0, 0.3F));
    static_cast<void>(grab(window, QStringLiteral("voices-selected")));

    // Bottom bar toggle reaches the controller.
    auto* hear = findItem(window, QStringLiteral("hearMyselfToggle"));
    REQUIRE(hear != nullptr);
    click(window, hear);
    CHECK(t.context().audio()->hearMyself());

    // Audio page.
    auto* nav = findItem(window, QStringLiteral("navAudio"));
    REQUIRE(nav != nullptr);
    click(window, nav);
    t.pump(0.3, vox::testing::sine(220.0, 0.5, 48000.0, 0.3F));
    auto* latency = findItem(window, QStringLiteral("latencyValue"));
    REQUIRE(latency != nullptr);
    CHECK(latency->isVisible());
    CHECK(latency->property("text").toString().endsWith(QStringLiteral(" ms")));
    const QImage audio = grab(window, QStringLiteral("audio"));
    CHECK(distinctColors(audio) > 40);

    // Soundboard: click the first tile; it plays.
    REQUIRE(t.waitForSounds());
    click(window, findItem(window, QStringLiteral("navSoundboard")));
    auto* soundboard = t.context().soundboard();
    const quint32 first = soundboard->sounds()->index(0, 0).data(SoundListModel::SlotRole).toUInt();
    auto* soundTile = findItem(window, QStringLiteral("soundTile_%1").arg(first));
    REQUIRE(soundTile != nullptr);
    click(window, soundTile);
    CHECK(soundboard->playingCount() == 1);
    t.pump(0.2);
    const QImage sounds = grab(window, QStringLiteral("soundboard"));
    CHECK(distinctColors(sounds) > 40);
    soundboard->stopAll();
    t.pump(0.1);

    // Hotkeys page in push-to-talk mode shows the talk key field.
    click(window, findItem(window, QStringLiteral("navHotkeys")));
    click(window, findItem(window, QStringLiteral("transmitMode1")));
    CHECK(t.context().audio()->transmitMode() == 1);
    REQUIRE(t.context()
                .hotkeys()
                ->assignAction(QStringLiteral("talk"), QStringLiteral("F13"))
                .isEmpty());
    REQUIRE(t.context()
                .hotkeys()
                ->assignAction(QStringLiteral("stopSounds"), QStringLiteral("Ctrl+Alt+S"))
                .isEmpty());
    auto* talk = findItem(window, QStringLiteral("talkKey"));
    REQUIRE(talk != nullptr);
    CHECK(talk->isVisible());
    static_cast<void>(grab(window, QStringLiteral("hotkeys")));

    // The bottom bar fits at every width down to the minimum, sounds playing,
    // and keeps the chip labels while there is room for them.
    soundboard->press(first);
    auto* meter = findItem(window, QStringLiteral("inputMeter"));
    auto* bar = findItem(window, QStringLiteral("bottomBar"));
    REQUIRE(meter != nullptr);
    REQUIRE(bar != nullptr);
    for (const int width : {1280, 1180, 1100, 1040, 960}) {
        window->resize(width, 720);
        QTest::qWait(60);
        const QPointF meterEnd = meter->mapToScene(QPointF(meter->width(), 0));
        INFO("width " << width << ": meter ends at " << meterEnd.x());
        CHECK(meterEnd.x() <= window->width());
        if (width >= 1280) {
            CHECK_FALSE(bar->property("compact").toBool());
        }
    }
    CHECK(bar->property("compact").toBool());
    static_cast<void>(grab(window, QStringLiteral("compact")));
    soundboard->stopAll();

    INFO(collector.warnings().join(QLatin1Char('\n')).toStdString());
    CHECK(collector.warnings().isEmpty());
}

TEST_CASE("Sounds are dragged, searched, and given hotkeys on the soundboard",
          "[app][ui][soundboard]") {
    const WarningCollector collector;
    TestApp t;
    auto* board = t.context().soundboard();
    QQmlApplicationEngine qml;
    qml.setInitialProperties({{QStringLiteral("app"), QVariant::fromValue(&t.context())}});
    qml.loadFromModule(QStringLiteral("Voxwright"), QStringLiteral("Main"));
    REQUIRE(qml.rootObjects().size() == 1);
    auto* window = qobject_cast<QQuickWindow*>(qml.rootObjects().front());
    REQUIRE(window != nullptr);
    window->resize(960, 720);
    window->show();
    REQUIRE(QTest::qWaitForWindowExposed(window));
    REQUIRE(t.waitForSounds());
    click(window, findItem(window, QStringLiteral("navSoundboard")));
    const auto slotAt = [board](int i) {
        return board->sounds()->index(i, 0).data(SoundListModel::SlotRole).toUInt();
    };
    const auto item = [window](const char* prefix, quint32 n) {
        QQuickItem* found = findItem(window, QString::fromLatin1(prefix) + QString::number(n));
        REQUIRE(found != nullptr);
        return found;
    };
    const auto at = [](QQuickItem* i, double x, double y) {
        return i->mapToScene(QPointF(i->width() * x, i->height() * y)).toPoint();
    };
    const auto drag = [&](quint32 slot, QPoint to, bool release = true) {
        const QPoint from = at(item("dragSound_", slot), 0.5, 0.5);
        QTest::mousePress(window, Qt::LeftButton, {}, from);
        QTest::mouseMove(window, (from + to) / 2);
        QTest::mouseMove(window, to);
        QTest::qWait(30);
        if (release) {
            QTest::mouseRelease(window, Qt::LeftButton, {}, to);
            QTest::qWait(60);
        }
    };

    // Drag the first tile behind the third; dragging never plays a sound.
    const quint32 first = slotAt(0);
    const quint32 second = slotAt(1);
    const QPoint behindThird = at(item("soundTile_", slotAt(2)), 0.8, 0.5);
    drag(first, behindThird, false);
    CHECK(findItem(window, QStringLiteral("dropMarker"))->isVisible());
    static_cast<void>(grab(window, QStringLiteral("soundboard-drag")));
    QTest::mouseRelease(window, Qt::LeftButton, {}, behindThird);
    QTest::qWait(60);
    CHECK(slotAt(0) == second);
    CHECK(slotAt(2) == first);
    CHECK(board->playingCount() == 0);

    // Drop it on another board; dropping it on nothing changes nothing.
    const int before = board->sounds()->count();
    drag(first, QPoint(3, 3));
    CHECK(board->sounds()->count() == before);
    drag(first, at(item("boardChip_", 1), 0.5, 0.5));
    CHECK(board->sounds()->count() == before - 1);
    CHECK(board->soundDetails(first).value(QStringLiteral("board")).toInt() == 1);

    // Record a hotkey on the tile, first a key, then a mouse side button.
    auto* box = findItem(item("tileHotkey_", second), QStringLiteral("hotkeyBox"));
    REQUIRE(box != nullptr);
    click(window, box);
    QTest::keyClick(window, Qt::Key_F7, Qt::ControlModifier);
    CHECK(board->soundDetails(second).value(QStringLiteral("hotkey")).toString() ==
          QStringLiteral("Ctrl+F7"));
#if !defined(Q_OS_MACOS)
    click(window, box);
    QTest::mouseClick(window, Qt::BackButton, {}, at(box, 0.5, 0.5));
    CHECK(board->soundDetails(second).value(QStringLiteral("hotkey")).toString() ==
          QStringLiteral("Mouse4"));
    // A key that is taken is refused on the tile, and the old one stays.
    const quint32 other = slotAt(1);
    auto* otherBox = findItem(item("tileHotkey_", other), QStringLiteral("hotkeyBox"));
    click(window, otherBox);
    QTest::mouseClick(window, Qt::BackButton, {}, at(otherBox, 0.5, 0.5));
    CHECK(board->soundDetails(other).value(QStringLiteral("hotkey")).toString().isEmpty());
    CHECK(item("tileHotkey_", other)
              ->property("error")
              .toString()
              .contains(QStringLiteral("already used")));
#endif
    CHECK(board->playingCount() == 0);
    static_cast<void>(grab(window, QStringLiteral("soundboard-hotkeys")));

    // Typing in the search field shows sounds of all boards.
    auto* search = findItem(window, QStringLiteral("soundSearch"));
    REQUIRE(search != nullptr);
    click(window, search);
    for (const char c : std::string_view("crick")) {
        QTest::keyClick(window, c);
    }
    CHECK(board->sounds()->count() == 1);
    static_cast<void>(grab(window, QStringLiteral("soundboard-search")));
    click(window, item("boardChip_", 0));
    CHECK(search->property("text").toString().isEmpty());
    CHECK(board->sounds()->count() == before - 1);

    // The settings of a sound and the help fit in the smallest window.
    click(window, item("editSound_", second));
    QTest::qWait(200);
    static_cast<void>(grab(window, QStringLiteral("soundboard-editor")));
    auto* choice = findItem(window, QStringLiteral("soundBoard"));
    REQUIRE(choice != nullptr);
    CHECK(choice->property("currentIndex").toInt() == 0);
    QTest::keyClick(window, Qt::Key_Escape);
    QTest::qWait(200);
    click(window, findItem(window, QStringLiteral("soundHelp")));
    QTest::qWait(200);
    static_cast<void>(grab(window, QStringLiteral("soundboard-help")));

    INFO(collector.warnings().join(QLatin1Char('\n')).toStdString());
    CHECK(collector.warnings().isEmpty());
}

TEST_CASE("Notifications appear as banners and their actions run", "[app][ui]") {
    const WarningCollector collector;
    TestApp t({.cable = false});
    QQmlApplicationEngine qml;
    qml.setInitialProperties({{QStringLiteral("app"), QVariant::fromValue(&t.context())}});
    qml.loadFromModule(QStringLiteral("Voxwright"), QStringLiteral("Main"));
    REQUIRE(qml.rootObjects().size() == 1);
    auto* window = qobject_cast<QQuickWindow*>(qml.rootObjects().front());
    REQUIRE(window != nullptr);
    window->resize(1280, 820);
    window->show();
    REQUIRE(QTest::qWaitForWindowExposed(window));
    REQUIRE(t.context().notifications()->contains(QStringLiteral("no-virtual-cable")));
    auto* status = findItem(window, QStringLiteral("statusLine"));
    REQUIRE(status != nullptr);
    CHECK(status->property("text").toString() == QStringLiteral("Not sent to other apps"));
    static_cast<void>(grab(window, QStringLiteral("no-virtual-cable")));

    // "open-audio" is a UI action: the window switches to the Audio page.
    t.context().runAction(QStringLiteral("open-audio"));
    QCoreApplication::processEvents();
    CHECK(window->property("page").toInt() == window->property("audioPage").toInt());

    INFO(collector.warnings().join(QLatin1Char('\n')).toStdString());
    CHECK(collector.warnings().isEmpty());
}

TEST_CASE("Closing the window quits unless Voxwright keeps running in the tray", "[app][ui]") {
    const WarningCollector collector;
    TestApp t;
    // The offscreen platform has no tray, so closing must quit.
    REQUIRE_FALSE(t.context().system()->closeToTray());
    QQmlApplicationEngine qml;
    // Count quit requests instead of ending the test run.
    QObject::disconnect(&qml, &QQmlEngine::quit, nullptr, nullptr);
    const QSignalSpy quits(&qml, &QQmlEngine::quit);
    qml.setInitialProperties({{QStringLiteral("app"), QVariant::fromValue(&t.context())}});
    qml.loadFromModule(QStringLiteral("Voxwright"), QStringLiteral("Main"));
    REQUIRE(qml.rootObjects().size() == 1);
    auto* window = qobject_cast<QQuickWindow*>(qml.rootObjects().front());
    REQUIRE(window != nullptr);
    window->show();
    REQUIRE(QTest::qWaitForWindowExposed(window));
    window->close();
    CHECK(QTest::qWaitFor([&] { return quits.count() == 1; }, 1000));

    INFO(collector.warnings().join(QLatin1Char('\n')).toStdString());
    CHECK(collector.warnings().isEmpty());
}

TEST_CASE("Without notifications the page gets all the height above the bottom bar", "[app][ui]") {
    const WarningCollector collector;
    TestApp t;
    QQmlApplicationEngine qml;
    qml.setInitialProperties({{QStringLiteral("app"), QVariant::fromValue(&t.context())}});
    qml.loadFromModule(QStringLiteral("Voxwright"), QStringLiteral("Main"));
    REQUIRE(qml.rootObjects().size() == 1);
    auto* window = qobject_cast<QQuickWindow*>(qml.rootObjects().front());
    REQUIRE(window != nullptr);
    window->resize(1280, 820);
    window->show();
    REQUIRE(QTest::qWaitForWindowExposed(window));
    auto* notes = t.context().notifications();
    while (notes->count() > 0) {
        notes->dismiss(notes->data(notes->index(0), NotificationModel::IdRole).toString());
    }
    QTest::qWait(100);
    REQUIRE(notes->count() == 0);
    auto* banners = findItem(window, QStringLiteral("banners"));
    auto* pages = findItem(window, QStringLiteral("pages"));
    auto* bottomBar = findItem(window, QStringLiteral("bottomBar"));
    REQUIRE(banners != nullptr);
    REQUIRE(pages != nullptr);
    REQUIRE(bottomBar != nullptr);
    CHECK_FALSE(banners->isVisible());
    CHECK(pages->y() < 1.0);
    CHECK(pages->height() > bottomBar->y() - 1.0);

    INFO(collector.warnings().join(QLatin1Char('\n')).toStdString());
    CHECK(collector.warnings().isEmpty());
}

TEST_CASE("The Audio page says when the virtual microphone output is not a cable", "[app][ui]") {
    const WarningCollector collector;
    TestApp t;
    t.backend().addDevice(
        {"speakers", "Speakers (Realtek(R) Audio)", DeviceKind::Playback, false, 48000, 2, false});
    t.context().audio()->refreshDevices();
    QQmlApplicationEngine qml;
    qml.setInitialProperties({{QStringLiteral("app"), QVariant::fromValue(&t.context())}});
    qml.loadFromModule(QStringLiteral("Voxwright"), QStringLiteral("Main"));
    REQUIRE(qml.rootObjects().size() == 1);
    auto* window = qobject_cast<QQuickWindow*>(qml.rootObjects().front());
    REQUIRE(window != nullptr);
    window->resize(1280, 820);
    window->show();
    REQUIRE(QTest::qWaitForWindowExposed(window));
    click(window, findItem(window, QStringLiteral("navAudio")));
    auto* advice = findItem(window, QStringLiteral("virtualMicAdvice"));
    REQUIRE(advice != nullptr);
    CHECK(advice->property("text").toString().contains(QStringLiteral("\"CABLE Output")));

    // Found on Windows 11: with speakers selected it still said to choose
    // "Speakers (...)" as the microphone in chat apps, beside a green check.
    t.context().audio()->setVirtualMicDeviceId(QStringLiteral("speakers"));
    QCoreApplication::processEvents();
    const QString text = advice->property("text").toString();
    CHECK(text.contains(QStringLiteral("cannot record")));
    CHECK(text.contains(QStringLiteral("\"CABLE Input (VB-Audio Virtual Cable)\"")));
    CHECK_FALSE(text.contains(QStringLiteral("Speakers")));
    CHECK(collector.warnings().isEmpty());
}

TEST_CASE("Sliders follow a drag, not only a click", "[app][ui]") {
    const WarningCollector collector;
    TestApp t;
    auto& ctx = t.context();
    REQUIRE_FALSE(ctx.voices()->macros().isEmpty());
    QQmlApplicationEngine qml;
    qml.setInitialProperties({{QStringLiteral("app"), QVariant::fromValue(&ctx)}});
    qml.loadFromModule(QStringLiteral("Voxwright"), QStringLiteral("Main"));
    REQUIRE(qml.rootObjects().size() == 1);
    auto* window = qobject_cast<QQuickWindow*>(qml.rootObjects().front());
    REQUIRE(window != nullptr);
    window->resize(1280, 820);
    window->show();
    REQUIRE(QTest::qWaitForWindowExposed(window));

    // A quick slider of the current voice: every step of the drag changes the
    // voice's quick sliders, which must not rebuild the one being dragged.
    auto* macro = sliderIn(findItem(window, QStringLiteral("voiceMacro0")));
    REQUIRE(macro != nullptr);
    drag(window, macro, 0.15, 0.85);
    CHECK(ctx.voices()->macros().front().toMap().value(QStringLiteral("value")).toDouble() > 0.6);
    auto* bass = sliderIn(findItem(window, QStringLiteral("voiceBass")));
    REQUIRE(bass != nullptr);
    drag(window, bass, 0.15, 0.85);
    CHECK(ctx.voices()->bassDb() > 4.0);

    // A setting in the voice designer.
    click(window, findItem(window, QStringLiteral("customizeVoice")));
    REQUIRE(ctx.designer()->editing());
    QQuickItem* param = findUsable(window->contentItem(), QStringLiteral("param_"));
    REQUIRE(param != nullptr);
    const QPointer<QQuickItem> setting = sliderIn(param);
    REQUIRE_FALSE(setting.isNull());
    drag(window, setting, 0.15, 0.85);
    REQUIRE_FALSE(setting.isNull());
    CHECK(setting->property("value").toDouble() > 0.6);

    INFO(collector.warnings().join(QLatin1Char('\n')).toStdString());
    CHECK(collector.warnings().isEmpty());
}

TEST_CASE("The voice designer builds, saves, lists, and deletes a voice", "[app][ui][designer]") {
    const WarningCollector collector;
    TestApp t;
    auto& ctx = t.context();
    t.pump(0.3, vox::testing::sine(220.0, 0.5, 48000.0, 0.3F));
    REQUIRE(ctx.voices()->selectVoice(QStringLiteral("deep-baritone")));
    QQmlApplicationEngine qml;
    qml.setInitialProperties({{QStringLiteral("app"), QVariant::fromValue(&ctx)}});
    qml.loadFromModule(QStringLiteral("Voxwright"), QStringLiteral("Main"));
    REQUIRE(qml.rootObjects().size() == 1);
    auto* window = qobject_cast<QQuickWindow*>(qml.rootObjects().front());
    REQUIRE(window != nullptr);
    window->resize(1280, 820);
    window->show();
    REQUIRE(QTest::qWaitForWindowExposed(window));

    // From the Voices page, customize a copy of the current voice.
    click(window, findItem(window, QStringLiteral("customizeVoice")));
    auto* designer = ctx.designer();
    REQUIRE(designer->editing());
    CHECK(designer->name() == QStringLiteral("Deep Baritone (mine)"));
    auto* editor = findItem(window, QStringLiteral("designerEditor"));
    REQUIRE(editor != nullptr);
    CHECK(editor->isVisible());

    // Add a tremolo from the palette, move it up, give it a quick slider.
    click(window, findItem(window, QStringLiteral("addEffect_tremolo")));
    REQUIRE(designer->blocks().size() == 4);
    auto* last = findItem(window, QStringLiteral("block3"));
    REQUIRE(last != nullptr);
    click(window, findItem(last, QStringLiteral("moveUp")));
    REQUIRE(designer->draft().blocks[2].effect == "tremolo");
    // Cards are rebuilt when the chain changes, so look them up each time.
    const auto inTremolo = [&](const char* name) {
        QQuickItem* card = findItem(window, QStringLiteral("block2"));
        REQUIRE(card != nullptr);
        QQuickItem* item = findItem(card, QString::fromLatin1(name));
        REQUIRE(item != nullptr);
        return item;
    };
    click(window, inTremolo("expose_rate"));
    CHECK(designer->macros().size() == 3);
    click(window, inTremolo("bypass"));
    CHECK(designer->draft().blocks[2].bypassed);
    click(window, inTremolo("bypass"));
    CHECK_FALSE(designer->draft().blocks[2].bypassed);

    // Type a name.
    auto* nameField = findItem(window, QStringLiteral("voiceNameField"));
    REQUIRE(nameField != nullptr);
    nameField->setProperty("text", QString{});
    nameField->forceActiveFocus();
    for (const char c : std::string_view("Grumpy Giant")) {
        QTest::keyClick(window, c);
    }
    CHECK(designer->name() == QStringLiteral("Grumpy Giant"));
    auto* bottomName = findItem(window, QStringLiteral("bottomVoiceName"));
    REQUIRE(bottomName != nullptr);
    CHECK(bottomName->property("text").toString().contains(QStringLiteral("Grumpy Giant")));
    auto* chain = findItem(window, QStringLiteral("chainScroll"));
    REQUIRE(chain != nullptr);
    chain->property("contentItem").value<QQuickItem*>()->setProperty("contentY", 0.0);
    static_cast<void>(grab(window, QStringLiteral("designer")));

    click(window, findItem(window, QStringLiteral("designerSave")));
    REQUIRE_FALSE(designer->editing());
    CHECK(ctx.voices()->currentName() == QStringLiteral("Grumpy Giant"));
    const QString id = ctx.voices()->currentVoiceId();
    auto* row = findItem(window, QStringLiteral("myVoice_") + id);
    REQUIRE(row != nullptr);
    CHECK(row->isVisible());
    static_cast<void>(grab(window, QStringLiteral("designer-landing")));

    // The Voices page offers the user's voices as a filter.
    click(window, findItem(window, QStringLiteral("navVoices")));
    auto* mine = findItem(window, QStringLiteral("mineChip"));
    REQUIRE(mine != nullptr);
    CHECK(mine->isVisible());
    click(window, mine);
    CHECK(ctx.voices()->voices()->count() == 1);
    ctx.voices()->voices()->setCategory({});

    // Delete it from the designer's list, through the confirmation.
    click(window, findItem(window, QStringLiteral("navDesigner")));
    click(window, findItem(findItem(window, QStringLiteral("myVoice_") + id),
                           QStringLiteral("deleteVoice")));
    auto* confirm = findItem(window, QStringLiteral("confirmDeleteButton"));
    REQUIRE(confirm != nullptr);
    click(window, confirm);
    CHECK(ctx.voices()->preset(id) == nullptr);
    CHECK(ctx.voices()->customCount() == 0);

    INFO(collector.warnings().join(QLatin1Char('\n')).toStdString());
    CHECK(collector.warnings().isEmpty());
}

TEST_CASE("The setup guide walks through the devices and checks the virtual microphone",
          "[app][ui][system]") {
    const WarningCollector collector;
    TestApp t({.cable = true, .cableLoopback = true},
              QStringLiteral(R"({"version": 1, "app": {"firstRunDone": false}})"));
    auto& ctx = t.context();
    QQmlApplicationEngine qml;
    qml.setInitialProperties({{QStringLiteral("app"), QVariant::fromValue(&ctx)}});
    qml.loadFromModule(QStringLiteral("Voxwright"), QStringLiteral("Main"));
    REQUIRE(qml.rootObjects().size() == 1);
    auto* window = qobject_cast<QQuickWindow*>(qml.rootObjects().front());
    REQUIRE(window != nullptr);
    window->resize(1280, 820);
    window->show();
    REQUIRE(QTest::qWaitForWindowExposed(window));
    QTest::qWait(100);

    auto* guide = window->findChild<QObject*>(QStringLiteral("firstRunGuide"));
    REQUIRE(guide != nullptr);
    CHECK(guide->property("opened").toBool());
    static_cast<void>(grab(window, QStringLiteral("first-run")));

    click(window, findItem(window, QStringLiteral("guideNext"))); // welcome
    click(window, findItem(window, QStringLiteral("guideNext"))); // microphone
    CHECK(guide->property("step").toInt() == 2);
    // The Settings page has the same button; take the guide's own.
    auto* guideContent = guide->property("contentItem").value<QQuickItem*>();
    REQUIRE(guideContent != nullptr);
    auto* test = findItem(guideContent, QStringLiteral("testVirtualMic"));
    REQUIRE(test != nullptr);
    ctx.micCheck()->setListenMs(300);
    click(window, test);
    t.record(1.0, {});
    REQUIRE(QTest::qWaitFor(
        [&] { return ctx.micCheck()->state() != VirtualMicCheck::State::Running; }, 5000));
    CHECK(ctx.micCheck()->state() == VirtualMicCheck::State::Passed);
    static_cast<void>(grab(window, QStringLiteral("first-run-cable")));

    click(window, findItem(window, QStringLiteral("guideNext"))); // virtual microphone
    click(window, findItem(window, QStringLiteral("guideNext"))); // headphones
    click(window, findItem(window, QStringLiteral("guideNext"))); // done
    QTest::qWait(300);
    CHECK_FALSE(guide->property("opened").toBool());
    CHECK(ctx.settings().firstRunDone);

    // Settings page, and the guide can come back from there.
    click(window, findItem(window, QStringLiteral("navSettings")));
    static_cast<void>(grab(window, QStringLiteral("settings")));
    auto* again = findItem(window, QStringLiteral("runSetupAgain"));
    REQUIRE(again != nullptr);
    click(window, again);
    QTest::qWait(300);
    CHECK(guide->property("opened").toBool());
    click(window, findItem(window, QStringLiteral("guideSkip")));
    QTest::qWait(300);
    CHECK(ctx.settings().firstRunDone);

    // Text to speech sits under the soundboard.
    click(window, findItem(window, QStringLiteral("navSoundboard")));
    auto* panel = findItem(window, QStringLiteral("speechPanel"));
    REQUIRE(panel != nullptr);
    CHECK(panel->isVisible());

    INFO(collector.warnings().join(QLatin1Char('\n')).toStdString());
    CHECK(collector.warnings().isEmpty());
}

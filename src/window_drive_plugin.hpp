#pragma once
/// @file window_drive_plugin.hpp
/// The part of the window drive that runs inside the delivered program: a Qt generic plugin, built against the Qt the program uses and named to it by the
/// environment (QT_QPA_GENERIC_PLUGINS), so the program itself is the one that was delivered. It works from a thread of its own and posts each step to the
/// program's: a dialog that runs its own loop, or a window that stops answering, holds up neither the drive nor its record.
///
/// It decides nothing about the report. What it does and sees goes, a line at a time as it happens, to the file S0Q_RECORD ("<kind> <text>"), so a program that
/// crashes leaves the record up to that step; window_drive.cpp reads it and words the report.

namespace sub0squad {

inline constexpr const char* kWindowDriveCMake = R"CMAKE(cmake_minimum_required(VERSION 3.20)
project(window_drive LANGUAGES CXX)
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_AUTOMOC ON)
find_package(Qt6 REQUIRED COMPONENTS Widgets Test)
add_library(window_drive MODULE drive.cpp)
target_link_libraries(window_drive PRIVATE Qt6::Widgets Qt6::Test)
target_include_directories(window_drive PRIVATE ${PRODUCT}/tests)
set_target_properties(window_drive PROPERTIES LIBRARY_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/plugins/generic)
)CMAKE";

inline constexpr const char* kWindowDrivePlugin = R"CPP(#include "helpers/window.hpp"

#include <QtCore/QSet>
#include <QtGui/QGenericPlugin>

#include <atomic>
#include <functional>
#include <memory>

namespace {

using namespace Qt::StringLiterals;

// What a journey's `expect` may hold, and the shape of each: windowExpectFields() (runner.hpp), the one statement of them.
const QMap<QString, QString> kExpect{/*EXPECT*/};
// The actions a step may name and the fields each needs: journeyActions() (runner.hpp), the one statement of them.
const QMap<QString, QMap<QString, QString>> kSteps{/*STEPS*/};

// ---- the record -----------------------------------------------------------------------------------------------------------------------

QMutex recordMutex;
void record(const char* kind, const QString& text = {})
{
    const QMutexLocker lock{&recordMutex};
    QFile file{qEnvironmentVariable("S0Q_RECORD")};
    if (!file.open(QIODevice::Append)) return;
    QString line = text;
    line.replace(QRegularExpression{u"[\\r\\n]+"_s}, u" "_s);
    file.write(QByteArray{kind} + ' ' + line.toUtf8() + '\n');
}

std::atomic<int> errors{0};
QtMessageHandler before = nullptr;
// A critical message, and a warning Qt itself gives about how it is used ("QObject::connect: no such signal"), is an error of the program.
void onMessage(QtMsgType type, const QMessageLogContext& context, const QString& text)
{
    static const QRegularExpression ofQt{u"^Q[A-Z]\\w*(::~?\\w+)?(\\(.*\\))?:"_s};
    const bool platform = QLatin1StringView{context.category ? context.category : ""}.startsWith("qt.qpa"_L1);
    if (!platform && (type == QtCriticalMsg || type == QtFatalMsg || (type == QtWarningMsg && ofQt.match(text).hasMatch()))) {
        ++errors;
        record("error", text);
    }
    if (before) before(type, context, text);
}

// ---- the program's thread ------------------------------------------------------------------------------------------------------------

enum class Gui { done, inLoop, silent };   // what became of work given to the program's thread: finished, still in a loop of its own (a dialog), no answer

struct Work { std::function<void()> act; QSemaphore finished; };

std::shared_ptr<Work> post(std::function<void()> act)
{
    auto work = std::make_shared<Work>();
    work->act = std::move(act);
    QMetaObject::invokeMethod(qApp, [work] { work->act(); work->finished.release(); }, Qt::QueuedConnection);
    return work;
}

constexpr int kSilentMs = 10'000;

/// Run `act` there. It may open a dialog with exec(), which keeps it from returning: once the thread answers from inside that loop, the drive goes on.
/// `act` outlives the call then, so it holds what it uses by value.
Gui onGui(std::function<void()> act)
{
    const auto work = post(std::move(act));
    if (work->finished.tryAcquire(1, 400)) return Gui::done;
    const auto ping = post([] {});
    for (int waited = 0; waited < kSilentMs; waited += 50) {
        if (work->finished.tryAcquire(1, 50)) return Gui::done;
        if (ping->finished.tryAcquire(1, 0)) return Gui::inLoop;
    }
    return Gui::silent;
}

struct Silent {};   // thrown when the program's thread does not answer

/// What `look` finds there.
template <class T>
T ask(std::function<T()> look)
{
    auto found = std::make_shared<T>();
    if (onGui([found, look] { *found = look(); }) != Gui::done) throw Silent{};
    return *found;
}

// ---- looking ------------------------------------------------------------------------------------------------------------------------

namespace w = window::detail;

QString nameOf(QString selector) { return selector.startsWith(u'#') ? selector.mid(1) : selector; }

/// The window a person acts in: the modal dialog, the active window, the first one open.
QWidget* front()
{
    if (QWidget* modal = QApplication::activeModalWidget()) return modal;
    if (QWidget* active = QApplication::activeWindow()) return active;
    for (QWidget* top : QApplication::topLevelWidgets())
        if (w::visible(top)) return top;
    return nullptr;
}

QList<QWidget*> openWindows()
{
    QList<QWidget*> open;
    for (QWidget* top : QApplication::topLevelWidgets())
        if (w::visible(top)) open << top;
    return open;
}

QString everything()
{
    QStringList parts;
    for (const QWidget* top : openWindows()) parts << top->windowTitle() << w::textOf(top);
    return parts.join(u'\n');
}

bool takesText(const QWidget* it)
{
    if (const auto* combo = qobject_cast<const QComboBox*>(it)) return combo->isEditable();
    return qobject_cast<const QLineEdit*>(it) || qobject_cast<const QTextEdit*>(it) || qobject_cast<const QPlainTextEdit*>(it) || qobject_cast<const QAbstractSpinBox*>(it);
}

struct Focus { QString name = u"nothing"_s, holds; };
Focus focusNow(const QString& selector)
{
    return ask<Focus>([selector] {
        Focus now;
        const QWidget* at = QApplication::focusWidget();
        if (!at) at = front();
        if (at) now.name = QString::fromLatin1(at->metaObject()->className()) + (at->objectName().isEmpty() ? QString{} : u'#' + at->objectName());
        const QWidget* target = selector.isEmpty() ? at : w::named(nameOf(selector));
        if (target && takesText(target)) now.holds = QString{w::ownText(target)}.append(u""_s);
        return now;
    });
}

/// Every open window as one picture, a dialog over the window it belongs to.
bool shoot(const QString& name)
{
    return ask<bool>([name] {
        QRect all;
        QList<QWidget*> open = openWindows();
        std::ranges::stable_sort(open, {}, [](const QWidget* top) { return (top == front() ? 2 : 0) + (top->parentWidget() ? 1 : 0); });
        for (const QWidget* top : open) all |= top->geometry();
        if (all.isEmpty()) return false;
        QPixmap picture{all.size()};
        picture.fill(Qt::darkGray);
        QPainter painter{&picture};
        for (QWidget* top : open) painter.drawPixmap(top->geometry().topLeft() - all.topLeft(), top->grab());
        painter.end();
        return picture.save(name);
    });
}

// ---- acting -------------------------------------------------------------------------------------------------------------------------

void act(std::function<void()> what, int restMs)
{
    if (onGui(std::move(what)) == Gui::silent) throw Silent{};
    QThread::msleep(static_cast<unsigned long>(restMs));
    if (onGui(w::refocus) == Gui::silent) throw Silent{};
}

/// Click the visible target `find` gives, with the point in it; returns why it could not be, or "".
struct Target { QPointer<QWidget> widget; QPoint at; QString why; };
QString clickTarget(std::function<Target()> find)
{
    const Target target = ask<Target>([find] {
        Target t = find();
        if (t.widget && t.why.isEmpty()) t.why = w::unreachable(t.widget, t.at);
        return t;
    });
    if (!target.why.isEmpty()) return target.why;
    record("clicked");
    act([target] { if (target.widget) w::clickAt(target.widget, target.at); }, 150);
    return {};
}

Target byName(const QString& selector)
{
    QWidget* it = w::named(nameOf(selector));
    if (!it) return {{}, {}, u"no widget has that name; "_s + w::names()};
    return {it, w::clickPoint(it), {}};
}

/// What carries the label `text` (its letters' case aside): a button, a menu's entry, a tab. One that can be clicked before one that cannot, a whole label before a part.
Target byText(const QString& text)
{
    QList<Target> whole, part;
    const auto offer = [&](QWidget* it, const QPoint& at, const QString& label) {
        if (label.compare(text, Qt::CaseInsensitive) == 0) whole << Target{it, at, {}};
        else if (label.contains(text, Qt::CaseInsensitive)) part << Target{it, at, {}};
    };
    for (QWidget* it : w::widgets()) {
        if (const auto* button = qobject_cast<QAbstractButton*>(it)) offer(it, w::clickPoint(it), w::shownLabel(button->text()));
        if (const auto* bar = qobject_cast<QMenuBar*>(it))
            for (QAction* action : bar->actions()) offer(it, bar->actionGeometry(action).center(), w::shownLabel(action->text()));
        if (const auto* menu = qobject_cast<QMenu*>(it))
            for (QAction* action : menu->actions())
                if (action->isEnabled()) offer(it, menu->actionGeometry(action).center(), w::shownLabel(action->text()));
        if (const auto* tabs = qobject_cast<QTabBar*>(it))
            for (int i = 0; i < tabs->count(); ++i) offer(it, tabs->tabRect(i).center(), w::shownLabel(tabs->tabText(i)));
    }
    QString why;
    for (const Target& t : whole + part) {
        const QString barred = w::unreachable(t.widget, t.at);
        if (barred.isEmpty()) return t;
        if (why.isEmpty()) why = barred;
    }
    return {{}, {}, why.isEmpty() ? u"no button, menu entry or tab carries it"_s : why};
}

/// A place of a step in the front window: a fraction of it from 0 to 1, pixels above.
QPoint place(const QWidget* top, double x, double y)
{
    const auto along = [](double v, int size) { return v >= 0 && v <= 1 ? qRound(v * (size - 1)) : qRound(v); };
    return {along(x, top->width()), along(y, top->height())};
}

QString key(const QString& keys, int heldMs)
{
    const QKeyCombination one = w::keyOf(keys);
    if (one.key() == Qt::Key_unknown) return u"no key is called "_s + keys;
    if (!ask<bool>([] { return QGuiApplication::focusWindow() != nullptr; })) return u"no window has the focus, so nothing took the key "_s + keys;
    const QString text = w::typedBy(keys);
    act([one, text] { w::sendKey(QTest::Press, one, text); }, heldMs);
    act([one, text] { w::sendKey(QTest::Release, one, text); }, 30);
    return {};
}

/// Type `text` into a field as a person does, in place of what it holds; returns why it did not, or "".
QString typeInto(const QString& selector, const QString& text)
{
    struct Field { QString why; bool picked = false; };
    const Field field = ask<Field>([selector, text]() -> Field {
        QWidget* it = w::named(nameOf(selector));
        if (!it) return {u"no widget has that name; "_s + w::names()};
        if (auto* combo = qobject_cast<QComboBox*>(it); combo && !combo->isEditable()) {
            if (const QString why = w::unreachable(it, w::clickPoint(it)); !why.isEmpty()) return {u"it "_s + why};
            const int row = combo->findText(text, Qt::MatchFixedString);
            if (row < 0) return {u"its list has no "_s + text};
            combo->setFocus();
            combo->setCurrentIndex(row);
            emit combo->activated(row);
            return {{}, true};
        }
        if (auto* slider = qobject_cast<QAbstractSlider*>(it)) {
            if (const QString why = w::unreachable(it, w::clickPoint(it)); !why.isEmpty()) return {u"it "_s + why};
            slider->setFocus();
            slider->setValue(text.toInt());
            return {slider->value() == text.toInt() ? QString{} : u"it stands at %1"_s.arg(slider->value()), true};
        }
        if (!takesText(it)) return {u"it is no field that takes text"_s};
        if (it->property("readOnly").toBool()) return {u"it is read-only"_s};
        return {};
    });
    if (!field.why.isEmpty() || field.picked) return field.why;
    if (const QString why = clickTarget([selector] { return byName(selector); }); !why.isEmpty()) return u"it "_s + why;
    if (!ask<bool>([selector] { const QWidget *it = w::named(nameOf(selector)), *at = QApplication::focusWidget(); return it && at && (it == at || it->isAncestorOf(at)); }))
        return u"it did not take the focus"_s;
    for (const char* clear : {"Ctrl+A", "Delete"}) if (const QString why = key(QString::fromLatin1(clear), 0); !why.isEmpty()) return why;
    for (const QChar c : text) if (const QString why = key(c == u'\n' ? u"Return"_s : QString{c}, 0); !why.isEmpty()) return why;
    const QString holds = ask<QString>([selector] {
        const QWidget* it = w::named(nameOf(selector));
        if (const auto* spin = qobject_cast<const QSpinBox*>(it)) return spin->cleanText();
        if (const auto* spin = qobject_cast<const QDoubleSpinBox*>(it)) return spin->cleanText();
        return it ? w::ownText(it) : QString{};
    });
    return holds == text ? QString{} : u"it did not take \"%1\" (it holds \"%2\")"_s.arg(text, holds);
}

QString quoted(const QString& text) { return u'"' + text + u'"'; }
QString compact(const QJsonValue& value)
{
    if (value.isString()) return quoted(value.toString());
    if (value.isObject()) return QString::fromUtf8(QJsonDocument{value.toObject()}.toJson(QJsonDocument::Compact));
    if (value.isArray()) return QString::fromUtf8(QJsonDocument{value.toArray()}.toJson(QJsonDocument::Compact));
    return value.toVariant().toString();
}

QString stepText(const QJsonObject& step)
{
    QStringList words{step["action"].toString(u"step"_s)};
    if (step.contains("selector")) words << step["selector"].toString();
    for (const char* field : {"text", "key"}) if (step.contains(QLatin1StringView{field})) words << compact(step[QLatin1StringView{field}]);
    if (step.contains("x") || step.contains("y")) words << u"[%1,%2]"_s.arg(step["x"].toDouble()).arg(step["y"].toDouble());
    for (const char* field : {"from", "to"}) if (step.contains(QLatin1StringView{field})) words << compact(step[QLatin1StringView{field}]);
    if (step.contains("ms")) words << compact(step["ms"]) + u" ms"_s;
    if (step.contains("name")) words << step["name"].toString();
    return words.join(u' ').left(120);
}

QString fileName(QString name) { return name.replace(QRegularExpression{u"[^a-zA-Z0-9_-]"_s}, u"-"_s); }

bool shaped(const QJsonValue& value, const QString& shape)
{
    if (shape == u"string") return value.isString() && !value.toString().isEmpty();
    if (shape == u"number") return value.isDouble();
    if (shape == u"array") return value.isArray();
    return !value.isUndefined() && !value.isNull();
}

bool understood(const QJsonObject& step)
{
    const auto action = kSteps.constFind(step["action"].toString());
    if (action == kSteps.constEnd()) return false;
    for (auto need = action->constBegin(); need != action->constEnd(); ++need) {
        const QStringList names = need.key().split(u'|');
        if (std::none_of(names.begin(), names.end(), [&](const QString& name) { return shaped(step[name], need.value()); })) return false;
    }
    return true;
}

/// Do one step; returns why it could not be done, or "".
QString runStep(const QJsonObject& step)
{
    const QString unread = u"step not understood, so not run: "_s + compact(step);
    if (!understood(step)) return unread;
    const QString what = step["action"].toString(), selector = step["selector"].toString(), text = step["text"].toString();
    const auto number = [&](const char* field) { return step[QLatin1StringView{field}].toDouble(); };
    const auto at = [&](const char* field) { const QJsonArray p = step[QLatin1StringView{field}].toArray(); return QPointF{p.at(0).toDouble(), p.at(1).toDouble()}; };
    const auto pointer = [](std::function<void(QWidget*)> move) { act([move] { if (QWidget* top = front()) move(top); }, 80); };
    if (what == u"wait") {
        QThread::msleep(static_cast<unsigned long>(qBound(0, step["ms"].toInt(300), 3000)));
    } else if (what == u"click") {
        if (const QString why = clickTarget([selector] { return byName(selector); }); !why.isEmpty()) return u"click target missing or not reachable: %1 (it %2)"_s.arg(selector, why);
    } else if (what == u"clickText") {
        if (const QString why = clickTarget([text] { return byText(text); }); !why.isEmpty()) return u"clickText target missing or not reachable: %1 (%2)"_s.arg(text, why);
    } else if (what == u"clickAt") {
        record("clicked");
        const double x = number("x"), y = number("y");
        pointer([x, y](QWidget* top) { w::clickAt(top, place(top, x, y)); });
    } else if (what == u"move") {
        const double x = number("x"), y = number("y");
        pointer([x, y](QWidget* top) { QTest::mouseMove(top->windowHandle(), place(top, x, y)); });
    } else if (what == u"drag") {
        const QPointF from = at("from"), to = at("to");
        pointer([from](QWidget* top) { QTest::mousePress(top->windowHandle(), Qt::LeftButton, {}, place(top, from.x(), from.y())); });
        for (int i = 1; i <= 8; ++i)
            pointer([from, to, i](QWidget* top) {
                const QPointF a = place(top, from.x(), from.y()), b = place(top, to.x(), to.y());
                QTest::mouseMove(top->windowHandle(), (a + (b - a) * i / 8.0).toPoint());
            });
        pointer([to](QWidget* top) { QTest::mouseRelease(top->windowHandle(), Qt::LeftButton, {}, place(top, to.x(), to.y())); });
    } else if (what == u"press" || what == u"hold") {
        return key(step["key"].toString(), what == u"hold" ? qBound(0, step["ms"].toInt(250), 2000) : 80);
    } else if (what == u"type") {
        if (const QString why = typeInto(selector, step["text"].isString() ? text : compact(step["text"])); !why.isEmpty()) return u"type: %1: %2"_s.arg(selector, why);
    } else if (what == u"screenshot") {
        shoot(u"drive-"_s + fileName(step["name"].toString()) + u".png"_s);
    } else {
        return unread;
    }
    return {};
}

// ---- a journey ----------------------------------------------------------------------------------------------------------------------

QJsonObject expectOf(const QJsonValue& raw)
{
    QJsonObject out;
    if (raw.isUndefined() || raw.isNull()) return out;
    if (!raw.isObject()) { record("fail", u"check not understood: expect is an object of fields, not "_s + compact(raw)); return out; }
    const QJsonObject given = raw.toObject();
    for (const QString& field : given.keys()) {
        const QJsonValue value = given[field];
        const QString shape = kExpect.value(field);
        if (shape.isEmpty()) record("fail", u"check not understood: no expect field %1 (the fields are %2)"_s.arg(quoted(field), QStringList{kExpect.keys()}.join(u", "_s)));
        else if (shape == u"list") out[field] = value.isArray() ? value : QJsonValue{QJsonArray{value}};
        else if ((shape == u"number" && value.isDouble()) || (shape == u"boolean" && value.isBool()) || (shape == u"string" && value.isString())) out[field] = value;
        else record("fail", u"check not understood: %1 takes a %2, not %3"_s.arg(field, shape, compact(value)));
    }
    return out;
}

void judge(const QJsonObject& expect, int errorsBefore, const QSet<QString>& seenNames)
{
    for (const QJsonValue one : expect["mustHide"].toArray()) {
        const QString selector = one.toString();
        const int seen = ask<int>([selector] { const QWidget* it = w::named(nameOf(selector)); return !it ? -1 : w::visible(it) ? 1 : 0; });
        if (seen > 0) record("fail", u"mustHide still visible: "_s + selector);
        else if (seen < 0) {
            if (seenNames.contains(nameOf(selector))) record("held", selector + u" was removed"_s);
            else record("fail", u"mustHide checked nothing: %1 never matched in this journey"_s.arg(selector));
        } else record("held", selector + u" is hidden"_s);
    }
    for (const QJsonValue one : expect["mustShow"].toArray()) {
        const QString selector = one.toString();
        if (ask<bool>([selector] { return w::visible(w::named(nameOf(selector))); })) record("held", selector + u" is shown"_s);
        else record("fail", u"mustShow missing/hidden: "_s + selector);
    }
    for (const QJsonValue entry : expect["domTextContains"].toArray()) {   // text any window shows, or {selector, text} for what one widget shows
        const QJsonValue needle = entry.isString() ? entry : entry["text"], selector = entry["selector"];
        if (!needle.isString() || !(selector.isUndefined() || selector.isString())) {
            record("fail", u"check not understood: domTextContains takes strings or {selector, text}, not "_s + compact(entry));
            continue;
        }
        const QString of = selector.toString(), text = needle.toString();
        const QString where = of.isEmpty() ? u"the window"_s : of;
        if (text.trimmed().isEmpty()) {
            record("fail", u"domTextContains checked nothing: %1 was asked for empty text"_s.arg(where));
            continue;
        }
        const QString shown = ask<QString>([of] { if (of.isEmpty()) return everything(); const QWidget* it = w::named(nameOf(of)); return it && w::visible(it) ? w::textOf(it) : QString{}; });
        if (!shown.contains(text)) record("fail", u"text missing: %1 in %2%3"_s.arg(text, where, of.isEmpty() ? QString{} : u" (it shows %1)"_s.arg(quoted(shown.left(80)))));
        else if (!of.isEmpty() && shown.trimmed() != text.trimmed()) record("held", u"%1 holds %2 (contains %3)"_s.arg(of, quoted(shown.trimmed().left(80)), quoted(text)));
        else record("held", where + u" holds "_s + quoted(text));
    }
    for (const QJsonValue entry : expect["domTextIs"].toArray()) {   // the whole of what one widget shows: only this says that it is empty, or that nothing else is there
        if (!entry["selector"].isString() || !entry["text"].isString()) {
            record("fail", u"check not understood: domTextIs takes {selector, text}, not "_s + compact(entry));
            continue;
        }
        const QString of = entry["selector"].toString(), whole = entry["text"].toString().trimmed();
        // null: no such widget is shown. An empty text is not null.
        const QString shown = ask<QString>([of] { const QWidget* it = w::named(nameOf(of)); return it && w::visible(it) ? w::textOf(it).append(u""_s).trimmed().append(u""_s) : QString{}; });
        if (shown.isNull()) record("fail", u"no widget %1 is shown, whose text is to be %2"_s.arg(of, quoted(whole)));
        else if (shown != whole) record("fail", u"%1 holds %2, not exactly %3"_s.arg(of, quoted(shown.left(80)), quoted(whole)));
        else record("held", whole.isEmpty() ? of + u" is empty"_s : of + u" holds exactly "_s + quoted(whole));
    }
    if (const QString of = expect["focused"].toString(); !of.isEmpty()) {
        const bool there = ask<bool>([of] { const QWidget* it = w::named(nameOf(of)); return it && it == QApplication::focusWidget(); });
        record(there ? "held" : "fail", there ? of + u" has the focus"_s : u"the focus is on %1, not on %2"_s.arg(focusNow({}).name, of));
    }
    if (expect["maxErrors"].isDouble()) {
        const int made = errors - errorsBefore;
        record(made > expect["maxErrors"].toInt() ? "fail" : "aside", u"new errors: %1"_s.arg(made));
    }
}

void runJourney(const QJsonObject& journey, int errorsBefore)
{
    const QJsonArray steps = journey["steps"].toArray();
    constexpr qsizetype kSteps = 25;
    if (steps.size() > kSteps) record("fail", u"only the first %1 of %2 steps were run"_s.arg(kSteps).arg(steps.size()));
    QStringList hideNames;
    if (const QJsonValue rawExpect = journey["expect"]; rawExpect.isObject()) {
        const QJsonValue rawHide = rawExpect.toObject()["mustHide"];
        if (rawHide.isString() && !rawHide.toString().isEmpty()) hideNames << nameOf(rawHide.toString());
        else if (rawHide.isArray())
            for (const QJsonValue one : rawHide.toArray())
                if (one.isString() && !one.toString().isEmpty()) hideNames << nameOf(one.toString());
    }
    QSet<QString> seenNames;
    const auto sampleHide = [&] {
        if (hideNames.isEmpty()) return;
        const QStringList matched = ask<QStringList>([hideNames] {
            QStringList found;
            for (const QString& name : hideNames)
                if (w::named(name)) found << name;
            return found;
        });
        for (const QString& name : matched) seenNames.insert(name);
    };
    sampleHide();
    Focus at = focusNow({});
    for (qsizetype i = 0; i < qMin(steps.size(), kSteps); ++i) {
        const QJsonObject step = steps[i].toObject();
        const QString text = stepText(step), what = step["action"].toString(), selector = step["selector"].toString();
        record("doing", text);
        if (what != u"wait" && what != u"screenshot") record("did", text);
        if (const QString why = runStep(step); !why.isEmpty()) record("fail", why);
        const Focus now = focusNow(selector);
        record("step", u"%1%2 -> %3%4"_s.arg(text, at.name == now.name ? QString{} : u" in "_s + at.name, now.name,
                                             now.holds.isNull() ? QString{} : u", %1 holds %2"_s.arg(selector.isEmpty() ? now.name : selector, quoted(now.holds.left(80)))));
        at = now;
        sampleHide();
    }
    record("doing", u"looking at the result"_s);
    QThread::msleep(250);
    judge(expectOf(journey["expect"]), errorsBefore, seenNames);
    shoot(u"drive-"_s + fileName(journey["id"].toString(u"journey"_s)) + u".png"_s);
}

/// With no journeys to run: every button that can be clicked is, then a few keys are pressed.
void probe()
{
    const QStringList buttons = ask<QStringList>([] {
        QStringList found;
        const QList<QWidget*> all = w::widgets();
        for (qsizetype i = 0; i < all.size(); ++i)
            if (qobject_cast<QAbstractButton*>(all[i])) found << QString::number(reinterpret_cast<quintptr>(all[i]));
        return found;
    });
    for (const QString& id : buttons.mid(0, 20)) {
        record("doing", u"clicking the buttons"_s);
        clickTarget([id]() -> Target {   // found again by address among those that are still there
            for (QWidget* it : w::widgets())
                if (QString::number(reinterpret_cast<quintptr>(it)) == id) return {it, w::clickPoint(it), {}};
            return {{}, {}, u"gone"_s};
        });
    }
    record("doing", u"pressing keys"_s);
    for (const QString& one : {u"Up"_s, u"Right"_s, u"Space"_s, u"1"_s, u"a"_s, u"Return"_s}) key(one, 50);
}

class Driver : public QThread
{
    void run() override
    {
        try {
            for (int waited = 0; !ask<bool>([] { return !openWindows().isEmpty(); }); waited += 50) {
                if (waited >= 10'000) { record("nowindow"); return leave(); }
                QThread::msleep(50);
            }
            QThread::msleep(300);
            record("window", ask<QString>([] { const QWidget* top = front(); return u"\"%1\", %2x%3"_s.arg(top->windowTitle()).arg(top->width()).arg(top->height()); }));
            const QString textBefore = ask<QString>([] { return everything(); });
            QFile file{qEnvironmentVariable("S0Q_JOURNEYS")};
            const QJsonArray journeys = file.open(QIODevice::ReadOnly) ? QJsonDocument::fromJson(file.readAll()).array() : QJsonArray{};
            int errorsBefore = 0;   // counted from before the window opened: an error of the start is the first journey's too
            for (const QJsonValue journey : journeys) {
                record("journey");
                runJourney(journey.toObject(), errorsBefore);
                record("done");
                errorsBefore = errors;
            }
            if (journeys.isEmpty()) probe();
            record("changed", ask<QString>([] { return everything(); }) == textBefore ? u"false"_s : u"true"_s);
            shoot(u"drive.png"_s);
            record("end");
        } catch (const Silent&) {
            record("silent");
            std::_Exit(0);
        }
        leave();
    }

    /// Close the program as a person does; it is ended when it does not go.
    static void leave()
    {
        post([] { for (int i = 0; i < 20 && QApplication::activeModalWidget(); ++i) QApplication::activeModalWidget()->close(); });
        QThread::msleep(200);
        post([] { QApplication::closeAllWindows(); QCoreApplication::quit(); });
        QThread::msleep(5000);
        record("stays");
        std::_Exit(0);
    }
};

}  // namespace

class WindowDrivePlugin : public QGenericPlugin
{
    Q_OBJECT
    Q_PLUGIN_METADATA(IID QGenericPluginFactoryInterface_iid FILE "drive.json")
public:
    QObject* create(const QString&, const QString&) override
    {
        record("loaded");
        before = qInstallMessageHandler(onMessage);
        auto* driver = new Driver;   // lives as long as the program
        driver->start();
        return new QObject;
    }
};

#include "drive.moc"
)CPP";

}  // namespace sub0squad

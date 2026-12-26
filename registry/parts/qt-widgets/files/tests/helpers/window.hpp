#pragma once
// Drives the project's windows in a test as a person does: every widget is found by its objectName among the windows that are open, clicks and keys go through
// the window system to what is there (nothing hidden, disabled, covered or behind a modal dialog can be clicked), and text is what the widget shows. A step
// that cannot be done throws, saying why and which widgets there are. Nothing needs a display.
#include <QtTest/QTest>
#include <QtWidgets/QtWidgets>

#include <algorithm>
#include <ostream>
#include <stdexcept>
#include <string>

/// CHECK_EQ prints a QString as its text.
inline std::ostream& operator<<(std::ostream& out, const QString& text) { return out << text.toStdString(); }

namespace window {

namespace detail {   // what the functions below use; a test calls those

/// Every widget of every open window, a window before its children.
inline QList<QWidget*> widgets()
{
    QList<QWidget*> found;
    for (QWidget* top : QApplication::topLevelWidgets()) {
        if (top->parentWidget()) continue;   // a dialog of another window comes with it
        found << top << top->findChildren<QWidget*>();
    }
    return found;
}

inline bool visible(const QWidget* w) { return w && w->isVisible() && !w->size().isEmpty(); }

/// The widget called `name`, a visible one before a hidden one; nullptr when there is none.
inline QWidget* named(const QString& name)
{
    QWidget* hidden = nullptr;
    for (QWidget* w : widgets()) {
        if (w->objectName() != name) continue;
        if (visible(w)) return w;
        if (!hidden) hidden = w;
    }
    return hidden;
}

/// A label as it is shown: `&Open` is "Open", `R && D` is "R & D".
inline QString shownLabel(const QString& label)
{
    QString out;
    for (qsizetype i = 0; i < label.size(); ++i)
        if (label[i] != u'&' || (++i < label.size())) out += label[i];
    return out;
}

/// What `w` itself shows as text; null for a widget that shows none of its own.
inline QString ownText(const QWidget* w)
{
    if (const auto* label = qobject_cast<const QLabel*>(w)) {
        if (!Qt::mightBeRichText(label->text()) || label->textFormat() == Qt::PlainText) return label->buddy() ? shownLabel(label->text()) : label->text();
        return QTextDocumentFragment::fromHtml(label->text()).toPlainText();
    }
    if (const auto* line = qobject_cast<const QLineEdit*>(w)) return line->displayText();
    if (const auto* edit = qobject_cast<const QTextEdit*>(w)) return edit->toPlainText();
    if (const auto* edit = qobject_cast<const QPlainTextEdit*>(w)) return edit->toPlainText();
    if (const auto* button = qobject_cast<const QAbstractButton*>(w)) return shownLabel(button->text());
    if (const auto* combo = qobject_cast<const QComboBox*>(w)) return combo->currentText();
    if (const auto* spin = qobject_cast<const QAbstractSpinBox*>(w)) return spin->text();
    if (const auto* progress = qobject_cast<const QProgressBar*>(w)) return progress->text();
    if (const auto* status = qobject_cast<const QStatusBar*>(w); status && !status->currentMessage().isEmpty()) return status->currentMessage();
    if (const auto* group = qobject_cast<const QGroupBox*>(w)) return shownLabel(group->title());
    if (const auto* lcd = qobject_cast<const QLCDNumber*>(w)) return QLocale::c().toString(lcd->value(), 'g', 12);
    if (const auto* tabs = qobject_cast<const QTabBar*>(w)) {
        QStringList labels;
        for (int i = 0; i < tabs->count(); ++i) labels << shownLabel(tabs->tabText(i));
        return labels.join(u'\n');
    }
    if (const auto* view = qobject_cast<const QAbstractItemView*>(w); view && view->model()) {
        QStringList rows;
        for (int row = 0; row < view->model()->rowCount(view->rootIndex()); ++row) {
            QStringList cells;
            for (int column = 0; column < view->model()->columnCount(view->rootIndex()); ++column)
                cells << view->model()->index(row, column, view->rootIndex()).data().toString();
            rows << cells.join(u'\t');
        }
        return rows.join(u'\n');
    }
    if (qobject_cast<const QMenuBar*>(w) || qobject_cast<const QMenu*>(w)) {
        QStringList labels;
        for (const QAction* action : w->actions())
            if (action->isVisible() && !action->isSeparator()) labels << shownLabel(action->text());
        return labels.join(u'\n');
    }
    return {};
}

/// What `w` shows: its own text, else that of the visible widgets in it, one a line.
inline QString textOf(const QWidget* w)
{
    if (const QString own = ownText(w); !own.isNull()) return own;
    QStringList parts;
    for (const QObject* child : w->children())
        if (const auto* inner = qobject_cast<const QWidget*>(child); inner && !inner->isWindow() && visible(inner))
            if (const QString text = textOf(inner); !text.isEmpty()) parts << text;
    return parts.join(u'\n');
}

/// Why a click at `at` of `w` would not reach it; empty when it would. A widget scrolled out of sight is brought into view first.
inline QString unreachable(QWidget* w, const QPoint& at)
{
    if (!visible(w)) return QStringLiteral("is hidden");
    if (!w->isEnabled()) return QStringLiteral("is disabled");
    if (const QWidget* modal = QApplication::activeModalWidget(); modal && modal != w->window() && !modal->isAncestorOf(w))
        return QStringLiteral("is behind the modal dialog \"%1\"").arg(modal->windowTitle());
    for (QWidget* parent = w->parentWidget(); parent; parent = parent->parentWidget())
        if (auto* area = qobject_cast<QScrollArea*>(parent)) area->ensureWidgetVisible(w);
    QWidget* top = w->window();
    const QPoint inTop = w->mapTo(top, at);
    if (!top->rect().contains(inTop)) return QStringLiteral("is outside its window");
    const QWidget* hit = top->childAt(inTop);
    if (!hit) hit = top;
    if (hit != w && !w->isAncestorOf(hit)) return QStringLiteral("is covered by %1 %2").arg(QString::fromLatin1(hit->metaObject()->className()), hit->objectName());
    return {};
}

/// What a window manager does and nothing does without a display: when the window that had the focus is gone, another open one gets it.
inline void refocus()
{
    if (QGuiApplication::focusWindow()) return;
    QWidget* next = QApplication::activeModalWidget();
    for (QWidget* top : QApplication::topLevelWidgets())
        if (!next && visible(top)) next = top;
    if (next) next->activateWindow();
}

/// Click the left button at `at` of `w`, through its window, which a click makes the active one.
inline void clickAt(QWidget* w, const QPoint& at)
{
    if (QWindow* top = w->window()->windowHandle(); top != QGuiApplication::focusWindow() && w->window()->windowType() != Qt::Popup) top->requestActivate();
    QTest::mouseClick(w->window()->windowHandle(), Qt::LeftButton, {}, w->mapTo(w->window(), at));
}

/// Where on `w` a click acts: the middle, and for a check box or a radio button its label's start, where the button takes it.
inline QPoint clickPoint(const QWidget* w)
{
    if (qobject_cast<const QCheckBox*>(w) || qobject_cast<const QRadioButton*>(w)) return {qMin(8, w->width() / 2), w->height() / 2};
    return w->rect().center();
}

/// One key of `keys`, a key name ("7", "+", "Return", "Escape", "Left") or a chord ("Ctrl+C"): the key and what it holds down; the key is
/// Qt::Key_unknown when there is no such key. Enter, Esc and ArrowLeft are taken as names of the same keys.
inline QKeyCombination keyOf(QString keys)
{
    static const QMap<QString, QString> kAlso{{"Enter", "Return"}, {"ArrowLeft", "Left"}, {"ArrowRight", "Right"}, {"ArrowUp", "Up"}, {"ArrowDown", "Down"},
                                              {"Delete", "Del"}, {"Escape", "Esc"}, {" ", "Space"}, {"PageUp", "PgUp"}, {"PageDown", "PgDown"}};
    if (keys.size() == 1 && keys != u" ") return keys[0].isLetter() && keys[0].isUpper() ? QKeyCombination{Qt::ShiftModifier, Qt::Key(keys[0].unicode())} : QKeyCombination{Qt::Key(keys[0].toUpper().unicode())};
    keys.replace(QStringLiteral("Control+"), QStringLiteral("Ctrl+"));
    const qsizetype last = keys.lastIndexOf(u'+', -2) + 1;
    keys = keys.left(last) + kAlso.value(keys.mid(last), keys.mid(last));
    const QKeySequence sequence = QKeySequence::fromString(keys, QKeySequence::PortableText);
    return sequence.count() == 1 ? sequence[0] : QKeyCombination{Qt::Key_unknown};
}

/// Send one key to the window that has the focus, which gives it to its focused widget. False when no window has it.
inline bool sendKey(QTest::KeyAction action, QKeyCombination key, const QString& text)
{
    QWindow* focused = QGuiApplication::focusWindow();
    if (!focused) return false;
    QTest::sendKeyEvent(action, focused, key.key(), text, key.keyboardModifiers());
    return true;
}

/// The text a key types: the character itself, nothing for a chord or a named key.
inline QString typedBy(const QString& keys)
{
    if (keys.size() == 1) return keys;
    if (keys == u"Space") return QStringLiteral(" ");
    if (keys == u"Return" || keys == u"Enter") return QStringLiteral("\r");
    return {};
}

inline QString names()
{
    QStringList found;
    for (const QWidget* w : widgets())
        if (!w->objectName().isEmpty() && !w->objectName().startsWith(u"qt_")) found << w->objectName();
    return found.isEmpty() ? QStringLiteral("no widget has a name") : QStringLiteral("the names are ") + found.join(QStringLiteral(", "));
}

[[noreturn]] inline void refuse(const QString& why) { throw std::runtime_error(why.toStdString()); }

inline QWidget* need(const std::string& name)
{
    QWidget* w = named(QString::fromStdString(name));
    if (!w) refuse(QStringLiteral("no widget is named \"%1\" in an open window (setObjectName); %2").arg(QString::fromStdString(name), names()));
    return w;
}

/// Wait until no button is still held down: one pressed by its shortcut acts a moment later, as on the screen.
inline void settle()
{
    (void)QTest::qWaitFor([] { return std::ranges::none_of(widgets(), [](const QWidget* w) { const auto* b = qobject_cast<const QAbstractButton*>(w); return b && b->isDown(); }); }, 500);
    refocus();
}

/// Do `act`, which may open a dialog with exec(): that would keep the test in the dialog's own loop for good, so it is closed and the test fails, told why.
template <class Act>
void guarded(const Act& act)
{
    const int level = QThread::currentThread()->loopLevel();
    bool stuck = false;
    QTimer watch;
    QObject::connect(&watch, &QTimer::timeout, [&] {
        if (QThread::currentThread()->loopLevel() <= level) return;
        stuck = true;
        if (QWidget* open = QApplication::activePopupWidget()) open->close();
        else if (QWidget* dialog = QApplication::activeModalWidget()) dialog->close();
    });
    watch.start(500);
    act();
    settle();
    if (stuck) refuse(QStringLiteral("it opened a dialog or menu with exec(), which does not return while a test waits: open it with open(), show() or popup()"));
}

}  // namespace detail

/// Show `w` as the program does and wait until it is on the screen with the focus.
inline void show(QWidget& w)
{
    w.show();
    w.activateWindow();
    if (!QTest::qWaitForWindowActive(&w)) detail::refuse(QStringLiteral("the window did not open"));
}

/// The widget named `name`, as a `W`: window::find<QPushButton>("save").setEnabled(true).
template <class W = QWidget>
W& find(const std::string& name)
{
    auto* found = qobject_cast<W*>(detail::need(name));
    if (!found) detail::refuse(QStringLiteral("the widget named \"%1\" is no %2").arg(QString::fromStdString(name), QString::fromLatin1(W::staticMetaObject.className())));
    return *found;
}

/// Whether a widget named `name` is there and visible.
inline bool shown(const std::string& name) { return detail::visible(detail::named(QString::fromStdString(name))); }

/// What the widget named `name` shows; a container shows what is in it, one text a line.
inline std::string text(const std::string& name) { return detail::textOf(detail::need(name)).toStdString(); }

/// Click the widget named `name` with the left button.
inline void click(const std::string& name)
{
    QWidget* w = detail::need(name);
    const QPoint at = detail::clickPoint(w);
    if (const QString why = detail::unreachable(w, at); !why.isEmpty()) detail::refuse(QStringLiteral("\"%1\" cannot be clicked: it %2").arg(QString::fromStdString(name), why));
    detail::guarded([&] { detail::clickAt(w, at); });
}

/// Press one key or chord in whatever has the focus: press("7"), press("Return"), press("Escape"), press("Ctrl+C").
inline void press(const std::string& key)
{
    const QString keys = QString::fromStdString(key);
    const QKeyCombination one = detail::keyOf(keys);
    if (one.key() == Qt::Key_unknown) detail::refuse(QStringLiteral("no key is called \"%1\"").arg(keys));
    detail::guarded([&] { if (!detail::sendKey(QTest::Click, one, detail::typedBy(keys))) detail::refuse(QStringLiteral("no window has the focus: window::show it first")); });
}

/// Type `text` a key at a time into whatever has the focus.
inline void type(const std::string& text)
{
    for (const QChar c : QString::fromStdString(text)) press(QString{c}.toStdString());
}

}  // namespace window

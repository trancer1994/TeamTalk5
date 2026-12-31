#include "AACFocusManager.h"
#include "AACKeyboardLanguages.h"
#include "AACKeyButton.h"
#include "AACTextField.h"

#include <QAccessible>
#include <QApplication>
#include <QInputMethod>
#include <QInputMethodEvent>
#include <QKeyEvent>
#include <QMetaMethod>
#include <QStyle>
#include <QTimer>

static QPointer<AACFocusManager> s_manager;

AACFocusManager::AACFocusManager(QObject* parent)
    : QObject(parent)
{
}

void AACFocusManager::setWindow(QWidget* window)
{
    if (m_window)
        return;
    m_window = window;
    s_manager = this;
    qApp->installEventFilter(this);
    connect(qApp, &QApplication::focusChanged, this, [](QWidget*, QWidget* now) {
        if (now) // nothing may keep Qt focus
            QTimer::singleShot(0, now, [now] { now->clearFocus(); });
    });
}

bool AACFocusManager::hasFocus(const QWidget* control)
{
    return s_manager && control && s_manager->current() == control && control->isActiveWindow();
}

// The pop-up or dialog in front, or the main window.
QWidget* AACFocusManager::activeWindow() const
{
    return m_windows.isEmpty() ? m_window.data() : m_windows.last().window.data();
}

void AACFocusManager::windowOpened(QWidget* window)
{
    for (const OpenWindow& open : m_windows)
        if (open.window == window)
            return;
    // Lists without controls look after themselves
    if (controlsIn(window).isEmpty())
        return;
    QWidget* behind = m_screen;
    setControls(window, [window] { return rowsFor(controlsIn(window)); });
    m_windows << OpenWindow{window, behind};
    enterScreen(window);
}

void AACFocusManager::windowClosed(QWidget* window)
{
    for (int i = 0; i < m_windows.size(); ++i) {
        if (m_windows.at(i).window != window)
            continue;
        const bool front = i == m_windows.size() - 1;
        QWidget* behind = m_windows.at(i).screenBehind;
        if (front) {
            if (QWidget* old = current())
                showFocus(old, false);
            m_screen = nullptr;
        } else {
            m_windows[i + 1].screenBehind = behind;
        }
        m_windows.removeAt(i);
        m_layers.remove(window);
        if (front && behind)
            enterScreen(behind);
        return;
    }
}

AACFocusManager::Layer* AACFocusManager::top()
{
    auto it = m_layers.find(m_screen);
    return it == m_layers.end() || it->isEmpty() ? nullptr : &it->last();
}

const AACFocusManager::Layer* AACFocusManager::top() const
{
    return const_cast<AACFocusManager*>(this)->top();
}

QWidget* AACFocusManager::current() const
{
    const Layer* layer = top();
    return layer ? layer->current.data() : nullptr;
}

bool AACFocusManager::usable(const Layer& layer, const QWidget* control)
{
    return control && layer.root && control->isEnabled() && control->isVisibleTo(layer.root);
}

QVector<QWidget*> AACFocusManager::flat(const Layer& layer)
{
    QVector<QWidget*> out;
    for (const auto& row : layer.rows)
        for (const auto& control : row)
            if (usable(layer, control))
                out << control;
    return out;
}

void AACFocusManager::setRows(Layer& layer, const Rows& rows)
{
    layer.rows.clear();
    for (const auto& row : rows) {
        QVector<QPointer<QWidget>> copy;
        for (QWidget* control : row) {
            if (!control)
                continue;
            control->setFocusPolicy(Qt::NoFocus);
            copy << control;
        }
        layer.rows << copy;
    }
}

void AACFocusManager::setControls(QWidget* root, const Rows& rows)
{
    for (auto& layers : m_layers) {
        for (Layer& layer : layers) {
            if (layer.root == root) {
                layer.source = nullptr;
                setRows(layer, rows);
                repair();
                return;
            }
        }
    }
    Layer layer;
    layer.root = root;
    setRows(layer, rows);
    m_layers[root] = {layer};
}

void AACFocusManager::setControls(QWidget* root, std::function<Rows()> source)
{
    setControls(root, source());
    for (auto& layers : m_layers)
        for (Layer& layer : layers)
            if (layer.root == root)
                layer.source = source;
}

AACFocusManager::Rows AACFocusManager::rowsFor(const QList<QWidget*>& controls)
{
    Rows rows;
    QRect last;
    for (QWidget* control : controls) {
        if (!control)
            continue;
        const QRect place(control->mapToGlobal(QPoint()), control->size());
        // The next one is on the left in languages read from right to left
        const bool after = control->isRightToLeft() ? place.right() <= last.left() : place.left() >= last.right();
        const bool beside = !rows.isEmpty() && after
            && place.center().y() >= last.top() && place.center().y() <= last.bottom();
        const QWidget* row = rowAround(control);
        const QWidget* lastRow = rows.isEmpty() ? nullptr : rowAround(rows.last().last());
        if (row || lastRow ? row != lastRow : !beside)
            rows.append(QVector<QWidget*>());
        rows.last() << control;
        last = place;
    }
    return rows;
}

QList<QWidget*> AACFocusManager::controlsIn(QWidget* root)
{
    QList<QWidget*> controls;
    for (QObject* child : root->children()) {
        auto* widget = qobject_cast<QWidget*>(child);
        if (!widget || widget->isWindow())
            continue;
        if (qobject_cast<AACKeyButton*>(widget) || widget->inherits("AACComboBox")
            || widget->inherits("AACSlider") || widget->inherits("AACMessageLog") || textBox(widget))
            controls << widget;
        else
            controls += controlsIn(widget);
    }
    return controls;
}

// Asks a changing screen for its controls again.
void AACFocusManager::refresh()
{
    Layer* layer = top();
    if (layer && layer->source)
        setRows(*layer, layer->source());
}

// Waits a moment, so new controls are on the screen and old ones have gone.
void AACFocusManager::controlsChanged()
{
    QTimer::singleShot(0, this, &AACFocusManager::repair);
}

void AACFocusManager::enterScreen(QWidget* screen)
{
    // A pop-up or dialog keeps focus. This screen gets it when that closes.
    if (!m_windows.isEmpty() && m_windows.last().window != screen) {
        m_windows.first().screenBehind = screen;
        return;
    }
    if (m_screen != screen)
        finishWriting();
    if (QWidget* old = current())
        showFocus(old, false);
    m_screen = screen;
    refresh();
    if (Layer* layer = top()) {
        if (!usable(*layer, layer->current))
            repair();
        else
            moveTo(layer->current);
    }
}

void AACFocusManager::startAt(QWidget* screen, QWidget* control)
{
    auto it = m_layers.find(screen);
    if (screen == m_screen || it == m_layers.end() || it->size() != 1) // already there, or in a panel
        return;
    const int index = int(flat(it->last()).indexOf(control));
    if (index < 0)
        return;
    it->last().current = control;
    it->last().index = index;
}

void AACFocusManager::forgetScreen(QWidget* screen)
{
    auto it = m_layers.find(screen);
    if (it == m_layers.end())
        return;
    while (it->size() > 1) {
        if (it->last().current)
            showFocus(it->last().current, false);
        if (it->last().root)
            it->last().root->hide();
        it->removeLast();
    }
    if (it->last().current)
        showFocus(it->last().current, false);
    it->last().current = nullptr;
    it->last().index = 0;
}

void AACFocusManager::openPanel(QWidget* panel, const Rows& rows)
{
    if (!top() || top()->root == panel)
        return;
    Layer layer;
    layer.root = panel;
    setRows(layer, rows);
    panel->show();
    finishWriting();
    if (QWidget* old = current()) // only one control is ever lit
        showFocus(old, false);
    m_layers[m_screen] << layer;
    repair();
}

void AACFocusManager::closePanel()
{
    if (!isPanelOpen())
        return;
    auto& layers = m_layers[m_screen];
    if (layers.last().current)
        showFocus(layers.last().current, false);
    if (layers.last().root)
        layers.last().root->hide();
    layers.removeLast();
    enterScreen(m_screen);
}

bool AACFocusManager::isPanelOpen() const
{
    return m_layers.value(m_screen).size() > 1;
}

// If the current control has gone, take the one now in its place, or the nearest.
void AACFocusManager::repair()
{
    refresh();
    Layer* layer = top();
    if (!layer)
        return;
    const auto controls = flat(*layer);
    if (layer->current && controls.contains(layer->current)) {
        layer->index = int(controls.indexOf(layer->current));
        return;
    }
    if (layer->current) // hidden for now, and must not still be lit when it comes back
        showFocus(layer->current, false);
    layer->current = nullptr;
    if (!controls.isEmpty())
        moveTo(controls.at(qBound(0, layer->index, int(controls.size()) - 1)));
}

void AACFocusManager::focusOn(QWidget* control)
{
    refresh();
    Layer* layer = top();
    if (layer && flat(*layer).contains(control))
        moveTo(control);
}

bool AACFocusManager::canFocus(QWidget* control)
{
    refresh();
    const Layer* layer = top();
    return layer && flat(*layer).contains(control);
}

void AACFocusManager::moveTo(QWidget* control)
{
    Layer* layer = top();
    if (!layer || !control)
        return;
    if (m_holding && m_holding != control)
        stopHolding("cancelHold");
    AACTextField* writeTo = textBox(control);
    if (!writeTo && textTarget)
        writeTo = textTarget();
    if (layer->current != control || m_writingTo != writeTo)
        finishWriting();
    m_writingTo = writeTo;
    QWidget* old = layer->current;
    layer->current = control;
    layer->index = int(flat(*layer).indexOf(control));
    if (old && old != control)
        showFocus(old, false);
    showFocus(control, true);
    if (QWidget* window = activeWindow()) {
        window->setAttribute(Qt::WA_InputMethodEnabled, writeTo != nullptr);
        QGuiApplication::inputMethod()->update(Qt::ImQueryInput);
    }
    sayWhereWeAre();
    emit focusChanged(control);
    // Controls can have their own focused() signal. It now means AAC focus.
    if (control->metaObject()->indexOfSignal("focused()") >= 0)
        QMetaObject::invokeMethod(control, "focused", Qt::DirectConnection);
    tellScreenReader();
}

void AACFocusManager::tellScreenReader()
{
    QWidget* control = current();
    if (!control || !activeWindow() || !activeWindow()->isActiveWindow())
        return;
    QAccessibleEvent event(control, QAccessible::Focus);
    QAccessible::updateAccessibility(&event);
}

void AACFocusManager::sayWhereWeAre()
{
    if (current() && activeWindow() && activeWindow()->isActiveWindow())
        emit controlReached(current());
}

bool AACFocusManager::canAnnounce() const
{
    return activeWindow() && activeWindow()->isActiveWindow();
}

void AACFocusManager::announce(const QString& message)
{
    if (message.isEmpty() || !canAnnounce())
        return;
    QAccessibleAnnouncementEvent event(activeWindow(), message);
    QAccessible::updateAccessibility(&event);
}

// What one character is called, without saying whether it is a capital
static QString characterName(QChar c)
{
    // Screen readers can stay silent when given one of these on its own.
    static const QHash<QChar, QString> names{
        {'\n', /*: The start of a new line */ AACFocusManager::tr("new line")},
        {' ', /*: The space between words */ AACFocusManager::tr("space")},
        {'.', /*: The sign . */ AACFocusManager::tr("full stop")},
        {',', /*: The sign , */ AACFocusManager::tr("comma")},
        {'?', /*: The sign ? */ AACFocusManager::tr("question mark")},
        {'!', /*: The sign ! */ AACFocusManager::tr("exclamation mark")},
        {'\'', /*: The sign ' */ AACFocusManager::tr("apostrophe")},
        {'"', /*: The sign " */ AACFocusManager::tr("quote")},
        {':', /*: The sign : */ AACFocusManager::tr("colon")},
        {';', /*: The sign ; */ AACFocusManager::tr("semicolon")},
        {'-', /*: The sign - */ AACFocusManager::tr("dash")},
        {'_', /*: The sign _ */ AACFocusManager::tr("underscore")},
        {'/', /*: The sign / */ AACFocusManager::tr("slash")},
        {'\\', /*: The sign \ */ AACFocusManager::tr("backslash")},
        {'(', /*: The sign ( */ AACFocusManager::tr("left bracket")},
        {')', /*: The sign ) */ AACFocusManager::tr("right bracket")},
        {'[', /*: The sign [ */ AACFocusManager::tr("left square bracket")},
        {']', /*: The sign ] */ AACFocusManager::tr("right square bracket")},
        {'{', /*: The sign { */ AACFocusManager::tr("left brace")},
        {'}', /*: The sign } */ AACFocusManager::tr("right brace")},
        {'<', /*: The sign < */ AACFocusManager::tr("less than")},
        {'>', /*: The sign > */ AACFocusManager::tr("greater than")},
        {'@', /*: The sign @ */ AACFocusManager::tr("at")},
        {'#', /*: The sign # */ AACFocusManager::tr("hash")},
        {'*', /*: The sign * */ AACFocusManager::tr("star")},
        {'&', /*: The sign & */ AACFocusManager::tr("and")},
        {'+', /*: The sign + */ AACFocusManager::tr("plus")},
        {'=', /*: The sign = */ AACFocusManager::tr("equals")},
        {'%', /*: The sign % */ AACFocusManager::tr("percent")},
        {'|', /*: The sign | */ AACFocusManager::tr("bar")},
        {'~', /*: The sign ~ */ AACFocusManager::tr("tilde")},
        {'^', /*: The sign ^ */ AACFocusManager::tr("caret")},
        {'`', /*: The sign ` */ AACFocusManager::tr("grave")},
        {u'…', /*: The sign … */ AACFocusManager::tr("dot dot dot")},
        {u'•', /*: The sign • */ AACFocusManager::tr("bullet")},
        {u'·', /*: The sign · */ AACFocusManager::tr("middle dot")},
        {u'¡', /*: The sign ¡ */ AACFocusManager::tr("upside down exclamation mark")},
        {u'¿', /*: The sign ¿ */ AACFocusManager::tr("upside down question mark")},
        {u'“', /*: The sign “ */ AACFocusManager::tr("left double quote")},
        {u'”', /*: The sign ” */ AACFocusManager::tr("right double quote")},
        {u'„', /*: The sign „ */ AACFocusManager::tr("low double quote")},
        {u'‟', /*: The sign ‟ */ AACFocusManager::tr("reversed double quote")},
        {u'‘', /*: The sign ‘ */ AACFocusManager::tr("left single quote")},
        {u'’', /*: The sign ’ */ AACFocusManager::tr("right single quote")},
        {u'‚', /*: The sign ‚ */ AACFocusManager::tr("low single quote")},
        {u'‛', /*: The sign ‛ */ AACFocusManager::tr("reversed single quote")},
        {u'–', /*: The sign – */ AACFocusManager::tr("short dash")},
        {u'—', /*: The sign — */ AACFocusManager::tr("long dash")},
        {u'‑', /*: A hyphen that keeps a word on one line */ AACFocusManager::tr("non-breaking hyphen")},
        {u'¸', /*: The sign ¸ */ AACFocusManager::tr("cedilla")},
        {u'〔', /*: The sign 〔 */ AACFocusManager::tr("left shell bracket")},
        {u'〕', /*: The sign 〕 */ AACFocusManager::tr("right shell bracket")},
        {u'【', /*: The sign 【 */ AACFocusManager::tr("left black bracket")},
        {u'】', /*: The sign 】 */ AACFocusManager::tr("right black bracket")},
        {u'『', /*: The sign 『 */ AACFocusManager::tr("left corner bracket")},
        {u'』', /*: The sign 』 */ AACFocusManager::tr("right corner bracket")},
        {u'（', /*: The sign （ */ AACFocusManager::tr("left wide bracket")},
        {u'）', /*: The sign ） */ AACFocusManager::tr("right wide bracket")},
        {u'⁄', /*: The sign ⁄ */ AACFocusManager::tr("fraction slash")},
        {u'∕', /*: The sign ∕ */ AACFocusManager::tr("division slash")},
        {u'ː', /*: The sign ː */ AACFocusManager::tr("long vowel mark")},
        {u'꞉', /*: The sign ꞉ */ AACFocusManager::tr("letter colon")},
        {QChar(0x037E), /*: The Greek question mark, which looks like ; */ AACFocusManager::tr("Greek question mark")}};
    // Voices can say nothing, or only "e", for these
    static const QHash<QChar, QString> letters{
        {u'æ', /*: The letter æ */ AACFocusManager::tr("a e joined")},
        {u'œ', /*: The letter œ */ AACFocusManager::tr("o e joined")},
        {u'ß', /*: The letter ß */ AACFocusManager::tr("sharp s")},
        {u'ð', /*: The letter ð */ AACFocusManager::tr("eth")},
        {u'þ', /*: The letter þ */ AACFocusManager::tr("thorn")},
        {u'ø', /*: The letter ø */ AACFocusManager::tr("o with stroke")},
        {u'đ', /*: The letter đ */ AACFocusManager::tr("d with stroke")},
        {u'ħ', /*: The letter ħ */ AACFocusManager::tr("h with stroke")},
        {u'ł', /*: The letter ł */ AACFocusManager::tr("l with stroke")},
        {u'ŧ', /*: The letter ŧ */ AACFocusManager::tr("t with stroke")},
        {u'ƀ', /*: The letter ƀ */ AACFocusManager::tr("b with stroke")},
        {u'ı', /*: The letter ı */ AACFocusManager::tr("i without a dot")},
        {u'ŀ', /*: The letter ŀ */ AACFocusManager::tr("l middle dot")},
        {u'ŋ', /*: The letter ŋ */ AACFocusManager::tr("eng")},
        {u'ĸ', /*: The letter ĸ */ AACFocusManager::tr("kra")},
        {u'ƒ', /*: The letter ƒ */ AACFocusManager::tr("f with hook")},
        {u'ɓ', /*: The letter ɓ */ AACFocusManager::tr("b with hook")},
        {u'ɗ', /*: The letter ɗ */ AACFocusManager::tr("d with hook")},
        {u'ƥ', /*: The letter ƥ */ AACFocusManager::tr("p with hook")},
        {u'ɱ', /*: The letter ɱ */ AACFocusManager::tr("m with hook")},
        {u'β', /*: The letter β */ AACFocusManager::tr("beta")}};
    static const QHash<QChar, QString> marks{
        {QChar(0x0300), /*: The accent on à */ AACFocusManager::tr("grave")},
        {QChar(0x0301), /*: The accent on á */ AACFocusManager::tr("acute")},
        {QChar(0x0302), /*: The accent on â */ AACFocusManager::tr("circumflex")},
        {QChar(0x0303), /*: The accent on ã */ AACFocusManager::tr("tilde")},
        {QChar(0x0304), /*: The accent on ā */ AACFocusManager::tr("macron")},
        {QChar(0x0306), /*: The accent on ă */ AACFocusManager::tr("breve")},
        {QChar(0x0307), /*: The accent on ȧ */ AACFocusManager::tr("dot above")},
        {QChar(0x0308), /*: The accent on ä */ AACFocusManager::tr("umlaut")},
        {QChar(0x0309), /*: The accent on ả */ AACFocusManager::tr("hook above")},
        {QChar(0x030A), /*: The accent on å */ AACFocusManager::tr("ring")},
        {QChar(0x030B), /*: The accent on ő */ AACFocusManager::tr("double acute")},
        {QChar(0x030C), /*: The accent on ǎ */ AACFocusManager::tr("caron")},
        {QChar(0x0323), /*: The accent on ạ */ AACFocusManager::tr("dot below")},
        {QChar(0x0326), /*: The accent on ș */ AACFocusManager::tr("comma below")},
        {QChar(0x0327), /*: The accent on ç */ AACFocusManager::tr("cedilla")},
        {QChar(0x0328), /*: The accent on ą */ AACFocusManager::tr("ogonek")}};
    const QString named = AACKeyboardLanguages::spokenName(c);
    if (!named.isEmpty())
        return named;
    if (names.contains(c))
        return names.value(c);
    if (letters.contains(c.toLower()))
        return letters.value(c.toLower());
    const QString parts = c.decomposition(); // é is e and an acute accent
    if (c.isLetter() && parts.size() == 2 && marks.contains(parts.at(1)))
        // ấ is also taken apart, and ά is said as "alpha acute"
        //: A letter and its accent, such as "e acute"
        return AACFocusManager::tr("%1 %2").arg(
            parts.at(0).unicode() < 128 ? QString(parts.at(0)) : characterName(parts.at(0).toLower()),
            marks.value(parts.at(1)));
    return QString(c);
}

QString AACFocusManager::spokenText(const QString& text)
{
    if (text.size() != 1)
        return text;
    const QString name = characterName(text.at(0));
    //: Short for "capital", said before a letter
    return text.at(0).isUpper() ? tr("cap %1").arg(name) : name;
}

// Whether it is a capital has to be clear in a password
QString AACFocusManager::spokenCharacter(const QString& text)
{
    //: Said when a password is spelled out. %1 is a letter.
    return text.size() == 1 && text.at(0).isUpper() ? tr("capital %1").arg(characterName(text.at(0))) : spokenText(text);
}

void AACFocusManager::announceTyped(const QString& text) { announce(spokenText(text)); }

void AACFocusManager::announceDeleted(const QString& text)
{
    announce(text.isEmpty() ? tr("nothing to delete") : /*: %1 is the letters or words that are gone */ tr("%1 deleted").arg(spokenText(text)));
}

// Style sheets can use [aacFocus="true"]. Controls that draw their own highlight do that too.
void AACFocusManager::showFocus(QWidget* control, bool on)
{
    control->setProperty("aacFocus", on);
    control->style()->unpolish(control);
    control->style()->polish(control);
    if (control->metaObject()->indexOfMethod("setHighlighted(bool)") >= 0)
        QMetaObject::invokeMethod(control, "setHighlighted", Qt::DirectConnection, Q_ARG(bool, on));
    control->update();
}

AACTextField* AACFocusManager::textBox(QWidget* control)
{
    return qobject_cast<AACTextField*>(control);
}

// Gives a key to the control that has AAC focus, if it is one that control uses.
bool AACFocusManager::passToControl(QKeyEvent* event)
{
    QWidget* control = current();
    if (!control || !control->isEnabled())
        return false;
    if (AACTextField* box = textBox(control))
        return box->takeKey(event);

    const int key = event->key();
    const bool arrow = key == Qt::Key_Left || key == Qt::Key_Right || key == Qt::Key_Up || key == Qt::Key_Down;
    // The message log is one stop. These keys move through its messages.
    const bool inLog = control->inherits("AACMessageLog")
        && (key == Qt::Key_Up || key == Qt::Key_Down || key == Qt::Key_Home || key == Qt::Key_End);
    const bool changesValue = arrow
        && (control->inherits("AACSlider") || control->inherits("AACComboBox"));
    if (event->modifiers() || !(inLog || changesValue))
        return false;

    QKeyEvent copy(event->type(), key, event->modifiers(), event->text(), event->isAutoRepeat());
    m_passing = true;
    QCoreApplication::sendEvent(control, &copy);
    m_passing = false;
    return true;
}

// Dictation, on-screen keyboards and languages that build letters from several keys.
bool AACFocusManager::passTextInput(QEvent* event)
{
    AACTextField* box = current() ? m_writingTo.data() : nullptr;
    if (!box || !box->isEnabled())
        return false;
    if (event->type() == QEvent::InputMethod) {
        auto* writing = static_cast<QInputMethodEvent*>(event);
        const bool written = !writing->commitString().isEmpty();
        box->takeWriting(writing);
        if (written)
            emit textWritten();
        return true;
    }
    auto* asked = static_cast<QInputMethodQueryEvent*>(event);
    for (uint bit = 1; bit; bit <<= 1)
        if (asked->queries() & bit)
            asked->setValue(Qt::InputMethodQuery(bit), box->answerWriting(Qt::InputMethodQuery(bit)));
    // The box is on a screen that is not open, so the choices of letters go beside the key instead
    if (box != current() && (asked->queries() & Qt::ImCursorRectangle))
        asked->setValue(Qt::ImCursorRectangle,
                        QRect(current()->mapTo(activeWindow(), QPoint()), current()->size()));
    asked->accept();
    return true;
}

// Letters still being built belong to the text box being left, not to the next one.
void AACFocusManager::finishWriting()
{
    if (m_writingTo)
        QGuiApplication::inputMethod()->commit();
}

bool AACFocusManager::isAtLast()
{
    refresh();
    const Layer* layer = top();
    const auto controls = layer ? flat(*layer) : QList<QWidget*>();
    return controls.isEmpty() || controls.last() == layer->current;
}

void AACFocusManager::moveBy(int step)
{
    refresh();
    Layer* layer = top();
    if (!layer)
        return;
    const auto controls = flat(*layer);
    if (controls.isEmpty())
        return;
    const int count = int(controls.size());
    const int target = int(controls.indexOf(layer->current)) + step;
    if (target < 0 || target >= count)
        emit wrapped();
    moveTo(controls.at((target + count) % count));
}

bool AACFocusManager::position(const Layer& layer, int& row, int& column)
{
    for (row = 0; row < layer.rows.size(); ++row) {
        column = int(layer.rows.at(row).indexOf(layer.current));
        if (column >= 0)
            return true;
    }
    return false;
}

// The list a control is in, or nothing.
QWidget* AACFocusManager::listAround(QWidget* control)
{
    for (QWidget* w = control; w && !w->isWindow(); w = w->parentWidget())
        if (w->property("aacList").toBool())
            return w;
    return nullptr;
}

// The container that makes this control part of one row, or nothing.
QWidget* AACFocusManager::rowAround(QWidget* control)
{
    for (QWidget* w = control; w && !w->isWindow(); w = w->parentWidget())
        if (w->property("aacRow").toBool())
            return w;
    return nullptr;
}

// If "inside" is given, focus stops at its edges.
void AACFocusManager::moveRow(int step, const QWidget* inside)
{
    refresh();
    Layer* layer = top();
    int row = 0, column = 0;
    if (!layer || !position(*layer, row, column))
        return;
    for (row += step; row >= 0 && row < layer->rows.size(); row += step) {
        const auto& controls = layer->rows.at(row);
        for (int c = qMin(column, int(controls.size()) - 1); c >= 0; --c) {
            if (usable(*layer, controls.at(c)) && (!inside || inside->isAncestorOf(controls.at(c)))) {
                moveTo(controls.at(c));
                return;
            }
        }
    }
}

// Left always goes to the control on the left, whichever way the language is read
void AACFocusManager::moveColumn(int step)
{
    refresh();
    Layer* layer = top();
    int row = 0, column = 0;
    if (!layer || !position(*layer, row, column))
        return;
    const auto& controls = layer->rows.at(row);
    if (controls.at(column)->isRightToLeft())
        step = -step;
    for (column += step; column >= 0 && column < controls.size(); column += step) {
        if (usable(*layer, controls.at(column))) {
            moveTo(controls.at(column));
            return;
        }
    }
}

void AACFocusManager::next() { moveBy(1); }
void AACFocusManager::previous() { moveBy(-1); }
void AACFocusManager::up() { moveRow(-1); }
void AACFocusManager::down() { moveRow(1); }
void AACFocusManager::left() { moveColumn(-1); }
void AACFocusManager::right() { moveColumn(1); }

void AACFocusManager::first() { moveToEnd(false, nullptr); }
void AACFocusManager::last() { moveToEnd(true, nullptr); }

void AACFocusManager::moveToEnd(bool last, const QWidget* inside)
{
    refresh();
    const Layer* layer = top();
    if (!layer)
        return;
    // In a list of rows, the first control of a row is what the row is about
    const bool ofRows = inside && inside->property("aacList").toString() == "rows";
    QWidget* target = nullptr;
    for (QWidget* control : flat(*layer)) {
        if (inside && !inside->isAncestorOf(control))
            continue;
        if (ofRows && target && (target->parentWidget() == control->parentWidget()
                                 || (rowAround(control) && rowAround(control) == rowAround(target))))
            continue;
        target = control;
        if (!last)
            break;
    }
    moveTo(target);
}

void AACFocusManager::choose()
{
    QWidget* control = current();
    if (textBox(control) && control->isEnabled())
        emit writingRequested(control);
    else
        press(control);
}

void AACFocusManager::press(QWidget* control)
{
    if (!control || !control->isEnabled())
        return;
    if (control->metaObject()->indexOfMethod("choose()") >= 0)
        QMetaObject::invokeMethod(control, "choose", Qt::DirectConnection);
}

void AACFocusManager::stopHolding(const char* how)
{
    QWidget* button = m_holding;
    m_holding = nullptr;
    if (button)
        QMetaObject::invokeMethod(button, how, Qt::DirectConnection);
}

void AACFocusManager::cancel()
{
    if (isPanelOpen())
        closePanel();
    else
        emit cancelRequested();
}

bool AACFocusManager::eventFilter(QObject* object, QEvent* event)
{
    if (event->type() == QEvent::Show || event->type() == QEvent::Hide) {
        auto* window = qobject_cast<QWidget*>(object);
        if (window && window->isWindow() && window != m_window && !event->spontaneous()) {
            const Qt::WindowType type = window->windowType();
            if (event->type() == QEvent::Hide)
                windowClosed(window);
            else if (type == Qt::Dialog || type == Qt::Popup || type == Qt::Window || type == Qt::Sheet)
                windowOpened(window);
        }
    }
    if (clickHandler && object->isWindowType() && clickHandler(object, event)) // it goes to the window first
        return true;
    if (m_passing) {
        // A key the control does not use must not travel on to the screen and window.
        return event->type() == QEvent::KeyPress && object->isWidgetType() && object != current();
    }
    switch (event->type()) {
    case QEvent::InputMethod:
    case QEvent::InputMethodQuery:
        if (object == activeWindow())
            return passTextInput(event);
        break;
    case QEvent::KeyRelease: {
        auto* key = static_cast<QKeyEvent*>(event);
        if (m_holding && object->isWidgetType() && key->key() == m_holdKey && !key->isAutoRepeat()) {
            m_byKeyboard = true;
            stopHolding("endHold");
            m_byKeyboard = false;
            return true;
        }
        break;
    }
    case QEvent::WindowDeactivate:
        if (object == activeWindow())
            stopHolding("cancelHold"); // the release would go to another window
        break;
    case QEvent::WindowActivate:
        if (object == activeWindow())
            QTimer::singleShot(0, this, [this] {
                if (current()) {
                    tellScreenReader();
                    sayWhereWeAre();
                } else
                    repair(); // the first screen can be set up before its window is shown
            });
        break;
    case QEvent::MouseButtonPress:
        if (auto* control = qobject_cast<QWidget*>(object))
            focusOn(control);
        break;
    case QEvent::EnabledChange:
    case QEvent::Hide:
        if (object == current())
            QTimer::singleShot(0, this, &AACFocusManager::repair);
        break;
    case QEvent::KeyPress:
        if (object == activeWindow())
            return handleKey(static_cast<QKeyEvent*>(event));
        break;
    default:
        break;
    }
    return false;
}

bool AACFocusManager::handleKey(QKeyEvent* event)
{
    if (switchHandler && switchHandler(event))
        return true;
    // Choosing can lead to a text box, and a key that is held a little long must not write there
    if (event->isAutoRepeat() && event->key() == m_chosenKey)
        return true;
    if (!event->isAutoRepeat())
        m_chosenKey = 0;
    if (passToControl(event))
        return true;
    if (m_windows.isEmpty() && textHandler && textHandler(event))
        return true;
    if (event->modifiers() == Qt::ControlModifier && current()
        && (event->key() == Qt::Key_Home || event->key() == Qt::Key_End)) {
        moveToEnd(event->key() == Qt::Key_End, nullptr);
        return true;
    }
    // Leave Windows, screen reader and app shortcuts alone.
    if (event->modifiers() & (Qt::ControlModifier | Qt::AltModifier | Qt::MetaModifier))
        return false;
    if (!current())
        repair();
    if (!current())
        return false;

    const QWidget* list = listAround(current());
    switch (event->key()) {
    case Qt::Key_Tab: next(); return true;
    case Qt::Key_Backtab: previous(); return true;
    case Qt::Key_Up: moveRow(-1, list); return true;
    case Qt::Key_Down: moveRow(1, list); return true;
    case Qt::Key_Left: left(); return true;
    case Qt::Key_Right: right(); return true;
    case Qt::Key_Home: moveToEnd(false, list); return true;
    case Qt::Key_End: moveToEnd(true, list); return true;
    case Qt::Key_Return:
    case Qt::Key_Enter:
    case Qt::Key_Space:
        if (event->isAutoRepeat()) // holding the key must not press again
            return true;
        {
            // Some buttons do something else when held, so wait to see
            bool canHold = false;
            if (current()->metaObject()->indexOfMethod("usesLongPress()") >= 0)
                QMetaObject::invokeMethod(current(), "usesLongPress", Qt::DirectConnection, Q_RETURN_ARG(bool, canHold));
            if (canHold) {
                stopHolding("cancelHold");
                m_holding = current();
                m_holdKey = event->key();
                QMetaObject::invokeMethod(current(), "startHold", Qt::DirectConnection);
            } else {
                m_chosenKey = event->key();
                m_byKeyboard = true;
                choose();
                m_byKeyboard = false;
            }
        }
        return true;
    case Qt::Key_Escape:
        // A pop-up or dialog closes itself.
        if (!m_windows.isEmpty() && !isPanelOpen())
            return false;
        // With nothing here to cancel, the window decides what Escape does.
        if (!isPanelOpen() && !isSignalConnected(QMetaMethod::fromSignal(&AACFocusManager::cancelRequested)))
            return false;
        if (!event->isAutoRepeat())
            cancel();
        return true;
    default:
        return false;
    }
}

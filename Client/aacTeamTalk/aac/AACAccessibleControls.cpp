#include "AACAccessibleControls.h"
#include "AACComboBox.h"
#include "AACFocusManager.h"
#include "AACKeyButton.h"
#include "AACSlider.h"
#include "AACTextField.h"

#include <QAbstractItemView>
#include <QAccessible>
#include <QAccessibleWidget>

namespace {

// AACToggle keeps its state in "aacOn"
bool turnsOnAndOff(const AACKeyButton* button)
{
    return button->property("aacToggle").toBool();
}

bool isOn(const AACKeyButton* button)
{
    return button->property("aacOn").toBool();
}

class ButtonDescription : public QAccessibleWidget
{
public:
    explicit ButtonDescription(AACKeyButton* button)
        : QAccessibleWidget(button, turnsOnAndOff(button) ? QAccessible::CheckBox : QAccessible::Button)
        , m_button(button) {}

    // A button without a name of its own is called what it shows, such as "a" on a letter key
    QString text(QAccessible::Text kind) const override
    {
        QString t = QAccessibleWidget::text(kind);
        if (kind == QAccessible::Name && t.isEmpty()) {
            t = m_button->text();
        }
        return t;
    }

    QAccessible::State state() const override
    {
        QAccessible::State s = QAccessibleWidget::state();
        s.focusable = true;
        s.focused = AACFocusManager::hasFocus(m_button);
        s.checkable = turnsOnAndOff(m_button);
        s.checked = isOn(m_button);
        return s;
    }
    QStringList actionNames() const override { return {turnsOnAndOff(m_button) ? toggleAction() : pressAction()}; }
    void doAction(const QString& name) override
    {
        if (m_button->isEnabled() && (name == pressAction() || name == toggleAction()))
            AACFocusManager::press(m_button);
    }
    QStringList keyBindingsForAction(const QString&) const override { return {}; }

private:
    AACKeyButton* m_button;
};

// The text here is always what the box shows, so a password is only ever dots.
class TextBoxDescription : public QAccessibleWidget, public QAccessibleTextInterface, public QAccessibleEditableTextInterface
{
public:
    explicit TextBoxDescription(AACTextField* box) : QAccessibleWidget(box, QAccessible::EditableText), m_box(box) {}

    void* interface_cast(QAccessible::InterfaceType type) override
    {
        if (type == QAccessible::TextInterface)
            return static_cast<QAccessibleTextInterface*>(this);
        if (type == QAccessible::EditableTextInterface)
            return static_cast<QAccessibleEditableTextInterface*>(this);
        return QAccessibleWidget::interface_cast(type);
    }

    QString text(QAccessible::Text kind) const override
    {
        if (kind == QAccessible::Value)
            return m_box->shownText();
        const QString t = QAccessibleWidget::text(kind);
        return kind == QAccessible::Description && t.isEmpty() ? m_box->hint() : t;
    }
    void setText(QAccessible::Text kind, const QString& text) override
    {
        if (kind == QAccessible::Value)
            replaceText(0, characterCount(), text);
        else
            QAccessibleWidget::setText(kind, text);
    }
    QAccessible::State state() const override
    {
        QAccessible::State s = QAccessibleWidget::state();
        s.focusable = true;
        s.focused = AACFocusManager::hasFocus(m_box);
        s.editable = !m_box->isReadOnly();
        s.readOnly = m_box->isReadOnly();
        s.multiLine = m_box->severalLines();
        s.passwordEdit = m_box->hidesText();
        s.selectableText = true;
        return s;
    }

    // Reading
    int characterCount() const override { return int(m_box->text().size()); }
    QString text(int start, int end) const override { return m_box->shownText().mid(start, end - start); }
    QString textAtOffset(int offset, QAccessible::TextBoundaryType kind, int* start, int* end) const override
    {
        if (kind != QAccessible::LineBoundary)
            return QAccessibleTextInterface::textAtOffset(offset, kind, start, end);
        m_box->lineAt(offset, start, end);
        return text(*start, *end);
    }
    QString textBeforeOffset(int offset, QAccessible::TextBoundaryType kind, int* start, int* end) const override
    {
        if (kind != QAccessible::LineBoundary)
            return QAccessibleTextInterface::textBeforeOffset(offset, kind, start, end);
        m_box->lineAt(offset, start, end);
        if (*start == 0) {
            *start = *end = -1;
            return QString();
        }
        m_box->lineAt(*start - 1, start, end);
        return text(*start, *end);
    }
    QString textAfterOffset(int offset, QAccessible::TextBoundaryType kind, int* start, int* end) const override
    {
        if (kind != QAccessible::LineBoundary)
            return QAccessibleTextInterface::textAfterOffset(offset, kind, start, end);
        m_box->lineAt(offset, start, end);
        if (*end >= characterCount()) {
            *start = *end = -1;
            return QString();
        }
        m_box->lineAt(*end, start, end);
        return text(*start, *end);
    }
    QString attributes(int, int* start, int* end) const override
    {
        *start = 0;
        *end = characterCount();
        return QString();
    }

    // Cursor and selection
    int cursorPosition() const override { return m_box->cursorPosition(); }
    void setCursorPosition(int position) override { m_box->setCursorPosition(position); }
    int selectionCount() const override { return m_box->selectionStart() < 0 ? 0 : 1; }
    void selection(int index, int* start, int* end) const override
    {
        const bool some = index == 0 && selectionCount() == 1;
        *start = some ? m_box->selectionStart() : 0;
        *end = some ? m_box->selectionEnd() : 0;
    }
    void addSelection(int start, int end) override { m_box->setSelection(start, end); }
    void setSelection(int index, int start, int end) override
    {
        if (index == 0)
            m_box->setSelection(start, end);
    }
    void removeSelection(int index) override
    {
        if (index == 0)
            m_box->clearSelection();
    }
    QRect characterRect(int offset) const override
    {
        QRect r = m_box->cursorRect(offset);
        const QRect next = m_box->cursorRect(offset + 1);
        if (next.top() == r.top() && next.left() > r.left())
            r.setRight(next.left() - 1);
        return QRect(m_box->mapToGlobal(r.topLeft()), r.size());
    }
    int offsetAtPoint(const QPoint& point) const override
    {
        const QPoint p = m_box->mapFromGlobal(point);
        return m_box->rect().contains(p) ? m_box->positionAt(p) : -1;
    }
    void scrollToSubstring(int start, int) override { m_box->setCursorPosition(start); }

    // Writing
    void deleteText(int start, int end) override { replaceText(start, end, QString()); }
    void insertText(int offset, const QString& text) override { replaceText(offset, offset, text); }
    void replaceText(int start, int end, const QString& text) override
    {
        if (m_box->isEnabled())
            m_box->replaceText(start, end, text);
    }

private:
    AACTextField* m_box;
};

// The log is one stop, called what its current message says. Choosing it reads another one.
class LogDescription : public QAccessibleWidget
{
public:
    explicit LogDescription(QWidget* log) : QAccessibleWidget(log, QAccessible::Button) {}
    int childCount() const override { return 0; }
    QAccessibleInterface* child(int) const override { return nullptr; }
    QAccessible::State state() const override
    {
        QAccessible::State s = QAccessibleWidget::state();
        s.focusable = true;
        s.focused = AACFocusManager::hasFocus(widget());
        return s;
    }
    QStringList actionNames() const override { return {pressAction()}; }
    void doAction(const QString& name) override
    {
        if (name == pressAction())
            AACFocusManager::press(widget());
    }
};

// Choosing it opens AACChangeValueScreen, the same as with a switch. Increase and decrease do the
// same as the arrow keys.
class SliderDescription : public QAccessibleWidget, public QAccessibleValueInterface
{
public:
    explicit SliderDescription(AACSlider* slider)
        : QAccessibleWidget(slider, QAccessible::Slider), m_slider(slider) {}

    void* interface_cast(QAccessible::InterfaceType type) override
    {
        if (type == QAccessible::ValueInterface)
            return static_cast<QAccessibleValueInterface*>(this);
        return QAccessibleWidget::interface_cast(type);
    }
    QString text(QAccessible::Text kind) const override
    {
        return kind == QAccessible::Value ? m_slider->property("aacValue").toString() : QAccessibleWidget::text(kind);
    }
    QAccessible::State state() const override
    {
        QAccessible::State s = QAccessibleWidget::state();
        s.focusable = true;
        s.focused = AACFocusManager::hasFocus(m_slider);
        return s;
    }

    QVariant currentValue() const override { return m_slider->value(); }
    void setCurrentValue(const QVariant& value) override
    {
        if (m_slider->isEnabled())
            m_slider->setValue(value.toInt());
    }
    QVariant minimumValue() const override { return m_slider->minimum(); }
    QVariant maximumValue() const override { return m_slider->maximum(); }
    QVariant minimumStepSize() const override { return m_slider->singleStep(); }

    QStringList actionNames() const override { return {pressAction(), increaseAction(), decreaseAction()}; }
    void doAction(const QString& name) override
    {
        if (name == pressAction())
            AACFocusManager::press(m_slider);
        else if (m_slider->isEnabled() && name == increaseAction())
            m_slider->triggerAction(QAbstractSlider::SliderSingleStepAdd);
        else if (m_slider->isEnabled() && name == decreaseAction())
            m_slider->triggerAction(QAbstractSlider::SliderSingleStepSub);
    }
    QStringList keyBindingsForAction(const QString&) const override { return {}; }

private:
    AACSlider* m_slider;
};

// Its only child is the list of choices, where a screen reader finds the one that is chosen
class ListDescription : public QAccessibleWidget
{
public:
    explicit ListDescription(AACComboBox* list) : QAccessibleWidget(list, QAccessible::ComboBox), m_list(list) {}

    QString text(QAccessible::Text kind) const override
    {
        return kind == QAccessible::Value ? m_list->currentText() : QAccessibleWidget::text(kind);
    }
    QAccessible::State state() const override
    {
        QAccessible::State s = QAccessibleWidget::state();
        s.focusable = true;
        s.focused = AACFocusManager::hasFocus(m_list);
        s.expandable = true;
        s.expanded = m_list->view()->isVisible();
        return s;
    }
    int childCount() const override { return 1; }
    QAccessibleInterface* child(int index) const override
    {
        return index == 0 ? QAccessible::queryAccessibleInterface(m_list->view()) : nullptr;
    }
    int indexOfChild(const QAccessibleInterface* child) const override
    {
        return child && child->object() == m_list->view() ? 0 : -1;
    }
    QAccessibleInterface* childAt(int, int) const override { return nullptr; }

    QStringList actionNames() const override { return {pressAction()}; }
    void doAction(const QString& name) override
    {
        if (name == pressAction() || name == showMenuAction())
            AACFocusManager::press(m_list);
    }
    QStringList keyBindingsForAction(const QString&) const override { return {}; }

private:
    AACComboBox* m_list;
};

class WindowDescription : public QAccessibleWidget
{
public:
    explicit WindowDescription(QWidget* window) : QAccessibleWidget(window, QAccessible::Window) {}
    QAccessibleInterface* focusChild() const override
    {
        for (QWidget* w : widget()->findChildren<QWidget*>())
            if (AACFocusManager::hasFocus(w))
                return QAccessible::queryAccessibleInterface(w);
        return nullptr;
    }
};

QAccessibleInterface* describe(const QString&, QObject* object)
{
    auto* widget = qobject_cast<QWidget*>(object);
    if (!widget)
        return nullptr;
    if (auto* button = qobject_cast<AACKeyButton*>(widget))
        return new ButtonDescription(button);
    if (auto* box = qobject_cast<AACTextField*>(widget))
        return new TextBoxDescription(box);
    if (auto* slider = qobject_cast<AACSlider*>(widget))
        return new SliderDescription(slider);
    if (auto* list = qobject_cast<AACComboBox*>(widget))
        return new ListDescription(list);
    if (widget->inherits("AACMessageLog"))
        return new LogDescription(widget);
    if (widget->property("aacPlace").toBool())
        return new QAccessibleWidget(widget, QAccessible::Grouping);
    if (widget->isWindow())
        return new WindowDescription(widget);
    return nullptr;
}

} // namespace

void installAACAccessibility()
{
    QAccessible::installFactory(describe);
}

#pragma once
#include <doctest/doctest.h>
#include <juce_gui_basics/juce_gui_basics.h>
#include "ui/UiStyle.h"
#include <filesystem>
#include <memory>
#include <vector>

namespace fb::test {
inline void pump(int = 0) {}

inline void dispatchPending() {
    juce::MessageManager::callAsync([] {
        if (auto* mm = juce::MessageManager::getInstanceWithoutCreating()) mm->stopDispatchLoop();
    });
    juce::MessageManager::getInstance()->runDispatchLoop();
}

inline void click(juce::Button& button) {
    if (button.getClickingTogglesState()) {
        const bool next = !button.getToggleState();
        button.setToggleState(next, juce::dontSendNotification);
        if (button.onClick) button.onClick();
        if (button.onStateChange) button.onStateChange();
        return;
    }
    if (button.onClick) button.onClick();
}

inline void setValue(juce::Slider& slider, double value) {
    slider.setValue(value, juce::dontSendNotification);
    if (slider.onValueChange) slider.onValueChange();
}

inline void select(juce::ComboBox& box, int id) {
    box.setSelectedId(id, juce::dontSendNotification);
    if (box.onChange) box.onChange();
}

inline std::vector<juce::Component*> descendants(juce::Component& root) {
    std::vector<juce::Component*> result;
    for (int i = 0; i < root.getNumChildComponents(); ++i) {
        auto* child = root.getChildComponent(i);
        result.push_back(child);
        auto nested = descendants(*child);
        result.insert(result.end(), nested.begin(), nested.end());
    }
    return result;
}

inline bool matches(const juce::Component& c, const juce::String& key) {
    if (c.getName() == key || c.getTitle() == key || c.getComponentID() == key) return true;
    if (auto* b = dynamic_cast<const juce::Button*>(&c)) return b->getButtonText() == key;
    if (auto* l = dynamic_cast<const juce::Label*>(&c)) return l->getText() == key;
    return false;
}

inline bool visiblyEnabled(const juce::Component* c) {
    for (; c != nullptr; c = c->getParentComponent())
        if (!c->isVisible()) return false;
    return true;
}

template <class T = juce::Component>
T* find(juce::Component& root, const juce::String& key) {
    for (auto* c : descendants(root))
        if (dynamic_cast<T*>(c) && matches(*c, key)) return dynamic_cast<T*>(c);
    return nullptr;
}

template <class T = juce::Component>
T* findVisible(juce::Component& root, const juce::String& key) {
    for (auto* c : descendants(root))
        if (visiblyEnabled(c) && dynamic_cast<T*>(c) && matches(*c, key)) return dynamic_cast<T*>(c);
    return nullptr;
}

template <class T>
T* findType(juce::Component& root) {
    for (auto* c : descendants(root))
        if (auto* typed = dynamic_cast<T*>(c)) return typed;
    return nullptr;
}

inline juce::Button* button(juce::Component& root, const juce::String& key) {
    return find<juce::Button>(root, key);
}

inline juce::TextButton* textButton(juce::Component& root, const juce::String& key) {
    return find<juce::TextButton>(root, key);
}

inline juce::Slider* slider(juce::Component& root, const juce::String& name) {
    return find<juce::Slider>(root, name);
}

inline juce::ComboBox* combo(juce::Component& root, const juce::String& name) {
    return find<juce::ComboBox>(root, name);
}

inline std::vector<juce::String> layoutProblems(juce::Component& component, int width, int height) {
    component.setSize(width, height);
    std::vector<juce::String> problems;
    auto check = [&](auto& self, juce::Component& parent) -> void {
        std::vector<juce::Component*> shown;
        for (int i = 0; i < parent.getNumChildComponents(); ++i) {
            auto* c = parent.getChildComponent(i);
            if (!c->isVisible()) continue;
            const auto b = c->getBounds();
            if (b.getX() < 0 || b.getY() < 0 || b.getRight() > parent.getWidth()
                || b.getBottom() > parent.getHeight())
                problems.push_back("outside: " + c->getName() + " " + c->getTitle() + " in "
                                   + parent.getName() + " " + b.toString());
            for (auto* other : shown)
                if (b.intersects(other->getBounds()))
                    problems.push_back("overlap: " + c->getName() + " / " + other->getName()
                                       + " " + b.toString() + " " + other->getBounds().toString());
            shown.push_back(c);
            self(self, *c);
        }
    };
    check(check, component);
    return problems;
}

struct TempDir final {
    std::filesystem::path path;
    explicit TempDir(const char* name) {
        auto base = std::filesystem::temp_directory_path();
        path = base / (juce::String("fb-ui-") + juce::Uuid().toString() + "-" + name).toStdString();
        std::filesystem::create_directories(path);
    }
    ~TempDir() {
        std::error_code ec;
        std::filesystem::remove_all(path, ec);
    }
    TempDir(const TempDir&) = delete;
    TempDir& operator=(const TempDir&) = delete;
};
}

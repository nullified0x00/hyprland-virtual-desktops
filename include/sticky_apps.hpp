#pragma once

#ifndef STICKYAPPS_H
#define STICKYAPPS_H
#include <memory>
#include <string>
#include <VirtualDeskManager.hpp>
#include <hyprland/src/defines.hpp>

const std::string TITLE         = "title";
const std::string INITIAL_TITLE = "initialTitle";
const std::string CLASS         = "class";
const std::string INITIAL_CLASS = "initialClass";

namespace re2 {
    class RE2;
}

namespace StickyApps {
    // One "property matches regex" test, e.g. class ~ ^(steam)$.
    struct SStickyCondition {
        std::string                     property; // one of TITLE, INITIAL_TITLE, CLASS, INITIAL_CLASS
        std::string                     value;    // regex (RE2 syntax, like Hyprland's window rules)
        std::shared_ptr<const re2::RE2> regex;    // `value`, compiled
    };

    // Builds a condition, compiling its regex. Returns an error message, or
    // an empty string on success.
    std::string       makeCondition(const std::string& property, const std::string& value, SStickyCondition& out);

    // A window matching *all* conditions is kept on `vdesk`.
    struct SStickyRule {
        int                           vdesk = -1;
        std::vector<SStickyCondition> conditions;
        // Switch to `vdesk` when a matching window opens.
        bool                          follow = true;
    };

    bool              parseRule(const std::string&, SStickyRule&, std::unique_ptr<VirtualDeskManager>&);

    bool              parseWindowRule(const std::string&, SStickyRule&);

    bool              isValidProperty(const std::string&);

    void              matchRules(const std::vector<SStickyRule>&, std::unique_ptr<VirtualDeskManager>&);

    // Moves `window` to the vdesk of the first rule it matches; returns that
    // rule, or nullptr if the window matched none or already was on its vdesk.
    const SStickyRule* matchRuleOnWindow(const std::vector<SStickyRule>&, std::unique_ptr<VirtualDeskManager>&, PHLWINDOW);

    bool              ruleMatchesWindow(const SStickyRule&, PHLWINDOW);

    const std::string extractProperty(const std::string& property, PHLWINDOW);

}

// Registered sticky rules (from the Lua `stickyrule` function).
extern std::vector<StickyApps::SStickyRule> stickyRules;
#endif

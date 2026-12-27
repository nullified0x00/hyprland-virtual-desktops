#include "sticky_apps.hpp"
#include "utils.hpp"
#include <src/desktop/state/WindowState.hpp>
#include <re2/re2.h>

bool StickyApps::parseRule(const std::string& rule, SStickyRule& sticky, std::unique_ptr<VirtualDeskManager>& vdeskManager) {
    auto comma_pos = rule.find(',');
    if (comma_pos == std::string::npos)
        return false;
    auto window = rule.substr(0, comma_pos);
    auto vdesk  = rule.substr(comma_pos + 1, rule.length());

    sticky.vdesk = vdeskManager->resolveDeskId(vdesk);
    if (sticky.vdesk < 1)
        return false;

    return parseWindowRule(window, sticky);
}

bool StickyApps::parseWindowRule(const std::string& rule, SStickyRule& sticky) {
    auto colon_pos = rule.find(':');
    if (colon_pos == std::string::npos)
        return false;
    auto             property = trim(rule.substr(0, colon_pos));
    auto             value    = trim(rule.substr(colon_pos + 1, rule.length()));
    SStickyCondition condition;
    if (const auto error = makeCondition(property, value, condition); !error.empty()) {
        printLog(std::format("sticky rule '{}': {}", rule, error), Log::ERR);
        return false;
    }
    sticky.conditions.push_back(std::move(condition));
    return true;
}

std::string StickyApps::makeCondition(const std::string& property, const std::string& value, SStickyCondition& out) {
    if (!isValidProperty(property))
        return std::format("unknown property '{}'", property);
    if (value.empty())
        return "empty regex";
    // RE2 matches in linear time without recursion: window titles are set by
    // the apps themselves, and must not be able to make matching blow up.
    RE2::Options options;
    options.set_log_errors(false);
    auto regex = std::make_shared<const RE2>(value, options);
    if (!regex->ok())
        return std::format("invalid regex '{}': {}", value, regex->error());
    out = SStickyCondition{.property = property, .value = value, .regex = std::move(regex)};
    return "";
}

bool StickyApps::isValidProperty(const std::string& property) {
    return property == TITLE || property == INITIAL_TITLE || property == CLASS || property == INITIAL_CLASS;
}

bool StickyApps::ruleMatchesWindow(const SStickyRule& rule, PHLWINDOW window) {
    if (!window || rule.conditions.empty())
        return false;
    for (const auto& condition : rule.conditions) {
        auto windowProp = extractProperty(condition.property, window);
        if (windowProp.empty() || !condition.regex || !RE2::PartialMatch(windowProp, *condition.regex))
            return false;
    }
    return true;
}

static bool isOnRuleDesk(const StickyApps::SStickyRule& rule, std::unique_ptr<VirtualDeskManager>& vdeskManager, PHLWINDOW window) {
    auto it = vdeskManager->vdesksMap.find(rule.vdesk);
    return it != vdeskManager->vdesksMap.end() && it->second &&
        it->second->isWorkspaceOnActiveLayout(window->m_workspace ? workspaceNumericID(window->m_workspace) : INVALID_WORKSPACEID);
}

void StickyApps::matchRules(const std::vector<SStickyRule>& rules, std::unique_ptr<VirtualDeskManager>& vdeskManager) {
    for (auto& r : rules) {
        for (const auto& w : Desktop::windowState()->windows()) {
            if (!ruleMatchesWindow(r, w))
                continue;
            printLog(std::format("sticky rule for vdesk {} matched window {}", r.vdesk, w->metadata().title()));
            if (isOnRuleDesk(r, vdeskManager, w))
                continue;
            vdeskManager->moveWindowToDesk(r.vdesk, w);
        }
    }
}

const StickyApps::SStickyRule* StickyApps::matchRuleOnWindow(const std::vector<SStickyRule>& rules, std::unique_ptr<VirtualDeskManager>& vdeskManager, PHLWINDOW window) {
    for (auto& r : rules) {
        if (!ruleMatchesWindow(r, window))
            continue;
        printLog(std::format("sticky rule for vdesk {} matched window {}", r.vdesk, window->metadata().title()));
        if (isOnRuleDesk(r, vdeskManager, window))
            continue;
        vdeskManager->moveWindowToDesk(r.vdesk, window);
        return &r;
    }
    return nullptr;
}

const std::string StickyApps::extractProperty(const std::string& property, PHLWINDOW window) {
    if (property == TITLE) {
        return window->metadata().title();
    } else if (property == INITIAL_TITLE) {
        return window->metadata().initialTitle();
    } else if (property == CLASS) {
        return window->metadata().appID();
    } else if (property == INITIAL_CLASS) {
        return window->metadata().initialAppID();
    }
    return "";
}

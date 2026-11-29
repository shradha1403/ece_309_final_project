// src/policy/policies.cpp — YOU IMPLEMENT. Spec §5.2.

#include "policy/policies.h"

#include <utility>

AllowlistPolicy::AllowlistPolicy(
    const std::vector<std::string>& programs)
    : programs_(programs.begin(), programs.end()) {}
 

Decision AllowlistPolicy::evaluate(const CommandRequest& req) {
    if (programs_.count(req.program) > 0) {
        return Decision::allow(
            "'" + req.program + "' is on the allowlist",
            name()
        );
    }

    return Decision::deny(
        "'" + req.program + "' is not on the allowlist",
        name()
    );
}

ArgumentPatternPolicy::ArgumentPatternPolicy(
    std::vector<std::string> patterns)
    : patterns_(std::move(patterns)) {}

Decision ArgumentPatternPolicy::evaluate(const CommandRequest& req) {
    const std::string line = req.command_line();

    for (const std::string& pattern : patterns_) {
        // Empty patterns are ignored.
        if (pattern.empty()) {
            continue;
        }

        // Deny if the command line contains this pattern.
        if (line.find(pattern) != std::string::npos) {
            return Decision::deny(
                "Command contains blocked pattern: " + pattern,
                name()
            );
        }
    }

    return Decision::allow(
        "No blocked patterns found",
        name()
    );
}

ConfirmPolicy::ConfirmPolicy(
    const std::vector<std::string>& programs)
    : programs_(programs.begin(), programs.end()) {}

Decision ConfirmPolicy::evaluate(const CommandRequest& req) {
    if (programs_.count(req.program) > 0) {
        return Decision::ask(
            "'" + req.program + "' requires confirmation",
            name()
        );
    }

    return Decision::allow(
        "'" + req.program + "' does not require confirmation",
        name()
    );
}

RateLimitPolicy::RateLimitPolicy(
    std::size_t max_commands, 
    double window_seconds, 
    const Clock& clock)
    : max_(max_commands), window_(window_seconds), 
    clock_(clock) {}

Decision RateLimitPolicy::evaluate(const CommandRequest& req) {
    (void)req;

    const double now = clock_.now_seconds();

    // Remove timestamps that have reached or passed the window boundary.
    while (!times_.empty() &&
           now - times_.front() >= window_) {
        times_.pop();
    }

    // No more than max_ allowed requests can be recorded in the window.
    if (times_.size() >= max_) {
        return Decision::deny(
            "Command rate limit exceeded",
            name()
        );
    }

    // Only allowed requests count toward the limit.
    times_.push(now);

    return Decision::allow(
        "Within command rate limit",
        name()
    );
}

std::size_t RateLimitPolicy::tracked() const noexcept { 
    return times_.size(); }

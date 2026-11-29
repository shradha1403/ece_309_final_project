// src/policy/policy_chain.cpp

#include "policy/policy_chain.h"

#include <utility>

bool PolicyChain::add(std::unique_ptr<Policy> child) {
    // don't add anything if the pointer is empty
    if (!child) {
        return false;
    }

    // move the policy into the list
    children_.push_back(std::move(child));
    return true;
}

std::size_t PolicyChain::size() const noexcept {
    return children_.size();
}

Decision PolicyChain::evaluate(const CommandRequest& req) {
    // an empty chain should deny by default
    if (children_.empty()) {
        return Decision::deny("empty policy chain", name());
    }

    // keep track of the first policy that asks for confirmation
    Decision first_ask;
    bool found_ask = false;

    // check each policy in the order it was added
    for (const auto& child : children_) {
        Decision result = child->evaluate(req);

        // deny immediately if any policy says no
        if (result.kind == Decision::Kind::Deny) {
            return result;
        }

        // only save the first Ask
        if (result.kind == Decision::Kind::Ask && !found_ask) {
            first_ask = result;
            found_ask = true;
        }
    }

    // return the first Ask if there was one
    if (found_ask) {
        return first_ask;
    }

    // all policies allowed the command
    return Decision::allow("all policies allowed", name());
}

// src/memory/context_builder.cpp
// YOU IMPLEMENT. Spec §4.4.

#include "memory/context_builder.h"
#include "util/min_heap.h"

#include <utility>
#include <vector>

// Decide which conversation messages should be kept within the token budget.
ContextPlan select_context(const std::vector<ContextItem>& items,
                           std::size_t budget, std::size_t keep_recent) {

    ContextPlan plan;

    // Start by keeping everything and adding up all the tokens.
    std::vector<bool> keep(items.size(), true);

    for (const ContextItem& item : items) {
        plan.total_tokens += item.tokens;
    }

    // If everything already fits, we don't need to remove anything.
    if (plan.total_tokens <= budget) {
        for (std::size_t i = 0; i < items.size(); i++) {
            plan.keep.push_back(i);
        }

        return plan;
    }

    // Figure out where the messages we need to keep recent start.
    // If keep_recent is bigger than the number of items,
    // we treat every item as recent and protect all of them.
    std::size_t recent_start = 0;

    if (keep_recent < items.size()) {
        recent_start = items.size() - keep_recent;
    }

    // Store messages that are allowed to be dropped in a min-heap.
    // The pair contains (drop rank, message index).
    // Smaller ranks get dropped first, and older messages come first.
    MinHeap<std::pair<int, std::size_t>> heap;

    for (std::size_t i = 0; i < items.size(); i++) {

        // System messages and pinned messages must always stay.
        if (items[i].role == Role::System || items[i].pinned) {
            continue;
        }

        // Don't drop any of the most recent messages.
        if (i >= recent_start) {
            continue;
        }

        // Add this message to the heap so we can choose what to drop.
        heap.push({drop_rank(items[i].role), i});
    }

    // Keep removing messages until we fit the budget
    // or there are no more messages that can be dropped.
    while (plan.total_tokens > budget && !heap.empty()) {

        // The heap gives us the lowest rank and oldest message first.
        std::size_t index = heap.pop().second;

        // Mark this message as dropped.
        keep[index] = false;

        // Remove its tokens from the total.
        plan.total_tokens -= items[index].tokens;
    }

    // Check if we still exceed the budget after dropping everything possible.
    // This happens when the protected messages alone are too large.
    plan.over_budget = plan.total_tokens > budget;

    // Collect the messages we decided to keep, in their original order.
    for (std::size_t i = 0; i < items.size(); i++) {
        if (keep[i]) {
            plan.keep.push_back(i);
        }
    }

    return plan;
}

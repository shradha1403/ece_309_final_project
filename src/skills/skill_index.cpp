#include "skills/skill_index.h"
#include "util/min_heap.h"
#include "util/text.h"

#include <unordered_map>
#include <utility>


std::size_t SkillIndex::word_count() const noexcept {
    return postings_.size();
}

void SkillIndex::add(std::size_t doc_id, std::string_view text) {
    // uniq tokens
    std::vector<std::string> words = unique_tokens(text);
    for (const std::string& w : words) {
        postings_[w].push_back(doc_id);
    }
}

const std::vector<std::size_t>* SkillIndex::postings(
    std::string_view word) const {
    auto it = postings_.find(std::string(word));
    if (it == postings_.end()) {
        return nullptr;
    }
    return &it->second;
}

std::vector<std::size_t> SkillIndex::search(
    std::string_view query, std::size_t k) const {
    
    if (k == 0) return {};

    std::unordered_map<std::size_t, std::size_t> scores;
    std::vector<std::string> q_words = unique_tokens(query);

    for (const std::string& w : q_words) {
        const auto* docs = postings(w);
        if (docs == nullptr) continue; // missing from index, skip
        for (std::size_t d : *docs) {
            scores[d]++;
        }
    }

    std::vector<std::pair<std::size_t, std::size_t>> ranked;
    for (const auto& kv : scores) {
        ranked.push_back({kv.second, kv.first});
    }

    // min-heap needs the worse comparison function
    auto comp_worse = [](const auto& a, const auto& b) {
        if (a.first != b.first) {
            return a.first < b.first;
        }
        return a.second > b.second; // tie breaker: smaller id wins
    };

    auto best = top_k(ranked, k, comp_worse);

    std::vector<std::size_t> res;
    for (const auto& p : best) {
        res.push_back(p.second);
    }

    return res;
}
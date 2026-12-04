// tests/final/test_final.cpp — YOUR TEST SUITE (spec §8).
//
// You need at least 20 tests. The 8 examples below are given and count:
//   Memory  (4): heap, lru, bst, ctx
//   Policy  (2): pol x2
//   Skills  (2): graph, index
// Write at least 12 more of your own, covering the list in spec §8.
// Name tests <area>_<what> with the areas heap, lru, bst, ctx, pol, graph,
// index, so the summary groups them.
//
//   ./build/test_final              run everything
//   ./build/test_final lru_         only tests whose names start with lru_
//   ./build/test_final =lru_evicts_least_recently_used    one test, exactly
//   ./build/test_final --list       list test names
//
// If a sanitizer error (ASan/UBSan) aborts the run, the tests after it do
// not run: rerun the failing test alone with =its_name and read the FIRST
// stack frame that is in your own file.
//
// CHECK_EQ(a, b) prints both values when it fails (vectors too), so prefer
// it over CHECK(a == b).
//
// Helpers you can use (tests/test_helpers.h): TempDir, write_text,
// write_skill, FixedPolicy, ScriptedConfirmer, LinesInput, StringOutput,
// parse_ok, args1. ManualClock is in policy/policy.h.

#include <algorithm>
#include <chrono>
#include <functional>
#include <iostream>
#include <random>
#include <numeric>

#include "../mini_test.h"
#include "../test_helpers.h"

#include "memory/context_builder.h"
#include "memory/memory_index.h"
#include "memory/memory_store.h"
#include "policy/policies.h"
#include "policy/policy_chain.h"
#include "skills/dep_graph.h"
#include "skills/skill_catalog.h"
#include "skills/skill_index.h"
#include "util/lru_cache.h"
#include "util/min_heap.h"

#include <cstdint>
#include <memory>
#include <string>
#include <utility>
#include <vector>

// =========================================================================
// Memory — 4 examples
// =========================================================================

// Example 1 (heap): items come back smallest first, duplicates included.
TEST(heap_pops_in_order) {
    MinHeap<int> h;
    for (int x : {5, 1, 4, 1, 3}) h.push(x);
    CHECK_EQ(h.size(), std::size_t{5});
    CHECK_EQ(h.top(), 1);
    std::vector<int> got;
    while (!h.empty()) got.push_back(h.pop());
    CHECK_EQ(got, (std::vector<int>{1, 1, 3, 4, 5}));
}

// Example 2 (lru): the least recently USED entry is evicted, and get()
// counts as a use.
TEST(lru_evicts_least_recently_used) {
    LruCache<std::string, int> c(2);
    c.put("a", 1);
    c.put("b", 2);
    REQUIRE(c.get("a") != nullptr);   // "a" is now the most recent
    c.put("c", 3);                    // full: "b" must go
    CHECK(c.contains("a"));
    CHECK(!c.contains("b"));
    CHECK_EQ(c.keys_mru_to_lru(), (std::vector<std::string>{"c", "a"}));
    CHECK_EQ(c.stats().evictions, std::size_t{1});
    CHECK_EQ(c.stats().hits, std::size_t{1});

    CHECK(c.get("missing") == nullptr);
    CHECK_EQ(c.stats().misses, std::size_t{1});
}

// Example 3 (bst): removing a node with two children keeps the tree sorted,
// keeps every other record, and lowers size() by exactly one.
TEST(bst_remove_two_children) {
    MemoryIndex t;
    for (std::uint64_t id : {50, 30, 70, 60, 80}) REQUIRE(t.insert(MemoryRecord{id, "m" + std::to_string(id)}));
    REQUIRE(t.remove(70));
    std::vector<std::uint64_t> ids;
    t.for_each_in_order([&](const MemoryRecord& r) { ids.push_back(r.id); });
    CHECK_EQ(ids, (std::vector<std::uint64_t>{30, 50, 60, 80}));
    CHECK(t.find(70) == nullptr);
    REQUIRE(t.find(80) != nullptr);
    CHECK_EQ(t.find(80)->text, std::string("m80"));
    CHECK_EQ(t.size(), std::size_t{4});
}

// Example 4 (ctx): the worked example in spec §4.4.
TEST(ctx_spec_example) {
    std::vector<ContextItem> items{
        {Role::System, 10, false},     // 0  protected
        {Role::User, 10, false},       // 1
        {Role::Assistant, 10, false},  // 2  dropped 3rd (oldest assistant)
        {Role::Tool, 10, false},       // 3  dropped 1st
        {Role::Assistant, 10, false},  // 4
        {Role::Tool, 10, false},       // 5  dropped 2nd
        {Role::User, 10, false},       // 6  recent: protected
        {Role::Assistant, 10, false}}; // 7  recent: protected
    ContextPlan p = select_context(items, 50, 2);
    CHECK_EQ(p.keep, (std::vector<std::size_t>{0, 1, 4, 6, 7}));
    CHECK_EQ(p.total_tokens, std::size_t{50});
    CHECK(!p.over_budget);
}

// =========================================================================
// Policy — 2 examples
// =========================================================================

// Example 5 (pol): the sliding window. A request exactly `window` seconds
// after an allowed one no longer counts it.
TEST(pol_rate_limit_window_boundary) {
    ManualClock clock(100);
    RateLimitPolicy p(2, 10.0, clock);   // at most 2 per 10 s
    CommandRequest req;
    req.program = "ls";
    CHECK(p.evaluate(req).kind == Decision::Kind::Allow);   // t = 100
    clock.advance(1);
    CHECK(p.evaluate(req).kind == Decision::Kind::Allow);   // t = 101
    clock.advance(1);
    CHECK(p.evaluate(req).kind == Decision::Kind::Deny);    // t = 102: two in the window
    clock.advance(8);
    CHECK(p.evaluate(req).kind == Decision::Kind::Allow);   // t = 110: 100 has left (110 - 100 = 10)
    CHECK(p.tracked() <= 2u);
}

// Example 6 (pol): first Deny wins and later policies are not asked; with no
// Deny, the FIRST Ask is returned unchanged.
TEST(pol_chain_first_deny_stops_first_ask_wins) {
    auto ask1 = std::make_unique<FixedPolicy>(Decision::Kind::Ask, "ask1");
    auto ask2 = std::make_unique<FixedPolicy>(Decision::Kind::Ask, "ask2");
    PolicyChain chain;
    REQUIRE(chain.add(std::make_unique<FixedPolicy>(Decision::Kind::Allow, "ok")));
    REQUIRE(chain.add(std::move(ask1)));
    REQUIRE(chain.add(std::move(ask2)));
    CommandRequest req;
    req.program = "git";
    Decision d = chain.evaluate(req);
    CHECK(d.kind == Decision::Kind::Ask);
    CHECK_EQ(d.policy, std::string("ask1"));

    auto deny = std::make_unique<FixedPolicy>(Decision::Kind::Deny, "no");
    auto after = std::make_unique<FixedPolicy>(Decision::Kind::Allow, "after");
    FixedPolicy* after_ptr = after.get();   // still valid: the chain owns it now
    REQUIRE(chain.add(std::move(deny)));
    REQUIRE(chain.add(std::move(after)));
    d = chain.evaluate(req);
    CHECK(d.kind == Decision::Kind::Deny);
    CHECK_EQ(d.policy, std::string("no"));
    CHECK_EQ(after_ptr->calls, 0);     // never evaluated: the chain stopped at the Deny
}

// =========================================================================
// Skills — 2 examples
// =========================================================================

// Example 7 (graph): post-order load order, and a cycle message that lists
// only the nodes still on the DFS path (b is already finished).
TEST(graph_order_and_cycle_message) {
    DepGraph g;
    for (const char* n : {"a", "b", "c", "d"}) g.add_node(n);
    g.add_edge("a", "b");   // a requires b
    g.add_edge("a", "c");
    g.add_edge("b", "d");
    g.add_edge("c", "d");   // diamond: d is reached twice, but it is not a cycle
    std::vector<std::string> order;
    std::string error;
    REQUIRE(g.order_from("a", &order, &error));
    CHECK_EQ(order, (std::vector<std::string>{"d", "b", "c", "a"}));

    g.add_edge("c", "a");   // now a -> c -> a is a cycle
    CHECK(!g.order_from("a", &order, &error));
    CHECK_EQ(error, std::string("cycle: a -> c -> a"));
}

// Example 8 (index): rank by number of distinct query words; ties go to the
// smaller doc id.
TEST(index_ranking_and_ties) {
    SkillIndex ix;
    ix.add(0, "format numbers");
    ix.add(1, "csv report with table and numbers");
    ix.add(2, "table format");
    ix.add(3, "unrelated");
    CHECK_EQ(ix.search("csv table numbers", 10), (std::vector<std::size_t>{1, 0, 2}));
    CHECK_EQ(ix.search("format table", 1), (std::vector<std::size_t>{2}));
    REQUIRE(ix.postings("numbers") != nullptr);
    CHECK_EQ(*ix.postings("numbers"), (std::vector<std::size_t>{0, 1}));
}

// =========================================================================
// Your tests (at least 12 more). Spec §8 lists what they must cover.
// =========================================================================


 // Test 9: testing what happens when k is 0 or bigger than the array
TEST(heap_top_k_edge_cases) {
    std::vector<int> nums{4, 9, 1, 7, 3};

    CHECK(top_k(nums, 0).empty());
    CHECK_EQ(top_k(nums, 10), (std::vector<int>{9, 7, 4, 3, 1}));
    CHECK_EQ(top_k(nums, 3), (std::vector<int>{9, 7, 4}));
}

// Test 10: making sure an empty heap throws an error
TEST(heap_empty_operations) {
    MinHeap<int> h;

    bool top_failed = false;
    bool pop_failed = false;

    try {
        h.top();
    } catch (const std::out_of_range&) {
        top_failed = true;
    }

    try {
        h.pop();
    } catch (const std::out_of_range&) {
        pop_failed = true;
    }

    CHECK(top_failed);
    CHECK(pop_failed);
}

// Test 11: checking that putting the same key again updates its value
TEST(lru_update_existing) {
    LruCache<std::string, int> c(2);

    c.put("a", 1);
    c.put("b", 2);
    c.put("a", 99);

    const int* value = c.get("a");

    REQUIRE(value != nullptr);
    CHECK_EQ(*value, 99);
    CHECK_EQ(c.size(), std::size_t{2});
    CHECK_EQ(c.stats().evictions, std::size_t{0});
    CHECK_EQ(c.keys_mru_to_lru(), (std::vector<std::string>{"a", "b"}));
}

// Test 12: testing the cache with capacity 0 and capacity 1
TEST(lru_capacity_edges) {
    LruCache<std::string, int> empty_cache(0);

    empty_cache.put("a", 1);

    CHECK_EQ(empty_cache.size(), std::size_t{0});
    CHECK(!empty_cache.contains("a"));
    CHECK(empty_cache.get("a") == nullptr);

    LruCache<std::string, int> small_cache(1);

    small_cache.put("a", 1);
    small_cache.put("b", 2);

    CHECK(!small_cache.contains("a"));
    CHECK(small_cache.contains("b"));
    CHECK_EQ(small_cache.size(), std::size_t{1});
    CHECK_EQ(small_cache.stats().evictions, std::size_t{1});
}

// Test 13: making sure erase works for the first, middle, and last nodes
TEST(lru_erase_positions) {
    LruCache<std::string, int> c(4);

    c.put("a", 1);
    c.put("b", 2);
    c.put("c", 3);
    c.put("d", 4);

    CHECK(c.erase("d"));
    CHECK_EQ(c.keys_mru_to_lru(), (std::vector<std::string>{"c", "b", "a"}));

    CHECK(c.erase("b"));
    CHECK_EQ(c.keys_mru_to_lru(), (std::vector<std::string>{"c", "a"}));

    CHECK(c.erase("a"));
    CHECK_EQ(c.keys_mru_to_lru(), (std::vector<std::string>{"c"}));

    CHECK(!c.erase("not_here"));
    CHECK_EQ(c.size(), std::size_t{1});
}

// Test 14: testing removal when the node is a leaf or only has one child
TEST(bst_remove_leaf_and_one_child) {
    MemoryIndex tree;

    for (std::uint64_t id : {50, 30, 70, 20, 40}) {
        REQUIRE(tree.insert(MemoryRecord{id, "record"}));
    }

    CHECK(tree.remove(20));
    CHECK(tree.find(20) == nullptr);

    CHECK(tree.remove(30));
    CHECK(tree.find(30) == nullptr);

    std::vector<std::uint64_t> ids;
    tree.for_each_in_order([&](const MemoryRecord& r) {
        ids.push_back(r.id);
    });

    CHECK_EQ(ids, (std::vector<std::uint64_t>{40, 50, 70}));
    CHECK_EQ(tree.size(), std::size_t{3});
}

// Test 15: checking duplicate ids, tree height, and removing the root
TEST(bst_root_duplicate_and_height) {
    MemoryIndex tree;

    for (std::uint64_t id : {50, 30, 70, 20, 40, 60, 80}) {
        REQUIRE(tree.insert(MemoryRecord{id, "record"}));
    }

    CHECK_EQ(tree.height(), std::size_t{3});

    CHECK(!tree.insert(MemoryRecord{30, "duplicate"}));
    CHECK_EQ(tree.size(), std::size_t{7});

    CHECK(tree.remove(50));
    CHECK(tree.find(50) == nullptr);

    std::vector<std::uint64_t> ids;
    tree.for_each_in_order([&](const MemoryRecord& r) {
        ids.push_back(r.id);
    });

    CHECK_EQ(ids, (std::vector<std::uint64_t>{20, 30, 40, 60, 70, 80}));
}

// Test 16: checking that system, pinned, and recent messages stay in the context
TEST(ctx_protected_and_over_budget) {
    std::vector<ContextItem> items{
        {Role::System, 5, false},
        {Role::Tool, 10, false},
        {Role::Assistant, 8, true},
        {Role::User, 9, false},
        {Role::User, 7, false}
    };

    ContextPlan p = select_context(items, 29, 1);

    CHECK_EQ(p.keep, (std::vector<std::size_t>{0, 2, 3, 4}));
    CHECK_EQ(p.total_tokens, std::size_t{29});
    CHECK(!p.over_budget);

    // checking what happens when even the protected messages exceed the budget
    ContextPlan small = select_context(items, 10, 1);

    CHECK_EQ(small.keep, (std::vector<std::size_t>{0, 2, 4}));
    CHECK_EQ(small.total_tokens, std::size_t{20});
    CHECK(small.over_budget);
}

// Test 17: testing the different decisions each policy can return
TEST(pol_individual_policy_decisions) {
    CommandRequest req;
    req.program = "git";
    req.args = {"status"};

    AllowlistPolicy allowlist({"git", "ls"});
    CHECK(allowlist.evaluate(req).kind == Decision::Kind::Allow);

    req.program = "python";
    CHECK(allowlist.evaluate(req).kind == Decision::Kind::Deny);

    ArgumentPatternPolicy patterns({"rm -rf", ";"});

    req.program = "rm";
    req.args = {"-rf", "/"};
    CHECK(patterns.evaluate(req).kind == Decision::Kind::Deny);

    req.program = "git";
    req.args = {"status"};
    CHECK(patterns.evaluate(req).kind == Decision::Kind::Allow);

    ConfirmPolicy confirm({"python", "sudo"});

    CHECK(confirm.evaluate(req).kind == Decision::Kind::Allow);

    req.program = "python";
    CHECK(confirm.evaluate(req).kind == Decision::Kind::Ask);
}

// Test 18: making sure a policy chain still works when another chain is inside it
TEST(pol_nested_chain) {
    CommandRequest req;
    req.program = "git";

    PolicyChain empty;
    Decision empty_result = empty.evaluate(req);

    CHECK(empty_result.kind == Decision::Kind::Deny);
    CHECK_EQ(empty_result.policy, std::string("chain"));

    PolicyChain inner;
    REQUIRE(inner.add(
        std::make_unique<FixedPolicy>(Decision::Kind::Deny, "leaf_deny")));

    PolicyChain outer;
    REQUIRE(outer.add(std::make_unique<FixedPolicy>(
        Decision::Kind::Allow, "outer_allow")));
    REQUIRE(outer.add(std::make_unique<PolicyChain>(std::move(inner))));

    Decision result = outer.evaluate(req);

    CHECK(result.kind == Decision::Kind::Deny);
    CHECK_EQ(result.policy, std::string("leaf_deny"));
}

// Test 19: checking the errors for missing skills and circular dependencies
TEST(graph_missing_and_cycles) {
    std::vector<std::string> order;
    std::string error;

    DepGraph missing;
    REQUIRE(missing.add_node("app"));
    REQUIRE(missing.add_edge("app", "not_installed"));

    CHECK(!missing.order_from("app", &order, &error));
    CHECK_EQ(error, std::string("missing: not_installed (required by app)"));

    DepGraph self;
    REQUIRE(self.add_node("a"));
    REQUIRE(self.add_edge("a", "a"));

    CHECK(!self.order_from("a", &order, &error));
    CHECK_EQ(error, std::string("cycle: a -> a"));

    DepGraph cycle;
    for (const char* name : {"a", "b", "c"}) {
        REQUIRE(cycle.add_node(name));
    }

    REQUIRE(cycle.add_edge("a", "b"));
    REQUIRE(cycle.add_edge("b", "c"));
    REQUIRE(cycle.add_edge("c", "a"));

    CHECK(!cycle.order_from("a", &order, &error));
    CHECK_EQ(error, std::string("cycle: a -> b -> c -> a"));
}

TEST(graph_simple_chain) {
    DepGraph chain;
    std::vector<std::string> order;
    std::string error;

    REQUIRE(chain.add_node("a"));
    REQUIRE(chain.add_node("b"));
    REQUIRE(chain.add_node("c"));

    REQUIRE(chain.add_edge("a", "b"));
    REQUIRE(chain.add_edge("b", "c"));

    REQUIRE(chain.order_from("a", &order, &error));

    std::vector<std::string> expected = {"c", "b", "a"};
    CHECK(order == expected);
}

// Test 20: checking that dependents come back in the right order
TEST(graph_dependents_order) {
    DepGraph graph;

    for (const char* name : {"core", "alpha", "beta", "gamma", "delta", "epsilon"}) {
        REQUIRE(graph.add_node(name));
    }

    REQUIRE(graph.add_edge("alpha", "core"));
    REQUIRE(graph.add_edge("beta", "core"));
    REQUIRE(graph.add_edge("gamma", "alpha"));
    REQUIRE(graph.add_edge("delta", "beta"));
    REQUIRE(graph.add_edge("epsilon", "gamma"));

    CHECK_EQ(
        graph.dependents("core"),
        (std::vector<std::string>{"alpha", "beta", "delta", "gamma", "epsilon"}));
}

// Test 21: checking that the same word isn't added twice for one document
TEST(index_duplicate_postings) {
    SkillIndex ix;

    ix.add(1, "python python python");
    ix.add(2, "python scripting");

    REQUIRE(ix.postings("python") != nullptr);

    CHECK_EQ(*ix.postings("python"),
             (std::vector<std::size_t>{1, 2}));
}

TEST(heap_random_data_measurement) {
    std::mt19937 rng(42);
    std::uniform_int_distribution<int> dist(-1000000, 1000000);

    std::vector<int> numbers(100000);
    for (int& number : numbers) {
        number = dist(rng);
    }

    auto sorted = numbers;

    auto start = std::chrono::steady_clock::now();
    auto best = top_k(numbers, 10);
    auto end = std::chrono::steady_clock::now();

    double heap_ms = std::chrono::duration<double, std::milli>(
        end - start).count();

    start = std::chrono::steady_clock::now();
    std::sort(sorted.begin(), sorted.end(), std::greater<int>{});
    end = std::chrono::steady_clock::now();

    double sort_ms = std::chrono::duration<double, std::milli>(
        end - start).count();

    sorted.resize(10);
    CHECK_EQ(best, sorted);

    std::cout << "\nHeap measurements:\n";
    std::cout << "top_k: " << heap_ms << " ms\n";
    std::cout << "Full sort: " << sort_ms << " ms\n";
}

TEST(bst_height_measurement) {
    MemoryIndex sequential;
    MemoryIndex shuffled;

    std::vector<std::uint64_t> ids(1000);
    std::iota(ids.begin(), ids.end(), 1);

    for (auto id : ids) {
        REQUIRE(sequential.insert(MemoryRecord{id, "record"}));
    }

    std::mt19937 rng(42);
    std::shuffle(ids.begin(), ids.end(), rng);

    for (auto id : ids) {
        REQUIRE(shuffled.insert(MemoryRecord{id, "record"}));
    }

    CHECK_EQ(sequential.size(), std::size_t{1000});
    CHECK_EQ(shuffled.size(), std::size_t{1000});

    std::cout << "\nBST measurements:\n";
    std::cout << "Sequential height: " << sequential.height() << '\n';
    std::cout << "Shuffled height: " << shuffled.height() << '\n';
}

TEST(index_search_measurement) {
    const std::vector<std::string> topics{
        "python", "network", "security", "database",
        "linux", "memory", "testing", "debugging"
    };

    const std::vector<std::string> queries{
        "python security",
        "network linux",
        "database testing",
        "memory debugging",
        "security network"
    };

    for (std::size_t count : {100u, 1000u, 5000u}) {
        SkillIndex index;
        std::vector<std::string> docs;

        std::mt19937 rng(42);
        std::uniform_int_distribution<std::size_t> pick(
            0, topics.size() - 1);

        for (std::size_t id = 0; id < count; ++id) {
            std::string doc = topics[pick(rng)] + " " +
                              topics[pick(rng)] + " " +
                              topics[pick(rng)];

            docs.push_back(doc);
            index.add(id, doc);
        }

        double indexed_us = 0;
        double linear_us = 0;
        int runs = 0;

        for (int repeat = 0; repeat < 20; ++repeat) {
            for (const auto& query : queries) {
                auto start = std::chrono::steady_clock::now();
                auto indexed = index.search(query, 10);
                auto end = std::chrono::steady_clock::now();

                indexed_us +=
                    std::chrono::duration<double, std::micro>(
                        end - start).count();

                start = std::chrono::steady_clock::now();
                auto linear = linear_search(docs, query, 10);
                end = std::chrono::steady_clock::now();

                linear_us +=
                    std::chrono::duration<double, std::micro>(
                        end - start).count();

                CHECK_EQ(indexed, linear);
                ++runs;
            }
        }

        std::cout << "\nIndex measurements (" << count
                  << " documents):\n";
        std::cout << "Indexed: " << indexed_us / runs
                  << " us/query\n";
        std::cout << "Linear: " << linear_us / runs
                  << " us/query\n";
    }
}

int main(int argc, char** argv) {
    return mt::run_all(argc, argv);
}

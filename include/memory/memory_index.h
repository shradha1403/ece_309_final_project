#pragma once
#include <cstddef>
#include <cstdint>
#include <functional>
#include <string>

struct MemoryRecord {
    std::uint64_t id = 0;     // unique key; shown to the model as "m<id>"
    std::string   text;
};

class MemoryIndex {
public:
    MemoryIndex() = default;
    ~MemoryIndex();                       // frees every node

    // Copying is disabled because the tree owns dynamically allocated nodes.
    // Otherwise, two objects could end up trying to delete the same nodes.
    MemoryIndex(const MemoryIndex&) = delete;
    MemoryIndex& operator=(const MemoryIndex&) = delete;

    // Adds `rec`. Returns false (and changes nothing) if a record with the
    // same id is already stored.
    bool insert(MemoryRecord rec);

    // The record with this id, or nullptr. The pointer is valid until the
    // next insert/remove/clear.
    const MemoryRecord* find(std::uint64_t id) const;

    // Removes the record with this id. Returns false if there is none.
    // Handles all three cases: leaf, one child, two children.
    bool remove(std::uint64_t id);

    std::size_t size() const noexcept;

    // Number of nodes on the longest root-to-leaf path: 0 for an empty
    // tree, 1 for a single node.
    std::size_t height() const;

    // Calls fn on every record in ascending id order.
    void for_each_in_order(
        const std::function<void(const MemoryRecord&)>& fn) const;

    // Removes every record.
    void clear();

private:
    struct Node {
        MemoryRecord rec;
        Node*        left = nullptr;
        Node*        right = nullptr;
    };
    // These helpers let us keep the actual tree operations separate
    // from the public functions.
    static void destroy(Node* entry);

    static std::size_t height_of(const Node* entry);

    static void in_order(
        const Node* entry,
        const std::function<void(const MemoryRecord&)>& fn);

    static Node* remove_node(Node* entry, std::uint64_t id, bool* removed);

    Node*       root_ = nullptr;
    std::size_t count_ = 0;
    
};

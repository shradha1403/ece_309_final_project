// src/memory/memory_index.cpp — YOU IMPLEMENT. Spec §4.3.

#include "memory/memory_index.h"
#include <utility>
MemoryIndex::~MemoryIndex() {
    clear();
}

bool MemoryIndex::insert(MemoryRecord rec) {
    Node* walker = root_;
    Node* parent = nullptr;

    // Find where the new record belongs.
    // Smaller IDs go left and larger IDs go right.
    while (walker != nullptr) {
        parent = walker;

        if (rec.id < walker->rec.id) {
            walker = walker->left;
        } else if (rec.id > walker->rec.id) {
            walker = walker->right;
        } else {
            // IDs have to be unique, so don't insert duplicates.
            return false;
        }
    }

    // We found an empty spot, so create the new node here.
    Node* newEntry = new Node{std::move(rec), nullptr, nullptr};

    // If parent is nullptr, the tree was empty.
    if (parent == nullptr) {
        root_ = newEntry;
    } else if (newEntry->rec.id < parent->rec.id) {
        parent->left = newEntry;
    } else {
        parent->right = newEntry;
    }

    count_++;

    return true;
}


const MemoryRecord* MemoryIndex::find(std::uint64_t id) const {
    Node* walker = root_;

    // Keep moving left or right depending on the ID we're looking for.
    while (walker != nullptr) {
        if (id == walker->rec.id) {
            // Found the record, so return its address.
            return &walker->rec;
        }

        if (id < walker->rec.id) {
            walker = walker->left;
        } else {
            walker = walker->right;
        }
    }

    // Reached an empty spot without finding the ID.
    return nullptr;
}

bool MemoryIndex::remove(std::uint64_t id) {
    bool removed = false;

    // The helper returns the updated root because removing a node
    // can change which node is at the top of the tree.
    root_ = remove_node(root_, id, &removed);

    // Only decrease the count if something was actually removed.
    if (removed) {
        count_--;
    }

    return removed;
}

MemoryIndex::Node* MemoryIndex::remove_node(
    Node* entry, std::uint64_t id, bool* removed) {

    // Nothing to remove if we reached an empty spot.
    if (entry == nullptr) {
        return nullptr;
    }

    // First find the node that has the ID we're looking for.
    if (id < entry->rec.id) {
        entry->left = remove_node(entry->left, id, removed);
    } else if (id > entry->rec.id) {
        entry->right = remove_node(entry->right, id, removed);
    } else {
        // We found the node that needs to be removed.
        *removed = true;

        // CASE 1: The node has no left child.
        // Its right child can take its place.
        if (entry->left == nullptr) {
            Node* replacement = entry->right;
            delete entry;
            return replacement;
        }

        // CASE 2: The node has no right child.
        // Its left child can take its place.
        if (entry->right == nullptr) {
            Node* replacement = entry->left;
            delete entry;
            return replacement;
        }

        // CASE 3: The node has two children.
        // We find the smallest node in its right subtree.
        // This is the next biggest ID after the current node.
        Node* nextEntry = entry->right;

        while (nextEntry->left != nullptr) {
            nextEntry = nextEntry->left;
        }

        // Copy that record into the node we're removing.
        // This keeps the BST order correct.
        entry->rec = nextEntry->rec;

        // Now remove the original successor node from the right subtree.
        // We already counted the removal above, so this uses a separate flag.
        bool successorRemoved = false;

        entry->right = remove_node(
            entry->right, nextEntry->rec.id, &successorRemoved);
    }

    // Return the updated node so the parent can reconnect its child pointer.
    return entry;
}

std::size_t MemoryIndex::size() const noexcept { 
    return count_; 
}

std::size_t MemoryIndex::height() const {
    return height_of(root_);
}

std::size_t MemoryIndex::height_of(const Node* entry) {
    // An empty subtree has height zero.
    if (entry == nullptr) {
        return 0;
    }

    // Find the height of both sides and keep whichever is longer.
    std::size_t leftHeight = height_of(entry->left);
    std::size_t rightHeight = height_of(entry->right);

    if (leftHeight > rightHeight) {
        return leftHeight + 1;
    }

    return rightHeight + 1;
}

void MemoryIndex::for_each_in_order(
    const std::function<void(const MemoryRecord&)>& fn) const {

    // In-order traversal gives us records in ascending ID order.
    in_order(root_, fn);
}


void MemoryIndex::in_order(
    const Node* entry,
    const std::function<void(const MemoryRecord&)>& fn) {

    if (entry == nullptr) {
        return;
    }

    // Visit left subtree first because it contains smaller IDs.
    in_order(entry->left, fn);

    // Then visit the current record.
    fn(entry->rec);

    // Finally visit the right subtree, which contains larger IDs.
    in_order(entry->right, fn);
}


void MemoryIndex::clear() {
    // Delete the entire tree and reset the root and node count.
    destroy(root_);
    
    root_ = nullptr;
    count_ = 0;
}

void MemoryIndex::destroy(Node* entry) {
    if (entry == nullptr) {
        return;
    }

    // Delete children before their parent so we don't lose access to them.
    destroy(entry->left);
    destroy(entry->right);

    delete entry;
}
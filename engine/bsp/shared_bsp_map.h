// A loaded map that several owners hold: the world of a local server and the client that shows it use the same copy, as
// nothing in a map changes once it has a second owner. The last owner frees it. Main thread only.
#pragma once

#include "engine/bsp/bsp_map.h"
#include "engine/core/result.h"

namespace grim {

class SharedBspMap {
public:
    // Loads a .gbsp (BspMap::load); the result has one owner.
    static Result<SharedBspMap> load(Span<const u8> bytes, std::string_view name);

    SharedBspMap() = default;
    ~SharedBspMap() { reset(); }
    SharedBspMap(const SharedBspMap& other) : node_(other.node_) {
        if (node_) ++node_->owners;
    }
    SharedBspMap(SharedBspMap&& other) noexcept : node_(other.node_) { other.node_ = nullptr; }
    SharedBspMap& operator=(const SharedBspMap& other) {
        if (this != &other) *this = SharedBspMap(other);
        return *this;
    }
    SharedBspMap& operator=(SharedBspMap&& other) noexcept {
        Node* const mine = node_;
        node_ = other.node_;
        other.node_ = mine;
        return *this;
    }
    void reset();
    // BspMap::drop_render_data(), for the only owner.
    void drop_render_data();

    explicit operator bool() const { return node_ != nullptr; }
    // An empty (not loaded) map without one.
    const BspMap& operator*() const;
    const BspMap* operator->() const { return &**this; }

private:
    struct Node {
        BspMap map;
        u32 owners = 1;
    };
    Node* node_ = nullptr;
};

}  // namespace grim

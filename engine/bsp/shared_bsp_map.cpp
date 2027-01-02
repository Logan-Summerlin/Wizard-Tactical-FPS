// SharedBspMap: one loaded map with several owners (see shared_bsp_map.h).
#include "engine/bsp/shared_bsp_map.h"

namespace grim {

Result<SharedBspMap> SharedBspMap::load(Span<const u8> bytes, std::string_view name) {
    SharedBspMap out;
    out.node_ = mem_new<Node>(MemTag::Map);
    GRIM_TRY(out.node_->map.load(bytes, MemTag::Map, name));
    return out;
}

void SharedBspMap::reset() {
    if (node_ && --node_->owners == 0) mem_delete(node_);
    node_ = nullptr;
}

void SharedBspMap::drop_render_data() {
    GRIM_ASSERT(node_ && node_->owners == 1);
    node_->map.drop_render_data();
}

const BspMap& SharedBspMap::operator*() const {
    static const BspMap s_empty;
    return node_ ? node_->map : s_empty;
}

}  // namespace grim

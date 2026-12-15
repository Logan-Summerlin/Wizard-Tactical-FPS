// EntityListSource: an EntityList (a .gbsp entity lump) as the EntitySource
// of entity_schema_validate (engine/core/entity_schema.h), so compiled maps
// are checked by the same validator as map sources (grimc validate --schema).
//
//   grim::EntityListSource src(map_entities);
//   grim::SchemaValidation v = grim::entity_schema_validate(schema, src, report, user);
#pragma once

#include "engine/bsp/entity_list.h"
#include "engine/core/entity_schema.h"

namespace grim {

class EntityListSource final : public EntitySource {
public:
    explicit EntityListSource(const EntityList& list) : list_(list) {}
    u32 entity_count() const override { return list_.count(); }
    u32 pair_count(u32 entity) const override { return list_.pair_count(entity); }
    std::string_view key(u32 entity, u32 pair) const override { return list_.key(entity, pair); }
    std::string_view value(u32 entity, u32 pair) const override { return list_.value_at(entity, pair); }

private:
    const EntityList& list_;
};

}  // namespace grim

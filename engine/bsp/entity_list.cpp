// EntityList: parses the entity text of a map and gives typed access to the key values (see entity_list.h).
#include "engine/bsp/entity_list.h"

#include <cstring>

#include "engine/core/string_util.h"

namespace grim {

namespace {

// Splits `text` into up to `max` whitespace-separated numbers.
u32 parse_floats(std::string_view text, f32* out, u32 max) {
    u32 n = 0;
    usize i = 0;
    while (i < text.size() && n < max) {
        while (i < text.size() && is_space_ascii(text[i])) ++i;
        const usize start = i;
        while (i < text.size() && !is_space_ascii(text[i])) ++i;
        if (i == start) break;
        f32 v = 0.0f;
        if (!parse_f32(text.substr(start, i - start), &v)) return n;
        out[n++] = v;
    }
    return n;
}

}  // namespace

EntityList::EntityList(EntityList&& other) noexcept { move_from(other); }

EntityList& EntityList::operator=(EntityList&& other) noexcept {
    if (this != &other) {
        clear();
        move_from(other);
    }
    return *this;
}

void EntityList::move_from(EntityList& other) {
    arena_ = std::move(other.arena_);
    entities_ = other.entities_;
    pairs_ = other.pairs_;
    entity_count_ = other.entity_count_;
    pair_count_ = other.pair_count_;
    other.entities_ = nullptr;
    other.pairs_ = nullptr;
    other.entity_count_ = 0;
    other.pair_count_ = 0;
}

void EntityList::clear() {
    arena_.shutdown();
    entities_ = nullptr;
    pairs_ = nullptr;
    entity_count_ = 0;
    pair_count_ = 0;
}

Status EntityList::parse_pass(std::string_view text, bool store, u32* entity_count, u32* pair_count) {
    // Store pass: *entity_count / *pair_count hold the capacities counted by
    // the first pass; writes are bounds-checked against them.
    const u32 entity_capacity = store ? *entity_count : 0;
    const u32 pair_capacity = store ? *pair_count : 0;
    TokenizerConfig cfg;
    cfg.punctuation = "{}";
    cfg.comments = true;
    cfg.quote_escapes = false;
    Tokenizer tok(text, cfg);
    u32 ents = 0;
    u32 pairs = 0;
    Token t;
    while (tok.next(&t)) {
        if (!t.is_punct('{')) {
            return make_error(ErrorCode::Corrupt, "entities:%u: expected '{', got '%.*s'", t.line,
                              static_cast<int>(t.text.size() > 32 ? 32 : t.text.size()), t.text.data());
        }
        if (ents >= kMaxEntities)
            return make_error(ErrorCode::LimitExceeded, "entities: more than %u entities", kMaxEntities);
        const u32 first = pairs;
        u32 count = 0;
        bool closed = false;
        Token k;
        while (tok.next(&k)) {
            if (k.is_punct('}')) {
                closed = true;
                break;
            }
            if (k.punctuation) return make_error(ErrorCode::Corrupt, "entities:%u: unexpected '%c'", k.line, k.text[0]);
            Token v;
            if (!tok.next(&v) || v.punctuation) {
                return make_error(ErrorCode::Corrupt, "entities:%u: key '%.*s' has no value", k.line,
                                  static_cast<int>(k.text.size() > 32 ? 32 : k.text.size()), k.text.data());
            }
            if (k.text.empty() || k.text.size() > kMaxKeyLength) {
                return make_error(ErrorCode::Corrupt, "entities:%u: key length %zu invalid", k.line, k.text.size());
            }
            if (v.text.size() > kMaxValueLength) {
                return make_error(ErrorCode::Corrupt, "entities:%u: value too long (%zu)", v.line, v.text.size());
            }
            if (count >= kMaxPairsPerEntity) {
                return make_error(ErrorCode::LimitExceeded, "entities:%u: more than %u keys in one entity", k.line,
                                  kMaxPairsPerEntity);
            }
            if (store) {
                if (pairs >= pair_capacity) return make_error(ErrorCode::Internal, "entities: inconsistent parse");
                pairs_[pairs] = Pair{k.text, v.text};
            }
            ++pairs;
            ++count;
        }
        if (tok.has_error()) break;
        if (!closed) return make_error(ErrorCode::Corrupt, "entities:%u: unterminated entity", t.line);
        if (store) {
            if (ents >= entity_capacity) return make_error(ErrorCode::Internal, "entities: inconsistent parse");
            entities_[ents] = Range{first, count};
        }
        ++ents;
    }
    if (tok.has_error()) return make_error(ErrorCode::Corrupt, "entities:%u: %s", tok.error_line(), tok.error());
    *entity_count = ents;
    *pair_count = pairs;
    return {};
}

Status EntityList::parse(std::string_view text, MemTag tag) {
    clear();
    u32 ents = 0, pairs = 0;
    GRIM_TRY(parse_pass(text, false, &ents, &pairs));

    // One block: the copied text, then the entity ranges, then the pairs.
    const usize text_bytes = align_up(text.size() + 1, 16);
    const usize range_bytes = align_up(sizeof(Range) * ents, 16);
    const usize pair_bytes = sizeof(Pair) * pairs;
    if (!arena_.init(text_bytes + range_bytes + pair_bytes + 64, tag, "entities")) {
        return make_error(ErrorCode::OutOfMemory, "entities: cannot allocate %zu bytes",
                          text_bytes + range_bytes + pair_bytes);
    }
    char* copy = static_cast<char*>(arena_.alloc(text.size() + 1, 16));
    entities_ = ents ? arena_.alloc<Range>(ents) : nullptr;
    pairs_ = pairs ? arena_.alloc<Pair>(pairs) : nullptr;
    if (!copy || (ents && !entities_) || (pairs && !pairs_)) {
        clear();
        return make_error(ErrorCode::OutOfMemory, "entities: arena exhausted");
    }
    if (!text.empty()) std::memcpy(copy, text.data(), text.size());  // an empty view may hold nullptr
    copy[text.size()] = '\0';
    u32 ents2 = ents, pairs2 = pairs;  // capacities in, counts out
    Status st = parse_pass(std::string_view(copy, text.size()), true, &ents2, &pairs2);
    if (!st || ents2 != ents || pairs2 != pairs) {
        clear();
        return st ? Status(make_error(ErrorCode::Internal, "entities: inconsistent parse")) : st;
    }
    entity_count_ = ents;
    pair_count_ = pairs;
    return {};
}

u32 EntityList::pair_count(u32 entity) const { return entity < entity_count_ ? entities_[entity].pair_count : 0; }

std::string_view EntityList::key(u32 entity, u32 pair) const {
    if (entity >= entity_count_ || pair >= entities_[entity].pair_count) return {};
    return pairs_[entities_[entity].first_pair + pair].key;
}

std::string_view EntityList::value_at(u32 entity, u32 pair) const {
    if (entity >= entity_count_ || pair >= entities_[entity].pair_count) return {};
    return pairs_[entities_[entity].first_pair + pair].value;
}

std::string_view EntityList::value(u32 entity, std::string_view key) const {
    if (entity >= entity_count_) return {};
    const Range& r = entities_[entity];
    for (u32 i = r.pair_count; i > 0; --i) {
        const Pair& p = pairs_[r.first_pair + i - 1];
        if (p.key == key) return p.value;
    }
    return {};
}

bool EntityList::has(u32 entity, std::string_view key) const {
    if (entity >= entity_count_) return false;
    const Range& r = entities_[entity];
    for (u32 i = 0; i < r.pair_count; ++i) {
        if (pairs_[r.first_pair + i].key == key) return true;
    }
    return false;
}

f32 EntityList::value_f32(u32 entity, std::string_view key, f32 fallback) const {
    f32 v[1];
    const std::string_view s = trim(value(entity, key));
    return (parse_floats(s, v, 1) == 1) ? v[0] : fallback;
}

i32 EntityList::value_i32(u32 entity, std::string_view key, i32 fallback) const {
    const std::string_view s = trim(value(entity, key));
    i32 v = 0;
    if (parse_i32(s, &v)) return v;
    // Accept "3.0"-style integers written by some editors.
    f32 f = 0.0f;
    if (parse_f32(s, &f) && f >= -2147483520.0f && f <= 2147483520.0f) return static_cast<i32>(f);
    return fallback;
}

bool EntityList::try_value_vec3(u32 entity, std::string_view key, Vec3* out) const {
    f32 v[3];
    if (parse_floats(value(entity, key), v, 3) != 3) return false;
    *out = Vec3(v[0], v[1], v[2]);
    return true;
}

Vec3 EntityList::value_vec3(u32 entity, std::string_view key, Vec3 fallback) const {
    Vec3 v;
    return try_value_vec3(entity, key, &v) ? v : fallback;
}

Angles EntityList::value_angles(u32 entity, Angles fallback) const {
    Vec3 v;
    if (try_value_vec3(entity, "angles", &v)) return Angles(v.x, v.y, v.z);
    if (has(entity, "angle")) {
        f32 yaw[1];
        if (parse_floats(value(entity, "angle"), yaw, 1) == 1) return Angles(0.0f, yaw[0], 0.0f);
    }
    return fallback;
}

i32 EntityList::find_first(std::string_view name) const {
    for (u32 i = 0; i < entity_count_; ++i) {
        if (classname(i) == name) return static_cast<i32>(i);
    }
    return -1;
}

i32 EntityList::model_index(u32 entity) const {
    const std::string_view m = trim(value(entity, "model"));
    if (m.size() < 2 || m[0] != '*') return -1;
    i32 index = -1;
    if (!parse_i32(m.substr(1), &index) || index < 0) return -1;
    return index;
}

}  // namespace grim

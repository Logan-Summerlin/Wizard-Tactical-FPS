// Tests for engine/core containers.
#include <doctest.h>

#include <algorithm>
#include <string>
#include <unordered_map>
#include <vector>

#include "core_test_util.h"
#include "engine/core/containers.h"
#include "engine/core/rng.h"
#include "engine/core/string_id.h"

using namespace grim;

namespace {

// Counts live instances to verify constructor/destructor pairing.
struct Tracked {
    static int live;
    int value = 0;
    Tracked() { ++live; }
    explicit Tracked(int v) : value(v) { ++live; }
    Tracked(const Tracked& o) : value(o.value) { ++live; }
    Tracked(Tracked&& o) noexcept : value(o.value) {
        o.value = -1;
        ++live;
    }
    Tracked& operator=(const Tracked& o) = default;
    Tracked& operator=(Tracked&& o) noexcept {
        value = o.value;
        o.value = -1;
        return *this;
    }
    ~Tracked() { --live; }
    bool operator==(const Tracked& o) const { return value == o.value; }
};
int Tracked::live = 0;

}  // namespace

TEST_CASE("FixedArray basic operations") {
    FixedArray<int, 4> a;
    CHECK(a.empty());
    CHECK(a.capacity() == 4);
    CHECK(a.push_back(1));
    CHECK(a.push_back(2));
    CHECK(a.emplace_back(3) != nullptr);
    CHECK(a.push_back(4));
    CHECK(a.full());
    CHECK_FALSE(a.push_back(5));
    CHECK(a.emplace_back(6) == nullptr);
    CHECK(a.size() == 4);

    a.erase_swap(0);  // 4 moves into slot 0
    CHECK(a.size() == 3);
    CHECK(a[0] == 4);
    CHECK(a[1] == 2);
    a.erase(0);  // ordered
    CHECK(a[0] == 2);
    CHECK(a[1] == 3);
    a.pop_back();
    CHECK(a.size() == 1);

    int sum = 0;
    for (int v : a) sum += v;
    CHECK(sum == 2);
    CHECK(a.find_index(2) == 0);
    CHECK(a.find_index(42) == -1);
    a.clear();
    CHECK(a.empty());
}

TEST_CASE("FixedArray runs constructors and destructors") {
    Tracked::live = 0;
    {
        FixedArray<Tracked, 8> a;
        for (int i = 0; i < 5; ++i) a.emplace_back(i);
        CHECK(Tracked::live == 5);
        FixedArray<Tracked, 8> copy = a;
        CHECK(Tracked::live == 10);
        CHECK(copy[4].value == 4);
        a.erase_swap(1);
        CHECK(Tracked::live == 9);
        FixedArray<Tracked, 8> moved = std::move(copy);
        CHECK(moved.size() == 5);
        // NOLINTNEXTLINE(bugprone-use-after-move, clang-analyzer-cplusplus.Move): checks the documented moved-from state
        CHECK(copy.empty());
    }
    CHECK(Tracked::live == 0);
}

TEST_CASE("Array growth, insert, erase and copy") {
    Array<int> a;
    CHECK(a.empty());
    for (int i = 0; i < 100; ++i) a.push_back(i);
    CHECK(a.size() == 100);
    CHECK(a.capacity() >= 100);
    CHECK(a[57] == 57);
    CHECK(a.back() == 99);

    a.insert(0, -1);
    CHECK(a[0] == -1);
    CHECK(a[1] == 0);
    a.insert(a.size(), 1000);
    CHECK(a.back() == 1000);
    a.insert(50, 777);
    CHECK(a[50] == 777);
    CHECK(a[51] == 49);
    a.erase(50);
    CHECK(a[50] == 49);
    a.erase_swap(0);
    CHECK(a[0] == 1000);

    a.resize(10);
    CHECK(a.size() == 10);
    a.resize(12, 5);
    CHECK(a[11] == 5);

    Array<int> b;
    b.copy_from(a);
    CHECK(b.size() == a.size());
    CHECK(std::equal(a.begin(), a.end(), b.begin()));

    Array<int> c = std::move(b);
    CHECK(c.size() == 12);
    // NOLINTNEXTLINE(bugprone-use-after-move, clang-analyzer-cplusplus.Move): checks the documented moved-from state
    CHECK(b.size() == 0);
    CHECK(b.data() == nullptr);

    Span<const int> s = c.span();
    CHECK(s.size() == 12);
    c.clear();
    CHECK(c.empty());
    c.reset();
    CHECK(c.capacity() == 0);
}

TEST_CASE("Array push_back of an element of itself survives reallocation") {
    Array<std::string> a;
    a.push_back("first-string-long-enough-to-allocate");
    for (int i = 0; i < 40; ++i) a.push_back(a[0]);
    CHECK(a.size() == 41);
    for (const auto& s : a) CHECK(s == "first-string-long-enough-to-allocate");
    a.append(Span<const std::string>(a.data(), 5));
    CHECK(a.size() == 46);
}

TEST_CASE("Array tracks non-trivial lifetimes") {
    Tracked::live = 0;
    {
        Array<Tracked> a;
        for (int i = 0; i < 33; ++i) a.emplace_back(i);
        CHECK(Tracked::live == 33);
        a.erase(3);
        a.erase_swap(0);
        CHECK(Tracked::live == 31);
        a.insert(2, Tracked(99));
        CHECK(Tracked::live == 32);
        CHECK(a[2].value == 99);
        a.resize(5);
        CHECK(Tracked::live == 5);
    }
    CHECK(Tracked::live == 0);
}

TEST_CASE("Array memory is attributed to its tag") {
    const MemStats before = mem_stats(MemTag::Effects);
    {
        Array<u8> bytes(MemTag::Effects);
        bytes.resize(4096);
        CHECK(mem_stats(MemTag::Effects).current >= before.current + 4096);
    }
    CHECK(mem_stats(MemTag::Effects).current == before.current);
}

TEST_CASE("Pool allocation, free, index_of and for_each") {
    Pool<Tracked> pool;
    Tracked::live = 0;
    REQUIRE(pool.init(4));
    Tracked* a = pool.alloc(1);
    Tracked* b = pool.alloc(2);
    Tracked* c = pool.alloc(3);
    Tracked* d = pool.alloc(4);
    CHECK(pool.full());
    CHECK(pool.alloc(5) == nullptr);
    CHECK(Tracked::live == 4);
    CHECK(pool.index_of(a) == 0);
    CHECK(pool.index_of(d) == 3);
    CHECK(pool.at(2) == c);

    pool.free(b);
    CHECK(Tracked::live == 3);
    CHECK(pool.live_count() == 3);
    CHECK(pool.at(1) == nullptr);
    Tracked* e = pool.alloc(5);
    CHECK(pool.index_of(e) == 1);  // freed slot reused

    int sum = 0;
    int visited = 0;
    pool.for_each([&](Tracked& t) {
        sum += t.value;
        ++visited;
    });
    CHECK(visited == 4);
    CHECK(sum == 1 + 5 + 3 + 4);

    // Freeing during iteration is allowed.
    pool.for_each([&](Tracked& t) {
        if (t.value == 3) pool.free(&t);
    });
    CHECK(pool.live_count() == 3);
    pool.shutdown();
    CHECK(Tracked::live == 0);
}

TEST_CASE("Pool rejects foreign pointers") {
    grim_test::AssertCapture asserts;
    grim_test::LogCapture log;
    Pool<int> pool;
    REQUIRE(pool.init(2));
    int outside = 0;
    pool.free(&outside);
    CHECK(asserts.failures() == 1);
    CHECK(pool.live_count() == 0);
}

TEST_CASE("Handle packing matches the EntityHandle layout") {
    const Handle h{1234, 0x1ABCDE};
    const u32 packed = pack_handle32(h);
    CHECK((packed & 0x7FFu) == 1234u);
    CHECK((packed >> 11) == 0x1ABCDEu);
    CHECK(unpack_handle32(packed) == h);
    CHECK_FALSE(Handle{}.is_valid());
    CHECK(pack_handle32(Handle{}) == 0u);
}

TEST_CASE("HandleMap generations invalidate stale handles") {
    HandleMap<int> map;
    REQUIRE(map.init(3));
    const Handle a = map.add(10);
    const Handle b = map.add(20);
    const Handle c = map.add(30);
    CHECK(map.full());
    CHECK_FALSE(map.add(40).is_valid());
    CHECK(*map.get(b) == 20);

    CHECK(map.remove(b));
    CHECK_FALSE(map.valid(b));
    CHECK(map.get(b) == nullptr);
    CHECK_FALSE(map.remove(b));  // double remove

    const Handle d = map.add(50);  // reuses b's slot with a new generation
    CHECK(d.index == b.index);
    CHECK(d.generation != b.generation);
    CHECK(map.get(b) == nullptr);
    CHECK(*map.get(d) == 50);
    CHECK(map.size() == 3);

    int sum = 0;
    map.for_each([&](Handle h, int& v) {
        CHECK(map.valid(h));
        sum += v;
    });
    CHECK(sum == 10 + 50 + 30);

    // Handles round-trip through the compact packing.
    CHECK(*map.get(unpack_handle32(pack_handle32(c))) == 30);
    map.clear();
    CHECK(map.empty());
    CHECK_FALSE(map.valid(a));
}

TEST_CASE("HandleMap frees slots in FIFO order and wraps generations") {
    HandleMap<int> map;
    REQUIRE(map.init(4));
    Handle h[4];
    for (int i = 0; i < 4; ++i) h[i] = map.add(i);
    map.remove(h[2]);
    map.remove(h[0]);
    CHECK(map.add(7).index == 2u);  // first freed, first reused
    CHECK(map.add(8).index == 0u);

    // Generations stay within 21 bits and never become 0.
    HandleMap<int> one;
    REQUIRE(one.init(1));
    Handle last{};
    bool all_valid = true;
    for (u32 i = 0; i < (1u << 21) + 5; ++i) {
        last = one.add(1);
        all_valid &= last.is_valid() && last.generation <= kHandleGenerationMask;
        one.remove(last);
    }
    CHECK(all_valid);
    CHECK(last.generation >= 1u);
}

TEST_CASE("HashMap insert/find/remove/assign") {
    HashMap<u32, int> map;
    CHECK(map.find(1) == nullptr);
    CHECK(map.insert(1, 100));
    CHECK_FALSE(map.insert(1, 200));  // no overwrite
    CHECK(*map.find(1) == 100);
    map.insert_or_assign(1, 300);
    CHECK(*map.find(1) == 300);
    map.get_or_insert(2) += 5;
    CHECK(*map.find(2) == 5);
    CHECK(map.size() == 2);
    CHECK(map.find_or(99, -1) == -1);
    CHECK(map.remove(1));
    CHECK_FALSE(map.remove(1));
    CHECK(map.find(1) == nullptr);
    CHECK(map.size() == 1);
    map.clear();
    CHECK(map.empty());
}

namespace {
// Forces every key into the same bucket to exercise probing and tombstones.
struct CollidingHash {
    u64 operator()(u32) const { return 7; }
};
}  // namespace

TEST_CASE("HashMap tombstones keep probe chains intact") {
    HashMap<u32, int, CollidingHash> map;
    for (u32 i = 0; i < 10; ++i) map.insert(i, static_cast<int>(i));
    // Remove from the middle of the chain: later keys must still be found.
    CHECK(map.remove(3));
    CHECK(map.remove(5));
    CHECK(map.tombstone_count() == 2);
    for (u32 i = 0; i < 10; ++i) {
        if (i == 3 || i == 5) {
            CHECK(map.find(i) == nullptr);
        } else {
            REQUIRE(map.find(i) != nullptr);
            CHECK(*map.find(i) == static_cast<int>(i));
        }
    }
    // Re-inserting reuses a tombstone.
    CHECK(map.insert(42, 42));
    CHECK(map.tombstone_count() == 1);
    // Removing the end of the chain leaves an empty slot, not a tombstone.
    HashMap<u32, int, CollidingHash> tail;
    tail.insert(1, 1);
    tail.insert(2, 2);
    CHECK(tail.remove(2));
    CHECK(tail.tombstone_count() == 0);
}

TEST_CASE("HashMap churn rehashes in place instead of growing") {
    HashMap<u64, u64> map;
    map.reserve(32);
    const usize capacity = map.capacity();
    for (u64 round = 0; round < 10000; ++round) {
        map.insert(round, round * 2);
        if (round >= 8) CHECK(map.remove(round - 8));
    }
    CHECK(map.size() == 8);
    CHECK(map.capacity() == capacity);
    for (u64 k = 10000 - 8; k < 10000; ++k) CHECK(*map.find(k) == k * 2);
}

TEST_CASE("HashMap randomized against std::unordered_map") {
    HashMap<u32, u32> map;
    std::unordered_map<u32, u32> reference;
    Rng rng(1234, 5);
    for (int op = 0; op < 50000; ++op) {
        const u32 key = rng.next_below(2000);
        const u32 action = rng.next_below(3);
        if (action == 0) {
            const u32 value = rng.next_u32();
            const bool inserted = map.insert(key, value);
            const bool ref_inserted = reference.emplace(key, value).second;
            REQUIRE(inserted == ref_inserted);
        } else if (action == 1) {
            REQUIRE(map.remove(key) == (reference.erase(key) == 1));
        } else {
            const u32* v = map.find(key);
            auto it = reference.find(key);
            REQUIRE((v != nullptr) == (it != reference.end()));
            if (v) REQUIRE(*v == it->second);
        }
    }
    CHECK(map.size() == reference.size());
    usize iterated = 0;
    for (auto kv : map) {
        REQUIRE(reference.count(kv.key) == 1);
        REQUIRE(reference[kv.key] == kv.value);
        ++iterated;
    }
    CHECK(iterated == reference.size());
}

TEST_CASE("HashMap with StringId keys and non-trivial values") {
    HashMap<StringId, std::string> map;
    map.insert("fireball"_sid, "Fireball");
    map.insert(string_id("frost"), "Frostshard");
    CHECK(*map.find("frost"_sid) == "Frostshard");
    HashMap<StringId, std::string> copy;
    copy.copy_from(map);
    CHECK(copy.size() == 2);
    HashMap<StringId, std::string> moved = std::move(copy);
    CHECK(*moved.find("fireball"_sid) == "Fireball");
    // Removing during iteration is allowed.
    for (auto kv : moved) {
        if (kv.key == "fireball"_sid) moved.remove(kv.key);
    }
    CHECK(moved.size() == 1);
}

TEST_CASE("RingBuffer FIFO and overwrite") {
    RingBuffer<int, 3> ring;
    CHECK(ring.push_back(1));
    CHECK(ring.push_back(2));
    CHECK(ring.push_back(3));
    CHECK_FALSE(ring.push_back(4));
    CHECK(ring.front() == 1);
    CHECK(ring.back() == 3);
    int out = 0;
    CHECK(ring.pop_front(&out));
    CHECK(out == 1);
    ring.push_back(4);  // wraps
    CHECK(ring[0] == 2);
    CHECK(ring[2] == 4);
    ring.push_back_overwrite(5);
    CHECK(ring.size() == 3);
    CHECK(ring[0] == 3);
    CHECK(ring[2] == 5);
    CHECK(ring.pop_back(&out));
    CHECK(out == 5);
    ring.clear();
    CHECK(ring.empty());
    CHECK_FALSE(ring.pop_front());
}

TEST_CASE("BitArray set/test/count/find") {
    BitArray bits;
    bits.resize(130);
    CHECK(bits.none());
    bits.set(0);
    bits.set(64);
    bits.set(129);
    CHECK(bits.count_set() == 3);
    CHECK(bits.test(64));
    CHECK_FALSE(bits.test(63));
    CHECK(bits.find_first_set() == 0);
    CHECK(bits.find_first_set(1) == 64);
    CHECK(bits.find_first_set(65) == 129);
    CHECK(bits.find_first_set(130) == BitArray::kNotFound);
    CHECK(bits.find_first_clear() == 1);
    bits.toggle(64);
    CHECK_FALSE(bits.test(64));
    bits.set_all();
    CHECK(bits.count_set() == 130);  // tail bits beyond size stay clear
    CHECK(bits.find_first_clear() == BitArray::kNotFound);
    bits.assign(5, false);
    CHECK(bits.find_first_clear() == 5);
    bits.clear_all();
    CHECK(bits.none());

    BitArray other;
    other.resize(130);
    other.set(7);
    bits.or_with(other);
    CHECK(bits.test(7));
    bits.resize(10);
    CHECK(bits.count_set() == 1);
}

TEST_CASE("FixedString assign/append/format and truncation") {
    FixedString<8> s;
    CHECK(s.empty());
    CHECK(s.capacity() == 7);
    CHECK(s.assign("abc"));
    CHECK(s.append("def"));
    CHECK(s == "abcdef");
    CHECK_FALSE(s.append("ghij"));  // truncated
    CHECK(s.view() == "abcdefg");
    CHECK(s.size() == 7);
    CHECK(s.format("%d-%d", 12, 34));
    CHECK(s == "12-34");
    CHECK_FALSE(s.append_format("%s", "longer"));
    CHECK(s.size() == 7);
    CHECK(std::string(s.c_str()) == "12-34lo");
    s.truncate(2);
    CHECK(s == "12");
    FixedString<32> t("hello");
    CHECK(t.length() == 5);
}

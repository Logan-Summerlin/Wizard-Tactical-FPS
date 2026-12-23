// Tests for engine/core containers: random operations on a container and a std:: model side by side, with a value type
// that counts live instances; every seed and step is captured.
#include <doctest.h>

#include <algorithm>
#include <deque>
#include <iterator>
#include <set>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

#include "core_test_util.h"
#include "engine/core/containers.h"
#include "engine/core/rng.h"

using namespace grim;

namespace {

struct Val {
    static int live;
    std::string s;
    Val() : s("default-constructed-value-with-heap-storage") { ++live; }
    explicit Val(u32 v) : s("value-" + std::to_string(v) + "-with-heap-storage-xxxxxxxxxxxxxxxx") { ++live; }
    Val(const Val& o) : s(o.s) { ++live; }
    Val(Val&& o) noexcept : s(std::move(o.s)) { ++live; }
    Val& operator=(const Val& o) = default;
    Val& operator=(Val&& o) noexcept = default;
    ~Val() { --live; }
    bool operator==(const Val& o) const { return s == o.s; }
};
int Val::live = 0;

template <typename C, typename M>
bool same(const C& c, const M& model) {
    if (c.size() != model.size()) return false;
    for (usize i = 0; i < model.size(); ++i) {
        if (!(c[i] == model[i])) return false;
    }
    return true;
}

auto at(std::vector<Val>& m, usize i) { return m.begin() + static_cast<std::ptrdiff_t>(i); }

void model_erase_swap(std::vector<Val>& m, usize i) {
    if (i != m.size() - 1) m[i] = m.back();
    m.pop_back();
}

// Forces every key into the same bucket to exercise probing and tombstones.
struct CollidingHash {
    u64 operator()(u32) const { return 7; }
};

}  // namespace

TEST_CASE("containers property: Array matches std::vector, also when an argument aliases the array") {
    for (u64 seed = 1; seed <= 8; ++seed) {
        CAPTURE(seed);
        Rng rng(seed, 11);
        Array<Val> a;
        std::vector<Val> m;
        for (int step = 0; step < 3000; ++step) {
            CAPTURE(step);
            const u32 op = rng.next_below(14);
            CAPTURE(op);
            const usize n = m.size();
            // An existing element (index src), or a new value when the array is empty.
            const usize src = n ? rng.next_below(static_cast<u32>(n)) : 0;
            const Val v = n && rng.next_bool() ? m[src] : Val(rng.next_below(1000));
            const Val& arg = n && v == m[src] ? a[src] : v;
            const usize to = rng.next_below(static_cast<u32>(n + 1));
            const usize count = n ? rng.next_below(static_cast<u32>(n - src + 1)) : 0;
            const std::vector<Val> slice(at(m, src), at(m, src + count));
            if (op == 0) {
                a.push_back(arg);
                m.push_back(v);
            } else if (op == 1) {
                a.emplace_back(5000u);
                m.emplace_back(5000u);
            } else if (op == 2 || op == 3) {
                a.insert(to, arg);
                m.insert(at(m, to), v);
            } else if (op == 4 && n) {
                a.erase(src);
                m.erase(at(m, src));
            } else if (op == 5 && n) {
                a.erase_swap(src);
                model_erase_swap(m, src);
            } else if (op == 6) {
                a.resize(to + 5);
                m.resize(to + 5);
            } else if (op == 7) {
                a.resize(to * 2, arg);
                m.resize(to * 2, v);
            } else if (op == 8 && step % 8 == 0) {
                a.clear();
                m.clear();
            } else if (op == 9) {
                a.reserve(n * 2);
            } else if (op == 10) {
                a.shrink_to_fit();
            } else if (op == 11) {
                a.append(Span<const Val>(a.data() + src, count));
                m.insert(m.end(), slice.begin(), slice.end());
            } else if (op == 12) {
                a.copy_from(Span<const Val>(a.data() + src, count));
                m = slice;
            } else if (op == 13) {
                Array<Val> tmp = std::move(a);
                // NOLINTNEXTLINE(bugprone-use-after-move, clang-analyzer-cplusplus.Move): the documented moved-from state
                CHECK(a.empty());
                a = std::move(tmp);
            }
            REQUIRE(same(a, m));
            REQUIRE(a.capacity() >= a.size());
            REQUIRE(Val::live == static_cast<int>(a.size() + m.size() + slice.size()) + 1);  // + v
        }
        CHECK(a.find_index(Val(99999)) == -1);
        if (!m.empty()) CHECK(a.find_index(m.back()) == std::find(m.begin(), m.end(), m.back()) - m.begin());
    }
    CHECK(Val::live == 0);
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

TEST_CASE("containers property: FixedArray matches a bounded std::vector") {
    {
        Rng rng(2718);
        FixedArray<Val, 12> a;
        std::vector<Val> m;
        for (int step = 0; step < 5000; ++step) {
            CAPTURE(step);
            const u32 op = rng.next_below(9);
            const Val v(rng.next_below(1000));
            const usize n = m.size();
            const usize i = n ? rng.next_below(static_cast<u32>(n)) : 0;
            if (op < 3) {
                CHECK(a.push_back(v) == (n < 12));
                if (n < 12) m.push_back(v);
            } else if (op == 3) {
                CHECK((a.emplace_back(5u) != nullptr) == (n < 12));
                if (n < 12) m.emplace_back(5u);
            } else if (op == 4 && n) {
                a.pop_back();
                m.pop_back();
            } else if (op == 5 && n) {
                a.erase(i);
                m.erase(at(m, i));
            } else if (op == 6 && n) {
                a.erase_swap(i);
                model_erase_swap(m, i);
            } else if (op == 7) {
                FixedArray<Val, 12> copy(a);
                FixedArray<Val, 12> moved(std::move(copy));
                // NOLINTNEXTLINE(bugprone-use-after-move, clang-analyzer-cplusplus.Move): the documented moved-from state
                CHECK(copy.empty());
                a = moved;
            } else if (op == 8 && step % 10 == 0) {
                a.clear();
                m.clear();
            }
            REQUIRE(same(a, m));
            REQUIRE(a.full() == (m.size() == 12));
            CHECK(a.find_index(v) ==
                  (std::find(m.begin(), m.end(), v) == m.end() ? -1 : std::find(m.begin(), m.end(), v) - m.begin()));
            REQUIRE(Val::live == static_cast<int>(a.size() + m.size()) + 1);
        }
    }
    CHECK(Val::live == 0);
}

TEST_CASE("containers property: RingBuffer matches a bounded std::deque") {
    {
        Rng rng(13);
        RingBuffer<Val, 7> r;
        std::deque<Val> m;
        for (int step = 0; step < 5000; ++step) {
            CAPTURE(step);
            const Val v(rng.next_below(1000));
            const u32 op = rng.next_below(10);
            Val out(0);
            if (op < 5) {
                CHECK(r.push_back(v) == (m.size() < 7));
                if (m.size() < 7) m.push_back(v);
            } else if (op < 8) {
                CHECK(r.pop_front(&out) == !m.empty());
                if (!m.empty()) {
                    CHECK(out == m.front());
                    m.pop_front();
                }
            } else if (op == 8) {
                CHECK(r.pop_back(&out) == !m.empty());
                if (!m.empty()) {
                    CHECK(out == m.back());
                    m.pop_back();
                }
            } else if (step % 8 == 0) {
                r.clear();
                m.clear();
            } else {
                const RingBuffer<Val, 7> copy(r);
                r = copy;
            }
            REQUIRE(same(r, m));
            REQUIRE(r.full() == (m.size() == 7));
            REQUIRE(Val::live == static_cast<int>(r.size() + m.size()) + 2);  // + v, out
        }
    }
    CHECK(Val::live == 0);
}

TEST_CASE("containers property: HandleMap matches a model and never resurrects stale handles") {
    {
        Rng rng(4711);
        HandleMap<Val> map;
        REQUIRE(map.init(40));
        std::vector<std::pair<Handle, std::string>> live;
        std::vector<Handle> dead;
        std::set<std::pair<u32, u32>> issued;  // every (index, generation) handed out
        for (int step = 0; step < 20000; ++step) {
            CAPTURE(step);
            if (rng.next_bool()) {
                const Handle h = map.add(Val(rng.next_below(100000)));
                CHECK(h.is_valid() == (live.size() < 40));
                if (h.is_valid()) {
                    REQUIRE(issued.insert({h.index, h.generation}).second);
                    REQUIRE(h.generation <= kHandleGenerationMask);
                    live.emplace_back(h, map.get(h)->s);
                }
            } else if (!live.empty()) {
                const usize k = rng.next_below(static_cast<u32>(live.size()));
                CHECK(map.remove(live[k].first));
                CHECK_FALSE(map.remove(live[k].first));
                dead.push_back(live[k].first);
                live[k] = live.back();
                live.pop_back();
            }
            REQUIRE(map.size() == live.size());
            for (const auto& [h, value] : live) REQUIRE(map.get(h)->s == value);
            // Stale and garbage handles stay dead even after their slot was reused.
            if (!dead.empty()) REQUIRE(map.get(dead[rng.next_below(static_cast<u32>(dead.size()))]) == nullptr);
            REQUIRE(map.get(Handle{rng.next_below(100), 0}) == nullptr);
            REQUIRE(map.get(Handle{40 + rng.next_below(100), rng.next_u32()}) == nullptr);
            REQUIRE(Val::live == static_cast<int>(live.size()));
        }
        usize seen = 0;
        map.for_each([&](Handle h, Val& v) {
            ++seen;
            CHECK(map.get(h) == &v);
        });
        CHECK(seen == live.size());
        map.clear();
        CHECK(map.empty());
    }
    CHECK(Val::live == 0);
}

TEST_CASE("HandleMap reuses slots in FIFO order and wraps generations") {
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
    bool all_valid = true;
    for (u32 i = 0; i < (1u << 21) + 5; ++i) {
        const Handle last = one.add(1);
        all_valid &= last.is_valid() && last.generation <= kHandleGenerationMask;
        one.remove(last);
    }
    CHECK(all_valid);
}

TEST_CASE_TEMPLATE("containers property: HashMap matches std::unordered_map", H, Hash<u32>, CollidingHash) {
    {
        Rng rng(99, 3);
        HashMap<u32, Val, H> map;
        std::unordered_map<u32, Val> m;
        const u32 keys = std::is_same_v<H, CollidingHash> ? 24 : 300;
        for (int step = 0; step < 20000; ++step) {
            CAPTURE(step);
            const u32 key = rng.next_below(keys);
            const Val v(rng.next_below(100000));
            const u32 op = rng.next_below(8);
            if (op < 3) {
                CHECK(map.insert(key, v) == m.emplace(key, v).second);  // never overwrites
            } else if (op == 3) {
                CHECK(map.get_or_insert(key) == m[key]);
            } else if (op < 7) {
                CHECK(map.remove(key) == (m.erase(key) == 1));
            } else if (step % 20 == 0) {  // remove a subset while iterating
                for (auto kv : map) {
                    if (kv.key % 3u == 0) map.remove(kv.key);
                }
                std::erase_if(m, [](const auto& kv) { return kv.first % 3u == 0; });
            } else if (step % 50 == 1) {
                HashMap<u32, Val, H> copy;
                copy.copy_from(map);
                map.clear();
                CHECK(map.empty());
                map = std::move(copy);
            }
            REQUIRE(map.size() == m.size());
            const Val* found = map.find(key);
            const auto it = m.find(key);
            REQUIRE((found != nullptr) == (it != m.end()));
            if (found) REQUIRE(*found == it->second);
        }
        usize n = 0;
        for (auto kv : map) {
            CHECK(kv.value == m.at(kv.key));
            ++n;
        }
        CHECK(n == m.size());
    }
    CHECK(Val::live == 0);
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
}

TEST_CASE("containers property: FixedString matches a truncating std::string") {
    Rng rng(5);
    FixedString<16> s;
    std::string m;
    for (int step = 0; step < 10000; ++step) {
        CAPTURE(step);
        std::string t(rng.next_below(22), static_cast<char>('a' + rng.next_below(26)));
        std::string full;
        bool ok = false;
        switch (rng.next_below(6)) {
            case 0:
                full = t;
                ok = s.assign(t);
                break;
            case 1:
                full = m + t;
                ok = s.append(t);
                break;
            case 2:
                full = m + '#';
                ok = s.append_char('#');
                break;
            case 3:
                full = t + "-7";
                ok = s.format("%s%d", t.c_str(), -7);
                break;
            case 4:
                full = m + t;
                ok = s.append_format("%s", t.c_str());
                break;
            default:  // a slice of itself
                full = m.substr(m.size() / 2);
                ok = s.assign(s.view().substr(s.size() / 2));
                break;
        }
        m = full.substr(0, 15);
        REQUIRE(ok == (full.size() <= 15));
        REQUIRE(s == m);
        REQUIRE(std::string(s.c_str()) == m);  // NUL-terminated at size()
    }
}

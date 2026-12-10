// [2026-12-10] ctls::count_up<T> 테스트
// - countable : 정수 / 실수, bool / const 타입은 안 됨
// - 기본값 0, 생성자로 시작값 지정 (시작값 생성자는 explicit, 기본 생성자는 아님)
// - add(step = 1) : 락 걸고 더한 뒤 더한 결과를 돌려줌
// - value()       : 락 걸고 현재 값을 읽음, const 에서 호출 가능
// - 복사/이동 금지
#include <gtest/gtest.h>

#include <ctls/count/count_up.hpp>

#include <algorithm>   // std::sort
#include <atomic>      // std::atomic
#include <cstddef>     // std::size_t
#include <cstdint>     // std::int8_t, std::uint8_t, std::int64_t
#include <limits>      // std::numeric_limits
#include <string>      // std::string
#include <thread>      // std::jthread
#include <type_traits> // std::is_*_v, std::is_same_v
#include <utility>     // std::declval
#include <vector>      // std::vector

namespace {
    template <class T>
    concept can_add_default = requires(ctls::count_up<T>& c) { c.add(); };

    template <class T>
    concept can_add_on_const = requires(const ctls::count_up<T>& c) { c.add(); };

    // 다른 구조체의 멤버로 넣고 집합체 초기화 (기본 생성자가 explicit 이면 안 됨)
    struct holder {
        int id;
        ctls::count_up<int> counter;
    };
} // namespace

// ==================== 컴파일 단계 확인 ====================

// countable : 정수 / 실수만
static_assert(ctls::countable<int>);
static_assert(ctls::countable<unsigned>);
static_assert(ctls::countable<std::int8_t>);
static_assert(ctls::countable<std::uint8_t>);
static_assert(ctls::countable<std::int64_t>);
static_assert(ctls::countable<float>);
static_assert(ctls::countable<double>);
static_assert(ctls::countable<volatile int>); // const 만 막음
static_assert(!ctls::countable<bool>);
static_assert(!ctls::countable<const bool>);
static_assert(!ctls::countable<const int>); // add 에서 대입이 안 되므로 막음
static_assert(!ctls::countable<const double>);
static_assert(!ctls::countable<int*>);
static_assert(!ctls::countable<std::string>);

// 생성 / 복사·이동 금지 (mutex 를 가지고 있음)
static_assert(std::is_default_constructible_v<ctls::count_up<int>>);
static_assert(std::is_constructible_v<ctls::count_up<int>, int>);
static_assert(!std::is_copy_constructible_v<ctls::count_up<int>>);
static_assert(!std::is_copy_assignable_v<ctls::count_up<int>>);
static_assert(!std::is_move_constructible_v<ctls::count_up<int>>);
static_assert(!std::is_move_assignable_v<ctls::count_up<int>>);

// 시작값 생성자는 explicit -> count_up<int> c = 5; 는 안 됨
static_assert(!std::is_convertible_v<int, ctls::count_up<int>>);

// 기본 생성자는 explicit 이 아님 -> holder h{1}; 집합체 초기화 가능
static_assert(std::is_aggregate_v<holder>);

// add 는 T 를 돌려주고, const 에서는 못 부름
static_assert(std::is_same_v<decltype(std::declval<ctls::count_up<int>&>().add()), int>);
static_assert(std::is_same_v<decltype(std::declval<ctls::count_up<double>&>().add(0.5)), double>);
static_assert(can_add_default<std::uint8_t>);
static_assert(!can_add_on_const<int>);

// value 는 const 에서 호출 가능, T 를 돌려줌
static_assert(std::is_same_v<decltype(std::declval<const ctls::count_up<int>&>().value()), int>);
static_assert(
    std::is_same_v<decltype(std::declval<const ctls::count_up<double>&>().value()), double>);

// ==================== 시작값 / value ====================

TEST(CountUp, DefaultStartsAtZero) {
    ctls::count_up<int> c;
    EXPECT_EQ(c.value(), 0);
    EXPECT_EQ(c.add(), 1);
    EXPECT_EQ(c.add(), 2);
    EXPECT_EQ(c.add(), 3);
    EXPECT_EQ(c.value(), 3);
}

TEST(CountUp, InitialValue) {
    ctls::count_up<int> c{10};
    EXPECT_EQ(c.value(), 10);
    EXPECT_EQ(c.add(), 11);
}

TEST(CountUp, ValueDoesNotChange) {
    ctls::count_up<int> c{7};
    EXPECT_EQ(c.value(), 7);
    EXPECT_EQ(c.value(), 7);
    EXPECT_EQ(c.add(0), 7); // add(0) 도 값만 읽음
    EXPECT_EQ(c.value(), 7);
}

TEST(CountUp, ValueOnConstRef) {
    ctls::count_up<int> c;
    (void)c.add(5);
    const ctls::count_up<int>& cref = c;
    EXPECT_EQ(cref.value(), 5);
}

TEST(CountUp, AggregateMember) {
    // 기본 생성자가 explicit 이 아니라서 멤버를 {} 로 copy-list-init 할 수 있음
    // (holder h{1}; 도 되지만 -Wextra 의 missing-field-initializers 경고가 나서 {} 를 적음)
    holder h{1, {}};
    EXPECT_EQ(h.id, 1);
    EXPECT_EQ(h.counter.value(), 0);
    EXPECT_EQ(h.counter.add(), 1);
}

TEST(CountUp, CopyListInitEmpty) {
    ctls::count_up<int> c = {}; // 기본 생성자 copy-list-init
    EXPECT_EQ(c.value(), 0);
}

// ==================== step ====================

TEST(CountUp, CustomStep) {
    ctls::count_up<int> c;
    EXPECT_EQ(c.add(5), 5);
    EXPECT_EQ(c.add(10), 15);
    EXPECT_EQ(c.value(), 15);
}

TEST(CountUp, NegativeStepDecrements) {
    ctls::count_up<int> c{3};
    EXPECT_EQ(c.add(-1), 2);
    EXPECT_EQ(c.add(-5), -3);
    EXPECT_EQ(c.value(), -3);
}

TEST(CountUp, Int64BeyondInt32) {
    ctls::count_up<std::int64_t> c{std::numeric_limits<std::int32_t>::max()};
    EXPECT_EQ(c.add(), static_cast<std::int64_t>(std::numeric_limits<std::int32_t>::max()) + 1);
}

// ==================== 부호 없는 정수 ====================

TEST(CountUp, UnsignedWrapsAround) {
    // 부호 없는 정수는 넘치면 0 으로 돌아감 (정의된 동작)
    ctls::count_up<unsigned> c{std::numeric_limits<unsigned>::max()};
    EXPECT_EQ(c.add(), 0U);
    EXPECT_EQ(c.add(), 1U);
}

TEST(CountUp, Uint8WrapsAround) {
    ctls::count_up<std::uint8_t> c{255};
    EXPECT_EQ(c.add(), 0);
    EXPECT_EQ(c.add(3), 3);
    EXPECT_EQ(c.value(), 3);
}

// ==================== 실수 ====================

TEST(CountUp, DoubleDefaultStepIsOne) {
    ctls::count_up<double> c{0.5};
    EXPECT_DOUBLE_EQ(c.add(), 1.5);
    EXPECT_DOUBLE_EQ(c.value(), 1.5);
}

TEST(CountUp, DoubleFractionalStep) {
    ctls::count_up<double> c;
    EXPECT_DOUBLE_EQ(c.add(0.25), 0.25);
    EXPECT_DOUBLE_EQ(c.add(0.5), 0.75);
    EXPECT_DOUBLE_EQ(c.add(-1.0), -0.25);
}

TEST(CountUp, Float) {
    ctls::count_up<float> c{1.0F};
    EXPECT_FLOAT_EQ(c.add(0.5F), 1.5F);
    EXPECT_FLOAT_EQ(c.value(), 1.5F);
}

// ==================== 동시성 ====================
// ThreadSanitizer 없이 돌리면 데이터 경합을 증명하진 못함. 결과 불일치만 확인

TEST(CountUp, ConcurrentAddTotal) {
    constexpr int threads = 8;
    constexpr int per_thread = 10000;

    ctls::count_up<int> c;
    {
        std::vector<std::jthread> workers;
        for (int t = 0; t < threads; ++t) {
            workers.emplace_back([&c] {
                for (int i = 0; i < per_thread; ++i) {
                    (void)c.add();
                }
            });
        }
    } // join

    EXPECT_EQ(c.value(), threads * per_thread);
}

TEST(CountUp, ConcurrentReturnValuesAreUnique) {
    // 락 안에서 더하고 읽으므로 add() 가 돌려주는 값은 겹치지 않고 1 ~ N 이 하나씩
    constexpr int threads = 8;
    constexpr int per_thread = 2000;

    ctls::count_up<int> c;
    std::vector<std::vector<int>> seen(threads);
    {
        std::vector<std::jthread> workers;
        for (int t = 0; t < threads; ++t) {
            workers.emplace_back([&c, &seen, t] {
                seen[t].reserve(per_thread);
                for (int i = 0; i < per_thread; ++i) {
                    seen[t].push_back(c.add());
                }
            });
        }
    }

    std::vector<int> all;
    all.reserve(static_cast<std::size_t>(threads * per_thread));
    for (const auto& v : seen) {
        all.insert(all.end(), v.begin(), v.end());
    }
    std::sort(all.begin(), all.end());
    ASSERT_EQ(all.size(), static_cast<std::size_t>(threads * per_thread));
    for (std::size_t i = 0; i < all.size(); ++i) {
        ASSERT_EQ(all[i], static_cast<int>(i) + 1) << "index " << i;
    }
}

TEST(CountUp, ConcurrentUpAndDown) {
    // +1 스레드와 -1 스레드가 같은 횟수면 결과는 시작값
    constexpr int pairs = 4;
    constexpr int per_thread = 10000;

    ctls::count_up<long> c{100};
    {
        std::vector<std::jthread> workers;
        for (int t = 0; t < pairs; ++t) {
            workers.emplace_back([&c] {
                for (int i = 0; i < per_thread; ++i) {
                    (void)c.add(1);
                }
            });
            workers.emplace_back([&c] {
                for (int i = 0; i < per_thread; ++i) {
                    (void)c.add(-1);
                }
            });
        }
    }
    EXPECT_EQ(c.value(), 100);
}

TEST(CountUp, ConcurrentValueWhileAdding) {
    // 더하는 도중에 value() 를 읽어도 값이 줄어들지 않고, 범위를 벗어나지 않음
    constexpr int total = 20000;

    ctls::count_up<int> c;
    std::atomic<bool> monotonic{true};
    std::atomic<bool> in_range{true};
    {
        std::jthread writer{[&c] {
            for (int i = 0; i < total; ++i) {
                (void)c.add();
            }
        }};
        std::jthread reader{[&] {
            int last = 0;
            for (int i = 0; i < 5000; ++i) {
                const int v = c.value();
                if (v < last) {
                    monotonic = false;
                }
                if (v < 0 || v > total) {
                    in_range = false;
                }
                last = v;
            }
        }};
    }

    EXPECT_TRUE(monotonic.load());
    EXPECT_TRUE(in_range.load());
    EXPECT_EQ(c.value(), total);
}
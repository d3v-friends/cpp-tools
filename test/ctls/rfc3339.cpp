// [2026-12-22] ctls::rfc3339::operator== / from() 테스트
// - operator== : 정규화된 문자열(_string, ms 단위)끼리 비교. != 는 C++20 이 자동으로 만들어 줌
//   - "Z"/"z", "T"/"t", ".5"/".500", 소수 4자리 이상 버림 -> 같은 시각이면 같음
//   - time_point 는 ms 아래(us, ns)를 버리고 비교
//   - _is_valid 도 같이 비교 : 무효 객체끼리는 같음, 무효와 유효는 다름
// - from(optional<string>) -> optional<rfc3339>
//   - nullopt 이거나 잘못된 문자열이면 nullopt, 맞으면 정규화된 rfc3339
//   - 값이 있으면 항상 유효한 객체 (from_string(optional<string>) 과 같은 결과)
#include <chrono>      // std::chrono::system_clock, std::chrono::sys_days, std::chrono::milliseconds
#include <concepts>    // std::equality_comparable, std::same_as
#include <optional>    // std::optional, std::nullopt
#include <string>      // std::string
#include <string_view> // std::string_view
#include <type_traits> // std::is_convertible_v
#include <utility>     // std::move, std::forward

#include <ctls/time/rfc3339.hpp>
#include <gtest/gtest.h>

namespace {
    using namespace std::chrono;
    using namespace std::chrono_literals;

    constexpr const char* max_str = "9999-12-31T23:59:59.999Z";

    // from() 에 넘길 수 있는지 (반환은 optional<rfc3339>)
    template <class A>
    concept can_from = requires(A&& a) {
        { ctls::rfc3339::from(std::forward<A>(a)) } -> std::same_as<std::optional<ctls::rfc3339>>;
    };

    // 문자열과 바로 비교할 수 있는지 (생성자가 explicit 이라 안 됨)
    template <class A>
    concept can_eq_with = requires(const ctls::rfc3339& r, A&& a) { r == std::forward<A>(a); };

    // 2026-12-22T10:20:30.000Z
    system_clock::time_point base_tp() {
        return sys_days{2026y / December / 22} + 10h + 20min + 30s;
    }
} // namespace

// ==================== 컴파일 단계 확인 ====================

static_assert(std::equality_comparable<ctls::rfc3339>);

// from : nullopt, optional lvalue/rvalue, string, const char* 모두 받음
static_assert(can_from<std::nullopt_t>);
static_assert(can_from<std::optional<std::string>&>);
static_assert(can_from<const std::optional<std::string>&>);
static_assert(can_from<std::optional<std::string>>);
static_assert(can_from<std::string&>);
static_assert(can_from<std::string>);
static_assert(can_from<const char*>);

// 문자열과 직접 비교는 안 됨 (실수로 무효 객체가 만들어지는 것 방지)
static_assert(!can_eq_with<std::string>);
static_assert(!can_eq_with<const char*>);
static_assert(!can_eq_with<std::string_view>);
static_assert(!std::is_convertible_v<std::string, ctls::rfc3339>);

// ==================== operator== ====================

TEST(Rfc3339Equal, SameString) {
    const ctls::rfc3339 a{"2026-12-22T10:20:30.123Z"};
    const ctls::rfc3339 b{"2026-12-22T10:20:30.123Z"};
    EXPECT_TRUE(a == b);
    EXPECT_FALSE(a != b);
}

TEST(Rfc3339Equal, DifferentTime) {
    const ctls::rfc3339 a{"2026-12-22T10:20:30.123Z"};
    EXPECT_NE(a, ctls::rfc3339{"2026-12-22T10:20:30.124Z"}); // 1ms 차이
    EXPECT_NE(a, ctls::rfc3339{"2026-12-22T10:20:31.123Z"}); // 1초 차이
    EXPECT_NE(a, ctls::rfc3339{"2026-12-23T10:20:30.123Z"}); // 1일 차이
}

TEST(Rfc3339Equal, NormalizedFraction) {
    // 비교는 정규화된 문자열 기준 -> 표기가 달라도 같은 시각이면 같음
    const ctls::rfc3339 a{"2026-12-22T10:20:30.000Z"};
    EXPECT_EQ(a, ctls::rfc3339{"2026-12-22T10:20:30Z"});

    const ctls::rfc3339 b{"2026-12-22T10:20:30.500Z"};
    EXPECT_EQ(b, ctls::rfc3339{"2026-12-22T10:20:30.5Z"});
    EXPECT_EQ(b, ctls::rfc3339{"2026-12-22T10:20:30.50Z"});

    // 4자리부터는 버림
    const ctls::rfc3339 c{"2026-12-22T10:20:30.123Z"};
    EXPECT_EQ(c, ctls::rfc3339{"2026-12-22T10:20:30.123456789Z"});
    EXPECT_EQ(c, ctls::rfc3339{"2026-12-22T10:20:30.1239Z"});
}

TEST(Rfc3339Equal, LowercaseSeparators) {
    const ctls::rfc3339 a{"2026-12-22T10:20:30.123Z"};
    EXPECT_EQ(a, ctls::rfc3339{"2026-12-22t10:20:30.123z"});
    EXPECT_EQ(a.to_string(), ctls::rfc3339{"2026-12-22t10:20:30.123z"}.to_string());
}

TEST(Rfc3339Equal, TimePointConstructor) {
    const auto tp = base_tp() + 123ms;
    EXPECT_EQ(ctls::rfc3339{tp}, ctls::rfc3339{tp});
    // 문자열로 만든 것과 time_point 로 만든 것
    EXPECT_EQ(ctls::rfc3339{tp}, ctls::rfc3339{"2026-12-22T10:20:30.123Z"});
}

TEST(Rfc3339Equal, SubMillisecondIgnored) {
    // ms 아래는 버리고 비교 -> time_point 가 달라도 같다고 나옴
    const auto tp = base_tp() + 123ms;
    const ctls::rfc3339 a{tp};
    const ctls::rfc3339 b{tp + 999us};
    EXPECT_EQ(a, b);
    EXPECT_NE(a.time_point(), b.time_point()); // 내부 time_point 는 다름

    EXPECT_NE(a, ctls::rfc3339{tp + 1ms});
}

TEST(Rfc3339Equal, CopyAndMoveEqual) {
    const ctls::rfc3339 a{"2026-12-22T10:20:30.123Z"};
    const ctls::rfc3339 copy = a;
    EXPECT_EQ(copy, a);

    ctls::rfc3339 tmp = a;
    const ctls::rfc3339 moved = std::move(tmp);
    EXPECT_EQ(moved, a);

    const ctls::rfc3339 now{};
    const ctls::rfc3339 now_copy = now;
    EXPECT_EQ(now_copy, now);
}

TEST(Rfc3339Equal, InvalidObjects) {
    // 무효 객체끼리는 같음 (입력 문자열이 달라도), 유효한 객체와는 다름
    const ctls::rfc3339 bad1{"not-a-time"};
    const ctls::rfc3339 bad2{"2026-13-01T00:00:00Z"};
    ASSERT_FALSE(bad1.string().has_value());
    ASSERT_FALSE(bad2.string().has_value());

    EXPECT_TRUE(bad1 == bad2);
    EXPECT_FALSE(bad1 != bad2);
    EXPECT_TRUE(bad1 == bad1); // 자기 자신과 같음
    EXPECT_FALSE(bad1 == ctls::rfc3339{"2026-12-22T10:20:30Z"});
    EXPECT_FALSE(bad1 == ctls::rfc3339::max());
    EXPECT_FALSE(bad1 == ctls::rfc3339{});

    // 복사본과도 같음
    const ctls::rfc3339 bad_copy = bad1;
    EXPECT_EQ(bad_copy, bad1);
}

TEST(Rfc3339Equal, InvalidNotEqualToEpoch) {
    // 무효 객체의 _now 는 기본값(epoch) -> epoch 로 만든 유효 객체와 헷갈리지 않아야 함
    const ctls::rfc3339 bad{"bad"};
    const ctls::rfc3339 epoch{system_clock::time_point{}};
    ASSERT_TRUE(epoch.string().has_value());
    EXPECT_NE(bad, epoch);
    EXPECT_NE(epoch, bad);
}

TEST(Rfc3339Equal, InvalidOnEitherSide) {
    // 무효 객체가 어느 쪽에 있어도 결과가 같음
    const ctls::rfc3339 bad{"bad"};
    const ctls::rfc3339 good{"2026-12-22T10:20:30Z"};
    EXPECT_FALSE(bad == good);
    EXPECT_FALSE(good == bad);
    EXPECT_TRUE(bad != good);
    EXPECT_TRUE(good != bad);
}

TEST(Rfc3339Equal, MaxEqualsItself) {
    EXPECT_EQ(ctls::rfc3339::max(), ctls::rfc3339::max());
    EXPECT_EQ(ctls::rfc3339::max(), ctls::rfc3339{max_str});
    EXPECT_NE(ctls::rfc3339::max(), ctls::rfc3339{});
}

TEST(Rfc3339Equal, Symmetric) {
    const ctls::rfc3339 a{"2026-12-22T10:20:30Z"};
    const ctls::rfc3339 b{"2026-12-22T10:20:30.000z"};
    const ctls::rfc3339 c{"2026-12-22T10:20:31Z"};
    EXPECT_EQ(a == b, b == a);
    EXPECT_EQ(a == c, c == a);
    EXPECT_EQ(a != c, c != a);
}

// ==================== from() ====================

TEST(Rfc3339From, NulloptGivesNullopt) {
    EXPECT_FALSE(ctls::rfc3339::from(std::nullopt).has_value());

    const std::optional<std::string> none;
    EXPECT_FALSE(ctls::rfc3339::from(none).has_value());
}

TEST(Rfc3339From, ValidString) {
    const std::optional<std::string> s = "2026-12-22T10:20:30.5Z";
    const auto r = ctls::rfc3339::from(s);
    ASSERT_TRUE(r.has_value());

    EXPECT_EQ(*r, ctls::rfc3339{"2026-12-22T10:20:30.500Z"});
    EXPECT_EQ(r->to_string(), "2026-12-22T10:20:30.500Z"); // 정규화된 문자열
    EXPECT_EQ(r->time_point(), base_tp() + 500ms);
    EXPECT_EQ(s, "2026-12-22T10:20:30.5Z"); // 원본은 그대로
}

TEST(Rfc3339From, StringAndCharPointer) {
    const std::string s = "2026-12-22T10:20:30Z";
    const ctls::rfc3339 expected{s};

    EXPECT_EQ(ctls::rfc3339::from(s), expected); // optional == 값 : 값이 있고 같을 때만 true
    EXPECT_EQ(ctls::rfc3339::from(std::string{"2026-12-22T10:20:30Z"}), expected);
    EXPECT_EQ(ctls::rfc3339::from("2026-12-22T10:20:30Z"), expected);
}

TEST(Rfc3339From, InvalidStringGivesNullopt) {
    for (const char* bad : {"", "abc", "2026-12-22", "2026-12-22T10:20:30", "2026-12-22T10:20:30+09:00",
                            "2026-02-30T00:00:00Z", "2026-12-22T24:00:00Z", "2026-12-22T10:20:30.Z"}) {
        SCOPED_TRACE(bad);
        EXPECT_FALSE(ctls::rfc3339::from(std::optional<std::string>{bad}).has_value());
        EXPECT_FALSE(ctls::rfc3339::from(std::string{bad}).has_value());
        EXPECT_FALSE(ctls::rfc3339::from(bad).has_value());
    }
}

TEST(Rfc3339From, SameAsFromString) {
    // from(optional<string>) 과 from_string(optional<string>) 은 모든 입력에서 같은 결과
    for (const std::optional<std::string>& s :
         {std::optional<std::string>{}, std::optional<std::string>{"bad"},
          std::optional<std::string>{"2026-12-22T10:20:30.123Z"}, std::optional<std::string>{max_str}}) {
        const auto a = ctls::rfc3339::from(s);
        const auto b = ctls::rfc3339::from_string(s);
        ASSERT_EQ(a.has_value(), b.has_value());
        if (a) {
            EXPECT_EQ(*a, *b);
        }
    }
}

TEST(Rfc3339From, ValueAlwaysValid) {
    // 값이 들어 있으면 항상 유효한 객체 -> 자기 자신과 같음
    for (const char* s : {"2026-12-22T10:20:30Z", "2026-12-22t10:20:30.1z", max_str}) {
        SCOPED_TRACE(s);
        const auto r = ctls::rfc3339::from(std::string{s});
        ASSERT_TRUE(r.has_value());
        EXPECT_TRUE(*r == *r);
        EXPECT_TRUE(r->string().has_value());
        EXPECT_TRUE(r->time_point().has_value());
    }
}

TEST(Rfc3339From, MaxString) {
    const auto r = ctls::rfc3339::from(std::string{max_str});
    ASSERT_TRUE(r.has_value());
    EXPECT_EQ(*r, ctls::rfc3339::max());
}

TEST(Rfc3339From, ValueOrMax) {
    // 예전처럼 "없으면 max()" 가 필요하면 호출하는 쪽에서 value_or
    const auto none = ctls::rfc3339::from(std::nullopt).value_or(ctls::rfc3339::max());
    const auto bad = ctls::rfc3339::from(std::string{"bad"}).value_or(ctls::rfc3339::max());
    EXPECT_EQ(none, ctls::rfc3339::max());
    EXPECT_EQ(bad, ctls::rfc3339::max());

    const auto days_left = ctls::rfc3339::diff_days(none);
    ASSERT_TRUE(days_left.has_value());
    EXPECT_GT(*days_left, 0);
}

TEST(Rfc3339From, RoundTrip) {
    // string() 결과를 다시 from() 에 넣으면 같은 객체
    const ctls::rfc3339 now{};
    EXPECT_EQ(ctls::rfc3339::from(now.to_string()), now);
    EXPECT_EQ(ctls::rfc3339::from(now.string()), now);

    const auto max = ctls::rfc3339::max();
    EXPECT_EQ(ctls::rfc3339::from(max.string()), max);

    // 무효 객체 : string() 이 nullopt -> from() 도 nullopt
    const ctls::rfc3339 bad{"bad"};
    EXPECT_FALSE(ctls::rfc3339::from(bad.string()).has_value());
}
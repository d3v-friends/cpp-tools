// [2026-12-11] ctls/bit/bitmask.hpp 테스트
// - IMAKE_BITMASK_ENUM(E, a, b, ...) : enum class E : std::uint32_t
//                                      { none = 0, a = 1 << 0, b = 1 << 1, ..., all = 전부 OR }
//                                      + 같은 namespace 에 | & ^ ~ |= &= ^= 생성 (ADL)
// - ~ 는 all 로 마스킹 -> 정의 안 된 비트는 켜지지 않음
// - ctls::bitmask_enum<E> : scoped enum + 바탕 타입 uint32_t + E::all 이 있어야 참
// - ctls::has_all / ctls::has_any / ctls::all_bits
// - 33 개 이상은 static_assert 컴파일 에러라 gtest 로는 확인 불가
#include <gtest/gtest.h>

#include <ctls/bit/bitmask.hpp>

#include <cstdint>     // std::uint8_t, std::uint32_t
#include <type_traits> // std::is_same_v, std::underlying_type_t
#include <utility>     // std::declval

namespace bitmask_test {
    IMAKE_BITMASK_ENUM(e_stage, init, load, ready);

    // 같은 namespace 에 두 번째 enum -> 연산자 오버로드끼리 충돌 없어야 함
    IMAKE_BITMASK_ENUM(e_one, only);

    // 32 개 꽉 채움 -> all == 0xFFFF'FFFF, 마지막 비트 1 << 31
    IMAKE_BITMASK_ENUM(e_full, b00, b01, b02, b03, b04, b05, b06, b07, b08, b09, b10, b11, b12,
                       b13, b14, b15, b16, b17, b18, b19, b20, b21, b22, b23, b24, b25, b26, b27,
                       b28, b29, b30, b31);

    namespace app {
        // 다른 namespace 의 enum
        IMAKE_BITMASK_ENUM(color, red, green, blue);
    } // namespace app

    // 매크로 없이 손으로 만든 enum (컨셉 확인용)
    enum class e_hand : std::uint32_t { none = 0, a = 1, all = 1 };
    enum class e_no_all : std::uint32_t { none = 0, a = 1 };
    enum class e_u8 : std::uint8_t { none = 0, all = 1 };
    enum e_plain : std::uint32_t { plain_none = 0, all = 1 }; // unscoped 는 컨셉 불통과
} // namespace bitmask_test

// 이름 가림 : 쓰는 쪽 namespace 에 다른 operator| 가 있어도 ADL 로 찾아야 함
namespace user_side {
    struct other {};
    constexpr other operator|(other, other) noexcept { return {}; }
    constexpr other operator~(other) noexcept { return {}; }

    constexpr auto combine() noexcept {
        using bitmask_test::e_stage;
        return ~(e_stage::init | e_stage::ready);
    }
} // namespace user_side

namespace {
    using bitmask_test::e_full;
    using bitmask_test::e_hand;
    using bitmask_test::e_no_all;
    using bitmask_test::e_one;
    using bitmask_test::e_plain;
    using bitmask_test::e_stage;
    using bitmask_test::e_u8;
    using bitmask_test::app::color;

    template <class E>
    concept has_or = requires(E a) { a | a; };

    template <class E>
    concept has_mixed_or = requires(E a, e_one b) { a | b; };

    constexpr std::uint32_t u(const e_stage e) noexcept { return ctls::bits(e); }
} // namespace

// ==================== 컴파일 단계 확인 ====================

// 바탕 타입 / 크기
static_assert(std::is_same_v<std::underlying_type_t<e_stage>, std::uint32_t>);
static_assert(sizeof(e_stage) == 4);

// 값 : none = 0, n 번째 = 1 << n, all = 전부
static_assert(u(e_stage::none) == 0u);
static_assert(u(e_stage::init) == 1u);
static_assert(u(e_stage::load) == 2u);
static_assert(u(e_stage::ready) == 4u);
static_assert(u(e_stage::all) == 7u);
static_assert(ctls::bits(e_one::only) == 1u);
static_assert(ctls::bits(e_one::all) == 1u);
static_assert(ctls::bits(color::blue) == 4u);

// 숨은 인덱스 구조체
static_assert(bitmask_test::e_stage_bit_index_::count_ == 3u);
static_assert(bitmask_test::e_full_bit_index_::count_ == 32u);

// 32 비트 경계
static_assert(ctls::bits(e_full::b00) == 1u);
static_assert(ctls::bits(e_full::b31) == 0x8000'0000u);
static_assert(ctls::bits(e_full::all) == 0xFFFF'FFFFu);
static_assert(~e_full::b31 == static_cast<e_full>(0x7FFF'FFFFu));

// 컨셉
static_assert(ctls::bitmask_enum<e_stage>);
static_assert(ctls::bitmask_enum<e_full>);
static_assert(ctls::bitmask_enum<color>);
static_assert(ctls::bitmask_enum<e_hand>);    // 손으로 만들어도 all 이 있으면 통과
static_assert(!ctls::bitmask_enum<e_plain>);  // unscoped enum
static_assert(!ctls::bitmask_enum<e_no_all>); // all 없음
static_assert(!ctls::bitmask_enum<e_u8>);     // 바탕 타입이 uint8_t
static_assert(!ctls::bitmask_enum<std::uint32_t>);
static_assert(!ctls::bitmask_enum<int>);

// 연산자는 매크로를 쓴 enum 에만 생김 (컨셉만 통과해선 안 생김)
static_assert(has_or<e_stage>);
static_assert(has_or<color>);
static_assert(!has_or<e_hand>);
static_assert(!has_mixed_or<e_stage>); // 다른 bitmask enum 끼리는 섞이지 않음

// 반환 타입
static_assert(std::is_same_v<decltype(e_stage::init | e_stage::load), e_stage>);
static_assert(std::is_same_v<decltype(e_stage::init & e_stage::load), e_stage>);
static_assert(std::is_same_v<decltype(e_stage::init ^ e_stage::load), e_stage>);
static_assert(std::is_same_v<decltype(~e_stage::init), e_stage>);
static_assert(std::is_same_v<decltype(std::declval<e_stage&>() |= e_stage::init), e_stage&>);
static_assert(std::is_same_v<decltype(std::declval<e_stage&>() &= e_stage::init), e_stage&>);
static_assert(std::is_same_v<decltype(std::declval<e_stage&>() ^= e_stage::init), e_stage&>);
static_assert(std::is_same_v<decltype(ctls::bits(e_stage::init)), std::uint32_t>);

// noexcept
static_assert(noexcept(e_stage::init | e_stage::load));
static_assert(noexcept(~e_stage::init));
static_assert(noexcept(std::declval<e_stage&>() ^= e_stage::init));
static_assert(noexcept(ctls::has_all(e_stage::init, e_stage::init)));
static_assert(noexcept(ctls::has_any(e_stage::init, e_stage::init)));

// constexpr : 연산자
static_assert((e_stage::init | e_stage::load | e_stage::ready) == e_stage::all);
static_assert((e_stage::all & e_stage::load) == e_stage::load);
static_assert((e_stage::init ^ e_stage::all) == (e_stage::load | e_stage::ready));
static_assert(~e_stage::none == e_stage::all);
static_assert(~e_stage::all == e_stage::none);
static_assert(~e_stage::init == (e_stage::load | e_stage::ready)); // 3 비트 밖은 꺼져 있음

// constexpr : 복합 대입
static_assert([] {
    e_stage s = e_stage::none;
    s |= e_stage::init;
    s |= e_stage::ready;
    s &= ~e_stage::init;
    s ^= e_stage::load;
    return s;
}() == (e_stage::load | e_stage::ready));

// 이름 가림 상황에서도 ADL 로 찾음
static_assert(user_side::combine() == e_stage::load);

// all_bits
static_assert(ctls::all_bits(0u) == 0u);
static_assert(ctls::all_bits(1u) == 1u);
static_assert(ctls::all_bits(3u) == 7u);
static_assert(ctls::all_bits(31u) == 0x7FFF'FFFFu);
static_assert(ctls::all_bits(32u) == 0xFFFF'FFFFu);
static_assert(ctls::all_bits(33u) == 0xFFFF'FFFFu);

// ==================== 값 ====================

TEST(Bitmask, Values) {
    EXPECT_EQ(u(e_stage::none), 0u);
    EXPECT_EQ(u(e_stage::init), 1u);
    EXPECT_EQ(u(e_stage::load), 2u);
    EXPECT_EQ(u(e_stage::ready), 4u);
    EXPECT_EQ(u(e_stage::all), 7u);
}

TEST(Bitmask, FullThirtyTwoBits) {
    EXPECT_EQ(ctls::bits(e_full::b16), 1u << 16);
    EXPECT_EQ(ctls::bits(e_full::b31), 1u << 31);
    EXPECT_EQ(ctls::bits(e_full::all), 0xFFFF'FFFFu);
    EXPECT_EQ(~e_full::all, e_full::none);
    EXPECT_EQ(~e_full::none, e_full::all);
}

TEST(Bitmask, OtherNamespace) {
    // namespace 를 안 붙여도 color 의 namespace 에서 연산자를 찾음
    const color c = color::red | color::blue;
    EXPECT_EQ(ctls::bits(c), 5u);
    EXPECT_EQ(~c, color::green);
}

// ==================== 연산자 ====================

TEST(Bitmask, Or) {
    EXPECT_EQ(e_stage::init | e_stage::load, static_cast<e_stage>(3u));
    EXPECT_EQ(e_stage::init | e_stage::init, e_stage::init);
    EXPECT_EQ(e_stage::init | e_stage::none, e_stage::init);
}

TEST(Bitmask, And) {
    EXPECT_EQ(e_stage::all & e_stage::ready, e_stage::ready);
    EXPECT_EQ(e_stage::init & e_stage::load, e_stage::none);
    EXPECT_EQ(e_stage::all & e_stage::none, e_stage::none);
}

TEST(Bitmask, Xor) {
    EXPECT_EQ(e_stage::init ^ e_stage::load, e_stage::init | e_stage::load);
    EXPECT_EQ(e_stage::init ^ e_stage::init, e_stage::none);
    EXPECT_EQ(e_stage::all ^ e_stage::ready, e_stage::init | e_stage::load);
}

TEST(Bitmask, NotIsMaskedByAll) {
    // ~ 결과에 정의 안 된 비트(3 ~ 31)가 켜지면 안 됨
    EXPECT_EQ(u(~e_stage::none), 7u);
    EXPECT_EQ(u(~e_stage::load), 5u);
    EXPECT_EQ(u(~~e_stage::load), 2u);

    // 범위 밖 비트가 이미 켜진 값도 ~ 하면 걸러짐
    const auto dirty = static_cast<e_stage>(0xFF00'0001u);
    EXPECT_EQ(~dirty, e_stage::load | e_stage::ready);
}

TEST(Bitmask, CompoundAssign) {
    e_stage s = e_stage::none;

    s |= e_stage::init | e_stage::ready; // 켜기
    EXPECT_EQ(u(s), 5u);

    s &= ~e_stage::init; // 끄기
    EXPECT_EQ(s, e_stage::ready);

    s ^= e_stage::load; // 뒤집기 (켜짐)
    EXPECT_EQ(s, e_stage::load | e_stage::ready);
    s ^= e_stage::load; // 뒤집기 (꺼짐)
    EXPECT_EQ(s, e_stage::ready);
}

TEST(Bitmask, CompoundAssignReturnsSelf) {
    e_stage s = e_stage::none;
    EXPECT_EQ(&(s |= e_stage::init), &s);
    EXPECT_EQ(&(s &= e_stage::all), &s);
    EXPECT_EQ(&(s ^= e_stage::load), &s);

    // 연결해서 쓰기
    (s |= e_stage::ready) &= ~e_stage::init;
    EXPECT_EQ(s, e_stage::load | e_stage::ready);
}

TEST(Bitmask, NameHidingStillUsesAdl) {
    EXPECT_EQ(user_side::combine(), e_stage::load);
}

// ==================== has_all / has_any ====================

TEST(Bitmask, HasAll) {
    const e_stage s = e_stage::init | e_stage::ready;
    EXPECT_TRUE(ctls::has_all(s, e_stage::init));
    EXPECT_TRUE(ctls::has_all(s, e_stage::init | e_stage::ready));
    EXPECT_FALSE(ctls::has_all(s, e_stage::load));
    EXPECT_FALSE(ctls::has_all(s, e_stage::all)); // 하나라도 빠지면 거짓
    EXPECT_TRUE(ctls::has_all(e_stage::all, e_stage::all));
}

TEST(Bitmask, HasAny) {
    const e_stage s = e_stage::init | e_stage::ready;
    EXPECT_TRUE(ctls::has_any(s, e_stage::ready));
    EXPECT_TRUE(ctls::has_any(s, e_stage::load | e_stage::ready));
    EXPECT_TRUE(ctls::has_any(s, e_stage::all));
    EXPECT_FALSE(ctls::has_any(s, e_stage::load));
}

TEST(Bitmask, NoneEdgeCases) {
    // none 을 요구하면 "요구한 비트가 없음" -> has_all 은 항상 참, has_any 는 항상 거짓
    EXPECT_TRUE(ctls::has_all(e_stage::none, e_stage::none));
    EXPECT_TRUE(ctls::has_all(e_stage::all, e_stage::none));
    EXPECT_FALSE(ctls::has_any(e_stage::all, e_stage::none));
    EXPECT_FALSE(ctls::has_any(e_stage::none, e_stage::all));
}

// ==================== 단계 진행 예시 ====================

TEST(Bitmask, StageProgress) {
    e_stage done = e_stage::none;
    EXPECT_FALSE(ctls::has_all(done, e_stage::all));

    done |= e_stage::init;
    done |= e_stage::load;
    EXPECT_FALSE(ctls::has_all(done, e_stage::all));
    EXPECT_EQ(~done, e_stage::ready); // 남은 단계

    done |= e_stage::ready;
    EXPECT_TRUE(ctls::has_all(done, e_stage::all));
    EXPECT_EQ(~done, e_stage::none);
}
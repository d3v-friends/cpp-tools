#pragma once
#include <concepts>
#include <cstdint>
#include <type_traits>

namespace ctls {
    template <class E>
    concept bitmask_enum =
        std::is_enum_v<E> && !std::is_convertible_v<E, std::underlying_type_t<E>> &&
        std::same_as<std::underlying_type_t<E>, std::uint32_t> && requires {
            { E::all } -> std::convertible_to<E>;
        };

    template <bitmask_enum E> constexpr std::uint32_t bits(const E e) noexcept {
        return static_cast<std::uint32_t>(e);
    }

    // required 비트가 전부 켜져 있나?
    template <bitmask_enum E>
    constexpr bool has_all(const E state, const E required) noexcept {
        return (bits(state) & bits(required)) == bits(required);
    }

    // mask 비트 중 하나라도 켜져 있나?
    template <bitmask_enum E>
    constexpr bool has_any(const E state, const E mask) noexcept {
        return (bits(state) & bits(mask)) != 0u;
    }

    // 비트 개수 n 에 대한 all 값 (n == 32 일 때 시프트 오버플로 방지)
    constexpr std::uint32_t all_bits(const std::uint32_t n) noexcept {
        return n >= 32u ? ~0u : ((1u << n) - 1u);
    }
} // namespace ctls

// ---- 가변 인자 순회 (C++20 __VA_OPT__ 사용, 최대 256개) ----
#define CTLS_DETAIL_PARENS ()
#define CTLS_DETAIL_EXPAND(...)                                                          \
    CTLS_DETAIL_EXPAND4(                                                                 \
        CTLS_DETAIL_EXPAND4(CTLS_DETAIL_EXPAND4(CTLS_DETAIL_EXPAND4(__VA_ARGS__))))
#define CTLS_DETAIL_EXPAND4(...)                                                         \
    CTLS_DETAIL_EXPAND3(                                                                 \
        CTLS_DETAIL_EXPAND3(CTLS_DETAIL_EXPAND3(CTLS_DETAIL_EXPAND3(__VA_ARGS__))))
#define CTLS_DETAIL_EXPAND3(...)                                                         \
    CTLS_DETAIL_EXPAND2(                                                                 \
        CTLS_DETAIL_EXPAND2(CTLS_DETAIL_EXPAND2(CTLS_DETAIL_EXPAND2(__VA_ARGS__))))
#define CTLS_DETAIL_EXPAND2(...)                                                         \
    CTLS_DETAIL_EXPAND1(                                                                 \
        CTLS_DETAIL_EXPAND1(CTLS_DETAIL_EXPAND1(CTLS_DETAIL_EXPAND1(__VA_ARGS__))))
#define CTLS_DETAIL_EXPAND1(...) __VA_ARGS__

#define CTLS_DETAIL_FOR_EACH(macro, ctx, ...)                                            \
    __VA_OPT__(CTLS_DETAIL_EXPAND(CTLS_DETAIL_FOR_EACH_HELPER(macro, ctx, __VA_ARGS__)))
#define CTLS_DETAIL_FOR_EACH_HELPER(macro, ctx, a1, ...)                                 \
    macro(ctx, a1) __VA_OPT__(                                                           \
        CTLS_DETAIL_FOR_EACH_AGAIN CTLS_DETAIL_PARENS(macro, ctx, __VA_ARGS__))
#define CTLS_DETAIL_FOR_EACH_AGAIN() CTLS_DETAIL_FOR_EACH_HELPER

// 항목 하나: name = 1u << (인덱스)
#define CTLS_DETAIL_BITMASK_ENTRY(E, name) name = 1u << E##_bit_index_::name,

// ---- 공개 매크로 ----
// 사용: IMAKE_BITMASK_ENUM(e_stage, a, b, c);
//  -> enum class e_stage : std::uint32_t { none = 0, a = 1 << 0, b = 1 << 1, c = 1 << 2,
//                                          all = 0b111 };
//  -> 같은 네임스페이스에 | & ^ ~ |= &= ^= 연산자 생성 (ADL로 항상 찾음)
// 네임스페이스 스코프 전용. 클래스 안에서는 쓰지 말 것.
#define IMAKE_BITMASK_ENUM(E, ...)                                                       \
    struct E##_bit_index_ {                                                              \
        enum : std::uint32_t { __VA_ARGS__, count_ };                                    \
    };                                                                                   \
    static_assert(E##_bit_index_::count_ <= 32u, #E ": 비트는 최대 32개까지");           \
    enum class E : std::uint32_t {                                                       \
        none = 0u,                                                                       \
        CTLS_DETAIL_FOR_EACH(CTLS_DETAIL_BITMASK_ENTRY, E, __VA_ARGS__) all =            \
            ::ctls::all_bits(E##_bit_index_::count_)                                     \
    };                                                                                   \
    [[maybe_unused]] constexpr E operator|(const E a, const E b) noexcept {              \
        return static_cast<E>(::ctls::bits(a) | ::ctls::bits(b));                        \
    }                                                                                    \
    [[maybe_unused]] constexpr E operator&(const E a, const E b) noexcept {              \
        return static_cast<E>(::ctls::bits(a) & ::ctls::bits(b));                        \
    }                                                                                    \
    [[maybe_unused]] constexpr E operator^(const E a, const E b) noexcept {              \
        return static_cast<E>(::ctls::bits(a) ^ ::ctls::bits(b));                        \
    }                                                                                    \
    [[maybe_unused]] constexpr E operator~(const E a) noexcept {                         \
        return static_cast<E>(~::ctls::bits(a) & ::ctls::bits(E::all));                  \
    }                                                                                    \
    [[maybe_unused]] constexpr E& operator|=(E& a, const E b) noexcept {                 \
        return a = a | b;                                                                \
    }                                                                                    \
    [[maybe_unused]] constexpr E& operator&=(E& a, const E b) noexcept {                 \
        return a = a & b;                                                                \
    }                                                                                    \
    [[maybe_unused]] constexpr E& operator^=(E& a, const E b) noexcept {                 \
        return a = a ^ b;                                                                \
    }                                                                                    \
    static_assert(::ctls::bitmask_enum<E>)
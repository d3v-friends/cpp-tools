#pragma once
#include <cstddef>          // std::size_t
#include <initializer_list> // std::initializer_list
#include <string_view>      // std::string_view
#include <type_traits>      // std::type_identity, std::is_enum_v

#include "ctls/enum/enum.hpp" // ctls::enum_unknown_v

// ==================== 내부용: __VA_OPT__ 재귀 펼치기 ====================
// 전처리기는 같은 매크로를 재귀 호출할 수 없음
// -> 다음 호출을 "ICTLS_ENUM_AGAIN ICTLS_PARENS" 로 미뤄두고,
//    ICTLS_EXPAND 가 다시 훑을 때마다 한 단계씩 펼침
// -> ICTLS_EXPAND 는 4 * 4 * 4 * 4 = 256 번 다시 훑으므로 문자열 255 개 정도까지 처리
// 가능

#define ICTLS_PARENS ()
#define ICTLS_EXPAND(...)                                                                \
    ICTLS_EXPAND3(ICTLS_EXPAND3(ICTLS_EXPAND3(ICTLS_EXPAND3(__VA_ARGS__))))
#define ICTLS_EXPAND3(...)                                                               \
    ICTLS_EXPAND2(ICTLS_EXPAND2(ICTLS_EXPAND2(ICTLS_EXPAND2(__VA_ARGS__))))
#define ICTLS_EXPAND2(...)                                                               \
    ICTLS_EXPAND1(ICTLS_EXPAND1(ICTLS_EXPAND1(ICTLS_EXPAND1(__VA_ARGS__))))
#define ICTLS_EXPAND1(...) __VA_ARGS__

// case static_cast<E>(I): return s;  를 만들고, 남은 문자열이 있으면 I + 1 로 다음 case
// 를 예약
#define ICTLS_ENUM_CASE(E, I, s, ...)                                                    \
    case static_cast<E>(I):                                                              \
        return s;                                                                        \
        __VA_OPT__(ICTLS_ENUM_AGAIN ICTLS_PARENS(E, I + 1, __VA_ARGS__))
#define ICTLS_ENUM_CASE(E, I, s, ...)                                                    \
    case static_cast<E>(I):                                                              \
        return s;                                                                        \
        __VA_OPT__(ICTLS_ENUM_AGAIN ICTLS_PARENS(E, I + 1, __VA_ARGS__))
#define ICTLS_ENUM_AGAIN() ICTLS_ENUM_CASE
#define ICTLS_TO_STRING_NAME(...) to_string##__VA_OPT__(_##__VA_ARGS__)


// ==================== IMAKE_TO_STRING ====================
// IMAKE_TO_STRING(타입, 언어키, 0번 문자열, 1번 문자열, ...)
// - to_string_<언어키>(E) 를 만듦
//   IMAKE_TO_STRING(e_color, key, ...) -> to_string_key(e_color)
//   IMAKE_TO_STRING(e_color, en, ...)  -> to_string_en(e_color)
// - 언어키는 문자열("en") 이 아니라 식별자(en) 로 넣음 (## 로 함수 이름에 붙임)
// - enum 은 0, 1, 2, ... 로 연속이고 마지막이 _unknown 이어야 함
// - 문자열 개수 == _unknown 값 이 아니면 static_assert 로 컴파일 에러
// - _unknown 과 범위 밖 값은 "<unknown>"
// - enum 과 같은 namespace 에서 써야 ADL 로 to_string_xx(e) 를 찾음
#define IMAKE_ENUM_TO_STRING(E, LANG, ...)                                               \
    [[nodiscard]] constexpr std::string_view ICTLS_TO_STRING_NAME(LANG)(                 \
        const E value) noexcept {                                                        \
        static_assert(                                                                   \
            std::initializer_list<std::string_view>{__VA_ARGS__}.size() ==               \
                ::ctls::enum_unknown_v<E>,                                               \
            "IMAKE_ENUM_TO_STRING(" #E ", " #LANG                                        \
            "): 문자열 개수가 _unknown 앞의 enum 값 개수와 다름");                       \
        switch (value) {                                                                 \
            ICTLS_EXPAND(ICTLS_ENUM_CASE(E, 0, __VA_ARGS__))                             \
        case E::_unknown:                                                                \
            break;                                                                       \
        }                                                                                \
        return "unknown";                                                                \
    }

// ==================== IMAKE_ENUM_FROM_KEY ====================
// IMAKE_ENUM_FROM_KEY(타입)
// - 같은 namespace 에 IMAKE_TO_STRING(타입, key, ...) 이 먼저 있어야 함
//   (to_string_key 결과와 비교)
// - 매칭되는 문자열이 없으면 E::_unknown
// - 반환 타입만 다른 함수는 오버로드가 안 되므로 첫 인자로 타입 태그를 받음
//   -> 호출은 ctls::from_key<E>(key)
#define IMAKE_ENUM_FROM_KEY(E)                                                           \
    [[nodiscard]] constexpr E from_key(                                                  \
        std::type_identity<E>, const std::string_view key) noexcept {                    \
        for (std::size_t i = 0; i < ::ctls::enum_unknown_v<E>; ++i) {                    \
            const auto value = static_cast<E>(i);                                        \
            if (to_string(value) == key) {                                               \
                return value;                                                            \
            }                                                                            \
        }                                                                                \
        return E::_unknown;                                                              \
    }
// ==================== IMAKE_ENUM ====================
// IMAKE_ENUM(타입, 0번 키, 1번 키, ...) = to_string_key + from_key
// - 다른 언어는 IMAKE_ENUM_TO_STRING(타입, en, ...) 처럼 따로 추가

#define IMAKE_ENUM(E, ...)                                                               \
    IMAKE_ENUM_TO_STRING(E, , __VA_ARGS__)                                               \
    IMAKE_ENUM_FROM_KEY(E)

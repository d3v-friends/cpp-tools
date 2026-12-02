// [2026-12-02] ctls/enum/make_enum.hpp 테스트
// - IMAKE_ENUM_TO_STRING : n 번째 문자열 = 값 n, _unknown / 범위 밖 값은 "<unknown>"
// - IMAKE_ENUM_FROM_KEY  : to_string 결과와 비교, 없으면 _unknown
// - IMAKE_ENUM           : 위 두 개를 한 번에
// - ctls::from_key<E>(key) : ADL 로 E 의 namespace 에 있는 from_key 호출
// - 문자열 개수가 틀린 경우는 static_assert 컴파일 에러라 gtest 로는 확인 불가
#include <gtest/gtest.h>

#include <ctls/enum/make_enum.hpp>

#include <cstddef>     // std::size_t
#include <cstdint>     // std::uint8_t
#include <string>      // std::string
#include <string_view> // std::string_view
#include <type_traits> // std::is_same_v, std::type_identity

namespace make_enum_test {
    // IMAKE_ENUM 으로 한 번에
    enum class e_level : std::uint8_t { trace, debug, info, warning, error, _unknown };
    IMAKE_ENUM(e_level, "[TRACE]", "[DEBUG]", "[INFO_]", "[WARN_]", "[ERROR]")

    // 같은 namespace 에 enum 이 두 개 -> from_key 오버로드 충돌이 없어야 함
    enum class e_single { only, _unknown };
    IMAKE_ENUM(e_single, "only")

    // 매크로를 따로 써도 됨 (TO_STRING 이 먼저)
    enum class e_split : int { a, b, c, _unknown };
    IMAKE_ENUM_TO_STRING(e_split, "a", "b", "c")
    IMAKE_ENUM_FROM_KEY(e_split)

    // 같은 문자열이 두 번 -> from_key 는 앞쪽 값
    enum class e_dup { first, second, _unknown };
    IMAKE_ENUM(e_dup, "same", "same")

    namespace app {
        // 다른 namespace 의 enum
        enum class color { red, green, blue, _unknown };
        IMAKE_ENUM(color, "red", "green", "blue")
    } // namespace app
} // namespace make_enum_test

namespace {
    using make_enum_test::e_dup;
    using make_enum_test::e_level;
    using make_enum_test::e_single;
    using make_enum_test::e_split;
    using make_enum_test::app::color;
} // namespace

// ==================== 컴파일 단계 확인 ====================

// 반환 타입
static_assert(std::is_same_v<decltype(to_string(e_level::trace)), std::string_view>);
static_assert(std::is_same_v<decltype(ctls::from_key<e_level>("")), e_level>);

// noexcept
// - 인자를 string_view 로 넘김. "" 를 넘기면 string_view(const char*) 생성자가 noexcept 가 아니라서
//   noexcept(...) 가 false 가 됨
static_assert(noexcept(to_string(e_level::trace)));
static_assert(noexcept(ctls::from_key<e_level>(std::string_view{})));

// _unknown 앞의 값 개수
static_assert(ctls::enum_unknown_v<e_level> == 5);
static_assert(ctls::enum_unknown_v<e_single> == 1);

// constexpr : to_string
static_assert(to_string(e_level::trace) == "[TRACE]");
static_assert(to_string(e_level::error) == "[ERROR]");
static_assert(to_string(e_level::_unknown) == "<unknown>");
static_assert(to_string(static_cast<e_level>(9)) == "<unknown>");

// constexpr : from_key
static_assert(ctls::from_key<e_level>("[WARN_]") == e_level::warning);
static_assert(ctls::from_key<e_level>("nope") == e_level::_unknown);
static_assert(ctls::from_key<color>("blue") == color::blue);

// ==================== to_string ====================

TEST(MakeEnum, ToStringAllValues) {
    EXPECT_EQ(to_string(e_level::trace), "[TRACE]");
    EXPECT_EQ(to_string(e_level::debug), "[DEBUG]");
    EXPECT_EQ(to_string(e_level::info), "[INFO_]");
    EXPECT_EQ(to_string(e_level::warning), "[WARN_]");
    EXPECT_EQ(to_string(e_level::error), "[ERROR]");
}

TEST(MakeEnum, ToStringUnknown) {
    EXPECT_EQ(to_string(e_level::_unknown), "<unknown>");
    EXPECT_EQ(to_string(static_cast<e_level>(6)), "<unknown>");
    EXPECT_EQ(to_string(static_cast<e_level>(255)), "<unknown>");
}

TEST(MakeEnum, ToStringSingleValue) {
    EXPECT_EQ(to_string(e_single::only), "only");
    EXPECT_EQ(to_string(e_single::_unknown), "<unknown>");
}

TEST(MakeEnum, ToStringOtherNamespace) {
    // ADL : namespace 를 안 붙여도 color 의 namespace 에서 찾음
    EXPECT_EQ(to_string(color::red), "red");
    EXPECT_EQ(to_string(color::green), "green");
    EXPECT_EQ(to_string(color::blue), "blue");
}

TEST(MakeEnum, ToStringSeparateMacros) {
    EXPECT_EQ(to_string(e_split::a), "a");
    EXPECT_EQ(to_string(e_split::c), "c");
    EXPECT_EQ(to_string(e_split::_unknown), "<unknown>");
}

// ==================== from_key ====================

TEST(MakeEnum, FromKeyAllValues) {
    EXPECT_EQ(ctls::from_key<e_level>("[TRACE]"), e_level::trace);
    EXPECT_EQ(ctls::from_key<e_level>("[DEBUG]"), e_level::debug);
    EXPECT_EQ(ctls::from_key<e_level>("[INFO_]"), e_level::info);
    EXPECT_EQ(ctls::from_key<e_level>("[WARN_]"), e_level::warning);
    EXPECT_EQ(ctls::from_key<e_level>("[ERROR]"), e_level::error);
}

TEST(MakeEnum, FromKeyMissingIsUnknown) {
    EXPECT_EQ(ctls::from_key<e_level>(""), e_level::_unknown);
    EXPECT_EQ(ctls::from_key<e_level>("nope"), e_level::_unknown);
    EXPECT_EQ(ctls::from_key<e_level>("<unknown>"), e_level::_unknown); // _unknown 문자열도 매칭 안 됨
    EXPECT_EQ(ctls::from_key<e_level>("_unknown"), e_level::_unknown);
}

TEST(MakeEnum, FromKeyExactMatchOnly) {
    EXPECT_EQ(ctls::from_key<color>("Blue"), color::_unknown);  // 대소문자 구분
    EXPECT_EQ(ctls::from_key<color>("blue "), color::_unknown); // 공백
    EXPECT_EQ(ctls::from_key<color>("blu"), color::_unknown);   // 앞부분만
    EXPECT_EQ(ctls::from_key<color>("blues"), color::_unknown); // 더 긴 문자열
}

TEST(MakeEnum, FromKeyRuntimeString) {
    const std::string key = "green";
    EXPECT_EQ(ctls::from_key<color>(key), color::green);

    const std::string_view sv = key;
    EXPECT_EQ(ctls::from_key<color>(sv), color::green);
}

TEST(MakeEnum, FromKeySameNamespaceEnums) {
    // 같은 namespace 의 enum 끼리 섞이지 않음
    EXPECT_EQ(ctls::from_key<e_single>("only"), e_single::only);
    EXPECT_EQ(ctls::from_key<e_single>("[TRACE]"), e_single::_unknown);
    EXPECT_EQ(ctls::from_key<e_level>("only"), e_level::_unknown);
}

TEST(MakeEnum, FromKeySeparateMacros) {
    EXPECT_EQ(ctls::from_key<e_split>("b"), e_split::b);
    EXPECT_EQ(ctls::from_key<e_split>("d"), e_split::_unknown);
}

TEST(MakeEnum, FromKeyTagOverload) {
    // 매크로가 만든 함수를 직접 호출
    using make_enum_test::app::from_key;
    EXPECT_EQ(from_key(std::type_identity<color>{}, "red"), color::red);
}

TEST(MakeEnum, FromKeyDuplicateReturnsFirst) {
    EXPECT_EQ(ctls::from_key<e_dup>("same"), e_dup::first);
    EXPECT_EQ(to_string(e_dup::second), "same");
}

// ==================== 왕복 ====================

TEST(MakeEnum, RoundTrip) {
    for (std::size_t i = 0; i < ctls::enum_unknown_v<e_level>; ++i) {
        const auto value = static_cast<e_level>(i);
        EXPECT_EQ(ctls::from_key<e_level>(to_string(value)), value) << "index " << i;
    }
    for (std::size_t i = 0; i < ctls::enum_unknown_v<color>; ++i) {
        const auto value = static_cast<color>(i);
        EXPECT_EQ(ctls::from_key<color>(to_string(value)), value) << "index " << i;
    }
}

TEST(MakeEnum, UnknownDoesNotRoundTrip) {
    // _unknown -> "<unknown>" -> _unknown (매칭이 안 돼서 _unknown 이 나옴)
    EXPECT_EQ(ctls::from_key<e_level>(to_string(e_level::_unknown)), e_level::_unknown);
}
// [2026-12-09] ctls/enum/make_enum.hpp 테스트
// - IMAKE_ENUM_TO_STRING(E, , ...)       : 언어키를 비우면 to_string(E)
// - IMAKE_ENUM_TO_STRING(E, 언어키, ...) : to_string_<언어키>(E), n 번째 문자열 = 값 n
//                                          _unknown / 범위 밖 값은 "unknown"
// - IMAKE_ENUM_FROM_KEY                  : to_string 결과와 비교, 없으면 _unknown
// - IMAKE_ENUM                           : IMAKE_ENUM_TO_STRING(E, , ...) + IMAKE_ENUM_FROM_KEY
// - ctls::from_key<E>(key)               : ADL 로 E 의 namespace 에 있는 from_key 호출
// - 문자열 개수가 틀린 경우는 static_assert 컴파일 에러라 gtest 로는 확인 불가
#include <gtest/gtest.h>

#include <ctls/enum/make_enum.hpp>

#include <cstddef>     // std::size_t
#include <cstdint>     // std::uint8_t
#include <string>      // std::string, std::to_string
#include <string_view> // std::string_view
#include <type_traits> // std::is_same_v, std::type_identity

namespace make_enum_test {
    // IMAKE_ENUM 으로 to_string + from_key, 언어는 따로 추가
    enum class e_level : std::uint8_t { trace, debug, info, warning, error, _unknown };
    IMAKE_ENUM(e_level, "trace", "debug", "info", "warning", "error")
    IMAKE_ENUM_TO_STRING(e_level, en, "Trace", "Debug", "Info", "Warning", "Error")
    IMAKE_ENUM_TO_STRING(e_level, kr, "추적", "디버그", "정보", "경고", "에러")

    // 같은 namespace 에 enum 이 두 개 -> to_string / from_key 오버로드 충돌이 없어야 함
    enum class e_single { only, _unknown };
    IMAKE_ENUM(e_single, "only")

    // 매크로를 따로 써도 됨 (언어키를 비운 to_string 이 먼저)
    enum class e_split : int { a, b, c, _unknown };
    IMAKE_ENUM_TO_STRING(e_split, , "a", "b", "c")
    IMAKE_ENUM_FROM_KEY(e_split)

    // from_key 없이 언어 문자열만 -> to_string 도 없음
    enum class e_lang_only { x, y, _unknown };
    IMAKE_ENUM_TO_STRING(e_lang_only, en, "X", "Y")

    // from_key 없이 to_string 만
    enum class e_plain_only { p, q, _unknown };
    IMAKE_ENUM_TO_STRING(e_plain_only, , "p", "q")

    // 같은 문자열이 두 번 -> from_key 는 앞쪽 값
    enum class e_dup { first, second, _unknown };
    IMAKE_ENUM(e_dup, "same", "same")

    // 키 중에 "unknown" 이 있음 -> _unknown 의 출력과 같은 문자열
    enum class e_has_unknown_key { none, unknown, _unknown };
    IMAKE_ENUM(e_has_unknown_key, "none", "unknown")

    namespace app {
        // 다른 namespace 의 enum
        enum class color { red, green, blue, _unknown };
        IMAKE_ENUM(color, "red", "green", "blue")
        IMAKE_ENUM_TO_STRING(color, kr, "빨강", "초록", "파랑")
    } // namespace app
} // namespace make_enum_test

namespace {
    using make_enum_test::e_dup;
    using make_enum_test::e_has_unknown_key;
    using make_enum_test::e_lang_only;
    using make_enum_test::e_level;
    using make_enum_test::e_plain_only;
    using make_enum_test::e_single;
    using make_enum_test::e_split;
    using make_enum_test::app::color;

    // IMAKE_ENUM_TO_STRING 으로 만든 이름만 있어야 함
    template <class E>
    concept has_plain = requires(E e) { to_string(e); };
    template <class E>
    concept has_en = requires(E e) { to_string_en(e); };
    // 언어키를 비웠을 때 to_string_key 가 아니라 to_string 이 생기는지
    template <class E>
    concept has_key = requires(E e) { to_string_key(e); };
    // ctls::from_key<E> 는 본문을 검사하지 않아서 항상 참이 됨
    // -> IMAKE_ENUM_FROM_KEY 가 만드는 태그 함수가 있는지 ADL 로 직접 확인
    template <class E>
    concept has_from_key = requires { from_key(std::type_identity<E>{}, std::string_view{}); };
} // namespace

// ==================== 컴파일 단계 확인 ====================

// 반환 타입
static_assert(std::is_same_v<decltype(to_string(e_level::trace)), std::string_view>);
static_assert(std::is_same_v<decltype(to_string_en(e_level::trace)), std::string_view>);
static_assert(std::is_same_v<decltype(ctls::from_key<e_level>("")), e_level>);

// noexcept
// - 인자를 string_view 로 넘김. "" 를 넘기면 string_view(const char*) 생성자가 noexcept 가 아니라서
//   noexcept(...) 가 false 가 됨
static_assert(noexcept(to_string(e_level::trace)));
static_assert(noexcept(to_string_kr(e_level::trace)));
static_assert(noexcept(ctls::from_key<e_level>(std::string_view{})));

// 함수 이름: 언어키가 비면 to_string, 있으면 to_string_<언어키>
static_assert(has_plain<e_level>);
static_assert(!has_key<e_level>); // 밑줄만 붙은 to_string_ 이나 to_string_key 가 생기지 않음
static_assert(has_en<e_level>);
static_assert(!has_en<e_single>);
static_assert(has_plain<e_split>);
static_assert(!has_plain<e_lang_only>);
static_assert(has_en<e_lang_only>);
static_assert(has_plain<e_plain_only>);
static_assert(!has_en<e_plain_only>);

// from_key 는 IMAKE_ENUM / IMAKE_ENUM_FROM_KEY 를 쓴 것만
static_assert(has_from_key<e_level>);
static_assert(has_from_key<e_split>);
static_assert(!has_from_key<e_lang_only>);
static_assert(!has_from_key<e_plain_only>);

// _unknown 앞의 값 개수
static_assert(ctls::enum_unknown_v<e_level> == 5);
static_assert(ctls::enum_unknown_v<e_single> == 1);

// constexpr : to_string / to_string_xx
static_assert(to_string(e_level::trace) == "trace");
static_assert(to_string_en(e_level::error) == "Error");
static_assert(to_string_kr(e_level::_unknown) == "unknown");
static_assert(to_string(static_cast<e_level>(9)) == "unknown");

// constexpr : from_key
static_assert(ctls::from_key<e_level>("warning") == e_level::warning);
static_assert(ctls::from_key<e_level>("nope") == e_level::_unknown);
static_assert(ctls::from_key<color>("blue") == color::blue);

// ==================== to_string ====================

TEST(MakeEnum, ToStringAllValues) {
    EXPECT_EQ(to_string(e_level::trace), "trace");
    EXPECT_EQ(to_string(e_level::debug), "debug");
    EXPECT_EQ(to_string(e_level::info), "info");
    EXPECT_EQ(to_string(e_level::warning), "warning");
    EXPECT_EQ(to_string(e_level::error), "error");
}

TEST(MakeEnum, ToStringUnknown) {
    EXPECT_EQ(to_string(e_level::_unknown), "unknown");
    EXPECT_EQ(to_string(static_cast<e_level>(6)), "unknown");
    EXPECT_EQ(to_string(static_cast<e_level>(255)), "unknown");
}

TEST(MakeEnum, ToStringSingleValue) {
    EXPECT_EQ(to_string(e_single::only), "only");
    EXPECT_EQ(to_string(e_single::_unknown), "unknown");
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
    EXPECT_EQ(to_string(e_split::_unknown), "unknown");
}

TEST(MakeEnum, ToStringPlainOnly) {
    EXPECT_EQ(to_string(e_plain_only::p), "p");
    EXPECT_EQ(to_string(e_plain_only::q), "q");
}

TEST(MakeEnum, ToStringCoexistsWithStdToString) {
    // using std::to_string 이 있어도 enum 은 ADL 로, 숫자는 std 쪽으로 갈림
    using std::to_string;
    EXPECT_EQ(to_string(5), "5");
    EXPECT_EQ(to_string(e_level::info), "info");
}

// ==================== 언어별 to_string ====================

TEST(MakeEnum, ToStringEn) {
    EXPECT_EQ(to_string_en(e_level::trace), "Trace");
    EXPECT_EQ(to_string_en(e_level::warning), "Warning");
    EXPECT_EQ(to_string_en(e_level::_unknown), "unknown");
}

TEST(MakeEnum, ToStringKr) {
    EXPECT_EQ(to_string_kr(e_level::info), "정보");
    EXPECT_EQ(to_string_kr(e_level::error), "에러");
    EXPECT_EQ(to_string_kr(color::blue), "파랑");
    EXPECT_EQ(to_string_kr(static_cast<color>(7)), "unknown");
}

TEST(MakeEnum, ToStringLangOnly) {
    EXPECT_EQ(to_string_en(e_lang_only::x), "X");
    EXPECT_EQ(to_string_en(e_lang_only::y), "Y");
}

TEST(MakeEnum, FromKeyIgnoresOtherLanguages) {
    // from_key 는 to_string 문자열만 봄
    EXPECT_EQ(ctls::from_key<e_level>("Warning"), e_level::_unknown);
    EXPECT_EQ(ctls::from_key<e_level>("경고"), e_level::_unknown);
    EXPECT_EQ(ctls::from_key<color>("빨강"), color::_unknown);
}

// ==================== from_key ====================

TEST(MakeEnum, FromKeyAllValues) {
    EXPECT_EQ(ctls::from_key<e_level>("trace"), e_level::trace);
    EXPECT_EQ(ctls::from_key<e_level>("debug"), e_level::debug);
    EXPECT_EQ(ctls::from_key<e_level>("info"), e_level::info);
    EXPECT_EQ(ctls::from_key<e_level>("warning"), e_level::warning);
    EXPECT_EQ(ctls::from_key<e_level>("error"), e_level::error);
}

TEST(MakeEnum, FromKeyMissingIsUnknown) {
    EXPECT_EQ(ctls::from_key<e_level>(""), e_level::_unknown);
    EXPECT_EQ(ctls::from_key<e_level>("nope"), e_level::_unknown);
    EXPECT_EQ(ctls::from_key<e_level>("unknown"), e_level::_unknown); // _unknown 문자열도 매칭 안 됨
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
    EXPECT_EQ(ctls::from_key<e_single>("trace"), e_single::_unknown);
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

TEST(MakeEnum, FromKeyUnknownAsRealKey) {
    // "unknown" 이 진짜 키면 그 값을 돌려줌 (_unknown 아님)
    EXPECT_EQ(ctls::from_key<e_has_unknown_key>("unknown"), e_has_unknown_key::unknown);
    // 대신 _unknown 도 "unknown" 으로 출력돼서 두 값의 문자열이 같아짐
    EXPECT_EQ(to_string(e_has_unknown_key::unknown), "unknown");
    EXPECT_EQ(to_string(e_has_unknown_key::_unknown), "unknown");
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
    // _unknown -> "unknown" -> _unknown (매칭이 안 돼서 _unknown 이 나옴)
    EXPECT_EQ(ctls::from_key<e_level>(to_string(e_level::_unknown)), e_level::_unknown);
}
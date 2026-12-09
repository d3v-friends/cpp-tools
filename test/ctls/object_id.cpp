// [2026-12-09] ctls::object_id::nil() / is_nil() 테스트
// - nil() : 12바이트 모두 0, 문자열 "000000000000000000000000"
// - 기본 생성자와 같음, constexpr
// - generate() 는 nil 이 아님
#include <string>        // std::string
#include <unordered_set> // std::unordered_set

#include <ctls/crypto/object_id.hpp>
#include <gtest/gtest.h>

namespace {
    constexpr const char* nil_str = "000000000000000000000000";
} // namespace

// ==================== 컴파일 단계 확인 ====================

static_assert(noexcept(ctls::object_id::nil()));
static_assert(ctls::object_id::nil() == ctls::object_id{});
static_assert(ctls::object_id::nil().is_nil());
static_assert(ctls::object_id{}.is_nil());
static_assert(!ctls::object_id{
    ctls::object_id::bytes_t{0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 1}}
                   .is_nil());

// ==================== nil ====================

TEST(ObjectIdNil, ToStringIsAllZero) {
    EXPECT_EQ(ctls::object_id::nil().to_string(), nil_str);
    EXPECT_EQ(ctls::object_id::nil().to_string().size(), 24U);
}

TEST(ObjectIdNil, BytesAreAllZero) {
    for (auto b : ctls::object_id::nil().bytes()) {
        EXPECT_EQ(b, 0);
    }
}

TEST(ObjectIdNil, FromStringRoundTrip) {
    auto p = ctls::object_id::from_string(nil_str);
    ASSERT_TRUE(p);
    EXPECT_EQ(*p, ctls::object_id::nil());
    EXPECT_TRUE(p->is_nil());
}

TEST(ObjectIdNil, BindNil) {
    ctls::object_id id = ctls::object_id::generate();
    ASSERT_TRUE(ctls::object_id::bind(nil_str, id));
    EXPECT_TRUE(id.is_nil());
}

TEST(ObjectIdNil, GenerateIsNotNil) {
    for (int i = 0; i < 1000; ++i) {
        const auto id = ctls::object_id::generate();
        EXPECT_FALSE(id.is_nil());
        EXPECT_NE(id, ctls::object_id::nil());
    }
}

TEST(ObjectIdNil, NilIsSmallest) {
    // 바이트 비교라서 nil 이 항상 가장 작음
    EXPECT_LT(ctls::object_id::nil(), ctls::object_id::generate());
}

TEST(ObjectIdNil, NilTimestampIsEpoch) {
    EXPECT_EQ(ctls::object_id::nil().timestamp().time_since_epoch().count(), 0);
}

TEST(ObjectIdNil, HashKey) {
    std::unordered_set<ctls::object_id> s;
    s.insert(ctls::object_id::nil());
    s.insert(ctls::object_id{});
    EXPECT_EQ(s.size(), 1U);
    EXPECT_TRUE(s.contains(ctls::object_id::nil()));
}
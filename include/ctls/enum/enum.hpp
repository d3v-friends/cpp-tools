#pragma once
#include <cstddef>
#include <type_traits>

namespace ctls {
    // enum class 마지막에 _unknown 를 추가하면 갯수를 자동으로 세어준다.
    template <typename E>
        requires std::is_enum_v<E>
    inline constexpr std::size_t enum_unknown_v = static_cast<std::size_t>(E::_unknown);

    // ctls::from_key<E>("key") -> ADL 로 E 의 namespace 에 있는
    // from_key(std::type_identity<E>, key) 호출
    template <typename E>
        requires std::is_enum_v<E>
    [[nodiscard]] constexpr E from_key(const std::string_view key) noexcept {
        return from_key(std::type_identity<E>{}, key);
    }
} // namespace ctls
#pragma once
#include <concepts>    // std::integral, std::floating_point, std::same_as
#include <mutex>       // std::mutex, std::scoped_lock
#include <type_traits> // std::is_const_v, std::remove_cv_t

namespace ctls {

    template <class T>
    concept countable = (std::integral<T> || std::floating_point<T>) &&
                        !std::same_as<std::remove_cv_t<T>, bool> && !std::is_const_v<T>;

    template <countable T> class count_up {
        mutable std::mutex _mutex;
        T _value{};

    public:
        count_up() = default;
        explicit count_up(T value) : _value(value) {}

        ~count_up() = default;
        count_up(const count_up&) = delete;
        count_up& operator=(const count_up&) = delete;
        count_up(count_up&&) = delete;
        count_up& operator=(count_up&&) = delete;
        
        T add(T step = 1) {
            std::scoped_lock lock(_mutex);
            _value += step;
            return _value;
        }

        [[nodiscard]] T value() const {
            std::scoped_lock lock(_mutex);
            return _value;
        }
    };

} // namespace ctls

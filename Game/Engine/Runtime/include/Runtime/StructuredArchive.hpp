#pragma once

#include <Runtime/RuntimeNumber.hpp>
#include <Runtime/RuntimeValueReader.hpp>

#include <array>
#include <cmath>
#include <concepts>
#include <cstdint>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>
#include <type_traits>
#include <unordered_map>
#include <utility>
#include <variant>
#include <vector>

namespace ludork::runtime {

template <typename T>
concept StructuredInteger =
    std::integral<T> && !std::same_as<std::remove_cv_t<T>, bool> &&
    !std::same_as<std::remove_cv_t<T>, char> &&
    !std::same_as<std::remove_cv_t<T>, char8_t> &&
    !std::same_as<std::remove_cv_t<T>, char16_t> &&
    !std::same_as<std::remove_cv_t<T>, char32_t> &&
    !std::same_as<std::remove_cv_t<T>, wchar_t>;

template <typename T>
struct StructuredCodec;

class StructuredArchive {
public:
    template <typename T, typename... Options>
    static T read(RuntimeValueView value, const std::string& source,
                  const Options&... options) {
        return StructuredCodec<T>::read(value, source, options...);
    }

    template <typename T>
    static RuntimeData write(const T& value, const std::string& source) {
        return StructuredCodec<T>::write(value, source);
    }

    template <typename... Values>
    static RuntimeData tuple(const std::string& source,
                             const Values&... values) {
        RuntimeData::Array result;
        result.reserve(sizeof...(Values));
        (result.push_back(write(values, elementPath(source, result.size()))),
         ...);
        return RuntimeData(std::move(result));
    }

    class Reader {
    public:
        static constexpr bool loading = true;

        Reader(RuntimeMapView fields, std::string source)
            : fields_(fields), source_(std::move(source)) {}

        [[nodiscard]] std::optional<RuntimeValueView> find(
            const std::string& name) const {
            return fields_.find(name);
        }

        template <typename T>
        [[nodiscard]] const T* findAs(const std::string& name) const {
            const auto value = find(name);
            return value ? value->getIf<T>() : nullptr;
        }

        template <typename T, typename... Options>
        [[nodiscard]] T required(const std::string& name,
                                 const Options&... options) const {
            return read<T>(value_reader::requireValue(fields_, name, source_),
                           fieldPath(source_, name), options...);
        }

        [[nodiscard]] Reader record(const std::string& name) const {
            return {required<RuntimeMapView>(name), fieldPath(source_, name)};
        }

        template <typename T, typename... Options>
        [[nodiscard]] T valueOr(const std::string& name, T fallback,
                                const Options&... options) const {
            optional(name, fallback, options...);
            return fallback;
        }

        template <typename T, typename... Options>
        void field(const std::string& name, T& value,
                   const Options&... options) const {
            if (!optional(name, value, options...)) {
                throw std::invalid_argument(fieldPath(source_, name) +
                                            " is required");
            }
        }

        template <typename T, typename... Options>
        bool optional(const std::string& name, T& value,
                      const Options&... options) const {
            const auto input = find(name);
            if (!input) {
                return false;
            }
            value = read<T>(*input, fieldPath(source_, name), options...);
            return true;
        }

        template <typename T, typename... Options>
        void present(const std::string& name, std::optional<T>& value,
                     const Options&... options) const {
            if (!optional(name, value, options...)) {
                value.reset();
            }
        }

        template <typename T>
        void omitEmpty(const std::string& name, T& value) const {
            if (!optional(name, value)) {
                value.clear();
            }
        }

        template <typename T, typename... Options>
        void defaulted(const std::string& name, T& value, const T& fallback,
                       const Options&... options) const {
            if (!optional(name, value, options...)) {
                value = fallback;
            }
        }

    private:
        RuntimeMapView fields_;
        std::string source_;
    };

    class Writer {
    public:
        static constexpr bool loading = false;

        Writer(RuntimeData::Map& fields, std::string source)
            : fields_(fields), source_(std::move(source)) {}

        void field(const std::string& name, RuntimeData&& value) const {
            fields_.insert_or_assign(name, std::move(value));
        }

        template <typename T>
        void field(const std::string& name, const T& value) const {
            fields_.insert_or_assign(name,
                                     write(value, fieldPath(source_, name)));
        }

        template <typename T>
        void optional(const std::string& name, const T& value) const {
            field(name, value);
        }

        template <typename T>
        void present(const std::string& name,
                     const std::optional<T>& value) const {
            if (value) {
                field(name, *value);
            } else {
                fields_.erase(name);
            }
        }

        template <typename T>
        void omitEmpty(const std::string& name, const T& value) const {
            if (value.empty()) {
                fields_.erase(name);
            } else {
                field(name, value);
            }
        }

        template <typename T>
        void defaulted(const std::string& name, const T& value,
                       const T& fallback) const {
            if (value == fallback) {
                fields_.erase(name);
            } else {
                field(name, value);
            }
        }

    private:
        RuntimeData::Map& fields_;
        std::string source_;
    };

    static std::string fieldPath(const std::string& source,
                                 const std::string& name) {
        return source.empty() ? name : source + "." + name;
    }

    static std::string elementPath(const std::string& source,
                                   std::size_t index) {
        return source + "[" + std::to_string(index) + "]";
    }
};

template <typename T>
struct StructuredCodec {
    static_assert(!std::integral<T> || std::same_as<T, bool> ||
                      StructuredInteger<T>,
                  "Character types require an explicit StructuredCodec");
    static_assert(!std::is_enum_v<T> ||
                      (!std::is_convertible_v<T, std::int64_t> &&
                       requires(T value, const std::string& source) {
                           {
                               validateArchiveEnum(value, source)
                           } -> std::same_as<void>;
                       }),
                  "Provide validateArchiveEnum for a scoped enum or an "
                  "explicit StructuredCodec");

    static constexpr bool dictionary =
        requires(const RuntimeData::Map& fields, const T& item) {
            {
                T::fromData(fields)
            } -> std::same_as<T>;
            {
                item.asDict()
            } -> std::same_as<RuntimeData::Map>;
        };

    static T read(RuntimeValueView value, const std::string& source) {
        if constexpr (std::same_as<T, RuntimeData>) {
            return value.toData();
        } else if constexpr (std::same_as<T, RuntimeArrayView>) {
            return value_reader::requireArray(value, source);
        } else if constexpr (std::same_as<T, RuntimeMapView>) {
            return value_reader::requireMap(value, source);
        } else if constexpr (std::same_as<T, std::string>) {
            return value_reader::requireString(value, source);
        } else if constexpr (std::same_as<T, bool>) {
            return value_reader::requireBool(value, source);
        } else if constexpr (std::same_as<T, int>) {
            return value_reader::requireInt(value, source);
        } else if constexpr (std::same_as<T, unsigned int>) {
            return value_reader::requireUnsigned(value, source);
        } else if constexpr (StructuredInteger<T>) {
            const auto integer = value_reader::requireInteger(value, source);
            if (!std::in_range<T>(integer)) {
                throw std::invalid_argument(source +
                                            " is outside the integer range");
            }
            return static_cast<T>(integer);
        } else if constexpr (std::same_as<T, float>) {
            return value_reader::requireFloat(value, source);
        } else if constexpr (std::same_as<T, double>) {
            return value_reader::requireNumber(value, source);
        } else if constexpr (std::same_as<T, RuntimeNumber>) {
            if (const auto* integer = value.getIf<std::int64_t>()) {
                return *integer;
            }
            return value_reader::requireNumber(value, source);
        } else if constexpr (std::is_enum_v<T>) {
            const auto decoded = static_cast<T>(
                StructuredArchive::read<std::underlying_type_t<T>>(value,
                                                                   source));
            validateArchiveEnum(decoded, source);
            return decoded;
        } else if constexpr (dictionary) {
            if (const auto* data = value.getIf<RuntimeData>()) {
                return T::fromData(value_reader::requireMap(*data, source));
            }
            return T::fromData(
                StructuredArchive::read<RuntimeData::Map>(value, source));
        } else {
            StructuredArchive::Reader reader(
                value_reader::requireMap(value, source), source);
            T result{};
            serialize(reader, result);
            return result;
        }
    }

    static RuntimeData write(const T& value, const std::string& source) {
        if constexpr (std::same_as<T, RuntimeData>) {
            return value;
        } else if constexpr (std::same_as<T, std::string> ||
                             std::same_as<T, bool>) {
            return RuntimeData(value);
        } else if constexpr (StructuredInteger<T>) {
            if (!std::in_range<std::int64_t>(value)) {
                throw std::invalid_argument(source +
                                            " is outside the int64 range");
            }
            return RuntimeData(static_cast<std::int64_t>(value));
        } else if constexpr (std::same_as<T, float> ||
                             std::same_as<T, double>) {
            if (!std::isfinite(value)) {
                throw std::invalid_argument(source +
                                            " must be a finite number");
            }
            return RuntimeData(static_cast<double>(value));
        } else if constexpr (std::is_enum_v<T>) {
            validateArchiveEnum(value, source);
            return StructuredArchive::write(
                static_cast<std::underlying_type_t<T>>(value), source);
        } else if constexpr (std::same_as<T, RuntimeNumber>) {
            return std::visit(
                [&source](auto number) {
                    return StructuredArchive::write(number, source);
                },
                value);
        } else if constexpr (dictionary) {
            return RuntimeData(value.asDict());
        } else {
            RuntimeData::Map fields;
            StructuredArchive::Writer writer(fields, source);
            serialize(writer, value);
            return RuntimeData(std::move(fields));
        }
    }
};

template <typename T>
struct StructuredCodec<std::optional<T>> {
    template <typename... Options>
    static std::optional<T> read(RuntimeValueView value,
                                 const std::string& source,
                                 const Options&... options) {
        if (value.isNil()) {
            return std::nullopt;
        }
        return StructuredArchive::read<T>(value, source, options...);
    }

    static RuntimeData write(const std::optional<T>& value,
                             const std::string& source) {
        return value ? StructuredArchive::write(*value, source) : RuntimeData{};
    }
};

namespace detail {

template <typename Sequence>
struct StructuredSequenceCodec {
    using T = typename Sequence::value_type;

    static Sequence read(RuntimeValueView value, const std::string& source,
                         std::string_view sizeError = {},
                         const std::string& elementSource = {}) {
        const auto array = value_reader::requireArray(value, source);
        Sequence result{};
        constexpr bool dynamic = std::same_as<Sequence, std::vector<T>>;
        if constexpr (dynamic) {
            result.reserve(array.size());
        } else if (array.size() != result.size()) {
            if (!sizeError.empty()) {
                throw std::invalid_argument(source + std::string(sizeError));
            }
            throw std::invalid_argument(source + " must contain " +
                                        std::to_string(result.size()) +
                                        " values");
        }
        for (std::size_t index = 0; index < array.size(); ++index) {
            auto item =
                elementSource.empty()
                    ? StructuredArchive::read<T>(
                          array[index],
                          StructuredArchive::elementPath(source, index))
                    : StructuredArchive::read<T>(array[index], elementSource);
            if constexpr (dynamic) {
                result.push_back(std::move(item));
            } else {
                result[index] = std::move(item);
            }
        }
        return result;
    }

    static RuntimeData write(const Sequence& values,
                             const std::string& source) {
        RuntimeData::Array result;
        result.reserve(values.size());
        for (std::size_t index = 0; index < values.size(); ++index) {
            if constexpr (std::same_as<T, bool>) {
                result.emplace_back(static_cast<bool>(values[index]));
            } else {
                result.push_back(StructuredArchive::write<T>(
                    values[index],
                    StructuredArchive::elementPath(source, index)));
            }
        }
        return RuntimeData(std::move(result));
    }
};

}  // namespace detail

template <typename T>
struct StructuredCodec<std::vector<T>>
    : detail::StructuredSequenceCodec<std::vector<T>> {};

template <typename T, std::size_t N>
struct StructuredCodec<std::array<T, N>>
    : detail::StructuredSequenceCodec<std::array<T, N>> {};

template <typename T>
struct StructuredCodec<std::unordered_map<std::string, T>> {
    using Map = std::unordered_map<std::string, T>;
    static Map read(RuntimeValueView value, const std::string& source) {
        if constexpr (std::same_as<T, RuntimeData>) {
            if (const auto* data = value.getIf<RuntimeData>()) {
                return value_reader::requireMap(*data, source);
            }
        }
        const auto fields = value_reader::requireMap(value, source);
        Map result;
        result.reserve(fields.size());
        for (const auto& [key, item] : fields) {
            result.emplace(
                key, StructuredArchive::read<T>(
                         item, StructuredArchive::fieldPath(source, key)));
        }
        return result;
    }

    static RuntimeData write(const Map& values, const std::string& source) {
        if constexpr (std::same_as<T, RuntimeData>) {
            return RuntimeData(values);
        }
        RuntimeData::Map result;
        result.reserve(values.size());
        for (const auto& [key, item] : values) {
            result.emplace(
                key, StructuredArchive::write(
                         item, StructuredArchive::fieldPath(source, key)));
        }
        return RuntimeData(std::move(result));
    }
};

}  // namespace ludork::runtime

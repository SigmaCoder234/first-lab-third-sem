#pragma once

#include "models/ValueComparators.hpp"
#include "tree/BinarySearchTree.hpp"
#include "tree/TextView.hpp"

#include <charconv>
#include <chrono>
#include <cmath>
#include <complex>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <limits>
#include <stdexcept>
#include <string>
#include <type_traits>
#include <utility>
#include <vector>

namespace lab {

template<class T>
struct ValueCodec;

namespace detail {

// Читает число целиком и проверяет формат.
template<class T>
T parse_number(TextView text, const char* error) {
    if (text.empty()) {
        throw std::invalid_argument(error);
    }
    if (text.front() == '+' && text.size() > 1 && text[1] != '-') {
        text.remove_prefix(1);
    }
    T value{};
    const auto* end = text.data() + text.size();
    const auto [last, status] = std::from_chars(text.data(), end, value);
    if (status != decltype(status){} || last != end) {
        throw std::invalid_argument(error);
    }
    return value;
}

// Проверяет дату рождения по календарю.
inline bool valid_birth_date(TextView text) {
    if (text.size() != 10 || text[4] != '-' || text[7] != '-') {
        return false;
    }
    for (std::size_t i = 0; i < text.size(); ++i) {
        if (i != 4 && i != 7 && (text[i] < '0' || text[i] > '9')) {
            return false;
        }
    }
    constexpr auto error = "Invalid birth date";
    const auto year = parse_number<int>(text.substr(0, 4), error);
    const auto month = parse_number<unsigned>(text.substr(5, 2), error);
    const auto day = parse_number<unsigned>(text.substr(8, 2), error);
    return year > 0 && std::chrono::year_month_day{
        std::chrono::year(year), std::chrono::month(month), std::chrono::day(day)}.ok();
}

// Проверяет поля записи о человеке.
inline void validate_person(std::int64_t id, TextView name, TextView birth_date) {
    validate_person_id(id);
    if (!valid_birth_date(birth_date)) {
        throw std::invalid_argument("Birth date must be a valid YYYY-MM-DD date");
    }
    if (name.empty()) {
        throw std::invalid_argument("Full name must be nonempty");
    }
}

template<class T>
struct PersonCodec {
    // Записывает поля человека в строку.
    static std::string encode(const T& value) {
        validate_person(value.id, value.full_name, value.birth_date);
        return std::to_string(value.id) + '|' + value.birth_date + '|' + value.full_name;
    }

    // Читает поля человека из строки.
    static T decode(TextView text) {
        const auto first = text.find('|');
        if (first == TextView::npos) {
            throw std::invalid_argument("Expected person as ID|YYYY-MM-DD|Full name");
        }
        const auto second = text.find('|', first + 1);
        if (second == TextView::npos) {
            throw std::invalid_argument("Expected person as ID|YYYY-MM-DD|Full name");
        }
        const auto id = parse_number<std::int64_t>(text.substr(0, first), "Invalid person ID");
        const auto birth_date = text.substr(first + 1, second - first - 1);
        const auto name = text.substr(second + 1);
        validate_person(id, name, birth_date);
        return T{{id, name.str(), birth_date.str()}};
    }
};

} // namespace detail

template<>
struct ValueCodec<std::int64_t> {
    // Записывает целое число.
    static std::string encode(const std::int64_t& value) { return std::to_string(value); }

    // Читает целое число.
    static std::int64_t decode(TextView text) {
        return detail::parse_number<std::int64_t>(text, "Invalid 64-bit integer");
    }
};

template<>
struct ValueCodec<double> {
    // Записывает вещественное число с полной точностью.
    static std::string encode(const double& value) {
        if (!std::isfinite(value)) {
            throw std::invalid_argument("Real value must be finite");
        }
        char buffer[64]{};
        const auto [end, status] = std::to_chars(buffer, buffer + sizeof(buffer), value,
                                                 std::chars_format::general,
                                                 std::numeric_limits<double>::max_digits10);
        if (status != decltype(status){}) {
            throw std::runtime_error("Unable to format real value");
        }
        return std::string(buffer, end);
    }

    // Читает конечное вещественное число.
    static double decode(TextView text) {
        const auto value = detail::parse_number<double>(text, "Invalid real value");
        if (!std::isfinite(value)) {
            throw std::invalid_argument("Real value must be finite");
        }
        return value;
    }
};

template<>
struct ValueCodec<std::complex<double>> {
    // Записывает обе компоненты комплексного числа.
    static std::string encode(const std::complex<double>& value) {
        return ValueCodec<double>::encode(value.real()) + ',' + ValueCodec<double>::encode(value.imag());
    }

    // Читает обе компоненты комплексного числа.
    static std::complex<double> decode(TextView text) {
        const auto comma = text.find(',');
        if (comma == TextView::npos) {
            throw std::invalid_argument("Expected complex value as real,imaginary");
        }
        return {ValueCodec<double>::decode(text.substr(0, comma)),
                ValueCodec<double>::decode(text.substr(comma + 1))};
    }
};

template<>
struct ValueCodec<Student> : detail::PersonCodec<Student> {};

template<>
struct ValueCodec<Teacher> : detail::PersonCodec<Teacher> {};

namespace detail {

template<class T>
concept TreeTextValue = requires(const T& value, TextView text) {
    requires std::is_same_v<decltype(ValueCodec<T>::encode(value)), std::string>;
    requires std::is_same_v<decltype(ValueCodec<T>::decode(text)), T>;
};

enum class TreeTextPart { value, left, right };

struct TreeTextGroup {
    TreeTextPart part{};
    char opening{};
    char closing{};
};

inline constexpr std::size_t tree_text_group_count = 3;

struct TreeTextFormat {
    TreeTextGroup groups[tree_text_group_count]{};
};

// Распознаёт обозначение корня или ветви.
inline TreeTextPart read_tree_text_part(TextView& format) {
    struct Tag {
        TreeTextPart part;
        TextView spellings[2];
    };
    // В каждой записи указаны латинская буква и кириллическая буква в UTF-8.
    constexpr Tag tags[]{
        {TreeTextPart::value, {"K", "\xD0\x9A"}},
        {TreeTextPart::left, {"L", "\xD0\x9B"}},
        {TreeTextPart::right, {"P", "\xD0\x9F"}},
    };
    for (const auto& tag : tags) {
        for (const auto spelling : tag.spellings) {
            if (format.starts_with(spelling)) {
                format.remove_prefix(spelling.size());
                return tag.part;
            }
        }
    }
    throw std::invalid_argument("Expected a K, L or P format tag");
}

// Проверяет и разбирает формат обхода.
inline TreeTextFormat read_tree_text_format(TextView format) {
    constexpr TextView openings = "([{";
    constexpr TextView closings = ")]}";
    bool used_brackets[tree_text_group_count]{};
    bool used_parts[tree_text_group_count]{};
    TreeTextFormat result;
    for (auto& group : result.groups) {
        const auto bracket = format.empty() ? TextView::npos : openings.find(format.front());
        if (bracket == TextView::npos || used_brackets[bracket]) {
            throw std::invalid_argument("Expected a distinct opening bracket for each format group");
        }
        used_brackets[bracket] = true;
        format.remove_prefix(1);
        const auto part = read_tree_text_part(format);
        const auto part_index = static_cast<std::size_t>(part);
        if (used_parts[part_index]) {
            throw std::invalid_argument("Repeated format tag");
        }
        used_parts[part_index] = true;
        if (format.empty() || format.front() != closings[bracket]) {
            throw std::invalid_argument("Expected matching closing bracket in format");
        }
        format.remove_prefix(1);
        group = {part, openings[bracket], closings[bracket]};
    }
    if (!format.empty()) {
        throw std::invalid_argument("Unexpected data after format groups");
    }
    return result;
}

// Распознаёт управляющий символ ASCII.
inline bool is_ascii_control(char character) noexcept {
    const auto byte = static_cast<unsigned char>(character);
    return byte < 0x20 || byte == 0x7F;
}

// Записывает значение в кавычках с экранированием.
inline void write_quoted_tree_value(std::string& output, TextView value) {
    constexpr char hex_digits[] = "0123456789ABCDEF";
    output += '"';
    for (const char character : value) {
        switch (character) {
        case '"': output += "\\\""; break;
        case '\\': output += "\\\\"; break;
        case '\n': output += "\\n"; break;
        case '\r': output += "\\r"; break;
        case '\t': output += "\\t"; break;
        case '\b': output += "\\b"; break;
        case '\f': output += "\\f"; break;
        default:
            if (is_ascii_control(character)) {
                const auto byte = static_cast<unsigned char>(character);
                output += "\\x";
                output += hex_digits[byte >> 4];
                output += hex_digits[byte & 0x0F];
            } else {
                output += character;
            }
        }
    }
    output += '"';
}

class TreeTextReader {
public:
    // Сохраняет входную строку для разбора.
    explicit TreeTextReader(TextView input) : remaining_(input) {}

    // Проверяет, закончилась ли строка.
    bool at_end() const noexcept { return remaining_.empty(); }

    // Пропускает символ, если он следующий.
    bool consume(char character) noexcept {
        if (at_end() || remaining_.front() != character) {
            return false;
        }
        remaining_.remove_prefix(1);
        return true;
    }

    // Требует указанный символ во входе.
    void expect(char character) {
        if (!consume(character)) {
            throw std::invalid_argument(std::string("Expected '") + character + "' in tree text");
        }
    }

    // Читает значение в кавычках.
    std::string read_value() {
        expect('"');
        std::string value;
        while (!consume('"')) {
            const auto character = read_character();
            if (is_ascii_control(character)) {
                throw std::invalid_argument("Unescaped control character in tree value");
            }
            value += character == '\\' ? read_escape() : character;
        }
        return value;
    }

private:
    // Читает один символ из строки.
    char read_character() {
        if (at_end()) {
            throw std::invalid_argument("Unterminated quoted tree value");
        }
        const auto character = remaining_.front();
        remaining_.remove_prefix(1);
        return character;
    }

    // Читает одну шестнадцатеричную цифру.
    unsigned read_hex_digit() {
        const auto character = read_character();
        if (character >= '0' && character <= '9') {
            return static_cast<unsigned>(character - '0');
        }
        if (character >= 'a' && character <= 'f') {
            return static_cast<unsigned>(character - 'a') + 10;
        }
        if (character >= 'A' && character <= 'F') {
            return static_cast<unsigned>(character - 'A') + 10;
        }
        throw std::invalid_argument("Invalid hexadecimal escape in tree value");
    }

    // Восстанавливает экранированный символ.
    char read_escape() {
        switch (const auto character = read_character()) {
        case '"':
        case '\\': return character;
        case 'n': return '\n';
        case 'r': return '\r';
        case 't': return '\t';
        case 'b': return '\b';
        case 'f': return '\f';
        case 'x': {
            const auto high = read_hex_digit();
            const auto low = read_hex_digit();
            return static_cast<char>((high << 4) | low);
        }
        default: throw std::invalid_argument("Unknown escape in tree value");
        }
    }

    TextView remaining_;
};

inline constexpr auto no_text_node = std::numeric_limits<std::size_t>::max();

struct ParsedTreeNode {
    std::string value;
    std::size_t left = no_text_node;
    std::size_t right = no_text_node;
};

// Разбирает форму дерева и текст значений.
inline std::vector<ParsedTreeNode> read_tree_text(TextView input, const TreeTextFormat& format) {
    struct Frame {
        std::size_t node;
        std::size_t next_group = 0;
        char closing = '\0';
    };

    TreeTextReader reader(input);
    std::vector<ParsedTreeNode> nodes;
    std::vector<Frame> pending;
    // Начинает чтение дочерней ветви.
    const auto read_branch = [&](char closing) {
        if (reader.consume('#')) {
            if (closing != '\0') {
                reader.expect(closing);
            }
            return no_text_node;
        }
        const auto index = nodes.size();
        nodes.emplace_back();
        pending.push_back({index, 0, closing});
        return index;
    };

    read_branch('\0');
    while (!pending.empty()) {
        auto& frame = pending.back();
        if (frame.next_group == tree_text_group_count) {
            if (frame.closing != '\0') {
                reader.expect(frame.closing);
            }
            pending.pop_back();
            continue;
        }

        const auto index = frame.node;
        const auto& group = format.groups[frame.next_group++];
        reader.expect(group.opening);
        switch (group.part) {
        case TreeTextPart::value:
            nodes[index].value = reader.read_value();
            reader.expect(group.closing);
            break;
        case TreeTextPart::left: {
            const auto child = read_branch(group.closing);
            nodes[index].left = child;
            break;
        }
        case TreeTextPart::right: {
            const auto child = read_branch(group.closing);
            nodes[index].right = child;
            break;
        }
        }
    }
    if (!reader.at_end()) {
        throw std::invalid_argument("Unexpected data after tree");
    }
    return nodes;
}

} // namespace detail

// Записывает значения и форму дерева.
template<detail::TreeTextValue T, class Compare>
std::string serialize(const BinarySearchTree<T, Compare>& tree, TextView format) {
    const auto text_format = detail::read_tree_text_format(format);
    if (tree.root() == nullptr) {
        return "#";
    }

    using Node = typename BinarySearchTree<T, Compare>::Node;
    struct Frame {
        const Node* node;
        std::size_t next_group = 0;
        char closing = '\0';
    };

    std::string output;
    std::vector<Frame> pending{{tree.root()}};
    while (!pending.empty()) {
        auto& frame = pending.back();
        if (frame.next_group == detail::tree_text_group_count) {
            if (frame.closing != '\0') {
                output += frame.closing;
            }
            pending.pop_back();
            continue;
        }

        const auto& group = text_format.groups[frame.next_group++];
        output += group.opening;
        if (group.part == detail::TreeTextPart::value) {
            detail::write_quoted_tree_value(output, ValueCodec<T>::encode(frame.node->value()));
            output += group.closing;
        } else {
            const auto* child = group.part == detail::TreeTextPart::left ? frame.node->left() : frame.node->right();
            if (child == nullptr) {
                output += '#';
                output += group.closing;
            } else {
                pending.push_back({child, 0, group.closing});
            }
        }
    }
    return output;
}

// Восстанавливает дерево и проверяет порядок ключей.
template<detail::TreeTextValue T, class Compare = std::less<T>>
BinarySearchTree<T, Compare> deserialize(TextView data, TextView format, Compare compare = {}) {
    using Access = detail::TreeSerializationAccess<T, Compare>;
    using Node = typename Access::Node;
    struct Frame {
        std::size_t index;
        UnqPtr<Node>* edge;
        const Node* lower;
        const Node* upper;
    };

    const auto nodes = detail::read_tree_text(data, detail::read_tree_text_format(format));
    BinarySearchTree<T, Compare> tree(std::move(compare));
    if (nodes.empty()) {
        return tree;
    }

    // В строке ветвь может идти перед значением. Собираем узлы от корня после разбора.
    std::vector<Frame> pending{{0, &Access::root(tree), nullptr, nullptr}};
    while (!pending.empty()) {
        const auto frame = pending.back();
        pending.pop_back();
        const auto& parsed = nodes[frame.index];
        auto value = ValueCodec<T>::decode(parsed.value);
        if ((frame.lower && !std::invoke(tree.comparator(), frame.lower->value(), value)) ||
            (frame.upper && !std::invoke(tree.comparator(), value, frame.upper->value()))) {
            throw std::invalid_argument("Tree key is duplicated or violates the ordering of an ancestor");
        }

        *frame.edge = Access::make_node(std::move(value));
        auto& node = **frame.edge;
        Access::note_insertion(tree);
        if (parsed.right != detail::no_text_node) {
            pending.push_back({parsed.right, &Access::right(node), &node, frame.upper});
        }
        if (parsed.left != detail::no_text_node) {
            pending.push_back({parsed.left, &Access::left(node), frame.lower, &node});
        }
    }
    return tree;
}

} // namespace lab
